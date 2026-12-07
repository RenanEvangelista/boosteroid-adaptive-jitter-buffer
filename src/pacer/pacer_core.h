/* pacer_core.h - logica portavel do jitter buffer (sem dependencias de SO).
 * Tempo sempre em microssegundos (i64).
 * Cabecalho de video do Boosteroid observado (little-endian):
 *   [0..1] seq de pacote  [2..3] id do frame  [4..5] indice no frame
 *   [6..7] pacotes de dados  [8..9] pacotes totais (dados+FEC)  [10..11] tamanho util
 */
#ifndef PACER_CORE_H
#define PACER_CORE_H

typedef long long i64;
typedef unsigned short u16;

#define NSLOT   4096           /* frames rastreados (potencia de 2) */
#define EST_N   1200           /* frames usados no ajuste do ritmo (~10 s) */
#define RES_N   480            /* frames usados no calculo do atraso (~4 s) */
#define MAXPEND 128
#define NPOOL   8192           /* pacotes retidos ao mesmo tempo */

enum { ST_EMPTY = 0, ST_HELD = 1, ST_DONE = 2 };

typedef struct {
    i64 fid;        /* id desembrulhado */
    i64 release;    /* horario de liberacao (us) */
    i64 maxres;     /* maior atraso de pacote em relacao ao grid */
    int state;
    int timed;      /* 1 se foi liberado pelo relogio do buffer */
    int late;       /* 1 se chegou pacote depois da liberacao */
    int finalized;
    int head, tail; /* lista de pacotes retidos (gerida pela camada de SO) */
    int held;
    unsigned long long bits[16]; /* indices ja recebidos (ate 1024) */
    int have, nd, decodable;
    i64 dec_res;    /* quando ficou montavel, em relacao ao grid */
    i64 t_first;    /* chegada do primeiro pacote */
    i64 shift;      /* deslocamento aplicado a cada pacote (us) */
    int sched;      /* 1 = shift definido; pacotes saem em t_chegada + shift */
} Frame;

typedef struct {
    /* config */
    i64 margin;        /* folga somada ao percentil (us) */
    i64 fixed_delay;   /* >=0 usa atraso fixo; <0 adaptativo */
    int measure_only;  /* 1 = nunca retem, so mede */
    int pct;           /* percentil de chegada coberto (ex. 98) */

    /* estado */
    Frame fr[NSLOT];
    i64 U; int haveU;
    i64 last_t;
    /* estimador */
    i64 ef[EST_N], et[EST_N]; int ecnt, epos, since_fit;
    int valid; i64 fref, tref; double xm, ym, P;
    /* atrasos */
    i64 res[RES_N]; int rcnt, rpos, since_d;
    i64 D;
    int warm;
    /* pendentes */
    i64 pend[MAXPEND]; int npend;
    /* pool de pacotes retidos (dados ficam na camada de SO, mesmo indice) */
    int pnext[NPOOL]; i64 pt[NPOOL]; int pfree;
    /* estatisticas (acumuladas, zeradas por quem le) */
    long st_frames, st_held, st_late, st_pass, st_resets;
    i64 st_jit_sum; long st_jit_n; i64 st_jit_max;
    i64 p_lo, p_hi; /* percentis 2 e 98 da chegada (ultima janela) */
} Core;

static i64 core_abs(i64 x) { return x < 0 ? -x : x; }

static void core_reset(Core *c) {
    for (int i = 0; i < NSLOT; i++) { c->fr[i].fid = -1; c->fr[i].state = ST_EMPTY; c->fr[i].held = 0; c->fr[i].head = c->fr[i].tail = -1; }
    c->haveU = 0; c->ecnt = c->epos = c->since_fit = 0; c->valid = 0;
    c->rcnt = c->rpos = c->since_d = 0; c->warm = 0; c->npend = 0;
    for (int i = 0; i < NPOOL - 1; i++) c->pnext[i] = i + 1; c->pnext[NPOOL - 1] = -1; c->pfree = 0;
    if (c->fixed_delay >= 0) c->D = c->fixed_delay; else c->D = 4000;
    c->st_resets++;
}

