// Small calls engines make at startup: the purecall handler, window information and profiler markers.
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
typedef void (__cdecl *handler_t)(void);
static void __cdecl mine(void) {}
int main(void) {
    HMODULE crt = LoadLibraryA("ucrtbase.dll"), d3d9 = LoadLibraryA("d3d9.dll");
    handler_t (__cdecl *set)(handler_t) = (void *)GetProcAddress(crt, "_set_purecall_handler");
    int (WINAPI *begin)(DWORD, LPCWSTR) = (void *)GetProcAddress(d3d9, "D3DPERF_BeginEvent");
    printf("first handler: %d\n", set(mine) == NULL);
    printf("previous comes back: %d\n", set(NULL) == mine);
    printf("marker: %d\n", begin ? begin(0, L"x") : -99);
    HWND w = CreateWindowA("STATIC", "t", WS_POPUP, 10, 20, 300, 200, NULL, NULL, NULL, NULL);
    WINDOWINFO info = { sizeof info };
    RECT r;
    GetWindowRect(w, &r);
    BOOL got = GetWindowInfo(w, &info);
    printf("window info: %d, matches: %d\n", got, !memcmp(&info.rcWindow, &r, sizeof r));
    printf("no window: %d\n", GetWindowInfo(NULL, &info));
    return 0;
}
