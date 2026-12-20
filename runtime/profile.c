// INI files (Get/WritePrivateProfile*), where many games keep their settings.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "win32.h"

typedef struct { char *data; size_t len, cap; } Text;
static void add(Text *t, const char *s, size_t n) {
    if (t->len + n + 1 > t->cap) { t->cap = 2 * (t->len + n) + 64; t->data = realloc(t->data, t->cap); }
    memcpy(t->data + t->len, s, n); t->len += n; t->data[t->len] = 0;
}
static size_t utf8_of(u32 u, char *o) {
    if (u < 0x80) { o[0] = (char)u; return 1; }
    if (u < 0x800) { o[0] = (char)(0xC0 | u >> 6); o[1] = (char)(0x80 | (u & 63)); return 2; }
    o[0] = (char)(0xE0 | u >> 12); o[1] = (char)(0x80 | (u >> 6 & 63)); o[2] = (char)(0x80 | (u & 63)); return 3;
}
// the whole file as bytes (a UTF-16 file is converted, a UTF-8 mark skipped); NULL if it can't be opened
static char *load(const char *path) {
    char host[2048]; rt_host_path(path, host, sizeof host);
    FILE *f = fopen(host, "rb");
    if (!f) return NULL;
    Text t = { 0 }; char buf[4096]; size_t n;
    add(&t, "", 0);
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) add(&t, buf, n);
    fclose(f);
    if (t.len >= 2 && (u8)t.data[0] == 0xFF && (u8)t.data[1] == 0xFE) {
        Text w = { 0 }; add(&w, "", 0);
        for (size_t i = 2; i + 1 < t.len; i += 2) { char o[4]; add(&w, o, utf8_of((u8)t.data[i] | (u32)(u8)t.data[i + 1] << 8, o)); }
        free(t.data); return w.data;
    }
    if (t.len >= 3 && !memcmp(t.data, "\xEF\xBB\xBF", 3)) memmove(t.data, t.data + 3, t.len - 2);
    return t.data;
}
static void trim(const char **s, size_t *n) {
    while (*n && (**s == ' ' || **s == '\t')) { (*s)++; (*n)--; }
    while (*n && ((*s)[*n - 1] == ' ' || (*s)[*n - 1] == '\t' || (*s)[*n - 1] == '\r')) (*n)--;
}
static int same(const char *a, size_t n, const char *b) { return strlen(b) == n && !strncasecmp(a, b, n); }
// one line: 1 = "[section]", 2 = "key=value", 0 = anything else
static int parse(const char *line, size_t n, const char **name, size_t *nn, const char **val, size_t *vn) {
    trim(&line, &n);
    if (!n || *line == ';') return 0;
    if (*line == '[') {
        const char *end = memchr(line, ']', n);
        if (!end) return 0;
        *name = line + 1; *nn = (size_t)(end - line - 1); trim(name, nn);
        return 1;
    }
    const char *eq = memchr(line, '=', n);
    if (!eq) return 0;
    *name = line; *nn = (size_t)(eq - line); trim(name, nn);
    *val = eq + 1; *vn = n - (size_t)(eq + 1 - line); trim(val, vn);
    return 2;
}

// Looks up (section, key). section NULL: every section name; key NULL: every key of the section; whole: "key=value"
// lines. Lists are NUL-separated. Returns NULL if the single key is not there.
static char *query(const char *path, const char *section, const char *key, int whole, size_t *outlen) {
    char *text = load(path);
    Text out = { 0 }; add(&out, "", 0);
    int inside = 0, found = 0;
    for (const char *p = text ? text : ""; *p; ) {
        const char *e = strchr(p, '\n'); size_t n = e ? (size_t)(e - p) : strlen(p);
        const char *name, *val; size_t nn, vn;
        int kind = parse(p, n, &name, &nn, &val, &vn);
        if (kind == 1) {
            if (!section) { add(&out, name, nn); add(&out, "", 1); }
            else if (inside && !key) break;          // only the first section of that name counts
            inside = section && same(name, nn, section);
        } else if (kind == 2 && inside) {
            if (!key) { add(&out, name, nn); if (whole) { add(&out, "=", 1); add(&out, val, vn); } add(&out, "", 1); }
            else if (same(name, nn, key)) {
                if (vn >= 2 && (*val == '"' || *val == '\'') && val[vn - 1] == *val) { val++; vn -= 2; }
                add(&out, val, vn); found = 1; break;
            }
        }
        p = e ? e + 1 : p + n;
    }
    free(text);
    if (section && key && !found) { free(out.data); return NULL; }
    *outlen = out.len;
    return out.data;
}

