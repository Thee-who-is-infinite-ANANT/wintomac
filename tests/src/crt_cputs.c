// _cputs writes a string to the console and returns 0. Unreal Engine 5 calls it early in startup.
#include <conio.h>
#include <stdio.h>

int main(void) {
    int r = _cputs("from _cputs\n");
    printf("returned %d\n", r);
    return 0;
}
