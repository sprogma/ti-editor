#include "network_impl.h"
#include "requests.h"

#include <ds.h>
#include <mp.h>
#include <api.h>
#include <bestassert.h>
#include <random.h>
#include <scheduler.h>

#define ctx network_ctx

#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>

void net_log(const char *format, ...) {
    va_list args;
    va_start(args, format);
    vfprintf(stdout, format, args);
    fprintf(stdout, "\n");
    va_end(args);
    fflush(stdout);
}

void on_incoming_message(Channel *ch, const byte *data, u32 len) {
    Peer *peer = ch->peer;

    RequestHeader *header = (void *)data;

    char v[128];
    sprintf(v, "[%s:%hu/%llx]", peer->addr.direct.ip, peer->addr.direct.port, (u64)ch);

    switch (header->request_type) {
        case GET_OPERATION_BY_ID: {
            RequestGetOperationById *msg = (void *)data;
            if (has_or_remember_guid(msg->guid)) {
                return;
            }

            net_log("%s:GET_OPERATION_BY_ID id=%llu", v, msg->op_id);
            // check if operation exists locally
            Operation op;
            i32 res = get_operation_no_load(msg->op_id, &op);
            if (res == GET_OPERATION_SUCCESS) {
                const IOperation *iop = get_operation_type(op.type);
                assert(iop);

                u64 buffer_size = 1024;
                void *buffer = malloc(buffer_size);
                AnswerGetOperationById *ans = buffer;
                u64 used = iop->serialize(op.self, ans->data, buffer_size - sizeof(*ans));
                if (used > buffer_size - sizeof(*ans)) {
                    free(buffer);
                    buffer_size = used + sizeof(*ans);
                    buffer = malloc(buffer_size);
                    used = iop->serialize(op.self, ans->data, buffer_size - sizeof(*ans));
                    assert(used == buffer_size - sizeof(*ans));
                }
                ans->request_type = GET_OPERATION_BY_ID | ANSWER_MASK,
                random_bytes(&ans->guid, sizeof(ans->guid));
                ans->tid = op.type,
                ans->op_id = msg->op_id,
                ans->data_size = used;

                has_or_remember_guid(ans->guid);

                send_to_peer(peer, (byte *)ans, sizeof(*ans) + ans->data_size, false);
                net_log("%s:GET_OPERATION_BY_ID id=%llu [answered]: size=%lld", v, msg->op_id, sizeof(ans) + ans->data_size);
                free(buffer);
            } else {
                rwl_write(&ctx.operation_lock);
                i64 pos = hmgeti(ctx.operation_events, msg->op_id);
                if (pos == -1) {
                    hmput(ctx.operation_events, msg->op_id, NULL);
                    pos = hmlen(ctx.operation_events) - 1;
                }
                arrput(ctx.operation_events[pos].value, (OperationEvent){.target = peer->id});
                rwl_unwrite(&ctx.operation_lock);
                net_log("%s:GET_OPERATION_BY_ID id=%llu [rerequest it]", v, msg->op_id);
                send_request_operation(msg->op_id, msg->guid.value);
            }
        } break;
        case GET_OPERATION_BY_ID | ANSWER_MASK: {
            AnswerGetOperationById *msg = (void *)data;
            if (has_or_remember_guid(msg->guid)) {
                return;
            }

            net_log("%s:GET_OPERATION_BY_ID:ANSWER type=%llu id=%llu size=%llu", v, msg->tid, msg->op_id, msg->data_size);
            OperationEvent *events;

            rwl_write(&ctx.operation_lock);
            i64 pos = hmgeti(ctx.operation_events, msg->op_id);
            if (pos != -1) {
                events = ctx.operation_events[pos].value;
                hmdel(ctx.operation_events, msg->op_id);
            }
            hmdel(ctx.operation_events, msg->op_id);
            rwl_unwrite(&ctx.operation_lock);
            if (pos == -1) {
                net_log("%s:GET_OPERATION_BY_ID:ANSWER -> no actions", v);
                return;
            }
            bool already_built = false;
            for (i64 i = 0; i < arrlen(events); ++i) {
                if (events[i].target == ctx.self_id && !already_built) {
                    net_log("%s:GET_OPERATION_BY_ID:ANSWER -> action #%lld = create operation", v, i);
                    build_operation(msg->tid, msg->op_id, msg->data, msg->data_size);
                    already_built = true;
                } else {
                    NetworkNode target = events[i].target;
                    Peer *next_peer = get_peer(target);
                    if (next_peer == NULL) {
                        net_log("%s:GET_OPERATION_BY_ID:ANSWER -> action #%lld = forward to %s:%hu [PEER OUTDATED]", v, i, next_peer->addr.direct.ip, next_peer->addr.direct.port);
                        continue;
                    }
                    Channel *next_ch = open_channel(next_peer, true);
                    if (next_ch == NULL) {
                        net_log("%s:GET_OPERATION_BY_ID:ANSWER -> action #%lld = forward to %s:%hu [CHANNEL CREATION FAILED]", v, i, next_peer->addr.direct.ip, next_peer->addr.direct.port);
                        continue;
                    }
                    net_log("%s:GET_OPERATION_BY_ID:ANSWER -> action #%lld = forwarding to %s:%hu", v, i, next_peer->addr.direct.ip, next_peer->addr.direct.port);
                    channel_send(next_ch, data, len, true);
                }
            }
            arrfree(events);
        } break;
        case SHARE_STATISTIC: {
            RequestShareStatistic *msg = (void *)data;
            peer->stat = msg->stat;
        } break;
        case START_TASK: {
            RequestStartTask *msg = (void *)data;
            if (has_or_remember_guid(msg->guid)) {
                return;
            }

            net_log("%s:START_TASK to_node=%lld proxy_id=%lld:%lld", v, msg->to_node, msg->proxy.node, msg->proxy.id);

            if (msg->to_node == ctx.self_id) {
                // create copy to be fine-aligned
                RequestInfo info = msg->info;
                if (info.request_type == RequestInfoType_Stat) {
                    info.stat.args_ptr = msg->data + info.stat.args_offset;
                }
                // now info is fully prepared local info
                AnswerStartTask ans;
                ans.request_type = START_TASK | ANSWER_MASK;
                random_bytes(&ans.guid, sizeof(ans.guid));
                ans.task = msg->proxy;

                TaskId new_id = InvalidTaskId;
                network_local_run(&new_id, &info, msg->proxy);
                ans.new_remote = new_id; // because ans.new_remote could be unaligned

                send_to_node(ans.task.node, (byte *)&ans, sizeof(ans), true);
            } else {
                // retransmit request without changes
                send_to_node(msg->to_node, data, len, false);
            }
        } break;
        case START_TASK | ANSWER_MASK: {
            AnswerStartTask *msg = (void *)data;
            if (has_or_remember_guid(msg->guid)) {
                return;
            }

            net_log("%s:START_TASK:ANSWER to_node=%lld result_id=%lld:%lld", v, msg->task.node, msg->new_remote.node, msg->new_remote.id);

            if (msg->task.node == ctx.self_id) {
                bind_remote_task(msg->task, msg->new_remote);
            } else {
                // retransmit request without changes
                send_to_node(msg->task.node, data, len, false);
            }
        } break;
        case UPDATE_TASK_RESULT: {
            RequestUpdateTaskResult *msg = (void *)data;
            if (has_or_remember_guid(msg->guid)) {
                return;
            }

            net_log("%s:GET_TASK_RESULT: proxy=%lld:%lld, res_type=%lld", v, msg->task.node, msg->task.id, msg->result_type);

            if (msg->task.node == ctx.self_id) {            
                u64 data_size = len - sizeof(*msg);
                switch (msg->result_type) {
                    case RequestInfoType_Data: {
                        i64 elements_count = data_size / sizeof(ReferenceSegment);
                        // packed structure: header + data in one buffer
                        STRUCT (Layout) { // use for alignment
                            DataTaskResult res;
                            ReferenceSegment data[];
                        };
                        size_t total_size = offsetof(Layout, data) + elements_count * sizeof(ReferenceSegment);
                        struct Layout *mem = malloc(total_size);
                        DataTaskResult *res = &mem->res;
                        res->data = mem->data;
                        res->data_count = elements_count;
                        memcpy(res->data, msg->data, data_size);
                        local_proxy_set_result(msg->task, res);
                    } break;
                    case RequestInfoType_Anchor: {
                        i64 res = 0;
                        assert(data_size == sizeof(res));
                        memcpy(&res, msg->data, data_size);
                        local_proxy_set_result(msg->task, (void *)res);
                    } break;
                    case RequestInfoType_Stat: {
                        Stat *res = malloc(data_size);
                        memcpy(res, msg->data, data_size);
                        local_proxy_set_result(msg->task, res);
                        printf("Not implemented; stats\n");
                        panic();
                    } break;
                }

                // send ACK
                AnswerRequestUpdateTaskResult ans;
                ans.request_type = UPDATE_TASK_RESULT | ANSWER_MASK;
                random_bytes(&ans.guid, sizeof(ans.guid));
                ans.ack_task = msg->remote_task;
            } else {
                send_to_node(msg->task.node, data, len, true);
            }
        } break;
        case UPDATE_TASK_RESULT | ANSWER_MASK: {
            AnswerRequestUpdateTaskResult* msg = (void *)data;
            if (has_or_remember_guid(msg->guid)) {
                return;
            }

            net_log("%s:GET_TASK_RESULT:ANSWER ack_task=%lld:%lld\n", v, msg->ack_task.node, msg->ack_task.id);

            if (msg->ack_task.node == ctx.self_id) {
                // free value inside 'task_update_result' buffer
                
                rwl_write(&ctx.task_update_result_lock);
                i64 pos = hmgeti(ctx.task_update_result, msg->ack_task);
                if (pos != -1) {
                    free(ctx.task_update_result[pos].req);
                }
                hmdel(ctx.task_update_result, msg->ack_task);
                rwl_unwrite(&ctx.task_update_result_lock);

            } else {
                send_to_node(msg->ack_task.node, data, len, true);
            }
        } break;
        default:
            printf("UNHANDLED REQUEST TYPE\n");
            panic();
    }
}

