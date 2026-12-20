// A run-time index into a one-element resource array compiles (ANGLE emits it); into a longer one it does not.
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <d3dcompiler.h>

int main(void) {
    pD3DCompile compile = (pD3DCompile)(void *)GetProcAddress(LoadLibraryA("d3dcompiler_47.dll"), "D3DCompile");
    if (!compile) { puts("no D3DCompile"); return 1; }
    for (int n = 1; n <= 2; n++) {
        char src[512];
        snprintf(src, sizeof src,
                 "Texture2D tex[%d] : register(t0); SamplerState smp[%d] : register(s0); uniform uint which;\n"
                 "float4 pick(uint i, float2 uv) { return tex[i - 5].Sample(smp[i - 5], uv); }\n"
                 "float4 main(float2 uv : TEXCOORD) : SV_Target { return pick(which, uv); }\n", n, n);
        ID3DBlob *code = NULL, *errors = NULL;
        HRESULT hr = compile(src, strlen(src), NULL, NULL, NULL, "main", "ps_5_0", 0, 0, &code, &errors);
        printf("%d element(s): %s\n", n, SUCCEEDED(hr) ? "compiles" : "rejected");
    }
    // A local const must see the parameter it is computed from (it is not a global initializer).
    const char *src = "Texture2D tex[3] : register(t0); SamplerState smp[3] : register(s0);\n"
                      "float4 pick(uint i, float2 uv) { const uint t = i - 1; return tex[t].Sample(smp[t], uv); }\n"
                      "float4 main(float2 uv : TEXCOORD) : SV_Target { return pick(2, uv) + pick(3, uv); }\n";
    ID3DBlob *code = NULL, *errors = NULL;
    HRESULT hr = compile(src, strlen(src), NULL, NULL, NULL, "main", "ps_5_0", 0, 0, &code, &errors);
    printf("const index from a parameter: %s\n", SUCCEEDED(hr) ? "compiles" : "rejected");
    return 0;
}
