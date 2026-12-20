// MSVC C++ exception handling: __CxxFrameHandler3 and __CxxFrameHandler4, the language handlers cl.exe programs import
// from vcruntime140. Used when the program's own vcruntime140 isn't recompiled alongside it (a recompiled DLL wins).
//
// The FuncInfo/unwind-map/try-map parsing, type matching and catch-object construction are adapted from decanter
// (https://github.com/arnavbonigala/decanter, host/crt.c), MIT:
//
//   MIT License. Copyright (c) 2026 the decanter contributors
//   Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
//   documentation files (the "Software"), to deal in the Software without restriction, including without limitation
//   the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and
//   to permit persons to whom the Software is furnished to do so, subject to the following conditions:
//   The above copyright notice and this permission notice shall be included in all copies or substantial portions of
//   the Software.
//   THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO
//   THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
//   AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF
//   CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
//   IN THE SOFTWARE.
//
// Unwinding, resuming and nesting are wintomac's (runtime/seh.c).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "win32.h"

#define CXX_CODE 0xE06D7363u
enum { UNWINDING = 6, TARGET_UNWIND = 0x20, CONTINUE_SEARCH = 1 };

static __thread i32 uncaught, processing_throw;
void rt_cxx_throwing(void) { uncaught++; }
SHIM(__uncaught_exception) { RET(uncaught > 0); }
SHIM(__uncaught_exceptions) { RET(uncaught > 0 ? uncaught : 0); }
SHIM(__processing_throw) { RET((u64)&processing_throw); }   // imported by Wine's msvcp140

typedef struct { u32 adj, type; i32 catch_obj; u32 handler; } HandlerType;

static u64 adjust_ptr(u64 p, u64 ct) {   // CatchableType.thisDisplacement { mdisp, pdisp, vdisp }
    i32 mdisp = (i32)LD32(ct + 8), pdisp = (i32)LD32(ct + 12), vdisp = (i32)LD32(ct + 16);
    u64 r = p + (i64)mdisp;
    if (pdisp >= 0) r += (i64)(i32)LD32(LD64(p + (i64)pdisp) + (i64)vdisp) + pdisp;
    return r;
}

// vcruntime's export of the same step, imported by msvcp140 (std::exception_ptr)
SHIM(__AdjustPointer) { RET(adjust_ptr(A1, A2 - 8)); }   // (object, PMD); adjust_ptr takes the CatchableType

// The CatchableType of the thrown object that handler `h` accepts, or 0. Image-relative: h against hbase, ThrowInfo
// against tbase (the throwing image).
static u64 match(const HandlerType *h, u64 hbase, u64 ti, u64 tbase) {
    u64 arr = tbase + LD32(ti + 12);
    const char *want = h->type ? (const char *)(hbase + h->type + 16) : NULL;
    for (i32 i = 0; i < (i32)LD32(arr); i++) {
        u64 ct = tbase + LD32(arr + 4 + 4ull * i);
        if (!want || !*want) return ct;   // catch (...)
        u64 td = tbase + LD32(ct + 4);
        if (hbase + h->type != td && strcmp(want, (const char *)(td + 16))) continue;
        if ((LD32(ct) & 2) && !(h->adj & 8)) continue;   // catchable by reference only
        return ct;
    }
    return 0;
}

static void build_catch_object(Ctx *c, const HandlerType *h, u64 hbase, u64 ct, u64 tbase, u64 obj, u64 frame) {
    if (!h->catch_obj || !h->type || !LD8(hbase + h->type + 16)) return;
    u64 dst = frame + (i64)h->catch_obj;
    if (h->adj & 8) { ST64(dst, adjust_ptr(obj, ct)); return; }   // by reference
    u32 props = LD32(ct), size = LD32(ct + 20), copy = LD32(ct + 24);
    if (props & 1) {                                              // simple type (a thrown pointer is adjusted)
        memcpy((void *)dst, (void *)obj, size);
        if (size == 8 && LD64(dst)) ST64(dst, adjust_ptr(LD64(dst), ct));
        return;
    }
    u64 src = adjust_ptr(obj, ct);
    if (!copy) { memcpy((void *)dst, (void *)src, size); return; }
    u64 a[3] = { dst, src, 1 };
    rt_guest_call(c, tbase + copy, (props & 4) ? 3 : 2, a);
}

// ---- catching ---------------------------------------------------------------------------------

