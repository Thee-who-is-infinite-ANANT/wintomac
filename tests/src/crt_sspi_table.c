// libcurl asks secur32 for its function table at startup and refuses to start without one. wintomac has no
// security packages: it hands out the table, and every call through it fails. Unreal Engine 5 uses the A form.
#define SECURITY_WIN32
#include <windows.h>
#include <security.h>
#include <stdio.h>

int main(void) {
    HMODULE m = LoadLibraryA("secur32.dll");
    PSecurityFunctionTableA (WINAPI *init)(void) = (void *)GetProcAddress(m, "InitSecurityInterfaceA");
    if (!init) { printf("FAIL no InitSecurityInterfaceA\n"); return 1; }
    PSecurityFunctionTableA t = init();
    if (!t) { printf("FAIL no table\n"); return 1; }
    ULONG n = 0; SecPkgInfoA *p = NULL;
    printf("version %lu, enumerate 0x%08lx\n", t->dwVersion, (unsigned long)t->EnumerateSecurityPackagesA(&n, &p));
    return 0;
}