// The result as GetPrivateProfileString hands it out, into a buffer of `size` characters; returns the length.
static u32 profile_string(const char *path, const char *section, const char *key, const char *fallback, char *buf, u32 size) {
    size_t len = 0;
    char *v = query(path, section, key, 0, &len);
    if (!v) {
        len = strlen(fallback ? fallback : "");
        while (len && fallback[len - 1] == ' ') len--;
        v = malloc(len + 1); memcpy(v, fallback ? fallback : "", len); v[len] = 0;
    }
    int list = !section || !key;
    u32 r = 0;
    if (size) {
        u32 room = size - 1 - (list && size > 1);     // a list ends with two NULs
        r = len < room ? (u32)len : room;
        memcpy(buf, v, r); buf[r] = 0;
        if (list && size > 1) { buf[r + 1] = 0; if (len > room) r = size - 2; }   // the length counts each entry's NUL
    }
    free(v);
    return r;
}

static int write_string(const char *path, const char *section, const char *key, const char *value) {
    char *text = load(path);
    Text out = { 0 }; add(&out, "", 0);
    int inside = 0, seen = 0, done = 0;
    for (const char *p = text ? text : ""; *p; ) {
        const char *e = strchr(p, '\n'); size_t n = e ? (size_t)(e - p) : strlen(p), whole = n + (e ? 1 : 0);
        const char *name, *val; size_t nn, vn;
        int kind = parse(p, n, &name, &nn, &val, &vn), drop = 0;
        if (kind == 1) {
            if (inside && !done && key && value) { add(&out, key, strlen(key)); add(&out, "=", 1); add(&out, value, strlen(value)); add(&out, "\r\n", 2); done = 1; }
            inside = !seen && same(name, nn, section);
            seen |= inside;
            if (inside && !key) drop = 1;                 // delete the whole section
        } else if (inside) {
            if (!key) drop = 1;
            else if (kind == 2 && !done && same(name, nn, key)) {
                drop = 1; done = 1;
                if (value) { add(&out, key, strlen(key)); add(&out, "=", 1); add(&out, value, strlen(value)); add(&out, "\r\n", 2); }
            }
        }
        if (!drop) add(&out, p, whole);
        p += whole;
    }
    if (!done && key && value) {
        if (out.len && out.data[out.len - 1] != '\n') add(&out, "\r\n", 2);
        if (!seen) { add(&out, "[", 1); add(&out, section, strlen(section)); add(&out, "]\r\n", 3); }
        add(&out, key, strlen(key)); add(&out, "=", 1); add(&out, value, strlen(value)); add(&out, "\r\n", 2);
    }
    free(text);
    char host[2048]; rt_host_path(path, host, sizeof host);
    FILE *f = fopen(host, "wb");
    int ok = f && fwrite(out.data, 1, out.len, f) == out.len;
    if (f && fclose(f)) ok = 0;
    free(out.data);
    if (!ok) rt_set_last_error(5);
    return ok;
}

