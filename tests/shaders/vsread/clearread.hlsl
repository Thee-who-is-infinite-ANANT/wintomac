// tests/src/dx12mu_clearread.c: read a texel of a cleared render target from a compute shader
Texture2D<float4> t0 : register(t0);
RWTexture2D<float4> u0 : register(u0);
[numthreads(1, 1, 1)] void cs_main() { u0[int2(0, 0)] = t0.Load(int3(5, 5, 0)); }
