// Stands in for Wine's Mac window driver: winemetal.so asks it for the Metal layer of a window. Here a window's
// "view" is the HWND itself and the runtime supplies the layer. Built as build/dxmt/winemac.so.
#include <stdlib.h>
struct macdrv_win_data { void *hwnd, *cocoa_window, *cocoa_view, *client_cocoa_view; };
void *(*wintomac_metal_layer)(void *hwnd);

static struct macdrv_win_data *get_win_data(void *hwnd) {
    struct macdrv_win_data *d = calloc(1, sizeof *d);
    d->hwnd = d->cocoa_window = d->cocoa_view = d->client_cocoa_view = hwnd;
    return d;
}
static void release_win_data(struct macdrv_win_data *d) { free(d); }
static void *create_metal_view(void *view, void *device) { (void)device; return view; }
static void *get_metal_layer(void *view) { return wintomac_metal_layer ? wintomac_metal_layer(view) : NULL; }
static void release_metal_view(void *view) { (void)view; }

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
