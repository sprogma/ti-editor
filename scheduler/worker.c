#include "fibers_impl.h"

#include <mp.h>
#include <bestassert.h>
#include <network.h>

_Thread_local WorkerContext tls_worker;

#define GEN_MASK 0xFFFFFFFFull
#define GEN(x) ((x).id & GEN_MASK)
#define CELL(x) ((x).id >> 32)

#define REQ_BUF_TAKEN ((void *)1)

static inline TaskId task_id_make(u64 network_node, u32 cell, u32 gen) {
    return (TaskId){ .node = network_node, .id = (((u64)cell) << 32) | gen };
}

STRUCT (Task) {
    _Atomic TaskStateType state;
    _Atomic (void *) result;

    // telemetry
    _Atomic Time t_start_time;
    _Atomic Time t_last_event_time; // last 'start running' or 'start waiting' time
    _Atomic Time t_execution_self;
    _Atomic Time t_execution_wait;

    // proxy is allowed for all types of tasks
    TaskId proxy_id;
    RequestInfoType type;

    union {
        struct {
            FiberInfo *fiber;
            i64 priority;

            WaitMode wait_mode;
            TaskId *wait_array;
            u64 wait_count;
        } local;
        struct {
            NetworkNode node;
            TaskId ref_id;
            Time last_send_time;
            u64 retry_count;
            _Atomic (void *) req_data;
            u64 req_size;
        } remote;
    };
};

typedef union {
    Task task;
    i64 next_free;
} TaskItem;

static struct {

    rwlock lock;

    TaskItem *tasks;
    u32 *generations;
    i64 free_head;

    i64 tasks_count;
    i64 tasks_alloc;

    TaskId *queue;
    i64 queue_count;
    i64 queue_alloc;
    i64 queue_head;
    i64 queue_tail;

    TaskId *pending;
    i64 pending_count;
    i64 pending_alloc;


    rwlock remote_lock;
    TaskId *remote;

    // telemetry
    _Atomic Time t_idle;
} ctx;


void init_task_subsystem() {
    rwl_init(&ctx.lock);
    rwl_write(&ctx.lock);

    { // tasks list
        ctx.tasks_alloc = 32 * 1024; // TODO: dynamic reallocation, less default
        ctx.tasks_count = 0;
        ctx.tasks = malloc(sizeof(*ctx.tasks) * ctx.tasks_alloc);
        ctx.generations = malloc(sizeof(*ctx.generations) * ctx.tasks_alloc);
        memset(ctx.generations, 0, sizeof(*ctx.generations) * ctx.tasks_alloc);

        i64 *writeback = &ctx.free_head;
        for (i64 i = 0; i < ctx.tasks_alloc; ++i) {
            *writeback = i;
            writeback = &ctx.tasks[i].next_free;
        }
        *writeback = -1;
    }

    { // queue
        ctx.queue_alloc = 32 * 1024;
        ctx.queue_head = 0;
        ctx.queue_tail = 0;
        ctx.queue = malloc(sizeof(*ctx.queue) * ctx.queue_alloc);
    }

    { // pending
        ctx.pending_alloc = 32 * 1024;
        ctx.pending_count = 0;
        ctx.pending = malloc(sizeof(*ctx.pending) * ctx.pending_alloc);
    }

    { // remote_lock
        rwl_init(&ctx.remote_lock);
        ctx.remote = NULL;
    }

    rwl_unwrite(&ctx.lock);
}

static TaskId alloc_task(i64 priority) {
    rwl_write(&ctx.lock);

    i64 cell = ctx.free_head;
    assert(cell < ctx.tasks_alloc);
    if (cell == -1) {
        // TODO: realloc ctx.tasks up
        panic();
    }
    ctx.free_head = ctx.tasks[cell].next_free;
    assert(ctx.free_head < ctx.tasks_alloc);
    u64 gen = ctx.generations[cell];
    assert(gen == (u32)gen);

    rwl_unwrite(&ctx.lock);

    return task_id_make(network_get_self(), cell, gen);
}

static void free_task(TaskId id) {
    printf("Task %lld:%lld was deallocated\n", id.node, id.id);
    rwl_write(&ctx.lock);
    i64 cell = CELL(id);
    assert(cell < ctx.tasks_alloc);
    assert(GEN(id) == ctx.generations[cell]);
    ctx.generations[cell]++;
    ctx.tasks[cell].next_free = ctx.free_head;
    ctx.free_head = cell;
    assert(ctx.free_head < ctx.tasks_alloc);
    rwl_unwrite(&ctx.lock);
}