static void core_init(Core *c, i64 margin, i64 fixed_delay, int measure_only) {
    c->margin = margin; c->fixed_delay = fixed_delay; c->measure_only = measure_only; c->pct = 98;
    c->st_frames = c->st_held = c->st_late = c->st_pass = c->st_resets = 0;
    c->st_jit_sum = 0; c->st_jit_n = 0; c->st_jit_max = 0; c->last_t = 0; c->p_lo = c->p_hi = 0;
    core_reset(c); c->st_resets = 0;
}

static void core_fit(Core *c) {
    int n = c->ecnt; if (n < 120) return;
    /* referencia = ultimo ponto inserido */
    int li = (c->epos + EST_N - 1) % EST_N;
    i64 fref = c->ef[li], tref = c->et[li];
    double sx = 0, sy = 0;
    for (int i = 0; i < n; i++) { sx += (double)(c->ef[i] - fref); sy += (double)(c->et[i] - tref); }
    double xm = sx / n, ym = sy / n, sxx = 0, sxy = 0;
    for (int i = 0; i < n; i++) { double dx = (double)(c->ef[i] - fref) - xm, dy = (double)(c->et[i] - tref) - ym; sxx += dx * dx; sxy += dx * dy; }
    if (sxx <= 0) return;
    double P = sxy / sxx;
    if (P < 2500.0 || P > 40000.0) { c->valid = 0; return; }
    c->fref = fref; c->tref = tref; c->xm = xm; c->ym = ym; c->P = P; c->valid = 1;
}

static i64 core_expected(Core *c, i64 f) {
    double x = (double)(f - c->fref);
    return c->tref + (i64)(c->ym + c->P * (x - c->xm));
}

/* quickselect do k-esimo menor */
static i64 core_kth(i64 *a, int n, int k) {
    int lo = 0, hi = n - 1;
    while (lo < hi) {
        i64 piv = a[(lo + hi) / 2]; int i = lo, j = hi;
        while (i <= j) { while (a[i] < piv) i++; while (a[j] > piv) j--; if (i <= j) { i64 t = a[i]; a[i] = a[j]; a[j] = t; i++; j--; } }
        if (k <= j) hi = j; else if (k >= i) lo = i; else return a[k];
    }
    return a[k];
}

static i64 g_tmp_res[RES_N];

static void core_update_D(Core *c) {
    if (c->rcnt < 240) return;
    int n = c->rcnt; for (int i = 0; i < n; i++) g_tmp_res[i] = c->res[i];
    i64 p = core_kth(g_tmp_res, n, (n * c->pct) / 100);
    c->p_hi = p; c->p_lo = core_kth(g_tmp_res, n, (n * 2) / 100);
    if (c->fixed_delay >= 0) { c->D = c->fixed_delay; return; }
    i64 target = p + c->margin;
    if (target < 300) target = 300;
    if (target > 12000) target = 12000;
    if (target > c->D) c->D = target;                 /* sobe na hora */
    else { i64 dn = c->D - target; if (dn > 100) dn = 100; c->D -= dn; } /* desce devagar */
}

static void core_finalize(Core *c, Frame *f) {
    if (f->finalized || f->fid < 0) return;
    f->finalized = 1;
    c->st_frames++;
    if (f->timed) c->st_held++;
    if (f->late) c->st_late++;
    if (c->valid && f->decodable && f->dec_res > -1000000000LL) {
        c->res[c->rpos] = f->dec_res; c->rpos = (c->rpos + 1) % RES_N; if (c->rcnt < RES_N) c->rcnt++;
        i64 a = core_abs(f->dec_res); c->st_jit_sum += a; c->st_jit_n++; if (a > c->st_jit_max) c->st_jit_max = a;
        if (++c->since_d >= 60) { c->since_d = 0; core_update_D(c); }
    }
}

static void core_pend_remove(Core *c, i64 fid) {
    for (int i = 0; i < c->npend; i++) if (c->pend[i] == fid) { c->pend[i] = c->pend[--c->npend]; return; }
}

