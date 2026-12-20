// Data built into the program's resource section, found by number and by name.
#include <windows.h>
#include <stdio.h>
static void show(const char *what, HRSRC r) {
    if (!r) { printf("%s: not found, error %lu\n", what, GetLastError()); return; }
    printf("%s: \"%s\", %lu bytes\n", what, (const char *)LockResource(LoadResource(NULL, r)), SizeofResource(NULL, r));
}
int main(void) {
    show("101", FindResourceW(NULL, MAKEINTRESOURCEW(101), (LPCWSTR)RT_RCDATA));
    show("#101", FindResourceA(NULL, "#101", (LPCSTR)RT_RCDATA));
    show("greeting", FindResourceA(GetModuleHandleA(NULL), "Greeting", (LPCSTR)RT_RCDATA));
    show("ex", FindResourceExW(NULL, (LPCWSTR)RT_RCDATA, L"GREETING", 0));
    show("absent name", FindResourceA(NULL, "nothing", (LPCSTR)RT_RCDATA));
    show("absent type", FindResourceA(NULL, MAKEINTRESOURCEA(101), (LPCSTR)RT_VERSION));
    return 0;
}
