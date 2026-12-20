// What game engines build on: fibers, timer queues, work items, registered waits, barriers, completion routines.
#include <stdio.h>
#include <string.h>
#include <windows.h>

static LPVOID main_fiber, fibers[3];
static char trace[256];
static void add(const char *s) { strcat(trace, s); }

static void CALLBACK fiber(LPVOID p) {
    volatile int local = (int)(INT_PTR)p * 100;
    for (int round = 0;; round++) {
        char b[32]; snprintf(b, sizeof b, "%d.%d:%d ", (int)(INT_PTR)GetFiberData(), round, local++); add(b);
        SwitchToFiber(main_fiber);
    }
}
static DWORD WINAPI migrate(void *arg) {      // a fiber last run on the main thread, resumed here
    main_fiber = ConvertThreadToFiber(NULL);
    SwitchToFiber(fibers[0]);
    ConvertFiberToThread();
    return 0;
}
static LONG ticks, work, waited, timed_out, serial, passed, io_bytes, io_error = 99;
static void CALLBACK tick(PVOID p, BOOLEAN fired) { InterlockedIncrement(&ticks); }
static DWORD WINAPI item(PVOID p) { InterlockedExchangeAdd(&work, (LONG)(INT_PTR)p); return 0; }
static void CALLBACK on_wait(PVOID p, BOOLEAN timeout) { InterlockedIncrement(timeout ? &timed_out : &waited); }
static SYNCHRONIZATION_BARRIER barrier;
static DWORD WINAPI at_barrier(void *p) {
    for (int i = 0; i < 50; i++) { if (EnterSynchronizationBarrier(&barrier, 0)) InterlockedIncrement(&serial); InterlockedIncrement(&passed); }
    return 0;
}
static void CALLBACK io_done(DWORD error, DWORD bytes, LPOVERLAPPED ov) { io_error = (LONG)error; io_bytes = (LONG)bytes; }
static void settle(LONG *v, LONG want) { for (int i = 0; i < 500 && *(volatile LONG *)v < want; i++) Sleep(10); }

int main(void) {
    main_fiber = ConvertThreadToFiber((LPVOID)7);
    printf("converted %d data %d current %d is %d\n", main_fiber != NULL, (int)(INT_PTR)GetFiberData(), GetCurrentFiber() == main_fiber, IsThreadAFiber());
    for (int i = 0; i < 3; i++) fibers[i] = CreateFiber(0, fiber, (LPVOID)(INT_PTR)(i + 1));
    for (int round = 0; round < 3; round++) for (int i = 0; i < 3; i++) SwitchToFiber(fibers[i]);
    puts(trace); trace[0] = 0;
    LPVOID keep = main_fiber;
    ConvertFiberToThread();
    HANDLE t = CreateThread(NULL, 0, migrate, NULL, 0, NULL); WaitForSingleObject(t, INFINITE);
    puts(trace);
    for (int i = 0; i < 3; i++) DeleteFiber(fibers[i]);
    printf("is fiber %d\n", IsThreadAFiber());

    HANDLE timer, queue = CreateTimerQueue();
    printf("timer %d\n", CreateTimerQueueTimer(&timer, queue, tick, NULL, 5, 10, 0));
    settle(&ticks, 3);
    printf("ticked %d\n", ticks >= 3);
    printf("delete %d\n", DeleteTimerQueueTimer(queue, timer, INVALID_HANDLE_VALUE));
    LONG after = ticks; Sleep(50); printf("stopped %d\n", ticks == after);
    DeleteTimerQueueEx(queue, INVALID_HANDLE_VALUE);

    for (int i = 1; i <= 100; i++) QueueUserWorkItem(item, (PVOID)(INT_PTR)i, WT_EXECUTEDEFAULT);
    settle(&work, 5050);
    printf("work %ld\n", work);

    HANDLE ev = CreateEventA(NULL, FALSE, FALSE, NULL), w1, w2;
    RegisterWaitForSingleObject(&w1, ev, on_wait, NULL, INFINITE, WT_EXECUTEONLYONCE);
    SetEvent(ev); settle(&waited, 1);
    RegisterWaitForSingleObject(&w2, ev, on_wait, NULL, 20, WT_EXECUTEONLYONCE);
    settle(&timed_out, 1);
    UnregisterWaitEx(w1, INVALID_HANDLE_VALUE); UnregisterWaitEx(w2, INVALID_HANDLE_VALUE);
    printf("waited %ld timed out %ld\n", waited, timed_out);

    InitializeSynchronizationBarrier(&barrier, 4, -1);
    HANDLE th[4];
    for (int i = 0; i < 4; i++) th[i] = CreateThread(NULL, 0, at_barrier, NULL, 0, NULL);
    WaitForMultipleObjects(4, th, TRUE, 20000);
    printf("barrier passed %ld, once per round %ld\n", passed, serial);
    DeleteSynchronizationBarrier(&barrier);

    DWORD n; HANDLE f = CreateFileA("io.bin", GENERIC_READ | GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_FLAG_OVERLAPPED, NULL);
    OVERLAPPED ov = { 0 };
    printf("writeex %d", WriteFileEx(f, "completion", 10, &ov, io_done));
    DWORD slept = SleepEx(1000, TRUE); printf(" slept %lu error %ld bytes %ld\n", slept, io_error, io_bytes);
    char buf[16] = ""; io_bytes = 0;
    printf("readex %d", ReadFileEx(f, buf, 10, &ov, io_done));
    slept = SleepEx(1000, TRUE); printf(" slept %lu bytes %ld [%s]\n", slept, io_bytes, buf);
    CloseHandle(f); DeleteFileA("io.bin");
    return 0;
}
