// Named and anonymous pipes between two threads, and handles that really close.
#include <stdio.h>
#include <string.h>
#include <windows.h>

#define NAME "\\\\.\\pipe\\wintomac-test"

static DWORD WINAPI client(void *arg) {
    (void)arg;
    if (!WaitNamedPipeA(NAME, 5000)) return 1;
    HANDLE p = CreateFileA(NAME, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, 0, NULL);
    if (p == INVALID_HANDLE_VALUE) return 2;
    char buf[64] = ""; DWORD n;
    if (!WriteFile(p, "ping", 4, &n, NULL)) return 3;
    if (!ReadFile(p, buf, sizeof buf - 1, &n, NULL)) return 4;
    printf("client got %.*s\n", (int)n, buf);
    CloseHandle(p);
    return 0;
}

int main(void) {
    char buf[64] = ""; DWORD n, code;
    HANDLE missing = CreateFileA("\\\\.\\pipe\\wintomac-none", GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
    printf("no server: %s, error %lu\n", missing == INVALID_HANDLE_VALUE ? "refused" : "opened", GetLastError());

    HANDLE server = CreateNamedPipeA(NAME, PIPE_ACCESS_DUPLEX, PIPE_TYPE_BYTE | PIPE_WAIT, 1, 512, 512, 0, NULL);
    printf("server created: %d\n", server != INVALID_HANDLE_VALUE);
    for (int round = 0; round < 2; round++) {
        HANDLE t = CreateThread(NULL, 0, client, NULL, 0, NULL);
        BOOL ok = ConnectNamedPipe(server, NULL) || GetLastError() == ERROR_PIPE_CONNECTED;
        ok = ok && ReadFile(server, buf, sizeof buf - 1, &n, NULL);
        printf("server connected and got %.*s\n", ok ? (int)n : 0, buf);
        WriteFile(server, "pong", 4, &n, NULL);
        WaitForSingleObject(t, INFINITE);
        GetExitCodeThread(t, &code); CloseHandle(t);
        BOOL more = ReadFile(server, buf, sizeof buf, &n, NULL);
        printf("client exit %lu; after it closed: read %d, error %lu\n", code, more, GetLastError());
        DisconnectNamedPipe(server);
    }
    CloseHandle(server);

    HANDLE r, w;
    CreatePipe(&r, &w, NULL, 0);
    WriteFile(w, "abc", 3, &n, NULL);
    CloseHandle(w);
    ReadFile(r, buf, sizeof buf, &n, NULL);
    printf("anonymous pipe: %lu bytes, ", n);
    BOOL end = ReadFile(r, buf, sizeof buf, &n, NULL);
    printf("then end %d error %lu\n", end, GetLastError());
    CloseHandle(r);

    int opened = 0;
    for (int i = 0; i < 2000; i++) {
        HANDLE f = CreateFileA("handles.tmp", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        if (f == INVALID_HANDLE_VALUE) break;
        CloseHandle(f); opened++;
    }
    DeleteFileA("handles.tmp");
    printf("opened and closed %d files\n", opened);
    return 0;
}
