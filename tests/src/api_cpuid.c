// CPUID topology (leaf 11): engines walk the levels and divide logical processors by threads per core.
#include <windows.h>
#include <cpuid.h>
#include <stdio.h>
int main(void) {
    unsigned a, b, c, d, per_core = 0, logical = 0;
    for (unsigned i = 0; i < 4; i++) {
        __cpuid_count(11, i, a, b, c, d);
        unsigned type = (c >> 8) & 0xff;
        if (type == 1) per_core = b & 0xffff;
        if (type == 2) logical = b & 0xffff;
    }
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    printf("threads per core > 0: %d\n", per_core > 0);
    printf("logical processors match GetSystemInfo: %d\n", logical == si.dwNumberOfProcessors);
    return 0;
}
