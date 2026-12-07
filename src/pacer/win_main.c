/* pacer.exe - experimental jitter buffer for Boosteroid's video stream.
 * Intercepts the video UDP packets with WinDivert, holds each frame for a few
 * milliseconds and hands everything to the Boosteroid app at a steady cadence.
 * No CRT: built with clang (windows-msvc target) + lld-link.
 * Ctrl+C stops it and returns traffic to normal. */
#include "pacer_core.h"

typedef unsigned long long u64; typedef unsigned int u32; typedef unsigned char u8;
typedef unsigned long long size_t_;
#define IMP __declspec(dllimport)
IMP void *__stdcall GetStdHandle(u32);
IMP int   __stdcall WriteFile(void*, const void*, u32, u32*, void*);
IMP int   __stdcall QueryPerformanceCounter(i64*);
IMP int   __stdcall QueryPerformanceFrequency(i64*);
IMP void *__stdcall CreateThread(void*, size_t_, u32 (__stdcall*)(void*), void*, u32, u32*);
IMP u32   __stdcall WaitForSingleObject(void*, u32);
IMP void  __stdcall Sleep(u32);
IMP void  __stdcall InitializeSRWLock(void**);
IMP void  __stdcall AcquireSRWLockExclusive(void**);
IMP void  __stdcall ReleaseSRWLockExclusive(void**);
IMP void *__stdcall CreateWaitableTimerExW(void*, const unsigned short*, u32, u32);
IMP int   __stdcall SetWaitableTimer(void*, const i64*, int, void*, void*, int);
IMP void *__stdcall LoadLibraryA(const char*);
IMP void *__stdcall GetProcAddress(void*, const char*);
IMP u32   __stdcall GetLastError(void);
IMP void  __stdcall ExitProcess(u32);
IMP int   __stdcall SetConsoleCtrlHandler(int (__stdcall*)(u32), int);
IMP int   __stdcall SetPriorityClass(void*, u32);
IMP void *__stdcall GetCurrentProcess(void);
IMP int   __stdcall SetThreadPriority(void*, int);
IMP void *__stdcall GetCurrentThread(void);
IMP char *__stdcall GetCommandLineA(void);
IMP int   __stdcall SwitchToThread(void);
IMP int   __stdcall SetConsoleTitleA(const char*);
IMP u32   __stdcall timeBeginPeriod(u32);

int _fltused = 0;
void *memset(void *d, int c, size_t_ n) { volatile u8 *p = (volatile u8*)d; while (n--) *p++ = (u8)c; return d; }
void *memcpy(void *d, const void *s, size_t_ n) { volatile u8 *p = (volatile u8*)d; const volatile u8 *q = (const volatile u8*)s; while (n--) *p++ = *q++; return d; }
static void cpy(void *d, const void *s, u32 n) { u64 *a = (u64*)d; const u64 *b = (const u64*)s; while (n >= 8) { *a++ = *b++; n -= 8; } u8 *c = (u8*)a; const u8 *e = (const u8*)b; while (n--) *c++ = *e++; }

/* ---------- console output ---------- */
static char ob[1024]; static int ol;
static void o_s(const char *s) { while (*s && ol < 1000) ob[ol++] = *s++; }
static void o_i(i64 v) { char t[24]; int n = 0; if (v < 0) { o_s("-"); v = -v; } do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v); while (n) ob[ol++] = t[--n]; }
static void o_ms(i64 us) { if (us < 0) { o_s("-"); us = -us; } o_i(us / 1000); o_s("."); i64 f = (us % 1000) / 10; if (f < 10) o_s("0"); o_i(f); }
static void o_flush(void) { u32 w; ob[ol++] = '\r'; ob[ol++] = '\n'; WriteFile(GetStdHandle((u32)-11), ob, ol, &w, 0); ol = 0; }
static void say(const char *s) { o_s(s); o_flush(); }

