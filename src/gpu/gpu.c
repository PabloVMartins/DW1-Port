#include <stdio.h>
#include "gpu.h"
#include "../gte/gte.h"
#include <math.h>

#include <stdlib.h>
#include <string.h>

Gpu dw_gpu;
long dw_pgxp_cnt[2];   /* depuracao: vertices de poligono / com posicao precisa */

typedef struct { int x, y, r, g, b, u, v; int hp; float fx, fy, fz; uint32_t id; } Vtx;  /* id: identidade do vertice (interpolacao) */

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
float dw_hz_frac[4];   /* fracao da camera interpolada do Horizon (patch 0007): fundo x,y, mundo 3D x,y */
/* variaveis de ambiente de depuracao: lidas uma vez (getenv no Windows e lento) */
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
/* desenho na placa de video (gpu_gl.inc) */
extern int ggl_on;
static void ggl_from_native(Gpu *g, int x, int y, int w, int h);
static void ggl_move(Gpu *g, int sx, int sy, int dx, int dy, int w, int h);
static void ggl_fill_margins(Gpu *g, int y, int h, uint16_t c);
static void ggl_dirty(int x, int y, int w, int h);
static int ggl_read_display(const Gpu *g, uint32_t *out, int max_w, int max_h, int *w, int *h);
static void ggl_setup(int S, int M);
int ggl_is_ready(void);
static inline uint16_t *hvp(const Gpu *g, int X, int Y);
#define HV(g, X, Y) (*hvp((g), (X), (Y)))
#define WS_X0 0      /* area de tela do jogo na VRAM (dois buffers de 320x240 empilhados) */
#define WS_W 320
#define WS_H 480
static uint16_t *hv_run(const Gpu *g, int X, int Y, int n);
void gpu_interp_note_fill(Gpu *g, int x, int y, int w, int h, uint16_t col);
void gpu_interp_note_write(Gpu *g, int x, int y, int w, int h);

void gpu_load_image(Gpu *g, int x, int y, int w, int h, const uint16_t *src)
{
    int i, j;
    for (j = 0; j < h; j++)
        for (i = 0; i < w; i++)
            g->vram[(y + j) & (GPU_VRAM_H - 1)][(x + i) & (GPU_VRAM_W - 1)] = src[j * w + i];
    if (g->hv) { h_from_native(g, x, y, w, h); gpu_interp_note_write(g, x, y, w, h); }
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
        gpu_interp_note_write(g, dx, dy, w, h);
    }
}

/* ---- widescreen: interface presa as bordas (relogio, barras, HUD da batalha) ----
   O codigo do jogo marca (patch 0011) o trecho da area de pacotes em que monta essas
   primitivas; ao desenhar a lista, o que cai nesse trecho anda a margem para o lado. */
static struct { const uint8_t *a, *b; int side; } hud_r[64];
static int hud_n, hud_sp;
static struct { const uint8_t *a; int side; } hud_st[8];
int dw_hud_cur;   /* lado (-1/+1) da primitiva sendo desenhada, 0 = nenhum */
extern unsigned char *GsGetWorkBase(void);
void dw_hud_begin(int side)
{
    if (hud_sp < 8) { hud_st[hud_sp].a = GsGetWorkBase(); hud_st[hud_sp].side = side; }
    hud_sp++;
}
void dw_hud_end(void)
{
    if (hud_sp <= 0) return;
    hud_sp--;
    if (hud_sp < 8 && hud_n < 64) {
        hud_r[hud_n].a = hud_st[hud_sp].a; hud_r[hud_n].b = GsGetWorkBase(); hud_r[hud_n].side = hud_st[hud_sp].side;
        if (hud_r[hud_n].b > hud_r[hud_n].a) hud_n++;
    }
}
/* chamado pelo DrawOTag para cada pacote; os trechos internos foram gravados antes */
void dw_hud_packet(const void *p)
{
    int i;
    dw_hud_cur = 0;
    for (i = 0; i < hud_n; i++)
        if ((const uint8_t *)p >= hud_r[i].a && (const uint8_t *)p < hud_r[i].b) { dw_hud_cur = hud_r[i].side; return; }
}
void dw_hud_frame_end(void) { hud_n = 0; dw_hud_cur = 0; }

/* ---- widescreen: ladrilhos de mapa das margens (vindos do patch do map.c) ---- */
typedef struct { const uint8_t *img; int black, x, y; } WsTile;
static WsTile ws_tiles[64];
static int ws_ntiles;
void dw_ws_dbg(int a, int b, int c) { if (dbg_env("DW_WS_STAT")) fprintf(stderr, "[ws] camera %d lim %d margem %d\n", a, b, c); }
void dw_ws_dbg2(int a, int b, int c, int d, int e, int f) { if (dbg_env("DW_WS_STAT")) fprintf(stderr, "[ws] t %d,%d em %d,%d janela %d,%d\n", a, b, c, d, e, f); }
int dw_ws_margin_px(void) { extern Gpu dw_gpu; return dw_gpu.wsb ? dw_gpu.ws_m : 0; }
/* copia do arquivo de ladrilhos do mapa (readMapTFS, patch 0009): a imagem original fica
   num buffer geral que a batalha, a evolucao etc. reaproveitam */
static uint8_t *ws_tfs;
static const uint8_t *ws_tfs_base;
static size_t ws_tfs_len;
void dw_ws_tfs_copy(const void *buf)
{
    extern uint8_t *dw_psx_ram;
    const uint8_t *p = (const uint8_t *)buf, *end = dw_psx_ram + 0x200000;
    size_t n = (p >= dw_psx_ram && p < end) ? (size_t)(end - p) : 0;
    if (n > 0x100000) n = 0x100000;
    if (!ws_tfs) ws_tfs = (uint8_t *)malloc(0x100000);
    if (!ws_tfs || !n) { ws_tfs_len = 0; return; }
    memcpy(ws_tfs, p, n);
    ws_tfs_base = p; ws_tfs_len = n;
}
void dw_ws_tile(void *img, int black, int x, int y)
{
    if (img && ws_tfs_len) {   /* le da copia (a memoria do jogo pode ter outra coisa agora) */
        const uint8_t *q = (const uint8_t *)img;
        if (q >= ws_tfs_base && q + 128 * 128 <= ws_tfs_base + ws_tfs_len) img = ws_tfs + (q - ws_tfs_base);
    }
    if (dbg_env("DW_WS_STAT")) fprintf(stderr, "[ws] ladrilho %d,%d preto=%d\n", x, y, black);
    if (ws_ntiles < 64) { ws_tiles[ws_ntiles].img = (const uint8_t *)img; ws_tiles[ws_ntiles].black = black || !img; ws_tiles[ws_ntiles].x = x; ws_tiles[ws_ntiles].y = y; ws_ntiles++; }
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
            /* limpeza da tela inteira: limpa tambem as margens do widescreen */
            int S = g->hs, M = g->ws_m, X, Y;
            if (ggl_on) ggl_fill_margins(g, y, h, c);
            else
            for (Y = y * S; Y < (y + h) * S; Y++) {
                for (X = (WS_X0 - M) * S; X < WS_X0 * S; X++) HV(g, X, Y) = c;
                for (X = (WS_X0 + WS_W) * S; X < (WS_X0 + WS_W + M) * S; X++) HV(g, X, Y) = c;
            }
        }
        gpu_interp_note_fill(g, x, y, w, h, c);
        /* a limpeza e o primeiro comando do quadro (fica na tabela de ordenacao, depois do
           renderMap): os ladrilhos das margens entram logo depois dela */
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
   (planos incrementais); as texturas vem sempre da VRAM original.
   Os comandos de alta resolucao entram numa fila (com o estado da GPU no momento) e sao
   executados em lote por varias threads, cada uma numa faixa de linhas: como cada faixa
   executa todos os comandos na ordem, o resultado e identico ao sequencial. O lote e
   executado antes de qualquer transferencia na VRAM e antes de mostrar a imagem. */
