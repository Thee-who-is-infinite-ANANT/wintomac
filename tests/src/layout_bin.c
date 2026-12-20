// A program installed as <app>/bin/game.exe (the Makefile copies it there) finds <app>/data.txt from its own path.
#include <stdio.h>
#include <string.h>
#include <windows.h>

static void show(const char *what, const char *path) {
    char line[64] = "(not found)";
    FILE *f = fopen(path, "r");
    if (f) { if (!fgets(line, sizeof line, f)) line[0] = 0; fclose(f); }
    line[strcspn(line, "\r\n")] = 0;
    printf("%s: %s\n", what, line);
}

int main(void) {
    char exe[MAX_PATH], dir[MAX_PATH], path[MAX_PATH + 32];
    GetModuleFileNameA(NULL, exe, sizeof exe);
    char *file = strrchr(exe, '\\');
    *file = 0;
    char *folder = strrchr(exe, '\\');
    printf("folder: %s, file: %s\n", folder + 1, file + 1);
    strcpy(dir, exe);
    *strrchr(dir, '\\') = 0;                      // <app>
    snprintf(path, sizeof path, "%s\\data.txt", dir);
    show("through the parent", path);
    if (!SetCurrentDirectoryA(exe)) printf("chdir failed\n");
    show("relative to bin", "..\\data.txt");
    GetFullPathNameA("..\\data.txt", sizeof path, path, NULL);
    show("full path", path);
    return 0;
}
