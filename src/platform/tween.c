/* 60 fps for everything the game draws.
 *
 * The game's logic runs 20 times a second and each tick is drawn three times. The decomp base
 * interpolates the camera, the characters' positions and their bones; everything else (effects,
 * particles, battle texts, bars, evolution scenes) is drawn as the tick left it, so it moved at 20 fps.
 *
 * Here the same is done with the finished primitives. Each tick is first drawn once without showing
 * it ("capture"), in its final state. The primitives of each object are matched to the ones that
 * object drew in the previous tick, and in each frame shown they are placed between the two, by the
 * fraction of the tick. The game's own state is never touched.
 *
 * renderObjects (patch 0038) calls dw_tween_begin/end around each object's render; everything the
 * object put in the packet area in between belongs to it. */
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "../gte/gte.h"

enum { OFF, CAPTURE, SHOW };
#define MAXV 4
#define SKIP 40.0f          /* cost, in pixels, of leaving a primitive without a pair: one that would
                               move more than about twice this in a tick is taken as another one */
#define BAND 48             /* how far apart in the list a pair may be */
#define MAX_OBJ 160

typedef struct {
    uint8_t code, nv, is_rect, xy[MAXV], uv[MAXV];     /* word positions inside the command (0 = none) */
    uint8_t col[MAXV], ncol, wh;
    uint32_t *w;                                       /* the command in the packet area (only valid in its own pass) */
    float x[MAXV], y[MAXV];
    uint32_t c[MAXV], t[MAXV], size;
} Prim;

typedef struct { int id, inst, nth, first, n, cut; } Obj;
typedef struct { Prim *p; int n, cap; Obj o[MAX_OBJ]; int no; } Frame;

int dw_tween_on;                    /* the current tick uses the capture pass */
static int mode;
static float alpha;                 /* 0..1: fraction of the tick of the frame being drawn */
static Frame fr[2], work;
static int cur;                     /* fr[cur] = this tick, fr[cur ^ 1] = the previous one */
static int prev_ok;
static int *pair_prev;              /* for each primitive of this tick, its pair in the previous one (-1 = none) */
static int pair_cap;
static uint32_t *obj_start;
static int obj_id, obj_inst, obj_cut;
static struct { int id, inst; } seen[MAX_OBJ];     /* objects already drawn in this frame */
static int nseen;

/* the capture pass of a tick; keep = 0: a cut, the previous tick does not count */
void dw_tween_capture(int keep)
{
    cur ^= 1;
    fr[cur].n = fr[cur].no = 0;
    prev_ok = keep;
    mode = CAPTURE;
}

static float cost(const Prim *a, const Prim *b);
static void match(const Prim *a, int na, const Prim *b, int nb, int *out);

static const Obj *find(const Frame *f, const Obj *k)
{
    int i;
    for (i = 0; i < f->no; i++)
        if (f->o[i].id == k->id && f->o[i].inst == k->inst && f->o[i].nth == k->nth) return &f->o[i];
    return NULL;
}

/* a frame that is shown, at fraction a (0..1) of the tick */
void dw_tween_show(float a)
{
    if (mode == CAPTURE) {      /* pairs of the whole tick, once */
        Frame *c = &fr[cur], *p = &fr[cur ^ 1];
        int i, k;
        if (c->n > pair_cap) { pair_cap = c->n * 2; pair_prev = (int *)realloc(pair_prev, sizeof(int) * (size_t)pair_cap); }
        for (i = 0; i < c->no; i++) {
            const Obj *o = &c->o[i], *q = prev_ok && !o->cut ? find(p, o) : NULL;
            if (q) {
                match(c->p + o->first, o->n, p->p + q->first, q->n, pair_prev + o->first);
                for (k = 0; k < o->n; k++) if (pair_prev[o->first + k] >= 0) pair_prev[o->first + k] += q->first;
            } else for (k = 0; k < o->n; k++) pair_prev[o->first + k] = -1;
        }
    }
    alpha = a;
    nseen = 0;
    mode = a >= 0.999f ? OFF : SHOW;
}
void dw_tween_off(void) { mode = OFF; }
/* the mode was not used in this tick: the next one has nothing to start from */
void dw_tween_reset(void) { mode = OFF; fr[0].n = fr[0].no = fr[1].n = fr[1].no = 0; }

/* ---- reading the primitives ---- */
extern int dw_gp0_words(const uint32_t *w, int n);

