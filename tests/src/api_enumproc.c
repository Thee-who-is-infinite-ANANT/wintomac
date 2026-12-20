// EnumProcesses, loaded on demand from psapi as engines do: the list holds this process.
#include <windows.h>
#include <stdio.h>
int main(void) {
    BOOL (WINAPI *enum_processes)(DWORD *, DWORD, DWORD *) =
        (void *)GetProcAddress(LoadLibraryA("psapi.dll"), "EnumProcesses");
    DWORD ids[1024], bytes = 0, found = 0;
    printf("found the function: %d\n", enum_processes != NULL);
    if (!enum_processes || !enum_processes(ids, sizeof ids, &bytes)) return 1;
    for (DWORD i = 0; i < bytes / sizeof *ids; i++) found |= ids[i] == GetCurrentProcessId();
    printf("this process is listed: %lu\n", found);
    return 0;
}