#include <pthread.h>

typedef struct {
    int clip_x1, clip_y1, clip_x2, clip_y2;
    int tp_x, tp_y, tp_abr, tp_depth;
    int tw_mask_x, tw_mask_y, tw_off_x, tw_off_y;
    int set_mask, check_mask;
} HState;
typedef struct { const Gpu *g; HState st; int y0, y1; } HCtx;

/* posicao na VRAM grande, dando a volta nas bordas (3x nao e potencia de 2: usa resto) */
int gpu_ws_margin;
float gpu_display_aspect = 4.0f / 3.0f;
/* copias de VRAM (LoadImage, MoveImage, StoreImage) usam a VRAM de verdade: as colunas
   ao lado da tela (x 320.. na VRAM, texturas) nao podem cair nas margens do widescreen,
   senao a textura enviada aparece como faixa/lixo na lateral da tela */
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
    if (area < 0) { Vtx t = b; b = c; c = t; area = -area; }
    /* com geometria precisa, poligonos opacos crescem um pouco para fechar frestas
       entre pecas que o arredondamento do original escondia */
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
    /* planos dos atributos (r, g, b, u, v) */
    ia = 1.0 / (double)area;
    /* texturas com perspectiva correta quando os tres vertices tem profundidade
       (geometria precisa): interpola u/z, v/z e 1/z */
    persp = 0;   /* perspectiva nas texturas: desligada (ficou pior no teste do usuario) */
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
    if (grow) {   /* ~0,75 subpixel para fora em cada aresta (valor da aresta = distancia * comprimento) */
        e0r += (int64_t)ceil(0.75 * sqrt((double)d0x * d0x + (double)d0y * d0y));
        e1r += (int64_t)ceil(0.75 * sqrt((double)d1x * d1x + (double)d1y * d1y));
        e2r += (int64_t)ceil(0.75 * sqrt((double)d2x * d2x + (double)d2y * d2y));
    }
    /* limites de UV do poligono: entre as amostras do original, a interpolacao pode cair no
       texel vizinho de fora da regiao (ex.: olhos/bocas trocados por MoveImage); o
       original nunca le fora do intervalo dos vertices, entao limitamos a ele */
    {
        double ulo = imin(a.u, imin(b.u, c.u)), uhi = imax(a.u, imax(b.u, c.u));
        double vlo = imin(a.v, imin(b.v, c.v)), vhi = imax(a.v, imax(b.v, c.v));
#define UCL(x) ((int)((x) < ulo ? ulo : (x) > uhi ? uhi : (x) + 1e-6))
#define VCL(x) ((int)((x) < vlo ? vlo : (x) > vhi ? vhi : (x) + 1e-6))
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
                double ru = A[3] + dAx[3] * n0, rv = A[4] + dAx[4] * n0, rq = A[5] + dAx[5] * n0;
                uint16_t *dst = hv_run(g, xs, y, xe - xs + 1);
                if (!dst) goto slow;   /* trecho atravessa a borda do buffer: pixel a pixel */
                if (tex && !semi && !st->check_mask && !st->tw_mask_x && !st->tw_mask_y) {
                    /* caminho rapido: textura opaca (com ou sem iluminacao), leitura direta */
                    const uint16_t *clut = g->vram[cluty & 511];
                    uint16_t setm = (uint16_t)(st->set_mask ? 0x8000 : 0);
                    int depth = st->tp_depth, tpx = st->tp_x, tpy = st->tp_y;
                    int plain = raw || (!gour && cr == 0x80 && cg == 0x80 && cb == 0x80);
                    /* u, v em ponto fixo 16.16 (o mesmo arredondamento da versao em double) */
                    int32_t fu = (int32_t)floor(ru * 65536.0 + 0.0655), fv = (int32_t)floor(rv * 65536.0 + 0.0655);
                    int32_t dfu = (int32_t)floor(dAx[3] * 65536.0 + 0.5), dfv = (int32_t)floor(dAx[4] * 65536.0 + 0.5);
                    int32_t flo = (int32_t)ulo << 16, fhi = (int32_t)uhi << 16, glo = (int32_t)vlo << 16, ghi = (int32_t)vhi << 16;
                    (void)rq;
                    for (x = xs; x <= xe; x++, dst++) {
                        int u = ((fu < flo ? flo : fu > fhi ? fhi : fu) >> 16) & 0xFF;
                        int v = ((fv < glo ? glo : fv > ghi ? ghi : fv) >> 16) & 0xFF, texel;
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
                        fu += dfu; fv += dfv;
                        if (gour) { rr += dAx[0]; rg += dAx[1]; rb += dAx[2]; }
                    }
                } else if (!st->tw_mask_x && !st->tw_mask_y) {
                    /* caminho rapido geral: semitransparente e/ou sem textura (fades, sombras,
                       escurecer a tela); mesmo resultado de h_fetch + h_put, sem as chamadas */
                    const uint16_t *clut = g->vram[cluty & 511];
                    uint16_t setm = (uint16_t)(st->set_mask ? 0x8000 : 0);
                    int depth = st->tp_depth, tpx = st->tp_x, tpy = st->tp_y, abr = st->tp_abr, chk = st->check_mask;
                    (void)rq;
                    for (x = xs; x <= xe; x++, dst++) {
                        int pr, pg, pb, stp = 0, doblend = semi;
                        if (gour) { cr = (int)(rr + 1e-6); cg = (int)(rg + 1e-6); cb = (int)(rb + 1e-6); }
                        if (tex) {
                            /* u, v como no caminho lento (double acumulado): sem costuras nas bordas */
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
                            if (gour) { cr = (int)(rr + 1e-6); cg = (int)(rg + 1e-6); cb = (int)(rb + 1e-6); }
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

/* linha com a mesma espessura visual do original (1 pixel = hs subpixels) */
static void h_line(const HCtx *cx, Vtx a, Vtx b, int semi)
{
    int S = cx->g->hs, dx = b.x - a.x, dy = b.y - a.y, n, i, X0, Y0, last_x = 1 << 30, last_y = 1 << 30;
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
            /* caminho rapido por linha (mesmo resultado do pixel a pixel abaixo) */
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
            if (ram) {   /* ladrilho da memoria (margem do widescreen) */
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

/* ---------- fila e threads ---------- */
enum { HC_TRI, HC_RECT, HC_LINE, HC_FILL, HC_LOAD };
typedef struct {
    uint8_t type, tex, semi, raw;
    int clutx, cluty;
    Vtx v[3];
    int x, y, w, h, u0, v0, r, gr, b;
    float rfx, rfy;        /* origem do retangulo (pode ter fracao na interpolacao) */
    const uint8_t *ram;    /* ladrilho de mapa lido da memoria (widescreen), 128x128 8 bits */
    uint8_t hud;           /* interface presa a uma borda da tela larga (pode ir para a margem) */
    int ox, oy;            /* deslocamento de desenho quando foi gravado */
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
    memset(c, 0, sizeof *c);   /* campos que o comando nao usa ficam zerados (ex.: linhas) */
    c->type = (uint8_t)type;
    c->st = h_state(g);
    c->ox = g->ofs_x; c->oy = g->ofs_y;
    return c;
}

/* widescreen: o que pode aparecer nas margens (mundo 3D, ladrilhos, camadas de tela cheia) */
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
    if (c->v[0].id || c->v[1].id || c->v[2].id) return 1;     /* projetado pelo GTE: mundo 3D */
    /* camadas do cenario (cachoeira, telhados, placas): textura nas paginas de mapa
       (x 384..1023, y 0) com paleta das linhas de mapa (468..500) */
    if (c->tex && c->st.tp_y == 0 && c->st.tp_x >= 384 && c->cluty >= 468 && c->cluty <= 500) return 1;
    w = imax(c->v[0].x, imax(c->v[1].x, c->v[2].x)) - imin(c->v[0].x, imin(c->v[1].x, c->v[2].x));
    h = imax(c->v[0].y, imax(c->v[1].y, c->v[2].y)) - imin(c->v[0].y, imin(c->v[1].y, c->v[2].y));
    if (w >= 300) return 1;                                     /* camada de tela cheia */
    return c->tex && w >= 64 && h >= 64;                        /* ladrilho de cenario */
}

static void h_run_band(Gpu *g, int band)
{
    int i, span = h_by1 - h_by0;
    HCtx cx;
    cx.g = g;
    cx.y0 = h_by0 + (int)((int64_t)span * band / h_nbands);
    cx.y1 = h_by0 + (int)((int64_t)span * (band + 1) / h_nbands);
    if (cx.y0 >= cx.y1) return;
    for (i = 0; i < hq_n; i++) {
        const HCmd *c = &hq[i];
        cx.st = c->st;
        if (g->wsb && cx.st.clip_x1 <= WS_X0 && cx.st.clip_x2 >= WS_X0 + WS_W - 1 && cx.st.clip_y1 >= 0 && cx.st.clip_y2 < WS_H
            && ws_world(c)) {
            /* desenho do mundo na tela inteira: libera as margens do widescreen (a interface
               continua cortada nos 320 do original -- o jogo esconde coisas fora da tela) */
            int bx1 = cx.st.clip_x1, bx2 = cx.st.clip_x2;
            cx.st.clip_x1 = WS_X0 - g->ws_m; cx.st.clip_x2 = WS_X0 + WS_W - 1 + g->ws_m;
            int flat = !c->tex;
            if (c->tex && c->type == HC_TRI) {
                /* textura de cor unica (o fade do jogo usa 2x2 texels): pode esticar */
                int du = imax(c->v[0].u, imax(c->v[1].u, c->v[2].u)) - imin(c->v[0].u, imin(c->v[1].u, c->v[2].u));
                int dv = imax(c->v[0].v, imax(c->v[1].v, c->v[2].v)) - imin(c->v[0].v, imin(c->v[1].v, c->v[2].v));
                flat = du <= 4 && dv <= 4;
            }
            if (flat && (c->type == HC_TRI || c->type == HC_RECT)) {
                /* camada de cor unica que cobre a largura toda (escurecer, fade): estica ate
                   as margens */
                HCmd e = *c;
                int k, mn, mx;
                if (e.type == HC_RECT) {
                    if (e.x <= bx1 && e.x + e.w > bx2) { e.x -= g->ws_m; e.rfx -= g->ws_m; e.w += 2 * g->ws_m; }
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
    if (h_nthreads > 1 || n == 1) { if (h_nthreads == 1) h_nthreads = n; return; }  /* so configura uma vez */
    for (i = 1; i < n; i++)
        if (pthread_create(&h_th[i - 1], NULL, h_worker, (void *)(intptr_t)i)) { n = i; break; }
    h_nthreads = n;
}

/* executa a fila de alta resolucao */
static void interp_record(const HCmd *c, int n);
static int interp_replaying;
extern int gpu_interp_enabled;
#include "gpu_gl.inc"

void gpu_hflush(Gpu *g)
{
    int i, S = g->hs;
    int64_t work = 0;
    if (!hq_n) return;
    if (ggl_on) { ggl_exec(g); hq_n = 0; return; }
    if (!interp_replaying) interp_record(hq, hq_n);
    /* faixa de linhas usada pelo lote (recortes dos comandos) */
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
    /* lote pequeno: acordar as threads custa mais que desenhar (no Windows, bem mais) */
    /* poucos comandos mas muita area (fade de tela cheia, titulo): vale dividir */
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

/* ponteiro para n pixels seguidos da imagem grande a partir de (X, Y), se forem
   contiguos na memoria (senao NULL: usar HV pixel a pixel) */
static uint16_t *hv_run(const Gpu *g, int X, int Y, int n)
{
    int S = g->hs, W = GPU_VRAM_W * S, H = GPU_VRAM_H * S;
    if (n <= 0 || Y < 0 || Y >= H) return NULL;
    if (g->wsb && Y >= 0 && Y < WS_H * S) {
        int M = h_vram_copy ? 0 : g->ws_m, x0 = (WS_X0 - M) * S, x1 = (WS_X0 + WS_W + M) * S;
        if (X >= x0 && X + n <= x1) return hvp(g, X, Y);
        if (X < x1 && X + n > x0) return NULL;          /* atravessa a borda do buffer largo */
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
    free(g->hv);
    g->hv = NULL;
    g->hs = 1;
    free(g->wsb); g->wsb = NULL; g->ws_m = 0;
    if (s == 1 && !gpu_interp_enabled && !gpu_ws_margin) return;
    g->hv = (uint16_t *)malloc((size_t)GPU_VRAM_W * s * GPU_VRAM_H * s * 2);
    if (!g->hv) return;
    g->hs = s;
    if (gpu_ws_margin > 0) {
        g->wsb = (uint16_t *)calloc((size_t)(WS_W + 2 * gpu_ws_margin) * s * (size_t)WS_H * s, 2);
        if (g->wsb) g->ws_m = gpu_ws_margin;
    }
    if (ggl_is_ready()) ggl_setup(s, g->ws_m);
    h_from_native(g, 0, 0, GPU_VRAM_W, GPU_VRAM_H);
}


void gpu_ws_frame_start(Gpu *g) { (void)g; }
static void ws_emit_tiles(Gpu *g)
{
    int i;
    for (i = 0; i < ws_ntiles; i++) {
        HCmd *c;
        int ax = ws_tiles[i].x + g->ofs_x - g->clip_x1, ay = ws_tiles[i].y + g->ofs_y - g->clip_y1;
        if (ax + 128 <= -g->ws_m || ax >= WS_W + g->ws_m || ay + 128 <= 0 || ay >= 240) continue;
        c = h_push(g, HC_RECT);
        c->x = ws_tiles[i].x + g->ofs_x; c->y = ws_tiles[i].y + g->ofs_y;
        c->rfx = (float)c->x - dw_hz_frac[0]; c->rfy = (float)c->y - dw_hz_frac[1];
        c->w = 128; c->h = 128; c->tex = 1; c->raw = 1;
        c->clutx = 0; c->cluty = 480;      /* paleta dos ladrilhos do mapa (GetClut(0, 480)) */
        c->ram = ws_tiles[i].black ? ws_black : ws_tiles[i].img;
    }
    ws_ntiles = 0;
}

/* ================= quadros intermediarios (60 fps suave) =================
   O jogo desenha um quadro a cada 3 vblanks (20 fps). Cada quadro tem sua lista de
   comandos de alta resolucao gravada. Durante a espera do VSync, os vblanks do meio
   mostram a lista do quadro novo com os vertices interpolados entre o quadro anterior
   e o novo (casados pela identidade do vertice vinda do GTE, ou pela assinatura da
   primitiva). A logica do jogo nao muda; so ha imagens a mais entre dois quadros. */
int gpu_interp_enabled;
typedef struct { HCmd *c; int n, cap; } HList;
static HList il_cur, il_new, il_old;     /* gravando / quadro N / quadro N-1 */
static int il_fresh;                     /* il_new acabou de chegar */
static unsigned il_gen;                  /* muda a cada par novo de quadros */
static uint16_t *il_backup;
static size_t il_backup_cap;
static int il_bx, il_by, il_bw, il_bh, il_dx, il_dy, il_active;
static uint16_t *il_vram_saved;
static int il_sx, il_sy;   /* origem da tela do quadro novo (sem margens) */

static void interp_record(const HCmd *c, int n)
{
    if (!gpu_interp_enabled || interp_replaying) return;
    if (il_cur.n + n > il_cur.cap) {
        int cap = il_cur.cap ? il_cur.cap : 4096;
        while (cap < il_cur.n + n) cap *= 2;
        if (cap > (1 << 20)) return;
        il_cur.c = (HCmd *)realloc(il_cur.c, sizeof *il_cur.c * (size_t)cap);
        il_cur.cap = cap;
    }
    memcpy(il_cur.c + il_cur.n, c, sizeof *c * (size_t)n);
    il_cur.n += n;
}

/* grava a limpeza de tela na lista do quadro (para os quadros intermediarios) */
void gpu_interp_note_fill(Gpu *g, int x, int y, int w, int h, uint16_t col)
{
    HCmd f;
    if (!gpu_interp_enabled) return;
    memset(&f, 0, sizeof f);
    f.type = HC_FILL; f.x = x; f.y = y; f.w = w; f.h = h; f.r = col;
    f.st = h_state(g); f.ox = g->ofs_x; f.oy = g->ofs_y;
    interp_record(&f, 1);
}

/* LoadImage/MoveImage durante o quadro: se cair na tela, o quadro nao pode ser
   redesenhado so com os comandos (fica sem interpolar) */
void gpu_interp_note_write(Gpu *g, int x, int y, int w, int h)
{
    HCmd f;
    if (!gpu_interp_enabled || interp_replaying) return;
    memset(&f, 0, sizeof f);
    f.type = HC_LOAD; f.x = x; f.y = y; f.w = w; f.h = h;
    f.st = h_state(g);
    interp_record(&f, 1);
}

/* copia da VRAM original no fim de cada DrawOTag: os quadros intermediarios leem as
   texturas como estavam quando o quadro foi desenhado (a logica do quadro seguinte
   pode mudar texturas -- textos, icones -- antes do VSync) */
static uint16_t *snap_cur, *snap_new;
static int snap_cur_ok, snap_new_ok;
void gpu_interp_snapshot(Gpu *g)
{
    if (!gpu_interp_enabled) return;
    if (!snap_cur) { snap_cur = malloc(sizeof g->vram); if (!snap_cur) return; }
    memcpy(snap_cur, g->vram, sizeof g->vram);
    snap_cur_ok = 1;
}

/* fim de um quadro do jogo (inicio do VSync) */
void gpu_interp_frame_end(Gpu *g)
{
    HList t;
    gpu_hflush(g);
    il_fresh = 0;
    if (!gpu_interp_enabled || il_cur.n == 0) return;
    t = il_old; il_old = il_new; il_new = il_cur; il_cur = t; il_cur.n = 0;
    { uint16_t *sw = snap_new; snap_new = snap_cur; snap_cur = sw; snap_new_ok = snap_cur_ok; snap_cur_ok = 0; }
    il_fresh = il_old.n > 0 && snap_new_ok;
    il_gen++;
}

/* identidade dos vertices sem id do GTE: assinatura da primitiva + ocorrencia */
static uint32_t mix32(uint32_t h) { h ^= h >> 16; h *= 0x7FEB352Du; h ^= h >> 15; h *= 0x846CA68Bu; h ^= h >> 16; return h; }
static uint32_t cmd_sig(const HCmd *c)
{
    uint32_t h = mix32(c->type * 0x9E3779B1u ^ ((uint32_t)c->tex << 8) ^ ((uint32_t)c->semi << 9) ^ ((uint32_t)c->raw << 10));
    if (c->type == HC_RECT) {
        h = mix32(h ^ (uint32_t)c->u0 ^ ((uint32_t)c->v0 << 8) ^ ((uint32_t)c->w << 16));
        h = mix32(h ^ (uint32_t)c->h ^ ((uint32_t)c->clutx << 10) ^ ((uint32_t)c->cluty << 17) ^ (uint32_t)(uintptr_t)c->ram);
        if (!c->tex) h = mix32(h ^ (uint32_t)c->r ^ ((uint32_t)c->gr << 8) ^ ((uint32_t)c->b << 16));
    } else {
        int k, nv = c->type == HC_TRI ? 3 : 2;
        for (k = 0; k < nv; k++) h = mix32(h ^ (uint32_t)c->v[k].u ^ ((uint32_t)c->v[k].v << 8) ^ ((uint32_t)k << 16));
        h = mix32(h ^ ((uint32_t)c->clutx << 10) ^ ((uint32_t)c->cluty << 17) ^ ((uint32_t)c->st.tp_x << 3) ^ ((uint32_t)c->st.tp_y << 13));
    }
    return h;
}

typedef struct { uint32_t key; float x, y, z; } IEnt;
static IEnt *im_tab;
static uint32_t im_mask;
static void im_put(uint32_t key, float x, float y)
{
    uint32_t i = mix32(key) & im_mask;
    while (im_tab[i].key && im_tab[i].key != key) i = (i + 1) & im_mask;
    if (!im_tab[i].key) { im_tab[i].key = key; im_tab[i].x = x; im_tab[i].y = y; }
}
static int im_get(uint32_t key, float *x, float *y)
{
    uint32_t i = mix32(key) & im_mask;
    while (im_tab[i].key) {
        if (im_tab[i].key == key) { *x = im_tab[i].x; *y = im_tab[i].y; return 1; }
        i = (i + 1) & im_mask;
    }
    return 0;
}

/* chaves de cada vertice de uma lista; occ: contagem de assinaturas (tabela temporaria) */
static void list_keys(const HList *L, uint32_t (*keys)[3], IEnt *occ, uint32_t omask)
{
    int i, k;
    for (i = 0; i < L->n; i++) {
        const HCmd *c = &L->c[i];
        uint32_t sig, n = 0, j;
        int nv = c->type == HC_TRI ? 3 : c->type == HC_LINE ? 2 : c->type == HC_RECT ? 1 : 0;
        keys[i][0] = keys[i][1] = keys[i][2] = 0;
        if (!nv) continue;
        sig = cmd_sig(c) | 1u;
        j = mix32(sig) & omask;
        while (occ[j].key && occ[j].key != sig) j = (j + 1) & omask;
        if (!occ[j].key) { occ[j].key = sig; occ[j].x = 0; }
        n = (uint32_t)occ[j].x; occ[j].x += 1.0f;
        for (k = 0; k < nv; k++) {
            uint32_t id = c->type == HC_RECT ? 0 : c->v[k].id;
            keys[i][k] = id ? id : (mix32(sig ^ (n + 1) * 0x9E3779B1u ^ (uint32_t)k * 0x85EBCA77u) | 1u);
        }
    }
}

static void vpos(const HCmd *c, int k, float *x, float *y)
{
    /* relativo a origem da area de desenho (buffer); o deslocamento de desenho do jogo
       (rolagem da camera) entra na interpolacao */
    int bx = c->st.clip_x1, by = c->st.clip_y1;
    if (c->type == HC_RECT) { *x = c->rfx - bx; *y = c->rfy - by; return; }
    if (c->v[k].hp) { *x = c->v[k].fx - bx; *y = c->v[k].fy - by; }
    else { *x = (float)(c->v[k].x - bx); *y = (float)(c->v[k].y - by); }
}

/* peca 2D grande (ladrilho de cenario): so essas acompanham a camera */
static int big2d(const HCmd *c)
{
    if (c->type == HC_RECT) return c->w >= 32 && c->h >= 32;
    if (c->type == HC_TRI) {
        int w = imax(c->v[0].x, imax(c->v[1].x, c->v[2].x)) - imin(c->v[0].x, imin(c->v[1].x, c->v[2].x));
        int h = imax(c->v[0].y, imax(c->v[1].y, c->v[2].y)) - imin(c->v[0].y, imin(c->v[1].y, c->v[2].y));
        return w >= 32 && h >= 32;
    }
    return 0;
}

/* ladrilho do fundo do mapa: 128x128, pagina de textura da area de mapa (x >= 768, ver
   setupMap) e paleta da linha 480 (a interface, como o relogio, nunca usa essas) */
static int map_tile(const HCmd *c)
{
    if (!c->tex || c->st.tp_x < 768 || c->cluty != 480) return 0;
    if (c->type == HC_RECT) return c->w >= 120 && c->h >= 120;
    if (c->type == HC_TRI) {
        int w = imax(c->v[0].x, imax(c->v[1].x, c->v[2].x)) - imin(c->v[0].x, imin(c->v[1].x, c->v[2].x));
        int h = imax(c->v[0].y, imax(c->v[1].y, c->v[2].y)) - imin(c->v[0].y, imin(c->v[1].y, c->v[2].y));
        return w >= 120 && h >= 120;
    }
    return 0;
}

static int list_origin(const HList *L, int *ox, int *oy)
{
    int i, j, best = 0, nc = 0;
    int cx[16], cy[16], cn[16];
    for (i = 0; i < L->n; i++) {
        const HCmd *c = &L->c[i];
        if (c->type >= HC_FILL) continue;
        for (j = 0; j < nc; j++) if (cx[j] == c->st.clip_x1 && cy[j] == c->st.clip_y1) { cn[j]++; break; }
        if (j == nc && nc < 16) { cx[nc] = c->st.clip_x1; cy[nc] = c->st.clip_y1; cn[nc] = 1; nc++; }
    }
    for (j = 0; j < nc; j++) if (cn[j] > best) { best = cn[j]; *ox = cx[j]; *oy = cy[j]; }
    return best > 0;
}

/* desenha o quadro intermediario t (0..1) entre il_old e il_new na area do quadro novo
   e aponta a tela para ela; gpu_interp_restore() desfaz depois de mostrar */
int gpu_interp_render(Gpu *g, float t)
{
    static uint32_t (*kold)[3], (*knew)[3];
    static int kcap;
    static IEnt *occ;
    static uint32_t ocap;
    int i, k, S = g->hs, nmax, odx = 0, ody = 0, ndx = 0, ndy = 0, found = 0;
    uint32_t need;
    if (!gpu_interp_enabled || !il_fresh || !g->hv || g->disp_rgb24 || !g->disp_enabled) return 0;
    if (dbg_env("DW_INTERP_T1")) t = 1.0f;
    if (il_old.n == 0 || il_new.n == 0) return 0;
    /* deslocamentos de desenho dos dois quadros (buffer da frente x buffer de tras) */
    /* origem do buffer de cada quadro = a area de desenho mais usada pelos comandos */
    found = list_origin(&il_old, &odx, &ody) && list_origin(&il_new, &ndx, &ndy);
    if (!found) return 0;
    nmax = il_old.n > il_new.n ? il_old.n : il_new.n;
    if (nmax > kcap) {
        kcap = nmax;
        kold = realloc(kold, sizeof *kold * (size_t)kcap);
        knew = realloc(knew, sizeof *knew * (size_t)kcap);
        if (!kold || !knew) { kcap = 0; return 0; }
    }
    for (need = 1024; need < (uint32_t)nmax * 2; need *= 2) ;
    if (need > ocap) { free(occ); occ = calloc(need, sizeof *occ); ocap = need; if (!occ) { ocap = 0; return 0; } }
    memset(occ, 0, sizeof *occ * ocap); list_keys(&il_old, kold, occ, ocap - 1);
    memset(occ, 0, sizeof *occ * ocap); list_keys(&il_new, knew, occ, ocap - 1);
    /* mapa dos vertices do quadro anterior */
    for (need = 4096; need < (uint32_t)il_old.n * 8; need *= 2) ;
    if (need - 1 != im_mask || !im_tab) { free(im_tab); im_tab = calloc(need, sizeof *im_tab); im_mask = need - 1; if (!im_tab) return 0; }
    else memset(im_tab, 0, sizeof *im_tab * need);
    for (i = 0; i < il_old.n; i++) {
        const HCmd *c = &il_old.c[i];
        int nv = c->type == HC_TRI ? 3 : c->type == HC_LINE ? 2 : c->type == HC_RECT ? 1 : 0;
        for (k = 0; k < nv; k++) { float x, y; vpos(c, k, &x, &y); im_put(kold[i][k], x, y); }
    }
    /* guarda a area de tela do quadro novo (sera redesenhada) */
    il_dx = g->disp_x; il_dy = g->disp_y;
    il_bx = (g->disp_x + (ndx - odx)) & (GPU_VRAM_W - 1); il_by = (g->disp_y + (ndy - ody)) & (GPU_VRAM_H - 1);
    il_bw = g->disp_w; il_bh = g->disp_h;
    il_sx = il_bx; il_sy = il_by;
    if (g->wsb && il_bx == WS_X0 && il_bw == WS_W) { il_bx -= g->ws_m; il_bw += 2 * g->ws_m; }
    for (i = 0; i < il_new.n; i++) {
        const HCmd *c = &il_new.c[i];
        if (c->type == HC_LOAD && !(c->x >= il_bx + il_bw || c->x + c->w <= il_bx || c->y >= il_by + il_bh || c->y + c->h <= il_by))
            return 0;
    }
    gpu_hflush(g);
    {
        size_t need_b = (size_t)il_bw * S * (size_t)il_bh * S;
        int y;
        if (need_b > il_backup_cap) { free(il_backup); il_backup = malloc(need_b * 2); il_backup_cap = il_backup ? need_b : 0; if (!il_backup) return 0; }
        for (y = 0; y < il_bh * S; y++) {
            int x;
            const uint16_t *rp = hv_run(g, il_bx * S, il_by * S + y, il_bw * S);
            if (rp) { memcpy(&il_backup[(size_t)y * il_bw * S], rp, (size_t)il_bw * S * 2); continue; }
            for (x = 0; x < il_bw * S; x++) il_backup[(size_t)y * il_bw * S + x] = HV(g, il_bx * S + x, il_by * S + y);
        }
    }
    /* 1a passada: decide, primitiva a primitiva, se da para interpolar; depois por
       modelo (mesma paleta/pagina de textura): se muitas pecas nao casam (troca de
       animacao), o modelo inteiro vai direto para a pose nova, sem rasgar */
    {
        static uint8_t *okv;
        static int okcap;
        static IEnt *grp;
        static float gdx[1024], gdy[1024], gdn[1024];   /* deslocamento medio do modelo */
        static float d2x[4096], d2y[4096];               /* deslocamentos do cenario 2D */
        int n2d = 0;
        float cam_dx = 0, cam_dy = 0, sm_x = 0, sm_y = 0;
        static uint32_t gmask;
        if (il_new.n > okcap) { okcap = il_new.n; okv = realloc(okv, (size_t)okcap); if (!okv) { okcap = 0; return 0; } }
        if (!grp) { gmask = 1023; grp = calloc(gmask + 1, sizeof *grp); if (!grp) return 0; }
        memset(grp, 0, sizeof *grp * (gmask + 1));
        memset(gdx, 0, sizeof gdx); memset(gdy, 0, sizeof gdy); memset(gdn, 0, sizeof gdn);
        for (i = 0; i < il_new.n; i++) {
            const HCmd *c = &il_new.c[i];
            int nv = c->type == HC_TRI ? 3 : c->type == HC_LINE ? 2 : c->type == HC_RECT ? 1 : 0;
            float px[3], py[3], nx[3], ny[3];
            int ok = nv > 0, matched = 0, mk[3] = { 0, 0, 0 };
            for (k = 0; k < nv; k++) {
                vpos(c, k, &nx[k], &ny[k]);
                if (!im_get(knew[i][k], &px[k], &py[k])) { px[k] = nx[k]; py[k] = ny[k]; continue; }
                matched++; mk[k] = 1;
                /* corte de camera / teletransporte: nao interpola */
                if (fabsf(px[k] - nx[k]) > 32 || fabsf(py[k] - ny[k]) > 32) ok = 0;
            }
            if (ok && c->type == HC_TRI && matched == 3) {
                /* forma muito diferente entre os quadros: interpolar esticaria o triangulo */
                int e;
                float ap = (px[1] - px[0]) * (py[2] - py[0]) - (py[1] - py[0]) * (px[2] - px[0]);
                float an = (nx[1] - nx[0]) * (ny[2] - ny[0]) - (ny[1] - ny[0]) * (nx[2] - nx[0]);
                if ((ap > 0.5f && an < -0.5f) || (ap < -0.5f && an > 0.5f)) ok = 0;
                for (e = 0; e < 3 && ok; e++) {
                    int a2 = e, b2 = (e + 1) % 3;
                    float lp = hypotf(px[b2] - px[a2], py[b2] - py[a2]), ln = hypotf(nx[b2] - nx[a2], ny[b2] - ny[a2]);
                    float mx = lp > ln ? lp : ln, mn = lp > ln ? ln : lp;
                    if (mx > 3.0f && mx > mn * 1.6f + 2.0f) ok = 0;
                }
            }
            if (ok && c->tex && matched == nv && big2d(c) && (c->type == HC_RECT || !(c->v[0].id || c->v[1].id || c->v[2].id))) {
                /* cenario 2D: guarda o deslocamento (se for o mesmo em todos os vertices) */
                int same = 1;
                for (k = 1; k < nv; k++) if (fabsf((px[k] - nx[k]) - (px[0] - nx[0])) > 0.5f || fabsf((py[k] - ny[k]) - (py[0] - ny[0])) > 0.5f) same = 0;
                if (same && n2d < 4096) { d2x[n2d] = px[0] - nx[0]; d2y[n2d] = py[0] - ny[0]; n2d++; }
            }
            okv[i] = (uint8_t)ok;
            if (c->type == HC_TRI && matched < 3) { okv[i] = 2; ok = 1; }   /* peca nova: nao conta contra o modelo */
            if (c->type == HC_TRI && c->tex) {
                uint32_t key = (mix32((uint32_t)c->clutx ^ ((uint32_t)c->cluty << 10) ^ ((uint32_t)c->st.tp_x << 20) ^ ((uint32_t)c->st.tp_y << 5)) | 1u);
                uint32_t j = mix32(key) & gmask;
                while (grp[j].key && grp[j].key != key) j = (j + 1) & gmask;
                if (!grp[j].key) { grp[j].key = key; grp[j].x = 0; grp[j].y = 0; grp[j].z = 0; }
                grp[j].x += 1.0f;
                if (!ok) grp[j].y += 1.0f;
                if (okv[i] == 2) grp[j].z += 1.0f;
                for (k = 0; k < 3; k++)
                    if (mk[k] && c->v[k].id && fabsf(px[k] - nx[k]) <= 32 && fabsf(py[k] - ny[k]) <= 32) {
                        gdx[j] += px[k] - nx[k]; gdy[j] += py[k] - ny[k]; gdn[j] += 1.0f;
                    }
            }
        }
        {   /* deslocamento da camera = o mais comum entre as pecas 2D (os ladrilhos do mapa);
               pecas 2D que nao andam junto (interface, textos) ficam como no quadro novo */
            int a2, best = 0;
            for (a2 = 0; a2 < n2d; a2 += (n2d > 256 ? n2d / 256 : 1)) {
                int b2, cnt = 0;
                for (b2 = 0; b2 < n2d; b2++) if (fabsf(d2x[b2] - d2x[a2]) < 0.5f && fabsf(d2y[b2] - d2y[a2]) < 0.5f) cnt++;
                if (cnt > best) { best = cnt; cam_dx = d2x[a2]; cam_dy = d2y[a2]; }
            }
        }
        {   /* suaviza a velocidade da camera: o jogo anda em pixels inteiros (5, 4, 5, 4...),
               o que a 60 fps vira uma vibracao; mostramos o cenario meio quadro atras, na
               media dos dois ultimos passos (desvio maximo de meio passo) */
            static unsigned last_gen;
            static float cur_dx, cur_dy, prev_dx, prev_dy;
            if (last_gen != il_gen) {
                prev_dx = cur_dx; prev_dy = cur_dy; cur_dx = cam_dx; cur_dy = cam_dy;
                if (fabsf(prev_dx - cur_dx) > 8 || fabsf(prev_dy - cur_dy) > 8) { prev_dx = cur_dx; prev_dy = cur_dy; }
                last_gen = il_gen;
            }
            sm_x = -((1.0f - t) * prev_dx + t * cur_dx) * 0.5f;
            sm_y = -((1.0f - t) * prev_dy + t * cur_dy) * 0.5f;
            /* sinal: d = antigo - novo; o caminho suave fica entre os dois */
            sm_x = -sm_x; sm_y = -sm_y;
            if (dbg_env("DW_NOSMOOTH")) sm_x = sm_y = 0;
        }
        if (dbg_env("DW_CAMDUMP")) fprintf(stderr, "[cam] t=%.2f cam %.2f,%.2f n2d=%d\n", t, cam_dx, cam_dy, n2d);
        if (dbg_env("DW_LINEDUMP")) {
            for (i = 0; i < il_new.n; i++) if (il_new.c[i].type == HC_LINE)
                fprintf(stderr, "[lin t=%.2f] #%d (%d,%d)-(%d,%d) ok=%d clip=%d,%d\n", t, i, il_new.c[i].v[0].x, il_new.c[i].v[0].y, il_new.c[i].v[1].x, il_new.c[i].v[1].y, okv[i], il_new.c[i].st.clip_x1, il_new.c[i].st.clip_y1);
        }
        if (dbg_env("DW_INTERP_STAT")) {
            int nt = 0, ntid = 0, nr = 0, nl = 0, nf = 0, nok = 0;
            for (i = 0; i < il_new.n; i++) {
                const HCmd *c = &il_new.c[i];
                if (c->type == HC_TRI) { nt++; if (c->v[0].id || c->v[1].id || c->v[2].id) ntid++; }
                else if (c->type == HC_RECT) nr++; else if (c->type == HC_LINE) nl++; else nf++;
                nok += okv[i] == 1;
            }
            fprintf(stderr, "[interp] tri %d (com id %d) ret %d lin %d outros %d, interpolaveis %d\n", nt, ntid, nr, nl, nf, nok);
        }
        if (dbg_env("DW_INTERP_STAT")) {
            uint32_t j; int ng = 0, nr = 0;
            for (j = 0; j <= gmask; j++) if (grp[j].key) { ng++; { fprintf(stderr, "  grupo %d/%d novos %d\n", (int)grp[j].y, (int)grp[j].x, (int)grp[j].z); if ((grp[j].y > grp[j].x * 0.08f || grp[j].z > grp[j].x * 0.25f)) nr++; } }
            fprintf(stderr, "[interp] t=%.2f modelos %d, sem interpolar %d\n", t, ng, nr);
        }
        if (dbg_env("DW_PROBE")) {
            int qx = 0, qy = 0;
            sscanf(dbg_env("DW_PROBE"), "%d,%d", &qx, &qy);
            for (i = 0; i < il_new.n; i++) {
                const HCmd *c = &il_new.c[i];
                int mnx, mxx, mny, mxy;
                if (c->type != HC_TRI) continue;
                mnx = imin(c->v[0].x, imin(c->v[1].x, c->v[2].x)) - c->st.clip_x1; mxx = imax(c->v[0].x, imax(c->v[1].x, c->v[2].x)) - c->st.clip_x1;
                mny = imin(c->v[0].y, imin(c->v[1].y, c->v[2].y)) - c->st.clip_y1; mxy = imax(c->v[0].y, imax(c->v[1].y, c->v[2].y)) - c->st.clip_y1;
                if (qx < mnx - 1 || qx > mxx + 1 || qy < mny || qy > mxy) continue;
                { int kk; for (kk = 0; kk < 3; kk++) { float ppx = -999, ppy = -999, nnx, nny; vpos(c, kk, &nnx, &nny); im_get(knew[i][kk], &ppx, &ppy);
                  fprintf(stderr, "   v%d novo %.2f,%.2f antigo %.2f,%.2f\n", kk, nnx, nny, ppx, ppy); } }
                fprintf(stderr, "[probe t=%.2f] #%d ok=%d tex=%d clut=%d,%d tp=%d,%d ids=%08x,%08x,%08x xs=%d,%d,%d ys=%d,%d,%d\n", t, i, okv[i], c->tex, c->clutx, c->cluty, c->st.tp_x, c->st.tp_y,
                        c->v[0].id, c->v[1].id, c->v[2].id, c->v[0].x - c->st.clip_x1, c->v[1].x - c->st.clip_x1, c->v[2].x - c->st.clip_x1, c->v[0].y - c->st.clip_y1, c->v[1].y - c->st.clip_y1, c->v[2].y - c->st.clip_y1);
            }
        }
        /* 2a passada: desenha (com as texturas do momento do quadro) */
        interp_replaying = 1;
        {
            static uint16_t *tmpv;
            if (!tmpv) tmpv = malloc(sizeof g->vram);
            if (!tmpv) { interp_replaying = 0; return 0; }
            memcpy(tmpv, g->vram, sizeof g->vram);
            memcpy(g->vram, snap_new, sizeof g->vram);
            il_vram_saved = tmpv;
        }
        for (i = 0; i < il_new.n; i++) {
            HCmd c = il_new.c[i];
            int nv = c.type == HC_TRI ? 3 : c.type == HC_LINE ? 2 : c.type == HC_RECT ? 1 : 0;
            int ok = okv[i] == 1, novo = okv[i] == 2, world = 0;
            /* so o que cai na area da tela (efeitos desenhados em outras areas da VRAM ficam) */
            if (c.type == HC_LOAD) continue;
            if (c.type == HC_FILL) {
                if (c.x >= il_bx + il_bw || c.x + c.w <= il_bx || c.y >= il_by + il_bh || c.y + c.h <= il_by) continue;
            } else if (c.st.clip_x1 >= il_bx + il_bw || c.st.clip_x2 < il_bx || c.st.clip_y1 >= il_by + il_bh || c.st.clip_y2 < il_by)
                continue;
            if (c.type == HC_TRI && c.tex && (c.v[0].id || c.v[1].id || c.v[2].id)) {
                /* peca de modelo 3D: decide pelo modelo inteiro (mesma paleta/pagina) */
                uint32_t key = (mix32((uint32_t)c.clutx ^ ((uint32_t)c.cluty << 10) ^ ((uint32_t)c.st.tp_x << 20) ^ ((uint32_t)c.st.tp_y << 5)) | 1u);
                uint32_t j = mix32(key) & gmask;
                while (grp[j].key && grp[j].key != key) j = (j + 1) & gmask;
                if (grp[j].key && !(grp[j].y > grp[j].x * 0.08f || grp[j].z > grp[j].x * 0.25f)) {
                    /* modelo interpolado: todas as pecas acompanham (as que mudaram de forma ou
                       sao novas usam o deslocamento medio do modelo nos vertices sem par),
                       assim nao abre buraco nem sai espeto */
                    float ax = gdn[j] > 0 ? gdx[j] / gdn[j] : 0, ay = gdn[j] > 0 ? gdy[j] / gdn[j] : 0;
                    for (k = 0; k < 3; k++) {
                        float px, py, nx, ny, x, y;
                        vpos(&c, k, &nx, &ny);
                        if (!im_get(knew[i][k], &px, &py) || fabsf(px - nx) > 32 || fabsf(py - ny) > 32) { px = nx + ax; py = ny + ay; }
                        x = px + (nx - px) * t + c.st.clip_x1; y = py + (ny - py) * t + c.st.clip_y1;
                        c.v[k].fx = x; c.v[k].fy = y; c.v[k].x = (int)floorf(x); c.v[k].y = (int)floorf(y); c.v[k].hp = 1;
                    }
                }
                else if (grp[j].key) {
                    /* troca de pose: a forma vai direto para a nova, mas o modelo continua
                       acompanhando o deslocamento medio (nao fica para tras das outras pecas) */
                    float ax = gdn[j] > 0 ? gdx[j] / gdn[j] : 0, ay = gdn[j] > 0 ? gdy[j] / gdn[j] : 0;
                    for (k = 0; k < 3; k++) {
                        float nx, ny, x, y;
                        vpos(&c, k, &nx, &ny);
                        x = nx + ax * (1.0f - t) + c.st.clip_x1; y = ny + ay * (1.0f - t) + c.st.clip_y1;
                        c.v[k].fx = x; c.v[k].fy = y; c.v[k].x = (int)floorf(x); c.v[k].y = (int)floorf(y); c.v[k].hp = 1;
                    }
                }
                ok = 0;   /* ja resolvido */
                world = 1;
            }
            if (c.type == HC_TRI && !c.tex && (c.v[0].id || c.v[1].id || c.v[2].id)) world = 1;
            (void)novo;
            /* sem identidade do GTE e sem textura (molduras, linhas, retangulos da
               interface): fica como no quadro novo -- casar por ordem trocaria pecas */
            if (ok && !c.tex && !(c.type == HC_TRI && (c.v[0].id || c.v[1].id || c.v[2].id))) ok = 0;
            if (ok && (c.type == HC_RECT || (c.type == HC_TRI && !(c.v[0].id || c.v[1].id || c.v[2].id)))) {
                /* 2D: so interpola o que andou junto com a camera (ladrilhos e enfeites do
                   cenario); a interface fica parada */
                if (cam_dx == 0 && cam_dy == 0) ok = 0;
                for (k = 0; k < nv && ok; k++) {
                    float px, py, nx, ny;
                    vpos(&c, k, &nx, &ny);
                    if (!im_get(knew[i][k], &px, &py) || fabsf((px - nx) - cam_dx) > 0.5f || fabsf((py - ny) - cam_dy) > 0.5f) ok = 0;
                }
                if (ok) world = 1;
            }
            /* cenario 2D sem par no quadro anterior (ladrilho que entrou na tela ou que
               passou da margem para a area original e virou outro comando): acompanha a
               camera, senao fica um passo de camera adiantado (fresta, emenda torta) */
            if (!ok && c.tex && (c.type == HC_RECT || (c.type == HC_TRI && !(c.v[0].id || c.v[1].id || c.v[2].id)))
                && (map_tile(&c) || c.ram || (c.st.tp_y == 0 && c.st.tp_x >= 384 && c.cluty >= 468 && c.cluty <= 500))
                && (cam_dx != 0 || cam_dy != 0)) {
                float ddx = cam_dx * (1.0f - t), ddy = cam_dy * (1.0f - t);
                if (c.type == HC_RECT) { c.rfx += ddx; c.rfy += ddy; }
                else for (k = 0; k < nv; k++) {
                    c.v[k].fx = (float)c.v[k].x + ddx; c.v[k].fy = (float)c.v[k].y + ddy;
                    c.v[k].x = (int)floorf(c.v[k].fx); c.v[k].y = (int)floorf(c.v[k].fy); c.v[k].hp = 2;
                }
                world = 1;
            }
            if (ok) {
                for (k = 0; k < nv; k++) {
                    float px, py, nx, ny, x, y;
                    vpos(&c, k, &nx, &ny);
                    if (!im_get(knew[i][k], &px, &py)) continue;
                    if (px == nx && py == ny) continue;
                    x = px + (nx - px) * t + c.st.clip_x1; y = py + (ny - py) * t + c.st.clip_y1;
                    if (c.type == HC_RECT) { c.rfx = x; c.rfy = y; }
                    else if (!c.v[k].id) {
                        /* cenario 2D: posicao com fracao, mas sem crescer as bordas (hp=2), para
                           os ladrilhos continuarem encaixados sem frestas */
                        c.v[k].fx = x; c.v[k].fy = y; c.v[k].x = (int)floorf(x); c.v[k].y = (int)floorf(y); c.v[k].hp = 2;
                    }
                    else { c.v[k].fx = x; c.v[k].fy = y; c.v[k].x = (int)floorf(x); c.v[k].y = (int)floorf(y); c.v[k].hp = 1; }
                }
            }
            if (world && (sm_x != 0 || sm_y != 0)) {
                if (c.type == HC_RECT) { c.rfx += sm_x; c.rfy += sm_y; }
                else if (c.type == HC_TRI || c.type == HC_LINE) {
                    for (k = 0; k < nv; k++) {
                        if (!c.v[k].hp) { c.v[k].fx = (float)c.v[k].x; c.v[k].fy = (float)c.v[k].y; c.v[k].hp = c.v[k].id ? 1 : 2; }
                        c.v[k].fx += sm_x; c.v[k].fy += sm_y;
                        c.v[k].x = (int)floorf(c.v[k].fx); c.v[k].y = (int)floorf(c.v[k].fy);
                    }
                }
            }
            if (hq_n == hq_cap) {
                if (hq_cap >= 16384) gpu_hflush(g);
                else { hq_cap = hq_cap ? hq_cap * 2 : 1024; hq = (HCmd *)realloc(hq, sizeof *hq * (size_t)hq_cap); }
            }
            hq[hq_n++] = c;
        }
    }
    gpu_hflush(g);
    memcpy(g->vram, il_vram_saved, sizeof g->vram);
    interp_replaying = 0;
    g->disp_x = il_sx; g->disp_y = il_sy;
    il_active = 1;
    return 1;
}

void gpu_interp_restore(Gpu *g)
{
    int S = g->hs, y, x;
    if (!il_active) return;
    for (y = 0; y < il_bh * S; y++) {
        uint16_t *rp = hv_run(g, il_bx * S, il_by * S + y, il_bw * S);
        if (rp) { memcpy(rp, &il_backup[(size_t)y * il_bw * S], (size_t)il_bw * S * 2); continue; }
        for (x = 0; x < il_bw * S; x++) HV(g, il_bx * S + x, il_by * S + y) = il_backup[(size_t)y * il_bw * S + x];
    }
    g->disp_x = il_dx; g->disp_y = il_dy;
    il_active = 0;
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
    uint32_t col = w[0] & 0xFFFFFF, xys[4] = { 0, 0, 0, 0 };

    for (k = 0; k < nv; k++) {
        uint32_t xy, tc = 0;
        if (k > 0 && gour) { if (idx >= n) return; col = w[idx++] & 0xFFFFFF; }
        if (idx >= n) return;
        xy = w[idx++];
        if (tex) { if (idx >= n) return; tc = w[idx++]; }
        v[k].x = s11((int)(xy & 0xFFFF)) + g->ofs_x;
        v[k].y = s11((int)(xy >> 16)) + g->ofs_y;
        v[k].hp = 0;
        { extern long dw_pgxp_cnt[2]; dw_pgxp_cnt[0]++; }
        v[k].id = 0;
        if (g->hv && dw_pgxp_enabled && dw_pgxp_lookup_id(&w[idx - (tex ? 2 : 1)], xy, &v[k].fx, &v[k].fy, &v[k].fz, &v[k].id)) {
            v[k].fx += (float)g->ofs_x; v[k].fy += (float)g->ofs_y; v[k].hp = dw_pgxp_draw;
            { extern long dw_pgxp_cnt[2]; dw_pgxp_cnt[1]++; }
        } else { xys[k] = xy; v[k].hp = 0; }
        /* vertice montado na pilha: so as sombras (semitransparentes) usam essa identidade;
           pecas de cenario montadas assim casariam errado entre quadros e tremeriam */
        if ((v[k].id & 2u) && !semi) v[k].id = 0;
        v[k].r = (int)(col & 0xFF); v[k].g = (int)((col >> 8) & 0xFF); v[k].b = (int)((col >> 16) & 0xFF);
        v[k].u = (int)(tc & 0xFF); v[k].v = (int)((tc >> 8) & 0xFF);
        if (tex && k == 0) { clutx = (int)((tc >> 16) & 0x3F) * 16; cluty = (int)((tc >> 22) & 0x1FF); }
        if (tex && k == 1) set_texpage(g, tc >> 16);
    }
    /* vertices sem rastro por endereco: so num poligono que ja e 3D (algum vertice
       rastreado), busca pelo valor -- fecha frestas sem mexer na interface 2D */
    if (g->hv && dw_pgxp_enabled && (v[0].id || v[1].id || v[2].id || (quad && v[3].id))) {
        for (k = 0; k < nv; k++)
            if (!v[k].id && dw_pgxp_vcache_get(xys[k], &v[k].fx, &v[k].fy, &v[k].fz, &v[k].id)) {
                v[k].fx += (float)g->ofs_x; v[k].fy += (float)g->ofs_y; v[k].hp = dw_pgxp_draw;
                if ((v[k].id & 2u) && !semi) v[k].id = 0;
            }
    }
    tri(g, v[0], v[1], v[2], tex, semi, raw, clutx, cluty);
    if (quad) tri(g, v[1], v[2], v[3], tex, semi, raw, clutx, cluty);
    if (g->hv && (dw_hz_frac[0] != 0 || dw_hz_frac[1] != 0 || dw_hz_frac[2] != 0 || dw_hz_frac[3] != 0)) {
        /* 60 fps do Horizon: a camera interpolada tem fracao; o original desenha em
           pixels inteiros, aqui o mundo 3D e o cenario andam entre eles */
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
        int d = (dw_hud_cur == 1 || dw_hud_cur == -1) ? dw_hud_cur * g->ws_m : 0;   /* 2 = mundo: so libera as margens */
        for (k = 0; k < nv; k++) { v[k].x += d; if (v[k].hp) v[k].fx += (float)d; }
    }
    if (g->hv) {
        HCmd *c = h_push(g, HC_TRI);
        c->hud = (uint8_t)(g->wsb && dw_hud_cur);
        c->tex = (uint8_t)tex; c->semi = (uint8_t)semi; c->raw = (uint8_t)raw; c->clutx = clutx; c->cluty = cluty;
        c->v[0] = v[0]; c->v[1] = v[1]; c->v[2] = v[2];
        if (quad) {
            c = h_push(g, HC_TRI);
            c->hud = (uint8_t)(g->wsb && dw_hud_cur);
            c->tex = (uint8_t)tex; c->semi = (uint8_t)semi; c->raw = (uint8_t)raw; c->clutx = clutx; c->cluty = cluty;
            c->v[0] = v[1]; c->v[1] = v[2]; c->v[2] = v[3];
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
        if (have) {
            b = cur;
            if (dw_gpu_trace) fprintf(stderr, "[gpu] linha cmd %02X (%d,%d)-(%d,%d) cor %06X n=%d\n", cmd, a.x, a.y, b.x, b.y, col, n);
            line(g, a, b, semi);
            if (g->hv) { HCmd *c = h_push(g, HC_LINE); c->semi = (uint8_t)semi; c->v[0] = a; c->v[1] = b; }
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
        c->x = x; c->y = y; c->rfx = (float)x; c->rfy = (float)y;
        if (g->wsb && dw_hud_cur) {
            int d = (dw_hud_cur == 1 || dw_hud_cur == -1) ? dw_hud_cur * g->ws_m : 0;
            c->hud = 1; c->x += d; c->rfx += (float)d;
        }
        c->w = rw; c->h = rh; c->u0 = u0; c->v0 = v0; c->tex = (uint8_t)tex; c->semi = (uint8_t)semi;
        c->raw = (uint8_t)raw; c->clutx = clutx; c->cluty = cluty; c->r = r; c->gr = gr; c->b = b;
        if ((dw_hz_frac[0] != 0 || dw_hz_frac[1] != 0) && tex
            && ((g->tp_x >= 768 && cluty == 480 && rw >= 120 && rh >= 120)
                || (g->tp_y == 0 && g->tp_x >= 384 && cluty >= 468 && cluty <= 500))) {
            /* 60 fps do Horizon: cenario na posicao fracionaria da camera */
            c->rfx -= dw_hz_frac[0]; c->rfy -= dw_hz_frac[1];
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
        if (ggl_on) {   /* desenho na VRAM original: a copia na placa precisa ser atualizada */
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
            if (X0 + W <= GPU_VRAM_W * S) {          /* linha sem dar a volta: ponteiro direto */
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
