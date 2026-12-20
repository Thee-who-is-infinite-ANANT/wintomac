// MSVC's type_info helpers, called as vcruntime callers do: with a pointer to the data after the vtable pointer,
// { const char *undecorated_cache; char decorated[]; }.
#include <windows.h>
#include <stdio.h>
typedef struct { const char *name; char decorated[32]; } Data;
int main(void) {
    HMODULE m = LoadLibraryA("vcruntime140.dll");
    const char *(*name)(Data *, void *) = (void *)GetProcAddress(m, "__std_type_info_name");
    int (*compare)(const Data *, const Data *) = (void *)GetProcAddress(m, "__std_type_info_compare");
    size_t (*hash)(const Data *) = (void *)GetProcAddress(m, "__std_type_info_hash");
    static Data a = { 0, ".?AVShared@ns@@" }, b = { 0, ".?AVShared@ns@@" }, c = { 0, ".?AUOther@@" };
    static void *list[2];
    printf("name: %s\n", name(&a, list));
    printf("cached: %d\n", a.name != 0 && name(&a, list) == a.name);
    printf("same type: %d, other type: %d\n", compare(&a, &b) == 0, compare(&a, &c) == 0);
    printf("hashes agree: %d\n", hash(&a) == hash(&b) && hash(&a) != hash(&c));
    return 0;
}
