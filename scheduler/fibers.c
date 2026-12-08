#include "fibers_impl.h"

#include <mp.h>
#include <bestassert.h>

static void internal_fiber_init(FiberInfo *f, void *stack_mem, size_t stack_size, TaskFunction fn, void *arg) {
    uintptr_t top = ((uintptr_t)stack_mem + stack_size) & ~0xFULL;
    u64 *sp = (u64 *)top;

#ifdef _WIN32
    sp -= 4;                   // shadow space
#endif
    *(--sp) = (u64)internal_fiber_on_return_jump; // ret for fn()
    *(--sp) = (u64)internal_fiber_start;     // ret for fiber_resume()

#ifdef _WIN32
    *(--sp) = 0;               // rbp
    *(--sp) = 0;               // rbx
    *(--sp) = 0;               // rdi
    *(--sp) = 0;               // rsi
    *(--sp) = (u64)fn;         // r12
    *(--sp) = (u64)arg;        // r13
    *(--sp) = 0;               // r14
    *(--sp) = 0;               // r15
    *(--sp) = top;             // TEB StackBase
    *(--sp) = (u64)stack_mem;  // TEB StackLimit
    sp -= 20;                  // xmm6-xmm15
#else
    *(--sp) = 0;               // rbp
    *(--sp) = 0;               // rbx
    *(--sp) = (u64)fn;         // r12
    *(--sp) = (u64)arg;        // r13
    *(--sp) = 0;               // r14
    *(--sp) = 0;               // r15
#endif

    f->rsp = sp;
}


// ---- external methods ---------------------------------

void *fiber_allocate_stack(u64 size) {
    if (size < 2 * STACK_PAGE_SIZE) {
        size = 2 * STACK_PAGE_SIZE;
    }

    size = (size + STACK_PAGE_SIZE - 1) & ~((u64)STACK_PAGE_SIZE - 1);

#ifdef _WIN32
    void *mem = VirtualAlloc(NULL, (SIZE_T)size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!mem) {
        return NULL;
    }

    DWORD old_protect = 0;
    if (!VirtualProtect(mem, STACK_PAGE_SIZE, PAGE_READWRITE | PAGE_GUARD, &old_protect)) {
        VirtualFree(mem, 0, MEM_RELEASE);
        return NULL;
    }

    return mem;
#else
    void *mem = mmap(NULL, (size_t)size, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_STACK, -1, 0);
    if (mem == MAP_FAILED) {
        return NULL;
    }

    if (mprotect(mem, STACK_PAGE_SIZE, PROT_NONE) != 0) {
        munmap(mem, (size_t)size);
        return NULL;
    }

    return mem;
#endif
}

// stack_mem = NULLPTR = allocate dynamic stack
i32 fiber_init(FiberInfo *fib, void *stack_mem, size_t stack_size, TaskFunction fn, void *arg) {
    atomic_init(&fib->pending_cancellation, 0);

    if (stack_mem == NULL) {
        if (stack_size == 0) {
            stack_size = 64 * STACK_PAGE_SIZE;
        }
        stack_mem = fiber_allocate_stack(stack_size);
        if (stack_mem == NULL) {
            fib->stack_base = NULL;
            fib->stack_size = 0;
            return 1;
        }
        fib->stack_base = stack_mem;
        fib->stack_size = stack_size;
    } else {
        fib->stack_base = NULL;
        fib->stack_size = 0;
    }

    if (stack_mem == NULL || stack_size <= 128) {
        return 1;
    }

    internal_fiber_init(fib, stack_mem, stack_size, fn, arg);

    return 0;
}



void fiber_deinit(FiberInfo *fib) {
    if (fib->stack_base) {
#ifdef _WIN32
        VirtualFree(fib->stack_base, 0, MEM_RELEASE);
#else
        munmap(fib->stack_base, fib->stack_size);
#endif
    }
}

void fiber_cancel(FiberInfo *fib, u64 cancel_code) {
    atomic_store_explicit(&fib->pending_cancellation, cancel_code, memory_order_release);
}
