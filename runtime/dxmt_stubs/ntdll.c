// Stands in for Wine's ntdll.so: DXMT's winemetal.so uses NtSetEvent, Mullion's also the other two.
// Built as build/dxmt/ntdll.so and build/mullion/ntdll.so.
void (*wintomac_set_event)(void *handle);
int NtSetEvent(void *handle, void *previous) {
    if (previous) *(int *)previous = 0;
    if (wintomac_set_event) wintomac_set_event(handle);
    return 0;
}
// Our handles are not reference counted (DuplicateHandle returns the same one), so closing a duplicate must not
// destroy the program's event.
int NtDuplicateObject(void *src_process, void *src, void *dst_process, void **dst, unsigned access, unsigned attrs, unsigned options) {
    if (dst) *dst = src;
    return 0;
}
int NtClose(void *handle) { return 0; }
