// The machine queries a game makes at start-up to pick its settings. Compared with Wine.
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <psapi.h>
#include <intrin.h>

int main(void) {
    MEMORYSTATUSEX m = { sizeof m };
    BOOL ok = GlobalMemoryStatusEx(&m);
    printf("memory %d total>=4G %d avail ok %d load ok %d virtual ok %d\n", ok, m.ullTotalPhys >= 4ull << 30,
           m.ullAvailPhys > 0 && m.ullAvailPhys <= m.ullTotalPhys, m.dwMemoryLoad <= 100, m.ullTotalVirtual >= 1ull << 40);
    SYSTEM_INFO si; GetNativeSystemInfo(&si);
    printf("arch %u page %lu gran %lu cpus ok %d\n", si.wProcessorArchitecture, si.dwPageSize, si.dwAllocationGranularity, si.dwNumberOfProcessors >= 1);
    ULONGLONG kb = 0; ok = GetPhysicallyInstalledSystemMemory(&kb); printf("installed %d %d\n", ok, kb >= 4ull << 20);
    SIZE_T lp = GetLargePageMinimum(); printf("large page %d\n", lp == 0 || lp == 2 << 20);
    void *g = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, 100); char *p = GlobalLock(g);
    printf("global %d size ok %d\n", p && !p[99], GlobalSize(g) >= 100); GlobalUnlock(g); GlobalFree(g);
    void *l = LocalAlloc(LPTR, 64); printf("local %d size ok %d\n", l != NULL, LocalSize(l) >= 64); LocalFree(l);
    PROCESS_MEMORY_COUNTERS pc = { sizeof pc }; ok = GetProcessMemoryInfo(GetCurrentProcess(), &pc, sizeof pc); printf("working set %d %d\n", ok, pc.WorkingSetSize > 0);
    SYSTEM_POWER_STATUS ps; printf("power %d\n", GetSystemPowerStatus(&ps) != 0);
    printf("debugger %d\n", IsDebuggerPresent());
    BOOL wow = TRUE; printf("wow64 %d %d\n", IsWow64Process(GetCurrentProcess(), &wow), wow);
    int r[4]; __cpuid(r, 1); printf("sse2 %d\n", !!(r[3] & 1 << 26));
    DWORD_PTR pm = 0, sm = 0; ok = GetProcessAffinityMask(GetCurrentProcess(), &pm, &sm); printf("affinity %d %d\n", ok, pm != 0 && (pm & sm) == pm);
    return 0;
}
