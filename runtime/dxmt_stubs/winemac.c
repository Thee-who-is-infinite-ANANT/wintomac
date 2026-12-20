// Stands in for Wine's Mac window driver: winemetal.so asks it for the Metal layer of a window. The runtime supplies
// the layer. The "view" handed out must be a real Objective-C object (Mullion retains it and asks it for its
// window, which may be nil). Built as build/dxmt/winemac.so and build/mullion/winemac.so.
#include <objc/message.h>
#include <objc/runtime.h>
#include <pthread.h>
#include <stdlib.h>
struct macdrv_win_data { void *hwnd, *cocoa_window, *cocoa_view, *client_cocoa_view; };
void *(*wintomac_metal_layer)(void *hwnd);

static struct macdrv_win_data *get_win_data(void *hwnd) {
    struct macdrv_win_data *d = calloc(1, sizeof *d);
    d->hwnd = d->cocoa_window = d->cocoa_view = d->client_cocoa_view = hwnd;
    return d;
}
static void release_win_data(struct macdrv_win_data *d) { free(d); }
static void *no_window(void *self, void *cmd) { return NULL; }
static Class view_class;
static pthread_once_t once = PTHREAD_ONCE_INIT;
static void make_view_class(void) {
    view_class = objc_allocateClassPair(objc_getClass("NSObject"), "WintomacMetalView", 0);
    class_addMethod(view_class, sel_registerName("window"), (IMP)no_window, "@@:");
    objc_registerClassPair(view_class);
}
static void *create_metal_view(void *hwnd, void *device) {
    pthread_once(&once, make_view_class);
    id view = class_createInstance(view_class, sizeof hwnd);
    *(void **)object_getIndexedIvars(view) = hwnd;
    return view;
}
static void *get_metal_layer(void *view) {
    return wintomac_metal_layer ? wintomac_metal_layer(*(void **)object_getIndexedIvars((id)view)) : NULL;
}
static void release_metal_view(void *view) { if (view) ((void (*)(void *, SEL))objc_msgSend)(view, sel_registerName("release")); }

struct {   // the member order of DXMT's struct macdrv_functions_t
    void *init_display_devices;
    struct macdrv_win_data *(*get_win_data)(void *);
    void (*release_win_data)(struct macdrv_win_data *);
    void *get_cocoa_window, *create_metal_device, *release_metal_device;
    void *(*view_create_metal_view)(void *, void *);
    void *(*view_get_metal_layer)(void *);
    void (*view_release_metal_view)(void *);
    void *on_main_thread;
} macdrv_functions = { 0, get_win_data, release_win_data, 0, 0, 0, create_metal_view, get_metal_layer, release_metal_view, 0 };