static void remember_guid(const Guid *guid) {
    hmputs(ctx.guid_set, (struct GuidKey){ *guid });
    u64 len = ctx.guid_buffer_size;
    // reallocate buffer
    if (ctx.guid_buffer_head - ctx.guid_buffer_tail >= len) {
        i64 new_len = len == 0 ? 1024 : len * 2;
        void *new_buf = malloc(new_len * sizeof(*ctx.guid_buffer));
        i64 tail_idx = len == 0 ? 0 : ctx.guid_buffer_tail % len;
        i64 first_part = len - tail_idx;
        memcpy(new_buf, ctx.guid_buffer + tail_idx, first_part * sizeof(*ctx.guid_buffer));
        if (tail_idx > 0) {
            memcpy((char *)new_buf + first_part * sizeof(*ctx.guid_buffer), ctx.guid_buffer, tail_idx * sizeof(*ctx.guid_buffer));
        }
        free(ctx.guid_buffer);
        ctx.guid_buffer = new_buf;
        ctx.guid_buffer_size = new_len;
        ctx.guid_buffer_tail = 0;
        ctx.guid_buffer_head = len;
    }

    Time now = get_time();
    assert(ctx.guid_buffer_size != 0);
    i64 head = ctx.guid_buffer_head % ctx.guid_buffer_size;
    ctx.guid_buffer[head].expires = now + ctx.guid_expiration_period;
    ctx.guid_buffer[head].guid = *guid;
    ctx.guid_buffer_head++;
}

bool has_or_remember_guid(Guid guid) {
    rwl_write(&ctx.guid_lock);
    Time now = get_time();

    i64 len = ctx.guid_buffer_size;
    if (len != 0) {
        i64 tail = ctx.guid_buffer_tail % len;
        while (ctx.guid_buffer_tail < ctx.guid_buffer_head && ctx.guid_buffer[tail].expires < now) {
            hmdel(ctx.guid_set, ctx.guid_buffer[tail].guid);
            tail = tail + 1 >= len ? 0 : tail + 1;
            ctx.guid_buffer_tail++;
        }
    }

    i64 res = hmgeti(ctx.guid_set, guid);
    if (res == -1) {
        remember_guid(&guid);
    }

    rwl_unwrite(&ctx.guid_lock);
    return res != -1;
}