typedef struct {
    int fh4; u64 info, base, est;   // FuncInfo, image, establisher of the parent function
    int from, to;                   // unwind states of this frame to destroy before the catch block
    HandlerType h; u64 ct, tbase, obj, ti;
    u64 cont[2]; int ncont;         // FH4: continuation addresses in the table
} Match;
static void fh3_unwind_to(Ctx *c, u64 info, u64 base, u64 frame, int cur, int target);
static void fh4_unwind_to(Ctx *c, u64 info, u64 base, u64 frame, int cur, int target);

static u64 run_catch(Ctx *c, void *arg) {
    Match *m = arg;
    (m->fh4 ? fh4_unwind_to : fh3_unwind_to)(c, m->info, m->base, m->est, m->from, m->to);
    build_catch_object(c, &m->h, m->base, m->ct, m->tbase, m->obj, m->est);
    uncaught--;
    u64 a[2] = { m->est, m->est };
    u64 r = rt_guest_call(c, m->base + m->h.handler, 2, a);
    if (!rt_seh_catch_holds(c, m->obj)) rt_cxx_destroy(c, m->obj, m->ti, m->tbase);
    return m->ncont ? m->cont[m->ncont > 1 && r == 1] : r;
}

static void do_catch(Ctx *c, Match *m, u64 frame, u64 rec, int low, int high) __attribute__((noreturn));
static void do_catch(Ctx *c, Match *m, u64 frame, u64 rec, int low, int high) {
    // est = 0 for a try inside a catch funclet: it doesn't change which states the parent function's own frame is in
    RtCatch info = { frame == m->est ? m->est : 0, m->obj, m->ti, m->tbase, low, high };
    rt_seh_catch(c, frame, rec, &info, run_catch, m);   // the host stack stays put until it resumes the guest
}

// ---- __CxxFrameHandler3: FuncInfo { magic, maxState, unwindMap, nTry, tryMap, nIp, ipMap, unwindHelp, es, flags } ----
typedef struct { i32 low, high, catch_high, ncatch; u64 handlers; } Try;
static Try fh3_try(u64 info, u64 base, u32 i) {
    u64 t = base + LD32(info + 16) + 20ull * i;
    return (Try){ (i32)LD32(t), (i32)LD32(t + 4), (i32)LD32(t + 8), (i32)LD32(t + 12), base + LD32(t + 16) };
}
static void fh3_unwind_to(Ctx *c, u64 info, u64 base, u64 frame, int cur, int target) {
    u64 map = base + LD32(info + 8);
    int max = (i32)LD32(info + 4);
    while (cur > target && cur >= 0 && cur < max) {
        u32 act = LD32(map + 8ull * cur + 4);
        cur = (i32)LD32(map + 8ull * cur);
        u64 a[2] = { frame, frame };
        if (act) rt_guest_call(c, base + act, 2, a);
    }
}
static int fh3_ipstate(u64 info, u64 base, u64 pc) {
    u64 map = base + LD32(info + 24);
    u32 rva = (u32)(pc - base), n = LD32(info + 20);
    int st = -1;
    for (u32 i = 0; i < n && LD32(map + 8ull * i) <= rva; i++) st = (i32)LD32(map + 8ull * i + 4);
    return st;
}

