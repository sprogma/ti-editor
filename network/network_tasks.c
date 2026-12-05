#include "network_impl.h"
#include "requests.h"

#include <ds.h>
#include <mp.h>
#include <api.h>
#include <random.h>
#include <bestassert.h>
#include <scheduler.h>

#define ctx network_ctx

static void *local_request_completer(void *arg) {
    RequestInfo *rq = arg;
    const IStatistic *stat = get_statistic_type(rq->request_type);
    assert(stat);
    return stat->calc(rq->args_ptr, rq->args_size);
}

void network_local_run(TaskId *dest, const RequestInfo *info, TaskId proxy_id) {
    RequestInfo *copy = malloc(sizeof(*copy));
    *copy = *info;
    *dest = start_local_task(local_request_completer, copy, 1, proxy_id, info->request_type);
}

STRUCT (RequestStartTaskWithLock) {
    rwlock lock;
    RequestStartTask req;
};

// initializate session of polling with send_run*
static  void network_prepare_run_request(TaskId proxy_id, NetworkNode node, const RequestInfo *info, RequestStartTaskWithLock **out_req, u64 *out_req_size) {
    i64 dyn_data_size = 0;
    if (info->request_type == StatisticId_Stat) {
        dyn_data_size += info->stat.args_size;
    }
    RequestStartTaskWithLock *req = malloc(sizeof(*req) + dyn_data_size);
    byte *dyn_data = (byte *)req + sizeof(*req);

    rwl_init(&req->lock);
    req->req.request_type = START_TASK;
    // req->guid will be initializated futher, before sending.
    req->req.to_node = node;
    req->req.proxy = proxy_id;
    req->req.info = *info;

    memcpy(dyn_data, req->req.info.args_ptr, req->req.info.args_size);
    dyn_data += req->req.info.args_size;
    req->req.info.args_offset = 0;

    *out_req = req;
    *out_req_size = sizeof(*req) + dyn_data_size;
}

void network_send_run_request(NetworkNode node, void *void_req, u64 req_size) {
    RequestStartTaskWithLock *req = void_req;

    rwl_write(&req->lock);

    // fill rest of fields required for sending
    random_bytes(&req->req.guid, sizeof(req->req.guid));

    send_to_node(node, (byte *)&req->req, req_size, false);

    rwl_unwrite(&req->lock);
}

static void network_run_remote_task(NetworkNode node, TaskId *task, const RequestInfo *info) {
    // init proxy as local task
    TaskId proxy = start_proxy();
    RequestStartTaskWithLock *req;
    u64 req_size;
    network_prepare_run_request(proxy, node, info, &req, &req_size);
    init_remote_task(proxy, node, req, req_size, InvalidTaskId, info->request_type);

    // send request first time.
    network_send_run_request(node, req, req_size);

    *task = proxy;
}

void network_run(NetworkNode node, TaskId *dest, const RequestInfo *info, i64 info_count) {
    if (node == ctx.self_id) {
        for (u64 i = 0; i < info_count; ++i) {
            network_local_run(dest + i, info + i, InvalidTaskId);
        }
    } else {
        for (i64 i = 0; i < info_count; ++i) {
            network_run_remote_task(node, dest + i, info + i);
        }
    }
}

void network_stop(TaskId id, u64 cancel_code) {
    if (id.node == ctx.self_id) {
        stop_local_task(id, cancel_code);
    } else {
        printf("Stopping network tasks is unsupported\n");
        panic();
    }
}

// lock 'task_update_result_lock' must be 'writed'
void network_send_update_result_request(RequestUpdateTaskResult *req, u64 req_size) {
    // fill rest of fields required for sending
    random_bytes(&req->guid, sizeof(req->guid));

    send_to_node(req->task.node, (byte *)req, req_size, false);
}

