// Windows fibers: user-mode threads that the program switches between itself (game job systems are built on them).
// Each fiber has its own guest context and guest stack, and a host stack for the recompiled frames, switched with
// swapcontext. The TEB belongs to the thread, so a fiber resumed on another thread sees that thread's TEB.
#define _XOPEN_SOURCE 700
#define _DARWIN_C_SOURCE
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <ucontext.h>

#include "win32.h"

#define HOST_STACK (8u << 20)
#define GUEST_STACK (1u << 20)
#define FLS_SLOTS 256
// The program reads the first field itself: GetFiberData() is *(void **)GetCurrentFiber(), inlined from gs:[0x20].
typedef struct Fiber {
    u64 data;
    ucontext_t host;
    Ctx *ctx;
    void *host_stack; u8 *guest_stack; size_t guest_size;
    u64 start;
    u64 fls[FLS_SLOTS];
    int converted;                 // made from a thread: stacks belong to the thread
} Fiber;

static __thread Fiber *current;
static __thread u64 thread_fls[FLS_SLOTS];     // used while the thread is not a fiber
static u8 fls_used[FLS_SLOTS];
static pthread_mutex_t fls_lock = PTHREAD_MUTEX_INITIALIZER;

#pragma clang diagnostic ignored "-Wdeprecated-declarations"
// TEB: 0x08 stack base, 0x10 stack limit (__chkstk probes down to it), 0x20 the current fiber
static void enter(Fiber *f, u64 teb) {
    f->ctx->gs_base = teb;
    if (f->guest_stack) { ST64(teb + 0x08, (u64)f->guest_stack + f->guest_size); ST64(teb + 0x10, (u64)f->guest_stack); }
    ST64(teb + 0x20, (u64)f);
}

static __thread Fiber *switching_to;
static void fiber_main(void) {
    Fiber *f = switching_to;
    rt_cur_ctx = f->ctx;
    u64 args[1] = { f->data };
    rt_guest_call(f->ctx, f->start, 1, args);
    rt_exit_thread(0);             // on Windows, returning from a fiber function ends the thread
}

static u64 create_fiber(size_t reserve, u64 start, u64 param) {
    Fiber *f = calloc(1, sizeof *f);
    f->data = param; f->start = start;
    f->guest_size = reserve > GUEST_STACK ? (reserve + 0xFFFF) & ~(size_t)0xFFFF : GUEST_STACK;
    f->guest_stack = mmap(NULL, f->guest_size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    f->host_stack = mmap(NULL, HOST_STACK, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (f->guest_stack == MAP_FAILED || f->host_stack == MAP_FAILED) { free(f); rt_set_last_error(8); return 0; }
    mprotect(f->host_stack, 16384, PROT_NONE);          // overflow faults instead of corrupting a neighbour
    f->ctx = calloc(1, sizeof(Ctx));
    f->ctx->mxcsr = 0x1f80; f->ctx->fcw = 0x27f; f->ctx->r[RSP] = (u64)f->guest_stack + f->guest_size - 0x100;
    getcontext(&f->host);
    f->host.uc_stack.ss_sp = (char *)f->host_stack + 16384; f->host.uc_stack.ss_size = HOST_STACK - 16384;   // makecontext clears it f->host.uc_link = NULL;
    makecontext(&f->host, fiber_main, 0);
    return (u64)f;
}

static u64 convert(Ctx *c, u64 param) {
    if (current) { rt_set_last_error(1280); return 0; }   // ERROR_ALREADY_FIBER
    Fiber *f = calloc(1, sizeof *f);
    f->data = param; f->ctx = c; f->converted = 1;
    f->guest_stack = (u8 *)LD64(c->gs_base + 0x10); f->guest_size = LD64(c->gs_base + 0x08) - LD64(c->gs_base + 0x10);
    memcpy(f->fls, thread_fls, sizeof f->fls);
    current = f;
    ST64(c->gs_base + 0x20, (u64)f);
    return (u64)f;
}

SHIM(ConvertThreadToFiber) { RET(convert(c, A1)); }
SHIM(ConvertThreadToFiberEx) { RET(convert(c, A1)); }
SHIM(ConvertFiberToThread) {
    if (!current || !current->converted) { rt_set_last_error(1281); RET(0); }   // ERROR_ALREADY_THREAD
    memcpy(thread_fls, current->fls, sizeof thread_fls);
    ST64(c->gs_base + 0x20, 0);
    free(current); current = NULL;
    RET(1);
}
SHIM(CreateFiber) { RET(create_fiber(A1, A2, A3)); }                       // (stack size, start, param)
SHIM(CreateFiberEx) { RET(create_fiber(A2 ? A2 : A1, A4, AN(5))); }        // (commit, reserve, flags, start, param)
SHIM(SwitchToFiber) {
    Fiber *from = current, *to = (Fiber *)A1;
    if (!from || !to || from == to) RET(0);
    u64 teb = c->gs_base;
    current = to; switching_to = to;
    enter(to, teb);
    swapcontext(&from->host, &to->host);
    rt_cur_ctx = c;                // back again, possibly on another thread: that thread's `enter` set gs_base
    RET(0);
}
SHIM(DeleteFiber) {
    Fiber *f = (Fiber *)A1;
    if (!f) RET(0);
    if (f == current) rt_exit_thread(0);
    if (!f->converted) { munmap(f->guest_stack, f->guest_size); munmap(f->host_stack, HOST_STACK); free(f->ctx); }
    free(f);
    RET(0);
}
SHIM(IsThreadAFiber) { RET(current != NULL); }

// Fiber-local storage: like thread-local storage, but each fiber has its own values.
static u64 *fiber_values(void) { return current ? current->fls : thread_fls; }
SHIM(FlsAlloc) {
    u32 r = 0xFFFFFFFF;
    pthread_mutex_lock(&fls_lock);
    for (u32 i = 1; i < FLS_SLOTS; i++) if (!fls_used[i]) { fls_used[i] = 1; r = i; fiber_values()[i] = 0; break; }
    pthread_mutex_unlock(&fls_lock);
    RET(r);
}
SHIM(FlsFree) { if ((u32)A1 >= FLS_SLOTS || !fls_used[(u32)A1]) { rt_set_last_error(87); RET(0); } fls_used[(u32)A1] = 0; RET(1); }
SHIM(FlsGetValue) { if ((u32)A1 >= FLS_SLOTS) { rt_set_last_error(87); RET(0); } rt_set_last_error(0); RET(fiber_values()[(u32)A1]); }
SHIM(FlsSetValue) { if ((u32)A1 >= FLS_SLOTS) { rt_set_last_error(87); RET(0); } fiber_values()[(u32)A1] = A2; RET(1); }

const Shim shims_fibers[] = {
#define E(n) { NULL, #n, sh_##n }
    E(ConvertThreadToFiber), E(ConvertThreadToFiberEx), E(ConvertFiberToThread), E(CreateFiber), E(CreateFiberEx),
    E(SwitchToFiber), E(DeleteFiber), E(IsThreadAFiber), E(FlsAlloc), E(FlsFree), E(FlsGetValue), E(FlsSetValue),
    { NULL, NULL, NULL }
};