SHIM(__CxxFrameHandler3) {   // (rec, establisher, ctx, disp)
    u64 rec = A1, frame = A2, disp = A4;
    u64 pc = LD64(disp), base = LD64(disp + 8);
    u64 info = base + LD32(LD64(disp + 56));
    u32 flags = LD32(rec + 4), ntry = LD32(info + 12);
    int ip = fh3_ipstate(info, base, pc);

    // Are we a catch funclet? Then locals and the unwindHelp slot are in the parent's frame, only try blocks inside
    // this catch block are ours, and unwinding stops at the block's own state.
    u64 est = frame; int funclet_high = -1, span = 0x7fffffff;
    for (u32 i = 0; i < ntry; i++) {
        Try t = fh3_try(info, base, i);
        if (ip > t.high && ip <= t.catch_high && t.catch_high - t.high < span) {
            span = t.catch_high - t.high; funclet_high = t.high;
            est = LD64(frame + LD32(t.handlers + 16));   // HandlerType.dispFrame
        }
    }
    const RtCatch *active = frame == est ? rt_seh_active_catch(c, est) : NULL;   // our catch block is running
    int cur = active ? active->low : ip;
    if (flags & UNWINDING) {
        // /EHs (EHFlags bit 0): destructors run for C++ exceptions only, not while __except handles a hardware fault
        if (!(flags & TARGET_UNWIND) && (LD32(rec) == CXX_CODE || !(LD32(info + 36) & 1)))
            fh3_unwind_to(c, info, base, est, cur, funclet_high);
        RET(CONTINUE_SEARCH);
    }
    if (LD32(rec) != CXX_CODE || LD32(rec + 24) < 3 || LD64(rec + 32) - 0x19930520u > 2 || !LD64(rec + 48)) RET(CONTINUE_SEARCH);
    u64 obj = LD64(rec + 40), ti = LD64(rec + 48), tbase = LD32(rec + 24) >= 4 ? LD64(rec + 56) : 0;
    int st = active && active->high + 1 > ip ? active->high + 1 : ip;   // past the try block we're catching for
    for (u32 i = 0; i < ntry; i++) {
        Try t = fh3_try(info, base, i);
        if (st < t.low || st > t.high || (frame != est && t.low <= funclet_high)) continue;
        for (i32 k = 0; k < t.ncatch; k++) {
            u64 h = t.handlers + 20ull * k;
            HandlerType ht = { LD32(h), LD32(h + 4), (i32)LD32(h + 8), LD32(h + 12) };
            u64 ct = match(&ht, base, ti, tbase);
            if (!ct) continue;
            Match m = { 0, info, base, est, cur, t.low, ht, ct, tbase, obj, ti, { 0, 0 }, 0 };
            do_catch(c, &m, frame, rec, t.low, t.high);
        }
    }
    // noexcept: an exception may not leave the function
    if (!active && (LD32(info) & 0x1fffffff) >= 0x19930522 && (LD32(info + 36) & 4)) {
        rt_log("std::terminate: C++ exception left a noexcept function"); exit(3);
    }
    RET(CONTINUE_SEARCH);
}

// ---- __CxxFrameHandler4: the compressed tables of /d2FH4 (cl.exe's default since VS 2019) ------------------
static u32 fh4_u(u64 *p) {   // compressed unsigned: the low bits give the length
    u32 b = LD8(*p), r;
    if (!(b & 1)) { r = b >> 1; *p += 1; }
    else if ((b & 3) == 1) { r = (b >> 2) | (u32)LD8(*p + 1) << 6; *p += 2; }
    else if ((b & 7) == 3) { r = (b >> 3) | (u32)LD8(*p + 1) << 5 | (u32)LD8(*p + 2) << 13; *p += 3; }
    else if ((b & 15) == 7) { r = (b >> 4) | (u32)LD8(*p + 1) << 4 | (u32)LD8(*p + 2) << 12 | (u32)LD8(*p + 3) << 20; *p += 4; }
    else { r = LD32(*p + 1); *p += 5; }
    return r;
}
static u32 fh4_rva(u64 *p) { u32 r = LD32(*p); *p += 4; return r; }
typedef struct { u8 hdr; u32 unwind_map, try_map, ip_map, frame; } Info4;
static Info4 fh4_info(u64 p) {
    Info4 fi = { LD8(p++), 0, 0, 0, 0 };
    if (fi.hdr & 4) fh4_u(&p);                       // BBT flags
    if (fi.hdr & 8) fi.unwind_map = fh4_rva(&p);
    if (fi.hdr & 16) fi.try_map = fh4_rva(&p);
    fi.ip_map = fh4_rva(&p);
    if (fi.hdr & 1) fi.frame = fh4_u(&p);            // catch funclet: where its parent's frame pointer is
    return fi;
}
static int fh4_ipstate(const Info4 *fi, u64 base, u64 fstart, u64 pc) {
    u64 p = base + fi->ip_map;
    if (fi->hdr & 2) {                               // separated code: one map per segment
        u32 n = fh4_u(&p), map = 0;
        for (u32 i = 0; i < n; i++) { u32 seg = fh4_rva(&p), m = fh4_rva(&p); if (base + seg == fstart) map = m; }
        if (!map) return -1;
        p = base + map;
    }
    u32 n = fh4_u(&p), off = 0;
    int st = -1;
    for (u32 i = 0; i < n; i++) {
        off += fh4_u(&p);
        if (off > pc - fstart) break;
        st = (int)fh4_u(&p) - 1;
    }
    return st;
}
static void fh4_unwind_to(Ctx *c, u64 info, u64 base, u64 frame, int cur, int target) {
    Info4 fi = fh4_info(info);
    if (!fi.unwind_map) return;
    u64 p = base + fi.unwind_map;
    u32 n = fh4_u(&p);
    // entries are variable-sized and link backwards by byte offset
    struct { int prev; u32 type, action, obj, at; } *e = calloc(n ? n : 1, sizeof *e);
    u64 start = p;
    for (u32 i = 0; i < n; i++) {
        e[i].at = (u32)(p - start);
        u32 v = fh4_u(&p), back = v >> 2;
        e[i].type = v & 3; e[i].prev = -1;
        if (back) for (u32 k = 0; k < i; k++) if (e[k].at == e[i].at - back) e[i].prev = (int)k;
        if (e[i].type) { e[i].action = fh4_rva(&p); if (e[i].type != 3) e[i].obj = fh4_u(&p); }
    }
    while (cur > target && cur >= 0 && cur < (int)n) {
        u32 type = e[cur].type, action = e[cur].action, at = e[cur].obj;
        cur = e[cur].prev;
        if (!type || !action) continue;
        if (type == 3) { u64 a[2] = { frame, frame }; rt_guest_call(c, base + action, 2, a); continue; }
        u64 obj = frame + at;                        // 1: destructor of a local, 2: of what a local points to
        if (type == 2) obj = LD64(obj);
        u64 a[2] = { obj, frame };
        rt_guest_call(c, base + action, 2, a);
    }
    free(e);
}

