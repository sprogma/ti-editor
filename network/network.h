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

#endif // NETWORK_H
