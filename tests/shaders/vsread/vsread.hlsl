// tests/src/dx12mu_vsread.c: a vertex shader and a pixel shader that both use register t0, for different textures.
// The shape of Unreal Engine's tone mapper, whose vertex shader loads the exposure from a 1x1 float texture.
Texture2D<float4> t0 : register(t0);
struct V { float4 pos : SV_Position; float e : TEXCOORD0; };
V vs_main(uint id : SV_VertexID) {
    V v; float2 p = float2((id << 1) & 2, id & 2);
    v.pos = float4(p * float2(2, -2) + float2(-1, 1), 0, 1); v.e = t0.Load(int3(0, 0, 0)).x; return v;
}
float4 ps_main(V i) : SV_Target { return float4(t0.Load(int3(0, 0, 0)).rgb * i.e, 1); }