SHIM(__CxxFrameHandler4) {
    u64 rec = A1, frame = A2, disp = A4;
    u64 pc = LD64(disp), base = LD64(disp + 8), fstart = base + LD32(LD64(disp + 16));
    u64 info = base + LD32(LD64(disp + 56));
    Info4 fi = fh4_info(info);
    u32 flags = LD32(rec + 4);
    int ip = fh4_ipstate(&fi, base, fstart, pc);
    u64 est = (fi.hdr & 1) ? LD64(frame + fi.frame) : frame;
    const RtCatch *active = frame == est ? rt_seh_active_catch(c, est) : NULL;
    int cur = active ? active->low : ip;
    if (flags & UNWINDING) {
        if (!(flags & TARGET_UNWIND) && (LD32(rec) == CXX_CODE || !(fi.hdr & 32))) fh4_unwind_to(c, info, base, est, cur, -1);
        RET(CONTINUE_SEARCH);
    }
    if (LD32(rec) != CXX_CODE || LD32(rec + 24) < 3 || LD64(rec + 32) - 0x19930520u > 2 || !LD64(rec + 48)) RET(CONTINUE_SEARCH);
    u64 obj = LD64(rec + 40), ti = LD64(rec + 48), tbase = LD32(rec + 24) >= 4 ? LD64(rec + 56) : 0;
    int st = active && active->high + 1 > ip ? active->high + 1 : ip;
    u64 tp = base + fi.try_map;
    u32 ntry = fi.try_map ? fh4_u(&tp) : 0;
    for (u32 i = 0; i < ntry; i++) {
        int low = (int)fh4_u(&tp), high = (int)fh4_u(&tp);
        fh4_u(&tp);                                  // catchHigh
        u64 hp = base + fh4_rva(&tp);
        if (st < low || st > high) continue;
        u32 nh = fh4_u(&hp);
        for (u32 k = 0; k < nh; k++) {
            u8 hh = LD8(hp++);
            HandlerType ht = { 0, 0, 0, 0 };
            if (hh & 1) ht.adj = fh4_u(&hp);
            if (hh & 2) ht.type = fh4_rva(&hp);
            if (hh & 4) ht.catch_obj = (i32)fh4_u(&hp);
            ht.handler = fh4_rva(&hp);
            Match m = { 1, info, base, est, cur, low, ht, 0, tbase, obj, ti, { 0, 0 }, (hh >> 4) & 3 };
            if (m.ncont > 2) m.ncont = 2;
            for (int q = 0; q < m.ncont; q++) m.cont[q] = (hh & 8) ? base + fh4_rva(&hp) : fstart + fh4_u(&hp);
            if (!(m.ct = match(&ht, base, ti, tbase))) continue;
            do_catch(c, &m, frame, rec, low, high);
        }
    }
    if (!active && (fi.hdr & 64)) { rt_log("std::terminate: C++ exception left a noexcept function"); exit(3); }
    RET(CONTINUE_SEARCH);
}

const Shim shims_cxx_eh[] = {
#define E(n) { NULL, #n, sh_##n }
    E(__CxxFrameHandler3), E(__CxxFrameHandler4), E(__uncaught_exception), E(__uncaught_exceptions), E(__processing_throw),
    E(__AdjustPointer),
    { NULL, "__CxxFrameHandler", sh___CxxFrameHandler3 },
#undef E
    { 0, 0, 0 }
};
