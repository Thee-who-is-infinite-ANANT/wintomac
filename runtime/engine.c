// Engine plumbing from kernel32: timer queues, pool work items, registered waits, barriers, I/O with completion
// routines, and a few hints (prefetch, CPU sets) that games pass to the system.
#include <pthread.h>
#include <sched.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include "win32.h"

static u64 call_guest(u64 fn, int n, u64 a, u64 b) {
    u64 args[2] = { a, b };
    return rt_guest_call(rt_foreign_ctx(), fn, n, args);
}

// ---- work items: a pool that grows while all its threads are busy -------------------------------------------
typedef struct Work { struct Work *next; u64 fn, arg; } Work;
static pthread_mutex_t pool_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t pool_cond = PTHREAD_COND_INITIALIZER;
static Work *head, *tail;
static int idle, threads;
static void *worker(void *unused) {
    (void)unused;
    pthread_mutex_lock(&pool_lock);
    for (;;) {
        while (!head) { idle++; pthread_cond_wait(&pool_cond, &pool_lock); idle--; }
        Work *w = head; head = w->next; if (!head) tail = NULL;
        pthread_mutex_unlock(&pool_lock);
        call_guest(w->fn, 1, w->arg, 0);
        free(w);
        pthread_mutex_lock(&pool_lock);
    }
}
static int start_thread(void *(*fn)(void *), void *arg, pthread_t *out) {
    pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setstacksize(&at, 8u << 20);
    pthread_t t; int ok = !pthread_create(&t, &at, fn, arg);
    pthread_attr_destroy(&at);
    if (ok) { if (out) *out = t; else pthread_detach(t); }
    return ok;
}
SHIM(QueueUserWorkItem) {  // (fn, context, flags)
    Work *w = calloc(1, sizeof *w); w->fn = A1; w->arg = A2;
    pthread_mutex_lock(&pool_lock);
    if (tail) tail->next = w; else head = w;
    tail = w;
    if (!idle && threads < 64 && start_thread(worker, NULL, NULL)) threads++;
    pthread_cond_signal(&pool_cond);
    pthread_mutex_unlock(&pool_lock);
    RET(1);
}

// ---- timer-queue timers and registered waits: one thread each, stopped through `cancel` ---------------------
typedef struct Task {
    struct Task *next;
    pthread_t thread;
    u64 cb, arg, object, queue;
    u32 due, period, timeout, flags;
    volatile int cancel, finished;
} Task;
static pthread_mutex_t task_lock = PTHREAD_MUTEX_INITIALIZER;
static Task *tasks;

// 1 if the whole time passed without a cancel
static int nap(Task *t, u32 ms) {
    for (; ms && !t->cancel; ms -= ms < 5 ? ms : 5) usleep((ms < 5 ? ms : 5) * 1000u);
    return !t->cancel;
}
static void *timer_main(void *arg) {
    Task *t = arg;
    if (nap(t, t->due)) do call_guest(t->cb, 2, t->arg, 1); while (t->period && nap(t, t->period));
    t->finished = 1;
    return NULL;
}
static void *wait_main(void *arg) {
    Task *t = arg;
    u64 handle = t->object;
    u32 waited = 0;
    while (!t->cancel) {
        u32 r = rt_wait_handles(1, (u64)&handle, 0, 5);
        if (r == 0xFFFFFFFF) break;
        int timeout = r == 0x102;
        if (timeout) { waited += 5; if (t->timeout == 0xFFFFFFFF || waited < t->timeout) continue; }
        call_guest(t->cb, 2, t->arg, (u64)timeout);
        waited = 0;
        if (t->flags & 8) break;      // WT_EXECUTEONLYONCE
    }
    t->finished = 1;
    return NULL;
}
static Task *start_task(Task init, void *(*fn)(void *)) {
    Task *t = malloc(sizeof *t); *t = init;
    pthread_mutex_lock(&task_lock); t->next = tasks; tasks = t; pthread_mutex_unlock(&task_lock);
    if (!start_thread(fn, t, &t->thread)) t->finished = 1;
    return t;
}
// Removes `t` and frees it; `wait` blocks until its callback has returned.
static int stop_task(u64 h, int wait) {
    pthread_mutex_lock(&task_lock);
    Task **p = &tasks; while (*p && (u64)*p != h) p = &(*p)->next;
    Task *t = *p;
    if (t) *p = t->next;
    pthread_mutex_unlock(&task_lock);
    if (!t) { rt_set_last_error(6); return 0; }
    t->cancel = 1;
    if (pthread_equal(t->thread, pthread_self()) || (!wait && !t->finished)) { pthread_detach(t->thread); return 1; }  // leaked, still in use
    pthread_join(t->thread, NULL);
    free(t);
    return 1;
}
static u64 next_queue = 0x71000000;
SHIM(CreateTimerQueue) { RET(__atomic_add_fetch(&next_queue, 8, __ATOMIC_SEQ_CST)); }
SHIM(CreateTimerQueueTimer) {  // (*timer, queue, callback, parameter, due, period, flags)
    Task *t = start_task((Task){ .cb = A3, .arg = A4, .queue = A2, .due = (u32)AN(5), .period = (u32)AN(6) }, timer_main);
    ST64(A1, (u64)t);
    RET(1);
}
SHIM(DeleteTimerQueueTimer) { RET(stop_task(A2, A3 != 0)); }   // (queue, timer, completion event)
static void stop_queue(u64 queue, int wait) {
    for (;;) {
        pthread_mutex_lock(&task_lock);
        Task *t = tasks; while (t && t->queue != queue) t = t->next;
        pthread_mutex_unlock(&task_lock);
        if (!t) return;
        stop_task((u64)t, wait);
    }
}
SHIM(DeleteTimerQueueEx) { stop_queue(A1, A2 != 0); RET(1); }
SHIM(RegisterWaitForSingleObject) {  // (*wait, object, callback, context, ms, flags)
    Task *t = start_task((Task){ .cb = A3, .arg = A4, .object = A2, .timeout = (u32)AN(5), .flags = (u32)AN(6) }, wait_main);
    ST64(A1, (u64)t);
    RET(1);
}
SHIM(UnregisterWaitEx) { RET(stop_task(A1, A2 != 0)); }
SHIM(UnregisterWait) { RET(stop_task(A1, 0)); }