static int decode(uint32_t *w, int n, Prim *p)
{
    uint32_t cmd = w[0] >> 24;
    int k, i = 1;
    memset(p, 0, sizeof *p);
    p->w = w; p->code = (uint8_t)cmd;
    if (cmd >= 0x20 && cmd < 0x40) {
        int tex = (cmd >> 2) & 1, gour = (cmd >> 4) & 1;
        p->nv = cmd & 8 ? 4 : 3;
        p->ncol = gour ? p->nv : 1;
        for (k = 0; k < p->nv; k++) {
            if (k && gour) p->col[k] = (uint8_t)i++;
            p->xy[k] = (uint8_t)i++;
            if (tex) p->uv[k] = (uint8_t)i++;
        }
    } else if (cmd >= 0x40 && cmd < 0x60 && !(cmd & 8)) {
        int gour = (cmd >> 4) & 1;
        p->nv = 2; p->ncol = gour ? 2 : 1;
        p->xy[0] = (uint8_t)i++;
        if (gour) p->col[1] = (uint8_t)i++;
        p->xy[1] = (uint8_t)i++;
    } else if (cmd >= 0x60 && cmd < 0x80) {
        p->nv = 1; p->ncol = 1; p->is_rect = 1;
        p->xy[0] = (uint8_t)i++;
        if (cmd & 4) p->uv[0] = (uint8_t)i++;
        if (!((cmd >> 3) & 3)) p->wh = (uint8_t)i++;
    } else return 0;
    if (i > n) return 0;
    for (k = 0; k < p->nv; k++) {
        uint32_t v = w[p->xy[k]], id;
        float z;
        if (!dw_pgxp_enabled || !dw_pgxp_lookup_id(&w[p->xy[k]], v, &p->x[k], &p->y[k], &z, &id)) {
            p->x[k] = (float)((int32_t)(v << 21) >> 21); p->y[k] = (float)((int32_t)((v >> 16) << 21) >> 21);
        }
        if (p->uv[k]) p->t[k] = w[p->uv[k]];
    }
    for (k = 0; k < p->ncol; k++) p->c[k] = w[p->col[k]];
    if (p->wh) p->size = w[p->wh];
    return 1;
}

static void read_object(Frame *f, uint32_t *a, uint32_t *b)
{
    while (a < b) {
        int len = (int)(a[0] >> 24), i = 1;
        if (a + 1 + len > b || len > 96) break;
        while (i <= len) {
            int k = dw_gp0_words(a + i, len + 1 - i);
            if (f->n == f->cap) { f->cap = f->cap ? f->cap * 2 : 2048; f->p = (Prim *)realloc(f->p, sizeof(Prim) * (size_t)f->cap); }
            if (decode(a + i, k, &f->p[f->n])) f->n++;
            i += k > 0 ? k : 1;
        }
        /* a DR_LOAD always takes 17 words, however short its picture is: what is left over holds the packets of an earlier frame */
        a += len >= 3 && a[1] >> 24 == 0xA0 && len < 16 ? 17 : 1 + len;
    }
}

/* ---- pairs ---- */
static float cost(const Prim *a, const Prim *b)
{
    float s = 0;
    int k;
    if (a->code != b->code) return 1e9f;
    for (k = 0; k < a->nv; k++) {
        s += fabsf(a->x[k] - b->x[k]) + fabsf(a->y[k] - b->y[k]);
        if (a->uv[k] && (a->t[k] & 0xFFFF) != (b->t[k] & 0xFFFF)) s += 8;      /* another piece of the texture */
    }
    return s / a->nv;
}

/* best pairs that keep the order of both lists: an object draws its pieces always in the same order,
   but pieces come and go */
static void match(const Prim *a, int na, const Prim *b, int nb, int *out)
{
    static float *d;
    static uint8_t *from;
    static size_t cap;
    int band = abs(na - nb) + BAND, w = 2 * band + 1, i, j;
    size_t need = (size_t)(na + 1) * (size_t)w;
    for (i = 0; i < na; i++) out[i] = -1;
    if (!na || !nb) return;
    if (na == nb) {     /* the usual case: the same list */
        for (i = 0; i < na; i++) if (cost(&a[i], &b[i]) > SKIP / 2) break;
        if (i == na) { for (i = 0; i < na; i++) out[i] = i; return; }
    }
    if (need > 4000000) return;
    if (need > cap) { cap = need * 2; d = (float *)realloc(d, cap * sizeof *d); from = (uint8_t *)realloc(from, cap); }
#define AT(i, j) ((size_t)(i) * (size_t)w + (size_t)((j) - (i) + band))
#define IN(i, j) ((j) >= 0 && (j) <= nb && (j) - (i) >= -band && (j) - (i) <= band)
    for (i = 0; i <= na; i++)
        for (j = i - band < 0 ? 0 : i - band; j <= nb && j <= i + band; j++) {
            float best = i || j ? 1e30f : 0, v;
            uint8_t f = 0;
            if (i && IN(i - 1, j) && (v = d[AT(i - 1, j)] + SKIP) < best) { best = v; f = 1; }
            if (j && IN(i, j - 1) && (v = d[AT(i, j - 1)] + SKIP) < best) { best = v; f = 2; }
            if (i && j && IN(i - 1, j - 1) && (v = d[AT(i - 1, j - 1)] + cost(&a[i - 1], &b[j - 1])) <= best) { best = v; f = 3; }
            d[AT(i, j)] = best; from[AT(i, j)] = f;
        }
    for (i = na, j = nb; i > 0 || j > 0;) {
        uint8_t f = from[AT(i, j)];
        if (f == 3) { out[--i] = --j; }
        else if (f == 1) i--;
        else if (f == 2) j--;
        else break;
    }
#undef AT
#undef IN
}

