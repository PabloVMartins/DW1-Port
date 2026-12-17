#include <stdio.h>
#include "gpu.h"

#include <stdlib.h>
#include <string.h>

Gpu dw_gpu;

typedef struct { int x, y, r, g, b, u, v; } Vtx;

static int s11(int v) { return (int)((uint32_t)v << 21) >> 21; }
static int imin(int a, int b) { return a < b ? a : b; }
static int imax(int a, int b) { return a > b ? a : b; }

void gpu_reset(Gpu *g)
{
    int hs = g->hs;
    uint16_t *hv = g->hv;
    memset(g, 0, sizeof(*g));
    g->hs = hs; g->hv = hv;
    g->clip_x2 = GPU_VRAM_W - 1;
    g->clip_y2 = GPU_VRAM_H - 1;
    g->disp_w = 320;
    g->disp_h = 240;
    g->disp_enabled = 1;
}

/* ---------- VRAM ---------- */
static void h_from_native(Gpu *g, int x, int y, int w, int h);

void gpu_load_image(Gpu *g, int x, int y, int w, int h, const uint16_t *src)
{
    int i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            g->vram[(y + j) & (GPU_VRAM_H - 1)][(x + i) & (GPU_VRAM_W - 1)] = src[j * w + i];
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
    {   /* copia na VRAM original e, preservando o detalhe, na de alta resolucao */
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
        uint16_t *t2 = (uint16_t *)malloc((size_t)w * h * S * S * 2);
        if (!t2) { h_from_native(g, dx, dy, w, h); return; }
        for (j = 0; j < h * S; j++)
            for (i = 0; i < w * S; i++)
                t2[j * w * S + i] = g->hv[((sy * S + j) & (HH - 1)) * HW + ((sx * S + i) & (HW - 1))];
        for (j = 0; j < h * S; j++)
            for (i = 0; i < w * S; i++)
                g->hv[((dy * S + j) & (HH - 1)) * HW + ((dx * S + i) & (HW - 1))] = t2[j * w * S + i];
        free(t2);
    }
}

void gpu_fill_rect(Gpu *g, int x, int y, int w, int h, uint8_t r, uint8_t gr, uint8_t b)
{
    uint16_t c = gpu_rgb15(r, gr, b);
    int i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            g->vram[(y + j) & (GPU_VRAM_H - 1)][(x + i) & (GPU_VRAM_W - 1)] = c;
    if (g->hv) h_from_native(g, x, y, w, h);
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

/* Escreve um pixel ja com cor (r,g,b 0..255) e, se istex, o texel de 16 bits (nunca 0). */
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

/* aresta (p0->p1) e "superior ou esquerda" para triangulo de area positiva */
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
                if (texel == 0) continue; /* totalmente transparente */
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

/* ================= resolucao interna maior =================
   Cada pixel da VRAM original vira um bloco hs x hs em g->hv. Os vertices sao multiplicados
   por hs e as amostras ficam nos cantos dos subpixels: o subpixel (x*hs, y*hs) coincide com o
   pixel (x, y) original. Cores e coordenadas de textura sao interpoladas por subpixel
   (planos incrementais); as texturas vem sempre da VRAM original. */
/* posicao na VRAM grande, dando a volta nas bordas (3x nao e potencia de 2: usa resto) */
static inline uint16_t *hvp(const Gpu *g, int X, int Y)
{
    int W = GPU_VRAM_W * g->hs, H = GPU_VRAM_H * g->hs;
    if (g->hs & (g->hs - 1)) { X %= W; if (X < 0) X += W; Y %= H; if (Y < 0) Y += H; }
    else { X &= W - 1; Y &= H - 1; }
    return &g->hv[(size_t)Y * (size_t)W + (size_t)X];
}
#define HV(g, X, Y) (*hvp((g), (X), (Y)))

static void h_from_native(Gpu *g, int x, int y, int w, int h)
{
    int S = g->hs, i, j, a, b;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++) {
            uint16_t c = g->vram[(y + j) & (GPU_VRAM_H - 1)][(x + i) & (GPU_VRAM_W - 1)];
            for (b = 0; b < S; b++)
                for (a = 0; a < S; a++) HV(g, (x + i) * S + a, (y + j) * S + b) = c;
        }
}

void gpu_set_scale(Gpu *g, int s)
{
    if (s < 1) s = 1;
    if (s > 4) s = 4;
    free(g->hv);
    g->hv = NULL;
    g->hs = 1;
    if (s == 1) return;
    g->hv = (uint16_t *)malloc((size_t)GPU_VRAM_W * s * GPU_VRAM_H * s * 2);
    if (!g->hv) return;
    g->hs = s;
    h_from_native(g, 0, 0, GPU_VRAM_W, GPU_VRAM_H);
}

