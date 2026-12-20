// Files and folders the way asset loaders use them. Compared with Wine.
#include <stdio.h>
#include <string.h>
#include <windows.h>
#define R(x) do { SetLastError(0); long long r_ = (long long)(x); DWORD e_ = GetLastError(); printf("%s -> %lld, %lu\n", #x, r_, r_ ? 0ul : e_); } while (0)

static void list(const char *pat) {
    WIN32_FIND_DATAA f; char names[32][64]; int n = 0;
    HANDLE h = FindFirstFileA(pat, &f);
    if (h == INVALID_HANDLE_VALUE) { printf("%s: none %lu\n", pat, GetLastError()); return; }
    do if (strcmp(f.cFileName, ".") && strcmp(f.cFileName, "..") && n < 32) snprintf(names[n++], 64, "%s%s%s", f.cFileName, f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ? "/" : "", ""); while (FindNextFileA(h, &f));
    DWORD e = GetLastError(); FindClose(h);
    for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if (lstrcmpiA(names[j], names[i]) < 0) { char t[64]; strcpy(t, names[i]); strcpy(names[i], names[j]); strcpy(names[j], t); }
    printf("%s:", pat); for (int i = 0; i < n; i++) printf(" %s", names[i]); printf(" (%lu)\n", e);
}
static void put(const char *p, const char *s) { HANDLE h = CreateFileA(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); DWORD n; WriteFile(h, s, (DWORD)strlen(s), &n, NULL); CloseHandle(h); }

int main(void) {
    R(CreateDirectoryA("Assets", NULL)); R(CreateDirectoryA("assets", NULL)); R(CreateDirectoryA("Assets\\Textures\\x", NULL));
    R(CreateDirectoryA("Assets\\Textures", NULL));
    put("Assets\\Textures\\Brick.DDS", "brickbrick"); put("Assets/Textures/stone.dds", "stone"); put("Assets\\Textures\\readme", "r");
    R(GetFileAttributesA("ASSETS\\TEXTURES\\BRICK.dds") != INVALID_FILE_ATTRIBUTES);
    R(GetFileAttributesA("assets\\textures\\none") != INVALID_FILE_ATTRIBUTES);
    R(GetFileAttributesA("nodir\\x\\y") != INVALID_FILE_ATTRIBUTES);
    list("assets\\textures\\*"); list("Assets\\Textures\\*.dds"); list("Assets\\Textures\\*.*"); list("Assets\\Textures\\b?ick.*"); list("Assets\\Textures\\*.png"); list("Assets\\*"); list("Assets\\Textures\\stone.dds"); list("Nope\\*");
    R(CreateDirectoryA("Assets\\Textures", NULL)); R(RemoveDirectoryA("Assets\\Textures")); R(DeleteFileA("Assets\\Textures")); R(DeleteFileA("Assets\\missing"));
    HANDLE h = CreateFileA("assets\\textures\\brick.dds", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    R(h != INVALID_HANDLE_VALUE);
    LARGE_INTEGER size, pos, move; R(GetFileSizeEx(h, &size)); printf("size %lld\n", size.QuadPart);
    move.QuadPart = -4; R(SetFilePointerEx(h, move, &pos, FILE_END)); printf("pos %lld\n", pos.QuadPart);
    char buf[32] = { 0 }; DWORD n = 0; R(ReadFile(h, buf, sizeof buf, &n, NULL)); printf("read %lu %s\n", n, buf);
    R(ReadFile(h, buf, sizeof buf, &n, NULL)); printf("read %lu\n", n);
    move.QuadPart = -100; R(SetFilePointerEx(h, move, &pos, FILE_BEGIN));
    R(WriteFile(h, "x", 1, &n, NULL));
    BY_HANDLE_FILE_INFORMATION bi; R(GetFileInformationByHandle(h, &bi)); printf("info %lu dir %d links %lu\n", bi.nFileSizeLow, !!(bi.dwFileAttributes & 16), bi.nNumberOfLinks);
    FILE_STANDARD_INFO st; R(GetFileInformationByHandleEx(h, FileStandardInfo, &st, sizeof st)); printf("std %lld %d\n", st.EndOfFile.QuadPart, st.Directory);
    R(GetFileType(h)); CloseHandle(h);
    R(CreateFileA("Assets\\Textures\\Brick.dds", GENERIC_READ, 0, NULL, CREATE_NEW, 0, NULL) != INVALID_HANDLE_VALUE);
    R(CopyFileA("Assets\\Textures\\stone.dds", "Assets\\copy.dds", TRUE)); R(CopyFileA("Assets\\Textures\\stone.dds", "Assets\\copy.dds", TRUE));
    R(MoveFileA("Assets\\copy.dds", "Assets\\Textures\\stone.dds")); R(MoveFileExA("Assets\\copy.dds", "Assets\\Textures\\stone.dds", MOVEFILE_REPLACE_EXISTING));
    R(MoveFileA("Assets\\Textures", "Assets\\Images")); list("Assets\\Images\\*");
    char full[MAX_PATH], *name = NULL; R(GetFullPathNameA("Assets\\Images\\..\\.\\Images/readme", sizeof full, full, &name) != 0); printf("tail %s name %s\n", strstr(full, "Assets"), name);
    R(DeleteFileA("assets\\images\\BRICK.DDS")); R(DeleteFileA("Assets\\Images\\stone.dds")); R(DeleteFileA("Assets\\Images\\readme"));
    R(RemoveDirectoryA("Assets\\Images")); R(RemoveDirectoryA("Assets"));
    return 0;
}
