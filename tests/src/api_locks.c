// The locks job systems hammer: critical sections, slim reader/writer locks, condition variables, one-time
// initialisation and WaitOnAddress, all under contention. Compared with Wine.
#define _WIN32_WINNT 0x0A00
#include <stdio.h>
#include <windows.h>

#define THREADS 8
#define ROUNDS 20000
static CRITICAL_SECTION cs; static SRWLOCK srw = SRWLOCK_INIT; static CONDITION_VARIABLE cv; static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
static long a, b, inits, queue[64], head, tail, consumed; static long long total; static volatile LONG gate;
static BOOL CALLBACK init(PINIT_ONCE o, PVOID p, PVOID *ctx) { Sleep(5); inits++; return TRUE; }

static DWORD WINAPI hammer(void *p) {
    InitOnceExecuteOnce(&once, init, NULL, NULL);
    for (int i = 0; i < ROUNDS; i++) {
        EnterCriticalSection(&cs); EnterCriticalSection(&cs); a++; LeaveCriticalSection(&cs); LeaveCriticalSection(&cs);
        if (i % 4 == 0) { AcquireSRWLockExclusive(&srw); b++; ReleaseSRWLockExclusive(&srw); }
        else { AcquireSRWLockShared(&srw); long seen = b; (void)seen; ReleaseSRWLockShared(&srw); }
    }
    return 0;
}
static DWORD WINAPI consumer(void *p) {
    for (;;) {
        AcquireSRWLockExclusive(&srw);
        while (head == tail) SleepConditionVariableSRW(&cv, &srw, INFINITE, 0);
        long v = queue[tail++ % 64];
        ReleaseSRWLockExclusive(&srw); WakeAllConditionVariable(&cv);
        if (v < 0) return 0;
        InterlockedExchangeAdd64(&total, v); InterlockedIncrement(&consumed);
    }
}
static void produce(long v) {
    AcquireSRWLockExclusive(&srw);
    while (head - tail == 64) SleepConditionVariableSRW(&cv, &srw, INFINITE, 0);
    queue[head++ % 64] = v;
    ReleaseSRWLockExclusive(&srw); WakeAllConditionVariable(&cv);
}
static DWORD WINAPI waiter(void *p) { LONG closed = 0; while (gate == closed) WaitOnAddress(&gate, &closed, sizeof gate, INFINITE); return (DWORD)gate; }

int main(void) {
    InitializeCriticalSectionAndSpinCount(&cs, 4000); InitializeConditionVariable(&cv);
    HANDLE t[THREADS];
    for (int i = 0; i < THREADS; i++) t[i] = CreateThread(NULL, 0, hammer, NULL, 0, NULL);
    WaitForMultipleObjects(THREADS, t, TRUE, INFINITE);
    printf("locked %ld %ld inits %ld\n", a, b, inits);
    for (int i = 0; i < THREADS; i++) t[i] = CreateThread(NULL, 0, consumer, NULL, 0, NULL);
    for (int i = 1; i <= 20000; i++) produce(i);
    for (int i = 0; i < THREADS; i++) produce(-1);
    WaitForMultipleObjects(THREADS, t, TRUE, INFINITE);
    printf("consumed %ld sum %lld\n", consumed, total);
    for (int i = 0; i < THREADS; i++) t[i] = CreateThread(NULL, 0, waiter, NULL, 0, NULL);
    Sleep(20); InterlockedExchange(&gate, 7); WakeByAddressAll((void *)&gate);
    DWORD r = WaitForMultipleObjects(THREADS, t, TRUE, 3000), code = 0; GetExitCodeThread(t[THREADS - 1], &code);
    printf("woken %lu %lu\n", r, code);
    printf("try %d %d\n", TryEnterCriticalSection(&cs) != 0, TryAcquireSRWLockExclusive(&srw) != 0);
    return 0;
}