static void h_put(Gpu *g, int X, int Y, int r, int gr, int b, int istex, int texel, int semi, int raw)
{
    uint16_t *p = &HV(g, X, Y), back = *p;
    int cr, cg, cb, stp = 0, doblend = semi;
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
    *p = (uint16_t)(cr | (cg << 5) | (cb << 10) | (((stp | g->set_mask) & 1) << 15));
}

static void h_tri(Gpu *g, Vtx a, Vtx b, Vtx c, int tex, int semi, int raw, int clutx, int cluty)
{
    int S = g->hs, minx, maxx, miny, maxy, x, y, tl0, tl1, tl2;
    int64_t area, e0r, e1r, e2r, d0x, d1x, d2x, d0y, d1y, d2y;
    double ia, A[5], dAx[5], dAy[5], row[5];
    int k;
    if (abs(a.x - b.x) > 1023 || abs(b.x - c.x) > 1023 || abs(a.x - c.x) > 1023) return;
    if (abs(a.y - b.y) > 511 || abs(b.y - c.y) > 511 || abs(a.y - c.y) > 511) return;
    a.x *= S; a.y *= S; b.x *= S; b.y *= S; c.x *= S; c.y *= S;
    area = edge(a.x, a.y, b.x, b.y, c.x, c.y);
    if (area == 0) return;
    if (area < 0) { Vtx t = b; b = c; c = t; area = -area; }
    minx = imax(imin(a.x, imin(b.x, c.x)), g->clip_x1 * S);
    maxx = imin(imax(a.x, imax(b.x, c.x)), g->clip_x2 * S + S - 1);
    miny = imax(imin(a.y, imin(b.y, c.y)), g->clip_y1 * S);
    maxy = imin(imax(a.y, imax(b.y, c.y)), g->clip_y2 * S + S - 1);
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
    /* planos dos atributos (r, g, b, u, v) */
    ia = 1.0 / (double)area;
    {
        int va[5] = { a.r, a.g, a.b, a.u, a.v }, vb[5] = { b.r, b.g, b.b, b.u, b.v }, vc[5] = { c.r, c.g, c.b, c.u, c.v };
        for (k = 0; k < 5; k++) {
            A[k] = ((double)e0r * va[k] + (double)e1r * vb[k] + (double)e2r * vc[k]) * ia;
            dAx[k] = ((double)d0x * va[k] + (double)d1x * vb[k] + (double)d2x * vc[k]) * ia;
            dAy[k] = ((double)d0y * va[k] + (double)d1y * vb[k] + (double)d2y * vc[k]) * ia;
        }
    }
    {
        int gour = !(a.r == b.r && b.r == c.r && a.g == b.g && b.g == c.g && a.b == b.b && b.b == c.b);
        int cr = a.r, cg = a.g, cb = a.b;
        for (y = miny; y <= maxy; y++) {
            /* trecho [xs, xe] da linha onde as tres arestas sao >= 0 */
            int64_t ee[3] = { e0r, e1r, e2r }, dd[3] = { d0x, d1x, d2x };
            int xs = minx, xe = maxx, n0;
            for (k = 0; k < 3 && xs <= xe; k++) {
                if (dd[k] > 0) {            /* cresce com x: x >= minx + ceil(-e/d) */
                    if (ee[k] < 0) { int64_t t = (-ee[k] + dd[k] - 1) / dd[k]; if (minx + t > xs) xs = (int)(minx + t > maxx + 1 ? maxx + 1 : minx + t); }
                } else if (dd[k] < 0) {     /* decresce: x <= minx + floor(e/-d) */
                    if (ee[k] < 0) xe = xs - 1;
                    else { int64_t t = ee[k] / -dd[k]; if (minx + t < xe) xe = (int)(minx + t); }
                } else if (ee[k] < 0) xe = xs - 1;
            }
            /* empates exatos na borda (regra superior-esquerda): ajusta as pontas do trecho */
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
                double ru = A[3] + dAx[3] * n0, rv = A[4] + dAx[4] * n0;
                uint16_t *dst = &HV(g, xs, y);
                if (tex && !semi && !g->check_mask && !g->tw_mask_x && !g->tw_mask_y) {
                    /* caminho rapido: textura opaca (com ou sem iluminacao), leitura direta */
                    const uint16_t *clut = g->vram[cluty & 511];
                    uint16_t setm = (uint16_t)(g->set_mask ? 0x8000 : 0);
                    int depth = g->tp_depth, tpx = g->tp_x, tpy = g->tp_y;
                    int plain = raw || (!gour && cr == 0x80 && cg == 0x80 && cb == 0x80);
                    for (x = xs; x <= xe; x++, dst++) {
                        int u = (int)(ru + 1e-6) & 0xFF, v = (int)(rv + 1e-6) & 0xFF, texel;
                        const uint16_t *trow = g->vram[(tpy + v) & 511];
                        if (depth == 0) texel = clut[(clutx + ((trow[(tpx + (u >> 2)) & 1023] >> ((u & 3) * 4)) & 0xF)) & 1023];
                        else if (depth == 1) texel = clut[(clutx + ((trow[(tpx + (u >> 1)) & 1023] >> ((u & 1) * 8)) & 0xFF)) & 1023];
                        else texel = trow[(tpx + u) & 1023];
                        if (texel) {
                            if (plain) *dst = (uint16_t)(texel | setm);
                            else {
                                int mr, mg, mb, tr = texel & 31, tg = (texel >> 5) & 31, tb = (texel >> 10) & 31;
                                if (gour) { mr = (int)(rr + 1e-6); mg = (int)(rg + 1e-6); mb = (int)(rb + 1e-6); }
                                else { mr = cr; mg = cg; mb = cb; }
                                tr = (tr * mr) >> 7; if (tr > 31) tr = 31;
                                tg = (tg * mg) >> 7; if (tg > 31) tg = 31;
                                tb = (tb * mb) >> 7; if (tb > 31) tb = 31;
                                *dst = (uint16_t)(tr | (tg << 5) | (tb << 10) | (texel & 0x8000) | setm);
                            }
                        }
                        ru += dAx[3]; rv += dAx[4];
                        if (gour) { rr += dAx[0]; rg += dAx[1]; rb += dAx[2]; }
                    }
                } else {
                    for (x = xs; x <= xe; x++) {
                        int texel = 0;
                        if (tex) texel = fetch_tex(g, (int)(ru + 1e-6), (int)(rv + 1e-6), clutx, cluty);
                        if (!tex || texel) {
                            if (gour) { cr = (int)(rr + 1e-6); cg = (int)(rg + 1e-6); cb = (int)(rb + 1e-6); }
                            h_put(g, x, y, cr, cg, cb, tex, texel, semi, raw);
                        }
                        if (gour) { rr += dAx[0]; rg += dAx[1]; rb += dAx[2]; }
                        if (tex) { ru += dAx[3]; rv += dAx[4]; }
                    }
                }
            }
            e0r += d0y; e1r += d1y; e2r += d2y;
            for (k = 0; k < 5; k++) A[k] += dAy[k];
        }
    }
    (void)row;
}

