// The other half of DXMT (third_party/dxmt, Direct3D 11 on Metal): its recompiled winemetal.dll reaches the
// native winemetal.so the way it would under Wine, through ntdll's unix-call dispatcher. Arguments are pointers
// into memory both sides share, so they pass straight through.
#include <dispatch/dispatch.h>
#include <dlfcn.h>
#include <mach-o/dyld.h>
#include <mach-o/getsect.h>
#include <mach/mach.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <unistd.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "win32.h"

void *user32_metal_layer(u64 hwnd);

static void *metal_layer(void *hwnd) { return user32_metal_layer((u64)hwnd); }
static void set_event(void *handle) {   // called on a Metal completion thread
    Ctx *c = rt_foreign_ctx();
    u64 t = rt_thunk_for(NULL, "SetEvent");
    u64 arg = (u64)handle;
    if (t) rt_guest_call(c, t, 1, &arg);
}

static void **unix_funcs;
int rt_dxmt_active(void) { return unix_funcs != NULL; }

// DXMT sets up window layers with dispatch_sync(main queue). Under Wine the Mac's main thread is Wine's own; here
// it runs the program, which may be blocked waiting for the very thread that asks (a render thread creating its
// swap chain). Core Animation accepts layer changes from any thread, so that one call runs in place instead.
static void layer_sync(dispatch_queue_t queue, dispatch_block_t block) {
    if (queue != dispatch_get_main_queue()) { dispatch_sync(queue, block); return; }
    block();
    ((void (*)(id, SEL))objc_msgSend)((id)objc_getClass("CATransaction"), sel_registerName("flush"));
}
static void rebind_dispatch_sync(const void *inside) {   // point winemetal.so's imported dispatch_sync at layer_sync
    Dl_info info;
    if (!dladdr(inside, &info)) return;
    const struct mach_header_64 *image = info.dli_fbase;
    void *real = dlsym(RTLD_DEFAULT, "dispatch_sync");
    static const char *const sections[][2] = { { "__DATA_CONST", "__got" }, { "__DATA", "__got" }, { "__DATA", "__la_symbol_ptr" } };
    int patched = 0;
    for (int k = 0; k < 3; k++) {
        unsigned long size = 0;
        void **slot = (void **)getsectiondata(image, sections[k][0], sections[k][1], &size);
        for (unsigned long i = 0; slot && i < size / sizeof *slot; i++) {
            if (slot[i] != real) continue;
            uintptr_t page = (uintptr_t)&slot[i] & ~((uintptr_t)getpagesize() - 1);
            if (vm_protect(mach_task_self(), page, (vm_size_t)getpagesize(), 0, VM_PROT_READ | VM_PROT_WRITE | VM_PROT_COPY)) continue;
            slot[i] = (void *)layer_sync; patched++;
        }
    }
    if (!patched) rt_log("dxmt: could not redirect dispatch_sync; creating a swap chain off the main thread may hang");
}
static pthread_once_t load_once = PTHREAD_ONCE_INIT;
static void *open_in(const char *dir, const char *name) {
    char path[4096]; snprintf(path, sizeof path, "%s/%s", dir, name);
    void *h = dlopen(path, RTLD_NOW | RTLD_GLOBAL);
    if (!h) rt_log("dxmt: %s", dlerror());
    return h;
}
static void load(void) {
    char dir[4096];
    const char *env = getenv("WINTOMAC_DXMT");
    if (env) snprintf(dir, sizeof dir, "%s", env);
    else {   // next to the program: build/<game>.bin and build/dxmt/
        uint32_t n = sizeof dir - 8;
        if (_NSGetExecutablePath(dir, &n)) return;
        char *slash = strrchr(dir, '/');
        strcpy(slash ? slash : dir, slash ? "/dxmt" : "dxmt");
    }
    void *nt = open_in(dir, "ntdll.so"), *mac = open_in(dir, "winemac.so"), *metal = open_in(dir, "winemetal.so");
    if (!nt || !mac || !metal) return;
    *(void (**)(void *))dlsym(nt, "wintomac_set_event") = set_event;
    *(void *(**)(void *))dlsym(mac, "wintomac_metal_layer") = metal_layer;
    unix_funcs = dlsym(metal, "__wine_unix_call_funcs");
    if (unix_funcs) rebind_dispatch_sync(unix_funcs);
}

SHIM(NtQueryVirtualMemory) {  // only winecrt0's question: where are this module's unix calls? (class 1000)
    if ((u32)A3 != 1000) RET(0xC00000BBu);   // STATUS_NOT_SUPPORTED
    pthread_once(&load_once, load);
    if (!unix_funcs) RET(0xC0000135u);       // STATUS_DLL_NOT_FOUND
    ST64(A4, (u64)unix_funcs);
    RET(0);
}
SHIM(__wine_unix_call) {  // (handle, code, args)
    void **funcs = (void **)A1;
    u32 code = (u32)A2;
    if (!funcs || funcs != unix_funcs || code >= 1024 || !funcs[code]) RET(0xC000000Du);
    RET(((int (*)(void *))funcs[code])((void *)A3));
}

// The kernel-mode driver interface DXMT probes for shared resources and keyed mutexes: not offered.
SHIM(d3dkmt_unsupported) { RET(0xC00000BBu); }   // STATUS_NOT_SUPPORTED

SHIM(NtQuerySemaphore) { RET(0xC00000BBu); }
SHIM(NtQueryInformationThread) { RET(0xC0000003u); }   // STATUS_INVALID_INFO_CLASS: asked for a thread name

const Shim shims_dxmt[] = {
#define E(n) { NULL, #n, sh_##n }
    E(NtQueryVirtualMemory), E(__wine_unix_call), E(NtQuerySemaphore), E(NtQueryInformationThread),
#define K(n) { NULL, #n, sh_d3dkmt_unsupported }
    K(D3DKMTAcquireKeyedMutex),
    K(D3DKMTCloseAdapter),
    K(D3DKMTCreateAllocation2),
    K(D3DKMTCreateDevice),
    K(D3DKMTCreateKeyedMutex2),
    K(D3DKMTCreateSynchronizationObject2),
    K(D3DKMTDestroyAllocation),
    K(D3DKMTDestroyDevice),
    K(D3DKMTDestroyKeyedMutex),
    K(D3DKMTDestroySynchronizationObject),
    K(D3DKMTEscape),
    K(D3DKMTOpenAdapterFromLuid),
    K(D3DKMTOpenKeyedMutex2),
    K(D3DKMTOpenNtHandleFromName),
    K(D3DKMTOpenResource2),
    K(D3DKMTOpenResourceFromNtHandle),
    K(D3DKMTOpenSyncObjectFromNtHandle2),
    K(D3DKMTQueryResourceInfo),
    K(D3DKMTQueryResourceInfoFromNtHandle),
    K(D3DKMTReleaseKeyedMutex),
    K(D3DKMTShareObjects),
    { NULL, NULL, NULL }
};