// ---- shims --------------------------------------------------------------------------------------------------
static char *narrow(u64 w) {
    if (!w) return NULL;
    Text t = { 0 }; add(&t, "", 0);
    for (; LD16(w); w += 2) { char o[4]; add(&t, o, utf8_of(LD16(w), o)); }
    return t.data;
}
static void widen(const char *s, u32 n, u64 out) {   // n characters, embedded NULs included, one byte each way
    u32 o = 0;
    for (u32 i = 0; i < n;) {
        u8 b = (u8)s[i]; int k = b < 0x80 ? 1 : b < 0xE0 ? 2 : 3;
        u32 u = k == 1 ? b : b & (0x7F >> k);
        for (int j = 1; j < k; j++) u = u << 6 | ((u8)s[i + j] & 63);
        i += (u32)k; ST16(out + 2 * o++, (u16)u);
    }
    ST16(out + 2 * o, 0);
}
static u32 get_w(u64 section, u64 key, u64 fallback, u64 buf, u32 size, u64 path) {
    char *s = narrow(section), *k = narrow(key), *d = narrow(fallback), *p = narrow(path);
    u32 r = 0;
    if (size && p) {
        char *tmp = calloc(3, size);
        u32 n = profile_string(p, s, k, d ? d : "", tmp, 3 * size - 2);
        if (n > size - 1) n = size - 1;
        widen(tmp, n, buf);
        for (u32 i = 0; i < n; ) { u8 b = (u8)tmp[i]; i += b < 0x80 ? 1 : b < 0xE0 ? 2 : 3; r++; }
        ST16(buf + 2 * r, 0);
        if ((!s || !k) && r + 1 < size) ST16(buf + 2 * r + 2, 0);
        free(tmp);
    }
    free(s); free(k); free(d); free(p);
    return r;
}
SHIM(GetPrivateProfileStringA) {  // (section, key, default, buf, size, file)
    RET(profile_string((const char *)AN(6), (const char *)A1, (const char *)A2, (const char *)A3, (char *)A4, (u32)AN(5)));
}
SHIM(GetPrivateProfileStringW) { RET(get_w(A1, A2, A3, A4, (u32)AN(5), AN(6))); }
static u32 profile_int(const char *path, const char *section, const char *key, int fallback) {
    size_t n;
    char *v = query(path, section, key, 0, &n);
    u32 r = v ? (u32)strtoll(v, NULL, 10) : (u32)fallback;
    free(v);
    return r;
}
SHIM(GetPrivateProfileIntA) { RET(profile_int((const char *)A4, (const char *)A1, (const char *)A2, (i32)A3)); }
SHIM(GetPrivateProfileIntW) {
    char *s = narrow(A1), *k = narrow(A2), *p = narrow(A4);
    u32 r = profile_int(p, s, k, (i32)A3);
    free(s); free(k); free(p);
    RET(r);
}
SHIM(GetPrivateProfileSectionNamesA) { RET(profile_string((const char *)A3, NULL, NULL, "", (char *)A1, (u32)A2)); }
SHIM(GetPrivateProfileSectionNamesW) { RET(get_w(0, 0, 0, A1, (u32)A2, A3)); }
SHIM(GetPrivateProfileSectionA) {  // (section, buf, size, file): "key=value" entries
    size_t len = 0;
    char *v = query((const char *)A4, (const char *)A1, NULL, 1, &len);
    u32 size = (u32)A3, r = 0;
    if (size > 1) { r = len < size - 2 ? (u32)len : size - 2; memcpy((void *)A2, v, r); ST8(A2 + r, 0); ST8(A2 + r + 1, 0); }
    free(v);
    RET(r);
}
SHIM(WritePrivateProfileStringA) {  // (section, key, value, file)
    if (!A1) RET(1);                // a flush request
    RET(write_string((const char *)A4, (const char *)A1, (const char *)A2, (const char *)A3));
}
SHIM(WritePrivateProfileStringW) {
    char *s = narrow(A1), *k = narrow(A2), *v = narrow(A3), *p = narrow(A4);
    int r = s && p ? write_string(p, s, k, v) : 1;
    free(s); free(k); free(v); free(p);
    RET(r);
}

const Shim shims_profile[] = {
#define E(n) { NULL, #n, sh_##n }
    E(GetPrivateProfileStringA), E(GetPrivateProfileStringW), E(GetPrivateProfileIntA), E(GetPrivateProfileIntW),
    E(GetPrivateProfileSectionNamesA), E(GetPrivateProfileSectionNamesW), E(GetPrivateProfileSectionA),
    E(WritePrivateProfileStringA), E(WritePrivateProfileStringW),
    { NULL, NULL, NULL }
};
