#ifndef NETWORK_H
#define NETWORK_H

#include <api.h>
#include <ds.h>
#include <mp.h>

i32 init_network_subsystem(CoreConfig *cfg);

// TODO: add hook via callback argument
//       [or add check for waiting tasks inside deserialize_operation]
void request_operation(OperationId op_id);

// used in scheduler to rerequest ID for proxy nodes
void network_send_run_request(NetworkNode node, void *req, u64 req_size);

// is called from scheduler, when task with nonempty proxy id is finished.
void network_on_ready_result_with_proxy(TaskId id, TaskId proxy, RequestInfoType result_type);

void network_tasks_worker_thread(void *arg);

#endif // NETWORK_H