static void h_block(Gpu *g, int X, int Y, int r, int gr, int b, int semi)
{
    int S = g->hs, i, j;
    for (j = 0; j < S; j++)
        for (i = 0; i < S; i++) {
            int xx = X + i, yy = Y + j;
            if (xx < g->clip_x1 * S || xx > g->clip_x2 * S + S - 1 || yy < g->clip_y1 * S || yy > g->clip_y2 * S + S - 1) continue;
            h_put(g, xx, yy, r, gr, b, 0, 0, semi, 0);
        }
}

/* linha com a mesma espessura visual do original (1 pixel = hs subpixels) */
static void h_line(Gpu *g, Vtx a, Vtx b, int semi)
{
    int S = g->hs, dx = b.x - a.x, dy = b.y - a.y, n, i, X0, Y0, last_x = 1 << 30, last_y = 1 << 30;
    if (abs(dx) > 1023 || abs(dy) > 511) return;
    n = imax(abs(dx), abs(dy)) * S;
    X0 = a.x * S; Y0 = a.y * S;
    for (i = 0; i <= n; i++) {
        int X = n ? X0 + (dx * S * i + (dx >= 0 ? n / 2 : -n / 2)) / n : X0;
        int Y = n ? Y0 + (dy * S * i + (dy >= 0 ? n / 2 : -n / 2)) / n : Y0;
        int r = n ? a.r + (b.r - a.r) * i / n : a.r;
        int gr = n ? a.g + (b.g - a.g) * i / n : a.g;
        int bl = n ? a.b + (b.b - a.b) * i / n : a.b;
        if (X == last_x && Y == last_y) continue;
        if (semi && (i % S) && i != n) continue;   /* semitransparente: um bloco por pixel original */
        h_block(g, X, Y, r, gr, bl, semi);
        last_x = X; last_y = Y;
    }
}

