// Reading pixels back from Direct3D 11: the window's back buffer, odd row sizes, partial copies and Map of a
// buffer. A pattern goes in; every pixel must come out unchanged.
#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <d3d11.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

#define CHECK(x) do { HRESULT hr_ = (x); if (FAILED(hr_)) { printf("FAIL %s = 0x%08lx\n", #x, (unsigned long)hr_); return 1; } } while (0)
static ID3D11Device *dev; static ID3D11DeviceContext *ctx;

static uint32_t pattern(int x, int y) { return 0xFF000000u | (uint32_t)((x * 7 + y * 3) & 255) | (uint32_t)((y * 5) & 255) << 8 | (uint32_t)((x ^ y) & 255) << 16; }

// copies `src` (or a box of it) into a staging texture and counts pixels that differ from the pattern
static int check(const char *what, ID3D11Texture2D *src, int w, int h, int bx, int by, int bw, int bh) {
    D3D11_TEXTURE2D_DESC td; ID3D11Texture2D_GetDesc(src, &td);
    td.Width = (UINT)bw; td.Height = (UINT)bh; td.Usage = D3D11_USAGE_STAGING; td.BindFlags = 0; td.CPUAccessFlags = D3D11_CPU_ACCESS_READ; td.MiscFlags = 0;
    ID3D11Texture2D *staging;
    CHECK(ID3D11Device_CreateTexture2D(dev, &td, NULL, &staging));
    D3D11_BOX box = { (UINT)bx, (UINT)by, 0, (UINT)(bx + bw), (UINT)(by + bh), 1 };
    ID3D11DeviceContext_CopySubresourceRegion(ctx, (ID3D11Resource *)staging, 0, 0, 0, 0, (ID3D11Resource *)src, 0,
                                             bw == w && bh == h ? NULL : &box);
    D3D11_MAPPED_SUBRESOURCE m;
    CHECK(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)staging, 0, D3D11_MAP_READ, 0, &m));
    int bad = 0;
    for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++)
        bad += *(uint32_t *)((uint8_t *)m.pData + (size_t)y * m.RowPitch + 4 * x) != pattern(bx + x, by + y);
    ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)staging, 0);
    ID3D11Texture2D_Release(staging);
    printf("%s %dx%d: %d wrong pixels\n", what, bw, bh, bad);
    return 0;
}

int main(void) {
    enum { W = 317, H = 203 };
    HWND wnd = CreateWindowExA(0, "STATIC", "readback", WS_OVERLAPPEDWINDOW, 0, 0, W, H, NULL, NULL, NULL, NULL);
    DXGI_SWAP_CHAIN_DESC sd = { 0 };
    sd.BufferDesc.Width = W; sd.BufferDesc.Height = H; sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 1; sd.OutputWindow = wnd; sd.Windowed = TRUE;
    IDXGISwapChain *chain;
    D3D_FEATURE_LEVEL want = D3D_FEATURE_LEVEL_11_0, got;
    CHECK(D3D11CreateDeviceAndSwapChain(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, &want, 1, D3D11_SDK_VERSION, &sd, &chain, &dev, &got, &ctx));
    uint32_t *pix = malloc(W * H * 4);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) pix[y * W + x] = pattern(x, y);

    ID3D11Texture2D *back;
    CHECK(IDXGISwapChain_GetBuffer(chain, 0, &IID_ID3D11Texture2D, (void **)&back));
    for (int frame = 0; frame < 3; frame++) {
        ID3D11DeviceContext_UpdateSubresource(ctx, (ID3D11Resource *)back, 0, NULL, pix, W * 4, 0);
        if (check("back buffer", back, W, H, 0, 0, W, H)) return 1;
        CHECK(IDXGISwapChain_Present(chain, 0, 0));
    }
    D3D11_TEXTURE2D_DESC td = { W, H, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0, 0 };
    D3D11_SUBRESOURCE_DATA data = { pix, W * 4, 0 };
    ID3D11Texture2D *tex;
    CHECK(ID3D11Device_CreateTexture2D(dev, &td, &data, &tex));
    if (check("texture", tex, W, H, 0, 0, W, H) || check("box", tex, W, H, 13, 7, 101, 55)) return 1;

    D3D11_BUFFER_DESC bd = { W * H * 4, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0, 0 };
    D3D11_SUBRESOURCE_DATA bdata = { pix, 0, 0 };
    ID3D11Buffer *buf;
    CHECK(ID3D11Device_CreateBuffer(dev, &bd, &bdata, &buf));
    D3D11_MAPPED_SUBRESOURCE m;
    CHECK(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)buf, 0, D3D11_MAP_READ, 0, &m));
    printf("buffer: %s\n", memcmp(m.pData, pix, W * H * 4) ? "differs" : "same");
    ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)buf, 0);
    return 0;
}
