/* Menu inicial do port (ver ui.h). Paleta tirada do Digimon World 1: azul-marinho das
   caixas de texto, ciano das bordas, amarelo/laranja do logo, verde da grade da tela titulo. */
#include "ui.h"
#include "../platform/config.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "third_party/stb_truetype.h"

/* fontes embutidas (geradas na compilacao a partir de assets/fonts) */
extern const unsigned char dw_font_regular[], dw_font_medium[], dw_font_bold[], dw_font_logo[];

/* ---------- cores ---------- */
#define C_BG        0x0A1522
#define C_SIDE      0x0D1B2B
#define C_PANEL     0x132A3F
#define C_PANEL2    0x183552
#define C_LINE      0x1D3A55
#define C_TEXT      0xEAF3F8
#define C_MUTED     0x8FA9BC
#define C_DIM       0x5F7A8E
#define C_YELLOW    0xFFC20E
#define C_ORANGE    0xF07A12
#define C_CYAN      0x36D1D1
#define C_GREEN     0x3DE07A
#define C_RED       0xF0505A
#define C_DARK      0x1A1206

/* ---------- desenho ---------- */
static uint32_t *FB;
static int FW, FH;
static float S;        /* escala */
static float clip_y0 = 0, clip_y1 = 1e9f;

static void blend(int x, int y, uint32_t c, int a)
{
    uint32_t *p, d;
    int r, g, b;
    if (a <= 0 || x < 0 || y < 0 || x >= FW || y >= FH) return;
    if ((float)y < clip_y0 * S || (float)y >= clip_y1 * S) return;
    p = &FB[y * FW + x];
    if (a >= 255) { *p = 0xFF000000u | c; return; }
    d = *p;
    r = (int)((d >> 16) & 255); g = (int)((d >> 8) & 255); b = (int)(d & 255);
    r += (((int)((c >> 16) & 255) - r) * a) / 255;
    g += (((int)((c >> 8) & 255) - g) * a) / 255;
    b += (((int)(c & 255) - b) * a) / 255;
    *p = 0xFF000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}

static float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }

/* retangulo arredondado com antialiasing (coordenadas logicas); alpha 0..255 */
static void rrect(float x, float y, float w, float h, float r, uint32_t c, int alpha)
{
    float X0 = x * S, Y0 = y * S, X1 = (x + w) * S, Y1 = (y + h) * S, R = r * S;
    int ix0 = (int)floorf(X0), iy0 = (int)floorf(Y0), ix1 = (int)ceilf(X1), iy1 = (int)ceilf(Y1), px, py;
    if (R > (X1 - X0) / 2) R = (X1 - X0) / 2;
    if (R > (Y1 - Y0) / 2) R = (Y1 - Y0) / 2;
    for (py = iy0; py < iy1; py++) {
        float cy = (float)py + 0.5f;
        for (px = ix0; px < ix1; px++) {
            float cx = (float)px + 0.5f, cov, dx, dy;
            /* cobertura nas bordas retas */
            float cxl = clampf(cx + 0.5f - X0, 0, 1) * clampf(X1 - (cx - 0.5f), 0, 1);
            float cyl = clampf(cy + 0.5f - Y0, 0, 1) * clampf(Y1 - (cy - 0.5f), 0, 1);
            cov = cxl * cyl;
            dx = cx < X0 + R ? X0 + R - cx : (cx > X1 - R ? cx - (X1 - R) : 0);
            dy = cy < Y0 + R ? Y0 + R - cy : (cy > Y1 - R ? cy - (Y1 - R) : 0);
            if (dx > 0 && dy > 0) cov = clampf(R - sqrtf(dx * dx + dy * dy) + 0.5f, 0, 1);
            if (cov > 0) blend(px, py, c, (int)(cov * (float)alpha + 0.5f));
        }
    }
}

static void rrect_border(float x, float y, float w, float h, float r, float t, uint32_t border, uint32_t fill, int fill_alpha)
{
    rrect(x, y, w, h, r, border, 255);
    rrect(x + t, y + t, w - 2 * t, h - 2 * t, r - t > 0 ? r - t : 0, fill, fill_alpha);
}

/* gradiente vertical */
static void rrect_grad(float x, float y, float w, float h, float r, uint32_t c0, uint32_t c1)
{
    int i, n = (int)(h * S);
    for (i = 0; i < n; i++) {
        float t = (float)i / (float)(n > 1 ? n - 1 : 1);
        uint32_t c = ((uint32_t)((float)((c0 >> 16) & 255) * (1 - t) + (float)((c1 >> 16) & 255) * t) << 16) |
                     ((uint32_t)((float)((c0 >> 8) & 255) * (1 - t) + (float)((c1 >> 8) & 255) * t) << 8) |
                      (uint32_t)((float)(c0 & 255) * (1 - t) + (float)(c1 & 255) * t);
        float yy = y + (float)i / S, sv0 = clip_y0, sv1 = clip_y1;
        /* desenha a faixa i recortando o retangulo arredondado */
        clip_y0 = yy > sv0 ? yy : sv0; clip_y1 = yy + 1.0f / S < sv1 ? yy + 1.0f / S : sv1;
        rrect(x, y, w, h, r, c, 255);
        clip_y0 = sv0; clip_y1 = sv1;
    }
}

/* triangulo preenchido com supersampling 4x4 */
static void tri(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t c)
{
    float minx = fminf(x0, fminf(x1, x2)) * S, maxx = fmaxf(x0, fmaxf(x1, x2)) * S;
    float miny = fminf(y0, fminf(y1, y2)) * S, maxy = fmaxf(y0, fmaxf(y1, y2)) * S;
    int px, py, sx, sy;
    x0 *= S; y0 *= S; x1 *= S; y1 *= S; x2 *= S; y2 *= S;
    for (py = (int)miny; py <= (int)maxy; py++)
        for (px = (int)minx; px <= (int)maxx; px++) {
            int in = 0;
            for (sy = 0; sy < 4; sy++)
                for (sx = 0; sx < 4; sx++) {
                    float x = (float)px + ((float)sx + 0.5f) / 4, y = (float)py + ((float)sy + 0.5f) / 4;
                    float e0 = (x1 - x0) * (y - y0) - (y1 - y0) * (x - x0);
                    float e1 = (x2 - x1) * (y - y1) - (y2 - y1) * (x - x1);
                    float e2 = (x0 - x2) * (y - y2) - (y0 - y2) * (x - x2);
                    if ((e0 >= 0 && e1 >= 0 && e2 >= 0) || (e0 <= 0 && e1 <= 0 && e2 <= 0)) in++;
                }
            if (in) blend(px, py, c, in * 255 / 16);
        }
}

