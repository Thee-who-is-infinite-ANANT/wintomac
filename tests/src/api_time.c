// Clocks and calendar functions: frame timing, save-file timestamps. Compared with Wine.
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <windows.h>

int main(void) {
    LARGE_INTEGER f, a, b; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a);
    DWORD t0 = GetTickCount(); ULONGLONG t1 = GetTickCount64(); Sleep(120); QueryPerformanceCounter(&b);
    double s = (double)(b.QuadPart - a.QuadPart) / (double)f.QuadPart; DWORD d0 = GetTickCount() - t0; ULONGLONG d1 = GetTickCount64() - t1;
    printf("qpc %d ticks %d %d\n", s > 0.1 && s < 0.6, d0 >= 100 && d0 < 600, d1 >= 100 && d1 < 600);
    FILETIME ft; GetSystemTimeAsFileTime(&ft); ULONGLONG w = (ULONGLONG)ft.dwHighDateTime << 32 | ft.dwLowDateTime;
    long long unix_s = (long long)(w / 10000000ull - 11644473600ull);
    printf("filetime agrees %d\n", llabs(unix_s - (long long)time(NULL)) <= 2);
    SYSTEMTIME st = { 2024, 2, 0, 29, 23, 59, 58, 999 }, back; FILETIME out;
    BOOL ok = SystemTimeToFileTime(&st, &out); printf("to filetime %d %08lx%08lx\n", ok, out.dwHighDateTime, out.dwLowDateTime);
    FileTimeToSystemTime(&out, &back); printf("back %d-%02d-%02d dow %d %02d:%02d:%02d.%03d\n", back.wYear, back.wMonth, back.wDay, back.wDayOfWeek, back.wHour, back.wMinute, back.wSecond, back.wMilliseconds);
    FILETIME local, utc; printf("local round trip %d\n", FileTimeToLocalFileTime(&out, &local) && LocalFileTimeToFileTime(&local, &utc) && !CompareFileTime(&utc, &out));
    time_t when = 1700000000; struct tm *g = gmtime(&when); char buf[128];
    strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S %a %A %b %B %j %y %p %I %%", g); puts(buf);
    struct tm m = *g; m.tm_mday += 40; time_t later = mktime(&m); printf("mktime %d-%d normalised %d\n", m.tm_mon + 1, m.tm_mday, later > when);
    printf("difftime %.0f\n", difftime(later, when) / 86400.0);
    struct tm *l = localtime(&when); printf("local year %d\n", l->tm_year + 1900);
    printf("clock %d\n", clock() >= 0 && CLOCKS_PER_SEC == 1000);
    return 0;
}
