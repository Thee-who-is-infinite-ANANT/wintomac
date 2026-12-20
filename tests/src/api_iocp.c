// Overlapped file reads through an I/O completion port, the way asset streaming does it. Compared with Wine.
#include <stdio.h>
#include <string.h>
#include <windows.h>
#define E() (unsigned long)GetLastError()

static HANDLE port;
static LONG served, bytes_total;
static DWORD WINAPI consumer(void *p) {
    for (;;) {
        DWORD n; ULONG_PTR key; OVERLAPPED *ov;
        if (!GetQueuedCompletionStatus(port, &n, &key, &ov, INFINITE) || !key) return 0;
        InterlockedIncrement(&served); InterlockedExchangeAdd(&bytes_total, n);
    }
}

int main(void) {
    DWORD n; static char data[1 << 16], out[8][4096];
    for (int i = 0; i < (int)sizeof data; i++) data[i] = (char)(i * 31 + 7);
    HANDLE f = CreateFileA("stream.bin", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    WriteFile(f, data, sizeof data, &n, NULL); CloseHandle(f);
    f = CreateFileA("stream.bin", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
    port = CreateIoCompletionPort(INVALID_HANDLE_VALUE, NULL, 0, 2);
    printf("port %d associated %d\n", port != NULL, CreateIoCompletionPort(f, port, 42, 0) == port);

    OVERLAPPED ov[8] = { 0 };
    for (int i = 0; i < 8; i++) {
        ov[i].Offset = i * 8192;
        BOOL r = ReadFile(f, out[i], 4096, NULL, &ov[i]);
        if (!r && E() != ERROR_IO_PENDING) printf("read %d failed %lu\n", i, E());
    }
    int good = 0, seen = 0;
    for (int i = 0; i < 8; i++) {
        ULONG_PTR key = 0; OVERLAPPED *o = NULL;
        BOOL r = GetQueuedCompletionStatus(port, &n, &key, &o, 2000);
        if (!r || !o) break;
        int k = (int)(o - ov);
        seen |= 1 << k;
        good += key == 42 && n == 4096 && !memcmp(out[k], data + k * 8192, 4096);
    }
    printf("completions good %d seen %02x\n", good, seen);
    ULONG_PTR key; OVERLAPPED *o = (void *)1;
    BOOL r = GetQueuedCompletionStatus(port, &n, &key, &o, 10);
    printf("empty %d %lu null %d\n", r, E(), o == NULL);

    printf("post %d\n", PostQueuedCompletionStatus(port, 7, 9, (OVERLAPPED *)0x10));
    OVERLAPPED_ENTRY ent[4]; ULONG got = 0;
    r = GetQueuedCompletionStatusEx(port, ent, 4, &got, 100, FALSE);
    printf("ex %d %lu key %lu bytes %lu\n", r, got, (unsigned long)ent[0].lpCompletionKey, ent[0].dwNumberOfBytesTransferred);

    HANDLE t[4];
    for (int i = 0; i < 4; i++) t[i] = CreateThread(NULL, 0, consumer, NULL, 0, NULL);
    for (int i = 1; i <= 100; i++) PostQueuedCompletionStatus(port, i, 1, NULL);
    for (int i = 0; i < 4; i++) PostQueuedCompletionStatus(port, 0, 0, NULL);
    printf("joined %lu\n", WaitForMultipleObjects(4, t, TRUE, 5000));
    printf("served %ld bytes %ld\n", served, bytes_total);
    CloseHandle(port); CloseHandle(f); DeleteFileA("stream.bin");
    return 0;
}
