// Direct3D 12 on Mullion, headless: a render target that is cleared and then read by a compute shader, with no
// draw in between or with one elsewhere. Unreal Engine clears its separate-translucency target to alpha 1 this way,
// and multiplies the scene by that alpha.
#define COBJMACROS
#define INITGUID
#define WIDL_C_INLINE_WRAPPERS
#include <windows.h>
#include <d3d12.h>
#include <stdio.h>
#include <string.h>
#include "dx12_clearread_blobs.h"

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


enum { CLEAR_ONLY, BOUND, BOUND_DEPTH, OTHER_PASS, NEXT_LIST, REUSED, CASES };
static const char *name[CASES] = { "clear", "bound", "bound with depth", "another pass", "next list", "cleared again" };

int main(void) {
    typedef HRESULT (WINAPI *CreateDevice)(IUnknown *, D3D_FEATURE_LEVEL, REFIID, void **);
    CreateDevice create = (CreateDevice)GetProcAddress(LoadLibraryA("d3d12.dll"), MAKEINTRESOURCEA(101));   // as Unreal Engine does
    if (!create) { printf("FAIL no ordinal 101\n"); return 1; }
    CHECK(create(NULL, D3D_FEATURE_LEVEL_11_0, &IID_ID3D12Device, (void **)&dev));
    D3D12_COMMAND_QUEUE_DESC qd = { D3D12_COMMAND_LIST_TYPE_DIRECT };
    ID3D12CommandQueue *q; CHECK(ID3D12Device_CreateCommandQueue(dev, &qd, &IID_ID3D12CommandQueue, (void **)&q));
    ID3D12CommandAllocator *alloc; CHECK(ID3D12Device_CreateCommandAllocator(dev, D3D12_COMMAND_LIST_TYPE_DIRECT, &IID_ID3D12CommandAllocator, (void **)&alloc));
    CHECK(ID3D12Device_CreateCommandList(dev, 0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc, NULL, &IID_ID3D12GraphicsCommandList, (void **)&cl));
    ID3D12Fence *fence; CHECK(ID3D12Device_CreateFence(dev, 0, D3D12_FENCE_FLAG_NONE, &IID_ID3D12Fence, (void **)&fence));
    D3D12_DESCRIPTOR_RANGE ranges[2] = { { D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, 0, 0 }, { D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 0, 0, 1 } };
    D3D12_ROOT_PARAMETER rp = { D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE };
    rp.DescriptorTable.NumDescriptorRanges = 2; rp.DescriptorTable.pDescriptorRanges = ranges;
    D3D12_ROOT_SIGNATURE_DESC rsd = { 1, &rp };
    ID3D10Blob *blob; CHECK(D3D12SerializeRootSignature(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &blob, NULL));
    ID3D12RootSignature *rs; CHECK(ID3D12Device_CreateRootSignature(dev, 0, ID3D10Blob_GetBufferPointer(blob), ID3D10Blob_GetBufferSize(blob), &IID_ID3D12RootSignature, (void **)&rs));
    D3D12_COMPUTE_PIPELINE_STATE_DESC pd; memset(&pd, 0, sizeof pd);
    pd.pRootSignature = rs; pd.CS.pShaderBytecode = clearread_cs; pd.CS.BytecodeLength = sizeof clearread_cs;
    ID3D12PipelineState *pso; CHECK(ID3D12Device_CreateComputePipelineState(dev, &pd, &IID_ID3D12PipelineState, (void **)&pso));
    ID3D12Resource *back = buffer(D3D12_HEAP_TYPE_READBACK, 1024, D3D12_RESOURCE_STATE_COPY_DEST);
    D3D12_DESCRIPTOR_HEAP_DESC hd = { D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 2, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE };
    ID3D12DescriptorHeap *heap; CHECK(ID3D12Device_CreateDescriptorHeap(dev, &hd, &IID_ID3D12DescriptorHeap, (void **)&heap));
    D3D12_DESCRIPTOR_HEAP_DESC rd = { D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 2 }, dd = { D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 1 };
    ID3D12DescriptorHeap *rtvs, *dsvs; CHECK(ID3D12Device_CreateDescriptorHeap(dev, &rd, &IID_ID3D12DescriptorHeap, (void **)&rtvs));
    CHECK(ID3D12Device_CreateDescriptorHeap(dev, &dd, &IID_ID3D12DescriptorHeap, (void **)&dsvs));
    D3D12_CPU_DESCRIPTOR_HANDLE rtv = ID3D12DescriptorHeap_GetCPUDescriptorHandleForHeapStart(rtvs), rtv2 = rtv;
    rtv2.ptr += ID3D12Device_GetDescriptorHandleIncrementSize(dev, D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    D3D12_CPU_DESCRIPTOR_HANDLE dsv = ID3D12DescriptorHeap_GetCPUDescriptorHandleForHeapStart(dsvs);

    UINT64 value = 0;
    for (int test = 0; test < CASES; test++) {
        D3D12_RESOURCE_DESC td = { D3D12_RESOURCE_DIMENSION_TEXTURE2D, 0, 1280, 720, 1, 1, DXGI_FORMAT_R16G16B16A16_FLOAT, { 1, 0 },
                                   D3D12_TEXTURE_LAYOUT_UNKNOWN, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET };
        ID3D12Resource *rt = resource(D3D12_HEAP_TYPE_DEFAULT, &td, D3D12_RESOURCE_STATE_RENDER_TARGET);
        ID3D12Resource *other = resource(D3D12_HEAP_TYPE_DEFAULT, &td, D3D12_RESOURCE_STATE_RENDER_TARGET);
        td.Format = DXGI_FORMAT_D32_FLOAT; td.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
        ID3D12Resource *depth = resource(D3D12_HEAP_TYPE_DEFAULT, &td, D3D12_RESOURCE_STATE_DEPTH_WRITE);
        D3D12_RESOURCE_DESC ud = { D3D12_RESOURCE_DIMENSION_TEXTURE2D, 0, 1, 1, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, { 1, 0 },
                                   D3D12_TEXTURE_LAYOUT_UNKNOWN, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS };
        ID3D12Resource *out = resource(D3D12_HEAP_TYPE_DEFAULT, &ud, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        ID3D12Device_CreateRenderTargetView(dev, rt, NULL, rtv);
        ID3D12Device_CreateRenderTargetView(dev, other, NULL, rtv2);
        ID3D12Device_CreateDepthStencilView(dev, depth, NULL, dsv);
        D3D12_CPU_DESCRIPTOR_HANDLE c = ID3D12DescriptorHeap_GetCPUDescriptorHandleForHeapStart(heap);
        ID3D12Device_CreateShaderResourceView(dev, rt, NULL, c);
        c.ptr += ID3D12Device_GetDescriptorHandleIncrementSize(dev, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        ID3D12Device_CreateUnorderedAccessView(dev, out, NULL, NULL, c);

        const float alpha_one[4] = { 0.25f, 0.5f, 0.75f, 1 }, grey[4] = { 0.5f, 0.5f, 0.5f, 0.5f };
        if (test == REUSED) {   // the target already holds something else
            ID3D12GraphicsCommandList_ClearRenderTargetView(cl, rtv, grey, 0, NULL);
            transition(rt, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            transition(rt, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
        }
        if (test == BOUND || test == BOUND_DEPTH) ID3D12GraphicsCommandList_OMSetRenderTargets(cl, 1, &rtv, FALSE, test == BOUND_DEPTH ? &dsv : NULL);
        if (test == BOUND_DEPTH) ID3D12GraphicsCommandList_ClearDepthStencilView(cl, dsv, D3D12_CLEAR_FLAG_DEPTH, 0, 0, 0, NULL);
        ID3D12GraphicsCommandList_ClearRenderTargetView(cl, rtv, alpha_one, 0, NULL);
        if (test == OTHER_PASS) {
            ID3D12GraphicsCommandList_OMSetRenderTargets(cl, 1, &rtv2, FALSE, NULL);
            ID3D12GraphicsCommandList_ClearRenderTargetView(cl, rtv2, grey, 0, NULL);
        }
        transition(rt, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        if (test == NEXT_LIST) {
            CHECK(ID3D12GraphicsCommandList_Close(cl));
            ID3D12CommandList *first = (ID3D12CommandList *)cl; ID3D12CommandQueue_ExecuteCommandLists(q, 1, &first);
            CHECK(ID3D12GraphicsCommandList_Reset(cl, alloc, NULL));
        }
        ID3D12GraphicsCommandList_SetPipelineState(cl, pso);
        ID3D12GraphicsCommandList_SetComputeRootSignature(cl, rs);
        ID3D12GraphicsCommandList_SetDescriptorHeaps(cl, 1, &heap);
        ID3D12GraphicsCommandList_SetComputeRootDescriptorTable(cl, 0, ID3D12DescriptorHeap_GetGPUDescriptorHandleForHeapStart(heap));
        ID3D12GraphicsCommandList_Dispatch(cl, 1, 1, 1);
        transition(out, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
        copy(out, back, 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0);
        CHECK(ID3D12GraphicsCommandList_Close(cl));
        ID3D12CommandList *list = (ID3D12CommandList *)cl; ID3D12CommandQueue_ExecuteCommandLists(q, 1, &list);
        CHECK(ID3D12CommandQueue_Signal(q, fence, ++value));
        HANDLE ev = CreateEventA(NULL, FALSE, FALSE, NULL);
        CHECK(ID3D12Fence_SetEventOnCompletion(fence, value, ev));
        if (WaitForSingleObject(ev, 10000) != WAIT_OBJECT_0) { printf("FAIL fence wait\n"); return 1; }
        CloseHandle(ev);
        unsigned char *p; CHECK(ID3D12Resource_Map(back, 0, NULL, (void **)&p));
        printf("%s: rgba=%u,%u,%u,%u\n", name[test], p[0], p[1], p[2], p[3]);
        ID3D12Resource_Unmap(back, 0, NULL);
        CHECK(ID3D12CommandAllocator_Reset(alloc)); CHECK(ID3D12GraphicsCommandList_Reset(cl, alloc, NULL));
    }
    return 0;
}