/* Chamado para cada pacote de video. Retorna indice do slot se o pacote deve
 * ser RETIDO (a camada de SO o anexa a lista do frame), ou -1 para ENVIAR JA. */
static int core_packet(Core *c, i64 now, u16 fid16, int idx, int nd, int *need_flush_slot) {
    *need_flush_slot = -1;
    int need_reset = 0; i64 fu = 0; short d = 0;
    if (c->haveU && now - c->last_t > 1000000) need_reset = 1;
    if (c->haveU) { d = (short)(u16)(fid16 - (u16)(c->U & 0xffff)); if (d > 2000 || d < -2000) need_reset = 1; }
    if (need_reset) {
        /* antes de zerar, a camada de SO precisa descarregar o que esta retido */
        if (c->npend > 0) { *need_flush_slot = (int)(c->pend[0] & (NSLOT - 1)); return -1; }
        core_reset(c);
    }
    c->last_t = now;
    if (!c->haveU) { c->U = fid16; c->haveU = 1; fu = fid16; }
    else {
        d = (short)(u16)(fid16 - (u16)(c->U & 0xffff));
        fu = c->U + d;
        if (d > 0) c->U = fu;
    }
    int s = (int)(fu & (NSLOT - 1));
    Frame *f = &c->fr[s];
    if (f->fid != fu) {
        if (f->fid >= 0 && f->state == ST_HELD) {
            /* slot reciclado com pacotes retidos: pedir descarga imediata */
            *need_flush_slot = s;
            return -1;
        }
        if (f->fid >= 0) core_finalize(c, f);
        if (fu < c->U - 64) { c->st_pass++; return -1; } /* muito velho */
        f->fid = fu; f->state = ST_EMPTY; f->timed = 0; f->late = 0; f->finalized = 0;
        f->maxres = -2000000000LL; f->held = 0; f->head = f->tail = -1; f->release = 0;
        for (int k = 0; k < 16; k++) f->bits[k] = 0;
        f->have = 0; f->nd = nd; f->decodable = 0; f->dec_res = -2000000000LL;
        f->t_first = now; f->shift = 0; f->sched = 0;
        /* estimador usa o primeiro pacote de cada frame */
        c->ef[c->epos] = fu; c->et[c->epos] = now; c->epos = (c->epos + 1) % EST_N; if (c->ecnt < EST_N) c->ecnt++;
        if (++c->since_fit >= 30) { c->since_fit = 0; core_fit(c); }
        c->warm++;
        /* finaliza frames antigos */
        Frame *o = &c->fr[(int)((fu - 6) & (NSLOT - 1))];
        if (o->fid == fu - 6 && o->state != ST_HELD) core_finalize(c, o);
    }
    {
        i64 r = c->valid ? now - core_expected(c, fu) : 0;
        if (c->valid && r > f->maxres) f->maxres = r;
        if (idx >= 0 && idx < 1024) {
            unsigned long long m = 1ULL << (idx & 63);
            if (!(f->bits[idx >> 6] & m)) { f->bits[idx >> 6] |= m; f->have++; }
        }
        if (!f->decodable && f->nd > 0 && f->have >= f->nd) {
            f->decodable = 1; if (c->valid) f->dec_res = r;
            /* frame retido ficou montavel: desloca todos os pacotes por igual,
             * mantendo o espacamento original, para que fique pronto no horario R */
            if (f->state == ST_HELD && !f->sched) { i64 sh = f->release - now; f->shift = sh > 0 ? sh : 0; f->sched = 1; if (sh <= 0) f->late = 1; }
        }
    }
    if (f->state == ST_DONE) { c->st_pass++; return -1; }
    if (f->state == ST_HELD) return s;              /* frame ja retido: junta */
    if (c->measure_only || !c->valid || c->warm < 240 || c->npend >= MAXPEND) { f->state = ST_DONE; c->st_pass++; return -1; }
    i64 R = core_expected(c, fu) + c->D;
    if (now >= R - 50) { f->state = ST_DONE; c->st_pass++; return -1; }
    f->state = ST_HELD; f->release = R; f->timed = 1;
    c->pend[c->npend++] = fu;
    return s;
}