/* linha grossa (quadrilatero de dois triangulos) */
static void line(float x0, float y0, float x1, float y1, float t, uint32_t c)
{
    float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy), nx, ny;
    if (l <= 0) return;
    nx = -dy / l * t / 2; ny = dx / l * t / 2;
    tri(x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, c);
    tri(x0 + nx, y0 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny, c);
}

static void ring(float cx, float cy, float r, float t, uint32_t c)
{
    float CX = cx * S, CY = cy * S, R = r * S, T = t * S;
    int px, py;
    for (py = (int)(CY - R - 1); py <= (int)(CY + R + 1); py++)
        for (px = (int)(CX - R - 1); px <= (int)(CX + R + 1); px++) {
            float d = sqrtf(((float)px + 0.5f - CX) * ((float)px + 0.5f - CX) + ((float)py + 0.5f - CY) * ((float)py + 0.5f - CY));
            float cov = clampf(R - d + 0.5f, 0, 1) - clampf(R - T - d + 0.5f, 0, 1);
            if (cov > 0) blend(px, py, c, (int)(cov * 255));
        }
}

/* simbolos que a fonte nao tem (setas e botoes do PlayStation): desenhados em vetor.
   Devolve o avanco em unidades logicas, ou -1 se cp nao e um desses simbolos. */
static float sym(int cp, float x, float base, float size, uint32_t c, int draw)
{
    float s = size * 0.62f, cy = base - size * 0.34f, cx = x + s / 2 + size * 0.08f, t = size * 0.11f;
    float adv = s + size * 0.22f;
    if (cp != 0x2191 && cp != 0x2193 && cp != 0x2190 && cp != 0x2192 && cp != 0x2715 && cp != 0x25CB && cp != 0x25A1 && cp != 0x25B3)
        return -1;
    if (!draw) return adv;
    switch (cp) {
    case 0x2191: line(cx, cy + s / 2, cx, cy - s / 2 + t, t, c); tri(cx - s * 0.42f, cy - s * 0.05f, cx + s * 0.42f, cy - s * 0.05f, cx, cy - s / 2 - t * 0.3f, c); break;
    case 0x2193: line(cx, cy - s / 2, cx, cy + s / 2 - t, t, c); tri(cx - s * 0.42f, cy + s * 0.05f, cx + s * 0.42f, cy + s * 0.05f, cx, cy + s / 2 + t * 0.3f, c); break;
    case 0x2190: line(cx + s / 2, cy, cx - s / 2 + t, cy, t, c); tri(cx - s * 0.05f, cy - s * 0.42f, cx - s * 0.05f, cy + s * 0.42f, cx - s / 2 - t * 0.3f, cy, c); break;
    case 0x2192: line(cx - s / 2, cy, cx + s / 2 - t, cy, t, c); tri(cx + s * 0.05f, cy - s * 0.42f, cx + s * 0.05f, cy + s * 0.42f, cx + s / 2 + t * 0.3f, cy, c); break;
    case 0x2715: line(cx - s * 0.4f, cy - s * 0.4f, cx + s * 0.4f, cy + s * 0.4f, t, c); line(cx - s * 0.4f, cy + s * 0.4f, cx + s * 0.4f, cy - s * 0.4f, t, c); break;
    case 0x25CB: ring(cx, cy, s * 0.46f, t, c); break;
    case 0x25A1: rrect(cx - s * 0.42f, cy - s * 0.42f, s * 0.84f, t, 0, c, 255); rrect(cx - s * 0.42f, cy + s * 0.42f - t, s * 0.84f, t, 0, c, 255);
                 rrect(cx - s * 0.42f, cy - s * 0.42f, t, s * 0.84f, 0, c, 255); rrect(cx + s * 0.42f - t, cy - s * 0.42f, t, s * 0.84f, 0, c, 255); break;
    case 0x25B3: line(cx, cy - s * 0.45f, cx - s * 0.48f, cy + s * 0.38f, t, c); line(cx, cy - s * 0.45f, cx + s * 0.48f, cy + s * 0.38f, t, c);
                 line(cx - s * 0.52f, cy + s * 0.38f, cx + s * 0.52f, cy + s * 0.38f, t, c); break;
    }
    return adv;
}

/* ---------- texto ---------- */
enum { F_REG, F_MED, F_BOLD, F_LOGO, F_N };
static stbtt_fontinfo fonts[F_N];
typedef struct GlyphC { int font, px, cp, w, h, xo, yo; unsigned char *bmp; struct GlyphC *next; } GlyphC;
static GlyphC *gcache[1024];

static void fonts_init(void)
{
    static int done;
    const unsigned char *src[F_N] = { dw_font_regular, dw_font_medium, dw_font_bold, dw_font_logo };
    int i;
    if (done) return;
    done = 1;
    for (i = 0; i < F_N; i++) stbtt_InitFont(&fonts[i], src[i], stbtt_GetFontOffsetForIndex(src[i], 0));
}

static GlyphC *glyph(int f, int px, int cp)
{
    unsigned h = ((unsigned)cp * 31u + (unsigned)px * 7u + (unsigned)f) & 1023u;
    GlyphC *g;
    float sc;
    for (g = gcache[h]; g; g = g->next) if (g->font == f && g->px == px && g->cp == cp) return g;
    g = calloc(1, sizeof *g);
    g->font = f; g->px = px; g->cp = cp;
    sc = stbtt_ScaleForMappingEmToPixels(&fonts[f], (float)px);
    g->bmp = stbtt_GetCodepointBitmap(&fonts[f], sc, sc, cp, &g->w, &g->h, &g->xo, &g->yo);
    g->next = gcache[h]; gcache[h] = g;
    return g;
}

