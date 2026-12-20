// A freed TLS slot reads as 0 in every thread once it is allocated again (engines rely on it).
#include <windows.h>
#include <stdio.h>
static DWORD slot;
static HANDLE stored, again;
static DWORD WINAPI worker(void *arg) {
    TlsSetValue(slot, (void *)0x1234);
    SetEvent(stored);
    WaitForSingleObject(again, INFINITE);
    printf("worker reads %llu from the new slot\n", (unsigned long long)(ULONG_PTR)TlsGetValue(slot));
    return 0;
}
int main(void) {
    slot = TlsAlloc();
    stored = CreateEventA(NULL, FALSE, FALSE, NULL);
    again = CreateEventA(NULL, FALSE, FALSE, NULL);
    HANDLE t = CreateThread(NULL, 0, worker, NULL, 0, NULL);
    WaitForSingleObject(stored, INFINITE);
    TlsSetValue(slot, (void *)0x5678);
    TlsFree(slot);
    DWORD next = TlsAlloc();
    printf("same slot again: %d\n", next == slot);
    printf("main reads %llu from the new slot\n", (unsigned long long)(ULONG_PTR)TlsGetValue(next));
    fflush(stdout);
    SetEvent(again);
    WaitForSingleObject(t, INFINITE);
    return 0;
}
