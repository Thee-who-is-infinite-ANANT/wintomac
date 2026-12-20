// MSVC-ABI C++ exceptions (__CxxFrameHandler3 / _CxxThrowException), as cl.exe programs raise them. Built by clang for
// x86_64-pc-windows-msvc without any Microsoft headers; expected output was printed by Wine running the same .exe.
extern "C" int printf(const char *, ...);

// the type_info vtable lives in the CRT; only the decorated names are compared, so any address will do
extern "C" const void *type_info_vtable[] asm("??_7type_info@@6B@") = { 0 };

void operator delete(void *, unsigned long long) noexcept {}   // only the unused deleting destructors want it

static int live;   // objects constructed and not yet destroyed
struct Guard {
    int id;
    Guard(int i) : id(i) { live++; }
    ~Guard() { live--; printf("  ~Guard %d\n", id); }
};
struct Base {
    int code;
    Base(int c) : code(c) { live++; }
    Base(const Base &o) : code(o.code) { live++; }
    virtual ~Base() { live--; }
    virtual int kind() const { return 1; }
};
struct Derived : Base {
    int extra;
    Derived(int c, int e) : Base(c), extra(e) {}
    int kind() const override { return 2; }
};
struct Other { int a, b; };

__declspec(noinline) static void raise_int(int v) { Guard g(v); throw v; }
__declspec(noinline) static void deep(int n) { Guard g(100 + n); if (n) deep(n - 1); else throw Derived(7, 9); }
__declspec(noinline) static void raise_other() { throw Other{ 3, 4 }; }

__declspec(noinline) static void simple() {
    try { raise_int(1); }
    catch (int v) { printf("caught int %d\n", v); }
}
__declspec(noinline) static void through_frames() {
    Guard outer(50);
    try { deep(3); }
    catch (const Base &b) { printf("caught base code=%d kind=%d\n", b.code, b.kind()); }
    printf("after through_frames live=%d\n", live);
}
__declspec(noinline) static void by_value() {
    try { deep(0); }
    catch (Base b) { printf("by value code=%d kind=%d\n", b.code, b.kind()); }
}
__declspec(noinline) static void which_handler(int n) {
    try {
        if (n == 0) raise_int(2);
        if (n == 1) raise_other();
        if (n == 2) throw 2.5;
        if (n == 3) throw "text";
    }
    catch (int v) { printf("int %d\n", v); }
    catch (const Other &o) { printf("other %d %d\n", o.a, o.b); }
    catch (const char *s) { printf("string %s\n", s); }
    catch (...) { printf("something else\n"); }
}
__declspec(noinline) static void rethrow() {
    try {
        try { deep(1); }
        catch (const Base &b) { printf("inner saw %d, rethrowing\n", b.code); throw; }
    }
    catch (const Derived &d) { printf("outer got derived %d %d\n", d.code, d.extra); }
}
__declspec(noinline) static void throw_from_catch() {
    try {
        Guard g(60);
        try { raise_int(3); }
        catch (int v) { Guard h(61); printf("first %d\n", v); throw Other{ v, v + 1 }; }
    }
    catch (const Other &o) { printf("second %d %d\n", o.a, o.b); }
}
__declspec(noinline) static void nested_in_catch() {
    try { raise_int(4); }
    catch (int v) {
        try { raise_int(v + 1); }
        catch (int w) { printf("nested %d inside %d\n", w, v); }
        printf("still %d\n", v);
    }
}
__declspec(noinline) static int return_from_catch(int v) {
    try { raise_int(v); }
    catch (int x) { return x * 10; }
    return -1;
}

int main() {
    simple();
    through_frames();
    by_value();
    for (int i = 0; i < 4; i++) which_handler(i);
    rethrow();
    throw_from_catch();
    nested_in_catch();
    printf("returned %d\n", return_from_catch(5));
    int sum = 0;
    for (int i = 0; i < 500; i++) {
        try { try { throw i; } catch (int v) { if (v & 1) throw; sum += v; } }
        catch (int v) { sum -= v; }
    }
    printf("sum %d\n", sum);
    printf("live %d\n", live);
    return 0;
}