static int utf8(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    int c = *p++;
    if (c >= 0xF0) { c = ((c & 7) << 18) | ((p[0] & 63) << 12) | ((p[1] & 63) << 6) | (p[2] & 63); p += 3; }
    else if (c >= 0xE0) { c = ((c & 15) << 12) | ((p[0] & 63) << 6) | (p[1] & 63); p += 2; }
    else if (c >= 0xC0) { c = ((c & 31) << 6) | (p[0] & 63); p += 1; }
    *s = (const char *)p;
    return c;
}

/* largura do texto em unidades logicas */
static float text_w(int f, float size, const char *s)
{
    float sc = stbtt_ScaleForMappingEmToPixels(&fonts[f], size), w = 0;
    int prev = 0;
    while (*s) {
        int cp = utf8(&s), adv, lsb;
        float sa = sym(cp, 0, 0, size, 0, 0);
        if (sa >= 0) { w += sa; prev = 0; continue; }
        stbtt_GetCodepointHMetrics(&fonts[f], cp, &adv, &lsb);
        if (prev) w += (float)stbtt_GetCodepointKernAdvance(&fonts[f], prev, cp) * sc;
        w += (float)adv * sc;
        prev = cp;
    }
    return w;
}

/* desenha com a linha de base em y; align: 0 esquerda, 1 centro, 2 direita; devolve a largura */
static float text(int f, float size, float x, float y, uint32_t c, int align, const char *s)
{
    int px = (int)(size * S + 0.5f), prev = 0;
    float sc = stbtt_ScaleForMappingEmToPixels(&fonts[f], (float)px), pen, w = text_w(f, size, s);
    if (align == 1) x -= w / 2; else if (align == 2) x -= w;
    pen = x * S;
    while (*s) {
        int cp = utf8(&s), adv, lsb, i, j;
        GlyphC *g;
        float sa = sym(cp, pen / S, y, size, c, 1);
        if (sa >= 0) { pen += sa * S; prev = 0; continue; }
        if (prev) pen += (float)stbtt_GetCodepointKernAdvance(&fonts[f], prev, cp) * sc;
        g = glyph(f, px, cp);
        for (j = 0; j < g->h; j++)
            for (i = 0; i < g->w; i++) {
                int a = g->bmp[j * g->w + i];
                if (a) blend((int)(pen + 0.5f) + g->xo + i, (int)(y * S + 0.5f) + g->yo + j, c, a);
            }
        stbtt_GetCodepointHMetrics(&fonts[f], cp, &adv, &lsb);
        pen += (float)adv * sc;
        prev = cp;
    }
    return w;
}

/* ---------- entrada ---------- */
static const UiInput *IN;
static int hover(float x, float y, float w, float h) { return IN->mx >= x && IN->mx < x + w && IN->my >= y && IN->my < y + h; }
static int clicked(float x, float y, float w, float h) { return IN->mclick && hover(x, y, w, h); }

/* ---------- componentes ---------- */
#define MAIN_X 248.0f
#define MAIN_W (UI_W - MAIN_X - 32.0f)

/* botoes segmentados; devolve o indice escolhido */
static int segmented(float right, float y, const char *const *opts, int n, int sel)
{
    float pad = 14, h = 34, w = 8, x;
    int i, ret = sel;
    for (i = 0; i < n; i++) w += text_w(F_MED, 13.5f, opts[i]) + 2 * pad + 2;
    x = right - w;
    rrect(x, y, w, h, 9, C_PANEL, 255);
    x += 4;
    for (i = 0; i < n; i++) {
        float bw = text_w(F_MED, 13.5f, opts[i]) + 2 * pad;
        int hv = hover(x, y + 4, bw, h - 8);
        if (i == sel) rrect(x, y + 4, bw, h - 8, 6, C_YELLOW, 255);
        else if (hv) rrect(x, y + 4, bw, h - 8, 6, 0x21445F, 255);
        text(F_MED, 13.5f, x + bw / 2, y + 22, i == sel ? C_DARK : (hv ? C_TEXT : C_MUTED), 1, opts[i]);
        if (clicked(x, y + 4, bw, h - 8)) ret = i;
        x += bw + 2;
    }
    return ret;
}

/* linha de configuracao com titulo e descricao */
static void row(float y, const char *title, const char *desc)
{
    rrect(MAIN_X, y + 53, MAIN_W, 1, 0, C_LINE, 255);
    text(F_MED, 15, MAIN_X, y + (desc ? 23 : 32), C_TEXT, 0, title);
    if (desc) text(F_REG, 12.5f, MAIN_X, y + 42, C_MUTED, 0, desc);
}

static void section(float y, const char *t, const char *link, int link_page, Ui *ui)
{
    text(F_BOLD, 11.5f, MAIN_X, y, C_MUTED, 0, t);
    if (link) {
        float w = text_w(F_MED, 13, link);
        int hv = hover(MAIN_X + MAIN_W - w - 18, y - 14, w + 18, 20);
        text(F_MED, 13, MAIN_X + MAIN_W - 18, y, hv ? C_YELLOW : C_TEXT, 2, link);
        tri(MAIN_X + MAIN_W - 10, y - 9, MAIN_X + MAIN_W - 10, y - 1, MAIN_X + MAIN_W - 4, y - 5, hv ? C_YELLOW : C_TEXT);
        if (IN->mclick && hv) ui->page = link_page;
    }
}

