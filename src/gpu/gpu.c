#include <stdio.h>
#include "gpu.h"
#include "../gte/gte.h"
#include <math.h>

#include <stdlib.h>
#include <string.h>

Gpu dw_gpu;
long dw_pgxp_cnt[2];   /* debug: polygon vertices / with precise position */

typedef struct { int x, y, r, g, b, u, v; int hp; float fx, fy, fz; uint32_t id; } Vtx;  /* id: vertex coming from the GTE (3D world) */

static int s11(int v) { return (int)((uint32_t)v << 21) >> 21; }
static int imin(int a, int b) { return a < b ? a : b; }
static int imax(int a, int b) { return a > b ? a : b; }

void gpu_reset(Gpu *g)
{
    int hs = g->hs, wm = g->ws_m;
    uint16_t *hv = g->hv, *wsb = g->wsb;
    memset(g, 0, sizeof(*g));
    g->hs = hs; g->hv = hv; g->ws_m = wm; g->wsb = wsb;
    g->clip_x2 = GPU_VRAM_W - 1;
    g->clip_y2 = GPU_VRAM_H - 1;
    g->disp_w = 320;
    g->disp_h = 240;
    g->disp_enabled = 1;
}

/* ---------- VRAM ---------- */
static void h_from_native(Gpu *g, int x, int y, int w, int h);
float dw_hz_frac[4];   /* Horizon's interpolated camera fraction (patch 0007): background x,y, 3D world x,y */
/* debug environment variables: read once (getenv is slow on Windows) */
static const char *dbg_env(const char *name)
{
    static struct { const char *name, *val; } tab[24];
    static int n;
    int i;
    for (i = 0; i < n; i++) if (tab[i].name == name || !strcmp(tab[i].name, name)) return tab[i].val;
    if (n < 24) { tab[n].name = name; tab[n].val = getenv(name); return tab[n++].val; }
    return getenv(name);
}
static int h_vram_copy;   /* ver hvp */
/* drawing on the graphics card (gpu_gl.inc) */
extern int ggl_on;
static void ggl_from_native(Gpu *g, int x, int y, int w, int h);
static void ggl_move(Gpu *g, int sx, int sy, int dx, int dy, int w, int h);
static void ggl_fill_margins(Gpu *g, int y, int h, uint16_t c);
static void ggl_dirty(int x, int y, int w, int h);
static int ggl_read_display(const Gpu *g, uint32_t *out, int max_w, int max_h, int *w, int *h);
static void ggl_setup(int S, int M);
static void ggl_drop(void);
int ggl_is_ready(void);
static inline uint16_t *hvp(const Gpu *g, int X, int Y);
#define HV(g, X, Y) (*hvp((g), (X), (Y)))
#define WS_X0 0      /* game screen area in the VRAM (two stacked 320x240 buffers) */
#define WS_W 320
#define WS_H 480
static uint16_t *hv_run(const Gpu *g, int X, int Y, int n);

/* optional hook after a texture upload (translated label images, label_patch.c) */
void (*gpu_load_hook)(uint16_t (*vram)[GPU_VRAM_W], int x, int y, int w, int h);

void gpu_load_image(Gpu *g, int x, int y, int w, int h, const uint16_t *src)
{
    int i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            g->vram[(y + j) & (GPU_VRAM_H - 1)][(x + i) & (GPU_VRAM_W - 1)] = src[j * w + i];
    if (gpu_load_hook && x >= 0 && y >= 0 && x + w <= GPU_VRAM_W && y + h <= GPU_VRAM_H) gpu_load_hook(g->vram, x, y, w, h);
    if (g->hv) h_from_native(g, x, y, w, h);
}

void gpu_store_image(Gpu *g, int x, int y, int w, int h, uint16_t *dst)
{
    int i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            dst[j * w + i] = g->vram[(y + j) & (GPU_VRAM_H - 1)][(x + i) & (GPU_VRAM_W - 1)];
}

void gpu_move_image(Gpu *g, int sx, int sy, int dx, int dy, int w, int h)
{
    uint16_t *tmp;
    if (w <= 0 || h <= 0) return;
    tmp = (uint16_t *)malloc((size_t)w * h * 2);
    if (!tmp) return;
    {   /* copies in the original VRAM and, preserving the detail, in the high-resolution one */
        int i, j;
        for (j = 0; j < h; j++)
            for (i = 0; i < w; i++)
                tmp[j * w + i] = g->vram[(sy + j) & (GPU_VRAM_H - 1)][(sx + i) & (GPU_VRAM_W - 1)];
        for (j = 0; j < h; j++)
            for (i = 0; i < w; i++)
                g->vram[(dy + j) & (GPU_VRAM_H - 1)][(dx + i) & (GPU_VRAM_W - 1)] = tmp[j * w + i];
    }
    free(tmp);
    if (g->hv) {
        int S = g->hs, HW = GPU_VRAM_W * S, HH = GPU_VRAM_H * S, i, j;
        gpu_hflush(g);
        if (ggl_on) { ggl_move(g, sx, sy, dx, dy, w, h); return; }
        uint16_t *t2 = (uint16_t *)malloc((size_t)w * h * S * S * 2);
        if (!t2) { h_from_native(g, dx, dy, w, h); return; }
        h_vram_copy = 1;
        for (j = 0; j < h * S; j++)
            for (i = 0; i < w * S; i++)
                t2[j * w * S + i] = HV(g, sx * S + i, sy * S + j);
        for (j = 0; j < h * S; j++)
            for (i = 0; i < w * S; i++)
                HV(g, dx * S + i, dy * S + j) = t2[j * w * S + i];
        h_vram_copy = 0;
        free(t2);
    }
}

/* ---- widescreen: interface pinned to the edges (clock, bars, battle HUD) ----
   The game code marks (patch 0011) the stretch of the packet area where it builds those
   primitives; when drawing the list, whatever falls in that stretch moves by the margin to the side. */
static struct { const uint8_t *a, *b; int side; int rx0, ry0, rx1, ry1; } hud_r[256];
static int hud_n, hud_sp;
static struct { const uint8_t *a; int side; int rx0, ry0, rx1, ry1; } hud_st[8];
int dw_hud_rx0, dw_hud_ry0, dw_hud_rx1, dw_hud_ry1;   /* mode 3: rectangle without mask */
int dw_hud_cur;   /* side (-1/+1) of the primitive being drawn, 0 = none; 2 = world; 3 = no mask test; 4 = may use the margins, but is never stretched to fill them */
extern unsigned char *GsGetWorkBase(void);
void dw_hud_begin(int side)
{
    const uint8_t *now = GsGetWorkBase();
    int i;
    /* the packet area restarted (new frame, or a frame drawn and discarded by the
       battle's x2 speed): the old stretches no longer apply */
    for (i = 0; i < hud_n; i++)
        if (now < hud_r[i].b) { hud_n = 0; break; }
    if (hud_sp < 8) { hud_st[hud_sp].a = GsGetWorkBase(); hud_st[hud_sp].side = side; hud_st[hud_sp].rx0 = hud_st[hud_sp].ry0 = -4096; hud_st[hud_sp].rx1 = hud_st[hud_sp].ry1 = 4096; }
    hud_sp++;
}
/* mode 3 with rectangle (primitive coordinates, before the draw offset): inside
   it the model ignores the scenery mask (like the 2D figure it replaces); outside, the
   mask applies and the foreground scenery (sofa arm) covers the model */
void dw_hud_begin_rect(int x, int y, int w, int h)
{
    dw_hud_begin(3);
    if (hud_sp - 1 < 8) { hud_st[hud_sp - 1].rx0 = x; hud_st[hud_sp - 1].ry0 = y; hud_st[hud_sp - 1].rx1 = x + w - 1; hud_st[hud_sp - 1].ry1 = y + h - 1; }
}
void dw_hud_end(void)
{
    if (hud_sp <= 0) return;
    hud_sp--;
    if (hud_sp < 8 && hud_n < 256) {
        hud_r[hud_n].a = hud_st[hud_sp].a; hud_r[hud_n].b = GsGetWorkBase(); hud_r[hud_n].side = hud_st[hud_sp].side;
        hud_r[hud_n].rx0 = hud_st[hud_sp].rx0; hud_r[hud_n].ry0 = hud_st[hud_sp].ry0;
        hud_r[hud_n].rx1 = hud_st[hud_sp].rx1; hud_r[hud_n].ry1 = hud_st[hud_sp].ry1;
        if (hud_r[hud_n].b > hud_r[hud_n].a) hud_n++;
    }
}
/* called by DrawOTag for each packet; the inner stretches were recorded before */
void dw_hud_packet(const void *p)
{
    int i;
    dw_hud_cur = 0;
    for (i = 0; i < hud_n; i++)
        if ((const uint8_t *)p >= hud_r[i].a && (const uint8_t *)p < hud_r[i].b) {
            dw_hud_cur = hud_r[i].side;
            dw_hud_rx0 = hud_r[i].rx0; dw_hud_ry0 = hud_r[i].ry0; dw_hud_rx1 = hud_r[i].rx1; dw_hud_ry1 = hud_r[i].ry1;
            return;
        }
}
void dw_hud_frame_end(void) { hud_n = 0; dw_hud_cur = 0; }

/* ---- widescreen: map tiles of the margins (from the map.c patch) ---- */
typedef struct { const uint8_t *img; int black, x, y; } WsTile;
static WsTile ws_tiles[256];
static int ws_ntiles;
void dw_ws_dbg(int a, int b, int c) { if (dbg_env("DW_WS_STAT")) fprintf(stderr, "[ws] camera %d lim %d margem %d\n", a, b, c); }
void dw_ws_dbg2(int a, int b, int c, int d, int e, int f) { if (dbg_env("DW_WS_STAT")) fprintf(stderr, "[ws] t %d,%d at %d,%d window %d,%d\n", a, b, c, d, e, f); }
int dw_ws_margin_px(void) { extern Gpu dw_gpu; return dw_gpu.wsb ? dw_gpu.ws_m : 0; }
/* copy of the map tile file (readMapTFS, patch 0009): the original image stays
   in a general buffer that the battle, evolution etc. reuse */
static uint8_t *ws_tfs;
static const uint8_t *ws_tfs_base;
static size_t ws_tfs_len;
void dw_ws_tfs_copy(const void *buf)
{
    extern uint8_t *dw_psx_ram;
    const uint8_t *p = (const uint8_t *)buf, *end = dw_psx_ram + 0x200000;
    size_t n = (p >= dw_psx_ram && p < end) ? (size_t)(end - p) : 0;
    if (n > 0x200000) n = 0x200000;   /* big maps go past 1 MB of tiles */
    if (!ws_tfs) ws_tfs = (uint8_t *)malloc(0x200000);
    if (!ws_tfs || !n) { ws_tfs_len = 0; return; }
    memcpy(ws_tfs, p, n);
    ws_tfs_base = p; ws_tfs_len = n;
}
void dw_ws_tile(void *img, int black, int x, int y)
{
    if (img && ws_tfs_len) {   /* reads from the copy (the game memory may hold something else now) */
        const uint8_t *q = (const uint8_t *)img;
        if (q >= ws_tfs_base && q + 128 * 128 <= ws_tfs_base + ws_tfs_len) img = ws_tfs + (q - ws_tfs_base);
        else { static int warned; if (warned++ < 8) fprintf(stderr, "[ws] tile outside the map copy (%p, copy %p +%zu)\n", (const void *)q, (const void *)ws_tfs_base, ws_tfs_len); }
    }
    if (dbg_env("DW_WS_STAT")) fprintf(stderr, "[ws] ladrilho %d,%d preto=%d\n", x, y, black);
    if (ws_ntiles < 256) { ws_tiles[ws_ntiles].img = (const uint8_t *)img; ws_tiles[ws_ntiles].black = black || !img; ws_tiles[ws_ntiles].x = x; ws_tiles[ws_ntiles].y = y; ws_ntiles++; }
}
static void ws_emit_tiles(Gpu *g);