/* ---------- WinDivert ---------- */
typedef void *(*PFOpen)(const char*, int, short, u64);
typedef int (*PFRecvEx)(void*, void*, u32, u32*, u64, void*, u32*, void*);
typedef int (*PFSendEx)(void*, const void*, u32, u32*, u64, const void*, u32, void*);
typedef int (*PFClose)(void*);
typedef int (*PFSetParam)(void*, int, u64);
typedef int (*PFShutdown)(void*, int);
static PFOpen wdOpen; static PFRecvEx wdRecvEx; static PFSendEx wdSendEx; static PFClose wdClose; static PFSetParam wdSetParam; static PFShutdown wdShutdown;
#define ADDRSZ 80
#define BATCH 255

static void *g_h; static volatile int g_stop;
static void *g_lock; static Core g_core; static i64 g_freq;

static i64 qpc_us(i64 q) { return (q / g_freq) * 1000000 + ((q % g_freq) * 1000000) / g_freq; }
static i64 now_us(void) { i64 q; QueryPerformanceCounter(&q); return qpc_us(q); }

/* ---------- held-packet storage ---------- */
#define PKTMAX 1600
typedef struct { u32 len; u8 addr[ADDRSZ]; u8 data[PKTMAX]; } Pkt;
static Pkt pool[NPOOL];

/* send batches of packets (call with the lock held when draining slots) */
typedef struct { u8 buf[BATCH * PKTMAX]; u8 addr[BATCH * ADDRSZ]; u32 len; u32 n; } Batch;
static void batch_send(Batch *b) { if (b->n) { u32 sent; wdSendEx(g_h, b->buf, b->len, &sent, 0, b->addr, b->n * ADDRSZ, 0); } b->n = 0; b->len = 0; }
static void batch_add(Batch *b, const u8 *data, u32 len, const u8 *addr) {
    if (len > sizeof(b->buf) / 2) { u32 sent; batch_send(b); wdSendEx(g_h, data, len, &sent, 0, addr, ADDRSZ, 0); return; }
    if (b->n >= BATCH || b->len + len > sizeof(b->buf)) batch_send(b);
    cpy(b->buf + b->len, data, len); cpy(b->addr + b->n * ADDRSZ, addr, ADDRSZ); b->len += len; b->n++;
}
static int g_out[NPOOL];
static void emit(int n, Batch *b) { for (int k = 0; k < n; k++) { int i = g_out[k]; batch_add(b, pool[i].data, pool[i].len, pool[i].addr); core_free(&g_core, i); } }
static void slot_drain(int s, Batch *b) { for (;;) { int n = core_drain_slot(&g_core, s, g_out, NPOOL); emit(n, b); if (g_core.fr[s].head < 0 || n == 0) break; } }

/* ---------- video flow detection ---------- */
typedef struct { u8 ip[16]; u16 sp, dp; u8 v6; int cnt; } Flow;
static Flow cand[16]; static int ncand; static i64 win_start;
static Flow vid; static int locked; static i64 vid_last;
static int flow_eq(const Flow *a, const u8 *ip, int v6, u16 sp, u16 dp) {
    if (a->v6 != v6 || a->sp != sp || a->dp != dp) return 0;
    for (int i = 0; i < (v6 ? 16 : 4); i++) if (a->ip[i] != ip[i]) return 0; return 1;
}
static u16 rd16le(const u8 *p) { return (u16)(p[0] | (p[1] << 8)); }
static u16 rd16be(const u8 *p) { return (u16)((p[0] << 8) | p[1]); }
static int hdr_ok(const u8 *pl, u32 plen) {
    if (plen < 12) return 0;
    u32 idx = rd16le(pl + 4), nd = rd16le(pl + 6), nt = rd16le(pl + 8);
    return nd >= 1 && nd <= nt && nt <= 1024 && idx < nt;
}

static Batch rb_pass;
static u8 rbuf[BATCH * 2048 + 65536]; static u8 raddr[BATCH * ADDRSZ];