/* proximo frame a liberar: retorna slot ou -1; *when = horario */
static int core_next(Core *c, i64 *when) {
    int best = -1; i64 bt = 0, bf = 0;
    for (int i = 0; i < c->npend; i++) {
        int s = (int)(c->pend[i] & (NSLOT - 1)); Frame *f = &c->fr[s];
        if (best < 0 || f->release < bt || (f->release == bt && f->fid < bf)) { best = s; bt = f->release; bf = f->fid; }
    }
    *when = bt; return best;
}

/* frame retido chegou ao horario R sem ficar montavel: solta o que tem,
 * mantendo o espacamento original a partir de agora */
static void core_sched_late(Core *c, int s, i64 now) {
    Frame *f = &c->fr[s]; (void)c;
    if (f->sched) return;
    f->shift = now - f->t_first; if (f->shift < 0) f->shift = 0; f->sched = 1; f->late = 1;
}

/* marca o slot como liberado (a camada de SO envia a lista de pacotes) */
static void core_released(Core *c, int s) {
    Frame *f = &c->fr[s];
    core_pend_remove(c, f->fid);
    f->state = ST_DONE; f->held = 0; f->head = f->tail = -1;
}

#endif

/* ---------- fila de pacotes retidos ---------- */
#ifndef PACER_CORE_SCHED
#define PACER_CORE_SCHED
/* guarda um pacote (chegada t) no frame do slot s; retorna indice ou -1 se cheio */
static int core_hold(Core *c, int s, i64 t) {
    int i = c->pfree; if (i < 0) return -1;
    c->pfree = c->pnext[i]; c->pnext[i] = -1; c->pt[i] = t;
    Frame *f = &c->fr[s];
    if (f->tail >= 0) c->pnext[f->tail] = i; else f->head = i;
    f->tail = i; f->held++;
    return i;
}
static void core_free(Core *c, int i) { c->pnext[i] = c->pfree; c->pfree = i; }

/* retira todos os pacotes de um slot (para descarga imediata) */
static int core_drain_slot(Core *c, int s, int *out, int max) {
    Frame *f = &c->fr[s]; int n = 0, i = f->head;
    while (i >= 0 && n < max) { int nx = c->pnext[i]; out[n++] = i; i = nx; }
    f->head = i; if (i < 0) { f->tail = -1; core_released(c, s); }
    return n;
}

/* envia o que ja venceu. Preenche out[] com indices de pacotes, na ordem.
 * *wake = proximo horario em que algo vence. Chamar com o lock. */
static int core_step(Core *c, i64 now, int *out, int max, i64 *wake) {
    int n = 0; i64 w = now + 2000;
    i64 order[MAXPEND]; int no = c->npend;
    for (int i = 0; i < no; i++) order[i] = c->pend[i];
    for (int i = 1; i < no; i++) { i64 v = order[i]; int j = i - 1; while (j >= 0 && order[j] > v) { order[j + 1] = order[j]; j--; } order[j + 1] = v; }
    int compressed = 0;
    for (int k = 0; k < no; k++) {
        int s = (int)(order[k] & (NSLOT - 1)); Frame *f = &c->fr[s];
        if (f->fid != order[k] || f->state != ST_HELD) continue;
        if (!f->sched) {
            if (now >= f->release) core_sched_late(c, s, now);
            else { if (f->release < w) w = f->release; break; }
        }
        while (f->head >= 0 && n < max) {
            i64 due = c->pt[f->head] + f->shift;
            if (due > now) { if (due < w) w = due; break; }
            if (due < now - 300) { if (++compressed > 4) { if (now + 40 < w) w = now + 40; break; } }
            int i = f->head; f->head = c->pnext[i]; if (f->head < 0) f->tail = -1; f->held--;
            out[n++] = i;
        }
        if (f->head < 0) core_released(c, s);
        else break; /* preserva a ordem entre frames */
        if (compressed > 4 || n >= max) break;
    }
    *wake = w; return n;
}
#endif