void gpu_fill_rect(Gpu *g, int x, int y, int w, int h, uint8_t r, uint8_t gr, uint8_t b)
{
    uint16_t c = gpu_rgb15(r, gr, b);
    int i, j;
    if (dbg_env("DW_FILLDUMP")) fprintf(stderr, "[fill] %d,%d %dx%d cor %04x\n", x, y, w, h, c);
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            g->vram[(y + j) & (GPU_VRAM_H - 1)][(x + i) & (GPU_VRAM_W - 1)] = c;
    if (g->hv) {
        h_from_native(g, x, y, w, h);
        if (g->wsb && x <= WS_X0 && x + w >= WS_X0 + WS_W && y >= 0 && y + h <= WS_H) {
            /* full-screen clear: also clears the widescreen margins */
            int S = g->hs, M = g->ws_m, X, Y;
            if (ggl_on) ggl_fill_margins(g, y, h, c);
            else
            for (Y = y * S; Y < (y + h) * S; Y++) {
                for (X = (WS_X0 - M) * S; X < WS_X0 * S; X++) HV(g, X, Y) = c;
                for (X = (WS_X0 + WS_W) * S; X < (WS_X0 + WS_W + M) * S; X++) HV(g, X, Y) = c;
            }
        }
        /* the clear is the first command of the frame (it sits in the ordering table, after
           renderMap): the margin tiles come right after it */
        if (g->wsb && ws_ntiles && x <= WS_X0 && x + w >= WS_X0 + WS_W && y >= 0 && y + h <= WS_H) ws_emit_tiles(g);
    }
}

/* ---------- texturas e pixels ---------- */
static int fetch_tex(const Gpu *g, int u, int v, int clutx, int cluty)
{
    uint16_t word;
    int idx;

    u &= 0xFF;
    v &= 0xFF;
    u = (u & ~(g->tw_mask_x * 8)) | ((g->tw_off_x & g->tw_mask_x) * 8);
    v = (v & ~(g->tw_mask_y * 8)) | ((g->tw_off_y & g->tw_mask_y) * 8);
    if (g->tp_depth == 0) {
        word = g->vram[(g->tp_y + v) & 511][(g->tp_x + u / 4) & 1023];
        idx = (word >> ((u & 3) * 4)) & 0xF;
        return g->vram[cluty & 511][(clutx + idx) & 1023];
    }
    if (g->tp_depth == 1) {
        word = g->vram[(g->tp_y + v) & 511][(g->tp_x + u / 2) & 1023];
        idx = (word >> ((u & 1) * 8)) & 0xFF;
        return g->vram[cluty & 511][(clutx + idx) & 1023];
    }
    return g->vram[(g->tp_y + v) & 511][(g->tp_x + u) & 1023];
}

static int blend(int mode, int b, int f)
{
    int r;
    switch (mode) {
    case 0: return (b + f) >> 1;
    case 1: r = b + f; return r > 31 ? 31 : r;
    case 2: r = b - f; return r < 0 ? 0 : r;
    default: r = b + (f >> 2); return r > 31 ? 31 : r;
    }
}

/* Writes a pixel already coloured (r,g,b 0..255) and, if textured, the 16-bit texel (never 0). */
static void put(Gpu *g, int x, int y, int r, int gr, int b, int istex, int texel, int semi, int raw)
{
    uint16_t back;
    int cr, cg, cb, stp = 0, doblend = semi;

    if (x < g->clip_x1 || x > g->clip_x2 || y < g->clip_y1 || y > g->clip_y2) return;
    back = g->vram[y & 511][x & 1023];
    if (g->check_mask && (back & 0x8000)) return;

    if (istex) {
        cr = texel & 31; cg = (texel >> 5) & 31; cb = (texel >> 10) & 31;
        stp = (texel >> 15) & 1;
        if (!raw) {
            cr = imin(31, (cr * r) >> 7);
            cg = imin(31, (cg * gr) >> 7);
            cb = imin(31, (cb * b) >> 7);
        }
        doblend = semi && stp;
    } else {
        cr = r >> 3; cg = gr >> 3; cb = b >> 3;
    }
    if (doblend) {
        cr = blend(g->tp_abr, back & 31, cr);
        cg = blend(g->tp_abr, (back >> 5) & 31, cg);
        cb = blend(g->tp_abr, (back >> 10) & 31, cb);
    }
    g->vram[y & 511][x & 1023] = (uint16_t)(cr | (cg << 5) | (cb << 10) | (((stp | g->set_mask) & 1) << 15));
}

/* ---------- triangulos ---------- */
static int64_t edge(int x0, int y0, int x1, int y1, int px, int py)
{
    return (int64_t)(x1 - x0) * (py - y0) - (int64_t)(y1 - y0) * (px - x0);
}

/* edge (p0->p1) is "top or left" for a triangle of positive area */
static int top_left(int x0, int y0, int x1, int y1)
{
    int dx = x1 - x0, dy = y1 - y0;
    return dy < 0 || (dy == 0 && dx > 0);
}

static void tri(Gpu *g, Vtx a, Vtx b, Vtx c, int tex, int semi, int raw, int clutx, int cluty)
{
    int64_t area;
    int minx, maxx, miny, maxy, x, y;
    int tl0, tl1, tl2;

    if (abs(a.x - b.x) > 1023 || abs(b.x - c.x) > 1023 || abs(a.x - c.x) > 1023) return;
    if (abs(a.y - b.y) > 511 || abs(b.y - c.y) > 511 || abs(a.y - c.y) > 511) return;
    area = edge(a.x, a.y, b.x, b.y, c.x, c.y);
    if (area == 0) return;
    if (area < 0) { Vtx t = b; b = c; c = t; area = -area; }

    minx = imax(imin(a.x, imin(b.x, c.x)), g->clip_x1);
    maxx = imin(imax(a.x, imax(b.x, c.x)), g->clip_x2);
    miny = imax(imin(a.y, imin(b.y, c.y)), g->clip_y1);
    maxy = imin(imax(a.y, imax(b.y, c.y)), g->clip_y2);
    tl0 = top_left(b.x, b.y, c.x, c.y);   /* aresta oposta a "a" */
    tl1 = top_left(c.x, c.y, a.x, a.y);   /* oposta a "b" */
    tl2 = top_left(a.x, a.y, b.x, b.y);   /* oposta a "c" */

    for (y = miny; y <= maxy; y++) {
        for (x = minx; x <= maxx; x++) {
            int64_t w0 = edge(b.x, b.y, c.x, c.y, x, y);
            int64_t w1 = edge(c.x, c.y, a.x, a.y, x, y);
            int64_t w2 = edge(a.x, a.y, b.x, b.y, x, y);
            int r, gr, bl, u = 0, v = 0, texel = 0;
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            if ((w0 == 0 && !tl0) || (w1 == 0 && !tl1) || (w2 == 0 && !tl2)) continue;
            r  = (int)((w0 * a.r + w1 * b.r + w2 * c.r) / area);
            gr = (int)((w0 * a.g + w1 * b.g + w2 * c.g) / area);
            bl = (int)((w0 * a.b + w1 * b.b + w2 * c.b) / area);
            if (tex) {
                u = (int)((w0 * a.u + w1 * b.u + w2 * c.u) / area);
                v = (int)((w0 * a.v + w1 * b.v + w2 * c.v) / area);
                texel = fetch_tex(g, u, v, clutx, cluty);
                if (texel == 0) continue; /* fully transparent */
            }
            put(g, x, y, r, gr, bl, tex, texel, semi, raw);
        }
    }
}

static void line(Gpu *g, Vtx a, Vtx b, int semi)
{
    int dx = b.x - a.x, dy = b.y - a.y;
    int n = imax(abs(dx), abs(dy)), i;
    if (abs(dx) > 1023 || abs(dy) > 511) return;
    for (i = 0; i <= n; i++) {
        int x = n ? a.x + (dx * i + (dx >= 0 ? n / 2 : -n / 2)) / n : a.x;
        int y = n ? a.y + (dy * i + (dy >= 0 ? n / 2 : -n / 2)) / n : a.y;
        int r = n ? a.r + (b.r - a.r) * i / n : a.r;
        int gr = n ? a.g + (b.g - a.g) * i / n : a.g;
        int bl = n ? a.b + (b.b - a.b) * i / n : a.b;
        put(g, x, y, r, gr, bl, 0, 0, semi, 0);
    }
}

/* ================= higher internal resolution =================
   Each pixel of the original VRAM becomes an hs x hs block in g->hv. The vertices are multiplied
   by hs and the samples sit at the corners of the subpixels: subpixel (x*hs, y*hs) coincides with
   original pixel (x, y). Colours and texture coordinates are interpolated per subpixel
   (incremental planes); textures always come from the original VRAM.
   The high-resolution commands go into a queue (with the GPU state at the time) and are
   run in batch by several threads, each on a band of rows: since each band
   runs all the commands in order, the result is identical to the sequential one. The batch is
   run before any VRAM transfer and before showing the image. */
#include <pthread.h>

typedef struct {
    int clip_x1, clip_y1, clip_x2, clip_y2;
    int tp_x, tp_y, tp_abr, tp_depth;
    int tw_mask_x, tw_mask_y, tw_off_x, tw_off_y;
    int set_mask, check_mask;
} HState;
typedef struct { double c, dx, dy, lo, hi, e[3]; int thin; } HPlane;   /* depth over the picture: c + dx*X + dy*Y, within lo..hi; e: see HZ_EDGE */
typedef struct { const Gpu *g; HState st; int y0, y1; int zm; uint32_t zep; HPlane zp; } HCtx;

/* ---- depth of the 3D models ----
   The PS1 has no depth buffer: the game sorts whole polygons by their average distance, so
   pieces of a model that touch or cross come out in the wrong order. The original resolution
   hides most of it; the higher ones do not. With precise geometry, the polygons of models are
   also compared pixel by pixel. Everything else keeps the order of the list and erases the
   depth under it, so scenery, effects and windows cover the models as before.
   Depth is HZ_NEAR / distance (bigger = closer), linear on the screen. On the CPU each value
   carries the number of the ordering table in its top 8 bits, which saves clearing it. */
#define HZ_NEAR 128.0
#define HZ_RANK 0.02   /* a polygon counts as this much closer than the one drawn before it: ties keep the original order */
#define HZ_THIN 0.999  /* polygons seen almost from the side: just behind their farthest vertex */
#define HZ_EDGE 0.991  /* the border that closes gaps (0.75 subpixel around the polygon) counts as a little farther
                          than the edge it comes from: it fills holes but never covers a real surface */
enum { HZ_OFF, HZ_SOLID, HZ_TEST };   /* not a model / tests and writes / only tests (semi-transparent) */
static uint32_t *hz_main, *hz_wide;
static uint32_t hz_epoch = 1;
static int hz_rank;

/* position in the big VRAM, wrapping around the edges (3x is not a power of 2: uses a remainder) */
int gpu_ws_margin;
float gpu_display_aspect = 4.0f / 3.0f;
/* VRAM copies (LoadImage, MoveImage, StoreImage) use the real VRAM: the columns
   beside the screen (x 320.. in the VRAM, textures) must not land in the widescreen margins,
   otherwise the uploaded texture shows up as a strip/garbage on the side of the screen */
static inline uint16_t *hvp(const Gpu *g, int X, int Y)
{
    int W = GPU_VRAM_W * g->hs, H = GPU_VRAM_H * g->hs;
    if (g->wsb) {
        int S = g->hs, M = g->ws_m;
        if (Y >= 0 && Y < WS_H * S && X >= (WS_X0 - M) * S && X < (WS_X0 + WS_W + M) * S
            && !(h_vram_copy && (X < WS_X0 * S || X >= (WS_X0 + WS_W) * S)))
            return &g->wsb[(size_t)Y * (size_t)((WS_W + 2 * M) * S) + (size_t)(X - (WS_X0 - M) * S)];
    }
    if (g->hs & (g->hs - 1)) { X %= W; if (X < 0) X += W; Y %= H; if (Y < 0) Y += H; }
    else { X &= W - 1; Y &= H - 1; }
    return &g->hv[(size_t)Y * (size_t)W + (size_t)X];
}

/* depth of the pixel p of the big image */
static inline uint32_t *hz_at(const Gpu *g, const uint16_t *p)
{
    size_t n = g->wsb ? (size_t)((WS_W + 2 * g->ws_m) * g->hs) * (size_t)(WS_H * g->hs) : 0;
    if (n && p >= g->wsb && p < g->wsb + n) return hz_wide ? &hz_wide[p - g->wsb] : NULL;
    return hz_main ? &hz_main[p - g->hv] : NULL;
}

/* o: edge values of the polygon without the border (a pixel right on an edge belongs to only one
   of the two polygons that share it: top-left rule); outside it, uses the depth of the nearest edge */
