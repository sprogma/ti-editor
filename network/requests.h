#ifndef REQUESTS_H
#define REQUESTS_H


#include <api.h>

#define REQUEST(X) typedef struct X X; struct __attribute__((packed, __may_alias__)) X
#define CONTROL_STREAM
#define ANSWER_MASK (0x80000000u)

enum {
    GET_OPERATION_BY_ID,
    SHARE_STATISTIC,
    START_TASK,
    UPDATE_TASK_RESULT,
};

REQUEST (RequestHeader) {
    u32 request_type;
};

CONTROL_STREAM REQUEST (RequestGetOperationById) {
    RequestHeader;
    Guid guid;

    OperationId op_id;
};

REQUEST (AnswerGetOperationById) {
    RequestHeader;
    Guid guid;

    OperationTypeId tid;
    OperationId op_id;
    u64 data_size;
    byte data[];
};

CONTROL_STREAM REQUEST (RequestShareStatistic) {
    RequestHeader;

    PeerStat stat;
};

REQUEST (RequestStartTask) { // TODO: move to new stream if size is big
    RequestHeader;
    Guid guid;

    NetworkNode to_node;

    TaskId proxy; // task id on 'from_node', to set result into
    RequestInfo info; // TODO: pack data, instead of union
    byte data[]; // buffer for offsets inside 'info'
};

CONTROL_STREAM REQUEST (AnswerStartTask) {
    RequestHeader;
    Guid guid;

    TaskId task; // from 'proxy' field of RequestStartTask
    TaskId new_remote; // new started remote task
};

CONTROL_STREAM REQUEST (RequestUpdateTaskResult) {
    RequestHeader;
    Guid guid;

    TaskId task; // from 'proxy' field of RequestStartTask
    TaskId remote_task; // 'remote' task id, to which send ack
    RequestInfoType result_type;
    byte data[];
};

REQUEST (AnswerRequestUpdateTaskResult) {
    RequestHeader;
    Guid guid;

    TaskId ack_task; // 'remote' task id which now could be freed [result was copied]
};

#endif // REQUESTS_H