// ---- synchronisation barriers --------------------------------------------------------------------------------
typedef struct { pthread_mutex_t m; pthread_cond_t c; int total, waiting; u64 generation; } Barrier;
SHIM(InitializeSynchronizationBarrier) {  // (barrier, total, spin count)
    if ((i32)A2 < 1) { rt_set_last_error(87); RET(0); }
    Barrier *b = calloc(1, sizeof *b); pthread_mutex_init(&b->m, NULL); pthread_cond_init(&b->c, NULL); b->total = (i32)A2;
    ST64(A1, (u64)b); RET(1);
}
SHIM(EnterSynchronizationBarrier) {  // TRUE for exactly one of the threads released together
    Barrier *b = (Barrier *)LD64(A1);
    pthread_mutex_lock(&b->m);
    int last = ++b->waiting == b->total;
    if (last) { b->waiting = 0; b->generation++; pthread_cond_broadcast(&b->c); }
    else { u64 g = b->generation; while (g == b->generation) pthread_cond_wait(&b->c, &b->m); }
    pthread_mutex_unlock(&b->m);
    RET(last);
}
SHIM(DeleteSynchronizationBarrier) {
    Barrier *b = (Barrier *)LD64(A1);
    if (b) { pthread_mutex_destroy(&b->m); pthread_cond_destroy(&b->c); free(b); ST64(A1, 0); }
    RET(1);
}

// ---- I/O with completion routines: done at once, the routine runs in the next alertable wait -----------------
static u64 io_ex(Ctx *c, const char *name) {  // (file, buffer, bytes, overlapped, routine)
    u64 ov = A4, routine = AN(5), slot = c->r[RSP] + 0x28;
    u32 n = 0;
    ShimFn fn = NULL;
    extern const Shim shims_kernel32[];
    for (const Shim *s = shims_kernel32; s->name; s++) if (!strcmp(s->name, name)) fn = s->fn;
    if (!fn) return 0;
    c->r[R9] = (u64)&n; ST64(slot, ov);       // ReadFile(file, buffer, bytes, *done, overlapped)
    fn(c);
    ST64(slot, routine);
    if (!c->r[RAX]) return 0;
    rt_queue_apc(routine, 3, 0, n, ov);
    rt_set_last_error(0);
    return 1;
}
SHIM(ReadFileEx) { RET(io_ex(c, "ReadFile")); }
SHIM(WriteFileEx) { RET(io_ex(c, "WriteFile")); }

// ---- hints ----------------------------------------------------------------------------------------------------
SHIM(PrefetchVirtualMemory) {  // (process, count, { address, bytes }[], flags)
    for (u64 i = 0; i < A2; i++) {
        u64 a = LD64(A3 + 16 * i), n = LD64(A3 + 16 * i + 8), page = (u64)getpagesize();
        madvise((void *)(a & ~(page - 1)), n + (a & (page - 1)), MADV_WILLNEED);
    }
    RET(1);
}
SHIM(DiscardVirtualMemory) { RET(0); }   // (address, size): the contents may be dropped; keeping them is allowed
SHIM(OfferVirtualMemory) { RET(0); }
SHIM(SetThreadSelectedCpuSets) { RET(1); }   // macOS schedules threads itself
SHIM(SetThreadInformation) { RET(1); }

const Shim shims_engine[] = {
#define E(n) { NULL, #n, sh_##n }
    E(QueueUserWorkItem), E(CreateTimerQueue), E(CreateTimerQueueTimer), E(DeleteTimerQueueTimer), E(DeleteTimerQueueEx),
    E(RegisterWaitForSingleObject), E(UnregisterWaitEx), E(UnregisterWait), E(InitializeSynchronizationBarrier),
    E(EnterSynchronizationBarrier), E(DeleteSynchronizationBarrier), E(ReadFileEx), E(WriteFileEx), E(PrefetchVirtualMemory),
    E(DiscardVirtualMemory), E(OfferVirtualMemory), E(SetThreadSelectedCpuSets), E(SetThreadInformation),
    { NULL, NULL, NULL }
};