#define UV_IN (1.0 / 64)   /* the highest u or v of a polygon belongs to the texel after it (garbage or another piece) */
static inline double uv_top(double lo, double hi) { return hi > lo ? hi - UV_IN : hi; }

/* The texels right on the edges of a piece of texture often show what is around it. For the border
   that closes gaps and for polygons seen almost from the side, which would show only those texels:
   coordinates of the vertices with every edge moved one texel inwards. */
static void uv_inset(const Vtx *a, const Vtx *b, const Vtx *c, double uv[3][2])
{
    const Vtx *v[3] = { a, b, c };
    double la = hypot(b->u - c->u, b->v - c->v), lb = hypot(c->u - a->u, c->v - a->v), lc = hypot(a->u - b->u, a->v - b->v);
    double l = la + lb + lc, area2 = fabs((double)(b->u - a->u) * (c->v - a->v) - (double)(b->v - a->v) * (c->u - a->u));
    double cu, cv, t;
    int k;
    if (l < 1e-6) { for (k = 0; k < 3; k++) { uv[k][0] = v[k]->u; uv[k][1] = v[k]->v; } return; }
    cu = (la * a->u + lb * b->u + lc * c->u) / l; cv = (la * a->v + lb * b->v + lc * c->v) / l;   /* incentre */
    t = area2 > l ? 1 - l / area2 : 0;        /* 1 texel / inradius */
    for (k = 0; k < 3; k++) { uv[k][0] = cu + (v[k]->u - cu) * t; uv[k][1] = cv + (v[k]->v - cv) * t; }
}

static inline int hz_pass(const HCtx *cx, uint32_t *zp, double d, const double *ed, int64_t o0, int64_t o1, int64_t o2)
{
    uint32_t v;
    if ((o0 | o1 | o2) < 0) {
        double w0 = o0 > 0 ? (double)o0 : 0, w1 = o1 > 0 ? (double)o1 : 0, w2 = o2 > 0 ? (double)o2 : 0, w = w0 + w1 + w2;
        d = w > 0 ? (w0 * ed[0] + w1 * ed[1] + w2 * ed[2]) / w : cx->zp.lo * HZ_EDGE;
    } else d = d < cx->zp.lo ? cx->zp.lo : d > cx->zp.hi ? cx->zp.hi : d;
    v = ((cx->zep % 255 + 1) << 24) | (uint32_t)(d * 16777215.0);
    if (v < *zp) return 0;
    if (cx->zm == HZ_SOLID) *zp = v;
    return 1;
}

/* plane of a model polygon, from the unrounded positions (S = scale) */
static HPlane hz_plane(const Vtx *v, int rank, int S)
{
    HPlane pl;
    double d[3], x[3], y[3], a;
    int k;
    pl.thin = 0;
    for (k = 0; k < 3; k++) {
        double z = v[k].fz - rank * HZ_RANK;
        d[k] = z <= HZ_NEAR ? 1.0 : HZ_NEAR / z;
        x[k] = v[k].fx * S; y[k] = v[k].fy * S;
    }
    pl.lo = fmin(d[0], fmin(d[1], d[2])); pl.hi = fmax(d[0], fmax(d[1], d[2]));
    for (k = 0; k < 3; k++) pl.e[k] = d[k] * HZ_EDGE;
    a = (x[1] - x[0]) * (y[2] - y[0]) - (y[1] - y[0]) * (x[2] - x[0]);
    {   /* seen almost from the side (less than about a subpixel high): only fills holes, like the border */
        double l = 0;
        for (k = 0; k < 3; k++) l = fmax(l, hypot(x[(k + 1) % 3] - x[k], y[(k + 1) % 3] - y[k]));
        if (fabs(a) < 1.5 * l || l < 0.01) { pl.dx = pl.dy = 0; pl.c = pl.lo = pl.hi = pl.lo * HZ_THIN; pl.thin = 1; return pl; }
    }
    pl.dx = ((d[1] - d[0]) * (y[2] - y[0]) - (d[2] - d[0]) * (y[1] - y[0])) / a;
    pl.dy = ((d[2] - d[0]) * (x[1] - x[0]) - (d[1] - d[0]) * (x[2] - x[0])) / a;
    pl.c = d[0] - pl.dx * x[0] - pl.dy * y[0];
    return pl;
}

static int h_fetch(const HCtx *cx, int u, int v, int clutx, int cluty)
{
    const Gpu *g = cx->g;
    const HState *st = &cx->st;
    uint16_t word;
    int idx;
    u &= 0xFF; v &= 0xFF;
    u = (u & ~(st->tw_mask_x * 8)) | ((st->tw_off_x & st->tw_mask_x) * 8);
    v = (v & ~(st->tw_mask_y * 8)) | ((st->tw_off_y & st->tw_mask_y) * 8);
    if (st->tp_depth == 0) {
        word = g->vram[(st->tp_y + v) & 511][(st->tp_x + u / 4) & 1023];
        idx = (word >> ((u & 3) * 4)) & 0xF;
        return g->vram[cluty & 511][(clutx + idx) & 1023];
    }
    if (st->tp_depth == 1) {
        word = g->vram[(st->tp_y + v) & 511][(st->tp_x + u / 2) & 1023];
        idx = (word >> ((u & 1) * 8)) & 0xFF;
        return g->vram[cluty & 511][(clutx + idx) & 1023];
    }
    return g->vram[(st->tp_y + v) & 511][(st->tp_x + u) & 1023];
}

static void h_put(const HCtx *cx, int X, int Y, int r, int gr, int b, int istex, int texel, int semi, int raw)
{
    const HState *st = &cx->st;
    uint16_t *p = &HV(cx->g, X, Y), back = *p;
    int cr, cg, cb, stp = 0, doblend = semi;
    if (st->check_mask && (back & 0x8000)) return;
    if (istex) {
        cr = texel & 31; cg = (texel >> 5) & 31; cb = (texel >> 10) & 31;
        stp = (texel >> 15) & 1;
        if (!raw) {
            cr = imin(31, (cr * r) >> 7);
            cg = imin(31, (cg * gr) >> 7);
            cb = imin(31, (cb * b) >> 7);
        }
        doblend = semi && stp;
    } else {
        cr = r >> 3; cg = gr >> 3; cb = b >> 3;
    }
    if (doblend) {
        cr = blend(st->tp_abr, back & 31, cr);
        cg = blend(st->tp_abr, (back >> 5) & 31, cg);
        cb = blend(st->tp_abr, (back >> 10) & 31, cb);
    }
    *p = (uint16_t)(cr | (cg << 5) | (cb << 10) | (((stp | st->set_mask) & 1) << 15));
}

static void h_tri(const HCtx *cx, Vtx a, Vtx b, Vtx c, int tex, int semi, int raw, int clutx, int cluty)
{
    const Gpu *g = cx->g;
    const HState *st = &cx->st;
    int S = g->hs, minx, maxx, miny, maxy, x, y, tl0, tl1, tl2;
    int64_t area, e0r, e1r, e2r, d0x, d1x, d2x, d0y, d1y, d2y;
    double ia, A[6], dAx[6], dAy[6], row[5];
    double ed[3] = { cx->zp.e[0], cx->zp.e[1], cx->zp.e[2] };
    double iuv[3][2];
    int64_t g0 = 0, g1 = 0, g2 = 0;   /* size of the border, in edge values */
    int persp, grow;
    int k;
    if (abs(a.x - b.x) > 1023 || abs(b.x - c.x) > 1023 || abs(a.x - c.x) > 1023) return;
    if (abs(a.y - b.y) > 511 || abs(b.y - c.y) > 511 || abs(a.y - c.y) > 511) return;
#define HSCALE(p) do { if ((p).hp) { (p).x = (int)lrintf((p).fx * S); (p).y = (int)lrintf((p).fy * S); } \
                         else { (p).x *= S; (p).y *= S; } } while (0)
    HSCALE(a); HSCALE(b); HSCALE(c);
