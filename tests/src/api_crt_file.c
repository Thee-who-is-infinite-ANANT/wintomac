// C runtime file I/O, including Windows text mode, compared with Wine.
#include <direct.h>
#include <errno.h>
#include <fcntl.h>
#include <io.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#define R(x) do { errno = 0; long long r_ = (long long)(x); printf("%s -> %lld, %d\n", #x, r_, r_ < 0 ? errno : 0); } while (0)

static void dump(const char *path) {
    FILE *f = fopen(path, "rb"); int c; printf("bytes:"); while ((c = fgetc(f)) != EOF) printf(" %02x", c); puts(""); fclose(f);
}

int main(void) {
    char buf[64];
    R(_mkdir("cf")); R(_mkdir("cf"));
    FILE *f = fopen("cf/t.txt", "wb");   // text-mode line endings are a known gap fputs("a\nb\n", f); fprintf(f, "%d\n", 7); fputc('\n', f); fwrite("x\ny", 1, 3, f); R(ftell(f)); fclose(f);
    dump("cf/t.txt");
    f = fopen("cf/t.txt", "rb");
    while (fgets(buf, sizeof buf, f)) printf("line %d:%d\n", (int)strlen(buf), buf[0]);
    R(feof(f) != 0); clearerr(f);
    R(fseek(f, 0, SEEK_SET)); R((int)fread(buf, 1, sizeof buf, f));
    fclose(f);
    f = fopen("cf/t.txt", "rb"); R((int)fread(buf, 1, sizeof buf, f)); R(fseek(f, -1, SEEK_END)); R(fgetc(f)); R(fgetc(f)); R(ungetc('q', f)); R(fgetc(f));
    R((int)fwrite("z", 1, 1, f)); fclose(f);
    f = fopen("cf/t.txt", "ab"); fputs("+\n", f); fclose(f);
    struct _stat st; R(_stat("cf/t.txt", &st)); printf("size %ld file %d dir %d\n", (long)st.st_size, !!(st.st_mode & _S_IFREG), !!(st.st_mode & _S_IFDIR));
    R(_stat("cf", &st)); printf("dir %d\n", !!(st.st_mode & _S_IFDIR));
    R(_stat("cf/none", &st));
    R(_access("cf/t.txt", 0)); R(_access("cf/none", 0));
    int fd = _open("cf/t.txt", _O_RDONLY | _O_BINARY); R(fd >= 0); R(_filelength(fd)); R(_lseek(fd, 2, SEEK_SET)); R(_read(fd, buf, 4)); R(_tell(fd)); R(_close(fd));
    R(_open("cf/none", _O_RDONLY));
    fd = _open("cf/n.txt", _O_WRONLY | _O_CREAT | _O_BINARY, _S_IREAD | _S_IWRITE); R(_write(fd, "1\n2", 3)); _close(fd); dump("cf/n.txt");
    struct _finddata_t fi; intptr_t h = _findfirst("cf/*.txt", &fi); int count = 0; if (h != -1) { do count++; while (!_findnext(h, &fi)); _findclose(h); } printf("found %d\n", count);
    R(_findfirst("cf/*.none", &fi));
    f = fopen("cf/crlf.txt", "wb"); fputs("one\r\ntwo\r\n\rthree\r\n", f); fclose(f);
    f = fopen("cf/crlf.txt", "r");
    while (fgets(buf, sizeof buf, f)) printf("text line %d:%d\n", (int)strlen(buf), buf[0]);
    R(fseek(f, 0, SEEK_SET)); R((int)fread(buf, 1, sizeof buf, f));
    R(fseek(f, 0, SEEK_SET)); { int ch, count = 0, cr = 0; while ((ch = fgetc(f)) != EOF) { count++; cr += ch == '\r'; } printf("chars %d cr %d\n", count, cr); }
    R(fseek(f, 0, SEEK_SET)); fgets(buf, sizeof buf, f); R(ftell(f)); R((int)fread(buf, 1, 4, f)); printf("after %.3s\n", buf); fclose(f);
    f = fopen("cf/crlf.txt", "rb"); R((int)fread(buf, 1, sizeof buf, f)); fclose(f); remove("cf/crlf.txt");
    R(rename("cf/n.txt", "cf/t.txt")); R(rename("cf/n.txt", "cf/m.txt"));
    R(remove("cf/m.txt")); R(remove("cf/m.txt")); remove("cf/t.txt"); _rmdir("cf");
    R(fopen("cf/x", "r") == NULL);
    return 0;
}
