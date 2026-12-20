// Direct3D 12 on Mullion, headless: a texture read in the vertex shader, with the pixel shader using the same
// register for another texture through its own descriptor table. The exposure comes first from an upload, then from
// a 1x1 render target written in the same command list, as Unreal Engine's eye adaptation does.
#define COBJMACROS
#define INITGUID
#define WIDL_C_INLINE_WRAPPERS
#include <windows.h>
#include <d3d12.h>
#include <stdio.h>
#include <string.h>
#include "dx12_vsread_blobs.h"

#define CHECK(x) do { HRESULT hr_ = (x); if (FAILED(hr_)) { printf("FAIL %s = 0x%08x\n", #x, (unsigned)hr_); return 1; } } while (0)

static ID3D12Device *dev;
static ID3D12GraphicsCommandList *cl;

static ID3D12Resource *resource(D3D12_HEAP_TYPE heap, D3D12_RESOURCE_DESC *d, D3D12_RESOURCE_STATES state) {
    D3D12_HEAP_PROPERTIES hp = { heap }; ID3D12Resource *r = NULL;
    if (FAILED(ID3D12Device_CreateCommittedResource(dev, &hp, D3D12_HEAP_FLAG_NONE, d, state, NULL, &IID_ID3D12Resource, (void **)&r))) printf("FAIL resource\n");
    return r;
}
static ID3D12Resource *buffer(D3D12_HEAP_TYPE heap, UINT64 size, D3D12_RESOURCE_STATES state) {
    D3D12_RESOURCE_DESC d = { D3D12_RESOURCE_DIMENSION_BUFFER, 0, size, 1, 1, 1, DXGI_FORMAT_UNKNOWN, { 1, 0 }, D3D12_TEXTURE_LAYOUT_ROW_MAJOR };
    return resource(heap, &d, state);
}
static ID3D12Resource *texture(DXGI_FORMAT f, D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES state) {
    D3D12_RESOURCE_DESC d = { D3D12_RESOURCE_DIMENSION_TEXTURE2D, 0, 1, 1, 1, 1, f, { 1, 0 }, D3D12_TEXTURE_LAYOUT_UNKNOWN, flags };
    return resource(D3D12_HEAP_TYPE_DEFAULT, &d, state);
}
static void transition(ID3D12Resource *r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
    D3D12_RESOURCE_BARRIER b = { D3D12_RESOURCE_BARRIER_TYPE_TRANSITION };
    b.Transition.pResource = r; b.Transition.StateBefore = from; b.Transition.StateAfter = to;
    ID3D12GraphicsCommandList_ResourceBarrier(cl, 1, &b);
}
static void copy(ID3D12Resource *tex, ID3D12Resource *buf, UINT64 offset, DXGI_FORMAT f, int to_texture) {
    D3D12_TEXTURE_COPY_LOCATION t = { tex, D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX }, b = { buf, D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT };
    b.PlacedFootprint.Offset = offset; b.PlacedFootprint.Footprint.Format = f;
    b.PlacedFootprint.Footprint.Width = b.PlacedFootprint.Footprint.Height = b.PlacedFootprint.Footprint.Depth = 1;
    b.PlacedFootprint.Footprint.RowPitch = 256;
    ID3D12GraphicsCommandList_CopyTextureRegion(cl, to_texture ? &t : &b, 0, 0, 0, to_texture ? &b : &t, NULL);
}