/* slider 0..100 */
static int slider(Ui *ui, int id, float right, float y, int v)
{
    float w = 260, x = right - w - 56, ty = y + 17;
    char s[16];
    if (IN->mclick && hover(x - 6, ty - 12, w + 12, 24)) ui->drag = id;
    if (ui->drag == id) {
        if (!IN->mdown) ui->drag = 0;
        else v = (int)(clampf((IN->mx - x) / w, 0, 1) * 100 + 0.5f);
    }
    if (hover(x - 6, ty - 12, w + 12, 24) && IN->wheel != 0) v = (int)clampf((float)v + IN->wheel * 5, 0, 100);
    rrect(x, ty - 3, w, 6, 3, C_PANEL2, 255);
    rrect(x, ty - 3, w * (float)v / 100, 6, 3, C_YELLOW, 255);
    rrect(x + w * (float)v / 100 - 9, ty - 9, 18, 18, 9, C_TEXT, 255);
    rrect(x + w * (float)v / 100 - 5, ty - 5, 10, 10, 5, C_ORANGE, 255);
    snprintf(s, sizeof s, "%d%%", v);
    text(F_MED, 14, right, ty + 5, C_TEXT, 2, s);
    return v;
}

static void dot(float x, float y, uint32_t c, int hollow)
{
    if (hollow) rrect_border(x, y, 8, 8, 4, 1.4f, c, C_BG, 255);
    else rrect(x, y, 8, 8, 4, c, 255);
}

/* icones da barra lateral (desenhos simples) */
static void icon(int k, float x, float y, uint32_t c)
{
    switch (k) {
    case 0: tri(x + 3, y + 2, x + 3, y + 14, x + 14, y + 8, c); break;                       /* jogar */
    case 1: rrect_border(x, y + 2, 16, 12, 2, 1.6f, c, C_SIDE, 255);                            /* imagem */
            tri(x + 3, y + 12, x + 7, y + 7, x + 10, y + 12, c); rrect(x + 10, y + 5, 3, 3, 1.5f, c, 255); break;
    case 2: rrect(x + 1, y + 6, 4, 5, 1, c, 255); tri(x + 4, y + 8.5f, x + 10, y + 3, x + 10, y + 14, c);  /* som */
            rrect(x + 12, y + 6, 2, 5, 1, c, 255); break;
    case 3: rrect_border(x, y + 4, 17, 10, 5, 1.6f, c, C_SIDE, 255);                            /* controle */
            rrect(x + 3.5f, y + 8, 5, 1.6f, 0.8f, c, 255); rrect(x + 5.2f, y + 6.3f, 1.6f, 5, 0.8f, c, 255);
            rrect(x + 11, y + 7, 2.2f, 2.2f, 1.1f, c, 255); rrect(x + 13, y + 9.4f, 2.2f, 2.2f, 1.1f, c, 255); break;
    case 4: rrect_border(x + 1, y + 1, 14, 15, 2, 1.6f, c, C_SIDE, 255);                        /* memory card */
            rrect(x + 4, y + 4, 8, 4, 1, c, 255); break;
    case 5: rrect_border(x + 2, y + 2, 12, 12, 2, 1.6f, c, C_SIDE, 255);                        /* mods (estrela de 4 pontas) */
            tri(x + 8, y - 1, x + 5.5f, y + 8, x + 10.5f, y + 8, c); tri(x + 8, y + 17, x + 5.5f, y + 8, x + 10.5f, y + 8, c);
            tri(x - 1, y + 8, x + 8, y + 5.5f, x + 8, y + 10.5f, c); tri(x + 17, y + 8, x + 8, y + 5.5f, x + 8, y + 10.5f, c); break;
    case 6: rrect_border(x, y, 16, 16, 8, 1.6f, c, C_SIDE, 255);                                /* sobre */
            rrect(x + 7.2f, y + 7, 1.6f, 5.5f, 0.8f, c, 255); rrect(x + 7.2f, y + 3.6f, 1.6f, 1.6f, 0.8f, c, 255); break;
    }
}

/* ---------- telas ---------- */
static const char *const page_names[UI_NPAGES] = { "Jogar", "Imagem", "Som e vídeos", "Controles", "Saves", "Mods", "Sobre" };
static const char *const btn_names[DW_NBUTTONS] = { "Direcional ↑", "Direcional ↓", "Direcional ←", "Direcional →",
    "✕  (X)", "○  (Bolinha)", "□  (Quadrado)", "△  (Triângulo)", "L1", "R1", "L2", "R2", "Start", "Select" };

static void key_display(const char *cfgv, char *out, size_t n)
{
    static const char *const tr[][2] = { {"Up", "Seta ↑"}, {"Down", "Seta ↓"}, {"Left", "Seta ←"}, {"Right", "Seta →"},
        {"Return", "Enter"}, {"Space", "Espaço"}, {"Left Shift", "Shift esq."}, {"Right Shift", "Shift dir."},
        {"Left Ctrl", "Ctrl esq."}, {"Right Ctrl", "Ctrl dir."}, {"Left Alt", "Alt"}, {"Right Alt", "AltGr"} };
    char tmp[96], *tok;
    size_t i;
    out[0] = 0;
    snprintf(tmp, sizeof tmp, "%s", cfgv);
    for (tok = strtok(tmp, ","); tok; tok = strtok(NULL, ",")) {
        const char *d;
        size_t l;
        while (*tok == ' ') tok++;
        l = strlen(tok); while (l && tok[l - 1] == ' ') tok[--l] = 0;
        d = tok;
        for (i = 0; i < sizeof tr / sizeof tr[0]; i++) if (!strcmp(tok, tr[i][0])) d = tr[i][1];
        if (out[0]) strncat(out, "  ·  ", n - strlen(out) - 1);
        strncat(out, d, n - strlen(out) - 1);
    }
    if (!out[0]) snprintf(out, n, "—");
}

