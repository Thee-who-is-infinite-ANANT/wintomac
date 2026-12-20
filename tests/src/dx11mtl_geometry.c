// Geometry shaders, which Metal lacks and DXMT rebuilds from mesh shaders: one point is expanded into a
// full-screen triangle, then four points into four quadrant triangles with their own colours.
#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { HRESULT hr_ = (x); if (FAILED(hr_)) { printf("FAIL %s = 0x%08lx\n", #x, (unsigned long)hr_); return 1; } } while (0)
static const char *hlsl =
    "struct V { float4 p : SV_Position; float4 c : COLOR; };"
    "V vs(uint i : SV_VertexID) { V o; o.p = float4(i & 1 ? 0.5 : -0.5, i & 2 ? -0.5 : 0.5, 0, 1); o.c = float4(i & 1, i >> 1, 1, 1); return o; }"
    "[maxvertexcount(3)] void gs(point V p[1], inout TriangleStream<V> s) { V o = p[0]; float4 m = p[0].p;"
    " o.p = m + float4(-0.4, -0.4, 0, 0); s.Append(o); o.p = m + float4(0, 0.4, 0, 0); s.Append(o); o.p = m + float4(0.4, -0.4, 0, 0); s.Append(o); }"
    "float4 ps(V v) : SV_Target { return v.c; }";

int main(void) {
    ID3D11Device *dev; ID3D11DeviceContext *ctx;
    D3D_FEATURE_LEVEL want = D3D_FEATURE_LEVEL_11_0, got;
    CHECK(D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL, 0, &want, 1, D3D11_SDK_VERSION, &dev, &got, &ctx));
    ID3DBlob *bv, *bg, *bp, *err;
    CHECK(D3DCompile(hlsl, strlen(hlsl), NULL, NULL, NULL, "vs", "vs_5_0", 0, 0, &bv, &err));
    CHECK(D3DCompile(hlsl, strlen(hlsl), NULL, NULL, NULL, "gs", "gs_5_0", 0, 0, &bg, &err));
    CHECK(D3DCompile(hlsl, strlen(hlsl), NULL, NULL, NULL, "ps", "ps_5_0", 0, 0, &bp, &err));
    ID3D11VertexShader *vs; ID3D11GeometryShader *gs; ID3D11PixelShader *ps;
    CHECK(ID3D11Device_CreateVertexShader(dev, ID3D10Blob_GetBufferPointer(bv), ID3D10Blob_GetBufferSize(bv), NULL, &vs));
    CHECK(ID3D11Device_CreateGeometryShader(dev, ID3D10Blob_GetBufferPointer(bg), ID3D10Blob_GetBufferSize(bg), NULL, &gs));
    CHECK(ID3D11Device_CreatePixelShader(dev, ID3D10Blob_GetBufferPointer(bp), ID3D10Blob_GetBufferSize(bp), NULL, &ps));

    D3D11_TEXTURE2D_DESC td = { 64, 64, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, { 1, 0 }, D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0, 0 };
    D3D11_TEXTURE2D_DESC rd = td; rd.Usage = D3D11_USAGE_STAGING; rd.BindFlags = 0; rd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D *rt, *read; ID3D11RenderTargetView *rtv;
    CHECK(ID3D11Device_CreateTexture2D(dev, &td, NULL, &rt)); CHECK(ID3D11Device_CreateTexture2D(dev, &rd, NULL, &read));
    CHECK(ID3D11Device_CreateRenderTargetView(dev, (ID3D11Resource *)rt, NULL, &rtv));
    D3D11_RASTERIZER_DESC raster = { D3D11_FILL_SOLID, D3D11_CULL_NONE };
    ID3D11RasterizerState *rs; CHECK(ID3D11Device_CreateRasterizerState(dev, &raster, &rs));
    D3D11_VIEWPORT vp = { 0, 0, 64, 64, 0, 1 };
    float black[4] = { 0 };
    ID3D11DeviceContext_ClearRenderTargetView(ctx, rtv, black);
    ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &rtv, NULL);
    ID3D11DeviceContext_RSSetViewports(ctx, 1, &vp);
    ID3D11DeviceContext_RSSetState(ctx, rs);
    ID3D11DeviceContext_VSSetShader(ctx, vs, NULL, 0);
    ID3D11DeviceContext_GSSetShader(ctx, gs, NULL, 0);
    ID3D11DeviceContext_PSSetShader(ctx, ps, NULL, 0);
    ID3D11DeviceContext_IASetPrimitiveTopology(ctx, D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    ID3D11DeviceContext_Draw(ctx, 4, 0);
    ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource *)read, (ID3D11Resource *)rt);
    D3D11_MAPPED_SUBRESOURCE m;
    CHECK(ID3D11DeviceContext_Map(ctx, (ID3D11Resource *)read, 0, D3D11_MAP_READ, 0, &m));
    static const int at[5][2] = { { 16, 16 }, { 48, 16 }, { 16, 48 }, { 48, 48 }, { 32, 32 } };
    for (int i = 0; i < 5; i++) printf("pixel %d,%d %08x\n", at[i][0], at[i][1], *(unsigned *)((char *)m.pData + at[i][1] * m.RowPitch + at[i][0] * 4));
    return 0;
}
