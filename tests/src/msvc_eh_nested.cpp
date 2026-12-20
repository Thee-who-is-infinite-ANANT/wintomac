// MSVC-ABI C++ exceptions, harder shapes: throws and rethrows from inside catch blocks, object lifetimes, recursion.
// Expected output was printed by Wine running the same .exe.
extern "C" int printf(const char *, ...);
extern "C" const void *type_info_vtable[] asm("??_7type_info@@6B@") = { 0 };
void operator delete(void *, unsigned long long) noexcept {}

static int live;
struct Obj {
    int v;
    Obj(int x) : v(x) { live++; printf("  +Obj %d\n", v); }
    Obj(const Obj &o) : v(o.v) { live++; }
    ~Obj() { live--; printf("  -Obj %d\n", v); }
};
__declspec(noinline) static void raise_obj(int v) { throw Obj(v); }
__declspec(noinline) static void raise_int(int v) { throw v; }

__declspec(noinline) static void replaced_in_catch() {   // the first object must die when the second leaves its block
    try {
        try { raise_obj(1); }
        catch (const Obj &o) { printf("got %d, raising 2\n", o.v); raise_obj(2); }
    }
    catch (const Obj &o) { printf("got %d, live=%d\n", o.v, live); }
    printf("replaced: live=%d\n", live);
}
__declspec(noinline) static void rethrow_nested() {      // throw; caught inside the same catch block
    try { raise_obj(3); }
    catch (const Obj &o) {
        try { throw; }
        catch (const Obj &again) { printf("again %d same=%d\n", again.v, &again == &o); }
        printf("after inner, %d still alive live=%d\n", o.v, live);
    }
    printf("rethrow_nested: live=%d\n", live);
}
__declspec(noinline) static void rethrow_twice() {
    try {
        try {
            try { raise_obj(4); }
            catch (const Obj &) { Obj local(40); throw; }
        }
        catch (const Obj &o) { printf("middle %d\n", o.v); Obj local(41); throw; }
    }
    catch (const Obj &o) { printf("outer %d live=%d\n", o.v, live); }
    printf("rethrow_twice: live=%d\n", live);
}
__declspec(noinline) static void deeper_in_catch(int depth) {
    Obj frame(100 + depth);
    try { raise_int(depth); }
    catch (int v) {
        if (depth < 3) {
            try { deeper_in_catch(depth + 1); raise_int(v + 50); }
            catch (int w) { printf("depth %d caught %d (own %d)\n", depth, w, v); }
        }
        printf("leaving catch of depth %d v=%d\n", depth, v);
    }
}
__declspec(noinline) static int many_in_one_catch() {    // more exceptions than any scratch ring, inside a live catch
    int sum = 0;
    try { raise_int(7); }
    catch (int v) {
        for (int i = 0; i < 2000; i++) { try { raise_int(i); } catch (int w) { sum += w; } }
        sum += v;
    }
    return sum;
}
__declspec(noinline) static void objects_in_one_catch() {  // the outer exception outlives many inner ones
    try { raise_obj(5); }
    catch (const Obj &o) {
        for (int i = 0; i < 70; i++) { try { throw i; } catch (int) {} }
        printf("outer still %d live=%d\n", o.v, live);
    }
    printf("objects_in_one_catch: live=%d\n", live);
}
__declspec(noinline) static void sibling_tries() {
    for (int i = 0; i < 3; i++) {
        Obj a(200 + i);
        try { Obj b(210 + i); raise_int(i); }
        catch (int v) { printf("first try %d\n", v); }
        try { Obj c(220 + i); if (i != 1) raise_int(i); printf("no throw %d\n", i); }
        catch (int v) { printf("second try %d\n", v); }
    }
}

int main() {
    replaced_in_catch();
    rethrow_nested();
    rethrow_twice();
    deeper_in_catch(0);
    printf("many %d\n", many_in_one_catch());
    objects_in_one_catch();
    sibling_tries();
    printf("live %d\n", live);
    return 0;
}
