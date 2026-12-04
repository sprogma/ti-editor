#include "network_impl.h"
#include "requests.h"

#include <ds.h>
#include <mp.h>
#include <api.h>
#include <random.h>
#include <bestassert.h>
#include <scheduler.h>

#define ctx network_ctx

static void get_data_req(OperationId op_id, Range *rg, ReferenceSegment **res_arr) {
    Operation op;
    i32 res = fiber_get_operation(op_id, &op);
    assert(res == GET_OPERATION_SUCCESS);
    const IOperation* iop = get_operation_type(op.type);
    assert(iop);

    RangeTask tmp[8];
    RangeTask *result = tmp;
    u64 count = iop->decompose(op.self, rg, tmp, sizeof(tmp)/sizeof(*tmp));
    if (count > 8) {
        RangeTask *big_tmp = malloc(sizeof(*big_tmp) * count);
        u64 new_count = iop->decompose(op.self, rg, tmp, count);
        assert(new_count == count);
        result = big_tmp;
    }

    for (u64 i = 0; i < count; ++i) {
        if (result[i].op == InvalidOperation) {
            ReferenceSegment item = {
                .op = op_id,
                .seg = result[i].seg,
            };
            arrput(*res_arr, item);
        } else {
            get_data_req(result[i].op, &result[i].ref.range, res_arr);
        }
    }

    if (result != tmp) {
        free(result);
    }
}

static void *local_request_completer(void *arg) {
    RequestInfo *rq = arg;
    switch (rq->request_type) {
        case RequestInfoType_Data: {
            OperationId op_id = rq->data.op;
            Range rng = rq->data.range;
            free(rq);

            ReferenceSegment *res_arr = NULL;
            get_data_req(op_id, &rng, &res_arr);

            DataTaskResult *res = malloc(sizeof(*res));
            u64 total_size = sizeof(*res->data) * arrlen(res_arr);
            res->data = malloc(total_size);
            res->data_count = arrlen(res_arr);

            memcpy(res->data, res_arr, total_size);

            arrfree(res_arr);
            return res;
        } break;
        case RequestInfoType_Anchor: {
            OperationId op_id = rq->anchor.op;
            AnchorId base = rq->anchor.base;
            AnchorId request = rq->anchor.request;
            free(rq);

            Operation op;
            i32 res = fiber_get_operation(op_id, &op);
            assert(res == GET_OPERATION_SUCCESS);
            const IOperation* iop = get_operation_type(op.type);
            assert(iop);
            return (void *)iop->resolve_anchor(op.self, base, request);
        } break;
        case RequestInfoType_Stat: {
            const IStatistic *stat = get_statistic_type(rq->stat.type);
            assert(stat);

            return stat->calc(rq->stat.args_ptr, rq->stat.args_size);
        } break;
        default: {
            printf("Unknown request type\n");
            panic();
            // free(rq);
        } break;
    }
}

void network_local_run(TaskId *dest, const RequestInfo *info, i64 info_count) {
    // start local tasks
    for (u64 i = 0; i < info_count; ++i) {
        RequestInfo *copy = malloc(sizeof(*copy));
        *copy = info[i];
        dest[i] = start_local_task(local_request_completer, copy, 1);
    }
}

void network_send_run(NetworkNode node, TaskId *dest, const RequestInfo *info, i64 info_count, Guid *guid, Guid *task_guid) {

    u64 total_arg_sizes = 0;
    for (i64 i = 0; i < info_count; ++i) {
        if (info[i].request_type == RequestInfoType_Stat) {
            total_arg_sizes += info[i].stat.args_size;
        }
    }

    u64 total_info_sizes = sizeof(*info) * info_count;
    u64 req_size = sizeof(RequestStartTask) + total_info_sizes + total_arg_sizes;
    RequestStartTask *req = malloc(req_size);
    req->request_type = START_TASK;
    req->guid = *guid;
    req->task_guid = *task_guid;
    req->to_node = node;
    req->from_node = ctx.self_id;
    req->info_count = info_count;

    byte *send_body = (byte *)req + sizeof(*req);
    byte *data_base = send_body + total_info_sizes;
    memcpy(req->info, info, sizeof(*req->info) * info_count);

    for (i64 i = 0; i < info_count; ++i) {
        if (req->info[i].request_type == RequestInfoType_Stat) {
            i64 size = req->info[i].stat.args_size;
            memcpy(data_base, req->info[i].stat.args_ptr, size);
            req->info[i].stat.args_offset = data_base - (byte *)req;
            data_base += size;
        }
    }

    rwl_write(&ctx.task_lock);
    hmput(ctx.task_events, req->task_guid, req);
    rwl_unwrite(&ctx.task_lock);

    // create local tasks
    for (i64 i = 0; i < info_count; ++i) {
        dest[i] = start_remote_task(node);
    }

    send_to_node(node, (byte *)req, req_size, false);
}