static void pad_display(const char *cfgv, char *out, size_t n)
{
    static const char *const tr[][2] = { {"sul", "A / ✕"}, {"leste", "B / ○"}, {"oeste", "X / □"}, {"norte", "Y / △"},
        {"lb", "LB / L1"}, {"rb", "RB / R1"}, {"lt", "LT / L2"}, {"rt", "RT / R2"}, {"l3", "L3"}, {"r3", "R3"},
        {"start", "Start"}, {"select", "Select"}, {"back", "Select"}, {"dpup", "Direcional ↑"}, {"dpdown", "Direcional ↓"},
        {"dpleft", "Direcional ←"}, {"dpright", "Direcional →"} };
    char tmp[96], *tok;
    size_t i;
    out[0] = 0;
    snprintf(tmp, sizeof tmp, "%s", cfgv);
    for (tok = strtok(tmp, ","); tok; tok = strtok(NULL, ",")) {
        const char *d;
        size_t l;
        while (*tok == ' ') tok++;
        l = strlen(tok); while (l && tok[l - 1] == ' ') tok[--l] = 0;
        d = tok;
        for (i = 0; i < sizeof tr / sizeof tr[0]; i++) if (!strcmp(tok, tr[i][0])) d = tr[i][1];
        if (out[0]) strncat(out, "  ·  ", n - strlen(out) - 1);
        strncat(out, d, n - strlen(out) - 1);
    }
    if (!out[0]) snprintf(out, n, "—");
}

static const char *const onoff[] = { "Desligado", "Ligado" };
static const char *const naosim[] = { "Não", "Sim" };
static const char *const escalas[] = { "1×", "2×", "3×", "4×", "5×" };
static const char *const props[] = { "4:3", "16:9" };
static const char *const imgq[] = { "Nítida", "Suavizada" };
static const char *const resol[] = { "1× original", "2×", "3×", "4×" };

static void page_play(Ui *ui, float y)
{
    /* faixa de dicas, como o aviso de atualizacao da referencia */
    rrect(MAIN_X, y, MAIN_W, 62, 10, 0x2A2412, 255);
    rrect(MAIN_X, y, 4, 62, 2, C_YELLOW, 255);
    text(F_BOLD, 14, MAIN_X + 22, y + 26, C_TEXT, 0, "Tudo pronto para jogar");
    text(F_REG, 12.5f, MAIN_X + 22, y + 46, C_MUTED, 0, "Alt+Enter alterna a tela cheia  ·  F12 tira uma foto da tela  ·  o save fica em cartao1.mcd");
    y += 94;
    section(y, "IMAGEM E SOM", "Todas as configurações", UI_PAGE_IMAGE, ui);
    y += 12;
    row(y, "Resolução interna", "Mais nítido e sem tremor nos modelos 3D");
    dw_cfg.resolucao = segmented(MAIN_X + MAIN_W, y + 10, resol, 4, dw_cfg.resolucao - 1) + 1;
    y += 54;
    row(y, "Tamanho da janela", "Tamanho inicial; a janela pode ser redimensionada");
    dw_cfg.escala = segmented(MAIN_X + MAIN_W, y + 10, escalas, 5, (dw_cfg.escala > 5 ? 5 : dw_cfg.escala) - 1) + 1;
    y += 54;
    row(y, "Tela cheia", "Alt+Enter também alterna durante o jogo");
    dw_cfg.tela_cheia = segmented(MAIN_X + MAIN_W, y + 10, onoff, 2, dw_cfg.tela_cheia);
    y += 54;
    row(y, "Volume", NULL);
    dw_cfg.volume = slider(ui, 1, MAIN_X + MAIN_W, y + 10, dw_cfg.volume);
    y += 54;
    row(y, "Vídeos", "Abertura e finais (o START pula)");
    dw_cfg.videos = segmented(MAIN_X + MAIN_W, y + 10, naosim, 2, dw_cfg.videos);
}

static void page_image(Ui *ui, float y)
{
    (void)ui;
    section(y, "JANELA", NULL, 0, ui);
    y += 12;
    row(y, "Tamanho da janela", "Tamanho inicial; a janela pode ser redimensionada");
    dw_cfg.escala = segmented(MAIN_X + MAIN_W, y + 10, escalas, 5, (dw_cfg.escala > 5 ? 5 : dw_cfg.escala) - 1) + 1;
    y += 50;
    row(y, "Tela cheia", "Alt+Enter também alterna durante o jogo");
    dw_cfg.tela_cheia = segmented(MAIN_X + MAIN_W, y + 10, onoff, 2, dw_cfg.tela_cheia);
    y += 70;
    section(y, "IMAGEM", NULL, 0, ui);
    y += 12;
    row(y, "Resolução interna", "Mais nítido e sem tremor nos modelos 3D");
    dw_cfg.resolucao = segmented(MAIN_X + MAIN_W, y + 10, resol, 4, dw_cfg.resolucao - 1) + 1;
    y += 50;
    row(y, "Proporção", "4:3 como no original · 16:9 mostra mais cenário dos lados");
    dw_cfg.widescreen = segmented(MAIN_X + MAIN_W, y + 10, props, 2, dw_cfg.widescreen ? 1 : 0);
    dw_cfg.proporcao = 0;
    y += 50;
    row(y, "Pixels", "Nítidos como no original ou suavizados");
    dw_cfg.suavizar = segmented(MAIN_X + MAIN_W, y + 10, imgq, 2, dw_cfg.suavizar);
    y += 50;
    row(y, "60 fps suave", "Quadros intermediários; o jogo continua na mesma velocidade");
    dw_cfg.suave = segmented(MAIN_X + MAIN_W, y + 10, onoff, 2, dw_cfg.suave);
    y += 50;
    {
        static const char *const desenho[] = { "Placa de vídeo", "Processador" };
        row(y, "Desenho", "Placa de vídeo é bem mais rápida; processador se der problema");
        dw_cfg.processador = segmented(MAIN_X + MAIN_W, y + 10, desenho, 2, dw_cfg.processador);
    }
}

