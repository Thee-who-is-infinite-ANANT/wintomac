// Registry reads and writes as launchers and engines do them, compared with Wine.
#include <stdio.h>
#include <string.h>
#include <windows.h>
#define R(x) printf("%s -> %ld\n", #x, (long)(x))

int main(void) {
    HKEY k, sub; DWORD disp, type, size, v = 0x12345678, i; char buf[128], name[64];
    RegDeleteTreeA(HKEY_CURRENT_USER, "Software\\wtmtest");
    R(RegOpenKeyExA(HKEY_CURRENT_USER, "Software\\wtmtest", 0, KEY_READ, &k));
    R(RegCreateKeyExA(HKEY_CURRENT_USER, "Software\\wtmtest", 0, NULL, 0, KEY_ALL_ACCESS, NULL, &k, &disp)); R(disp);
    R(RegCreateKeyExA(HKEY_CURRENT_USER, "software\\WTMTEST", 0, NULL, 0, KEY_ALL_ACCESS, NULL, &sub, &disp)); R(disp);
    R(RegSetValueExA(k, "Number", 0, REG_DWORD, (BYTE *)&v, 4));
    R(RegSetValueExA(k, "Path", 0, REG_SZ, (BYTE *)"C:\\game", 8));
    R(RegSetValueExA(k, NULL, 0, REG_SZ, (BYTE *)"default", 8));
    size = 0; R(RegQueryValueExA(k, "path", NULL, &type, NULL, &size)); R(type); R(size);
    size = 3; R(RegQueryValueExA(k, "Path", NULL, &type, (BYTE *)buf, &size)); R(size);
    size = sizeof buf; R(RegQueryValueExA(k, "Path", NULL, &type, (BYTE *)buf, &size)); puts(buf);
    size = sizeof buf; R(RegQueryValueExA(k, "Missing", NULL, &type, (BYTE *)buf, &size));
    size = sizeof buf; R(RegGetValueA(HKEY_CURRENT_USER, "Software\\wtmtest", "Number", RRF_RT_REG_DWORD, &type, buf, &size)); printf("%08lx\n", *(DWORD *)buf);
    size = sizeof buf; R(RegGetValueA(k, NULL, "Number", RRF_RT_REG_SZ, &type, buf, &size));
    R(RegCreateKeyA(k, "Child", &sub)); RegCloseKey(sub);
    for (i = 0; i < 8; i++) { size = sizeof name; if (RegEnumKeyExA(k, i, name, &size, 0, 0, 0, 0)) break; printf("subkey %s\n", name); }
    DWORD keys, values; R(RegQueryInfoKeyA(k, 0, 0, 0, &keys, 0, 0, &values, 0, 0, 0, 0)); printf("%lu keys %lu values\n", keys, values);
    R(RegDeleteValueA(k, "Path")); R(RegDeleteValueA(k, "Path"));
    R(RegDeleteKeyA(k, "Child")); R(RegDeleteKeyA(k, "Child"));
    R(RegDeleteTreeA(HKEY_CURRENT_USER, "Software\\wtmtest"));
    R(RegCloseKey(k));
    return 0;
}
