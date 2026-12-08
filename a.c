#include <stdio.h>
#define STB_DS_IMPLEMENTATION
#include "external/stb_ds.h"
#include <time.h>
#include <threads.h>
#include <ctype.h>

#define BESTASSERT_IMPLEMENTATION
#include <bestassert.h>
#include <mp.h>

#include <api.h>


STRUCT (GetTextArgs) {
    OperationId op;
    Range range;
};

STRUCT (GetTextStat) {
    i64 data_count;
    ReferenceSegment data[];
};

STRUCT (ResolveAnchorArgs) {
    OperationId op;
    AnchorId base;
    AnchorId request;
};



void start_term(int);

void unref_stat(StatisticId stat_id, Stat *res) {
    const IStatistic *ist = get_statistic_type(stat_id);
    ist->unref(&res, 1);
}

int main(int argc, char **argv) {    
    // init subsystems
    CoreConfig *cfg = config_start();
    config_add_str(cfg, "module.path", "./test/native/native.dll");
    config_add_int(cfg, "net.idle_timeout_ms", 60000);
    int port = -1;
    if (argc == 2) {
        port = atoi(argv[1]);
        config_add_int(cfg, "network.run", 1);
        config_add_int(cfg, "net.port", port);
    } else {
        config_add_int(cfg, "net.port", 1234);
    }
    init_systems(cfg);

    mp_sleep(T_SEC(1));

    NetworkNode peers[128];
    u64 peers_count = network_list(peers, sizeof(peers)/sizeof(*peers));

    printf("CONNECTED TO %lld:\n", peers_count);
    for (u64 i = 0; i < peers_count; ++i) {
        printf("peer[%lld] = id:%lld\n", i, peers[i]);
    }
    printf("\n");

    OperationId opid = create_operation(0xAB0BA, NULL, 0);
    assert(opid != InvalidOperation);

    printf("opid = %lld\n", opid);

    Operation op;
    i32 res2 = get_operation(opid, &op);
    assert(res2 == GET_OPERATION_SUCCESS);
    const IOperation *iop = get_operation_type(op.type);
    assert(iop);

    RangeTask data[8];
    i64 res3 = iop->decompose(op.self, &(Range){{1, 1}, {2, -1}}, data, 8);
    assert(res3 > 0);

    for (int i = 0; i < res3; ++i) {
        if (data[i].op == InvalidOperation) {
            u64 siz = data[i].seg.size;
            const byte *txt = data[i].seg.data;
            printf("res[%d] = <%.*s>\n", i, (int)siz, (const char *)txt);
        } else {
            printf("res[%d] = [REF: op=%lld range=%lld %lld : %lld %lld]\n",
                    i, data[i].ref.op, data[i].ref.range.l.anchor, data[i].ref.range.l.offset, data[i].ref.range.r.anchor, data[i].ref.range.r.offset);
        }
    }

    printf("raw api completed.\n");

    GetTextArgs get0 = {
        .op = opid,
        .range = {{1, 0}, {2, 0}},
    };

    ResolveAnchorArgs get1 = {
        .op = opid,
        .base = 1,
        .request = 2,
    };
    
    GetTextArgs get2 = {
        .op = opid,
        .range = {{1, 1}, {1, 4}},
    };

    RequestInfo rq[3] = {
        {
            .request_type = 0xBAD,
            .args_size = sizeof(GetTextArgs),
            .args_ptr = &get0,
        },
        {
            .request_type = 0xF00D,
            .args_size = sizeof(GetTextArgs),
            .args_ptr = &get1,
        },
        {
            .request_type = 0xBAD,
            .args_size = sizeof(GetTextArgs),
            .args_ptr = &get2,
        },
    };

    TaskId tsk[3];

    printf("Self id: %lld\n", network_get_self());
    network_run(network_get_self(), tsk, rq, 3);
    assert(IsValidTask(tsk[0]));
    assert(IsValidTask(tsk[1]));
    assert(IsValidTask(tsk[2]));

    printf("Tasks runned\n");

    struct timespec duration = { .tv_sec = 0, .tv_nsec = 10000000 }; // 10 ms

    Stat *r0, *r1, *r2;
    int is_ready;
    printf("wait for d0\n");
    do { r0 = task_get_result(tsk[0], &is_ready); thrd_sleep(&duration, NULL); } while (!is_ready);
    printf("wait for a1\n");
    do { r1 = task_get_result(tsk[1], &is_ready); thrd_sleep(&duration, NULL); } while (!is_ready);
    printf("wait for d2\n");
    do { r2 = task_get_result(tsk[2], &is_ready); thrd_sleep(&duration, NULL); } while (!is_ready);
    printf("all data collected\n");

    GetTextStat *d0 = r0;
    i64 a1 = (i64)r1;
    GetTextStat *d2 = r2;

    printf("RES #0\n");
    for (int i = 0; i < d0->data_count; ++i) {
        printf("Task0[%d] = <%.*s> from op=%lld\n", i, (int)d0->data[i].seg.size, (char *)d0->data[i].seg.data, d0->data[i].op);
    }
    printf("RES #1\n");
    printf("Task1 anchor offset is %lld\n", a1);
    printf("RES #2\n");
    for (int i = 0; i < d2->data_count; ++i) {
        printf("Task2[%d] = <%.*s> from op=%lld\n", i, (int)d2->data[i].seg.size, (char *)d2->data[i].seg.data, d2->data[i].op);
    }

    unref_stat(0xBAD, r0);
    unref_stat(0xF00D, r1);
    unref_stat(0xBAD, r2);

    printf("Op api completed\n");

    network_quit();

    return 0;
}