static void page_sound(Ui *ui, float y)
{
    section(y, "SOM", NULL, 0, ui);
    y += 12;
    row(y, "Som", "Música e efeitos (o código de som original do jogo)");
    dw_cfg.som = segmented(MAIN_X + MAIN_W, y + 10, onoff, 2, dw_cfg.som);
    y += 54;
    row(y, "Volume geral", NULL);
    dw_cfg.volume = slider(ui, 1, MAIN_X + MAIN_W, y + 10, dw_cfg.volume);
    y += 54;
    row(y, "Volume dos vídeos", NULL);
    dw_cfg.volume_videos = slider(ui, 2, MAIN_X + MAIN_W, y + 10, dw_cfg.volume_videos);
    y += 74;
    section(y, "VÍDEOS", NULL, 0, ui);
    y += 12;
    row(y, "Mostrar vídeos", "Abertura e finais (o START pula)");
    dw_cfg.videos = segmented(MAIN_X + MAIN_W, y + 10, naosim, 2, dw_cfg.videos);
}

static void chip(float x, float y, float w, const char *s, int active, int hv, double t)
{
    if (active) {
        int a = (int)(160 + 95 * sin(t * 6));
        rrect_border(x, y, w, 26, 7, 1.5f, C_YELLOW, 0x2A2412, 255);
        text(F_MED, 12.5f, x + w / 2, y + 17.5f, C_YELLOW, 1, s);
        (void)a;
    } else {
        rrect(x, y, w, 26, 7, hv ? 0x21445F : C_PANEL, 255);
        text(F_MED, 12.5f, x + w / 2, y + 17.5f, hv ? C_TEXT : C_MUTED, 1, s);
    }
}

static void page_controls(Ui *ui, float y)
{
    float colk = MAIN_X + 180, colp = MAIN_X + 180 + 252, cw = 240;
    int i;
    char s[160];
    text(F_BOLD, 11.5f, MAIN_X, y, C_MUTED, 0, "COMANDO");
    text(F_BOLD, 11.5f, colk + cw / 2, y, C_MUTED, 1, "TECLADO");
    text(F_BOLD, 11.5f, colp + cw / 2, y, C_MUTED, 1, "CONTROLE");
    {
        float w = text_w(F_MED, 12.5f, "Restaurar padrão");
        int hv = hover(MAIN_X + MAIN_W - w, 50, w, 20);
        text(F_MED, 13, MAIN_X + MAIN_W, 64, hv ? C_YELLOW : C_CYAN, 2, "Restaurar padrão");
        if (IN->mclick && hv && !ui->capturing) {
            for (i = 0; i < DW_NBUTTONS; i++) { strcpy(dw_cfg.teclas[i], dw_cfg_padrao.teclas[i]); strcpy(dw_cfg.controle[i], dw_cfg_padrao.controle[i]); }
        }
    }
    y += 10;
    for (i = 0; i < DW_NBUTTONS; i++) {
        float ry = y + (float)i * 28.0f;
        int act_k = ui->capturing && ui->cap_row == i && !ui->cap_pad, act_p = ui->capturing && ui->cap_row == i && ui->cap_pad;
        text(F_MED, 13.5f, MAIN_X, ry + 18, C_TEXT, 0, btn_names[i]);
        if (act_k) snprintf(s, sizeof s, "Aperte uma tecla…");
        else key_display(dw_cfg.teclas[i], s, sizeof s);
        chip(colk, ry, cw, s, act_k, hover(colk, ry, cw, 26), IN->time);
        if (act_p) snprintf(s, sizeof s, "Aperte no controle…");
        else pad_display(dw_cfg.controle[i], s, sizeof s);
        chip(colp, ry, cw, s, act_p, hover(colp, ry, cw, 26), IN->time);
        if (!ui->capturing && clicked(colk, ry, cw, 26)) { ui->capturing = 1; ui->cap_row = i; ui->cap_pad = 0; }
        if (!ui->capturing && clicked(colp, ry, cw, 26)) { ui->capturing = 1; ui->cap_row = i; ui->cap_pad = 1; }
    }
    if (ui->capturing) {
        if (IN->key_esc) ui->capturing = 0;
        else if (!ui->cap_pad && IN->key_name && IN->key_name[0]) {
            snprintf(dw_cfg.teclas[ui->cap_row], sizeof dw_cfg.teclas[0], "%s", IN->key_name);
            ui->capturing = 0;
        } else if (ui->cap_pad && IN->pad_name && IN->pad_name[0]) {
            snprintf(dw_cfg.controle[ui->cap_row], sizeof dw_cfg.controle[0], "%s", IN->pad_name);
            ui->capturing = 0;
        } else if (IN->mclick && !hover(colk, y, cw * 2 + 12, 28.0f * DW_NBUTTONS)) ui->capturing = 0;
    }
}

static int button(float x, float y, float w, float h, const char *t, int primary)
{
    int hv = hover(x, y, w, h);
    if (primary) rrect_grad(x, y, w, h, 9, hv ? 0xFFD54A : C_YELLOW, hv ? 0xFF8C2A : C_ORANGE);
    else rrect(x, y, w, h, 9, hv ? 0x274E6C : C_PANEL2, 255);
    text(F_MED, 14, x + w / 2, y + h / 2 + 5, primary ? C_DARK : C_TEXT, 1, t);
    return clicked(x, y, w, h);
}

