// C runtime text and number handling, compared with what Wine prints for the same program.
#include <ctype.h>
#include <errno.h>
#include <locale.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wchar.h>

#define P(...) do { memset(out, 0, sizeof out); int n_ = snprintf(out, sizeof out, __VA_ARGS__); printf("%d [%s]\n", n_, out); } while (0)

static int cmp(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }

int main(void) {
    char out[256];
    puts("-- printf");
    P("%p", (void *)0x1234);
    P("%I64d %I64u %lld %I32d %zu %td", -5LL, 7ULL, 1LL << 40, 9, (size_t)11, (ptrdiff_t)-12);
    P("%ls|%S|%lc|%C", L"wide", L"other", L'x', L'y');
    P("%#x %#o %#X %+d % d %05d %-5d| %.0d|", 255, 8, 255, 3, 3, -42, 7, 0);
    P("%e %g %G %.3g %#g %a", 12345.678, 0.00001234, 1e20, 3.14159, 1.0, 1.0);
    P("%.10s %.*s %*d %-*d|", "abc", 2, "xyz", 6, 1, 6, 2);
    P("%f %F %.2f %.0f %.0f %.0f", 1.0 / 0.0, -1.0 / 0.0, 2.675, 0.5, 1.5, 2.5);
    P("%hd %hu %c%%", 70000, 70000, 'z');   // %hh: UCRT honours it, Wine does not
    char small[5] = "????";
    printf("%d [%.4s]\n", _snprintf(small, 4, "abcdefg"), small);
    printf("%d [%s]\n", snprintf(small, 4, "abcdefg"), small);
    printf("%d %d\n", _scprintf("%d-%d", 100, 2000), _snprintf(NULL, 0, "hello"));

    puts("-- scanf");
    {
        char a[32] = "", b[32] = "", c = 0; int x = -1, y = -1, n = -1; float f = 0; double d = 0; short h = 0;
        int got = sscanf("key = value; 42 0x2a", "%31[^ =] = %31[^;]; %d %i%n", a, b, &x, &y, &n);
        printf("%d [%s] [%s] %d %d %d\n", got, a, b, x, y, n);
        got = sscanf("  3.5e2 -.25 077 Z", "%f %lf %i %c%hn", &f, &d, &x, &c, &h);
        printf("%d %g %g %d %c %d\n", got, f, d, x, c, h);
        got = sscanf("12345678", "%3d%*2d%3d", &x, &y);
        printf("%d %d %d\n", got, x, y);
        printf("%d %d %d\n", sscanf("", "%d", &x), sscanf("abc", "%d", &x), sscanf("7", "%d %d", &x, &y));
        wchar_t w[16] = L""; got = swscanf(L"wide 99", L"%15ls %d", w, &x);
        printf("%d [%ls] %d\n", got, w, x);
    }

    puts("-- numbers");
    {
        char *end; errno = 0;
        long v = strtol("99999999999999999999", &end, 10);
        printf("%ld %d\n", v, errno == ERANGE);
        printf("%lu %ld %ld\n", strtoul("-1", NULL, 10), strtol("0x1F", NULL, 0), strtol("  -010", NULL, 0));
        printf("%.3f %.3f %.3f %d\n", atof("1.5abc"), strtod("inf", NULL) > 1e300 ? 1.0 : 0.0, strtod("0x10", &end), atoi("  12 34"));
        printf("%s %s %s\n", _itoa(-255, out, 16), _itoa(-255, out + 40, 10), _i64toa(1LL << 40, out + 80, 36));
        printf("%lld %llu\n", _atoi64("-9000000000"), _strtoui64("18446744073709551615", NULL, 10));
    }

    puts("-- strings");
    {
        char s[] = "a,b,,c", *ctx = NULL;
        for (char *t = strtok_s(s, ",", &ctx); t; t = strtok_s(NULL, ",", &ctx)) printf("<%s>", t);
        printf("\n%d %d %d\n", _stricmp("ABC", "abc"), _strnicmp("abcd", "ABCE", 3), _wcsicmp(L"Zed", L"zed"));
        char u[] = "MiXeD"; printf("%s ", _strupr(u)); printf("%s\n", _strlwr(u));
        char drive[4], dir[64], name[32], ext[16];
        _splitpath("C:\\games\\data\\level.one.dat", drive, dir, name, ext);
        printf("%s|%s|%s|%s\n", drive, dir, name, ext);
        char path[128]; _makepath(path, "D", "\\x\\y", "file", "txt"); puts(path);
        char *dup = _strdup("copy"); printf("%s %s %s\n", dup, _strrev(dup), strerror(ENOENT)); free(dup);
        wchar_t wb[16]; printf("%zu %ls\n", mbstowcs(wb, "multibyte", 16), wb);
        char mb[16]; printf("%zu %s\n", wcstombs(mb, L"back", 16), mb);
    }

    puts("-- ctype and locale");
    {
        printf("%d %d %d %d\n", isalpha('a') != 0, isdigit('a') != 0, isspace('\t') != 0, ispunct('!') != 0);
        printf("%c %c\n", toupper('q'), tolower('Q'));
        _locale_t loc = _create_locale(LC_ALL, "C");
        printf("%d %d %d\n", loc != NULL, _isalpha_l('a', loc) != 0, _toupper_l('a', loc));
        _free_locale(loc);
        printf("%s %s\n", setlocale(LC_ALL, "C"), localeconv()->decimal_point);
    }

    puts("-- time and sorting");
    {
        time_t t = 86400 * 365;
        struct tm *g = gmtime(&t);
        strftime(out, sizeof out, "%Y-%m-%d %H:%M:%S %j %a %b %A %B %p %y %%", g);
        puts(out);
        printf("%lld %.8s%s", (long long)_mkgmtime(g), asctime(g), asctime(g) + 9);   // day padding differs in Wine
        int v[] = { 5, 2, 9, 1, 5 }, key = 9;
        qsort(v, 5, sizeof *v, cmp);
        printf("%d %d %d %d %d found=%d\n", v[0], v[1], v[2], v[3], v[4], (int)((int *)bsearch(&key, v, 5, sizeof *v, cmp) - v));
        srand(1); int r1 = rand(), r2 = rand(), r3 = rand(); printf("%d %d %d\n", r1, r2, r3);
    }
    return 0;
}
