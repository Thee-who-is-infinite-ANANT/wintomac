// setjmp/longjmp: back out of nested calls, with the values of live variables intact, repeatedly.
#include <setjmp.h>
#include <stdio.h>

static jmp_buf outer, inner;
static volatile int sink;

__attribute__((noinline)) static void deep(jmp_buf env, int depth, int value) {
    volatile char frame[64];
    frame[0] = (char)depth; sink += frame[0];
    if (!depth) longjmp(env, value);
    deep(env, depth - 1, value);
    sink++;
}

__attribute__((noinline)) static int attempt(int value, double scale) {
    volatile int tries = 0;
    int got = setjmp(inner);
    if (got) return (int)(got * scale) + tries;
    tries = 1;
    deep(inner, 5, value);
    return -1;
}

int main(void) {
    long long a = 11, b = 22, c = 33;
    double d = 2.5;
    volatile int rounds = 0;
    int r = setjmp(outer);
    printf("setjmp returned %d, round %d, kept %lld %lld %lld %.1f\n", r, rounds, a, b, c, d);
    if (rounds < 3) {
        rounds++;
        printf("attempt %d\n", attempt(rounds * 10, d));
        deep(outer, 3, rounds == 1 ? 0 : 100 + rounds);   // longjmp(env, 0) must give 1
    }
    for (int i = 0; i < 1000; i++) a += attempt(i + 1, 1.0);
    printf("sum %lld, done\n", a);
    return 0;
}
