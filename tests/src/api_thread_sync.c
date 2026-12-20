// Threads and synchronisation objects: return codes and last errors, compared with Wine.
#include <process.h>
#include <stdio.h>
#include <windows.h>

#define E() (unsigned long)GetLastError()
#define R(x) do { SetLastError(0); long long r_ = (long long)(x); printf("%s -> %lld, %lu\n", #x, r_, E()); } while (0)
#define B(x) do { SetLastError(0); long long r_ = (long long)(x); printf("%s -> %lld, %lu\n", #x, r_, r_ ? 0 : E()); } while (0)

static LONG count, apc_hits, once_runs;
static CRITICAL_SECTION cs;
static CONDITION_VARIABLE cv;
static SRWLOCK srw = SRWLOCK_INIT;
static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
static DWORD slot;
static int ready, total;

static BOOL CALLBACK init_cb(PINIT_ONCE o, PVOID p, PVOID *ctx) { once_runs++; *ctx = (PVOID)0x1234; return TRUE; }
static void CALLBACK apc(ULONG_PTR v) { apc_hits += (LONG)v; }

static unsigned __stdcall worker(void *arg) {
    PVOID ctx = NULL;
    InitOnceExecuteOnce(&once, init_cb, NULL, &ctx);
    TlsSetValue(slot, arg);
    for (int i = 0; i < 2000; i++) {
        InterlockedIncrement(&count);
        AcquireSRWLockExclusive(&srw); total++; ReleaseSRWLockExclusive(&srw);
    }
    EnterCriticalSection(&cs);
    while (!ready) SleepConditionVariableCS(&cv, &cs, INFINITE);
    LeaveCriticalSection(&cs);
    return TlsGetValue(slot) == arg && ctx == (PVOID)0x1234 ? 10 + (unsigned)(UINT_PTR)arg : 99;
}

static DWORD WINAPI sleeper(void *h) { Sleep(30); SetEvent(h); return 0; }
static VOID CALLBACK pool_cb(PTP_CALLBACK_INSTANCE i, PVOID p, PTP_WORK w) { InterlockedIncrement((LONG *)p); }

int main(void) {
    DWORD code;
    InitializeCriticalSection(&cs); InitializeConditionVariable(&cv); slot = TlsAlloc();
    HANDLE t[4];
    for (int i = 0; i < 4; i++) t[i] = (HANDLE)_beginthreadex(NULL, 0, worker, (void *)(UINT_PTR)i, i == 3 ? CREATE_SUSPENDED : 0, NULL);
    B(GetExitCodeThread(t[0], &code)); printf("running %d\n", code == STILL_ACTIVE);
    R(WaitForSingleObject(t[0], 0));
    R(ResumeThread(t[3]));
    Sleep(50);
    EnterCriticalSection(&cs); ready = 1; WakeAllConditionVariable(&cv); LeaveCriticalSection(&cs);
    R(WaitForMultipleObjects(4, t, TRUE, 5000));
    R(WaitForMultipleObjects(4, t, FALSE, 0));
    for (int i = 0; i < 4; i++) { GetExitCodeThread(t[i], &code); printf("exit %lu\n", code); CloseHandle(t[i]); }
    printf("count %ld total %d once %ld\n", count, total, once_runs);

    HANDLE ev = CreateEventA(NULL, FALSE, TRUE, NULL);
    R(WaitForSingleObject(ev, 0)); R(WaitForSingleObject(ev, 0));
    HANDLE man = CreateEventA(NULL, TRUE, FALSE, NULL);
    R(WaitForSingleObject(man, 10)); B(SetEvent(man)); R(WaitForSingleObject(man, 0)); R(WaitForSingleObject(man, 0)); B(ResetEvent(man)); R(WaitForSingleObject(man, 0));
    HANDLE two[2] = { man, ev };
    SetEvent(ev); R(WaitForMultipleObjects(2, two, FALSE, 0)); R(WaitForMultipleObjects(2, two, TRUE, 0));
    CloseHandle(CreateThread(NULL, 0, sleeper, man, 0, NULL)); R(WaitForSingleObject(man, 5000));

    HANDLE named = CreateEventA(NULL, TRUE, FALSE, "wtm-ev"); printf("named %d, %lu\n", named != NULL, E());
    HANDLE again = CreateEventA(NULL, TRUE, FALSE, "wtm-ev"); printf("again %d, %lu\n", again != NULL, E());
    SetEvent(named); R(WaitForSingleObject(again, 0));
    B(OpenEventA(EVENT_ALL_ACCESS, FALSE, "wtm-ev") != NULL); B(OpenEventA(EVENT_ALL_ACCESS, FALSE, "wtm-none") != NULL);

    HANDLE mx = CreateMutexA(NULL, TRUE, NULL);
    R(WaitForSingleObject(mx, 0)); B(ReleaseMutex(mx)); B(ReleaseMutex(mx)); B(ReleaseMutex(mx));
    HANDLE sem = CreateSemaphoreA(NULL, 1, 2, NULL); LONG prev = -1;
    R(WaitForSingleObject(sem, 0)); R(WaitForSingleObject(sem, 0));
    B(ReleaseSemaphore(sem, 2, &prev)); printf("prev %ld\n", prev); B(ReleaseSemaphore(sem, 1, &prev));

    HANDLE tm = CreateWaitableTimerA(NULL, TRUE, NULL); LARGE_INTEGER due; due.QuadPart = -200000;
    B(SetWaitableTimer(tm, &due, 0, NULL, NULL, FALSE)); R(WaitForSingleObject(tm, 0)); R(WaitForSingleObject(tm, 5000));

    B(QueueUserAPC(apc, GetCurrentThread(), 5)); R(SleepEx(0, TRUE)); printf("apc %ld\n", apc_hits);
    R(TryEnterCriticalSection(&cs)); LeaveCriticalSection(&cs);
    R(TryAcquireSRWLockShared(&srw) != 0); R(TryAcquireSRWLockExclusive(&srw) != 0); ReleaseSRWLockShared(&srw);

    LONG done = 0; PTP_WORK w = CreateThreadpoolWork(pool_cb, &done, NULL);
    for (int i = 0; i < 20; i++) SubmitThreadpoolWork(w);
    WaitForThreadpoolWorkCallbacks(w, FALSE); CloseThreadpoolWork(w); printf("pool %ld\n", done);

    R(WaitForSingleObject((HANDLE)0x9999, 0));
    R(TlsFree(slot));
    return 0;
}