void network_on_ready_result_with_proxy(TaskId id, TaskId proxy, StatisticId result_type) {
    printf("network_on_ready_result_with_proxy: %lld:%lld -> proxy=%lld:%lld\n", id.node, id.id, proxy.node, proxy.id);

    i32 is_ready = 0;
    void *raw_res = local_task_get_result_generic(id, &is_ready);
    assert(is_ready == 1);

    u64 data_size = 0;
    printf("Not implemented; stats\n");
    panic();

    RequestUpdateTaskResult *req;
    u64 req_size = sizeof(*req) + data_size;
    req = malloc(req_size);
    req->request_type = UPDATE_TASK_RESULT;
    // random_bytes(&req->guid, sizeof(req->guid)); // will be done in network_send_update_result_request
    req->task = proxy;
    req->remote_task = id;
    req->result_type = result_type;

    printf("Not implemented; stats\n");
    panic();

    rwl_write(&ctx.task_update_result_lock);
    Time now = get_time();
    hmputs(ctx.task_update_result, ((struct TaskUpdateResultKey){ .key = id, .req = (byte *)req, .req_size = req_size, .last_send_time = now }));
    network_send_update_result_request(req, req_size);
    rwl_unwrite(&ctx.task_update_result_lock);
}

static void *get_remote_task_result(StatisticId type, TaskId id, i32 *is_ready) {
    (void)type;
    (void)id;
    (void)is_ready;
    // in this case, this is some remote process, not local proxy
    printf("Transferring proxy tasks between nodes is not implemented.\n");
    panic();
}

// is ready returns 1 if task was really finished. owerwice res == NULL/0
// signed distance
i64 task_get_anchor(TaskId id, i32 *is_ready) {
    if (id.node == ctx.self_id) {
        return local_task_get_anchor(id, is_ready);
    } else {
        return (i64)get_remote_task_result(StatisticId_Anchor, id, is_ready);
    }
}
// result of calc
Stat *task_get_stat(TaskId id, i32 *is_ready) {
    if (id.node == ctx.self_id) {
        return local_task_get_stat(id, is_ready);
    } else {
        return (Stat *)get_remote_task_result(StatisticId_Stat, id, is_ready);
    }
}
// get data. op_id can be InvalidOperation in some cases - but that is not error.
DataTaskResult *task_get_data(TaskId id, i32 *is_ready) {
    if (id.node == ctx.self_id) {
        return local_task_get_data(id, is_ready);
    } else {
        return (DataTaskResult *)get_remote_task_result(StatisticId_Data, id, is_ready);
    }
}
// safely frees remote and local segment from task_get_data
void task_unref_segment(DataTaskResult *result) {
    // free only local segments
    local_task_unref_segment(result);
    // free remote segments too
    for (u64 i = 0; i < result->data_count; ++i) {
        if (result->data[i].op == InvalidOperation) {
            // TODO: migrate to custom allocators for bytes
            // remote bytes -> free them
            free((void *)result->data[i].seg.data);
        }
    }
    // free result structure
    free(result);
}

void network_tasks_worker_thread(void *arg) {
    // TODO: may be have some config from arg
    (void)arg;

    Time retry_timeout = T_MS(200);
    u64 next = 0;

    while (true) {
        bool sent = false;

        rwl_write(&ctx.task_update_result_lock);
        Time now = get_time();
        u64 len = hmlen(ctx.task_update_result);

        if (len != 0) {
            for (u64 i = 0; i < len; i++) {
                u64 idx = (next + i) % len;
                if (now >= ctx.task_update_result[idx].last_send_time + retry_timeout) {
                    ctx.task_update_result[idx].last_send_time = now;
                    network_send_update_result_request(
                        (RequestUpdateTaskResult *)ctx.task_update_result[idx].req,
                        ctx.task_update_result[idx].req_size
                    );

                    next = (idx + 1) % len;
                    sent = true;
                    break;
                }
            }
        }
        rwl_unwrite(&ctx.task_update_result_lock);
        if (!sent) {
            mp_sleep(T_MS(25));
        }
    }
}

