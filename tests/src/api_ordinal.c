// Functions fetched by ordinal from libraries loaded on demand (XAudio2's loader and many XInput users do this).
#include <windows.h>
#include <stdio.h>
int main(void) {
    HMODULE audio = LoadLibraryA("C:\\nowhere\\XAudio2_9Redist.dll");
    HMODULE pad = LoadLibraryA("xinput1_3.dll");
    HMODULE net = LoadLibraryA("ws2_32.dll");
    printf("XAudio2Create: %d\n", GetProcAddress(audio, (LPCSTR)1) != NULL);
    printf("same as by name: %d\n", GetProcAddress(audio, (LPCSTR)1) == GetProcAddress(audio, "XAudio2Create"));
    printf("XInputGetState: %d\n", GetProcAddress(pad, (LPCSTR)2) != NULL);
    printf("closesocket: %d\n", GetProcAddress(net, (LPCSTR)3) == GetProcAddress(net, "closesocket"));
    printf("unknown ordinal: %d\n", GetProcAddress(audio, (LPCSTR)500) != NULL);
    return 0;
}