#undef HSCALE
    area = edge(a.x, a.y, b.x, b.y, c.x, c.y);
    if (area == 0) return;
    if (area < 0) { Vtx t = b; double z = ed[1]; b = c; c = t; ed[1] = ed[2]; ed[2] = z; area = -area; }
    /* with precise geometry, opaque polygons grow a little to close gaps
       between pieces that the original's rounding hid */
    grow = (!semi && (a.hp == 1 || b.hp == 1 || c.hp == 1)) ? 1 : 0;
    minx = imax(imin(a.x, imin(b.x, c.x)) - grow, st->clip_x1 * S);
    maxx = imin(imax(a.x, imax(b.x, c.x)) + grow, st->clip_x2 * S + S - 1);
    miny = imax(imax(imin(a.y, imin(b.y, c.y)) - grow, st->clip_y1 * S), cx->y0);
    maxy = imin(imin(imax(a.y, imax(b.y, c.y)) + grow, st->clip_y2 * S + S - 1), cx->y1 - 1);
    if (minx > maxx || miny > maxy) return;
    tl0 = top_left(b.x, b.y, c.x, c.y);
    tl1 = top_left(c.x, c.y, a.x, a.y);
    tl2 = top_left(a.x, a.y, b.x, b.y);
    /* arestas incrementais */
    d0x = -(int64_t)(c.y - b.y); d0y = (int64_t)(c.x - b.x);
    d1x = -(int64_t)(a.y - c.y); d1y = (int64_t)(a.x - c.x);
    d2x = -(int64_t)(b.y - a.y); d2y = (int64_t)(b.x - a.x);
    e0r = edge(b.x, b.y, c.x, c.y, minx, miny);
    e1r = edge(c.x, c.y, a.x, a.y, minx, miny);
    e2r = edge(a.x, a.y, b.x, b.y, minx, miny);
    /* attribute planes (r, g, b, u, v) */
    ia = 1.0 / (double)area;
    /* perspective-correct textures when the three vertices have depth
       (geometria precisa): interpola u/z, v/z e 1/z */
    persp = 0;   /* texture perspective: off (it looked worse in the user's test) */
    {
        double qa = persp ? 1.0 / a.fz : 1, qb = persp ? 1.0 / b.fz : 1, qc = persp ? 1.0 / c.fz : 1;
        double va[6] = { a.r, a.g, a.b, a.u * qa, a.v * qa, qa }, vb[6] = { b.r, b.g, b.b, b.u * qb, b.v * qb, qb };
        double vc[6] = { c.r, c.g, c.b, c.u * qc, c.v * qc, qc };
        for (k = 0; k < 6; k++) {
            A[k] = ((double)e0r * va[k] + (double)e1r * vb[k] + (double)e2r * vc[k]) * ia;
            dAx[k] = ((double)d0x * va[k] + (double)d1x * vb[k] + (double)d2x * vc[k]) * ia;
            dAy[k] = ((double)d0y * va[k] + (double)d1y * vb[k] + (double)d2y * vc[k]) * ia;
        }
    }
    if (grow) {   /* ~0.75 subpixel outwards on each edge (edge value = distance * length) */
        e0r += g0 = (int64_t)ceil(0.75 * sqrt((double)d0x * d0x + (double)d0y * d0y));
        e1r += g1 = (int64_t)ceil(0.75 * sqrt((double)d1x * d1x + (double)d1y * d1y));
        e2r += g2 = (int64_t)ceil(0.75 * sqrt((double)d2x * d2x + (double)d2y * d2y));
    }
    if (tex && cx->zm) uv_inset(&a, &b, &c, iuv);
    /* UV limits of the polygon: between the original's samples, interpolation may fall on the
       neighbouring texel outside the region (e.g. eyes/mouths swapped by MoveImage); the
       original never reads outside the vertices' range, so we clamp to it */
    {
        double ulo = imin(a.u, imin(b.u, c.u)), uhi = uv_top(ulo, imax(a.u, imax(b.u, c.u)));
        double vlo = imin(a.v, imin(b.v, c.v)), vhi = uv_top(vlo, imax(a.v, imax(b.v, c.v)));
#define UCL(x) ((int)((x) < ulo ? ulo : (x) > uhi ? uhi : (x) + 1e-6))
#define VCL(x) ((int)((x) < vlo ? vlo : (x) > vhi ? vhi : (x) + 1e-6))
    {
        int gour = !(a.r == b.r && b.r == c.r && a.g == b.g && b.g == c.g && a.b == b.b && b.b == c.b);
        int cr = a.r, cg = a.g, cb = a.b;
        /* the border is outside the polygon: its colour must not leave the range of the vertices */
        int r0 = imin(a.r, imin(b.r, c.r)), r1 = imax(a.r, imax(b.r, c.r)), g_0 = imin(a.g, imin(b.g, c.g)), g_1 = imax(a.g, imax(b.g, c.g));
        int b0 = imin(a.b, imin(b.b, c.b)), b1 = imax(a.b, imax(b.b, c.b));
#define CCL(x, lo, hi) imax(lo, imin(hi, (int)((x) + 1e-6)))
        for (y = miny; y <= maxy; y++) {
            /* span [xs, xe] of the row where the three edges are >= 0 */
            int64_t ee[3] = { e0r, e1r, e2r }, dd[3] = { d0x, d1x, d2x };
            int xs = minx, xe = maxx, n0;
            for (k = 0; k < 3 && xs <= xe; k++) {
                if (dd[k] > 0) {            /* grows with x: x >= minx + ceil(-e/d) */
                    if (ee[k] < 0) { int64_t t = (-ee[k] + dd[k] - 1) / dd[k]; if (minx + t > xs) xs = (int)(minx + t > maxx + 1 ? maxx + 1 : minx + t); }
                } else if (dd[k] < 0) {     /* decresce: x <= minx + floor(e/-d) */
                    if (ee[k] < 0) xe = xs - 1;
                    else { int64_t t = ee[k] / -dd[k]; if (minx + t < xe) xe = (int)(minx + t); }
                } else if (ee[k] < 0) xe = xs - 1;
            }
            /* exact ties on the border (top-left rule): adjusts the span ends */
            {
                int tl[3] = { tl0, tl1, tl2 };
                for (k = 0; k < 3 && xs <= xe; k++) {
                    if (dd[k] > 0) { if (ee[k] + dd[k] * (xs - minx) == 0 && !tl[k]) xs++; }
                    else if (dd[k] < 0) { if (ee[k] + dd[k] * (xe - minx) == 0 && !tl[k]) xe--; }
                    else if (ee[k] == 0 && !tl[k]) xe = xs - 1;
                }
            }
            n0 = xs - minx;
            if (xs <= xe) {
                double rr = A[0] + dAx[0] * n0, rg = A[1] + dAx[1] * n0, rb = A[2] + dAx[2] * n0;
                double ru = A[3] + dAx[3] * n0, rv = A[4] + dAx[4] * n0, rq = A[5] + dAx[5] * n0;
                uint16_t *dst = hv_run(g, xs, y, xe - xs + 1);
                uint32_t *zp = dst && cx->zm ? hz_at(g, dst) : NULL;
                double zd = cx->zp.c + cx->zp.dx * xs + cx->zp.dy * y;
#define ZPASS (!zp || hz_pass(cx, zp + (x - xs), zd + cx->zp.dx * (x - xs), ed, \
                    e0r - g0 + d0x * (x - minx) - !tl0, e1r - g1 + d1x * (x - minx) - !tl1, e2r - g2 + d2x * (x - minx) - !tl2))
                if (!dst) goto slow;   /* span crosses the buffer edge: pixel by pixel */
                if (tex && !semi && !st->check_mask && !st->tw_mask_x && !st->tw_mask_y) {
                    /* fast path: opaque texture (with or without lighting), direct read */
                    const uint16_t *clut = g->vram[cluty & 511];
                    uint16_t setm = (uint16_t)(st->set_mask ? 0x8000 : 0);
                    int depth = st->tp_depth, tpx = st->tp_x, tpy = st->tp_y;
                    int plain = raw || (!gour && cr == 0x80 && cg == 0x80 && cb == 0x80);
                    /* u, v in 16.16 fixed point (the same rounding as the double version) */
                    int32_t fu = (int32_t)floor(ru * 65536.0 + 0.0655), fv = (int32_t)floor(rv * 65536.0 + 0.0655);
                    int32_t dfu = (int32_t)floor(dAx[3] * 65536.0 + 0.5), dfv = (int32_t)floor(dAx[4] * 65536.0 + 0.5);
                    int32_t flo = (int32_t)ulo << 16, fhi = (int32_t)(uhi * 65536), glo = (int32_t)vlo << 16, ghi = (int32_t)(vhi * 65536);
                    (void)rq;
                    for (x = xs; x <= xe; x++, dst++) {
                        int u = ((fu < flo ? flo : fu > fhi ? fhi : fu) >> 16) & 0xFF;
                        int v = ((fv < glo ? glo : fv > ghi ? ghi : fv) >> 16) & 0xFF, texel;
                        const uint16_t *trow;
                        if (zp) {   /* border that closes gaps: uses the texture next to the edge, see uv_inset */
                            double w0 = (double)(e0r - g0 + d0x * (x - minx)), w1 = (double)(e1r - g1 + d1x * (x - minx)), w2 = (double)(e2r - g2 + d2x * (x - minx)), w;
                            if (w0 < 0 || w1 < 0 || w2 < 0 || cx->zp.thin) {
                                double pu, pv;
                                if (w0 < 0) w0 = 0;
                                if (w1 < 0) w1 = 0;
                                if (w2 < 0) w2 = 0;
                                w = w0 + w1 + w2; if (w <= 0) { w = 1; w0 = 1; }
                                pu = (w0 * iuv[0][0] + w1 * iuv[1][0] + w2 * iuv[2][0]) / w; pv = (w0 * iuv[0][1] + w1 * iuv[1][1] + w2 * iuv[2][1]) / w;
                                u = UCL(pu) & 0xFF; v = VCL(pv) & 0xFF;
                            }
                        }
                        trow = g->vram[(tpy + v) & 511];
                        if (depth == 0) texel = clut[(clutx + ((trow[(tpx + (u >> 2)) & 1023] >> ((u & 3) * 4)) & 0xF)) & 1023];
                        else if (depth == 1) texel = clut[(clutx + ((trow[(tpx + (u >> 1)) & 1023] >> ((u & 1) * 8)) & 0xFF)) & 1023];
                        else texel = trow[(tpx + u) & 1023];
                        if (texel && ZPASS) {
                            if (plain) *dst = (uint16_t)(texel | setm);
                            else {
                                int mr, mg, mb, tr = texel & 31, tg = (texel >> 5) & 31, tb = (texel >> 10) & 31;
                                if (gour) { mr = CCL(rr, r0, r1); mg = CCL(rg, g_0, g_1); mb = CCL(rb, b0, b1); }
                                else { mr = cr; mg = cg; mb = cb; }
                                tr = (tr * mr) >> 7; if (tr > 31) tr = 31;
                                tg = (tg * mg) >> 7; if (tg > 31) tg = 31;
                                tb = (tb * mb) >> 7; if (tb > 31) tb = 31;
                                *dst = (uint16_t)(tr | (tg << 5) | (tb << 10) | (texel & 0x8000) | setm);
                            }
                        }
                        fu += dfu; fv += dfv;
                        if (gour) { rr += dAx[0]; rg += dAx[1]; rb += dAx[2]; }
                    }
                } else if (!st->tw_mask_x && !st->tw_mask_y) {
                    /* general fast path: semi-transparent and/or untextured (fades, shadows,
                       screen darkening); same result as h_fetch + h_put, without the calls */
                    const uint16_t *clut = g->vram[cluty & 511];
                    uint16_t setm = (uint16_t)(st->set_mask ? 0x8000 : 0);
                    int depth = st->tp_depth, tpx = st->tp_x, tpy = st->tp_y, abr = st->tp_abr, chk = st->check_mask;
                    (void)rq;
                    for (x = xs; x <= xe; x++, dst++) {
                        int pr, pg, pb, stp = 0, doblend = semi;
                        if (gour) { cr = CCL(rr, r0, r1); cg = CCL(rg, g_0, g_1); cb = CCL(rb, b0, b1); }
                        if (tex) {
                            /* u, v as in the slow path (accumulated double): no seams at the edges */
                            int u = UCL(ru) & 0xFF, v = VCL(rv) & 0xFF, texel;
                            const uint16_t *trow = g->vram[(tpy + v) & 511];
                            ru += dAx[3]; rv += dAx[4];
                            if (depth == 0) texel = clut[(clutx + ((trow[(tpx + (u >> 2)) & 1023] >> ((u & 3) * 4)) & 0xF)) & 1023];
                            else if (depth == 1) texel = clut[(clutx + ((trow[(tpx + (u >> 1)) & 1023] >> ((u & 1) * 8)) & 0xFF)) & 1023];
                            else texel = trow[(tpx + u) & 1023];
                            if (!texel) { if (gour) { rr += dAx[0]; rg += dAx[1]; rb += dAx[2]; } continue; }
                            pr = texel & 31; pg = (texel >> 5) & 31; pb = (texel >> 10) & 31;
                            stp = (texel >> 15) & 1;
                            if (!raw) {
                                pr = (pr * cr) >> 7; if (pr > 31) pr = 31;
                                pg = (pg * cg) >> 7; if (pg > 31) pg = 31;
                                pb = (pb * cb) >> 7; if (pb > 31) pb = 31;
                            }
                            doblend = semi && stp;
                        } else { pr = cr >> 3; pg = cg >> 3; pb = cb >> 3; }
                        if (gour) { rr += dAx[0]; rg += dAx[1]; rb += dAx[2]; }
                        {
                            uint16_t back = *dst;
                            if (chk && (back & 0x8000)) continue;
                            if (!ZPASS) continue;
                            if (doblend) {
                                int br = back & 31, bg = (back >> 5) & 31, bb = (back >> 10) & 31;
                                switch (abr) {
                                case 0: pr = (br + pr) >> 1; pg = (bg + pg) >> 1; pb = (bb + pb) >> 1; break;
                                case 1: pr += br; pg += bg; pb += bb; if (pr > 31) pr = 31; if (pg > 31) pg = 31; if (pb > 31) pb = 31; break;
                                case 2: pr = br - pr; pg = bg - pg; pb = bb - pb; if (pr < 0) pr = 0; if (pg < 0) pg = 0; if (pb < 0) pb = 0; break;
                                default: pr = br + (pr >> 2); pg = bg + (pg >> 2); pb = bb + (pb >> 2); if (pr > 31) pr = 31; if (pg > 31) pg = 31; if (pb > 31) pb = 31; break;
                                }
                            }
                            *dst = (uint16_t)(pr | (pg << 5) | (pb << 10) | (stp ? 0x8000 : 0) | setm);
                        }
                    }
                } else {
                slow:
                    for (x = xs; x <= xe; x++) {
                        int texel = 0;
                        if (tex) {
                            double pu = persp ? ru / rq : ru, pv = persp ? rv / rq : rv;
                            texel = h_fetch(cx, UCL(pu), VCL(pv), clutx, cluty);
                        }
                        if (!tex || texel) {
                            if (gour) { cr = CCL(rr, r0, r1); cg = CCL(rg, g_0, g_1); cb = CCL(rb, b0, b1); }
                            h_put(cx, x, y, cr, cg, cb, tex, texel, semi, raw);
                        }
                        if (gour) { rr += dAx[0]; rg += dAx[1]; rb += dAx[2]; }
                        if (tex) { ru += dAx[3]; rv += dAx[4]; rq += dAx[5]; }
                    }
                }
            }
            e0r += d0y; e1r += d1y; e2r += d2y;
            for (k = 0; k < 6; k++) A[k] += dAy[k];
        }
    }
    }
#undef ZPASS
#undef CCL
#undef UCL
#undef VCL
    (void)row;
}

static void h_block(const HCtx *cx, int X, int Y, int r, int gr, int b, int semi)
{
    const HState *st = &cx->st;
    int S = cx->g->hs, i, j;
    for (j = 0; j < S; j++)
        for (i = 0; i < S; i++) {
            int xx = X + i, yy = Y + j;
            if (yy < cx->y0 || yy >= cx->y1) continue;
            if (xx < st->clip_x1 * S || xx > st->clip_x2 * S + S - 1 || yy < st->clip_y1 * S || yy > st->clip_y2 * S + S - 1) continue;
            h_put(cx, xx, yy, r, gr, b, 0, 0, semi, 0);
        }
}

