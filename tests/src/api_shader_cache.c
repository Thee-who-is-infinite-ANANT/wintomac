// D3DCompile results are cached on disk: the same shader gives the same bytes, a changed macro does not.
#define COBJMACROS
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <d3dcompiler.h>

static const char *src = "float4 main() : SV_Target { return float4(VALUE, 0, 0, 1); }";

static ID3DBlob *build(const char *value) {
    static pD3DCompile compile;
    if (!compile) compile = (pD3DCompile)(void *)GetProcAddress(LoadLibraryA("d3dcompiler_47.dll"), "D3DCompile");
    D3D_SHADER_MACRO macros[] = { { "VALUE", value }, { NULL, NULL } };
    ID3DBlob *code = NULL, *errors = NULL;
    HRESULT hr = compile(src, strlen(src), "t", macros, NULL, "main", "ps_5_0", 0, 0, &code, &errors);
    if (errors) ID3D10Blob_Release(errors);
    return SUCCEEDED(hr) ? code : NULL;
}

static int same(ID3DBlob *a, ID3DBlob *b) {
    return a && b && ID3D10Blob_GetBufferSize(a) == ID3D10Blob_GetBufferSize(b) &&
           !memcmp(ID3D10Blob_GetBufferPointer(a), ID3D10Blob_GetBufferPointer(b), ID3D10Blob_GetBufferSize(a));
}

int main(void) {
    ID3DBlob *a = build("0.25"), *b = build("0.25"), *c = build("0.75");
    printf("compiled: %d\n", a && b && c);
    printf("same source, same bytes: %d\n", same(a, b));
    printf("other macro, other bytes: %d\n", !same(a, c));
    return 0;
}