int main(void) {
    CHECK(D3D12CreateDevice(NULL, D3D_FEATURE_LEVEL_11_0, &IID_ID3D12Device, (void **)&dev));
    D3D12_COMMAND_QUEUE_DESC qd = { D3D12_COMMAND_LIST_TYPE_DIRECT };
    ID3D12CommandQueue *q; CHECK(ID3D12Device_CreateCommandQueue(dev, &qd, &IID_ID3D12CommandQueue, (void **)&q));
    ID3D12CommandAllocator *alloc; CHECK(ID3D12Device_CreateCommandAllocator(dev, D3D12_COMMAND_LIST_TYPE_DIRECT, &IID_ID3D12CommandAllocator, (void **)&alloc));
    CHECK(ID3D12Device_CreateCommandList(dev, 0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc, NULL, &IID_ID3D12GraphicsCommandList, (void **)&cl));

    ID3D12Resource *color = texture(DXGI_FORMAT_R8G8B8A8_UNORM, 0, D3D12_RESOURCE_STATE_COPY_DEST);
    ID3D12Resource *exposure = texture(DXGI_FORMAT_R32G32B32A32_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST);
    ID3D12Resource *target = texture(DXGI_FORMAT_R8G8B8A8_UNORM, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_RENDER_TARGET);
    ID3D12Resource *up = buffer(D3D12_HEAP_TYPE_UPLOAD, 1024, D3D12_RESOURCE_STATE_GENERIC_READ);
    ID3D12Resource *back = buffer(D3D12_HEAP_TYPE_READBACK, 1024, D3D12_RESOURCE_STATE_COPY_DEST);
    unsigned char *p; CHECK(ID3D12Resource_Map(up, 0, NULL, (void **)&p));
    const unsigned char rgb[4] = { 200, 100, 50, 255 }; memcpy(p, rgb, 4);
    const float half[4] = { 0.5f, 0.5f, 0.5f, 0.5f }; memcpy(p + 512, half, 16);
    ID3D12Resource_Unmap(up, 0, NULL);
    copy(color, up, 0, DXGI_FORMAT_R8G8B8A8_UNORM, 1);
    copy(exposure, up, 512, DXGI_FORMAT_R32G32B32A32_FLOAT, 1);
    transition(color, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    transition(exposure, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);

    D3D12_DESCRIPTOR_HEAP_DESC hd = { D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 2, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE };
    ID3D12DescriptorHeap *heap; CHECK(ID3D12Device_CreateDescriptorHeap(dev, &hd, &IID_ID3D12DescriptorHeap, (void **)&heap));
    D3D12_DESCRIPTOR_HEAP_DESC rd = { D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 2 };
    ID3D12DescriptorHeap *rtvs; CHECK(ID3D12Device_CreateDescriptorHeap(dev, &rd, &IID_ID3D12DescriptorHeap, (void **)&rtvs));
    UINT step = ID3D12Device_GetDescriptorHandleIncrementSize(dev, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    D3D12_CPU_DESCRIPTOR_HANDLE c = ID3D12DescriptorHeap_GetCPUDescriptorHandleForHeapStart(heap);
    D3D12_GPU_DESCRIPTOR_HANDLE g = ID3D12DescriptorHeap_GetGPUDescriptorHandleForHeapStart(heap);
    ID3D12Device_CreateShaderResourceView(dev, exposure, NULL, c); c.ptr += step;
    ID3D12Device_CreateShaderResourceView(dev, color, NULL, c);
    D3D12_CPU_DESCRIPTOR_HANDLE rtv = ID3D12DescriptorHeap_GetCPUDescriptorHandleForHeapStart(rtvs), rtv2 = rtv;
    rtv2.ptr += ID3D12Device_GetDescriptorHandleIncrementSize(dev, D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    ID3D12Device_CreateRenderTargetView(dev, target, NULL, rtv);
    ID3D12Device_CreateRenderTargetView(dev, exposure, NULL, rtv2);

    D3D12_DESCRIPTOR_RANGE range = { D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, 0, 0 };
    D3D12_ROOT_PARAMETER rp[2] = { { D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE }, { D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE } };
    rp[0].DescriptorTable.NumDescriptorRanges = rp[1].DescriptorTable.NumDescriptorRanges = 1;
    rp[0].DescriptorTable.pDescriptorRanges = rp[1].DescriptorTable.pDescriptorRanges = &range;
    rp[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX; rp[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_ROOT_SIGNATURE_DESC rsd = { 2, rp };
    ID3D10Blob *blob; CHECK(D3D12SerializeRootSignature(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, NULL));
    ID3D12RootSignature *rs; CHECK(ID3D12Device_CreateRootSignature(dev, 0, ID3D10Blob_GetBufferPointer(blob), ID3D10Blob_GetBufferSize(blob), &IID_ID3D12RootSignature, (void **)&rs));

    D3D12_GRAPHICS_PIPELINE_STATE_DESC pd; memset(&pd, 0, sizeof pd);
    pd.pRootSignature = rs;
    pd.VS.pShaderBytecode = vsread_vs; pd.VS.BytecodeLength = sizeof vsread_vs;
    pd.PS.pShaderBytecode = vsread_ps; pd.PS.BytecodeLength = sizeof vsread_ps;
    pd.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL; pd.SampleMask = ~0u;
    pd.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; pd.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    pd.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    pd.NumRenderTargets = 1; pd.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM; pd.SampleDesc.Count = 1;
    ID3D12PipelineState *pso; CHECK(ID3D12Device_CreateGraphicsPipelineState(dev, &pd, &IID_ID3D12PipelineState, (void **)&pso));

    ID3D12Fence *fence; CHECK(ID3D12Device_CreateFence(dev, 0, D3D12_FENCE_FLAG_NONE, &IID_ID3D12Fence, (void **)&fence));
    const char *name[2] = { "uploaded", "rendered" };
    for (int pass = 0; pass < 2; pass++) {
        if (pass) {   // the second exposure is a render target's clear value
            CHECK(ID3D12CommandAllocator_Reset(alloc)); CHECK(ID3D12GraphicsCommandList_Reset(cl, alloc, NULL));
            transition(exposure, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
            const float quarter[4] = { 0.25f, 0.25f, 0.25f, 0.25f };
            ID3D12GraphicsCommandList_ClearRenderTargetView(cl, rtv2, quarter, 0, NULL);
            transition(exposure, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            transition(target, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
        }
        D3D12_VIEWPORT vp = { 0, 0, 1, 1, 0, 1 }; D3D12_RECT sc = { 0, 0, 1, 1 };
        ID3D12GraphicsCommandList_SetPipelineState(cl, pso);
        ID3D12GraphicsCommandList_SetGraphicsRootSignature(cl, rs);
        ID3D12GraphicsCommandList_SetDescriptorHeaps(cl, 1, &heap);
        ID3D12GraphicsCommandList_SetGraphicsRootDescriptorTable(cl, 0, g);
        D3D12_GPU_DESCRIPTOR_HANDLE g2 = g; g2.ptr += step;
        ID3D12GraphicsCommandList_SetGraphicsRootDescriptorTable(cl, 1, g2);
        ID3D12GraphicsCommandList_RSSetViewports(cl, 1, &vp);
        ID3D12GraphicsCommandList_RSSetScissorRects(cl, 1, &sc);
        ID3D12GraphicsCommandList_OMSetRenderTargets(cl, 1, &rtv, FALSE, NULL);
        ID3D12GraphicsCommandList_IASetPrimitiveTopology(cl, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ID3D12GraphicsCommandList_DrawInstanced(cl, 3, 1, 0, 0);
        transition(target, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
        copy(target, back, 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0);
        CHECK(ID3D12GraphicsCommandList_Close(cl));
        ID3D12CommandList *list = (ID3D12CommandList *)cl;
        ID3D12CommandQueue_ExecuteCommandLists(q, 1, &list);
        CHECK(ID3D12CommandQueue_Signal(q, fence, pass + 1));
        HANDLE ev = CreateEventA(NULL, FALSE, FALSE, NULL);
        CHECK(ID3D12Fence_SetEventOnCompletion(fence, pass + 1, ev));
        if (WaitForSingleObject(ev, 10000) != WAIT_OBJECT_0) { printf("FAIL fence wait\n"); return 1; }
        CloseHandle(ev);
        CHECK(ID3D12Resource_Map(back, 0, NULL, (void **)&p));
        printf("%s exposure: rgba=%u,%u,%u,%u\n", name[pass], p[0], p[1], p[2], p[3]);
        ID3D12Resource_Unmap(back, 0, NULL);
    }
    return 0;
}
