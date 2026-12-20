// Stands in for Wine's ntdll.so, of which DXMT's winemetal.so uses one call. Built as build/dxmt/ntdll.so.
void (*wintomac_set_event)(void *handle);
int NtSetEvent(void *handle, void *previous) {
    if (previous) *(int *)previous = 0;
    if (wintomac_set_event) wintomac_set_event(handle);
    return 0;
}