static void enqueue_task(TaskId id) {
    rwl_write(&ctx.lock);

    if (ctx.queue_count == ctx.queue_alloc) {
        // TODO: realloc queue up
        panic();
    }
    ctx.queue_count++;
    i64 pos = ctx.queue_head;
    ctx.queue_head = (ctx.queue_head + 1) % ctx.queue_alloc;
    ctx.queue[pos] = id;

    rwl_unwrite(&ctx.lock);
}

TaskId start_local_task(TaskFunction fn, void *arg, i64 priority, TaskId proxy_id, RequestInfoType task_type) {
    TaskId id = alloc_task(priority);

    rwl_read(&ctx.lock);

    Time now = get_time();

    Task *task = &ctx.tasks[CELL(id)].task;
    *task = (Task) {
        .state = TaskStateType_RunningLocal,
        .result = NULL,
        .t_start_time = now,
        .t_last_event_time = now,
        .t_execution_self = 0,
        .t_execution_wait = 0,
        .proxy_id = proxy_id,
        .local = {
            .fiber = malloc(sizeof(*task->local.fiber)),
            .priority = priority,
            .wait_mode = WaitMode_None,
        }
    };
    i32 res = fiber_init(task->
    local.fiber, NULL, 0, fn, arg);
    assert(res == 0);

    rwl_unread(&ctx.lock);

    enqueue_task(id);
    printf("Task %lld:%lld was started\n", id.node, id.id);

    return id;
}

TaskId start_proxy() {
    return alloc_task(0);
}

void init_remote_task(TaskId allocated_proxy_id, NetworkNode node, void *request, u64 request_size, TaskId remote_proxy_id, RequestInfoType task_type) {
    rwl_read(&ctx.lock);

    Time now = get_time();

    assert(ctx.generations[CELL(allocated_proxy_id)] == GEN(allocated_proxy_id));

    Task *task = &ctx.tasks[CELL(allocated_proxy_id)].task;
    *task = (Task) {
        .state = TaskStateType_StartingRemote,
        .result = NULL,
        .t_start_time = now,
        .t_last_event_time = now,
        .t_execution_self = 0,
        .t_execution_wait = 0,
        .proxy_id = remote_proxy_id,
        .type = task_type,
        .remote = {
            .ref_id = InvalidTaskId,
            .node = node,
            .last_send_time = now,
            .retry_count = 10,
            .req_data = request,
            .req_size = request_size,
        }
    };

    rwl_unread(&ctx.lock);
    
    rwl_write(&ctx.remote_lock);
    arrput(ctx.remote, allocated_proxy_id);
    rwl_unwrite(&ctx.remote_lock);

    printf("Task %lld:%lld is pending from node %lld\n", allocated_proxy_id.node, allocated_proxy_id.id, node);
}

void bind_remote_task(TaskId proxy, TaskId remote) {
    rwl_read(&ctx.lock);

    if (ctx.generations[CELL(proxy)] != GEN(proxy)) {
        rwl_unread(&ctx.lock);
        return;
    }

    Task *task = &ctx.tasks[CELL(proxy)].task;

    assert(task->remote.node == remote.node);

    atomic_store_explicit(&task->state, TaskStateType_RunningRemote, memory_order_release);
    task->remote.ref_id = remote;
    
    void *old_req = atomic_exchange_explicit(&task->remote.req_data, NULL, memory_order_acquire);
    if (old_req && old_req != REQ_BUF_TAKEN) {
        free(old_req);
    }    

    rwl_unread(&ctx.lock);
}

void local_proxy_set_result(TaskId id, void *res) {
    rwl_read(&ctx.lock);

    if (ctx.generations[CELL(id)] != GEN(id)) {
        free(res);
        rwl_unread(&ctx.lock);
        return;
    }

    Task *task = &ctx.tasks[CELL(id)].task;

    void *expected_res = NULL;
    if (atomic_compare_exchange_strong_explicit(&task->result, &expected_res, res, memory_order_release, memory_order_relaxed))
    {     
        void *old_req = atomic_exchange_explicit(&task->remote.req_data, NULL, memory_order_acquire);
        if (old_req && old_req != REQ_BUF_TAKEN) {
            free(old_req);
        }
        
        atomic_store_explicit(&task->state, TaskStateType_Finished, memory_order_release);
    } else {
        free(res);
    }

    rwl_unread(&ctx.lock);
}



void stop_local_task(TaskId id, u64 code) {
    assert(code != 0);

    rwl_read(&ctx.lock);

    i64 cell = CELL(id);
    if (ctx.generations[cell] == GEN(id)) {
        Task *task = &ctx.tasks[cell].task;
        fiber_cancel(task->local.fiber, code);
    }

    rwl_unread(&ctx.lock);
}