static u32 __stdcall recv_thread(void *arg) {
    (void)arg; SetThreadPriority(GetCurrentThread(), 15);
    while (!g_stop) {
        u32 rlen = 0, alen = BATCH * ADDRSZ;
        if (!wdRecvEx(g_h, rbuf, sizeof(rbuf), &rlen, 0, raddr, &alen, 0)) { if (g_stop) break; Sleep(1); continue; }
        u32 np = alen / ADDRSZ, off = 0;
        for (u32 k = 0; k < np && off < rlen; k++) {
            u8 *p = rbuf + off, *ad = raddr + k * ADDRSZ; u32 len;
            int v = p[0] >> 4, v6 = (v == 6); u32 ihl; u8 proto;
            if (v == 4) { len = rd16be(p + 2); ihl = (u32)(p[0] & 15) * 4; proto = p[9]; }
            else if (v == 6) { len = 40u + rd16be(p + 4); ihl = 40; proto = p[6]; }
            else { len = rlen - off; ihl = 0; proto = 0; }
            if (len == 0 || off + len > rlen) len = rlen - off;
            off += len;
            int handled = 0;
            if (proto == 17 && len >= ihl + 8) {
                u8 *ip = v6 ? p + 8 : p + 12; u16 sp = rd16be(p + ihl), dp = rd16be(p + ihl + 2);
                u8 *pl = p + ihl + 8; u32 plen = len - ihl - 8;
                i64 t = qpc_us(*(i64*)ad);
                if (!locked) {
                    if (plen >= 1000 && hdr_ok(pl, plen)) {
                        int f = -1; for (int i = 0; i < ncand; i++) if (flow_eq(&cand[i], ip, v6, sp, dp)) { f = i; break; }
                        if (f < 0 && ncand < 16) { f = ncand++; for (int i = 0; i < 16; i++) cand[f].ip[i] = i < (v6 ? 16 : 4) ? ip[i] : 0; cand[f].v6 = (u8)v6; cand[f].sp = sp; cand[f].dp = dp; cand[f].cnt = 0; }
                        if (f >= 0) cand[f].cnt++;
                    }
                    if (t - win_start > 1000000) {
                        int b = -1; for (int i = 0; i < ncand; i++) if (b < 0 || cand[i].cnt > cand[b].cnt) b = i;
                        if (b >= 0 && cand[b].cnt >= 1500) {
                            vid = cand[b]; locked = 1; vid_last = t;
                            o_s("Video stream found: "); if (!v6) { for (int i = 0; i < 4; i++) { o_i(vid.ip[i]); if (i < 3) o_s("."); } } else o_s("(IPv6)");
                            o_s(" port "); o_i(vid.sp); o_s(" -> "); o_i(vid.dp); o_s(". Warming up ~2 s..."); o_flush();
                        }
                        ncand = 0; win_start = t;
                    }
                } else if (flow_eq(&vid, ip, v6, sp, dp)) {
                    vid_last = t;
                    if (hdr_ok(pl, plen) && len <= PKTMAX) {
                        AcquireSRWLockExclusive(&g_lock);
                        int pidx = rd16le(pl + 4), pnd = rd16le(pl + 6);
                        int fl, s = core_packet(&g_core, t, rd16le(pl + 2), pidx, pnd, &fl);
                        for (int guard = 0; fl >= 0 && guard < 300; guard++) { slot_drain(fl, &rb_pass); s = core_packet(&g_core, t, rd16le(pl + 2), pidx, pnd, &fl); }
                        if (fl >= 0) s = -1;
                        if (s >= 0) {
                            int i = core_hold(&g_core, s, t);
                            if (i >= 0) { pool[i].len = len; cpy(pool[i].addr, ad, ADDRSZ); cpy(pool[i].data, p, len); handled = 1; }
                            else { /* pool full: release the whole frame now */ slot_drain(s, &rb_pass); }
                        }
                        ReleaseSRWLockExclusive(&g_lock);
                    }
                }
                if (locked && t - vid_last > 3000000) { locked = 0; say("Video stream stopped. Searching again..."); }
            }
            if (!handled) batch_add(&rb_pass, p, len, ad);
        }
        batch_send(&rb_pass);
    }
    return 0;
}

