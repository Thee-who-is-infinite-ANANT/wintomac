// Optional pipeline stages: tessellation draws a full-screen triangle from a patch and a pixel is read back.
// Geometry shaders are not covered: they are accepted but draw nothing on Metal (see docs/aaa_roadmap.md).
#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <string.h>

static ID3D11Device *dev; static ID3D11DeviceContext *ctx;
static const char *hlsl =
    "struct V { float4 p : SV_Position; };"
    "V vs(uint i : SV_VertexID) { V o; o.p = float4(i == 1 ? 3 : -1, i == 2 ? 3 : -1, 0, 1); return o; }"
    "struct K { float e[3] : SV_TessFactor; float i : SV_InsideTessFactor; };"
    "K kf(InputPatch<V, 3> p) { K k; k.e[0] = k.e[1] = k.e[2] = 4; k.i = 4; return k; }"
    "[domain(\"tri\")][partitioning(\"integer\")][outputtopology(\"triangle_cw\")][outputcontrolpoints(3)][patchconstantfunc(\"kf\")]"
    "V hs(InputPatch<V, 3> p, uint i : SV_OutputControlPointID) { return p[i]; }"
    "[domain(\"tri\")] V ds(K k, float3 b : SV_DomainLocation, const OutputPatch<V, 3> p) { V o; o.p = p[0].p * b.x + p[1].p * b.y + p[2].p * b.z; return o; }"
    "float4 ps() : SV_Target { return float4(0, 1, 0, 1); }";

static ID3DBlob *compile(const char *entry, const char *target) {
    ID3DBlob *code = NULL, *err = NULL;
    if (FAILED(D3DCompile(hlsl, strlen(hlsl), NULL, NULL, NULL, entry, target, 0, 0, &code, &err))) { printf("compile %s failed\n", entry); return NULL; }
    return code;
}

int main(void) {
    D3D_FEATURE_LEVEL want = D3D_FEATURE_LEVEL_11_0, got;
    if (FAILED(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, &want, 1, D3D11_SDK_VERSION, &dev, &got, &ctx))) { puts("no device"); return 1; }
    ID3DBlob *bv = compile("vs", "vs_5_0"), *bh = compile("hs", "hs_5_0"), *bd = compile("ds", "ds_5_0"), *bp = compile("ps", "ps_5_0");
    ID3D11VertexShader *vs = NULL; ID3D11HullShader *hs = NULL; ID3D11DomainShader *ds = NULL; ID3D11PixelShader *ps = NULL;
    if (bv) ID3D11Device_CreateVertexShader(dev, ID3D10Blob_GetBufferPointer(bv), ID3D10Blob_GetBufferSize(bv), NULL, &vs);
    if (bh) ID3D11Device_CreateHullShader(dev, ID3D10Blob_GetBufferPointer(bh), ID3D10Blob_GetBufferSize(bh), NULL, &hs);
    if (bd) ID3D11Device_CreateDomainShader(dev, ID3D10Blob_GetBufferPointer(bd), ID3D10Blob_GetBufferSize(bd), NULL, &ds);
    if (bp) ID3D11Device_CreatePixelShader(dev, ID3D10Blob_GetBufferPointer(bp), ID3D10Blob_GetBufferSize(bp), NULL, &ps);
    printf("created vs %d ps %d hs %d ds %d\n", vs != NULL, ps != NULL, hs != NULL, ds != NULL);

    D3D11_TEXTURE2D_DESC td = { 16, 16, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0, 0 };
    D3D11_TEXTURE2D_DESC rd = td; rd.Usage = D3D11_USAGE_STAGING; rd.BindFlags = 0; rd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D *rt, *read; ID3D11RenderTargetView *rtv;
    ID3D11Device_CreateTexture2D(dev, &td, NULL, &rt); ID3D11Device_CreateTexture2D(dev, &rd, NULL, &read);
    ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)rt, NULL, &rtv);
    D3D11_VIEWPORT vp = { 0, 0, 16, 16, 0, 1 };
    D3D11_RASTERIZER_DESC raster = { D3D11_FILL_SOLID, D3D11_CULL_NONE };
    ID3D11RasterizerState *rs; ID3D11Device_CreateRasterizerState(dev, &raster, &rs);
    const char *names[2] = { "plain", "tessellation" };
    for (int pass = 0; pass < 2; pass++) {
        float black[4] = { 0 };
        ID3D11DeviceContext_ClearState(ctx);
        ID3D11DeviceContext_ClearRenderTargetView(ctx, rtv, black);
        ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &rtv, NULL);
        ID3D11DeviceContext_RSSetViewports(ctx, 1, &vp);
        ID3D11DeviceContext_RSSetState(ctx, rs);
        ID3D11DeviceContext_PSSetShader(ctx, ps, NULL, 0);
        ID3D11DeviceContext_VSSetShader(ctx, vs, NULL, 0);
        if (pass == 1) { ID3D11DeviceContext_HSSetShader(ctx, hs, NULL, 0); ID3D11DeviceContext_DSSetShader(ctx, ds, NULL, 0); }
        ID3D11DeviceContext_IASetPrimitiveTopology(ctx, pass == 0 ? D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST : D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST);
        ID3D11DeviceContext_Draw(ctx, 3, 0);
        ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource *)read, (ID3D11Resource *)rt);
        D3D11_MAPPED_SUBRESOURCE m = { 0 };
        if (FAILED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)read, 0, D3D11_MAP_READ, 0, &m))) { puts("map failed"); return 1; }
        printf("%s %08x\n", names[pass], *(unsigned *)((char *)m.pData + 8 * m.RowPitch + 32));
        ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource *)read, 0);
    }
    return 0;
}
