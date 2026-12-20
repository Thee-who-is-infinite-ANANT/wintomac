// Engine plumbing from kernel32: timer queues, pool work items, registered waits, barriers, I/O with completion
// routines, and a few hints (prefetch, CPU sets) that games pass to the system.
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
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

static ShimFn shim_fn(const char *name) {
    extern const Shim shims_kernel32[], shims_threads[], shims_files[], shims_extra[], shims_extra2[], shims_misc[];
    const Shim *t[] = { shims_kernel32, shims_threads, shims_files, shims_extra, shims_extra2, shims_misc };
    for (unsigned i = 0; i < sizeof t / sizeof *t; i++) for (const Shim *s = t[i]; s->name; s++) if (!strcmp(s->name, name)) return s->fn;
    return NULL;
}
static u64 call4(Ctx *c, const char *name, u64 a1, u64 a2, u64 a3, u64 a4) {
    ShimFn f = shim_fn(name); if (!f) return 0;
    u64 s1 = c->r[RCX], s2 = c->r[RDX], s3 = c->r[R8], s4 = c->r[R9];
    c->r[RCX] = a1; c->r[RDX] = a2; c->r[R8] = a3; c->r[R9] = a4;
    f(c);
    u64 r = c->r[RAX];
    c->r[RCX] = s1; c->r[RDX] = s2; c->r[R8] = s3; c->r[R9] = s4;
    return r;
}

// ---- file completion callbacks (CreateThreadpoolIo, BindIoCompletionCallback) -------------------------------
// A handle bound to a callback carries port 1 or 2 (no real handle has those values) with the target as its key.
typedef struct { u64 cb, ctx; int pending; pthread_mutex_t m; pthread_cond_t cv; } TpIo;
typedef struct { TpIo *io; u64 routine, ov; u32 bytes; } Done;
static void *io_done(void *arg) {
    Done *d = arg; Ctx *c = rt_foreign_ctx();
    if (d->io) {
        u64 a[6] = { 0, d->io->ctx, d->ov, 0, d->bytes, (u64)d->io };
        rt_guest_call(c, d->io->cb, 6, a);
        pthread_mutex_lock(&d->io->m); d->io->pending--; pthread_cond_broadcast(&d->io->cv); pthread_mutex_unlock(&d->io->m);
    } else {
        u64 a[3] = { 0, d->bytes, d->ov };
        rt_guest_call(c, d->routine, 3, a);
    }
    free(d); return NULL;
}
void rt_io_callback(u64 port, u64 key, u32 bytes, u64 ov) {
    Done *d = calloc(1, sizeof *d);
    d->bytes = bytes; d->ov = ov;
    if (port == 1) d->io = (TpIo *)key; else d->routine = key;
    pthread_t th; pthread_create(&th, NULL, io_done, d); pthread_detach(th);
}
SHIM(CreateThreadpoolIo) {  // (file, callback, context, environment)
    TpIo *io = calloc(1, sizeof *io); io->cb = A2; io->ctx = A3;
    pthread_mutex_init(&io->m, NULL); pthread_cond_init(&io->cv, NULL);
    rt_handle_set_port(A1, 1, (u64)io);
    RET(io);
}
SHIM(StartThreadpoolIo) { TpIo *io = (TpIo *)A1; pthread_mutex_lock(&io->m); io->pending++; pthread_mutex_unlock(&io->m); RET(0); }
SHIM(CancelThreadpoolIo) { TpIo *io = (TpIo *)A1; pthread_mutex_lock(&io->m); if (io->pending) io->pending--; pthread_cond_broadcast(&io->cv); pthread_mutex_unlock(&io->m); RET(0); }
SHIM(WaitForThreadpoolIoCallbacks) { TpIo *io = (TpIo *)A1; pthread_mutex_lock(&io->m); while (io->pending) pthread_cond_wait(&io->cv, &io->m); pthread_mutex_unlock(&io->m); RET(0); }
SHIM(CloseThreadpoolIo) { RET(0); }   // freed lazily: a running callback may hold it
SHIM(BindIoCompletionCallback) { rt_handle_set_port(A1, 2, A2); RET(1); }

// ---- scatter/gather: one 4 KB Windows page per segment ------------------------------------------------------
static void scatter(Ctx *c, u64 h, u64 segs, u32 total, u64 ov, int writing) {
    intptr_t fd;
    if (!rt_handle_get(h, H_FILE, &fd) || !ov) { rt_set_last_error(87); RET(0); }
    off_t at = (off_t)((u64)LD32(ov + 16) | (u64)LD32(ov + 20) << 32);
    u32 done = 0;
    for (int i = 0; done < total; i++) {
        u64 page = LD64(segs + 8 * (u64)i);
        u32 n = total - done < 4096 ? total - done : 4096;
        ssize_t r = writing ? pwrite((int)fd, (void *)page, n, at + done) : pread((int)fd, (void *)page, n, at + done);
        if (r <= 0) break;
        done += (u32)r;
        if ((u32)r < n) break;
    }
    ST64(ov, 0); ST64(ov + 8, done);
    u64 key, port = rt_handle_port(h, &key);
    if (LD64(ov + 24) & ~1ull) call4(c, "SetEvent", LD64(ov + 24) & ~1ull, 0, 0, 0);
    if (port && !(LD64(ov + 24) & 1)) rt_iocp_post(port, done, key, ov);
    RET(1);
}
SHIM(ReadFileScatter) { scatter(c, A1, A2, (u32)A3, AN(5), 0); }   // (file, segments, bytes, reserved, overlapped)
SHIM(WriteFileGather) { scatter(c, A1, A2, (u32)A3, AN(5), 1); }

