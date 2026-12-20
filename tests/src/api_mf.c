// Media Foundation loaded on demand: it starts and stops (there is no video playback behind it yet).
#include <windows.h>
#include <stdio.h>
int main(void) {
    HMODULE m = LoadLibraryA("mfplat.dll");
    HRESULT (WINAPI *start)(ULONG, DWORD) = (void *)GetProcAddress(m, "MFStartup");
    HRESULT (WINAPI *stop)(void) = (void *)GetProcAddress(m, "MFShutdown");
    printf("found: %d\n", start && stop);
    printf("starts: %d\n", start && SUCCEEDED(start(0x20070, 0)));
    return 0;
}
