// An Unreal install, <root>/Game/Binaries/Win64/game.exe beside <root>/Engine (the Makefile lays it out): the engine
// takes the game's name from the folder above Binaries and reaches <root>/Engine with ..\..\..
#include <stdio.h>
#include <string.h>
#include <windows.h>

int main(void) {
    char exe[MAX_PATH], line[64] = "(not found)";
    GetModuleFileNameA(NULL, exe, sizeof exe);
    char *tail = strstr(exe, "\\Game\\Binaries\\Win64\\");
    printf("game folder in the path: %d\n", tail != NULL);
    *strrchr(exe, '\\') = 0;
    if (!SetCurrentDirectoryA(exe)) printf("chdir failed\n");     // as the engine does
    FILE *f = fopen("..\\..\\..\\Engine\\data.txt", "r");
    if (f) { if (!fgets(line, sizeof line, f)) line[0] = 0; fclose(f); }
    line[strcspn(line, "\r\n")] = 0;
    printf("engine data: %s\n", line);
    return 0;
}
