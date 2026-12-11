#include "config_impl.h"

#include <bestassert.h>
#include <mp.h>
#include <print.h>
#include <api.h>
#include <operations.h>
#include <network.h>
#include <scheduler.h>
#include <random.h>
#include <loader.h>


i32 init_systems(CoreConfig *cfg) {
    // simple init
    init_mp_subsystem();

    init_task_subsystem();

    u64 prefix;
    random_bytes(&prefix, sizeof(prefix));
    init_operation_subsystem((prefix << OPERATION_PREFIX_SHIFT) >> OPERATION_PREFIX_SHIFT, 0);

    init_network_subsystem(cfg);

    // load all modules
    const char **modules = get_str(cfg, "module.path");
    log("got list of %lld modules to load\n", arrlen(modules));
    for (int i = 0; i < arrlen(modules); ++i) {
        log("loading module from <%s>\n", modules[i]);
        if (load_module(modules[i]) != 0) {
            printf("got error while loading <%s>\n", modules[i]);
            panic();
        }
    }

    // populate thread pools
    for (int i = 0; i < 6; ++i) {
        thread_t tid;
        i32 res = thread_create(&tid, worker_thread, NULL);
        assert(res == 0);
    }
    {
        thread_t tid;
        i32 res = thread_create(&tid, remote_sender_worker_thread, NULL);
        assert(res == 0);
    }
    {
        thread_t tid;
        i32 res = thread_create(&tid, network_tasks_worker_thread, NULL);
        assert(res == 0);
    }

    config_free(cfg);

    return 0;
}
