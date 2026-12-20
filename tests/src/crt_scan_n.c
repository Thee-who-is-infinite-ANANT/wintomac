// sscanf's %n: programs walk a line with it ("%255s%n", then continue from the offset).
#include <stdio.h>

int main(void) {
    const char *line = "TEXTURE 0 page-14.png 256 256";
    char word[64];
    int value = -1, used = -1, more = -1;
    int got = sscanf(line, "%63s %d%n", word, &value, &used);
    printf("%d %s %d used=%d\n", got, word, value, used);
    got = sscanf(line + used, "%63s%n", word, &more);
    printf("%d %s used=%d rest=[%s]\n", got, word, more, line + used + more);
    int a = -1, b = -1, c = -1;
    got = sscanf("  12abc  ", "%n%d%n %*s %n", &a, &value, &b, &c);
    printf("%d %d %d %d %d\n", got, value, a, b, c);
    long long wide = -1;
    got = sscanf("0x1f,7", "%i,%d%lln", &value, &used, &wide);
    printf("%d %d %d %d\n", got, value, used, (int)wide);
    return 0;
}