static void h_rect(Gpu *g, int x, int y, int rw, int rh, int u0, int v0, int tex, int semi, int raw,
                   int clutx, int cluty, int r, int gr, int b)
{
    int S = g->hs, X, Y, X0 = x * S, Y0 = y * S;
    int cx1 = g->clip_x1 * S, cx2 = g->clip_x2 * S + S - 1, cy1 = g->clip_y1 * S, cy2 = g->clip_y2 * S + S - 1;
    for (Y = imax(Y0, cy1); Y < imin(Y0 + rh * S, cy2 + 1); Y++)
        for (X = imax(X0, cx1); X < imin(X0 + rw * S, cx2 + 1); X++) {
            int texel = 0;
            if (tex) {
                texel = fetch_tex(g, u0 + (X - X0) / S, v0 + (Y - Y0) / S, clutx, cluty);
                if (texel == 0) continue;
            }
            h_put(g, X, Y, r, gr, b, tex, texel, semi, raw);
        }
}

/* ---------- decodificacao de pacotes ---------- */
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
    uint32_t col = w[0] & 0xFFFFFF;

    for (k = 0; k < nv; k++) {
        uint32_t xy, tc = 0;
        if (k > 0 && gour) { if (idx >= n) return; col = w[idx++] & 0xFFFFFF; }
        if (idx >= n) return;
        xy = w[idx++];
        if (tex) { if (idx >= n) return; tc = w[idx++]; }
        v[k].x = s11((int)(xy & 0xFFFF)) + g->ofs_x;
        v[k].y = s11((int)(xy >> 16)) + g->ofs_y;
        v[k].r = (int)(col & 0xFF); v[k].g = (int)((col >> 8) & 0xFF); v[k].b = (int)((col >> 16) & 0xFF);
        v[k].u = (int)(tc & 0xFF); v[k].v = (int)((tc >> 8) & 0xFF);
        if (tex && k == 0) { clutx = (int)((tc >> 16) & 0x3F) * 16; cluty = (int)((tc >> 22) & 0x1FF); }
        if (tex && k == 1) set_texpage(g, tc >> 16);
    }
    tri(g, v[0], v[1], v[2], tex, semi, raw, clutx, cluty);
    if (quad) tri(g, v[1], v[2], v[3], tex, semi, raw, clutx, cluty);
    if (g->hv) {
        h_tri(g, v[0], v[1], v[2], tex, semi, raw, clutx, cluty);
        if (quad) h_tri(g, v[1], v[2], v[3], tex, semi, raw, clutx, cluty);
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
        cur.u = cur.v = 0;
        if (have) {
            b = cur;
            if (dw_gpu_trace) fprintf(stderr, "[gpu] linha cmd %02X (%d,%d)-(%d,%d) cor %06X n=%d\n", cmd, a.x, a.y, b.x, b.y, col, n);
            line(g, a, b, semi);
            if (g->hv) h_line(g, a, b, semi);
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
    }    if (g->hv) h_rect(g, x, y, rw, rh, u0, v0, tex, semi, raw, clutx, cluty, r, gr, b);
}

/* quantas palavras o comando GP0 em w[0] ocupa (no maximo n) */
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
        if (cmd & 0x08) {                      /* polilinha: ate o terminador 0x5xxx5xxx */
            int i = 1, nvtx = 0;
            for (;;) {
                if (nvtx && gour) {               /* cor do proximo vertice (ou terminador) */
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

/* um pacote pode trazer varios comandos seguidos (ex.: GsSortBoxFill = E1 + TILE) */
void gpu_gp0(Gpu *g, const uint32_t *w, int n)
{
    while (n > 0) {
        int k = gp0_cmd_words(w, n);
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
    if (cmd == 0x02) { /* preencher retangulo: ignora area de desenho e deslocamento */
        int x, y, fw, fh;
        if (n < 3) return;
        x = (int)(w[1] & 0x3F0);
        y = (int)((w[1] >> 16) & 0x1FF);
        fw = (int)(((w[2] & 0x3FF) + 0xF) & ~0xFu);
        fh = (int)((w[2] >> 16) & 0x1FF);
        gpu_fill_rect(g, x, y, fw, fh, (uint8_t)(w[0] & 0xFF), (uint8_t)((w[0] >> 8) & 0xFF), (uint8_t)((w[0] >> 16) & 0xFF));
        g->prims_drawn++;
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
    } else if (cmd == 0xA0) { /* CPU -> VRAM: palavras de dados logo depois do cabecalho */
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
    if (g->hv && !g->disp_rgb24 && g->disp_enabled) {      /* resolucao interna maior */
        int S = g->hs, W = imin(g->disp_w * S, max_w), H = imin(g->disp_h * S, max_h);
        *w = W; *h = H;
        for (y = 0; y < H; y++)
            for (x = 0; x < W; x++)
                out[y * W + x] = rgb15_to_rgba(HV(g, g->disp_x * S + x, g->disp_y * S + y));
        return;
    }
    *w = ww; *h = hh;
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
