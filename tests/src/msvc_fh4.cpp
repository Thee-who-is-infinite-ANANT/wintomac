// Driver for tests/src/msvc_fh4_frame.s: a function with cl.exe's compressed FH4 tables (clang can't emit them).
// Expected output was printed by Wine running the same .exe.
extern "C" int printf(const char *, ...);
extern "C" const void *type_info_vtable[] asm("??_7type_info@@6B@") = { 0 };
extern "C" int fh4_frame(int mode);
extern "C" void fh4_destroy(int *id) { printf("  destroy %d\n", *id); }
extern "C" void fh4_note(int where, int v) { printf("%s %d\n", where == 1 ? "inner catch" : where == 2 ? "outer catch" : "between", v); }
extern "C" __declspec(noinline) void fh4_raise(int v, int mode) {
    if (mode == 2) return;          // nothing thrown
    if (mode == 3) throw 2.5;       // not caught by the frame: it only unwinds
    throw v;
}
int main() {
    for (int mode = 0; mode < 4; mode++) {
        printf("mode %d\n", mode);
        try { printf("returned %d\n", fh4_frame(mode)); }
        catch (...) { printf("caller caught it\n"); }
    }
    for (int i = 0; i < 3; i++) fh4_frame(2);
    return 0;
}
