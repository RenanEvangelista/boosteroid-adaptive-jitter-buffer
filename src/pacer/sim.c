/* sim.c - replays a pktmon packet capture through the buffer core and compares
 * when each frame becomes DECODABLE (nd packets) before vs. after the buffer.
 * Input: binary records of { int64 t_us; uint16 fid, idx, nd, nt; } */
#include <stdio.h>
#include <stdlib.h>
#include "pacer_core.h"
#pragma pack(push,1)
typedef struct { long long t; unsigned short fid, idx, nd, nt; } Ev;
#pragma pack(pop)
static Core C;
#define MAXF 200000
#define MAXP 400000
static long long pfr[MAXP], parr[MAXP], pdlv[MAXP]; static int pslot[MAXP];
static long long in_dec[MAXF], out_dec[MAXF]; static int fnd[MAXF], seen[MAXF];
static int cmpd(const void *a, const void *b) { double x = *(double*)a, y = *(double*)b; return x < y ? -1 : x > y; }
static int cmpl(const void *a, const void *b) { long long x = *(long long*)a, y = *(long long*)b; return x < y ? -1 : x > y; }
static void report(const char *name, long long *done, int nf) {
    static double d[MAXF]; int k = 0;
    for (int i = 1; i < nf; i++) if (seen[i] && seen[i-1]) d[k++] = (done[i] - done[i-1]) / 1000.0;
    double mean = 0; for (int i = 0; i < k; i++) mean += d[i]; mean /= k;
    int off2 = 0, off1 = 0;
    for (int i = 0; i < k; i++) { double e = d[i] - mean; if (e < 0) e = -e; if (e > 2) off2++; if (e > 1) off1++; }
    qsort(d, k, sizeof(double), cmpd);
    printf("%-24s n=%d | p1 %.2f p5 %.2f p50 %.2f p95 %.2f p99 %.2f | >1ms %.1f%% >2ms %.1f%%\n", name, k, d[k/100], d[k/20], d[k/2], d[k*95/100], d[k*99/100], 100.0*off1/k, 100.0*off2/k);
}
int main(int argc, char **argv) {
    long long margin = argc > 2 ? atoll(argv[2]) : 300, fixed = argc > 3 ? atoll(argv[3]) : -1;
    FILE *fp = fopen(argv[1], "rb"); fseek(fp, 0, SEEK_END); long sz = ftell(fp); rewind(fp);
    int n = sz / sizeof(Ev); Ev *ev = malloc(sz); if (fread(ev, sizeof(Ev), n, fp) != (size_t)n) return 1; fclose(fp);
    core_init(&C, margin, fixed, 0);
    /* pktmon dropped ~30% of packets in our capture: clamp nd to what is in the file */
    static int got[65536]; for (int i = 0; i < n; i++) got[ev[i].fid]++;
    for (int i = 0; i < n; i++) if (ev[i].nd > got[ev[i].fid]) ev[i].nd = got[ev[i].fid];
    long long base = -1, U = 0; int haveU = 0, np = 0;
    /* packets held per slot: we record slot; at release set delivery */
    static int pid_of[NPOOL]; int outi[256]; long long wake = 0;
    #define DELIVER(tm) for (int q = 0; q < k; q++) { pdlv[pid_of[outi[q]]] = (tm); core_free(&C, outi[q]); }
    for (int i = 0; i < n && np < MAXP; i++) {
        long long now = ev[i].t;
        while (C.npend > 0 && wake <= now) { long long w2; int k = core_step(&C, wake, outi, 256, &w2); DELIVER(wake); if (w2 <= wake) w2 = wake + 1; wake = w2; }
        long long fu;
        if (!haveU) { U = ev[i].fid; haveU = 1; fu = U; base = U; }
        else { short d = (short)(unsigned short)(ev[i].fid - (unsigned short)(U & 0xffff)); fu = U + d; if (d > 0) U = fu; }
        long long r = fu - base; if (r < 0 || r >= MAXF) continue;
        seen[r] = 1; fnd[r] = ev[i].nd;
        int fl; int s = core_packet(&C, now, ev[i].fid, ev[i].idx, ev[i].nd, &fl);
        while (fl >= 0) { int k = core_drain_slot(&C, fl, outi, 256); DELIVER(now); s = core_packet(&C, now, ev[i].fid, ev[i].idx, ev[i].nd, &fl); }
        pfr[np] = r; parr[np] = now; pdlv[np] = now;
        if (s >= 0) { int pi = core_hold(&C, s, now); if (pi >= 0) { pid_of[pi] = np; pdlv[np] = -1; } }
        np++;
        { long long w2; int k = core_step(&C, now, outi, 256, &w2); DELIVER(now); wake = w2; }
    }
    { int und = 0; long long lastt = parr[np-1]; for (int j = 0; j < np; j++) if (pdlv[j] < 0) { und++; if (und < 5) printf("not delivered: pkt %d frame %lld arrival %.3f s (end %.3f)\n", j, pfr[j], parr[j]/1e6, lastt/1e6); } printf("undelivered packets: %d of %d | pending at end %d\n", und, np, C.npend); }
    { static long long a[MAXP], b[MAXP]; int m = 0; for (int j = 0; j < np; j++) if (pdlv[j] >= 0) { a[m] = parr[j]; b[m] = pdlv[j]; m++; }
      qsort(a, m, 8, cmpl); qsort(b, m, 8, cmpl); int ga = 0, gb = 0; for (int j = 1; j < m; j++) { if (a[j]-a[j-1] < 10) ga++; if (b[j]-b[j-1] < 10) gb++; }
      printf("back-to-back packets (<10us apart): original %.1f%% | buffer %.1f%%\n", 100.0*ga/m, 100.0*gb/m); }
    int nf = (int)(U - base + 1);
    /* decodable time = nd-th smallest arrival/delivery */
    static long long *A[MAXF]; static int cnt[MAXF];
    for (int j = 0; j < np; j++) cnt[pfr[j]]++;
    long long *pool_a = malloc(sizeof(long long) * np * 2); long long off = 0;
    static long long oa[MAXF], ob[MAXF];
    for (int f = 0; f < nf; f++) { oa[f] = off; off += cnt[f]; ob[f] = off; off += cnt[f]; cnt[f] = 0; }
    for (int j = 0; j < np; j++) { long long f = pfr[j]; long long dv = pdlv[j] < 0 ? parr[j] : pdlv[j]; if (pdlv[j] < 0) seen[f] = 0; pool_a[oa[f] + cnt[f]] = parr[j]; pool_a[ob[f] + cnt[f]] = dv; cnt[f]++; }
    long long sumd = 0, nd_ = 0;
    for (int f = 0; f < nf; f++) {
        /* capture lost ~30% of packets: use min(nd, received) */
        int k = fnd[f] < cnt[f] ? fnd[f] : cnt[f]; if (k <= 0 || f < 400) { seen[f] = 0; continue; }
        qsort(pool_a + oa[f], cnt[f], 8, cmpl); qsort(pool_a + ob[f], cnt[f], 8, cmpl);
        in_dec[f] = pool_a[oa[f] + k - 1]; out_dec[f] = pool_a[ob[f] + k - 1];
        sumd += out_dec[f] - in_dec[f]; nd_++;
    }
    printf("margin %lld fixed %lld | D final %lld us | %.3f fps | p2..p98 %lld..%lld us\n", margin, fixed, C.D, 1e6 / C.P, C.p_lo, C.p_hi);
    report("BEFORE (network)", in_dec, nf);
    report("AFTER (buffer)", out_dec, nf);
    printf("mean added delay %.2f ms | frames held %ld, released not-decodable %ld of %ld\n", (double)sumd / nd_ / 1000.0, C.st_held, C.st_late, C.st_frames);
    return 0;
}