/* line with the same visual thickness as the original (1 pixel = hs subpixels) */
static void h_line(const HCtx *cx, Vtx a, Vtx b, int semi)
{
    int S = cx->g->hs, dx = b.x - a.x, dy = b.y - a.y, n, i, X0, Y0, X1, Y1, last_x = 1 << 30, last_y = 1 << 30;
    if (abs(dx) > 1023 || abs(dy) > 511) return;
    X0 = a.hp ? (int)lrintf(a.fx * S) : a.x * S; Y0 = a.hp ? (int)lrintf(a.fy * S) : a.y * S;
    X1 = b.hp ? (int)lrintf(b.fx * S) : b.x * S; Y1 = b.hp ? (int)lrintf(b.fy * S) : b.y * S;
    n = imax(abs(X1 - X0), abs(Y1 - Y0));
    for (i = 0; i <= n; i++) {
        int X = n ? X0 + ((X1 - X0) * i + (X1 >= X0 ? n / 2 : -n / 2)) / n : X0;
        int Y = n ? Y0 + ((Y1 - Y0) * i + (Y1 >= Y0 ? n / 2 : -n / 2)) / n : Y0;
        int r = n ? a.r + (b.r - a.r) * i / n : a.r;
        int gr = n ? a.g + (b.g - a.g) * i / n : a.g;
        int bl = n ? a.b + (b.b - a.b) * i / n : a.b;
        if (X == last_x && Y == last_y) continue;
        if (semi && (i % S) && i != n) continue;   /* semi-transparent: one block per original pixel */
        h_block(cx, X, Y, r, gr, bl, semi);
        last_x = X; last_y = Y;
    }
}

static const uint8_t ws_black[1];
static void h_rect(const HCtx *cx, float fx, float fy, int rw, int rh, int u0, int v0, int tex, int semi, int raw,
                   int clutx, int cluty, int r, int gr, int b, const uint8_t *ram)
{
    const HState *st = &cx->st;
    int S = cx->g->hs, X, Y, X0 = (int)lrintf(fx * S), Y0 = (int)lrintf(fy * S);
    int cx1 = st->clip_x1 * S, cx2 = st->clip_x2 * S + S - 1, cy1 = imax(st->clip_y1 * S, cx->y0), cy2 = imin(st->clip_y2 * S + S - 1, cx->y1 - 1);
    int xa = imax(X0, cx1), xb = imin(X0 + rw * S, cx2 + 1);
    if (xa >= xb) return;
    for (Y = imax(Y0, cy1); Y < imin(Y0 + rh * S, cy2 + 1); Y++) {
        uint16_t *dst = (st->tw_mask_x || st->tw_mask_y) ? NULL : hv_run(cx->g, xa, Y, xb - xa);
        if (dst) {
            /* fast per-row path (same result as the pixel-by-pixel one below) */
            const Gpu *g = cx->g;
            const uint16_t *clut = g->vram[cluty & 511];
            uint16_t setm = (uint16_t)(st->set_mask ? 0x8000 : 0);
            int depth = st->tp_depth, tpx = st->tp_x, abr = st->tp_abr, chk = st->check_mask;
            int ry = (Y - Y0) / S, q = (xa - X0) % S, du = (xa - X0) / S;
            const uint16_t *trow = g->vram[(st->tp_y + ((v0 + ry) & 0xFF)) & 511];
            const uint8_t *rrow = ram ? &ram[(ry & 127) * 128] : NULL;
            for (X = xa; X < xb; X++, dst++) {
                int texel = 0, pr, pg, pb, stp = 0, doblend = semi;
                if (ram) {
                    if (ram == ws_black) { *dst = 0x8000; goto nx; }
                    texel = clut[(clutx + rrow[du & 127]) & 1023];
                    if (!texel) goto nx;
                } else if (tex) {
                    int u = (u0 + du) & 0xFF;
                    if (depth == 0) texel = clut[(clutx + ((trow[(tpx + (u >> 2)) & 1023] >> ((u & 3) * 4)) & 0xF)) & 1023];
                    else if (depth == 1) texel = clut[(clutx + ((trow[(tpx + (u >> 1)) & 1023] >> ((u & 1) * 8)) & 0xFF)) & 1023];
                    else texel = trow[(tpx + u) & 1023];
                    if (!texel) goto nx;
                }
                if (tex || ram) {
                    pr = texel & 31; pg = (texel >> 5) & 31; pb = (texel >> 10) & 31;
                    stp = (texel >> 15) & 1;
                    if (!raw) {
                        pr = (pr * r) >> 7; if (pr > 31) pr = 31;
                        pg = (pg * gr) >> 7; if (pg > 31) pg = 31;
                        pb = (pb * b) >> 7; if (pb > 31) pb = 31;
                    }
                    doblend = semi && stp;
                } else { pr = r >> 3; pg = gr >> 3; pb = b >> 3; }
                {
                    uint16_t back = *dst;
                    if (chk && (back & 0x8000)) goto nx;
                    if (doblend) {
                        int br = back & 31, bg = (back >> 5) & 31, bb = (back >> 10) & 31;
                        switch (abr) {
                        case 0: pr = (br + pr) >> 1; pg = (bg + pg) >> 1; pb = (bb + pb) >> 1; break;
                        case 1: pr += br; pg += bg; pb += bb; if (pr > 31) pr = 31; if (pg > 31) pg = 31; if (pb > 31) pb = 31; break;
                        case 2: pr = br - pr; pg = bg - pg; pb = bb - pb; if (pr < 0) pr = 0; if (pg < 0) pg = 0; if (pb < 0) pb = 0; break;
                        default: pr = br + (pr >> 2); pg = bg + (pg >> 2); pb = bb + (pb >> 2); if (pr > 31) pr = 31; if (pg > 31) pg = 31; if (pb > 31) pb = 31; break;
                        }
                    }
                    *dst = (uint16_t)(pr | (pg << 5) | (pb << 10) | (stp ? 0x8000 : 0) | setm);
                }
            nx:
                if (++q == S) { q = 0; du++; }
            }
            continue;
        }
        for (X = xa; X < xb; X++) {
            int texel = 0;
            if (ram) {   /* tile from memory (widescreen margin) */
                int idx;
                if (ram == ws_black) { HV(cx->g, X, Y) = 0x8000; continue; }
                idx = ram[(((Y - Y0) / S) & 127) * 128 + (((X - X0) / S) & 127)];
                texel = cx->g->vram[cluty & 511][(clutx + idx) & 1023];
                if (texel == 0) continue;
            } else if (tex) {
                texel = h_fetch(cx, u0 + (X - X0) / S, v0 + (Y - Y0) / S, clutx, cluty);
                if (texel == 0) continue;
            }
            h_put(cx, X, Y, r, gr, b, tex, texel, semi, raw);
        }
    }
}

/* ---------- queue and threads ---------- */
enum { HC_TRI, HC_RECT, HC_LINE, HC_FILL, HC_LOAD };
typedef struct {
    uint8_t type, tex, semi, raw;
    int clutx, cluty;
    Vtx v[3];
    int x, y, w, h, u0, v0, r, gr, b;
    float rfx, rfy;        /* rectangle origin (may have a fraction in the interpolation) */
    const uint8_t *ram;    /* map tile read from memory (widescreen), 128x128 8 bits */
    uint8_t zm;            /* depth: HZ_OFF, HZ_SOLID, HZ_TEST */
    uint32_t zep;          /* ordering table it belongs to */
    int zrank;             /* order among the model polygons */
    uint8_t hud;           /* interface pinned to an edge of the wide screen (may go to the margin) */
    int ox, oy;            /* draw offset when it was recorded */
    HState st;
} HCmd;
static HCmd *hq;
static int hq_n, hq_cap;
static int h_nthreads = 1;
static pthread_t h_th[15];
static pthread_mutex_t h_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t h_go = PTHREAD_COND_INITIALIZER, h_done = PTHREAD_COND_INITIALIZER;
static int h_gen, h_pending, h_nbands, h_by0, h_by1;
static Gpu *h_g;

static HState h_state(const Gpu *g)
{
    HState st;
    st.clip_x1 = g->clip_x1; st.clip_y1 = g->clip_y1; st.clip_x2 = g->clip_x2; st.clip_y2 = g->clip_y2;
    st.tp_x = g->tp_x; st.tp_y = g->tp_y; st.tp_abr = g->tp_abr; st.tp_depth = g->tp_depth;
    st.tw_mask_x = g->tw_mask_x; st.tw_mask_y = g->tw_mask_y; st.tw_off_x = g->tw_off_x; st.tw_off_y = g->tw_off_y;
    st.set_mask = g->set_mask; st.check_mask = g->check_mask;
    return st;
}

static HCmd *h_push(Gpu *g, int type)
{
    void gpu_hflush(Gpu *g);
    HCmd *c;
    if (hq_n == hq_cap) {
        if (hq_cap >= 16384) gpu_hflush(g);
        else { hq_cap = hq_cap ? hq_cap * 2 : 1024; hq = (HCmd *)realloc(hq, sizeof *hq * (size_t)hq_cap); }
    }
    c = &hq[hq_n++];
    memset(c, 0, sizeof *c);   /* fields the command does not use stay zeroed (e.g. lines) */
    c->type = (uint8_t)type;
    c->st = h_state(g);
    c->ox = g->ofs_x; c->oy = g->ofs_y;
    c->zep = hz_epoch;
    return c;
}

/* widescreen: what may appear in the margins (3D world, tiles, full-screen layers) */
static int ws_world(const HCmd *c)
{
    int w, h;
    if (c->hud) return 1;
    if (c->type == HC_FILL) return 1;
    if (c->type == HC_RECT) {
        if (c->ram) return 1;
        return c->w >= 300 || (c->tex && c->w >= 64 && c->h >= 64);
    }
    if (c->type != HC_TRI) return 0;
    if (c->v[0].id || c->v[1].id || c->v[2].id) return 1;     /* projected by the GTE: 3D world */
    /* scenery layers (waterfall, roofs, signs): texture in the map pages
       (x 384..1023, y 0) with the palette of the map rows (468..500) */
    if (c->tex && c->st.tp_y == 0 && c->st.tp_x >= 384 && c->cluty >= 468 && c->cluty <= 500) return 1;
    w = imax(c->v[0].x, imax(c->v[1].x, c->v[2].x)) - imin(c->v[0].x, imin(c->v[1].x, c->v[2].x));
    h = imax(c->v[0].y, imax(c->v[1].y, c->v[2].y)) - imin(c->v[0].y, imin(c->v[1].y, c->v[2].y));
    if (w >= 300) return 1;                                     /* full-screen layer */
    return c->tex && w >= 64 && h >= 64;                        /* scenery tile */
}

/* something that is not a model was drawn: erases the depth in the rectangle around it */
static void hz_erase(const HCtx *cx, const HCmd *c)
{
    const Gpu *g = cx->g;
    int S = g->hs, x0, y0, x1, y1, Y;
    if (c->type == HC_TRI) {
        x0 = imin(c->v[0].x, imin(c->v[1].x, c->v[2].x)); x1 = imax(c->v[0].x, imax(c->v[1].x, c->v[2].x)) + 1;
        y0 = imin(c->v[0].y, imin(c->v[1].y, c->v[2].y)); y1 = imax(c->v[0].y, imax(c->v[1].y, c->v[2].y)) + 1;
    } else if (c->type == HC_RECT) { x0 = c->x; x1 = c->x + c->w; y0 = c->y; y1 = c->y + c->h; }
    else return;
    x0 = imax(x0, cx->st.clip_x1) * S; x1 = (imin(x1, cx->st.clip_x2 + 1)) * S;
    y0 = imax(imax(y0, cx->st.clip_y1) * S, cx->y0); y1 = imin(imin(y1, cx->st.clip_y2 + 1) * S, cx->y1);
    for (Y = y0; Y < y1 && x0 < x1; Y++) {
        uint16_t *p = hv_run(g, x0, Y, x1 - x0);
        uint32_t *z = p ? hz_at(g, p) : NULL;
        if (z) memset(z, 0, (size_t)(x1 - x0) * sizeof *z);
    }
}