// ---- processor sets, memory pressure, cycle counters ---------------------------------------------------------
SHIM(GetSystemCpuSetInformation) {  // (info, length, *needed, process, flags): 32 bytes per logical processor
    long n = sysconf(_SC_NPROCESSORS_ONLN); if (n < 1) n = 1; if (n > 64) n = 64;
    if (A3) ST32(A3, (u32)n * 32);
    if (!A1 || (u32)A2 < (u32)n * 32) { rt_set_last_error(122); RET(0); }
    for (long i = 0; i < n; i++) {
        u64 e = A1 + 32 * (u64)i;
        memset((void *)e, 0, 32);
        ST32(e, 32); ST32(e + 8, 256 + (u32)i); ST8(e + 14, (u8)i); ST8(e + 15, (u8)i);
    }
    RET(1);
}
SHIM(CreateMemoryResourceNotification) { RET(call4(c, "CreateEventA", 0, 1, (u32)A1 == 1, 0)); }   // signalled only for "high"
SHIM(QueryMemoryResourceNotification) { if (A2) ST32(A2, call4(c, "WaitForSingleObject", A1, 0, 0, 0) == 0); RET(1); }
static u64 cycles(clockid_t id) { struct timespec t; clock_gettime(id, &t); return ((u64)t.tv_sec * 1000000000ull + (u64)t.tv_nsec) * 3; }
SHIM(QueryProcessCycleTime) { ST64(A2, cycles(CLOCK_PROCESS_CPUTIME_ID)); RET(1); }
SHIM(QueryThreadCycleTime) { ST64(A2, cycles(CLOCK_THREAD_CPUTIME_ID)); RET(1); }
SHIM(SetProcessWorkingSetSize) { RET(1); }
SHIM(SetProcessWorkingSetSizeEx) { RET(1); }
SHIM(CancelSynchronousIo) { rt_set_last_error(1168); RET(0); }
SHIM(VirtualAllocExNuma) { RET(call4(c, "VirtualAlloc", A2, A3, A4, AN(5))); }   // (process, addr, size, type, protect, node)

const Shim shims_engine[] = {
    { NULL, "CreateThreadpoolIo", sh_CreateThreadpoolIo }, { NULL, "StartThreadpoolIo", sh_StartThreadpoolIo }, { NULL, "CancelThreadpoolIo", sh_CancelThreadpoolIo },
    { NULL, "WaitForThreadpoolIoCallbacks", sh_WaitForThreadpoolIoCallbacks }, { NULL, "CloseThreadpoolIo", sh_CloseThreadpoolIo }, { NULL, "BindIoCompletionCallback", sh_BindIoCompletionCallback },
    { NULL, "ReadFileScatter", sh_ReadFileScatter }, { NULL, "WriteFileGather", sh_WriteFileGather }, { NULL, "GetSystemCpuSetInformation", sh_GetSystemCpuSetInformation },
    { NULL, "CreateMemoryResourceNotification", sh_CreateMemoryResourceNotification }, { NULL, "QueryMemoryResourceNotification", sh_QueryMemoryResourceNotification },
    { NULL, "QueryProcessCycleTime", sh_QueryProcessCycleTime }, { NULL, "QueryThreadCycleTime", sh_QueryThreadCycleTime }, { NULL, "SetProcessWorkingSetSize", sh_SetProcessWorkingSetSize },
    { NULL, "SetProcessWorkingSetSizeEx", sh_SetProcessWorkingSetSizeEx }, { NULL, "CancelSynchronousIo", sh_CancelSynchronousIo }, { NULL, "VirtualAllocExNuma", sh_VirtualAllocExNuma },
#define E(n) { NULL, #n, sh_##n }
    E(QueueUserWorkItem), E(CreateTimerQueue), E(CreateTimerQueueTimer), E(DeleteTimerQueueTimer), E(DeleteTimerQueueEx),
    E(RegisterWaitForSingleObject), E(UnregisterWaitEx), E(UnregisterWait), E(InitializeSynchronizationBarrier),
    E(EnterSynchronizationBarrier), E(DeleteSynchronizationBarrier), E(ReadFileEx), E(WriteFileEx), E(PrefetchVirtualMemory),
    E(DiscardVirtualMemory), E(OfferVirtualMemory), E(SetThreadSelectedCpuSets), E(SetThreadInformation),
    { NULL, NULL, NULL }
};
