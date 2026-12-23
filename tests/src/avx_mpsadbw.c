// Three instructions the translator was missing: MPSADBW (SSE4.1 and AVX2), FCMOVcc (x87) and MOVNTI.
#include <immintrin.h>
#include <stdio.h>

static void show(const char *name, const void *p) {
    const unsigned short *w = p;
    printf("%s:", name);
    for (int i = 0; i < 8; i++) printf(" %u", w[i]);
    printf("\n");
}

#define FCMOV(op, x, y) do { double r; __asm__("fldl %3; fldl %2; cmpl %5, %4; " op " %%st(1), %%st; fstpl %0; fstp %%st(0)" \
    : "=m"(r), "=m"(sink) : "m"(one), "m"(two), "r"(x), "r"(y) : "cc", "st", "st(1)"); printf(" %g", r); } while (0)

int main(void) {
    static volatile unsigned char in[64];
    for (int i = 0; i < 64; i++) in[i] = (unsigned char)(i * 37 + 11);
    __m128i a = _mm_loadu_si128((const __m128i *)in), b = _mm_loadu_si128((const __m128i *)(in + 16)), r;
#define ONE(n) r = _mm_mpsadbw_epu8(a, b, n); show("mpsadbw " #n, &r);
    ONE(0) ONE(1) ONE(2) ONE(3) ONE(4) ONE(5) ONE(6) ONE(7)
    __m256i x = _mm256_loadu_si256((const __m256i *)in), y = _mm256_loadu_si256((const __m256i *)(in + 32));
    __m256i z = _mm256_mpsadbw_epu8(x, y, 0x2d);
    show("vmpsadbw low", &z); show("vmpsadbw high", (char *)&z + 16);

    static volatile double one = 1, two = 2;
    double sink;
    static const int pairs[][2] = { { 1, 2 }, { 2, 2 }, { 3, 2 } };
    for (int i = 0; i < 3; i++) {
        volatile int p = pairs[i][0], q = pairs[i][1];
        printf("fcmov %d,%d:", p, q);
        FCMOV("fcmovb", p, q); FCMOV("fcmove", p, q); FCMOV("fcmovbe", p, q); FCMOV("fcmovu", p, q);
        FCMOV("fcmovnb", p, q); FCMOV("fcmovne", p, q); FCMOV("fcmovnbe", p, q); FCMOV("fcmovnu", p, q);
        printf("\n");
    }
    static volatile int stored;
    __asm__("movnti %1, %0" : "=m"(stored) : "r"(1234));
    printf("movnti: %d\n", stored);
    return 0;
}
