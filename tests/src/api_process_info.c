// Lock-free lists, module and version queries. Compared with Wine.
#include <stdio.h>
#include <string.h>
#include <windows.h>

static SLIST_HEADER head; static LONG popped;
typedef struct { SLIST_ENTRY e; int v; } __attribute__((aligned(16))) Item;
static Item items[4000];
static DWORD WINAPI pusher(void *p) { for (int i = (int)(INT_PTR)p; i < 4000; i += 4) InterlockedPushEntrySList(&head, &items[i].e); return 0; }

int main(void) {
    InitializeSListHead(&head);
    HANDLE t[4];
    for (int i = 0; i < 4; i++) t[i] = CreateThread(NULL, 0, pusher, (void *)(INT_PTR)i, 0, NULL);
    WaitForMultipleObjects(4, t, TRUE, INFINITE);
    for (int i = 0; i < 4000; i++) items[i].v = i;
    printf("depth %u\n", QueryDepthSList(&head));
    long long sum = 0; SLIST_ENTRY *e;
    for (int i = 0; i < 2000 && (e = InterlockedPopEntrySList(&head)); i++) { sum += ((Item *)e)->v; popped++; }
    for (e = InterlockedFlushSList(&head); e; e = e->Next) { sum += ((Item *)e)->v; popped++; }
    printf("popped %ld sum %lld left %u\n", popped, sum, QueryDepthSList(&head));

    char path[512];
    DWORD n = GetModuleFileNameA(NULL, path, sizeof path);
    printf("exe %d ends %s\n", n == strlen(path), strrchr(path, '\\') + 1);
    DWORD r = GetModuleFileNameA(NULL, path, 5), le = GetLastError(); printf("short %lu %lu\n", r, le);
    HMODULE self; printf("from address %d\n", GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, (LPCSTR)pusher, &self) && self == GetModuleHandleA(NULL));

    OSVERSIONINFOEXA v = { sizeof v };
    printf("version %d major %lu\n", GetVersionExA((OSVERSIONINFOA *)&v), v.dwMajorVersion >= 6 ? 10ul : v.dwMajorVersion);
    OSVERSIONINFOEXW want = { sizeof want }; want.dwMajorVersion = 6; want.dwMinorVersion = 1;
    ULONGLONG cond = VerSetConditionMask(VerSetConditionMask(0, VER_MAJORVERSION, VER_GREATER_EQUAL), VER_MINORVERSION, VER_GREATER_EQUAL);
    printf("at least 7 %d\n", VerifyVersionInfoW(&want, VER_MAJORVERSION | VER_MINORVERSION, cond));
    want.dwMajorVersion = 99; BOOL ok = VerifyVersionInfoW(&want, VER_MAJORVERSION | VER_MINORVERSION, cond); DWORD err = GetLastError(); printf("at least 99 %d %lu\n", ok, err);
    char name[64]; DWORD len = sizeof name; printf("computer %d\n", GetComputerNameA(name, &len) && len == strlen(name));
    len = sizeof name; printf("user %d\n", GetUserNameA(name, &len) && len == strlen(name) + 1);
    printf("pid %d tid %d\n", GetCurrentProcessId() != 0, GetCurrentThreadId() != 0);
    return 0;
}