static void page_saves(Ui *ui, float y)
{
    char s[200];
    rrect(MAIN_X, y, MAIN_W, 150, 12, C_PANEL, 255);
    icon(4, MAIN_X + 24, y + 26, C_YELLOW);
    text(F_BOLD, 17, MAIN_X + 54, y + 40, C_TEXT, 0, "Memory card (porta 1)");
    if (ui->card_exists) {
        snprintf(s, sizeof s, "%d %s do Digimon World  ·  %d de 15 blocos usados", ui->card_saves,
                 ui->card_saves == 1 ? "save" : "saves", ui->card_blocks);
        text(F_REG, 13.5f, MAIN_X + 54, y + 66, C_MUTED, 0, s);
    } else text(F_REG, 13.5f, MAIN_X + 54, y + 66, C_MUTED, 0, "Ainda não existe: é criado quando o jogo salva pela primeira vez.");
    text(F_REG, 12, MAIN_X + 54, y + 90, C_DIM, 0, ui->card_path);
    if (button(MAIN_X + 54, y + 104, 170, 34, "Abrir a pasta", 0)) ui->action = UI_OPEN_FOLDER;
    if (ui->card_exists && button(MAIN_X + 236, y + 104, 230, 34, "Fazer cópia de segurança", 0)) ui->action = UI_BACKUP_CARD;
    if (button(MAIN_X + MAIN_W - 200, y + 104, 180, 34, "Capturas de tela (F12)", 0)) ui->action = UI_OPEN_SHOTS;
    y += 180;
    section(y, "DICAS", NULL, 0, ui);
    text(F_REG, 13.5f, MAIN_X, y + 30, C_TEXT, 0, "• O arquivo cartao1.mcd tem o formato dos emuladores (DuckStation .mcd, ePSXe .mcr).");
    text(F_REG, 13.5f, MAIN_X, y + 54, C_TEXT, 0, "• Para usar um save de emulador, copie o arquivo para a pasta com o nome cartao1.mcd.");
    text(F_REG, 13.5f, MAIN_X, y + 78, C_TEXT, 0, "• Faça cópias de segurança antes de trocar de save.");
    if (ui->message[0]) text(F_MED, 13.5f, MAIN_X, y + 116, C_GREEN, 0, ui->message);
    y += 140;
    section(y, "QUANDO ALGO DER ERRADO", NULL, 0, ui);
    text(F_REG, 13.5f, MAIN_X, y + 30, C_TEXT, 0, "Jogue gravando, repita o problema e feche o jogo. Os arquivos ficam na pasta Depuracao.");
    if (button(MAIN_X, y + 46, 280, 34, "Jogar gravando para depuração", 0)) ui->action = UI_PLAY_DEBUG;
}

static void page_mods(Ui *ui, float y)
{
    static const char *const onoff[] = { "Desligado", "Ligado" };
    (void)ui;
    text(F_REG, 13.5f, MAIN_X, y + 20, C_MUTED, 0, "Mudanças opcionais no jogo. Desligadas, o jogo fica como o original (com as correções).");
    y += 58;
    section(y, "VISUAL", NULL, 0, ui);
    y += 12;
    row(y, "Digimon 3D no cenário", "Digimon que o jogo desenha como figura plana viram o modelo 3D");
    dw_cfg.mod_sprite_npcs = segmented(MAIN_X + MAIN_W, y + 10, onoff, 2, dw_cfg.mod_sprite_npcs);
    y += 70;
    section(y, "GINÁSIO", NULL, 0, ui);
    y += 12;
    row(y, "Bonus Try com super ajuda", "Roletas procuram o símbolo certo na volta toda (do Vicen04)");
    dw_cfg.mod_bonus_super = segmented(MAIN_X + MAIN_W, y + 10, onoff, 2, dw_cfg.mod_bonus_super);
    y += 70;
    section(y, "CONTROLES", NULL, 0, ui);
    y += 12;
    row(y, "Correr no R1", "Segurar R1 no mapa corre; andar devagar passa para o R2");
    dw_cfg.mod_run = segmented(MAIN_X + MAIN_W, y + 10, onoff, 2, dw_cfg.mod_run);
    y += 50;
    row(y, "Velocidade da batalha no R2", "R2 na batalha alterna entre x1 e x2");
    dw_cfg.mod_battle_speed = segmented(MAIN_X + MAIN_W, y + 10, onoff, 2, dw_cfg.mod_battle_speed);
}

static void page_about(Ui *ui, float y)
{
    char s[160];
    snprintf(s, sizeof s, "Port nativo para Windows · versão %s", ui->version);
    text(F_BOLD, 17, MAIN_X, y + 6, C_TEXT, 0, s);
    text(F_REG, 13.5f, MAIN_X, y + 36, C_MUTED, 0, "O código vem da decompilação jype0/dw_decomp, com 60 fps e correções do dw1horizon.");
    text(F_REG, 13.5f, MAIN_X, y + 58, C_MUTED, 0, "Gráficos, som, CD, vídeos e memory card do PlayStation foram reimplementados.");
    text(F_REG, 13.5f, MAIN_X, y + 80, C_MUTED, 0, "Nada do jogo acompanha o port: os dados vêm da sua própria cópia do disco.");
    y += 120;
    rrect(MAIN_X, y, MAIN_W, 70, 12, C_PANEL, 255);
    text(F_MED, 14, MAIN_X + 22, y + 30, C_TEXT, 0, "Código-fonte");
    text(F_REG, 13, MAIN_X + 22, y + 52, C_CYAN, 0, ui->url);
    if (button(MAIN_X + MAIN_W - 150, y + 18, 130, 34, "Abrir", 0)) ui->action = UI_OPEN_URL;
    y += 104;
    section(y, "ATALHOS NO JOGO", NULL, 0, ui);
    text(F_REG, 13.5f, MAIN_X, y + 30, C_TEXT, 0, "Alt+Enter  tela cheia     F12  foto da tela     Shift ao abrir  mostra este menu");
    y += 66;
    text(F_REG, 11.5f, MAIN_X, y + 20, C_DIM, 0, "Digimon World © Bandai. Fontes Poppins e Archivo Black (SIL Open Font License).");
}

/* ---------- quadro ---------- */
void ui_init(Ui *ui)
{
    memset(ui, 0, sizeof *ui);
    ui->page = UI_PAGE_PLAY;
    ui->version = "";
    ui->url = "";
}

