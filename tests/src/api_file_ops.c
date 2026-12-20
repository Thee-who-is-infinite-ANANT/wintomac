// File and directory calls, compared with what Wine prints for the same program.
#include <stdio.h>
#include <string.h>
#include <windows.h>

#define E() (unsigned long)GetLastError()
#define R(x) do { SetLastError(0); long long r_ = (long long)(x); printf("%s -> %lld, %lu\n", #x, r_, r_ && r_ != -1 ? 0 : E()); } while (0)

static int cmpstr(const void *a, const void *b) { return strcmp(a, b); }
static void list(const char *mask) {
    WIN32_FIND_DATAA fd; char names[32][64]; int n = 0;
    SetLastError(0);
    HANDLE h = FindFirstFileA(mask, &fd);
    if (h == INVALID_HANDLE_VALUE) { printf("%s: none, %lu\n", mask, E()); return; }
    do if (n < 32 && strcmp(fd.cFileName, ".") && strcmp(fd.cFileName, ".."))
        snprintf(names[n++], 64, "%s%s", fd.cFileName, fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ? "/" : "");
    while (FindNextFileA(h, &fd));
    printf("%s: end %lu:", mask, E());
    FindClose(h);
    qsort(names, n, 64, cmpstr);
    for (int i = 0; i < n; i++) printf(" %s", names[i]);
    puts("");
}

int main(void) {
    char buf[512]; DWORD n;
    R(CreateDirectoryA("fo", NULL));
    R(CreateDirectoryA("fo", NULL));
    R(CreateDirectoryA("fo\\a\\b", NULL));
    R(CreateDirectoryA("fo\\Sub", NULL));
    HANDLE f = CreateFileA("fo\\One.TXT", GENERIC_READ | GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    printf("create %d, %lu\n", f != INVALID_HANDLE_VALUE, E());
    R(WriteFile(f, "0123456789", 10, &n, NULL));
    R(GetFileSize(f, NULL));
    R(SetFilePointer(f, -4, NULL, FILE_END));
    R(ReadFile(f, buf, 100, &n, NULL)); printf("read %lu [%.*s]\n", n, (int)n, buf);
    R(ReadFile(f, buf, 100, &n, NULL)); printf("at end read %lu\n", n);
    R(SetFilePointer(f, -100, NULL, FILE_BEGIN));
    R(SetFilePointer(f, 20, NULL, FILE_BEGIN));
    R(SetEndOfFile(f));
    LARGE_INTEGER li, zero = { 0 };
    R(GetFileSizeEx(f, &li)); printf("size %lld\n", li.QuadPart);
    li.QuadPart = 3; R(SetFilePointerEx(f, li, NULL, FILE_BEGIN)); R(SetFilePointerEx(f, zero, &li, FILE_CURRENT)); printf("pos %lld\n", li.QuadPart);
    BY_HANDLE_FILE_INFORMATION info;
    R(GetFileInformationByHandle(f, &info)); printf("links %lu size %lu dir %d\n", info.nNumberOfLinks, info.nFileSizeLow, !!(info.dwFileAttributes & 16));
    FILETIME ft = { 0x256d4000, 0x01bf53eb }, back;
    R(SetFileTime(f, NULL, NULL, &ft)); R(GetFileTime(f, NULL, NULL, &back)); printf("time kept %d\n", !memcmp(&ft, &back, sizeof ft));
    R(FlushFileBuffers(f));
    R(CloseHandle(f));

    R(CreateFileA("fo\\missing", GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL) == INVALID_HANDLE_VALUE);
    R((long long)(intptr_t)CreateFileA("fo\\nodir\\x", GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL));
    R((long long)(intptr_t)CreateFileA("fo\\one.txt", GENERIC_WRITE, 0, NULL, CREATE_NEW, 0, NULL));
    f = CreateFileA("FO\\one.txt", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_ALWAYS, 0, NULL);
    printf("open-always existing %d, %lu\n", f != INVALID_HANDLE_VALUE, E());
    R(WriteFile(f, "x", 1, &n, NULL));
    CloseHandle(f);

    R((int)GetFileAttributesA("fo\\Sub"));
    R(GetFileAttributesA("fo\\one.txt") != INVALID_FILE_ATTRIBUTES);
    R((int)GetFileAttributesA("fo\\missing"));
    R((int)GetFileAttributesA("fo\\nodir\\missing"));
    WIN32_FILE_ATTRIBUTE_DATA ad; R(GetFileAttributesExA("fo\\one.txt", GetFileExInfoStandard, &ad)); printf("size %lu\n", ad.nFileSizeLow);

    R(CopyFileA("fo\\one.txt", "fo\\two.dat", TRUE));
    R(CopyFileA("fo\\one.txt", "fo\\two.dat", TRUE));
    R(MoveFileA("fo\\two.dat", "fo\\one.txt"));
    R(MoveFileExA("fo\\two.dat", "fo\\three.dat", MOVEFILE_REPLACE_EXISTING));
    R(DeleteFileA("fo\\two.dat"));
    R(CopyFileA("fo\\one.txt", "fo\\w.dat", TRUE));
    R(MoveFileExW(L"fo\\w.dat", L"fo\\one.txt", 0));
    R(MoveFileExW(L"fo\\w.dat", L"fo\\one.txt", MOVEFILE_REPLACE_EXISTING));
    R(CopyFileA("fo\\one.txt", "fo\\w.dat", TRUE));
    R(DeleteFileA("fo\\w.dat"));
    list("fo\\*");
    list("fo\\*.*");
    list("fo\\*.txt");
    list("fo\\O?e.*");
    list("fo\\*.none");
    list("nodir\\*");

    R(RemoveDirectoryA("fo"));
    R(DeleteFileA("fo\\Sub"));
    R(DeleteFileA("fo\\one.txt"));
    R(DeleteFileA("fo\\three.dat"));
    R(RemoveDirectoryA("fo\\Sub"));
    R(RemoveDirectoryA("fo"));
    R(RemoveDirectoryA("fo"));

    n = GetFullPathNameA("a\\.\\b\\..\\c.txt", sizeof buf, buf, NULL); printf("full tail %s\n", n > 8 ? buf + strlen(buf) - 8 : buf);
    char *part = NULL; GetFullPathNameA("C:/x/y/../z.bin", sizeof buf, buf, &part); printf("%s [%s]\n", buf, part ? part : "");
    R(GetFullPathNameA("C:\\abc", 2, buf, NULL));
    R(SetCurrentDirectoryA("no_such_dir"));
    GetTempPathA(sizeof buf, buf); printf("temp ends with slash %d\n", buf[strlen(buf) - 1] == '\\');
    R(GetDriveTypeA("C:\\"));
    ULARGE_INTEGER fr, tot; R(GetDiskFreeSpaceExA(".", &fr, &tot, NULL)); printf("space sane %d\n", tot.QuadPart >= fr.QuadPart && fr.QuadPart > 0);
    return 0;
}