static void h_run_band(Gpu *g, int band)
{
    int i, span = h_by1 - h_by0;
    uint32_t zlast = 0;      /* ordering table with models already drawn */
    HCtx cx;
    cx.g = g; cx.zm = HZ_OFF; cx.zep = 0; memset(&cx.zp, 0, sizeof cx.zp);
    cx.y0 = h_by0 + (int)((int64_t)span * band / h_nbands);
    cx.y1 = h_by0 + (int)((int64_t)span * (band + 1) / h_nbands);
    if (cx.y0 >= cx.y1) return;
    for (i = 0; i < hq_n; i++) {
        const HCmd *c = &hq[i];
        cx.st = c->st;
        if (g->wsb && cx.st.clip_x1 <= WS_X0 && cx.st.clip_x2 >= WS_X0 + WS_W - 1 && cx.st.clip_y1 >= 0 && cx.st.clip_y2 < WS_H
            && ws_world(c)) {
            /* full-screen world drawing: frees the widescreen margins (the interface
               stays cut at the original's 320 -- the game hides things off screen) */
            int bx1 = cx.st.clip_x1, bx2 = cx.st.clip_x2;
            cx.st.clip_x1 = WS_X0 - g->ws_m; cx.st.clip_x2 = WS_X0 + WS_W - 1 + g->ws_m;
            int flat = !c->tex;
            if (c->tex && c->type == HC_TRI) {
                /* single-colour texture (the game's fade uses 2x2 texels): may stretch */
                int du = imax(c->v[0].u, imax(c->v[1].u, c->v[2].u)) - imin(c->v[0].u, imin(c->v[1].u, c->v[2].u));
                int dv = imax(c->v[0].v, imax(c->v[1].v, c->v[2].v)) - imin(c->v[0].v, imin(c->v[1].v, c->v[2].v));
                flat = du <= 4 && dv <= 4;
            }
            if (flat && (c->type == HC_TRI || c->type == HC_RECT)) {
                /* single-colour layer covering the full width (darkening, fade): stretches up to
                   as margens */
                HCmd e = *c;
                int k, mn, mx;
                if (e.type == HC_RECT) {
                    if (e.x <= bx1 && e.x + e.w > bx2 && e.hud != 2) { e.x -= g->ws_m; e.rfx -= g->ws_m; e.w += 2 * g->ws_m; }
                    if (e.x != c->x) { h_rect(&cx, e.rfx, e.rfy, e.w, e.h, e.u0, e.v0, 0, e.semi, e.raw, 0, 0, e.r, e.gr, e.b, NULL); continue; }
                } else {
                    mn = imin(e.v[0].x, imin(e.v[1].x, e.v[2].x)); mx = imax(e.v[0].x, imax(e.v[1].x, e.v[2].x));
                    if (mn <= bx1 && mx > bx2) {
                        for (k = 0; k < 3; k++) {
                            if (e.v[k].x <= bx1) { e.v[k].x -= g->ws_m; e.v[k].fx -= g->ws_m; }
                            else if (e.v[k].x > bx2) { e.v[k].x += g->ws_m; e.v[k].fx += g->ws_m; }
                        }
                        h_tri(&cx, e.v[0], e.v[1], e.v[2], e.tex, e.semi, e.raw, e.clutx, e.cluty);
                        continue;
                    }
                }
            }
        }
        cx.zm = c->zm; cx.zep = c->zep;
        if (c->zm) { cx.zp = hz_plane(c->v, c->zrank, g->hs); zlast = c->zep; }
        else if (c->zep == zlast) hz_erase(&cx, c);
        switch (c->type) {
        case HC_TRI: h_tri(&cx, c->v[0], c->v[1], c->v[2], c->tex, c->semi, c->raw, c->clutx, c->cluty); break;
        case HC_RECT: h_rect(&cx, c->rfx, c->rfy, c->w, c->h, c->u0, c->v0, c->tex, c->semi, c->raw, c->clutx, c->cluty, c->r, c->gr, c->b, c->ram); break;
        case HC_LINE: h_line(&cx, c->v[0], c->v[1], c->semi); break;
        case HC_FILL: {
            int S = g->hs, X, Y, y0 = imax(c->y * S, cx.y0), y1 = imin((c->y + c->h) * S, cx.y1);
            int fx0 = c->x, fx1 = c->x + c->w;
            if (g->wsb && fx0 <= WS_X0 && fx1 >= WS_X0 + WS_W && c->y >= 0 && c->y + c->h <= WS_H) { fx0 = WS_X0 - g->ws_m; fx1 = WS_X0 + WS_W + g->ws_m; }
            for (Y = y0; Y < y1; Y++) {
                uint16_t *rp = hv_run(g, fx0 * S, Y, (fx1 - fx0) * S);
                if (rp) { for (X = 0; X < (fx1 - fx0) * S; X++) rp[X] = (uint16_t)c->r; continue; }
                for (X = fx0 * S; X < fx1 * S; X++) HV(g, X, Y) = (uint16_t)c->r;
            }
            break; }
        }
    }
}

static void *h_worker(void *arg)
{
    int band = (int)(intptr_t)arg, seen = 0;
    for (;;) {
        pthread_mutex_lock(&h_mu);
        while (h_gen == seen) pthread_cond_wait(&h_go, &h_mu);
        seen = h_gen;
        pthread_mutex_unlock(&h_mu);
        h_run_band(h_g, band);
        pthread_mutex_lock(&h_mu);
        if (--h_pending == 0) pthread_cond_signal(&h_done);
        pthread_mutex_unlock(&h_mu);
    }
    return NULL;
}

void gpu_set_threads(int n)
{
    int i;
    if (n < 1) n = 1;
    if (n > 16) n = 16;
    if (h_nthreads > 1 || n == 1) { if (h_nthreads == 1) h_nthreads = n; return; }  /* configures only once */
    for (i = 1; i < n; i++)
        if (pthread_create(&h_th[i - 1], NULL, h_worker, (void *)(intptr_t)i)) { n = i; break; }
    h_nthreads = n;
}

/* runs the high-resolution queue */
#include "gpu_gl.inc"

void gpu_hflush(Gpu *g)
{
    int i, S = g->hs;
    int64_t work = 0;
    if (!hq_n) return;
    if (ggl_on) { ggl_exec(g); hq_n = 0; return; }
    /* band of rows used by the batch (command clips) */
    h_by0 = 1 << 30; h_by1 = 0;
    for (i = 0; i < hq_n; i++) {
        const HCmd *c = &hq[i];
        if (c->type == HC_TRI) {
            int w = imax(c->v[0].x, imax(c->v[1].x, c->v[2].x)) - imin(c->v[0].x, imin(c->v[1].x, c->v[2].x));
            int hh = imax(c->v[0].y, imax(c->v[1].y, c->v[2].y)) - imin(c->v[0].y, imin(c->v[1].y, c->v[2].y));
            work += (int64_t)w * hh / 2;
        } else if (c->type != HC_LINE) work += (int64_t)c->w * c->h;
        if (hq[i].type == HC_FILL) {
            h_by0 = imin(h_by0, hq[i].y * S);
            h_by1 = imax(h_by1, (hq[i].y + hq[i].h) * S);
            continue;
        }
        h_by0 = imin(h_by0, hq[i].st.clip_y1 * S);
        h_by1 = imax(h_by1, (hq[i].st.clip_y2 + 1) * S);
    }
    h_g = g;
    h_nbands = h_nthreads;
    /* small batch: waking the threads costs more than drawing (on Windows, much more) */
    /* few commands but a large area (full-screen fade, title): worth splitting */
    if (h_nthreads <= 1 || h_by1 - h_by0 < 64 || (hq_n < 48 && work < 12000)) {
        h_nbands = 1;
        h_run_band(g, 0);
    } else {
        pthread_mutex_lock(&h_mu);
        h_pending = h_nthreads - 1;
        h_gen++;
        pthread_cond_broadcast(&h_go);
        pthread_mutex_unlock(&h_mu);
        h_run_band(g, 0);
        pthread_mutex_lock(&h_mu);
        while (h_pending) pthread_cond_wait(&h_done, &h_mu);
        pthread_mutex_unlock(&h_mu);
    }
    hq_n = 0;
}

/* pointer to n consecutive pixels of the big image starting at (X, Y), if they are
   contiguous in memory (otherwise NULL: use HV pixel by pixel) */
static uint16_t *hv_run(const Gpu *g, int X, int Y, int n)
{
    int S = g->hs, W = GPU_VRAM_W * S, H = GPU_VRAM_H * S;
    if (n <= 0 || Y < 0 || Y >= H) return NULL;
    if (g->wsb && Y >= 0 && Y < WS_H * S) {
        int M = h_vram_copy ? 0 : g->ws_m, x0 = (WS_X0 - M) * S, x1 = (WS_X0 + WS_W + M) * S;
        if (X >= x0 && X + n <= x1) return hvp(g, X, Y);
        if (X < x1 && X + n > x0) return NULL;          /* crosses the edge of the wide buffer */
    }
    if (X < 0 || X + n > W) return NULL;
    return hvp(g, X, Y);
}

static void h_from_native(Gpu *g, int x, int y, int w, int h)
{
    int S = g->hs, i, j, a, b;
    gpu_hflush(g);
    if (ggl_on) { ggl_from_native(g, x, y, w, h); return; }
    h_vram_copy = 1;
    for (j = 0; j < h; j++) {
        uint16_t *r0 = hv_run(g, x * S, (y + j) * S, w * S);
        if (r0 && x + w <= GPU_VRAM_W && y + j < GPU_VRAM_H) {
            const uint16_t *src = &g->vram[y + j][x];
            uint16_t *d = r0;
            for (i = 0; i < w; i++) { uint16_t c = src[i]; for (a = 0; a < S; a++) *d++ = c; }
            for (b = 1; b < S; b++) {
                uint16_t *rb = hv_run(g, x * S, (y + j) * S + b, w * S);
                if (rb) memcpy(rb, r0, (size_t)w * S * 2);
                else for (i = 0; i < w * S; i++) HV(g, x * S + i, (y + j) * S + b) = r0[i];
            }
            continue;
        }
        for (i = 0; i < w; i++) {
            uint16_t c = g->vram[(y + j) & (GPU_VRAM_H - 1)][(x + i) & (GPU_VRAM_W - 1)];
            for (b = 0; b < S; b++)
                for (a = 0; a < S; a++) HV(g, (x + i) * S + a, (y + j) * S + b) = c;
        }
    }
    h_vram_copy = 0;
}

void gpu_set_scale(Gpu *g, int s)
{
    if (s < 1) s = 1;
    if (s > 4) s = 4;
    gpu_hflush(g);
    ggl_drop();
    free(g->hv);
    g->hv = NULL;
    g->hs = 1;
    free(g->wsb); g->wsb = NULL; g->ws_m = 0;
    free(hz_main); free(hz_wide); hz_main = hz_wide = NULL;
    if (s == 1 && !gpu_ws_margin) return;
    g->hv = (uint16_t *)malloc((size_t)GPU_VRAM_W * s * GPU_VRAM_H * s * 2);
    if (!g->hv) return;
    g->hs = s;
    if (!ggl_is_ready()) hz_main = (uint32_t *)calloc((size_t)GPU_VRAM_W * s * GPU_VRAM_H * s, sizeof *hz_main);
    if (gpu_ws_margin > 0) {
        g->wsb = (uint16_t *)calloc((size_t)(WS_W + 2 * gpu_ws_margin) * s * (size_t)WS_H * s, 2);
        if (g->wsb) g->ws_m = gpu_ws_margin;
        if (!ggl_is_ready()) hz_wide = (uint32_t *)calloc((size_t)(WS_W + 2 * gpu_ws_margin) * s * (size_t)WS_H * s, sizeof *hz_wide);
    }
    if (ggl_is_ready()) ggl_setup(s, g->ws_m);
    h_from_native(g, 0, 0, GPU_VRAM_W, GPU_VRAM_H);
}


void gpu_ws_frame_start(Gpu *g) { (void)g; }

void gpu_depth_begin(Gpu *g)
{
    if (!g->hv) return;
    hz_rank = 0;
    if (++hz_epoch % 255) return;
    gpu_hflush(g);      /* the numbers start again: clears the old ones */
    if (hz_main) memset(hz_main, 0, (size_t)GPU_VRAM_W * g->hs * GPU_VRAM_H * g->hs * sizeof *hz_main);
    if (hz_wide) memset(hz_wide, 0, (size_t)(WS_W + 2 * g->ws_m) * g->hs * (size_t)WS_H * g->hs * sizeof *hz_wide);
}

