// A render thread creates the swap chain and presents while the main thread waits for it, as engines do. DXMT
// asks the main thread to set up the window's layer, so this must not deadlock.
#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <d3d11.h>
#include <stdio.h>

static HWND wnd;
static DWORD WINAPI render(void *p) {
    DXGI_SWAP_CHAIN_DESC sd = { 0 };
    sd.BufferDesc.Width = 64; sd.BufferDesc.Height = 64; sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 2; sd.OutputWindow = wnd; sd.Windowed = TRUE;
    D3D_FEATURE_LEVEL want = D3D_FEATURE_LEVEL_11_0, got;
    IDXGISwapChain *chain; ID3D11Device *dev; ID3D11DeviceContext *ctx;
    if (FAILED(D3D11CreateDeviceAndSwapChain(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, &want, 1, D3D11_SDK_VERSION, &sd, &chain, &dev, &got, &ctx))) return 1;
    ID3D11Texture2D *back; ID3D11RenderTargetView *rtv;
    IDXGISwapChain_GetBuffer(chain, 0, &IID_ID3D11Texture2D, (void **)&back);
    ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)back, NULL, &rtv);
    int presented = 0;
    for (int i = 0; i < 30; i++) {
        float colour[4] = { i / 30.0f, 0, 0, 1 };
        ID3D11DeviceContext_ClearRenderTargetView(ctx, rtv, colour);
        presented += SUCCEEDED(IDXGISwapChain_Present(chain, 1, 0));
    }
    return presented;
}

int main(void) {
    wnd = CreateWindowExA(0, "STATIC", "thread", WS_OVERLAPPEDWINDOW, 0, 0, 64, 64, NULL, NULL, NULL, NULL);
    HANDLE t = CreateThread(NULL, 0, render, NULL, 0, NULL);
    DWORD waited = WaitForSingleObject(t, 20000), code = 0;
    GetExitCodeThread(t, &code);
    printf("waited %lu presented %lu\n", waited, code);
    return 0;
}
