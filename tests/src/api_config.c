// Heaps, INI files and command lines: what engines do at start-up. Compared with Wine.
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <shellapi.h>
#define R(x) do { long long r_ = (long long)(x); printf("%s -> %lld\n", #x, r_); } while (0)

int main(void) {
    HANDLE h = HeapCreate(0, 0, 0);
    char *p = HeapAlloc(h, HEAP_ZERO_MEMORY, 100);
    printf("zeroed %d aligned %d\n", p && !p[0] && !p[99], !((ULONG_PTR)p & 15));
    R(HeapSize(h, 0, p) >= 100);
    p[99] = 'z'; p = HeapReAlloc(h, HEAP_ZERO_MEMORY, p, 5000);
    printf("kept %d grown-zero %d\n", p[99] == 'z', !p[100] && !p[4999]);
    R(HeapValidate(h, 0, p)); R(HeapFree(h, 0, p)); R(HeapDestroy(h));
    HANDLE list[64]; R(GetProcessHeaps(64, list) >= 1);
    void *a = VirtualAlloc(NULL, 100, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); R(a != NULL); VirtualFree(a, 0, MEM_RELEASE);

    FILE *f = fopen("test.ini", "wb");
    fputs("; comment\r\n[Video]\r\nWidth=1920\r\n  Height = 1080 \r\nName=\"quoted value\"\r\nBad\r\n[Audio]\r\nVolume=-5\r\n", f);
    fclose(f);
    char full[512], buf[256]; GetFullPathNameA("test.ini", sizeof full, full, NULL);
    DWORD n = GetPrivateProfileStringA("video", "WIDTH", "def", buf, sizeof buf, full); printf("%lu [%s]\n", n, buf);
    GetPrivateProfileStringA("Video", "Height", "def", buf, sizeof buf, full); printf("[%s]\n", buf);
    GetPrivateProfileStringA("Video", "Name", "def", buf, sizeof buf, full); printf("[%s]\n", buf);
    n = GetPrivateProfileStringA("Video", "Missing", "fallback  ", buf, sizeof buf, full); printf("%lu [%s]\n", n, buf);
    n = GetPrivateProfileStringA("Video", "Width", "", buf, 3, full); printf("%lu [%s]\n", n, buf);
    R(GetPrivateProfileIntA("Audio", "Volume", 7, full)); R(GetPrivateProfileIntA("Audio", "None", 7, full));
    n = GetPrivateProfileStringA("Audio", NULL, "", buf, sizeof buf, full); printf("%lu keys:", n); for (char *k = buf; *k; k += strlen(k) + 1) printf(" %s", k); puts("");
    n = GetPrivateProfileStringA(NULL, NULL, "", buf, sizeof buf, full); printf("%lu sections:", n); for (char *k = buf; *k; k += strlen(k) + 1) printf(" %s", k); puts("");
    R(WritePrivateProfileStringA("Video", "Width", "800", full)); R(GetPrivateProfileIntA("Video", "Width", 0, full));
    R(WritePrivateProfileStringA("New", "Key", "v", full)); GetPrivateProfileStringA("New", "Key", "", buf, sizeof buf, full); puts(buf);
    R(WritePrivateProfileStringA("Audio", "Volume", NULL, full)); R(GetPrivateProfileIntA("Audio", "Volume", 42, full));
    DeleteFileA("test.ini");

    int argc; LPWSTR *argv = CommandLineToArgvW(L"\"C:\\a b\\x.exe\" one \"two three\" fo\\\"ur \"\" tr\\\\\"ail end\"", &argc);
    printf("argc %d\n", argc);
    for (int i = 0; i < argc; i++) printf("<%ls>", argv[i]);
    puts(""); LocalFree(argv);
    return 0;
}