static void ws_emit_tiles(Gpu *g)
{
    int i;
    if (dbg_env("DW_WS_STAT")) fprintf(stderr, "[ws] emitindo %d ladrilhos ofs %d,%d clip %d,%d\n", ws_ntiles, g->ofs_x, g->ofs_y, g->clip_x1, g->clip_y1);
    for (i = 0; i < ws_ntiles; i++) {
        HCmd *c;
        int ax = ws_tiles[i].x + g->ofs_x - g->clip_x1, ay = ws_tiles[i].y + g->ofs_y - g->clip_y1;
        if (ax + 128 <= -g->ws_m || ax >= WS_W + g->ws_m || ay + 128 <= 0 || ay >= 240) continue;
        c = h_push(g, HC_RECT);
        c->x = ws_tiles[i].x + g->ofs_x; c->y = ws_tiles[i].y + g->ofs_y;
        c->rfx = (float)c->x - dw_hz_frac[0]; c->rfy = (float)c->y - dw_hz_frac[1];
        c->w = 128; c->h = 128; c->tex = 1; c->raw = 1;
        c->clutx = 0; c->cluty = 480;      /* map tile palette (GetClut(0, 480)) */
        c->ram = ws_tiles[i].black ? ws_black : ws_tiles[i].img;
    }
    ws_ntiles = 0;
}

#include "gpu_picture.inc"

/* ---------- packet decoding ---------- */
static void set_texpage(Gpu *g, uint32_t tp)
{
    g->tp_x = (int)(tp & 0xF) * 64;
    g->tp_y = (int)((tp >> 4) & 1) * 256;
    g->tp_abr = (int)((tp >> 5) & 3);
    g->tp_depth = (int)((tp >> 7) & 3);
    if (g->tp_depth == 3) g->tp_depth = 2;
}

static void poly(Gpu *g, const uint32_t *w, int n)
{
    uint32_t cmd = w[0] >> 24;
    int gour = (cmd >> 4) & 1, quad = (cmd >> 3) & 1, tex = (cmd >> 2) & 1;
    int semi = (cmd >> 1) & 1, raw = cmd & 1;
    int nv = quad ? 4 : 3, k, idx = 1, clutx = 0, cluty = 0;
    Vtx v[4];
    uint32_t col = w[0] & 0xFFFFFF, xys[4] = { 0, 0, 0, 0 };

    for (k = 0; k < nv; k++) {
        uint32_t xy, tc = 0;
        if (k > 0 && gour) { if (idx >= n) return; col = w[idx++] & 0xFFFFFF; }
        if (idx >= n) return;
        xy = w[idx++];
        if (tex) { if (idx >= n) return; tc = w[idx++]; }
        v[k].x = s11((int)(xy & 0xFFFF)) + g->ofs_x;
        v[k].y = s11((int)(xy >> 16)) + g->ofs_y;
        v[k].hp = 0; v[k].fz = 0;
        { extern long dw_pgxp_cnt[2]; dw_pgxp_cnt[0]++; }
        v[k].id = 0;
        if (g->hv && dw_pgxp_enabled && dw_pgxp_lookup_id(&w[idx - (tex ? 2 : 1)], xy, &v[k].fx, &v[k].fy, &v[k].fz, &v[k].id)) {
            v[k].fx += (float)g->ofs_x; v[k].fy += (float)g->ofs_y; v[k].hp = dw_pgxp_draw ? (v[k].fz < 0 ? 2 : 1) : 0;
            { extern long dw_pgxp_cnt[2]; dw_pgxp_cnt[1]++; }
        } else { xys[k] = xy; v[k].hp = 0; }
        /* vertex built on the stack: only the (semi-transparent) shadows use this identity;
           scenery pieces built like that would mismatch between frames and shake */
        if ((v[k].id & 2u) && !semi) v[k].id = 0;
        v[k].r = (int)(col & 0xFF); v[k].g = (int)((col >> 8) & 0xFF); v[k].b = (int)((col >> 16) & 0xFF);
        v[k].u = (int)(tc & 0xFF); v[k].v = (int)((tc >> 8) & 0xFF);
        if (tex && k == 0) { clutx = (int)((tc >> 16) & 0x3F) * 16; cluty = (int)((tc >> 22) & 0x1FF); }
        if (tex && k == 1) set_texpage(g, tc >> 16);
    }
    /* vertices with no per-address trace: only in a polygon that is already 3D (some vertex
       traced), look up by value -- closes gaps without touching the 2D interface */
    if (g->hv && dw_pgxp_enabled && (v[0].id || v[1].id || v[2].id || (quad && v[3].id))) {
        for (k = 0; k < nv; k++)
            if (!v[k].id && v[k].hp != 2 && dw_pgxp_vcache_get(xys[k], &v[k].fx, &v[k].fy, &v[k].fz, &v[k].id)) {
                v[k].fx += (float)g->ofs_x; v[k].fy += (float)g->ofs_y; v[k].hp = dw_pgxp_draw;
                if ((v[k].id & 2u) && !semi) v[k].id = 0;
            }
    }
    tri(g, v[0], v[1], v[2], tex, semi, raw, clutx, cluty);
    if (quad) tri(g, v[1], v[2], v[3], tex, semi, raw, clutx, cluty);
    if (g->hv && (dw_hz_frac[0] != 0 || dw_hz_frac[1] != 0 || dw_hz_frac[2] != 0 || dw_hz_frac[3] != 0)) {
        /* Horizon 60 fps: the interpolated camera has a fraction; the original draws in
           whole pixels, here the 3D world and the scenery move between them */
        int any3d = v[0].id || v[1].id || v[2].id || (quad && v[3].id);
        int scen = !any3d && tex && ((g->tp_x >= 768 && cluty == 480) || (g->tp_y == 0 && g->tp_x >= 384 && cluty >= 468 && cluty <= 500));
        if (any3d || scen) {
            float sx = any3d ? dw_hz_frac[2] : -dw_hz_frac[0], sy = any3d ? dw_hz_frac[3] : -dw_hz_frac[1];
            for (k = 0; k < nv; k++) {
                if (!v[k].hp) { v[k].fx = (float)v[k].x; v[k].fy = (float)v[k].y; v[k].hp = 2; }
                v[k].fx += sx; v[k].fy += sy;
            }
        }
    }
    if (g->hv && g->wsb && dw_hud_cur) {   /* interface presa a borda: anda a margem */
        int d = (dw_hud_cur == 1 || dw_hud_cur == -1) ? dw_hud_cur * g->ws_m : 0;   /* 2 = world: only frees the margins */
        for (k = 0; k < nv; k++) { v[k].x += d; if (v[k].hp) v[k].fx += (float)d; }
    }
    if (g->hv) {
        int pass, npass = (dw_hud_cur == 3) ? 2 : 1;
        int zm = HZ_SOLID;
        for (k = 0; k < nv; k++) if (v[k].hp != 1 || v[k].fz <= 0) zm = HZ_OFF;
        if (zm && semi) zm = HZ_TEST;
        if (zm) hz_rank++;
        for (pass = 0; pass < npass; pass++) {
            HCmd *c = h_push(g, HC_TRI);
            c->hud = (uint8_t)(g->wsb && dw_hud_cur ? (dw_hud_cur == 4 ? 2 : 1) : 0);
            if (dw_hud_cur == 3) {
                if (pass == 0) {   /* 3 = model in place of a 2D figure: no mask only inside its rectangle */
                    c->st.check_mask = 0;
                    int m = g->wsb ? g->ws_m : 0;   /* the figure may be in the widescreen margin */
                    c->st.clip_x1 = imax(c->st.clip_x1 - m, dw_hud_rx0 + g->ofs_x);
                    c->st.clip_x2 = imin(c->st.clip_x2 + m, dw_hud_rx1 + g->ofs_x);
                    c->st.clip_y1 = imax(c->st.clip_y1, dw_hud_ry0 + g->ofs_y);
                    c->st.clip_y2 = imin(c->st.clip_y2, dw_hud_ry1 + g->ofs_y);
                } else {
                    c->hud = 0;   /* rest: normal mask, the foreground scenery covers it */
                }
            }
            c->tex = (uint8_t)tex; c->semi = (uint8_t)semi; c->raw = (uint8_t)raw; c->clutx = clutx; c->cluty = cluty;
            c->zm = (uint8_t)zm; c->zrank = hz_rank;
            c->v[0] = v[0]; c->v[1] = v[1]; c->v[2] = v[2];
            if (quad) {
                /* copy before asking for the slot: h_push may reallocate the queue and invalidate c */
                HCmd tmp = *c;
                HCmd *c2 = h_push(g, HC_TRI);
                *c2 = tmp;
                c2->v[0] = v[1]; c2->v[1] = v[2]; c2->v[2] = v[3];
            }
        }
    }
}

int dw_gpu_trace;
static void lines(Gpu *g, const uint32_t *w, int n)
{
    uint32_t cmd = w[0] >> 24;
    int gour = (cmd >> 4) & 1, polyline = (cmd >> 3) & 1, semi = (cmd >> 1) & 1;
    int idx = 1;
    uint32_t col = w[0] & 0xFFFFFF;
    Vtx a, b;
    int have = 0;

    while (idx < n) {
        uint32_t xy;
        Vtx cur;
        if (have && gour) { col = w[idx++] & 0xFFFFFF; if (idx >= n) break; }
        xy = w[idx++];
        if (polyline && have && (xy & 0xF000F000u) == 0x50005000u) break;
        cur.x = s11((int)(xy & 0xFFFF)) + g->ofs_x;
        cur.y = s11((int)(xy >> 16)) + g->ofs_y;
        cur.r = (int)(col & 0xFF); cur.g = (int)((col >> 8) & 0xFF); cur.b = (int)((col >> 16) & 0xFF);
        cur.u = cur.v = 0; cur.hp = 0; cur.id = 0;
        if (g->hv && dw_pgxp_draw && dw_pgxp_lookup_id(&w[idx - 1], xy, &cur.fx, &cur.fy, &cur.fz, &cur.id)) {
            cur.fx += (float)g->ofs_x; cur.fy += (float)g->ofs_y; cur.hp = 1;
        }
        cur.id = 0;
        if (have) {
            b = cur;
            if (dw_gpu_trace) fprintf(stderr, "[gpu] linha cmd %02X (%d,%d)-(%d,%d) cor %06X n=%d\n", cmd, a.x, a.y, b.x, b.y, col, n);
            line(g, a, b, semi);
            if (g->hv) { HCmd *c = h_push(g, HC_LINE); c->hud = (uint8_t)(g->wsb && (dw_hud_cur == 2 || dw_hud_cur == 4)); c->semi = (uint8_t)semi; c->v[0] = a; c->v[1] = b; }
            a = b;
        }
        else { a = cur; have = 1; }
        if (!polyline && have && idx >= n) break;
    }
}

static void rect(Gpu *g, const uint32_t *w, int n)
{
    uint32_t cmd = w[0] >> 24;
    int tex = (cmd >> 2) & 1, semi = (cmd >> 1) & 1, raw = cmd & 1, size = (cmd >> 3) & 3;
    int idx = 1, rw, rh, x, y, u0 = 0, v0 = 0, clutx = 0, cluty = 0, i, j;
    uint32_t col = w[0] & 0xFFFFFF;
    int r = (int)(col & 0xFF), gr = (int)((col >> 8) & 0xFF), b = (int)((col >> 16) & 0xFF);

    if (idx >= n) return;
    x = s11((int)(w[idx] & 0xFFFF)) + g->ofs_x;
    y = s11((int)(w[idx] >> 16)) + g->ofs_y;
    idx++;
    if (tex) {
        if (idx >= n) return;
        u0 = (int)(w[idx] & 0xFF); v0 = (int)((w[idx] >> 8) & 0xFF);
        clutx = (int)((w[idx] >> 16) & 0x3F) * 16; cluty = (int)((w[idx] >> 22) & 0x1FF);
        idx++;
    }
    if (size == 0) {
        if (idx >= n) return;
        rw = (int)(w[idx] & 0x3FF); rh = (int)((w[idx] >> 16) & 0x1FF);
    } else {
        rw = rh = size == 1 ? 1 : size == 2 ? 8 : 16;
    }
    for (j = 0; j < rh; j++) {
        for (i = 0; i < rw; i++) {
            int texel = 0;
            if (tex) {
                texel = fetch_tex(g, u0 + i, v0 + j, clutx, cluty);
                if (texel == 0) continue;
            }
            put(g, x + i, y + j, r, gr, b, tex, texel, semi, raw);
        }
    }
    if (g->hv) {
        HCmd *c = h_push(g, HC_RECT);
        float fx, fy, fz;
        uint32_t id;
        c->x = x; c->y = y; c->rfx = (float)x; c->rfy = (float)y;
        if (dw_pgxp_draw && dw_pgxp_lookup_id(&w[1], w[1], &fx, &fy, &fz, &id) && fz < 0) { c->rfx = fx + (float)g->ofs_x; c->rfy = fy + (float)g->ofs_y; }
        if (g->wsb && dw_hud_cur) {
            int d = (dw_hud_cur == 1 || dw_hud_cur == -1) ? dw_hud_cur * g->ws_m : 0;
            c->hud = dw_hud_cur == 4 ? 2 : 1; c->x += d; c->rfx += (float)d;
        }
        c->w = rw; c->h = rh; c->u0 = u0; c->v0 = v0; c->tex = (uint8_t)tex; c->semi = (uint8_t)semi;
        c->raw = (uint8_t)raw; c->clutx = clutx; c->cluty = cluty; c->r = r; c->gr = gr; c->b = b;
        if ((dw_hz_frac[0] != 0 || dw_hz_frac[1] != 0) && tex
            && ((g->tp_x >= 768 && cluty == 480 && rw >= 120 && rh >= 120)
                || (g->tp_y == 0 && g->tp_x >= 384 && cluty >= 468 && cluty <= 500))) {
            /* Horizon 60 fps: scenery at the camera's fractional position */
            c->rfx -= dw_hz_frac[0]; c->rfy -= dw_hz_frac[1];
        }
    }
}

