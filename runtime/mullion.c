// Work around a clear that Mullion (third_party/mullion, v0.5.1) loses. It keeps a whole-target
// ClearRenderTargetView back to fold it into the next render pass that draws to the target; when none does and a
// compute shader reads the target instead, the clear is never encoded and the shader reads zero. Unreal Engine 4
// clears its separate-translucency target to alpha 1 like that and multiplies the scene by the alpha: black screen.
// A clear that names a rectangle is not held back, so give a whole-target clear one rectangle covering any target.
// Test: tests/src/dx12mu_clearread.c.
#include <pthread.h>
#include <string.h>

#include "win32.h"

#define E(n) { NULL, #n, sh_##n }

enum { DEVICE_CREATE_ALLOCATOR = 9, DEVICE_CREATE_LIST = 12, LIST_CLEAR_RTV = 48, RELEASE = 2 };

static u64 real_create_device, real_clear_rtv;
static const struct { int32_t left, top, right, bottom; } whole_target = { 0, 0, 16384, 16384 };   // D3D12's largest
static const u8 iid_allocator[16] = { 0xe4, 0xde, 0x02, 0x61, 0x59, 0xaf, 0x09, 0x4b, 0xb9, 0x99, 0xb4, 0x4d, 0x73, 0xf0, 0x9b, 0x24 };
static const u8 iid_list[16] = { 0x0f, 0x0d, 0x16, 0x5b, 0x1b, 0xac, 0x85, 0x41, 0x8b, 0xa8, 0xb3, 0xae, 0x42, 0xa5, 0xa4, 0x55 };

static u64 method(u64 object, int slot) { return LD64(LD64(object) + 8ull * slot); }

SHIM(wintomac_ClearRenderTargetView) {  // (list, rtv, color, NumRects, pRects)
    u64 args[5] = { A1, A2, A3, (u32)A4, AN(5) };
    if (!args[3]) { args[3] = 1; args[4] = (u64)&whole_target; }
    rt_guest_call(c, real_clear_rtv, 5, args);
}

// The command list class is reachable only through an instance: make one and replace the entry in its table.
static void hook_clear(Ctx *c, u64 device) {
    u64 allocator = 0, list = 0;
    u64 a[4] = { device, 0 /* direct */, (u64)iid_allocator, (u64)&allocator };
    if ((int32_t)rt_guest_call(c, method(device, DEVICE_CREATE_ALLOCATOR), 4, a) < 0 || !allocator) return;
    u64 l[7] = { device, 0, 0, allocator, 0, (u64)iid_list, (u64)&list };
    if ((int32_t)rt_guest_call(c, method(device, DEVICE_CREATE_LIST), 7, l) >= 0 && list) {
        real_clear_rtv = method(list, LIST_CLEAR_RTV);
        ST64(LD64(list) + 8ull * LIST_CLEAR_RTV, rt_thunk_for(NULL, "wintomac_ClearRenderTargetView"));
        rt_guest_call(c, method(list, RELEASE), 1, &list);
    }
    rt_guest_call(c, method(allocator, RELEASE), 1, &allocator);
}

SHIM(wintomac_D3D12CreateDevice) {  // (adapter, level, iid, ppDevice)
    u64 args[4] = { A1, A2, A3, A4 };
    u32 hr = (u32)rt_guest_call(c, real_create_device, 4, args);
    static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
    pthread_mutex_lock(&lock);
    if ((int32_t)hr >= 0 && args[3] && LD64(args[3]) && !real_clear_rtv) hook_clear(c, LD64(args[3]));
    pthread_mutex_unlock(&lock);
    RET(hr);
}

// d3d12.dll's D3D12CreateDevice is being bound, by name or by ordinal; returns the address to use instead of target.
u64 rt_mullion_create_device(u64 target) {
    if (!rt_module_is_recompiled("winemetal.dll")) return target;   // not Mullion
    real_create_device = target;
    return rt_thunk_for(NULL, "wintomac_D3D12CreateDevice");
}

const Shim shims_mullion[] = { E(wintomac_ClearRenderTargetView), E(wintomac_D3D12CreateDevice), { NULL, NULL } };