void network_run(NetworkNode node, TaskId *dest, const RequestInfo *info, i64 info_count) {
    if (node == ctx.self_id) {
        network_local_run(dest, info, info_count);
    } else {
        Guid guid, task_guid;

        random_bytes(&guid, sizeof(guid));
        random_bytes(&task_guid, sizeof(task_guid));

        has_or_remember_guid(guid);
        network_send_run(node, dest, info, info_count, &guid, &task_guid);
    }
}

void network_stop(TaskId id, u64 cancel_code) {
    if (id.node == ctx.self_id) {
        stop_local_task(id, cancel_code);
    } else {
        printf("Network tasks are unsupported\n");
        panic();
    }
}

void send_request_remote_task_result(TaskId id, RequestInfoType type) {
    RequestGetTaskResult req;
    req.request_type = GET_TASK_RESULT;
    random_bytes(&req.guid, sizeof(req.guid));
    req.from_node = ctx.self_id;
    req.result_type = type;
    req.task = id;

    send_to_node(req.task.node, (byte *)&req, sizeof(req), true);
}

void request_remote_task_result(TaskId id, RequestInfoType type) {
    Time now = get_time();
    bool will_request = false;

    rwl_write(&ctx.task_result_requests_lock);
    i64 pos = hmgeti(ctx.task_result_requests, id);
    if (pos == -1) {
        will_request = true;
        hmputs(ctx.task_result_requests, ((struct TaskResultRequest){ .key = id, .last_send_time = now }));
    } else {
        Time last_send_time = ctx.task_result_requests[pos].last_send_time;
        if (now - last_send_time > T_MS(50)) {
            will_request = true;
            ctx.task_result_requests[pos].last_send_time = now;
        }
    }
    rwl_unwrite(&ctx.task_result_requests_lock);

    if (will_request) {
        send_request_remote_task_result(id, type);
    }
}

void *get_remote_task_result(TaskId id, RequestInfoType type, i32 *is_ready) {
    NetworkNode node = id.node;
    rwl_write(&ctx.task_results_lock);
    i64 res = hmgeti(ctx.task_results, id);
    if (res == -1) {
        rwl_unwrite(&ctx.task_results_lock);

        request_remote_task_result(id, type);

        *is_ready = false;
        return NULL;
    }
    rwl_unwrite(&ctx.task_results_lock);
}

// is ready returns 1 if task was really finished. owerwice res == NULL/0
// signed distance
i64 task_get_anchor(TaskId id, i32 *is_ready) {
    if (id.node == ctx.self_id) {
        return local_task_get_anchor(id, is_ready);
    } else {
        return (i64)get_remote_task_result(id, RequestInfoType_Anchor, is_ready);
    }
}
// result of calc
Stat *task_get_stat(TaskId id, i32 *is_ready) {
    if (id.node == ctx.self_id) {
        return local_task_get_stat(id, is_ready);
    } else {
        return (Stat *)get_remote_task_result(id, RequestInfoType_Stat, is_ready);
    }
}
// get data. op_id can be InvalidOperation in some cases - but that is not error.
DataTaskResult *task_get_data(TaskId id, i32 *is_ready) {
    if (id.node == ctx.self_id) {
        return local_task_get_data(id, is_ready);
    } else {
        return (DataTaskResult *)get_remote_task_result(id, RequestInfoType_Data, is_ready);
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