/* how many words the GP0 command in w[0] takes (at most n) */
/* a frame that was built but will not be drawn */
void dw_gpu_frame_dropped(void)
{
    extern uint32_t dw_pgxp_frame, dw_pgxp_pass;
    ws_ntiles = 0; hud_n = 0;
    dw_pgxp_frame += 4; dw_pgxp_pass += 2;
}

static int gp0_cmd_words(const uint32_t *w, int n)
{
    uint32_t cmd = w[0] >> 24;
    int k;
    if (cmd == 0x02) k = 3;
    else if (cmd >= 0x20 && cmd <= 0x3F) {
        int nv = (cmd & 0x08) ? 4 : 3, tex = (cmd >> 2) & 1, gour = (cmd >> 4) & 1;
        k = 1 + nv * (1 + tex) + (gour ? nv - 1 : 0);
    } else if (cmd >= 0x40 && cmd <= 0x5F) {
        int gour = (cmd >> 4) & 1;
        if (cmd & 0x08) {                      /* polyline: up to the 0x5xxx5xxx terminator */
            int i = 1, nvtx = 0;
            for (;;) {
                if (nvtx && gour) {               /* colour of the next vertex (or terminator) */
                    if (i >= n) break;
                    if (nvtx >= 2 && (w[i] & 0xF000F000u) == 0x50005000u) { i++; break; }
                    i++;
                }
                if (i >= n) break;
                if (nvtx >= 2 && (w[i] & 0xF000F000u) == 0x50005000u) { i++; break; }
                i++; nvtx++;
            }
            k = i;
        } else k = gour ? 4 : 3;
    } else if (cmd >= 0x60 && cmd <= 0x7F) k = 2 + ((cmd >> 2) & 1) + (((cmd >> 3) & 3) == 0);
    else if (cmd >= 0x80 && cmd <= 0x9F) k = 4;
    else if (cmd >= 0xA0 && cmd <= 0xBF) {
        if (n < 3) return n;
        k = 3 + (int)(((((w[2] & 0xFFFF) - 1) & 0x3FF) + 1) * ((((w[2] >> 16) - 1) & 0x1FF) + 1) + 1) / 2;
    } else if (cmd >= 0xC0 && cmd <= 0xDF) k = 3;
    else k = 1;
    return k > n ? n : k;
}

static void gp0_one(Gpu *g, const uint32_t *w, int n);

/* one packet may carry several commands in a row (e.g. GsSortBoxFill = E1 + TILE) */
int dw_gp0_words(const uint32_t *w, int n) { return gp0_cmd_words(w, n); }

void gpu_gp0(Gpu *g, const uint32_t *w, int n)
{
    while (n > 0) {
        int k = gp0_cmd_words(w, n);
        if (ggl_on) {   /* drawing in the original VRAM: the copy on the card must be updated */
            unsigned op = w[0] >> 24;
            if (op >= 0x20 && op < 0x80) ggl_dirty(g->clip_x1, g->clip_y1, g->clip_x2 - g->clip_x1 + 1, g->clip_y2 - g->clip_y1 + 1);
        }
        gp0_one(g, w, k);
        w += k; n -= k;
    }
}

static void gp0_one(Gpu *g, const uint32_t *w, int n)
{
    uint32_t cmd;
    if (n <= 0) return;
    cmd = w[0] >> 24;

    if (cmd == 0x00 || cmd == 0x01) return;
    if (cmd == 0x02) { /* fill rectangle: ignores the draw area and offset */
        int x, y, fw, fh;
        if (n < 3) return;
        x = (int)(w[1] & 0x3F0);
        y = (int)((w[1] >> 16) & 0x1FF);
        fw = (int)(((w[2] & 0x3FF) + 0xF) & ~0xFu);
        fh = (int)((w[2] >> 16) & 0x1FF);
        gpu_fill_rect(g, x, y, fw, fh, (uint8_t)(w[0] & 0xFF), (uint8_t)((w[0] >> 8) & 0xFF), (uint8_t)((w[0] >> 16) & 0xFF));
        g->prims_drawn++;
    } else if (cmd == 0x1F) {
        gpu_picture(g, (int)(w[0] & 0xFFFFFF)); g->prims_drawn++;
    } else if (cmd >= 0x20 && cmd <= 0x3F) {
        poly(g, w, n); g->prims_drawn++;
    } else if (cmd >= 0x40 && cmd <= 0x5F) {
        lines(g, w, n); g->prims_drawn++;
    } else if (cmd >= 0x60 && cmd <= 0x7F) {
        rect(g, w, n); g->prims_drawn++;
    } else if (cmd == 0x80) {
        if (n < 4) return;
        gpu_move_image(g, (int)(w[1] & 0x3FF), (int)((w[1] >> 16) & 0x1FF),
                       (int)(w[2] & 0x3FF), (int)((w[2] >> 16) & 0x1FF),
                       (int)(((w[3] & 0xFFFF) - 1) & 0x3FF) + 1, (int)((((w[3] >> 16) & 0xFFFF) - 1) & 0x1FF) + 1);
    } else if (cmd == 0xA0) { /* CPU -> VRAM: data words right after the header */
        int x, y, iw, ih, avail;
        if (n < 3) return;
        x = (int)(w[1] & 0x3FF); y = (int)((w[1] >> 16) & 0x1FF);
        iw = (int)((((w[2] & 0xFFFF) - 1) & 0x3FF) + 1);
        ih = (int)(((((w[2] >> 16) & 0xFFFF) - 1) & 0x1FF) + 1);
        avail = (n - 3) * 2;                      /* pixels disponiveis no pacote */
        if (avail > iw * ih) avail = iw * ih;
        {
            const uint16_t *src = (const uint16_t *)(const void *)(w + 3);
            int i;
            for (i = 0; i < avail; i++)
                g->vram[(y + i / iw) & (GPU_VRAM_H - 1)][(x + i % iw) & (GPU_VRAM_W - 1)] = src[i];
        }
    } else if (cmd == 0xE1) {
        set_texpage(g, w[0] & 0x1FF);
        g->dither = (int)((w[0] >> 9) & 1);
    } else if (cmd == 0xE2) {
        g->tw_mask_x = (int)(w[0] & 0x1F); g->tw_mask_y = (int)((w[0] >> 5) & 0x1F);
        g->tw_off_x = (int)((w[0] >> 10) & 0x1F); g->tw_off_y = (int)((w[0] >> 15) & 0x1F);
    } else if (cmd == 0xE3) {
        g->clip_x1 = (int)(w[0] & 0x3FF); g->clip_y1 = (int)((w[0] >> 10) & 0x3FF);
    } else if (cmd == 0xE4) {
        g->clip_x2 = (int)(w[0] & 0x3FF); g->clip_y2 = (int)((w[0] >> 10) & 0x3FF);
    } else if (cmd == 0xE5) {
        g->ofs_x = s11((int)(w[0] & 0x7FF)); g->ofs_y = s11((int)((w[0] >> 11) & 0x7FF));
    } else if (cmd == 0xE6) {
        g->set_mask = (int)(w[0] & 1); g->check_mask = (int)((w[0] >> 1) & 1);
    } else {
        g->prims_unknown++;
    }
}

/* ---------- exibicao ---------- */
static uint32_t rgb_lut[32768];
static uint32_t rgb15_to_rgba_slow(uint16_t p);
static uint32_t rgb15_to_rgba(uint16_t p)
{
    if (!rgb_lut[1]) { int i; for (i = 0; i < 32768; i++) rgb_lut[i] = rgb15_to_rgba_slow((uint16_t)i); }
    return rgb_lut[p & 0x7FFF];
}
static uint32_t rgb15_to_rgba_slow(uint16_t p)
{
    uint32_t r = p & 31, gg = (p >> 5) & 31, b = (p >> 10) & 31;
    r = (r << 3) | (r >> 2); gg = (gg << 3) | (gg >> 2); b = (b << 3) | (b >> 2);
    return r | (gg << 8) | (b << 16) | 0xFF000000u;
}

void gpu_display_rgba(const Gpu *g, uint32_t *out, int max_w, int max_h, int *w, int *h)
{
    int ww = imin(g->disp_w, max_w), hh = imin(g->disp_h, max_h), x, y;
    if (g->hv && !g->disp_rgb24 && g->disp_enabled) {      /* higher internal resolution */
        int S;
        gpu_hflush((Gpu *)g);
        if (ggl_on && ggl_read_display(g, out, max_w, max_h, w, h)) return;
        S = g->hs;
        {
        int ex = (g->wsb && g->disp_x == WS_X0 && g->disp_w == WS_W && g->disp_y >= 0 && g->disp_y + g->disp_h <= WS_H) ? g->ws_m : 0;
        int W = imin((g->disp_w + 2 * ex) * S, max_w), H = imin(g->disp_h * S, max_h);
        *w = W; *h = H;
        gpu_display_aspect = (4.0f / 3.0f) * (float)(g->disp_w + 2 * ex) / (float)g->disp_w;
        for (y = 0; y < H; y++) {
            int X0 = (g->disp_x - ex) * S;
            if (ex) {
                const uint16_t *row = hvp(g, X0, g->disp_y * S + y);
                uint32_t *o = &out[y * W];
                for (x = 0; x < W; x++) o[x] = rgb15_to_rgba(row[x]);
                continue;
            }
            if (X0 + W <= GPU_VRAM_W * S) {          /* row without wrapping: direct pointer */
                const uint16_t *row = hvp(g, X0, g->disp_y * S + y);
                uint32_t *o = &out[y * W];
                for (x = 0; x < W; x++) o[x] = rgb15_to_rgba(row[x]);
            } else
                for (x = 0; x < W; x++)
                    out[y * W + x] = rgb15_to_rgba(HV(g, X0 + x, g->disp_y * S + y));
        }
        return;
        }
    }
    *w = ww; *h = hh;
    gpu_display_aspect = 4.0f / 3.0f;
    for (y = 0; y < hh; y++) {
        const uint16_t *row = g->vram[(g->disp_y + y) & 511];
        for (x = 0; x < ww; x++) {
            if (!g->disp_enabled) { out[y * ww + x] = 0xFF000000u; continue; }
            if (!g->disp_rgb24) {
                out[y * ww + x] = rgb15_to_rgba(row[(g->disp_x + x) & 1023]);
            } else {
                int k = x * 3, i;
                uint32_t c[3];
                for (i = 0; i < 3; i++) {
                    uint16_t wd = row[(g->disp_x + ((k + i) >> 1)) & 1023];
                    c[i] = ((k + i) & 1) ? (wd >> 8) : (wd & 0xFF);
                }
                out[y * ww + x] = c[0] | (c[1] << 8) | (c[2] << 16) | 0xFF000000u;
            }
        }
    }
}
