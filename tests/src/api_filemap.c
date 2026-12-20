// Memory-mapped files, compared with Wine.
#include <stdio.h>
#include <string.h>
#include <windows.h>
#define E() (unsigned long)GetLastError()

int main(void) {
    DWORD n; char buf[32] = "";
    HANDLE f = CreateFileA("map.bin", GENERIC_READ | GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    WriteFile(f, "hello mapping", 13, &n, NULL);
    HANDLE m = CreateFileMappingA(f, NULL, PAGE_READWRITE, 0, 0x20000, NULL);
    printf("mapping %d size %lu\n", m != NULL, GetFileSize(f, NULL));
    CloseHandle(f);                                   // the mapping keeps the file open
    char *v = MapViewOfFile(m, FILE_MAP_ALL_ACCESS, 0, 0, 0);
    printf("view %d [%.13s]\n", v != NULL, v ? v : "");
    char *w = MapViewOfFile(m, FILE_MAP_WRITE, 0, 0x10000, 4096);
    strcpy(w, "second window");
    printf("aliased %d\n", !strcmp(v + 0x10000, "second window"));
    MEMORY_BASIC_INFORMATION mi; VirtualQuery(v, &mi, sizeof mi);
    printf("query %lu %lu\n", mi.State == MEM_COMMIT, mi.Type == MEM_MAPPED);
    int flushed = FlushViewOfFile(v, 0), first = UnmapViewOfFile(w), second = UnmapViewOfFile(v);
    printf("flush %d unmap %d %d\n", flushed, first, second);
    CloseHandle(m);
    f = CreateFileA("map.bin", GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
    SetFilePointer(f, 0x10000, NULL, FILE_BEGIN); ReadFile(f, buf, 13, &n, NULL);
    printf("on disk [%s]\n", buf);
    CloseHandle(f);

    HANDLE a = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE, 0, 4096, "wtm-shared");
    printf("shared %d %lu\n", a != NULL, E());
    HANDLE b = OpenFileMappingA(FILE_MAP_ALL_ACCESS, FALSE, "wtm-shared");
    char *pa = MapViewOfFile(a, FILE_MAP_ALL_ACCESS, 0, 0, 0), *pb = b ? MapViewOfFile(b, FILE_MAP_ALL_ACCESS, 0, 0, 0) : NULL;
    if (pa && pb) strcpy(pa, "shared text");
    printf("seen through other handle [%s]\n", pb ? pb : "none");
    DeleteFileA("map.bin");
    return 0;
}
