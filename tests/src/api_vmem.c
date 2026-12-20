// Virtual memory the way engine allocators use it: reserve, commit, decommit. (Page protection is not enforced yet.)
#include <stdio.h>
#include <string.h>
#include <windows.h>

static char *page;
static void show(const char *what, const void *p) {
    MEMORY_BASIC_INFORMATION m; VirtualQuery(p, &m, sizeof m);
    printf("%s: state %lx protect %lx base-off %lld alloc-off %lld\n", what, m.State, m.State == MEM_COMMIT ? m.Protect : 0,
           (long long)((char *)m.BaseAddress - page), (long long)((char *)m.AllocationBase - page));
}

int main(void) {
    SYSTEM_INFO si; GetSystemInfo(&si);
    printf("granularity %lu\n", si.dwAllocationGranularity);
    page = VirtualAlloc(NULL, 1 << 24, MEM_RESERVE, PAGE_NOACCESS);
    printf("reserved %d aligned %d\n", page != NULL, !((ULONG_PTR)page & 0xFFFF));
    printf("commit %d\n", VirtualAlloc(page, 1 << 16, MEM_COMMIT, PAGE_READWRITE) == page);
    memset(page, 1, 1 << 16);
    show("committed", page);
    printf("decommit %d\n", VirtualFree(page, 1 << 16, MEM_DECOMMIT));
    printf("recommit zeroed %d\n", VirtualAlloc(page, 4096, MEM_COMMIT, PAGE_READWRITE) && page[50] == 0);
    printf("bad release %d\n", VirtualFree(page + 4096, 0, MEM_RELEASE));
    printf("release %d\n", VirtualFree(page, 0, MEM_RELEASE));

    SYSTEM_INFO n; GetNativeSystemInfo(&n);
    MEMORYSTATUSEX ms = { sizeof ms }; GlobalMemoryStatusEx(&ms);
    printf("cpus %d mask %d arch %d\n", n.dwNumberOfProcessors >= 4, n.dwActiveProcessorMask != 0, n.wProcessorArchitecture);
    printf("memory %d avail %d load %d\n", ms.ullTotalPhys >= (8ull << 30), ms.ullAvailPhys <= ms.ullTotalPhys && ms.ullAvailPhys > 0, ms.dwMemoryLoad <= 100);
    printf("sse2 %d cmpxchg %d\n", IsProcessorFeaturePresent(PF_XMMI64_INSTRUCTIONS_AVAILABLE), IsProcessorFeaturePresent(PF_COMPARE_EXCHANGE_DOUBLE));
    DWORD len = 0; GetLogicalProcessorInformation(NULL, &len);
    SYSTEM_LOGICAL_PROCESSOR_INFORMATION info[256]; int cores = 0;
    if (len <= sizeof info && GetLogicalProcessorInformation(info, &len))
        for (DWORD i = 0; i < len / sizeof *info; i++) cores += info[i].Relationship == RelationProcessorCore;
    printf("cores %d\n", cores >= 1 && cores <= (int)n.dwNumberOfProcessors);
    printf("current cpu %d\n", GetCurrentProcessorNumber() < n.dwNumberOfProcessors);
    return 0;
}
