// Calls the runtime has no shim for, in optional libraries: each must fail the way its library does and the program
// must carry on (runtime/runtime.c missing_handler). On Windows these calls would succeed, so the expected output is
// written by hand.
#include <stdio.h>
#include <windows.h>
#include <winhttp.h>
#include <dwmapi.h>
#include <iphlpapi.h>
#include <mfapi.h>

int main(void) {
    SetLastError(0);
    HINTERNET socket = WinHttpWebSocketCompleteUpgrade(NULL, 0);
    printf("winhttp: %s, last error %lu\n", socket ? "handle" : "no handle", GetLastError());
    DWM_TIMING_INFO timing = { sizeof timing };
    printf("dwmapi: %08lx\n", (unsigned long)DwmGetCompositionTimingInfo(NULL, &timing));
    MIB_TCPSTATS tcp;
    printf("iphlpapi: %lu\n", GetTcpStatistics(&tcp));
    IMFAttributes *attrs = NULL;
    printf("mfplat: %08lx\n", (unsigned long)MFCreateAttributes(&attrs, 1));
    puts("still running");
    return 0;
}