/* ---- writing ---- */
static uint32_t mix_colour(uint32_t a, uint32_t b)
{
    uint32_t r = b & 0xFF000000u;
    int s;
    for (s = 0; s < 24; s += 8) {
        int u = (int)((a >> s) & 255), v = (int)((b >> s) & 255);
        r |= (uint32_t)lrintf((float)u + (float)(v - u) * alpha) << s;
    }
    return r;
}

static void put(Prim *o, const Prim *p, const Prim *c)       /* o: drawn now; p, c: previous and current tick */
{
    int k;
    for (k = 0; k < o->nv; k++) {
        float x = p->x[k] + (c->x[k] - p->x[k]) * alpha, y = p->y[k] + (c->y[k] - p->y[k]) * alpha;
        uint32_t *a = &o->w[o->xy[k]];
        int ix = (int)floorf(x), iy = (int)floorf(y);
        uint32_t v = ((uint32_t)ix & 0xFFFF) | ((uint32_t)iy << 16);
        if (x == o->x[k] && y == o->y[k]) continue;      /* did not move, or is already in between */
        dw_pgxp_move(a, *a, v, x, y);
        *a = v;
    }
    for (k = 0; k < o->ncol; k++)
        if (p->c[k] != c->c[k]) o->w[o->col[k]] = mix_colour(p->c[k], c->c[k]);
    if (o->wh && p->size != c->size) {
        int w0 = (int)(p->size & 0xFFFF), h0 = (int)(p->size >> 16), w1 = (int)(c->size & 0xFFFF), h1 = (int)(c->size >> 16);
        o->w[o->wh] = (uint32_t)lrintf((float)w0 + (float)(w1 - w0) * alpha) | (uint32_t)lrintf((float)h0 + (float)(h1 - h0) * alpha) << 16;
    }
}

/* ---- called around the render of each object ---- */
void dw_tween_begin(int id, int inst, void *packets) { obj_id = id; obj_inst = inst; obj_start = (uint32_t *)packets; obj_cut = 0; }
/* called by an object while it is drawn: it shows something else in this tick, so nothing moves from the previous one */
void dw_tween_cut(void) { obj_cut = 1; }

void dw_tween_end(void *packets)
{
    uint32_t *end = (uint32_t *)packets;
    Frame *f = mode == CAPTURE ? &fr[cur] : &work;
    Obj *o, key;
    int i;
    if (mode == OFF || end <= obj_start) return;
    if (mode == CAPTURE) {
        if (f->no == MAX_OBJ) return;
        key.id = obj_id; key.inst = obj_inst; key.nth = 0;
        for (i = 0; i < f->no; i++) if (f->o[i].id == key.id && f->o[i].inst == key.inst) key.nth++;
        o = &f->o[f->no++];
        *o = key;
        o->first = f->n; o->cut = obj_cut;
        read_object(f, obj_start, end);
        o->n = f->n - o->first;
        return;
    }
    {
        static int *to, tocap;
        const Frame *c = &fr[cur], *p = &fr[cur ^ 1];
        const Obj *q;
        key.id = obj_id; key.inst = obj_inst; key.nth = 0;
        for (i = 0; i < nseen; i++) if (seen[i].id == key.id && seen[i].inst == key.inst) key.nth++;
        if (nseen < MAX_OBJ) { seen[nseen].id = key.id; seen[nseen].inst = key.inst; nseen++; }
        q = find(c, &key);
        if (!q) return;
        work.n = 0;
        read_object(&work, obj_start, end);
        if (work.n > tocap) { tocap = work.n * 2; to = (int *)realloc(to, sizeof(int) * (size_t)tocap); }
        /* the same tick drawn again: the lists only differ in what the interpolated camera hides or shows */
        if (work.n == q->n) {
            for (i = 0; i < work.n; i++) if (work.p[i].code != c->p[q->first + i].code) break;
            if (i == work.n) for (i = 0; i < work.n; i++) to[i] = i;
            else match(work.p, work.n, c->p + q->first, q->n, to);
        } else match(work.p, work.n, c->p + q->first, q->n, to);
        for (i = 0; i < work.n; i++) {
            int ci = to[i] < 0 ? -1 : q->first + to[i];
            if (ci >= 0 && pair_prev[ci] >= 0) put(&work.p[i], &p->p[pair_prev[ci]], &c->p[ci]);
        }
    }
}