static void scheduler_next_fiber(TaskId *out_id, FiberInfo **out_fib) {
    FiberInfo *fib = NULL;
    TaskId id = InvalidTaskId;

    rwl_write(&ctx.lock);

    if (ctx.queue_count != 0) {
        i64 pos = ctx.queue_tail;
        ctx.queue_tail = (ctx.queue_tail + 1) % ctx.queue_alloc;
        ctx.queue_count--;

        id = ctx.queue[pos];
        ctx.queue[pos] = InvalidTaskId;

        i64 cell = CELL(id);
        assert(ctx.generations[cell] == GEN(id));

        fib = ctx.tasks[cell].task.local.fiber;

        Time now = get_time();
        Time prev_event = atomic_exchange_explicit(&ctx.tasks[cell].task.t_last_event_time, now, memory_order_relaxed);
        atomic_fetch_add_explicit(&ctx.tasks[cell].task.t_execution_wait, now - prev_event, memory_order_relaxed);
    }

    rwl_unwrite(&ctx.lock);

    if (IsValidTask(id)) {
        printf("task %lld:%lld was scheduled\n", id.node, id.id);
    }

    *out_fib = fib;
    *out_id = id;
}

static void init_next_task(TaskId id, FiberInfo *next) {
    assert(IsValidTask(id));
    assert(next != NULL);
    assert(!IsValidTask(tls_worker.current_id));
    tls_worker.wait_mode = WaitMode_None;
    tls_worker.current_id = id;
    tls_worker.current = next;
}

static void suspend_current_task() {
    if (tls_worker.wait_mode == WaitMode_None) {
        enqueue_task(tls_worker.current_id);
    } else {
        TaskId id = tls_worker.current_id;
        // FiberInfo *fib = tls_worker.current;

        rwl_write(&ctx.lock);

        assert(ctx.generations[CELL(id)] == GEN(id)); // cannot suspend dead task

        Task *task = &ctx.tasks[CELL(id)].task;
        task->local.wait_mode = tls_worker.wait_mode;
        task->local.wait_array = tls_worker.wait_array;
        task->local.wait_count = tls_worker.wait_count;

        i64 pending_pos = ctx.pending_count++;
        ctx.pending[pending_pos] = id;

        rwl_unwrite(&ctx.lock);
    }
    tls_worker.wait_mode = WaitMode_None;
    tls_worker.current_id = InvalidTaskId;
}


void internal_fiber_on_return_c(void *res) {
    // fiber was finished
    assert(IsValidTask(tls_worker.current_id));

    rwl_read(&ctx.lock);
    i64 current_cell = CELL(tls_worker.current_id);
    Task *task = &ctx.tasks[current_cell].task;
    task->local.fiber = NULL;
    TaskId proxy = task->proxy_id;
    RequestInfoType task_type = task->type;
    atomic_store_explicit(&task->result, res, memory_order_relaxed);
    atomic_store_explicit(&task->state, TaskStateType_Finished, memory_order_release);
    tls_worker.finish_current = true;
    rwl_unread(&ctx.lock);

    printf("Task %lld:%lld was finished [proxy = %lld:%lld]\n", tls_worker.current_id.node, tls_worker.current_id.id, proxy.node, proxy.id);

    if (IsValidTask(proxy)) {
        network_on_ready_result_with_proxy(tls_worker.current_id, proxy, task_type);
    }

    tls_worker.current_id = InvalidTaskId;

    internal_fiber_exit(&tls_worker);
}

static void worker_loop(void) {
    assert(!IsValidTask(tls_worker.current_id));
    if (tls_worker.finish_current) {
        assert(tls_worker.current != NULL);
        fiber_deinit(tls_worker.current);
        free(tls_worker.current);
    }
    // entry for all fiber suspends, etc.
    while (1) {
        // find next task
        FiberInfo *next;
        TaskId id;
        scheduler_next_fiber(&id, &next);
        if (IsValidTask(id)) {
            init_next_task(id, next);
            internal_fiber_resume(next->rsp);
        } else {
            Time t1 = get_time();
            mp_sleep(T_MS(10));
            Time t2 = get_time();
            atomic_fetch_add_explicit(&ctx.t_idle, t2 - t1, memory_order_relaxed);
        }
    }
}

void worker_thread(void *arg) {
    // TODO: pass config via args
    (void)arg;

    u64 rsp = (u64)__builtin_frame_address(0);
    tls_worker.rsp = (void *)((rsp & ~0xFULL) - 8); // add space as for ret address
    tls_worker.loop = worker_loop;
#ifdef _WIN32
    tls_worker.stack_base  = (void *)__readgsqword(0x08);
    tls_worker.stack_limit = (void *)__readgsqword(0x10);
#endif
    tls_worker.wait_mode = WaitMode_None;
    tls_worker.current_id = InvalidTaskId;
    worker_loop();
}


