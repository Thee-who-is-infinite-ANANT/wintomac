// C++ iostreams from msvcp140.dll (supplied by the bundled Wine, docs/wine.md): no shim covers any of these.
#include <windows.h>
#include <stdint.h>

// names mapped onto the C++ exports by tools/msvcp140_test.def
__declspec(dllimport) extern char cp_cout;                                   // std::cout
__declspec(dllimport) void *cp_put(void *os, char ch);
__declspec(dllimport) void *cp_write(void *os, const char *s, long long n);
__declspec(dllimport) void *cp_flush(void *os);
__declspec(dllimport) void *cp_int(void *os, int v);                         // operator<<
__declspec(dllimport) void *cp_double(void *os, double v);
__declspec(dllimport) void *cp_u64(void *os, uint64_t v);

int main(void) {
    void *cout = &cp_cout;
    static const int ints[] = { 0, 42, -7, 2147483647 };
    static const double dbls[] = { 0.5, -2.25, 3.14159265358979, 1e20 };
    cp_write(cout, "ints:", 5);
    for (int i = 0; i < 4; i++) { cp_put(cout, ' '); cp_int(cout, ints[i]); }
    cp_put(cout, '\n');
    cp_write(cout, "doubles:", 8);
    for (int i = 0; i < 4; i++) { cp_put(cout, ' '); cp_double(cout, dbls[i]); }
    cp_put(cout, '\n');
    cp_write(cout, "u64: ", 5);
    cp_u64(cout, 18446744073709551615ull);
    cp_put(cout, '\n');
    cp_flush(cout);
    return 0;
}
