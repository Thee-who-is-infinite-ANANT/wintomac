// _Gettnames / _W_Gettnames hand out a copy the caller frees (msvcp140's time facets do): a second call and free
// must work. Expected output is also what the bundled Wine prints.
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>

int main(void) {
    typedef char **(__cdecl *get_t)(void);
    HMODULE crt = LoadLibraryA("ucrtbase.dll");
    get_t get = (get_t)(void *)GetProcAddress(crt, "_Gettnames");
    get_t wget = (get_t)(void *)GetProcAddress(crt, "_W_Gettnames");
    void (__cdecl *release)(void *) = (void (__cdecl *)(void *))(void *)GetProcAddress(crt, "free");
    for (int round = 0; round < 3; round++) {
        char **a = get(), **b = get(), **w = wget();
        printf("distinct %d %d, %s %s %s %s\n", a != b, a != w, a[0], a[7], b[14], b[26]);
        release(a); release(b); release(w);
    }
    return 0;
}
