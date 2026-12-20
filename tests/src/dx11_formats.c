// Block-compressed textures (what games ship their art in), multisample resolve and format support queries.
#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { HRESULT hr_ = (x); if (FAILED(hr_)) { printf("FAIL %s = 0x%08lx\n", #x, (unsigned long)hr_); return 1; } } while (0)
static ID3D11Device *dev; static ID3D11DeviceContext *ctx;
static const char *cs = "Texture2D t : register(t0); RWStructuredBuffer<float4> o : register(u0);"
    "[numthreads(1,1,1)] void main() { o[0] = t.Load(int3(1, 1, 0)); }";

int main(void) {
    D3D_FEATURE_LEVEL want = D3D_FEATURE_LEVEL_11_0, got;
    CHECK(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, &want, 1, D3D11_SDK_VERSION, &dev, &got, &ctx));
    ID3DBlob *code, *err;
    CHECK(D3DCompile(cs, strlen(cs), NULL, NULL, NULL, "main", "cs_5_0", 0, 0, &code, &err));
    ID3D11ComputeShader *shader;
    CHECK(ID3D11Device_CreateComputeShader(dev, ID3D10Blob_GetBufferPointer(code), ID3D10Blob_GetBufferSize(code), NULL, &shader));
    D3D11_BUFFER_DESC bd = { 16, D3D11_USAGE_DEFAULT, D3D11_BIND_UNORDERED_ACCESS, 0, D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, 16 };
    D3D11_BUFFER_DESC sd = { 16, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0, 0 };
    ID3D11Buffer *out, *staging; ID3D11UnorderedAccessView *uav;
    CHECK(ID3D11Device_CreateBuffer(dev, &bd, NULL, &out)); CHECK(ID3D11Device_CreateBuffer(dev, &sd, NULL, &staging));
    CHECK(ID3D11Device_CreateUnorderedAccessView(dev, (ID3D11Resource *)out, NULL, &uav));

    // one solid-colour 4x4 block per format
    static const unsigned char bc1[8] = { 0x00, 0xF8, 0x00, 0xF8, 0, 0, 0, 0 };                              // red
    static const unsigned char bc3[16] = { 0x80, 0x80, 0, 0, 0, 0, 0, 0, 0xE0, 0x07, 0xE0, 0x07, 0, 0, 0, 0 };  // green, half alpha
    static const unsigned char bc4[8] = { 0xFF, 0xFF, 0, 0, 0, 0, 0, 0 };
    static const unsigned char bc5[16] = { 0xFF, 0xFF, 0, 0, 0, 0, 0, 0, 0x00, 0x00, 0, 0, 0, 0, 0, 0 };
    static const unsigned char bc7[16] = { 0xC0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x01 };    // mode 6, both ends white
    struct { const char *name; DXGI_FORMAT f; const unsigned char *block; UINT pitch; } t[] = {
        { "bc1", DXGI_FORMAT_BC1_UNORM, bc1, 8 }, { "bc3", DXGI_FORMAT_BC3_UNORM, bc3, 16 }, { "bc4", DXGI_FORMAT_BC4_UNORM, bc4, 8 },
        { "bc5", DXGI_FORMAT_BC5_UNORM, bc5, 16 }, { "bc7", DXGI_FORMAT_BC7_UNORM, bc7, 16 },
    };
    for (int i = 0; i < 5; i++) {
        UINT support = 0; ID3D11Device_CheckFormatSupport(dev, t[i].f, &support);
        D3D11_TEXTURE2D_DESC td = { 4, 4, 1, 1, t[i].f, { 1, 0 }, D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE, 0, 0 };
        D3D11_SUBRESOURCE_DATA data = { t[i].block, t[i].pitch, 0 };
        ID3D11Texture2D *tex; ID3D11ShaderResourceView *srv;
        CHECK(ID3D11Device_CreateTexture2D(dev, &td, &data, &tex));
        CHECK(ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)tex, NULL, &srv));
        ID3D11DeviceContext_CSSetShader(ctx, shader, NULL, 0);
        ID3D11DeviceContext_CSSetShaderResources(ctx, 0, 1, &srv);
        ID3D11DeviceContext_CSSetUnorderedAccessViews(ctx, 0, 1, &uav, NULL);
        ID3D11DeviceContext_Dispatch(ctx, 1, 1, 1);
        ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource *)staging, (ID3D11Resource *)out);
        D3D11_MAPPED_SUBRESOURCE m;
        CHECK(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)staging, 0, D3D11_MAP_READ, 0, &m));
        const float *v = m.pData;
        printf("%s sample %d texel %.2f %.2f %.2f %.2f\n", t[i].name, !!(support & D3D11_FORMAT_SUPPORT_SHADER_SAMPLE), v[0], v[1], v[2], v[3]);
        ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)staging, 0);
    }

    UINT quality = 0; ID3D11Device_CheckMultisampleQualityLevels(dev, DXGI_FORMAT_R8G8B8A8_UNORM, 4, &quality);
    D3D11_TEXTURE2D_DESC ms = { 32, 32, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, { 4, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0, 0 };
    D3D11_TEXTURE2D_DESC one = ms; one.SampleDesc.Count = 1;
    D3D11_TEXTURE2D_DESC rd = one; rd.Usage = D3D11_USAGE_STAGING; rd.BindFlags = 0; rd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D *msaa, *resolved, *read; ID3D11RenderTargetView *rtv;
    CHECK(ID3D11Device_CreateTexture2D(dev, &ms, NULL, &msaa)); CHECK(ID3D11Device_CreateTexture2D(dev, &one, NULL, &resolved));
    CHECK(ID3D11Device_CreateTexture2D(dev, &rd, NULL, &read));
    CHECK(ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)msaa, NULL, &rtv));
    float colour[4] = { 1.0f, 0.2f, 0.4f, 1.0f };
    ID3D11DeviceContext_ClearRenderTargetView(ctx, rtv, colour);
    ID3D11DeviceContext_ResolveSubresource(ctx, (ID3D11Resource *)resolved, 0, (ID3D11Resource *)msaa, 0, DXGI_FORMAT_R8G8B8A8_UNORM);
    ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource *)read, (ID3D11Resource *)resolved);
    D3D11_MAPPED_SUBRESOURCE m;
    CHECK(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)read, 0, D3D11_MAP_READ, 0, &m));
    printf("msaa4 %d resolved %08x\n", quality > 0, *(unsigned *)m.pData);

    D3D11_QUERY_DESC qd = { D3D11_QUERY_OCCLUSION, 0 }; ID3D11Query *q; UINT64 pixels = 99;
    CHECK(ID3D11Device_CreateQuery(dev, &qd, &q));
    ID3D11DeviceContext_Begin(ctx, (ID3D11Asynchronous *)q); ID3D11DeviceContext_End(ctx, (ID3D11Asynchronous *)q);
    for (int i = 0; i < 5000 && ID3D11DeviceContext_GetData(ctx, (ID3D11Asynchronous *)q, &pixels, sizeof pixels, 0) != S_OK; i++) Sleep(1);
    printf("empty occlusion %llu\n", (unsigned long long)pixels);
    return 0;
}