#define REMOTE_RETRY_BUDGET 64

void check_and_send_remote_retry(Time timeout) {
    Time now = get_time();
    
    TaskId to_retry[REMOTE_RETRY_BUDGET];
    i64 retry_count = 0;

    // filter tasks, move waiting for retry to "to_retry" and delete ready tasks
    rwl_write(&ctx.remote_lock);
    rwl_read(&ctx.lock);

    for (i64 i = 0; i < arrlen(ctx.remote) && retry_count < REMOTE_RETRY_BUDGET; ) {
        TaskId id = ctx.remote[i];
        i64 cell = CELL(id);

        if (ctx.generations[cell] != GEN(id)) {
            arrdelswap(ctx.remote, i);
            continue;
        }
        
        Task *task = &ctx.tasks[cell].task;
        if (atomic_load_explicit(&task->state, memory_order_relaxed) != TaskStateType_StartingRemote) {
            arrdelswap(ctx.remote, i);
            continue;
        }

        if ((now - task->remote.last_send_time) >= timeout) {
            to_retry[retry_count++] = id;
        }

        i++;
    }

    rwl_unread(&ctx.lock);
    rwl_unwrite(&ctx.remote_lock);

    // send retry for selected tasks
    for (i64 i = 0; i < retry_count; i++) {
        TaskId id = to_retry[i];
        i64 cell = CELL(id);

        rwl_read(&ctx.lock);

        if (ctx.generations[cell] != GEN(id)) {
            rwl_unread(&ctx.lock);
            continue;
        }

        Task *task = &ctx.tasks[cell].task;
        if (atomic_load_explicit(&task->state, memory_order_relaxed) != TaskStateType_StartingRemote ||
            (now - task->remote.last_send_time) < timeout) {
            rwl_unread(&ctx.lock);
            continue;
        }

        // capture buffer using non null constant
        void *req = atomic_load_explicit(&task->remote.req_data, memory_order_relaxed);
        if (!req || req == REQ_BUF_TAKEN) {
            rwl_unread(&ctx.lock);
            continue;
        }

        if (!atomic_compare_exchange_strong_explicit(
                &task->remote.req_data, &req, REQ_BUF_TAKEN,
                memory_order_acquire, memory_order_relaxed)) {
            rwl_unread(&ctx.lock);
            continue;
        }

        if (task->remote.retry_count <= 0) {
            atomic_store_explicit(&task->remote.req_data, NULL, memory_order_relaxed);
            rwl_unread(&ctx.lock);
            free(req);
            // TODO: make an 'error' task state
            printf("NO RETRIES LEFT: starting of remote task was finished with error. TODO: make an 'error' task state\n");
            panic();
            continue;
        }
        task->remote.retry_count--;

        u64 req_size = task->remote.req_size;
        NetworkNode node = task->remote.node;

        // send without lock
        rwl_unread(&ctx.lock);

        printf("sending retry for task=%lld:%lld...", id.node, id.id);
        network_send_run_request(node, req, req_size);
        Time send_time = get_time();

        rwl_read(&ctx.lock);
        
        if (ctx.generations[cell] == GEN(id)) {
            Task *current_task = &ctx.tasks[cell].task;
            void *expected = REQ_BUF_TAKEN;
            current_task->remote.last_send_time = send_time;

            if (atomic_compare_exchange_strong_explicit(&current_task->remote.req_data, &expected, req, memory_order_release, memory_order_relaxed)) {
                rwl_unread(&ctx.lock);
                continue;
            }
        }

        // task was bind/ended while we was sending request.
        // simply free buffer, because real buffer is storing REQ_BUF_TAKEN at this time...
        rwl_unread(&ctx.lock);
        free(req);
    }
}


