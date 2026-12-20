// Thread pool: work, cleanup groups, file I/O callbacks, scatter reads, processor sets. Compared with Wine.
#define _WIN32_WINNT 0x0A00
#include <stdio.h>
#include <string.h>
#include <windows.h>

static LONG runs, io_runs, bound_runs; static DWORD io_bytes, bound_bytes; static HANDLE done;
static void CALLBACK work(PTP_CALLBACK_INSTANCE i, void *ctx, PTP_WORK w) { InterlockedAdd(&runs, (LONG)(INT_PTR)ctx); }
static void CALLBACK io(PTP_CALLBACK_INSTANCE i, void *ctx, void *ov, ULONG err, ULONG_PTR n, PTP_IO p) { io_bytes = (DWORD)n; InterlockedIncrement(&io_runs); SetEvent(done); }
static void CALLBACK bound(DWORD err, DWORD n, LPOVERLAPPED ov) { bound_bytes = n; InterlockedIncrement(&bound_runs); SetEvent(done); }

int main(void) {
    TP_CALLBACK_ENVIRON env; InitializeThreadpoolEnvironment(&env);
    PTP_POOL pool = CreateThreadpool(NULL); SetThreadpoolThreadMaximum(pool, 4);
    printf("pool %d min %d\n", pool != NULL, SetThreadpoolThreadMinimum(pool, 1));
    PTP_CLEANUP_GROUP group = CreateThreadpoolCleanupGroup();
    SetThreadpoolCallbackPool(&env, pool); SetThreadpoolCallbackCleanupGroup(&env, group, NULL);
    PTP_WORK w = CreateThreadpoolWork(work, (void *)3, &env);
    for (int i = 0; i < 20; i++) SubmitThreadpoolWork(w);
    CloseThreadpoolCleanupGroupMembers(group, FALSE, NULL);
    printf("work %ld\n", runs);
    CloseThreadpoolCleanupGroup(group); CloseThreadpool(pool);

    done = CreateEventA(NULL, FALSE, FALSE, NULL);
    HANDLE f = CreateFileA("tp.bin", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    static char data[8192]; for (int i = 0; i < 8192; i++) data[i] = (char)(i / 100);
    DWORD n; WriteFile(f, data, sizeof data, &n, NULL); CloseHandle(f);

    f = CreateFileA("tp.bin", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
    PTP_IO p = CreateThreadpoolIo(f, io, NULL, NULL);
    char buf[100]; OVERLAPPED ov = { 0 }; ov.Offset = 1000;
    StartThreadpoolIo(p);
    BOOL ok = ReadFile(f, buf, sizeof buf, NULL, &ov); DWORD le = GetLastError();
    printf("read started %d\n", ok || le == ERROR_IO_PENDING);
    WaitForSingleObject(done, 3000); WaitForThreadpoolIoCallbacks(p, FALSE);
    printf("io %ld bytes %lu first %d\n", io_runs, io_bytes, buf[0]);
    CloseThreadpoolIo(p); CloseHandle(f);

    f = CreateFileA("tp.bin", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
    printf("bind %d\n", BindIoCompletionCallback(f, bound, 0));
    memset(&ov, 0, sizeof ov); ov.Offset = 2000;
    ReadFile(f, buf, 50, NULL, &ov); WaitForSingleObject(done, 3000);
    printf("bound %ld bytes %lu first %d\n", bound_runs, bound_bytes, buf[0]);
    CloseHandle(f);

    f = CreateFileA("tp.bin", GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED | FILE_FLAG_NO_BUFFERING, NULL);
    char *pages = VirtualAlloc(NULL, 8192, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    FILE_SEGMENT_ELEMENT seg[3] = { 0 }; seg[0].Buffer = PtrToPtr64(pages + 4096); seg[1].Buffer = PtrToPtr64(pages);
    memset(&ov, 0, sizeof ov); ov.hEvent = done; ResetEvent(done);
    ok = ReadFileScatter(f, seg, 8192, NULL, &ov); le = GetLastError();
    n = 0; GetOverlappedResult(f, &ov, &n, TRUE);
    printf("scatter %d bytes %lu %d %d\n", ok || le == ERROR_IO_PENDING, n, pages[4096 + 100], pages[100]);
    CloseHandle(f); DeleteFileA("tp.bin");

    ULONG need = 0; GetSystemCpuSetInformation(NULL, 0, &need, NULL, 0);
    SYSTEM_INFO si; GetSystemInfo(&si);
    static char sets[64 * 64]; GetSystemCpuSetInformation((void *)sets, sizeof sets, &need, NULL, 0);
    SYSTEM_CPU_SET_INFORMATION *s = (void *)sets;
    printf("cpu sets %d size %lu\n", need / s->Size == si.dwNumberOfProcessors, s->Size);
    HANDLE low = CreateMemoryResourceNotification(LowMemoryResourceNotification); BOOL state = 1;
    printf("memory %d low %d\n", QueryMemoryResourceNotification(low, &state), state);
    return 0;
}
