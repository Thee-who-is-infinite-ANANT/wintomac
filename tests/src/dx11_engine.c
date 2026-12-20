// What large Direct3D 11 engines lean on besides drawing: compute with indirect dispatch, deferred contexts,
// queries and mipmap generation. Results are read back and checked.
#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { HRESULT hr_ = (x); if (FAILED(hr_)) { printf("FAIL %s = 0x%08lx\n", #x, (unsigned long)hr_); return 1; } } while (0)
static ID3D11Device *dev; static ID3D11DeviceContext *ctx;

static const char *cs =
    "RWStructuredBuffer<uint> o : register(u0); cbuffer C : register(b0) { uint base; };"
    "[numthreads(16,1,1)] void main(uint3 id : SV_DispatchThreadID) { o[id.x] = base + id.x * id.x; }";

static int sum(ID3D11Buffer *src, ID3D11Buffer *staging, unsigned *out) {
    D3D11_MAPPED_SUBRESOURCE m;
    ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource *)staging, (ID3D11Resource *)src);
    CHECK(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)staging, 0, D3D11_MAP_READ, 0, &m));
    unsigned s = 0; for (int i = 0; i < 256; i++) s += ((unsigned *)m.pData)[i];
    ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)staging, 0);
    *out = s; return 0;
}

int main(void) {
    D3D_FEATURE_LEVEL want = D3D_FEATURE_LEVEL_11_0, got;
    CHECK(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, &want, 1, D3D11_SDK_VERSION, &dev, &got, &ctx));
    ID3DBlob *code, *err;
    CHECK(D3DCompile(cs, strlen(cs), NULL, NULL, NULL, "main", "cs_5_0", 0, 0, &code, &err));
    ID3D11ComputeShader *shader;
    CHECK(ID3D11Device_CreateComputeShader(dev, ID3D10Blob_GetBufferPointer(code), ID3D10Blob_GetBufferSize(code), NULL, &shader));

    D3D11_BUFFER_DESC bd = { 256 * 4, D3D11_USAGE_DEFAULT, D3D11_BIND_UNORDERED_ACCESS, 0, D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, 4 };
    ID3D11Buffer *out, *staging, *cb, *args;
    CHECK(ID3D11Device_CreateBuffer(dev, &bd, NULL, &out));
    D3D11_BUFFER_DESC sd = { 256 * 4, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0, 0 };
    CHECK(ID3D11Device_CreateBuffer(dev, &sd, NULL, &staging));
    ID3D11UnorderedAccessView *uav;
    CHECK(ID3D11Device_CreateUnorderedAccessView(dev, (ID3D11Resource *)out, NULL, &uav));
    D3D11_BUFFER_DESC cd = { 16, D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0 };
    CHECK(ID3D11Device_CreateBuffer(dev, &cd, NULL, &cb));
    UINT groups[3] = { 16, 1, 1 };
    D3D11_BUFFER_DESC ad = { 12, D3D11_USAGE_DEFAULT, 0, 0, D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS, 0 };
    D3D11_SUBRESOURCE_DATA adata = { groups, 0, 0 };
    CHECK(ID3D11Device_CreateBuffer(dev, &ad, &adata, &args));

    D3D11_MAPPED_SUBRESOURCE m;
    CHECK(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m));
    *(unsigned *)m.pData = 5; ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)cb, 0);
    ID3D11DeviceContext_CSSetShader(ctx, shader, NULL, 0);
    ID3D11DeviceContext_CSSetConstantBuffers(ctx, 0, 1, &cb);
    ID3D11DeviceContext_CSSetUnorderedAccessViews(ctx, 0, 1, &uav, NULL);

    D3D11_QUERY_DESC qd = { D3D11_QUERY_EVENT, 0 };
    ID3D11Query *fence; CHECK(ID3D11Device_CreateQuery(dev, &qd, &fence));
    ID3D11DeviceContext_Dispatch(ctx, 16, 1, 1);
    ID3D11DeviceContext_End(ctx, (ID3D11Asynchronous *)fence);
    BOOL finished = FALSE;
    for (int i = 0; i < 5000 && ID3D11DeviceContext_GetData(ctx, (ID3D11Asynchronous *)fence, &finished, sizeof finished, 0) != S_OK; i++) Sleep(1);
    unsigned s; if (sum(out, staging, &s)) return 1;
    printf("event %d dispatch %u\n", finished, s);

    UINT zero[4] = { 0 };
    ID3D11DeviceContext_ClearUnorderedAccessViewUint(ctx, uav, zero);
    ID3D11DeviceContext_DispatchIndirect(ctx, args, 0);
    if (sum(out, staging, &s)) return 1;
    printf("indirect %u\n", s);

    ID3D11DeviceContext *def; ID3D11CommandList *list;
    CHECK(ID3D11Device_CreateDeferredContext(dev, 0, &def));
    CHECK(ID3D11DeviceContext_Map(def, (ID3D11Resource *)cb, 0, D3D11_MAP_WRITE_DISCARD, 0, &m));
    *(unsigned *)m.pData = 9; ID3D11DeviceContext_Unmap(def, (ID3D11Resource *)cb, 0);
    ID3D11DeviceContext_CSSetShader(def, shader, NULL, 0);
    ID3D11DeviceContext_CSSetConstantBuffers(def, 0, 1, &cb);
    ID3D11DeviceContext_CSSetUnorderedAccessViews(def, 0, 1, &uav, NULL);
    ID3D11DeviceContext_Dispatch(def, 16, 1, 1);
    CHECK(ID3D11DeviceContext_FinishCommandList(def, FALSE, &list));
    ID3D11DeviceContext_ExecuteCommandList(ctx, list, FALSE);
    if (sum(out, staging, &s)) return 1;
    printf("deferred %u\n", s);

    D3D11_TEXTURE2D_DESC td = { 64, 64, 0, 1, DXGI_FORMAT_R8G8B8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT,
                                D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, 0, D3D11_RESOURCE_MISC_GENERATE_MIPS };
    ID3D11Texture2D *tex, *one; CHECK(ID3D11Device_CreateTexture2D(dev, &td, NULL, &tex));
    static unsigned pix[64 * 64]; for (int i = 0; i < 64 * 64; i++) pix[i] = 0xFF204060u;
    ID3D11DeviceContext_UpdateSubresource(ctx, (ID3D11Resource *)tex, 0, NULL, pix, 256, 0);
    ID3D11ShaderResourceView *srv; CHECK(ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)tex, NULL, &srv));
    ID3D11DeviceContext_GenerateMips(ctx, srv);
    D3D11_TEXTURE2D_DESC od = { 1, 1, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, { 1, 0 }, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0 };
    CHECK(ID3D11Device_CreateTexture2D(dev, &od, NULL, &one));
    ID3D11DeviceContext_CopySubresourceRegion(ctx, (ID3D11Resource *)one, 0, 0, 0, 0, (ID3D11Resource *)tex, 6, NULL);
    CHECK(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)one, 0, D3D11_MAP_READ, 0, &m));
    printf("smallest mip %08x\n", *(unsigned *)m.pData);
    ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)one, 0);
    return 0;
}