/* ---------- high-precision wait ---------- */
static void *g_timer;
static void wait_us(i64 us) {
    if (us <= 0) return;
    if (g_timer) { i64 due = -us * 10; SetWaitableTimer(g_timer, &due, 0, 0, 0, 0); WaitForSingleObject(g_timer, 0xFFFFFFFF); }
    else Sleep((u32)((us + 999) / 1000));
}

static Batch sb;
static u32 __stdcall send_thread(void *arg) {
    (void)arg; SetThreadPriority(GetCurrentThread(), 15);
    i64 wake = 0;
    while (!g_stop) {
        AcquireSRWLockExclusive(&g_lock);
        int n = core_step(&g_core, now_us(), g_out, 255, &wake);
        emit(n, &sb);
        ReleaseSRWLockExclusive(&g_lock);
        batch_send(&sb);
        i64 dt = wake - now_us();
        if (dt > 500) { i64 w = dt - 300; if (w > 300) w = 300; wait_us(w); }   /* wake at least every 0.3 ms */
        else { i64 until = now_us() + (dt < 100 ? dt : 100); while (now_us() < until) SwitchToThread(); }
    }
    return 0;
}

static int __stdcall on_ctrl(u32 t) { (void)t; g_stop = 1; return 1; }

static int parse_num(const char *s, i64 *v) { i64 x = 0; int n = 0; while (*s >= '0' && *s <= '9') { x = x * 10 + (*s - '0'); s++; n++; } *v = x; return n > 0; }
static int starts(const char *s, const char *p) { while (*p) if (*s++ != *p++) return 0; return 1; }

