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
    memset(g, 0, sizeof(*g));
    g->clip_x2 = GPU_VRAM_W - 1;
    g->clip_y2 = GPU_VRAM_H - 1;
    g->disp_w = 320;
    g->disp_h = 240;
    g->disp_enabled = 1;
}

/* ---------- VRAM ---------- */
void gpu_load_image(Gpu *g, int x, int y, int w, int h, const uint16_t *src)
{
    int i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            g->vram[(y + j) & (GPU_VRAM_H - 1)][(x + i) & (GPU_VRAM_W - 1)] = src[j * w + i];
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
    gpu_store_image(g, sx, sy, w, h, tmp);
    gpu_load_image(g, dx, dy, w, h, tmp);
    free(tmp);
}

void gpu_fill_rect(Gpu *g, int x, int y, int w, int h, uint8_t r, uint8_t gr, uint8_t b)
{
    uint16_t c = gpu_rgb15(r, gr, b);
    int i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            g->vram[(y + j) & (GPU_VRAM_H - 1)][(x + i) & (GPU_VRAM_W - 1)] = c;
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
            line(g, a, b, semi); a = b;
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
static uint32_t rgb15_to_rgba(uint16_t p)
{
    uint32_t r = p & 31, gg = (p >> 5) & 31, b = (p >> 10) & 31;
    r = (r << 3) | (r >> 2); gg = (gg << 3) | (gg >> 2); b = (b << 3) | (b >> 2);
    return r | (gg << 8) | (b << 16) | 0xFF000000u;
}

void gpu_display_rgba(const Gpu *g, uint32_t *out, int max_w, int max_h, int *w, int *h)
{
    int ww = imin(g->disp_w, max_w), hh = imin(g->disp_h, max_h), x, y;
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
