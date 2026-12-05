#ifndef SCHEDULERS_H
#define SCHEDULERS_H

#include <api.h>

typedef void *(*TaskFunction)(void *);

void init_task_subsystem();

void worker_thread(void *arg);
void remote_sender_worker_thread(void *arg);

TaskId start_local_task(TaskFunction fn, void *arg, i64 priority, TaskId proxy_id, RequestInfoType task_type);
void stop_local_task(TaskId id, u64 code);

// local proxy for pending networking
// to start remote task you need to use start_proxy, generate request, and init task using init_remote_task.
// remote_proxy_id is normally to be InvalidTaskId, it may be used only to create chains of proxy [TODO:]
TaskId start_proxy();
void init_remote_task(TaskId allocated_proxy_id, NetworkNode node, void *request, u64 request_size, TaskId remote_proxy_id, RequestInfoType task_type);
void bind_remote_task(TaskId proxy, TaskId remote);
void local_proxy_set_result(TaskId id, void *res);

void *local_task_get_result_generic(TaskId id, i32 *is_ready);
i64 local_task_get_anchor(TaskId id, i32 *is_ready);
Stat *local_task_get_stat(TaskId id, i32 *is_ready);
DataTaskResult *local_task_get_data(TaskId id, i32 *is_ready);

// !!! NOT UNREFS remote segments (InvalidOperation) -> so could be used to free only local results
void local_task_unref_segment(DataTaskResult *result);

#endif // SCHEDULERS_H