void mainCRTStartup(void) {
    SetConsoleTitleA("Boosteroid Pacer (Ctrl+C to exit)");
    say("=== Boosteroid Pacer - experimental jitter buffer ===");
    i64 margin = 300, fixed = -1; int measure = 0;
    char *cl = GetCommandLineA();
    if (*cl == '"') { cl++; while (*cl && *cl != '"') cl++; if (*cl) cl++; } else { while (*cl && *cl != ' ') cl++; }
    while (*cl) {
        while (*cl == ' ') cl++;
        if (starts(cl, "measure") || starts(cl, "medir")) measure = 1;
        else if (starts(cl, "fixed=")) parse_num(cl + 6, &fixed);
        else if (starts(cl, "fixo=")) parse_num(cl + 5, &fixed);
        else if (starts(cl, "margin=")) parse_num(cl + 7, &margin);
        else if (starts(cl, "margem=")) parse_num(cl + 7, &margin);
        while (*cl && *cl != ' ') cl++;
    }
    if (measure) say("MEASURE mode: holds nothing, only shows arrival irregularity.");
    else if (fixed >= 0) { o_s("FIXED delay of "); o_ms(fixed); o_s(" ms."); o_flush(); }
    else { o_s("ADAPTIVE delay (margin "); o_ms(margin); o_s(" ms)."); o_flush(); }

    void *dll = LoadLibraryA("WinDivert.dll");
    if (!dll) { say("ERROR: WinDivert.dll not found. Put WinDivert.dll and WinDivert64.sys in the same folder as pacer.exe."); Sleep(15000); ExitProcess(1); }
    wdOpen = (PFOpen)GetProcAddress(dll, "WinDivertOpen"); wdRecvEx = (PFRecvEx)GetProcAddress(dll, "WinDivertRecvEx");
    wdSendEx = (PFSendEx)GetProcAddress(dll, "WinDivertSendEx"); wdClose = (PFClose)GetProcAddress(dll, "WinDivertClose");
    wdSetParam = (PFSetParam)GetProcAddress(dll, "WinDivertSetParam"); wdShutdown = (PFShutdown)GetProcAddress(dll, "WinDivertShutdown");
    if (!wdOpen || !wdRecvEx || !wdSendEx || !wdClose) { say("ERROR: incompatible WinDivert version. Use 2.2.x."); Sleep(15000); ExitProcess(1); }

    QueryPerformanceFrequency(&g_freq);
    InitializeSRWLock(&g_lock);
    core_init(&g_core, margin, fixed, measure);
    g_timer = CreateWaitableTimerExW(0, 0, 0x2 /*HIGH_RESOLUTION*/, 0x1F0003);
    if (!g_timer) { timeBeginPeriod(1); say("Warning: high-resolution timer unavailable; lower precision."); }
    SetPriorityClass(GetCurrentProcess(), 0x80 /*HIGH*/);

    g_h = wdOpen("inbound and !loopback and udp and udp.PayloadLength >= 12", 0, 0, 0);
    if (g_h == (void*)(i64)-1 || !g_h) {
        u32 e = GetLastError(); o_s("ERROR opening WinDivert (code "); o_i(e); o_s(")."); o_flush();
        if (e == 5) say("Run as ADMINISTRATOR (right click > Run as administrator).");
        else if (e == 2) say("WinDivert64.sys not found in pacer.exe's folder.");
        else if (e == 577 || e == 1275) say("Windows blocked the driver (signature/antivirus). Check whether your antivirus quarantined WinDivert64.sys.");
        Sleep(20000); ExitProcess(1);
    }
    if (wdSetParam) { wdSetParam(g_h, 0, 16384); wdSetParam(g_h, 1, 2000); wdSetParam(g_h, 2, 33554432); }
    SetConsoleCtrlHandler(on_ctrl, 1);
    say("Running. Open (or keep playing) your game on Boosteroid. Ctrl+C to exit.");
    say("Searching for the video stream...");
    win_start = now_us();
    void *t1 = CreateThread(0, 0, recv_thread, 0, 0, 0);
    void *t2 = CreateThread(0, 0, send_thread, 0, 0, 0);
    (void)t1; (void)t2;

    int tick = 0;
    while (!g_stop) {
        Sleep(100);
        if (++tick % 50) continue;
        AcquireSRWLockExclusive(&g_lock);
        long fr = g_core.st_frames, held = g_core.st_held, late = g_core.st_late; i64 plo = g_core.p_lo, phi = g_core.p_hi;
        i64 D = g_core.D; double P = g_core.P; int valid = g_core.valid, warm = g_core.warm;
        g_core.st_frames = g_core.st_held = g_core.st_late = 0; g_core.st_jit_sum = 0; g_core.st_jit_n = 0; g_core.st_jit_max = 0;
        ReleaseSRWLockExclusive(&g_lock);
        if (!locked || fr == 0) continue;
        if (!valid || warm < 240) { say("Warming up..."); continue; }
        o_s("server fps "); o_i((i64)(1e8 / P) / 100); o_s("."); { i64 c = (i64)(1e8 / P) % 100; if (c < 10) o_s("0"); o_i(c); }
        o_s(" | arrival spread "); o_ms(phi - plo); o_s(" ms");
        if (!measure) {
            o_s(" | buffer "); o_ms(D); o_s(" ms | on time ");
            i64 ok = held - late; if (ok < 0) ok = 0; o_i(fr ? (ok * 1000 / fr) / 10 : 0); o_s("."); o_i(fr ? (ok * 1000 / fr) % 10 : 0); o_s("%");
            o_s(" | late "); o_i(late);
        }
        o_flush();
    }
    say("Exiting: releasing held frames and returning traffic to normal...");
    WaitForSingleObject(t2, 1000);
    AcquireSRWLockExclusive(&g_lock);
    g_core.measure_only = 1;
    while (g_core.npend > 0) { i64 w; int s = core_next(&g_core, &w); if (s < 0) break; slot_drain(s, &sb); }
    ReleaseSRWLockExclusive(&g_lock);
    batch_send(&sb);
    if (wdShutdown) wdShutdown(g_h, 3);
    WaitForSingleObject(t1, 1000);
    wdClose(g_h);
    say("Done. Traffic is back to normal.");
    ExitProcess(0);
}
