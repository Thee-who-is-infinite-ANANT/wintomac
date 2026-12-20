// Win32 string, code page, number and time functions, compared with what Wine prints.
#include <stdio.h>
#include <string.h>
#include <windows.h>

#define E() (unsigned long)GetLastError()
static void wide(const WCHAR *w, int n) { for (int i = 0; i < n; i++) printf("%04x ", w[i]); puts(""); }
#define R(x) do { SetLastError(0); long long r_ = (long long)(x); printf("%s -> %lld, %lu\n", #x, r_, r_ ? 0 : E()); } while (0)

int main(void) {
    WCHAR w[64]; char a[128]; BOOL used;
    setvbuf(stdout, NULL, _IONBF, 0);
    puts("-- code pages");
    R(MultiByteToWideChar(CP_UTF8, 0, "h\xc3\xa9\xe2\x82\xac\xf0\x9f\x98\x80", -1, NULL, 0));
    int n = MultiByteToWideChar(CP_UTF8, 0, "h\xc3\xa9\xe2\x82\xac\xf0\x9f\x98\x80", -1, w, 64); wide(w, n);
    n = MultiByteToWideChar(CP_UTF8, 0, "a\xff" "b", 3, w, 64); wide(w, n);
    R(MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, "a\xff", 2, w, 64));
    R(MultiByteToWideChar(CP_UTF8, 0, "abcdef", -1, w, 3));
    n = MultiByteToWideChar(1252, 0, "\x80\x93\xe9", 3, w, 64); wide(w, n);
    R(WideCharToMultiByte(CP_UTF8, 0, L"h\x00e9\x20ac", -1, NULL, 0, NULL, NULL));
    memset(a, 0, sizeof a); used = 7; n = WideCharToMultiByte(1252, 0, L"\x20ac\x4e00z", 3, a, 64, NULL, &used); printf("%d %02x %02x %02x %d\n", n, (unsigned char)a[0], (unsigned char)a[1], (unsigned char)a[2], used);
    R(WideCharToMultiByte(CP_UTF8, 0, L"abcdef", -1, a, 3, NULL, NULL));

    puts("-- strings");
    R(lstrlenA("hello")); R(lstrcmpA("a", "B") < 0); R(lstrcmpA("abc", "Abc") < 0); R(lstrcmpA("b", "a") > 0); R(lstrcmpiA("abc", "ABC"));
    R(CompareStringA(LOCALE_INVARIANT, NORM_IGNORECASE, "abc", -1, "ABD", -1));
    R(CompareStringOrdinal(L"abc", -1, L"ABC", -1, TRUE)); R(CompareStringOrdinal(L"a", 1, L"B", 1, FALSE));
    lstrcpynA(a, "abcdefgh", 4); puts(a);
    char up[] = "MiXeD 123"; CharUpperA(up); puts(up); CharLowerA(up); puts(up);
    R(IsCharAlphaA('a')); R(IsCharAlphaA('1'));
    wsprintfA(a, "%d|%05u|%x|%X|%s|%c|%-4d|%I64d|%.3s", -7, 42u, 255, 255, "str", 'z', 5, 1LL << 40, "abcdef"); puts(a);

    puts("-- formatting");
    DWORD got = FormatMessageA(FORMAT_MESSAGE_FROM_STRING | FORMAT_MESSAGE_ARGUMENT_ARRAY, "%1 and %2!d! %%", 0, 0, a, sizeof a, (va_list *)(DWORD_PTR[]){ (DWORD_PTR)"one", 2 });
    printf("%lu [%s]\n", got, a);
    R(GetNumberFormatA(LOCALE_INVARIANT, 0, "1234567.5", NULL, a, sizeof a)); puts(a);
    SYSTEMTIME st = { 2024, 3, 0, 5, 7, 8, 9, 10 };
    R(GetDateFormatA(LOCALE_INVARIANT, 0, &st, "yyyy-MM-dd ddd dddd MMM MMMM d M yy", a, sizeof a)); puts(a);
    R(GetTimeFormatA(LOCALE_INVARIANT, 0, &st, "HH:mm:ss h:m:s tt 'at'", a, sizeof a)); puts(a);

    puts("-- time");
    FILETIME ft, lt; SYSTEMTIME back;
    R(SystemTimeToFileTime(&st, &ft)); printf("%08lx %08lx\n", ft.dwHighDateTime, ft.dwLowDateTime);
    R(FileTimeToSystemTime(&ft, &back)); printf("%u-%u-%u dow %u %u:%u:%u.%u\n", back.wYear, back.wMonth, back.wDay, back.wDayOfWeek, back.wHour, back.wMinute, back.wSecond, back.wMilliseconds);
    SYSTEMTIME bad = { 2023, 13, 0, 1, 0, 0, 0, 0 }; R(SystemTimeToFileTime(&bad, &ft));
    FILETIME one = { 1, 0 }, two = { 0, 1 }; R(CompareFileTime(&one, &two));
    WORD dd, dt; R(SystemTimeToFileTime(&st, &ft)); R(FileTimeToDosDateTime(&ft, &dd, &dt)); printf("%04x %04x\n", dd, dt);
    R(DosDateTimeToFileTime(dd, dt, &lt)); printf("%08lx %08lx\n", lt.dwHighDateTime, lt.dwLowDateTime);
    R(MulDiv(100, 3, 7)); R(MulDiv(-5, 1, 2)); R(MulDiv(1, 1, 0));
    LARGE_INTEGER q; R(QueryPerformanceFrequency(&q) && q.QuadPart > 0);
    DWORD t0 = GetTickCount(); Sleep(50); printf("slept %d\n", GetTickCount() - t0 >= 30);

    puts("-- environment and modules");
    R(SetEnvironmentVariableA("WTM_T", "value"));
    R(GetEnvironmentVariableA("wtm_t", a, sizeof a)); puts(a);
    R(GetEnvironmentVariableA("WTM_T", a, 2));
    R(ExpandEnvironmentStringsA("<%WTM_T%|%nope%|%", a, sizeof a)); puts(a);
    R(SetEnvironmentVariableA("WTM_T", NULL));
    R(GetEnvironmentVariableA("WTM_T", a, sizeof a));
    R(GetModuleHandleA("kernel32") != NULL); R(GetModuleHandleA("KERNEL32.DLL") != NULL); R(GetProcAddress(GetModuleHandleA("kernel32"), "NoSuchFunction"));
    R(GetProcAddress(GetModuleHandleA("kernel32"), "Sleep") != NULL);
    return 0;
}