void ui_frame(Ui *ui, uint32_t *fb, int fw, int fh, float scale, const UiInput *in)
{
    int i;
    float y;
    fonts_init();
    FB = fb; FW = fw; FH = fh; S = scale; IN = in;
    clip_y0 = 0; clip_y1 = 1e9f;
    ui->action = UI_NONE;
    for (i = 0; i < fw * fh; i++) fb[i] = 0xFF000000u | C_BG;

    /* barra lateral */
    rrect(0, 0, 220, UI_H, 0, C_SIDE, 255);
    text(F_LOGO, 36, 24 + 2, 62 + 3, 0x123E7A, 0, "DIGIMON");
    text(F_LOGO, 36, 24, 62, C_YELLOW, 0, "DIGIMON");
    text(F_LOGO, 19, 25, 86, C_CYAN, 0, "WORLD");
    rrect(24, 96, 92, 18, 5, C_ORANGE, 255);
    text(F_BOLD, 10.5f, 70, 109, C_DARK, 1, "PORT NATIVO");
    for (i = 0; i < UI_NPAGES; i++) {
        float iy = 138 + (float)i * 46;
        int sel = ui->page == i, hv = hover(10, iy, 200, 40) && !ui->capturing;
        if (sel) { rrect(10, iy, 200, 40, 9, C_PANEL, 255); }
        else if (hv) rrect(10, iy, 200, 40, 9, 0x112438, 255);
        icon(i, 26, iy + 12, sel ? C_YELLOW : (hv ? C_TEXT : C_MUTED));
        text(sel ? F_BOLD : F_MED, 15, 54, iy + 26, sel || hv ? C_TEXT : C_MUTED, 0, page_names[i]);
        if (hv && in->mclick) ui->page = i;
    }
    /* cartoes do rodape lateral */
    {
        int hv = hover(10, 470, 200, 54);
        rrect(10, 470, 200, 54, 10, hv ? 0x1C5577 : 0x17496A, 255);
        text(F_BOLD, 13, 24, 492, C_TEXT, 0, "Código no GitHub");
        text(F_REG, 11, 24, 510, 0xBFE6F2, 0, "PabloVMartins/DW1-Port");
        if (hv && in->mclick) ui->action = UI_OPEN_URL;
    }
    {
        char s[48];
        rrect(10, 534, 200, 40, 10, 0x2A2412, 255);
        rrect(10, 534, 4, 40, 2, C_YELLOW, 255);
        snprintf(s, sizeof s, "v%s", ui->version);
        text(F_BOLD, 13.5f, 26, 559, C_YELLOW, 0, s);
        text(F_REG, 12, 26 + text_w(F_BOLD, 13.5f, s) + 10, 559, C_MUTED, 0, "experimental");
    }

    /* cabecalho */
    text(F_BOLD, 30, MAIN_X, 66, C_TEXT, 0, page_names[ui->page]);
    text(F_REG, 13.5f, MAIN_X, 92, C_MUTED, 0, "Digimon World  ·  PlayStation (EUA, SLUS-01032)");
    {
        float x = MAIN_X;
        char s[160];
        dot(x, 108, ui->data_ok ? C_GREEN : C_RED, 0);
        x += 14 + text(F_REG, 13, x + 14, 116, C_TEXT, 0, ui->data_ok ? "Dados do jogo" : "Dados do jogo não encontrados") + 22;
        if (ui->card_exists) { snprintf(s, sizeof s, "Memory card · %d %s", ui->card_saves, ui->card_saves == 1 ? "save" : "saves"); dot(x, 108, C_GREEN, 0); }
        else { snprintf(s, sizeof s, "Memory card · novo"); dot(x, 108, C_YELLOW, 0); }
        x += 14 + text(F_REG, 13, x + 14, 116, C_TEXT, 0, s) + 22;
        if (ui->pad_name[0]) { snprintf(s, sizeof s, "Controle · %s", ui->pad_name); dot(x, 108, C_CYAN, 0); }
        else { snprintf(s, sizeof s, "Nenhum controle (teclado)"); dot(x, 108, C_MUTED, 1); }
        text(F_REG, 13, x + 14, 116, C_TEXT, 0, s);
    }

    /* conteudo */
    y = 150;
    switch (ui->page) {
    case UI_PAGE_PLAY: page_play(ui, y); break;
    case UI_PAGE_IMAGE: page_image(ui, y + 14); break;
    case UI_PAGE_SOUND: page_sound(ui, y + 14); break;
    case UI_PAGE_CONTROLS: page_controls(ui, y + 2); break;
    case UI_PAGE_SAVES: page_saves(ui, y); break;
    case UI_PAGE_MODS: page_mods(ui, y + 14); break;
    default: page_about(ui, y + 10); break;
    }

    /* rodape */
    rrect(220, UI_H - 62, UI_W - 220, 1, 0, C_LINE, 255);
    {
        int hv = hover(MAIN_X, UI_H - 44, 300, 28);
        rrect_border(MAIN_X, UI_H - 40, 20, 20, 5, 1.6f, dw_cfg.configurador ? C_YELLOW : C_MUTED,
                     dw_cfg.configurador ? C_YELLOW : C_BG, 255);
        if (dw_cfg.configurador) {
            line(MAIN_X + 5, UI_H - 30.5f, MAIN_X + 8.5f, UI_H - 26.5f, 2.2f, C_DARK);
            line(MAIN_X + 8.5f, UI_H - 26.5f, MAIN_X + 15, UI_H - 34, 2.2f, C_DARK);
        }
        text(F_REG, 13, MAIN_X + 30, UI_H - 25, hv ? C_TEXT : C_MUTED, 0, "Mostrar este menu ao abrir o jogo");
        if (hv && in->mclick) dw_cfg.configurador = !dw_cfg.configurador;
    }
    if (button(UI_W - 32 - 190 - 110, UI_H - 52, 100, 42, "Sair", 0)) ui->action = UI_QUIT;
    {
        float bx = UI_W - 32 - 190, by = UI_H - 52;
        int hv = hover(bx, by, 190, 42);
        rrect_grad(bx, by, 190, 42, 10, hv ? 0xFFD54A : C_YELLOW, hv ? 0xFF8C2A : C_ORANGE);
        tri(bx + 62, by + 14, bx + 62, by + 28, bx + 74, by + 21, C_DARK);
        text(F_BOLD, 16, bx + 84, by + 27, C_DARK, 0, "Jogar");
        if (clicked(bx, by, 190, 42)) ui->action = UI_PLAY;
    }
    if (!ui->capturing) {
        if (in->key_enter || in->pad_start) ui->action = UI_PLAY;
        if (in->key_esc) ui->action = UI_QUIT;
    }
}
