// Text conversion and formatting used by UI, paths and logs. Compared with Wine.
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <windows.h>

int main(void) {
    const char *u = "h\xc3\xa9llo \xe2\x82\xac \xf0\x9f\x98\x80";
    WCHAR w[64]; int n = MultiByteToWideChar(CP_UTF8, 0, u, -1, w, 64);
    printf("to wide %d:", n); for (int i = 0; i < n; i++) printf(" %04x", w[i]); puts("");
    printf("size %d\n", MultiByteToWideChar(CP_UTF8, 0, u, -1, NULL, 0));
    char b[64]; int m = WideCharToMultiByte(CP_UTF8, 0, w, -1, b, 64, NULL, NULL); printf("back %d same %d\n", m, !strcmp(b, u));
    int small = WideCharToMultiByte(CP_UTF8, 0, w, -1, b, 3, NULL, NULL); printf("small %d %lu\n", small, GetLastError());
    int bad = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, "a\xff", -1, w, 64); printf("bad %d %lu\n", bad, GetLastError());
    n = MultiByteToWideChar(CP_UTF8, 0, "a\xff" "b", -1, w, 64); printf("replaced %d %04x\n", n, w[1]);
    BOOL used = FALSE; m = WideCharToMultiByte(1252, 0, L"a\x20ac\x4e2d", -1, b, 64, NULL, &used); printf("1252 %d %02x %02x used %d\n", m, (unsigned char)b[1], (unsigned char)b[2], used);
    printf("cmp %d %d %d\n", _wcsicmp(L"HeLLo", L"hello"), lstrcmpiW(L"a", L"B") < 0, _strnicmp("ABCx", "abcy", 3));
    printf("ord %d %d\n", CompareStringOrdinal(L"abc", -1, L"ABC", -1, TRUE), CompareStringOrdinal(L"abc", -1, L"abd", -1, FALSE));
    WCHAR up[] = L"Mixed \xe9 Case"; CharUpperW(up); printf("upper %04x %04x %04x\n", up[0], up[6], up[8]);
    WCHAR f[128]; int k = swprintf(f, 128, L"%ls=%d %5.2f %08X %s %S %c %lld", L"key", -3, 3.14159, 0xbeefu, L"wide", "narrow", L'z', 1234567890123ll);
    printf("swprintf %d [%ls]\n", k, f);
    char a[128]; snprintf(a, sizeof a, "%ls|%-6s|%+d|%#x|%I64u|%zu|%.3s", L"wide", "ab", 5, 255, 18446744073709551615ull, (size_t)42, "abcdef"); printf("[%s]\n", a);
    wsprintfA(a, "%s %04d %lX %c", "ws", 7, 0xfeedul, '!'); printf("[%s]\n", a);
    int x, y; char word[16]; int got = sscanf("width=640 height=480 mode=full", "width=%d height=%d mode=%15s", &x, &y, word); printf("scan %d %d %d %s\n", got, x, y, word);
    printf("conv %ld %.2f %d %lld\n", wcstol(L"-123abc", NULL, 10), wcstod(L"2.5e1x", NULL), _wtoi(L"  77"), _atoi64("-9000000000"));
    printf("tok"); char s[] = "a,b;;c"; char *save; for (char *t = strtok_s(s, ",;", &save); t; t = strtok_s(NULL, ",;", &save)) printf(" %s", t); puts("");
    return 0;
}
