// D3DX9 (math and COM helper objects) from d3dx9_43.dll, supplied by the bundled Wine (docs/wine.md).
#include <d3dx9.h>
#include <stdio.h>

static void matrix(const char *name, const D3DXMATRIX *m) {
    printf("%s:", name);
    for (int i = 0; i < 16; i++) printf(" %.4f", ((const float *)m)[i] + 0.0f);
    printf("\n");
}

int main(void) {
    D3DXMATRIX rot, proj, mul, inv;
    float det;
    D3DXMatrixRotationYawPitchRoll(&rot, 0.3f, 0.7f, 1.1f);
    D3DXMatrixPerspectiveFovLH(&proj, 1.0f, 16.0f / 9.0f, 0.5f, 100.0f);
    D3DXMatrixMultiply(&mul, &rot, &proj);
    D3DXMatrixInverse(&inv, &det, &mul);
    matrix("rot", &rot);
    matrix("proj", &proj);
    matrix("mul", &mul);
    matrix("inv", &inv);
    printf("det %.4f\n", det);

    D3DXVECTOR3 v = { 1, 2, 3 }, n, t;
    D3DXVec3Normalize(&n, &v);
    D3DXVec3TransformCoord(&t, &v, &mul);
    printf("normalize %.4f %.4f %.4f\n", n.x, n.y, n.z);
    printf("transform %.4f %.4f %.4f\n", t.x, t.y, t.z);

    ID3DXBuffer *buf = NULL;
    HRESULT hr = D3DXCreateBuffer(64, &buf);
    printf("buffer hr=%08lx size=%lu\n", (unsigned long)hr, hr ? 0ul : (unsigned long)buf->lpVtbl->GetBufferSize(buf));
    if (!hr) printf("release %lu\n", (unsigned long)buf->lpVtbl->Release(buf));

    ID3DXMatrixStack *st = NULL;
    hr = D3DXCreateMatrixStack(0, &st);
    if (!hr) {
        st->lpVtbl->Push(st);
        st->lpVtbl->TranslateLocal(st, 1, 2, 3);
        st->lpVtbl->ScaleLocal(st, 2, 2, 2);
        matrix("stack", st->lpVtbl->GetTop(st));
        st->lpVtbl->Pop(st);
        matrix("popped", st->lpVtbl->GetTop(st));
        st->lpVtbl->Release(st);
    }
    return 0;
}