void remote_sender_worker_thread(void *arg) {
    // TODO: pass config via args
    (void)arg;

    Time retry_timeout = T_MS(100);

    while (true) {
        check_and_send_remote_retry(retry_timeout);
        
        // push ready pending tasks, and send requests for pending remote tasks
        
        // TODO: MAKE ANOTHER LOCK FOR PENDING, WHY DOES IT USE WRITE ON ctx.lock ????

        TaskId to_queue[256];
        u64 to_queue_size = 0;

        rwl_write(&ctx.lock);
        
        i32 i = 0;
        while (i < ctx.pending_count) {
            TaskId id = ctx.pending[i];
            i64 cell = CELL(id);

            // if task is ended
            if (ctx.generations[cell] != GEN(id)) {
                ctx.pending[i] = ctx.pending[--ctx.pending_count];
                continue;
            }

            Task *tsk = &ctx.tasks[cell].task;
            if (tsk->local.wait_mode == WaitMode_All){
                while (tsk->local.wait_count > 0) {
                    TaskId dep = tsk->local.wait_array[0];
                    if (ctx.generations[CELL(dep)] != GEN(dep)) {
                        tsk->local.wait_count--;
                        tsk->local.wait_array++;
                    } else {
                        break;
                    }
                }

                if (tsk->local.wait_count == 0) {
                    ctx.pending[i] = ctx.pending[--ctx.pending_count];
                    to_queue[to_queue_size++] = id;
                        if (to_queue_size == ARRLEN(to_queue)) {
                        break;
                    }
                } else {
                    i++;
                }
            } else {
                panic();
            }
        }
        
        rwl_unwrite(&ctx.lock);
        
        mp_sleep(T_MS(50));

        for (u64 i = 0; i < to_queue_size; ++i) {
            enqueue_task(to_queue[i]);
        }
        
    }
}



API_METHOD u64 wait(TaskId *ids, u64 count) {
    FiberInfo *cur_fib = tls_worker.current;
    bool need_switch = false;
    if (ids == NULL || count == 0) {
        tls_worker.wait_mode = WaitMode_None;
        suspend_current_task();
        need_switch = true;
    }

    rwl_read(&ctx.lock);
    for (u64 i = 0; i < count; ++i) {
        if (ctx.generations[CELL(ids[i])] == GEN(ids[i])) {
            rwl_unread(&ctx.lock);

            tls_worker.wait_mode = WaitMode_All;
            tls_worker.wait_array = ids + i;
            tls_worker.wait_count = count - i;
            suspend_current_task();

            need_switch = true;
            break;
        }
    }
    if (!need_switch) {
        rwl_unread(&ctx.lock);
    }

    if (need_switch) {
        // try to swap with waiting task
        TaskId new_id;
        FiberInfo *new_fib;
        scheduler_next_fiber(&new_id, &new_fib);
        if (IsValidTask(new_id)) {
            init_next_task(new_id, new_fib);
            internal_fiber_swap(&cur_fib->rsp, new_fib->rsp);
            return atomic_load_explicit(&tls_worker.current->pending_cancellation, memory_order_relaxed);
        } else {
            internal_fiber_suspend(&cur_fib->rsp, &tls_worker);
            return atomic_load_explicit(&tls_worker.current->pending_cancellation, memory_order_relaxed);
        }
    }

    return atomic_load_explicit(&tls_worker.current->pending_cancellation, memory_order_relaxed);
}

void *local_task_get_result_generic(TaskId id, i32 *is_ready) {
    i64 cell = CELL(id);

    rwl_read(&ctx.lock);

    if (ctx.generations[cell] != GEN(id)) {
        printf("Task id %lld:%lld is invalid\n", id.node, id.id);
        panic();
    }

    Task *task = &ctx.tasks[cell].task;

    TaskStateType expected = TaskStateType_Finished;
    if (!atomic_compare_exchange_strong_explicit(
            &task->state,
            &expected,
            TaskStateType_Consumed,
            memory_order_acquire,
            memory_order_relaxed))
    {
        if (is_ready) *is_ready = 0;
        rwl_unread(&ctx.lock);
        return NULL;
    }

    // here only one thread goes

    void *res = atomic_load_explicit(&task->result, memory_order_relaxed);
    if (is_ready) *is_ready = 1;

    rwl_unread(&ctx.lock);

    free_task(id);
    return res;
}



i64 local_task_get_anchor(TaskId id, i32 *is_ready) { return (i64)local_task_get_result_generic(id, is_ready); }
Stat *local_task_get_stat(TaskId id, i32 *is_ready) { return local_task_get_result_generic(id, is_ready); }
DataTaskResult *local_task_get_data(TaskId id, i32 *is_ready) { return local_task_get_result_generic(id, is_ready); }

// TODO: group segments by type and use batching,
//       and may be extract unref_segment(OperationId op, Segment *seg) to some function...
void local_task_unref_segment(DataTaskResult *result) {
    Operation op;
    for (i64 i = 0; i < result->data_count; ++i) {
        if (result->data[i].op != InvalidOperation) {
            if (get_operation(result->data[i].op, &op) != GET_OPERATION_SUCCESS) {
                panic();
            }
            const IOperation *iop = get_operation_type(op.type);
            iop->unref(op.self, &result->data[i].seg, 1);
        }
    }
}
