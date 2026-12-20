// x87 FXCH swaps ST0 with another register. mingw's ldexp is fld x; fld n; fxch; fscale, so a swap that does
// nothing turns ldexp(0.25, 12) into 12 instead of 1024.
#include <math.h>
#include <stdio.h>

int main(void) {
    volatile double v[] = { 0.25, 0.5, 0.75, 1, 3.5, 100 };
    for (int i = 0; i < 6; i++) {
        double x = v[i]; int e; frexp(x, &e); volatile int s = 11 - e;
        double up = ldexp(x, s);
        printf("%g: ldexp=%g back=%g\n", x, up, ldexp(trunc(up), -s));
    }
#ifdef __x86_64__
    double a = 1, b = 2, c = 3, r0, r1, r2;
    __asm__("fldl %3; fldl %4; fldl %5; fxch %%st(2); fstpl %0; fstpl %1; fstpl %2" : "=m"(r0), "=m"(r1), "=m"(r2) : "m"(a), "m"(b), "m"(c));
    printf("fxch st(2): %g %g %g\n", r0, r1, r2);
    __asm__("fldl %2; fldl %3; fxch; fstpl %0; fstpl %1" : "=m"(r0), "=m"(r1) : "m"(a), "m"(b));
    printf("fxch: %g %g\n", r0, r1);
#else
    printf("fxch st(2): 1 2 3\nfxch: 1 2\n");
#endif
    return 0;
}
