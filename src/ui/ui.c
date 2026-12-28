/* Port launcher (see ui.h). Palette taken from Digimon World 1: navy blue of the
   text boxes, cyan of the borders, yellow/orange of the logo, green of the title-screen grid. */
#include "ui.h"
#include "../platform/config.h"
#include "../platform/test_panel.h"
#include "../platform/settings.h"
#include "../platform/updater.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "third_party/stb_truetype.h"

/* launcher language: 0 = Portuguese (Brazil), 1 = English (dw_cfg.language, "auto" resolved at start) */
int dw_ui_en;
#define T(pt, en) (dw_ui_en ? (en) : (pt))

/* embedded fonts (generated at build time from assets/fonts) */
extern const unsigned char dw_font_regular[], dw_font_medium[], dw_font_bold[], dw_font_logo[];
extern const unsigned char dw_logo[];   /* assets/logo.pal256: 256 colours + LOGO_W x LOGO_H indexes */
enum { LOGO_W = 400, LOGO_H = 224 };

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

/* ---------- drawing ---------- */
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

/* rounded rectangle with antialiasing (logical coordinates); alpha 0..255 */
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
            /* coverage at the straight edges */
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
        /* draws stripe i clipping the rounded rectangle */
        clip_y0 = yy > sv0 ? yy : sv0; clip_y1 = yy + 1.0f / S < sv1 ? yy + 1.0f / S : sv1;
        rrect(x, y, w, h, r, c, 255);
        clip_y0 = sv0; clip_y1 = sv1;
    }
}

/* filled triangle with 4x4 supersampling */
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

/* thick line (quad made of two triangles) */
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

/* symbols the font lacks (arrows and PlayStation buttons): drawn as vectors.
   Returns the advance in logical units, or -1 if cp is not one of those symbols. */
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

/* text width in logical units */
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

/* draws with the baseline at y; align: 0 left, 1 centre, 2 right; returns the width */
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

/* ---------- input ---------- */
static const UiInput *IN;
static int hover(float x, float y, float w, float h) { return IN->mx >= x && IN->mx < x + w && IN->my >= y && IN->my < y + h; }
static int clicked(float x, float y, float w, float h) { return IN->mclick && hover(x, y, w, h); }

/* ---------- componentes ---------- */
#define MAIN_X 248.0f
#define MAIN_W (UI_W - MAIN_X - 32.0f)

/* segmented buttons; returns the chosen index */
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

/* settings row with title and description */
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

/* sidebar icons (simple drawings) */
static void icon(int k, float x, float y, uint32_t c)
{
    switch (k) {
    case 0: tri(x + 3, y + 2, x + 3, y + 14, x + 14, y + 8, c); break;                       /* jogar */
    case 1: rrect_border(x, y + 2, 16, 12, 2, 1.6f, c, C_SIDE, 255);                            /* image */
            tri(x + 3, y + 12, x + 7, y + 7, x + 10, y + 12, c); rrect(x + 10, y + 5, 3, 3, 1.5f, c, 255); break;
    case 2: rrect(x + 1, y + 6, 4, 5, 1, c, 255); tri(x + 4, y + 8.5f, x + 10, y + 3, x + 10, y + 14, c);  /* sound */
            rrect(x + 12, y + 6, 2, 5, 1, c, 255); break;
    case 3: rrect_border(x, y + 4, 17, 10, 5, 1.6f, c, C_SIDE, 255);                            /* controle */
            rrect(x + 3.5f, y + 8, 5, 1.6f, 0.8f, c, 255); rrect(x + 5.2f, y + 6.3f, 1.6f, 5, 0.8f, c, 255);
            rrect(x + 11, y + 7, 2.2f, 2.2f, 1.1f, c, 255); rrect(x + 13, y + 9.4f, 2.2f, 2.2f, 1.1f, c, 255); break;
    case 4: rrect_border(x + 1, y + 1, 14, 15, 2, 1.6f, c, C_SIDE, 255);                        /* memory card */
            rrect(x + 4, y + 4, 8, 4, 1, c, 255); break;
    case 5: rrect_border(x + 2, y + 2, 12, 12, 2, 1.6f, c, C_SIDE, 255);                        /* mods (4-point star) */
            tri(x + 8, y - 1, x + 5.5f, y + 8, x + 10.5f, y + 8, c); tri(x + 8, y + 17, x + 5.5f, y + 8, x + 10.5f, y + 8, c);
            tri(x - 1, y + 8, x + 8, y + 5.5f, x + 8, y + 10.5f, c); tri(x + 17, y + 8, x + 8, y + 5.5f, x + 8, y + 10.5f, c); break;
    case 6: rrect_border(x, y, 16, 16, 8, 1.6f, c, C_SIDE, 255);                                /* about */
            rrect(x + 7.2f, y + 7, 1.6f, 5.5f, 0.8f, c, 255); rrect(x + 7.2f, y + 3.6f, 1.6f, 1.6f, 0.8f, c, 255); break;
    }
}

/* ---------- telas ---------- */
static const char *const page_names_l[2][UI_NPAGES] = { { "Jogar", "Imagem", "Som e vídeos", "Controles", "Saves", "Mods", "Sobre" },
    { "Play", "Picture", "Sound & movies", "Controls", "Saves", "Mods", "About" } };
#define page_names page_names_l[dw_ui_en]
static const char *const btn_names_l[2][DW_NBUTTONS] = { { "Direcional ↑", "Direcional ↓", "Direcional ←", "Direcional →",
    "✕  (X)", "○  (Bolinha)", "□  (Quadrado)", "△  (Triângulo)", "L1", "R1", "L2", "R2", "Start", "Select" },
    { "D-pad ↑", "D-pad ↓", "D-pad ←", "D-pad →",
    "✕  (Cross)", "○  (Circle)", "□  (Square)", "△  (Triangle)", "L1", "R1", "L2", "R2", "Start", "Select" } };
#define btn_names btn_names_l[dw_ui_en]

static void key_display(const char *cfgv, char *out, size_t n)
{
    static const char *const tr_l[2][12][2] = { { {"Up", "Seta ↑"}, {"Down", "Seta ↓"}, {"Left", "Seta ←"}, {"Right", "Seta →"},
        {"Return", "Enter"}, {"Space", "Espaço"}, {"Left Shift", "Shift esq."}, {"Right Shift", "Shift dir."},
        {"Left Ctrl", "Ctrl esq."}, {"Right Ctrl", "Ctrl dir."}, {"Left Alt", "Alt"}, {"Right Alt", "AltGr"} },
        { {"Up", "Arrow ↑"}, {"Down", "Arrow ↓"}, {"Left", "Arrow ←"}, {"Right", "Arrow →"},
        {"Return", "Enter"}, {"Space", "Space"}, {"Left Shift", "Left Shift"}, {"Right Shift", "Right Shift"},
        {"Left Ctrl", "Left Ctrl"}, {"Right Ctrl", "Right Ctrl"}, {"Left Alt", "Alt"}, {"Right Alt", "AltGr"} } };
    const char *const (*tr)[2] = tr_l[dw_ui_en];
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
        for (i = 0; i < sizeof tr_l[0] / sizeof tr_l[0][0]; i++) if (!strcmp(tok, tr[i][0])) d = tr[i][1];
        if (out[0]) strncat(out, "  ·  ", n - strlen(out) - 1);
        strncat(out, d, n - strlen(out) - 1);
    }
    if (!out[0]) snprintf(out, n, "—");
}

static void pad_display(const char *cfgv, char *out, size_t n)
{
    static const char *const tr[][2] = { {"south", "A / ✕"}, {"east", "B / ○"}, {"west", "X / □"}, {"north", "Y / △"},
        {"lb", "LB / L1"}, {"rb", "RB / R1"}, {"lt", "LT / L2"}, {"rt", "RT / R2"}, {"l3", "L3"}, {"r3", "R3"},
        {"start", "Start"}, {"select", "Select"}, {"back", "Select"}, {"dpup", "↑"}, {"dpdown", "↓"},
        {"dpleft", "←"}, {"dpright", "→"} };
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

static const char *const onoff_l[2][2] = { { "Desligado", "Ligado" }, { "Off", "On" } };
#define onoff onoff_l[dw_ui_en]
static const char *const noyes_l[2][2] = { { "Não", "Sim" }, { "No", "Yes" } };
#define noyes noyes_l[dw_ui_en]
static const char *const escalas[] = { "1×", "2×", "3×", "4×", "5×" };
static const char *const props[] = { "4:3", "16:9" };
static const char *const imgq_l[2][2] = { { "Nítida", "Suavizada" }, { "Sharp", "Smooth" } };
#define imgq imgq_l[dw_ui_en]
static const char *const resolution_l[2][4] = { { "1× original", "2×", "3×", "4×" }, { "1× original", "2×", "3×", "4×" } };
#define resol resolution_l[dw_ui_en]

static const char *const languages[] = { "Português", "English" };

/* language row: the label is always shown in both languages */
static float lang_row(float y)
{
    int sel;
    row(y, "Idioma / Language", T("Idioma do menu", "Menu language"));
    sel = segmented(MAIN_X + MAIN_W, y + 10, languages, 2, dw_ui_en);
    if (sel != dw_ui_en) { dw_ui_en = sel; dw_cfg.language = sel; }
    return y + 70;
}

/* the right-most part of s that fits in w pixels (long paths are cut on the left) */
static const char *fit_tail(int f, float size, const char *s, float w)
{
    size_t n = strlen(s), i = 0;
    while (i < n && text_w(f, size, s + i) > w) { i++; while (i < n && ((unsigned char)s[i] & 0xC0) == 0x80) i++; }
    return s + i;
}

static int button(float x, float y, float w, float h, const char *t, int primary);

static int roms_ready(const Ui *ui)
{
    int i;
    for (i = 0; i < ui->nrom; i++) if (ui->rom[i].state != 1) return 0;
    return ui->nrom > 0;
}

/* asks for the discs in ui->rom, then installs: the game itself (first run) or the Digimon of the expanded mode */
static int must_install(const Ui *ui) { return !ui->data_ok || ui->need_species; }

static const char *install_error(int code)
{
    if (code == 5) return T("O resultado saiu diferente do esperado: a imagem de um dos discos pode estar danificada.", "The result is not the expected one: the image of one of the discs may be damaged.");
    if (code == 4) return T("Falhou ao gravar: falta espaço no disco ou a pasta não permite gravar.", "Failed to write: out of disk space or the folder is read-only.");
    return T("A instalação falhou. Confira o arquivo do disco e tente de novo.", "The install failed. Check the disc file and try again.");
}

static void page_install(Ui *ui, float y)
{
    int i;
    char s[1300];
    rrect(MAIN_X, y, MAIN_W, 62, 10, 0x2A1A1E, 255);
    rrect(MAIN_X, y, 4, 62, 2, C_RED, 255);
    if (!ui->data_ok) {
        text(F_BOLD, 14, MAIN_X + 22, y + 26, C_TEXT, 0, T("Falta instalar o jogo", "The game still needs to be installed"));
        text(F_REG, 12.5f, MAIN_X + 22, y + 46, C_MUTED, 0, T("Indique o disco do seu jogo e aperte Instalar. É feito uma vez só; depois o disco não é mais necessário.", "Point to your game disc and press Install. It is done once; the disc is not needed afterwards."));
    } else if (ui->installing) {   /* the page is full: the progress goes here */
        snprintf(s, sizeof s, T("Montando os Digimon novos... %d%%  (não feche o menu)", "Building the new Digimon... %d%%  (do not close the menu)"), ui->inst_pct);
        text(F_BOLD, 14, MAIN_X + 22, y + 26, C_TEXT, 0, s);
        rrect(MAIN_X + 22, y + 38, MAIN_W - 44, 10, 5, C_PANEL2, 255);
        if (ui->inst_pct > 0) rrect(MAIN_X + 22, y + 38, (MAIN_W - 44) * (float)ui->inst_pct / 100.0f, 10, 5, C_YELLOW, 255);
    } else if (ui->inst_err) {
        text(F_BOLD, 14, MAIN_X + 22, y + 26, C_RED, 0, T("A instalação falhou", "The install failed"));
        text(F_REG, 12.5f, MAIN_X + 22, y + 46, C_TEXT, 0, install_error(ui->inst_err));
    } else {
        text(F_BOLD, 14, MAIN_X + 22, y + 26, C_TEXT, 0, T("Falta montar os Digimon novos", "The new Digimon still need to be built"));
        text(F_REG, 12.5f, MAIN_X + 22, y + 46, C_MUTED, 0, T("Eles são feitos a partir dos seus outros discos. Depois de instalar, os discos não são mais necessários.", "They are made from your other discs. After the install, the discs are not needed any more."));
    }
    y += 94;
    section(y, T("DISCOS NECESSÁRIOS", "REQUIRED DISCS"), NULL, 0, ui);
    y += 16;
    for (i = 0; i < ui->nrom; i++) {
        float fx = MAIN_X, fw = MAIN_W - 130, fh = 38;
        int foc = ui->rom_focus == i, hvf = hover(fx, y + 26, fw, fh);
        const char *shown;
        float st = ui->nrom > 2 ? 16 : 89, sx = MAIN_X + (ui->nrom > 2 ? 340 : 0);   /* three discs: the state goes beside the title, to fit in the page */
        snprintf(s, sizeof s, "%s  ·  %s", ui->rom[i].title, ui->rom[i].serial);
        text(F_BOLD, 15, MAIN_X, y + 16, C_TEXT, 0, s);
        rrect_border(fx, y + 26, fw, fh, 8, foc ? 2 : 1, foc ? C_YELLOW : (hvf ? C_MUTED : C_LINE), 0x0A1522, 255);
        if (ui->rom[i].path[0]) {
            shown = fit_tail(F_MED, 14, ui->rom[i].path, fw - 28);
            text(F_MED, 14, fx + 14, y + 51, C_TEXT, 0, shown);
            if (foc && ((int)(IN->time * 2) & 1)) rrect(fx + 14 + text_w(F_MED, 14, shown) + 2, y + 35, 2, 20, 0, C_YELLOW, 255);
        } else {
            text(F_REG, 14, fx + 14, y + 51, C_DIM, 0, T("Caminho do .bin, .iso ou .cue (cole aqui ou use Procurar)", "Path of the .bin, .iso or .cue (paste here or use Browse)"));
            if (foc && ((int)(IN->time * 2) & 1)) rrect(fx + 14, y + 35, 2, 20, 0, C_YELLOW, 255);
        }
        if (clicked(fx, y + 26, fw, fh)) ui->rom_focus = i;
        else if (IN->mclick && !hvf) { if (ui->rom_focus == i && !hover(MAIN_X + fw + 12, y + 26, 118, fh)) ui->rom_focus = -1; }
        if (!ui->installing && button(MAIN_X + fw + 12, y + 26, 118, fh, T("Procurar...", "Browse..."), 0)) { ui->action = UI_ROM_BROWSE; ui->rom_act = i; }
        switch (ui->rom[i].state) {
        case 1: dot(sx + 6, y + st - 5, C_GREEN, 0); text(F_REG, 13, sx + 20, y + st, C_GREEN, 0, T("Disco reconhecido", "Disc recognized")); break;
        case 2: dot(sx + 6, y + st - 5, C_RED, 0); text(F_REG, 13, sx + 20, y + st, C_RED, 0, T("Não consegui abrir este arquivo", "Could not open this file")); break;
        case 3: snprintf(s, sizeof s, T("Este não é o disco certo (precisa ser o americano, %s)", "This is not the right disc (it must be the US one, %s)"), ui->rom[i].serial);
                dot(sx + 6, y + st - 5, C_RED, 0); text(F_REG, 13, sx + 20, y + st, C_RED, 0, s); break;
        default: dot(sx + 6, y + st - 5, C_MUTED, 1); text(F_REG, 13, sx + 20, y + st, C_MUTED, 0, T("Aguardando o caminho", "Waiting for the path")); break;
        }
        y += ui->nrom > 2 ? 78 : 112;
    }
    if (!ui->data_ok && (ui->installing || ui->inst_err)) {
        float bw = MAIN_W;
        rrect(MAIN_X, y, bw, 14, 7, C_PANEL2, 255);
        if (ui->installing && ui->inst_pct > 0) rrect(MAIN_X, y, bw * (float)ui->inst_pct / 100.0f, 14, 7, C_YELLOW, 255);
        if (ui->installing) {
            snprintf(s, sizeof s, T("Instalando... %d%%  (não feche o menu)", "Installing... %d%%  (do not close the menu)"), ui->inst_pct);
            text(F_REG, 13, MAIN_X, y + 36, C_TEXT, 0, s);
        } else
            text(F_REG, 13, MAIN_X, y + 36, C_RED, 0, install_error(ui->inst_err));
    }
}

static void page_play(Ui *ui, float y)
{
    static const char *const modes_l[2][2] = { { "Original", "Expandido" }, { "Original", "Expanded" } };
    if (!ui->data_ok) { page_install(ui, y); return; }
    /* mode of the game */
    rrect(MAIN_X, y, MAIN_W, 62, 10, 0x2A2412, 255);
    rrect(MAIN_X, y, 4, 62, 2, C_YELLOW, 255);
    text(F_BOLD, 14, MAIN_X + 22, y + 26, C_TEXT, 0, T("Modo de jogo", "Game mode"));
    text(F_REG, 12.5f, MAIN_X + 22, y + 46, C_MUTED, 0, dw_cfg.new_species ?
         T("Com Digimon novos de outros discos e memory card separado.", "New Digimon from other discs, and its own memory card.") :
         T("Só os Digimon do disco de Digimon World.", "Only the Digimon of the Digimon World disc."));
    if (ui->installing) segmented(MAIN_X + MAIN_W - 16, y + 14, modes_l[dw_ui_en], 2, dw_cfg.new_species);
    else dw_cfg.new_species = segmented(MAIN_X + MAIN_W - 16, y + 14, modes_l[dw_ui_en], 2, dw_cfg.new_species);
    if (ui->need_species) { page_install(ui, y + 78); return; }
    y += 94;
    section(y, T("IMAGEM E SOM", "PICTURE AND SOUND"), T("Todas as configurações", "All settings"), UI_PAGE_IMAGE, ui);
    y += 12;
    row(y, T("Resolução interna", "Internal resolution"), T("Mais nítido e sem tremor nos modelos 3D", "Sharper, and no jitter on 3D models"));
    dw_cfg.resolution = segmented(MAIN_X + MAIN_W, y + 10, resol, 4, dw_cfg.resolution - 1) + 1;
    y += 54;
    row(y, T("Tamanho da janela", "Window size"), T("Tamanho inicial; a janela pode ser redimensionada", "Starting size; the window can be resized"));
    dw_cfg.window_scale = segmented(MAIN_X + MAIN_W, y + 10, escalas, 5, (dw_cfg.window_scale > 5 ? 5 : dw_cfg.window_scale) - 1) + 1;
    y += 54;
    row(y, T("Tela cheia", "Fullscreen"), T("Alt+Enter também alterna durante o jogo", "Alt+Enter also toggles it while playing"));
    dw_cfg.fullscreen = segmented(MAIN_X + MAIN_W, y + 10, onoff, 2, dw_cfg.fullscreen);
    y += 54;
    row(y, T("Volume", "Volume"), NULL);
    dw_cfg.volume = slider(ui, 1, MAIN_X + MAIN_W, y + 10, dw_cfg.volume);
    y += 54;
    row(y, T("Vídeos", "Movies"), T("Abertura e finais (o START pula)", "Opening and endings (START skips)"));
    dw_cfg.videos = segmented(MAIN_X + MAIN_W, y + 10, noyes, 2, dw_cfg.videos);
    y += 54;
    lang_row(y);
}

static void page_image(Ui *ui, float y)
{
    (void)ui;
    section(y, T("JANELA", "WINDOW"), NULL, 0, ui);
    y += 12;
    row(y, T("Tamanho da janela", "Window size"), T("Tamanho inicial; a janela pode ser redimensionada", "Starting size; the window can be resized"));
    dw_cfg.window_scale = segmented(MAIN_X + MAIN_W, y + 10, escalas, 5, (dw_cfg.window_scale > 5 ? 5 : dw_cfg.window_scale) - 1) + 1;
    y += 50;
    row(y, T("Tela cheia", "Fullscreen"), T("Alt+Enter também alterna durante o jogo", "Alt+Enter also toggles it while playing"));
    dw_cfg.fullscreen = segmented(MAIN_X + MAIN_W, y + 10, onoff, 2, dw_cfg.fullscreen);
    y += 70;
    section(y, T("IMAGEM", "PICTURE"), NULL, 0, ui);
    y += 12;
    row(y, T("Resolução interna", "Internal resolution"), T("Mais nítido e sem tremor nos modelos 3D", "Sharper, and no jitter on 3D models"));
    dw_cfg.resolution = segmented(MAIN_X + MAIN_W, y + 10, resol, 4, dw_cfg.resolution - 1) + 1;
    y += 50;
    row(y, T("Proporção", "Aspect ratio"), T("4:3 como no original · 16:9 mostra mais cenário dos lados", "4:3 like the original · 16:9 shows more scenery on the sides"));
    dw_cfg.widescreen = segmented(MAIN_X + MAIN_W, y + 10, props, 2, dw_cfg.widescreen ? 1 : 0);
    dw_cfg.aspect = 0;
    y += 50;
    row(y, T("Pixels", "Pixels"), T("Nítidos como no original ou suavizados", "Sharp like the original, or smoothed"));
    dw_cfg.smooth_filter = segmented(MAIN_X + MAIN_W, y + 10, imgq, 2, dw_cfg.smooth_filter);
    y += 50;
    row(y, T("60 fps suave", "Smooth 60 fps"), T("Quadros intermediários; o jogo continua na mesma velocidade", "In-between frames; the game keeps the same speed"));
    dw_cfg.smooth_60 = segmented(MAIN_X + MAIN_W, y + 10, onoff, 2, dw_cfg.smooth_60);
    y += 50;
    {
        static const char *const render_l[2][2] = { { "Placa de vídeo", "Processador" }, { "Graphics card", "Processor" } };
        const char *const *render_names = render_l[dw_ui_en];
        row(y, T("Desenho", "Rendering"), T("Placa de vídeo é bem mais rápida; processador se der problema", "Graphics card is much faster; use the processor if it has problems"));
        dw_cfg.software_render = segmented(MAIN_X + MAIN_W, y + 10, render_names, 2, dw_cfg.software_render);
    }
}

static void page_sound(Ui *ui, float y)
{
    section(y, T("SOM", "SOUND"), NULL, 0, ui);
    y += 12;
    row(y, T("Som", "Sound"), T("Música e efeitos (o código de som original do jogo)", "Music and effects (the game's original sound code)"));
    dw_cfg.sound = segmented(MAIN_X + MAIN_W, y + 10, onoff, 2, dw_cfg.sound);
    y += 54;
    row(y, T("Volume geral", "Master volume"), NULL);
    dw_cfg.volume = slider(ui, 1, MAIN_X + MAIN_W, y + 10, dw_cfg.volume);
    y += 54;
    row(y, T("Volume dos vídeos", "Movie volume"), NULL);
    dw_cfg.video_volume = slider(ui, 2, MAIN_X + MAIN_W, y + 10, dw_cfg.video_volume);
    y += 74;
    section(y, T("VÍDEOS", "MOVIES"), NULL, 0, ui);
    y += 12;
    row(y, T("Mostrar vídeos", "Show movies"), T("Abertura e finais (o START pula)", "Opening and endings (START skips)"));
    dw_cfg.videos = segmented(MAIN_X + MAIN_W, y + 10, noyes, 2, dw_cfg.videos);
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
    text(F_BOLD, 11.5f, MAIN_X, y, C_MUTED, 0, T("COMANDO", "BUTTON"));
    text(F_BOLD, 11.5f, colk + cw / 2, y, C_MUTED, 1, T("TECLADO", "KEYBOARD"));
    text(F_BOLD, 11.5f, colp + cw / 2, y, C_MUTED, 1, T("CONTROLE", "CONTROLLER"));
    {
        float w = text_w(F_MED, 12.5f, T("Restaurar padrão", "Restore defaults"));
        int hv = hover(MAIN_X + MAIN_W - w, 50, w, 20);
        text(F_MED, 13, MAIN_X + MAIN_W, 64, hv ? C_YELLOW : C_CYAN, 2, T("Restaurar padrão", "Restore defaults"));
        if (IN->mclick && hv && !ui->capturing) {
            for (i = 0; i < DW_NBUTTONS; i++) { strcpy(dw_cfg.keys[i], dw_cfg_defaults.keys[i]); strcpy(dw_cfg.pad[i], dw_cfg_defaults.pad[i]); }
        }
    }
    y += 10;
    for (i = 0; i < DW_NBUTTONS; i++) {
        float ry = y + (float)i * 28.0f;
        int act_k = ui->capturing && ui->cap_row == i && !ui->cap_pad, act_p = ui->capturing && ui->cap_row == i && ui->cap_pad;
        text(F_MED, 13.5f, MAIN_X, ry + 18, C_TEXT, 0, btn_names[i]);
        if (act_k) snprintf(s, sizeof s, T("Aperte uma tecla…", "Press a key…"));
        else key_display(dw_cfg.keys[i], s, sizeof s);
        chip(colk, ry, cw, s, act_k, hover(colk, ry, cw, 26), IN->time);
        if (act_p) snprintf(s, sizeof s, T("Aperte no controle…", "Press a controller button…"));
        else pad_display(dw_cfg.pad[i], s, sizeof s);
        chip(colp, ry, cw, s, act_p, hover(colp, ry, cw, 26), IN->time);
        if (!ui->capturing && clicked(colk, ry, cw, 26)) { ui->capturing = 1; ui->cap_row = i; ui->cap_pad = 0; }
        if (!ui->capturing && clicked(colp, ry, cw, 26)) { ui->capturing = 1; ui->cap_row = i; ui->cap_pad = 1; }
    }
    if (ui->capturing) {
        if (IN->key_esc) ui->capturing = 0;
        else if (!ui->cap_pad && IN->key_name && IN->key_name[0]) {
            snprintf(dw_cfg.keys[ui->cap_row], sizeof dw_cfg.keys[0], "%s", IN->key_name);
            ui->capturing = 0;
        } else if (ui->cap_pad && IN->pad_name && IN->pad_name[0]) {
            snprintf(dw_cfg.pad[ui->cap_row], sizeof dw_cfg.pad[0], "%s", IN->pad_name);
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
    text(F_BOLD, 17, MAIN_X + 54, y + 40, C_TEXT, 0, dw_cfg.new_species ? T("Memory card do modo Expandido", "Memory card of the Expanded mode") : T("Memory card (porta 1)", "Memory card (slot 1)"));
    if (ui->card_exists) {
        snprintf(s, sizeof s, T("%d %s do Digimon World  ·  %d de 15 blocos usados", "%d Digimon World %s  ·  %d of 15 blocks used"), ui->card_saves,
                 ui->card_saves == 1 ? "save" : "saves", ui->card_blocks);
        text(F_REG, 13.5f, MAIN_X + 54, y + 66, C_MUTED, 0, s);
    } else text(F_REG, 13.5f, MAIN_X + 54, y + 66, C_MUTED, 0, T("Ainda não existe: é criado quando o jogo salva pela primeira vez.", "Not created yet: it is made the first time the game saves."));
    text(F_REG, 12, MAIN_X + 54, y + 90, C_DIM, 0, ui->card_path);
    if (button(MAIN_X + 54, y + 104, 170, 34, T("Abrir a pasta", "Open folder"), 0)) ui->action = UI_OPEN_FOLDER;
    if (ui->card_exists && button(MAIN_X + 236, y + 104, 230, 34, T("Fazer cópia de segurança", "Make a backup"), 0)) ui->action = UI_BACKUP_CARD;
    if (button(MAIN_X + MAIN_W - 200, y + 104, 180, 34, T("Screenshots de tela (F12)", "Screenshots (F12)"), 0)) ui->action = UI_OPEN_SHOTS;
    y += 180;
    section(y, T("DICAS", "TIPS"), NULL, 0, ui);
    text(F_REG, 13.5f, MAIN_X, y + 30, C_TEXT, 0, T("• O arquivo card1.mcd tem o formato dos emuladores (DuckStation .mcd, ePSXe .mcr).", "• card1.mcd uses the emulator format (DuckStation .mcd, ePSXe .mcr)."));
    text(F_REG, 13.5f, MAIN_X, y + 54, C_TEXT, 0, T("• Para usar um save de emulador, copie o arquivo para a pasta com o nome card1.mcd.", "• To use an emulator save, copy it into the folder named card1.mcd."));
    text(F_REG, 13.5f, MAIN_X, y + 78, C_TEXT, 0, T("• O modo Expandido usa o card1_expanded.mcd, que começa como uma cópia do card1.mcd.", "• The Expanded mode uses card1_expanded.mcd, which starts as a copy of card1.mcd."));
    if (ui->message[0]) text(F_MED, 13.5f, MAIN_X, y + 116, C_GREEN, 0, ui->message);
    y += 140;
    section(y, T("QUANDO ALGO DER ERRADO", "WHEN SOMETHING GOES WRONG"), NULL, 0, ui);
    text(F_REG, 13.5f, MAIN_X, y + 30, C_TEXT, 0, T("Jogue gravando, repita o problema e feche o jogo. Os arquivos ficam na pasta Debug.", "Play while recording, repeat the problem and close the game. The files go to the Debug folder."));
    if (button(MAIN_X, y + 46, 280, 34, T("Jogar gravando para depuração", "Play while recording"), 0)) ui->action = UI_PLAY_DEBUG;
}

static void page_mods(Ui *ui, float y)
{
    (void)ui;
    text(F_REG, 13.5f, MAIN_X, y + 20, C_MUTED, 0, T("Mudanças opcionais no jogo. Desligadas, o jogo fica como o original (com as correções).", "Optional changes to the game. Turned off, the game plays like the original (with the fixes)."));
    y += 46;
    section(y, T("JOGO", "GAME"), NULL, 0, ui);
    y += 12;
    row(y, T("Evoluções expandidas", "Expanded evolutions"), dw_cfg.new_species ? T("Sempre ligadas no modo Expandido", "Always on in the Expanded mode") :
        T("Digimon que eram só inimigos viram parceiros, e existe o nível Mega", "Digimon that were only enemies can be raised, and there is a Mega level"));
    if (dw_cfg.new_species) segmented(MAIN_X + MAIN_W, y + 10, onoff, 2, 1);
    else dw_cfg.mod_expanded = segmented(MAIN_X + MAIN_W, y + 10, onoff, 2, dw_cfg.mod_expanded);
    y += 50;
    row(y, T("Digimon 3D no cenário", "3D Digimon in the scenery"), T("Digimon que o jogo desenha como figura plana viram o modelo 3D", "Digimon the game draws as flat pictures use their 3D models"));
    dw_cfg.mod_sprite_npcs = segmented(MAIN_X + MAIN_W, y + 10, onoff, 2, dw_cfg.mod_sprite_npcs);
    y += 50;
    row(y, T("Bonus Try com super ajuda", "Bonus Try super help"), T("Roletas procuram o símbolo certo na volta toda (do Vicen04)", "Reels look for the right symbol all the way round (by Vicen04)"));
    dw_cfg.mod_bonus_super = segmented(MAIN_X + MAIN_W, y + 10, onoff, 2, dw_cfg.mod_bonus_super);
    y += 70;
    section(y, T("CONTROLES E TESTES", "CONTROLS AND TESTS"), NULL, 0, ui);
    y += 12;
    row(y, T("Correr no R1", "Run with R1"), T("Segurar R1 no mapa corre; andar devagar passa para o R2", "Hold R1 in the field to run; slow walk moves to R2"));
    dw_cfg.mod_run = segmented(MAIN_X + MAIN_W, y + 10, onoff, 2, dw_cfg.mod_run);
    y += 50;
    row(y, T("Velocidade da batalha no R2", "Battle speed with R2"), T("R2 na batalha alterna entre x1 e x2", "R2 in battle switches between x1 and x2"));
    dw_cfg.mod_battle_speed = segmented(MAIN_X + MAIN_W, y + 10, onoff, 2, dw_cfg.mod_battle_speed);
    y += 50;
    row(y, T("Painel de testes (F1)", "Test panel (F1)"), T("Abas a mais no F1: stats, evolução, teleporte, tempo, itens e dinheiro", "More groups in F1: stats, evolution, teleport, time, items and money"));
    dw_cfg.mod_test_panel = segmented(MAIN_X + MAIN_W, y + 10, onoff, 2, dw_cfg.mod_test_panel);
}

static const char *update_error(int code)
{
    if (code == DW_UP_WRITE) return T("Não consegui gravar na pasta do jogo.", "Could not write to the game folder.");
    if (code == DW_UP_DAMAGED) return T("O arquivo baixado veio danificado. Tente de novo.", "The downloaded file is damaged. Try again.");
    return T("O download falhou. Confira a internet e tente de novo.", "The download failed. Check the connection and try again.");
}

/* sidebar card: this version and, when there is one, the button of the newer version */
static void version_card(Ui *ui)
{
    char s[80];
    int offer = ui->up_state >= UP_AVAILABLE;
    float h = offer ? 72 : 40;
    const char *st = T("experimental", "experimental");
    rrect(10, 558, 200, h, 10, 0x2A2412, 255);
    rrect(10, 558, 4, h, 2, C_YELLOW, 255);
    if (!offer) {
        if (ui->up_state == UP_CHECKING) st = T("verificando...", "checking...");
        if (ui->up_state == UP_CURRENT) st = T("atualizado", "up to date");
        snprintf(s, sizeof s, "v%s", ui->version);
        text(F_REG, 12, 26 + text(F_BOLD, 13.5f, 26, 583, C_YELLOW, 0, s) + 10, 583, C_MUTED, 0, st);
        return;
    }
    if (ui->up_state == UP_DOWNLOADING) {
        snprintf(s, sizeof s, T("Baixando v%s  %d%%", "Downloading v%s  %d%%"), ui->up_version, ui->up_pct);
        text(F_BOLD, 12.5f, 26, 583, C_TEXT, 0, s);
        rrect(26, 602, 172, 8, 4, C_PANEL2, 255);
        if (ui->up_pct > 0) rrect(26, 602, 172 * (float)ui->up_pct / 100.0f, 8, 4, C_YELLOW, 255);
        return;
    }
    snprintf(s, sizeof s, ui->up_state == UP_FAILED ? T("A atualização falhou", "The update failed") : T("v%s disponível", "v%s available"), ui->up_version);
    text(F_BOLD, 12.5f, 26, 578, ui->up_state == UP_FAILED ? C_RED : C_YELLOW, 0, s);
    if (button(22, 590, 88, 30, ui->up_state == UP_FAILED ? T("De novo", "Try again") : T("Atualizar", "Update"), 1) && !ui->installing) ui->action = UI_UPDATE;
    if (button(114, 590, 92, 30, T("Novidades", "News"), 0)) ui->action = UI_UPDATE_NOTES;
}

static void update_row(Ui *ui, float y)
{
    char s[160];
    const char *d = s;
    float bw = 150;
    switch (ui->up_state) {
    case UP_CHECKING: d = T("Verificando...", "Checking..."); break;
    case UP_CURRENT: d = T("Você já tem a versão mais nova", "You have the newest version"); break;
    case UP_OFFLINE: d = T("Não consegui verificar. Confira a internet", "Could not check. Check the connection"); break;
    case UP_AVAILABLE: snprintf(s, sizeof s, T("Versão %s disponível. Seus saves são mantidos", "Version %s available. Your saves are kept"), ui->up_version); break;
    case UP_DOWNLOADING: d = T("Baixando. O menu fecha e abre de novo sozinho", "Downloading. The menu closes and opens again by itself"); break;
    case UP_FAILED: d = update_error(ui->up_err); break;
    default: d = T("Procura uma versão nova no GitHub", "Looks for a newer version on GitHub"); break;
    }
    row(y, T("Procurar atualizações ao abrir", "Look for updates on start"), d);
    dw_cfg.check_updates = segmented(MAIN_X + MAIN_W - bw - 12, y + 10, onoff, 2, dw_cfg.check_updates);
    if (ui->up_state == UP_CHECKING || ui->up_state == UP_DOWNLOADING) return;
    if (ui->up_state >= UP_AVAILABLE) {
        if (button(MAIN_X + MAIN_W - bw, y + 10, bw, 34, T("Atualizar", "Update"), 1) && !ui->installing) ui->action = UI_UPDATE;
    } else if (button(MAIN_X + MAIN_W - bw, y + 10, bw, 34, T("Verificar agora", "Check now"), 0)) ui->action = UI_UPDATE_CHECK;
}

static void page_about(Ui *ui, float y)
{
    char s[160];
    y = lang_row(y) - 16;
    update_row(ui, y);
    y += 78;
    snprintf(s, sizeof s, T("Port nativo para Windows · versão %s", "Native port for Windows · version %s"), ui->version);
    text(F_BOLD, 17, MAIN_X, y + 6, C_TEXT, 0, s);
    text(F_REG, 13.5f, MAIN_X, y + 36, C_MUTED, 0, T("O código vem da decompilação jype0/dw_decomp, com 60 fps e correções do dw1horizon.", "The code comes from the jype0/dw_decomp decompilation, with 60 fps and fixes from dw1horizon."));
    text(F_REG, 13.5f, MAIN_X, y + 58, C_MUTED, 0, T("Gráficos, som, CD, vídeos e memory card do PlayStation foram reimplementados.", "The PlayStation's graphics, sound, CD, movies and memory card were reimplemented."));
    text(F_REG, 13.5f, MAIN_X, y + 80, C_MUTED, 0, T("Nada do jogo acompanha o port: os dados vêm da sua própria cópia do disco.", "Nothing from the game ships with the port: the data comes from your own copy of the disc."));
    y += 98;
    rrect(MAIN_X, y, MAIN_W, 70, 12, C_PANEL, 255);
    text(F_MED, 14, MAIN_X + 22, y + 30, C_TEXT, 0, T("Código-fonte", "Source code"));
    text(F_REG, 13, MAIN_X + 22, y + 52, C_CYAN, 0, ui->url);
    if (button(MAIN_X + MAIN_W - 150, y + 18, 130, 34, T("Abrir", "Open"), 0)) ui->action = UI_OPEN_URL;
    y += 96;
    section(y, T("ATALHOS NO JOGO", "IN-GAME SHORTCUTS"), NULL, 0, ui);
    text(F_REG, 13.5f, MAIN_X, y + 30, C_TEXT, 0, T("F1 ou Select  configurações     Alt+Enter  tela cheia     F12  foto da tela     Shift ao abrir  este menu", "F1 or Select  settings     Alt+Enter  fullscreen     F12  screenshot     Shift on start  this menu"));
    y += 38;
    text(F_REG, 11.5f, MAIN_X, y + 20, C_DIM, 0, T("Digimon World © Bandai. Fontes Poppins e Archivo Black (SIL Open Font License).", "Digimon World © Bandai. Poppins and Archivo Black fonts (SIL Open Font License)."));
}

/* the banner, scaled to w x h (average of the covered pixels) with round corners */
static void logo(float x, float y, float w, float h, float r)
{
    int X0 = (int)(x * S + 0.5f), Y0 = (int)(y * S + 0.5f), WW = (int)(w * S + 0.5f), HH = (int)(h * S + 0.5f), i, j;
    float R = r * S;
    for (j = 0; j < HH; j++) {
        int v0 = j * LOGO_H / HH, v1 = (j + 1) * LOGO_H / HH;
        if (v1 <= v0) v1 = v0 + 1;
        for (i = 0; i < WW; i++) {
            int u0 = i * LOGO_W / WW, u1 = (i + 1) * LOGO_W / WW, u, v, n = 0, c[3] = { 0, 0, 0 }, a = 255;
            float dx = fmaxf(fmaxf(R - (i + 0.5f), (i + 0.5f) - (WW - R)), 0), dy = fmaxf(fmaxf(R - (j + 0.5f), (j + 0.5f) - (HH - R)), 0);
            if (dx > 0 && dy > 0) { float d = R - sqrtf(dx * dx + dy * dy) + 0.5f; a = (int)(clampf(d, 0, 1) * 255); }
            if (!a) continue;
            if (u1 <= u0) u1 = u0 + 1;
            for (v = v0; v < v1; v++) for (u = u0; u < u1; u++) {
                const unsigned char *p = dw_logo + 3 * dw_logo[768 + v * LOGO_W + u];
                c[0] += p[0]; c[1] += p[1]; c[2] += p[2]; n++;
            }
            blend(X0 + i, Y0 + j, (uint32_t)(c[0] / n) << 16 | (uint32_t)(c[1] / n) << 8 | (uint32_t)(c[2] / n), a);
        }
    }
}

/* ---------- frame ---------- */
void ui_init(Ui *ui)
{
    memset(ui, 0, sizeof *ui);
    ui->page = UI_PAGE_PLAY;
    ui->rom_focus = -1;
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
    logo(10, 10, 200, 112, 10);
    {
        float sz = 21, gap = 6, wd = text_w(F_LOGO, sz, "DIGIMON"), ww = text_w(F_LOGO, sz, "WORLD"), lx = 110 - (wd + gap + ww) / 2;
        text(F_LOGO, sz, lx + 1.5f, 149, 0x123E7A, 0, "DIGIMON");
        text(F_LOGO, sz, lx, 147, C_YELLOW, 0, "DIGIMON");
        text(F_LOGO, sz, lx + wd + gap, 147, C_CYAN, 0, "WORLD");
        text(F_BOLD, 11, 110, 164, C_MUTED, 1, "DW1-PORT");
    }
    for (i = 0; i < UI_NPAGES; i++) {
        float iy = 180 + (float)i * 43;
        int sel = ui->page == i, hv = hover(10, iy, 200, 40) && !ui->capturing;
        if (sel) { rrect(10, iy, 200, 40, 9, C_PANEL, 255); }
        else if (hv) rrect(10, iy, 200, 40, 9, 0x112438, 255);
        icon(i, 26, iy + 12, sel ? C_YELLOW : (hv ? C_TEXT : C_MUTED));
        text(sel ? F_BOLD : F_MED, 15, 54, iy + 26, sel || hv ? C_TEXT : C_MUTED, 0, page_names[i]);
        if (hv && in->mclick) ui->page = i;
    }
    /* cards in the sidebar footer */
    {
        int hv = hover(10, 494, 200, 54);
        rrect(10, 494, 200, 54, 10, hv ? 0x1C5577 : 0x17496A, 255);
        text(F_BOLD, 13, 24, 516, C_TEXT, 0, T("Código no GitHub", "Code on GitHub"));
        text(F_REG, 11, 24, 534, 0xBFE6F2, 0, "PabloVMartins/DW1-Port");
        if (hv && in->mclick) ui->action = UI_OPEN_URL;
    }
    version_card(ui);

    /* cabecalho */
    text(F_BOLD, 30, MAIN_X, 66, C_TEXT, 0, page_names[ui->page]);
    text(F_REG, 13.5f, MAIN_X, 92, C_MUTED, 0, T("Digimon World  ·  PlayStation (EUA, SLUS-01032)", "Digimon World  ·  PlayStation (US, SLUS-01032)"));
    {
        float x = MAIN_X;
        char s[160];
        dot(x, 108, ui->data_ok ? C_GREEN : C_RED, 0);
        x += 14 + text(F_REG, 13, x + 14, 116, C_TEXT, 0, ui->data_ok ? T("Dados do jogo", "Game data") : T("Dados do jogo não encontrados", "Game data not found")) + 22;
        if (ui->card_exists) { snprintf(s, sizeof s, "Memory card · %d %s", ui->card_saves, ui->card_saves == 1 ? "save" : "saves"); dot(x, 108, C_GREEN, 0); }
        else { snprintf(s, sizeof s, T("Memory card · novo", "Memory card · new")); dot(x, 108, C_YELLOW, 0); }
        x += 14 + text(F_REG, 13, x + 14, 116, C_TEXT, 0, s) + 22;
        if (ui->pad_name[0]) { snprintf(s, sizeof s, T("Controle · %s", "Controller · %s"), ui->pad_name); dot(x, 108, C_CYAN, 0); }
        else { snprintf(s, sizeof s, T("Nenhum controle (teclado)", "No controller (keyboard)")); dot(x, 108, C_MUTED, 1); }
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

    /* text field of the ROM path */
    if (ui->rom_focus >= 0 && ui->rom_focus < ui->nrom && !ui->installing) {
        char *pth = ui->rom[ui->rom_focus].path;
        size_t l = strlen(pth);
        int changed = 0;
        if (in->text[0]) {
            size_t k = strlen(in->text);
            if (l + k < sizeof ui->rom[0].path) { memcpy(pth + l, in->text, k + 1); changed = 1; }
        }
        if (in->key_back && l > 0) {
            do l--; while (l > 0 && ((unsigned char)pth[l] & 0xC0) == 0x80);
            pth[l] = 0; changed = 1;
        }
        if (changed) { ui->action = UI_ROM_CHANGED; ui->rom_act = ui->rom_focus; }
    }

    /* rodape */
    rrect(220, UI_H - 62, UI_W - 220, 1, 0, C_LINE, 255);
    {
        int hv = hover(MAIN_X, UI_H - 44, 300, 28);
        rrect_border(MAIN_X, UI_H - 40, 20, 20, 5, 1.6f, dw_cfg.show_launcher ? C_YELLOW : C_MUTED,
                     dw_cfg.show_launcher ? C_YELLOW : C_BG, 255);
        if (dw_cfg.show_launcher) {
            line(MAIN_X + 5, UI_H - 30.5f, MAIN_X + 8.5f, UI_H - 26.5f, 2.2f, C_DARK);
            line(MAIN_X + 8.5f, UI_H - 26.5f, MAIN_X + 15, UI_H - 34, 2.2f, C_DARK);
        }
        text(F_REG, 13, MAIN_X + 30, UI_H - 25, hv ? C_TEXT : C_MUTED, 0, T("Mostrar este menu ao abrir o jogo", "Show this menu when the game starts"));
        if (hv && in->mclick) dw_cfg.show_launcher = !dw_cfg.show_launcher;
    }
    if (button(UI_W - 32 - 190 - 110, UI_H - 52, 100, 42, T("Sair", "Quit"), 0)) ui->action = UI_QUIT;
    {
        float bx = UI_W - 32 - 190, by = UI_H - 52;
        int hv = hover(bx, by, 190, 42);
        if (must_install(ui)) {   /* the big button is Install until everything the mode needs exists */
            int can = roms_ready(ui) && !ui->installing;
            char lb[48];
            if (can) rrect_grad(bx, by, 190, 42, 10, hv ? 0xFFD54A : C_YELLOW, hv ? 0xFF8C2A : C_ORANGE);
            else rrect(bx, by, 190, 42, 10, C_PANEL2, 255);
            if (ui->installing) snprintf(lb, sizeof lb, T("Instalando %d%%", "Installing %d%%"), ui->inst_pct);
            else snprintf(lb, sizeof lb, "%s", T("Instalar", "Install"));
            text(F_BOLD, 16, bx + 95, by + 27, can ? C_DARK : C_DIM, 1, lb);
            if (can && clicked(bx, by, 190, 42)) ui->action = UI_INSTALL;
        } else {
        int off = ui->up_state == UP_DOWNLOADING;   /* the update is about to close the launcher */
        if (off) rrect(bx, by, 190, 42, 10, C_PANEL2, 255);
        else rrect_grad(bx, by, 190, 42, 10, hv ? 0xFFD54A : C_YELLOW, hv ? 0xFF8C2A : C_ORANGE);
        tri(bx + 62, by + 14, bx + 62, by + 28, bx + 74, by + 21, off ? C_DIM : C_DARK);
        text(F_BOLD, 16, bx + 84, by + 27, off ? C_DIM : C_DARK, 0, T("Jogar", "Play"));
        if (clicked(bx, by, 190, 42)) ui->action = UI_PLAY;
        }
    }
    if (!ui->capturing) {
        if (!must_install(ui) && ui->rom_focus < 0 && (in->key_enter || in->pad_start)) ui->action = UI_PLAY;
        else if (must_install(ui) && ui->rom_focus >= 0 && in->key_enter) ui->rom_focus = -1;
        else if (must_install(ui) && in->key_enter && roms_ready(ui) && !ui->installing) ui->action = UI_INSTALL;
        if (in->key_esc) ui->action = UI_QUIT;
    }
}

/* ---------- F1 panel ----------
   The settings (settings.c) come first; the test groups (test_panel_game.c) follow when they are turned on.
   The numbers the test panel receives do not count the settings groups: recordings depend on them. */
static int pnl_ngroups(void) { return stg_ngroups() + (dw_cfg.mod_test_panel ? dwc_ngroups() : 0); }
#define SG(call) (g < stg_ngroups() ? stg_##call : dwc_##call)
#define GG (g < stg_ngroups() ? g : g - stg_ngroups())
static const char *pnl_group_name(int g) { return SG(group_name)(GG); }
static int pnl_nitems(int g) { return SG(nitems)(GG); }
static int pnl_item(int g, int i, char *l, int ln, char *v, int vn) { return SG(item)(GG, i, l, ln, v, vn); }
static void pnl_adjust(int g, int i, int dir, int big) { SG(adjust)(GG, i, dir, big); }
static int pnl_num_range(int g, int i, int *val, int *mn, int *mx) { return SG(num_range)(GG, i, val, mn, mx); }
static void pnl_num_set(int g, int i, int v) { SG(num_set)(GG, i, v); }
static int pnl_choice_count(int g, int i) { return g < stg_ngroups() ? 0 : dwc_choice_count(GG, i); }
static void pnl_choice_name(int g, int i, int k, char *o, int n) { dwc_choice_name(GG, i, k, o, n); }
static int pnl_choice_get(int g, int i) { return dwc_choice_get(GG, i); }
static void pnl_choice_set(int g, int i, int k) { dwc_choice_set(GG, i, k); }
#undef SG
#undef GG
static int ch_group, ch_row, ch_top;
static int ch_pick, ch_pg, ch_pi, ch_sel, ch_ptop;   /* searchable picker */
static char ch_q[40];
static int ch_edit, ch_eg, ch_ei, ch_efresh;   /* typed editing of a numeric value */
static char ch_eb[16];
static unsigned ch_blink;
static int ch_idx[512], ch_nidx;

static int ci_find(const char *h, const char *nd)
{
    size_t n = strlen(nd), i, j;
    if (!n) return 1;
    for (i = 0; h[i]; i++) {
        for (j = 0; j < n && h[i + j]; j++) {
            char a = h[i + j], b = nd[j];
            if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
            if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
            if (a != b) break;
        }
        if (j == n) return 1;
    }
    return 0;
}
static int pick_dirty;
static void pick_open(int g, int i)
{
    ch_pick = 1; ch_pg = g; ch_pi = i; ch_q[0] = 0; ch_sel = -1; ch_ptop = 0; ch_nidx = 0; pick_dirty = 1;
}
static void pick_filter(void)
{
    int cnt = pnl_choice_count(ch_pg, ch_pi), k;
    char nm[80];
    static int last_g = -1, last_i = -1, last_n = -1;
    static char last_q[sizeof ch_q];
    /* the list only changes when the search text changes: filtering it every frame made the sound stutter */
    if (ch_pg == last_g && ch_pi == last_i && cnt == last_n && !strcmp(ch_q, last_q) && !pick_dirty) return;
    pick_dirty = 0;
    last_g = ch_pg; last_i = ch_pi; last_n = cnt; snprintf(last_q, sizeof last_q, "%s", ch_q);
    ch_nidx = 0;
    for (k = 0; k < cnt && ch_nidx < 512; k++) {
        pnl_choice_name(ch_pg, ch_pi, k, nm, sizeof nm);
        if (nm[0] && ci_find(nm, ch_q)) ch_idx[ch_nidx++] = k;
    }
}

int ui_cheat_frame(uint32_t *fb, const CheatIn *orig)
{
    CheatIn nin;
    const CheatIn *in = orig;
    int want_close = 0, was_pick = ch_pick, was_edit = ch_edit;
    static const CheatIn blank = { -1000, -1000 };
    ch_blink++;
    enum { ROWH = 36, X0 = 236, ROWS = 11 };
    UiInput ui_in;
    int wheel_on_value = 0, n, i, ng, k, act_g = -1, act_i = 0, act_dir = 0, act_big = 0;
    char label[64], value[96];
    const char *st;
    if (ch_pick || ch_edit) {   /* the picker / editor has focus: the rest of the panel receives no input */
        nin = *orig;
        nin.mclick = 0; nin.wheel = 0; nin.up = nin.down = nin.left = nin.right = nin.enter = nin.tab = nin.esc = 0;
        nin.mx = nin.my = -1000;
        in = &nin;
    }
    fonts_init();
    FB = fb; FW = CHEAT_W; FH = CHEAT_H; S = 1.0f;
    clip_y0 = 0; clip_y1 = 1e9f;
    memset(&ui_in, 0, sizeof ui_in);
    ui_in.mx = in->mx; ui_in.my = in->my; ui_in.mclick = in->mclick;
    IN = &ui_in;
    dwc_en = dw_ui_en;
    for (i = 0; i < CHEAT_W * CHEAT_H; i++) fb[i] = 0xFF000000u | C_BG;
    rrect(0, 0, 220, CHEAT_H, 0, C_SIDE, 255);
    text(F_BOLD, 20, 20, 40, C_YELLOW, 0, T("Configurações", "Settings"));
    text(F_REG, 12, 20, 60, C_MUTED, 0, T("F1 ou Select (controle) fecha", "F1 or Select (controller) closes"));
    ng = pnl_ngroups();
    if (ch_group >= ng) { ch_group = ch_row = ch_top = 0; ch_pick = ch_edit = 0; }   /* the test groups went away */
    if (in->tab) { ch_group = (ch_group + (in->shift ? ng - 1 : 1)) % ng; ch_row = ch_top = 0; }
    for (i = 0; i < ng; i++) {
        int nst = stg_ngroups();
        float iy = ng > nst ? 82 + (float)i * 34 + (i >= nst ? 26 : 0) : 90 + (float)i * 46, gh = ng > nst ? 32 : 40;
        int sel = ch_group == i, hv = hover(10, iy, 200, gh);
        if (i == nst) text(F_BOLD, 11, 20, iy - 7, C_DIM, 0, T("TESTES", "TESTS"));
        if (sel) rrect(10, iy, 200, gh, 9, C_PANEL, 255);
        else if (hv) rrect(10, iy, 200, gh, 9, 0x112438, 255);
        text(sel ? F_BOLD : F_MED, 14.5f, 24, iy + gh / 2 + 5, sel || hv ? C_TEXT : C_MUTED, 0, pnl_group_name(i));
        if (hv && in->mclick) { ch_group = i; ch_row = ch_top = 0; }
    }
    text(F_REG, 11.5f, 20, CHEAT_H - 100, C_DIM, 0, T("↑ ↓ escolhe a linha", "↑ ↓ pick a row"));
    text(F_REG, 11.5f, 20, CHEAT_H - 82, C_DIM, 0, T("← → muda; clique digita", "← → change; click to type"));
    text(F_REG, 11.5f, 20, CHEAT_H - 64, C_DIM, 0, T("Shift / X: passo grande", "Shift / X: big step"));
    text(F_REG, 11.5f, 20, CHEAT_H - 46, C_DIM, 0, T("Enter / A: ação / editar", "Enter / A: action / edit"));
    text(F_REG, 11.5f, 20, CHEAT_H - 28, C_DIM, 0, T("Tab / LB RB: troca de grupo", "Tab / LB RB: change group"));

    text(F_BOLD, 22, X0, 40, C_TEXT, 0, pnl_group_name(ch_group));
    n = pnl_nitems(ch_group);
    if (in->up) ch_row = (ch_row + n - 1) % n;
    if (in->down) ch_row = (ch_row + 1) % n;
    if (in->up || in->down) {   /* only the keys/d-pad bring the list back to the chosen row; the wheel scrolls freely */
        if (ch_row < ch_top) ch_top = ch_row;
        if (ch_row >= ch_top + ROWS) ch_top = ch_row - ROWS + 1;
    }
    {   /* the wheel over the value of a row changes the value; anywhere else on the list it scrolls */
        float cxv = X0 + (CHEAT_W - X0 - 24) - 175;
        int hk = (int)((IN->my - 60) / ROWH);
        wheel_on_value = in->wheel != 0 && hover(X0, 60, CHEAT_W - X0, ROWS * ROWH) && hk >= 0 && hk < ROWS && ch_top + hk < n &&
                         IN->mx >= cxv - 165 && IN->mx <= cxv + 165 && pnl_item(ch_group, ch_top + hk, label, sizeof label, value, sizeof value) == 0;
    }
    if (in->wheel != 0 && !wheel_on_value && hover(X0, 60, CHEAT_W - X0, ROWS * ROWH)) {
        ch_top += in->wheel > 0 ? -1 : 1;
        if (ch_top > n - ROWS) ch_top = n - ROWS;
        if (ch_top < 0) ch_top = 0;
    }
    for (k = 0; k < ROWS && ch_top + k < n; k++) {
        int r = ch_top + k, kind = pnl_item(ch_group, r, label, sizeof label, value, sizeof value);
        float y = 60 + (float)k * ROWH, w = CHEAT_W - X0 - 24;
        int hv = hover(X0, y, w, ROWH - 4), sel = ch_row == r;
        rrect(X0, y, w, ROWH - 4, 8, sel ? C_PANEL2 : (hv ? C_PANEL : 0x0F2033), 255);
        if (sel) rrect(X0, y, 4, ROWH - 4, 2, C_YELLOW, 255);
        text(F_MED, 14.5f, X0 + 16, y + 23, C_TEXT, 0, label);
        if (kind == 1) {
            float bw = 190, bx = X0 + w - bw - 10;
            int bh = hover(bx, y + 4, bw, ROWH - 12);
            rrect(bx, y + 4, bw, ROWH - 12, 7, bh ? 0xFFD54A : C_YELLOW, 255);
            text(F_BOLD, 13, bx + bw / 2, y + 22, C_DARK, 1, value[0] ? value : "OK");
            if (clicked(bx, y + 4, bw, ROWH - 12)) { act_g = ch_group; act_i = r; act_dir = 0; ch_row = r; }
        } else if (kind == 0) {
            float cx = X0 + w - 175, lx = cx - 150, rx = cx + 150;   /* arrows at the ends of the value */
            int hl = hover(lx - 14, y + 2, 28, ROWH - 8), hr = hover(rx - 14, y + 2, 28, ROWH - 8);
            tri(lx + 5, y + 10, lx + 5, y + 24, lx - 5, y + 17, hl ? C_YELLOW : C_MUTED);
            tri(rx - 5, y + 10, rx - 5, y + 24, rx + 5, y + 17, hr ? C_YELLOW : C_MUTED);
            if (pnl_choice_count(ch_group, r) > 0) {
                int hv2 = hover(cx - 135, y + 2, 270, ROWH - 8);
                if (hv2) rrect(cx - 135, y + 3, 270, ROWH - 10, 6, 0x21445F, 255);
                if (clicked(cx - 135, y + 2, 270, ROWH - 8)) { pick_open(ch_group, r); ch_row = r; }
            }
            {
                int cur, mn, mx;
                if (pnl_num_range(ch_group, r, &cur, &mn, &mx)) {
                    int hv2 = hover(cx - 80, y + 2, 160, ROWH - 8);
                    if (hv2 && !(ch_edit && ch_eg == ch_group && ch_ei == r)) rrect(cx - 80, y + 3, 160, ROWH - 10, 6, 0x21445F, 255);
                    if (clicked(cx - 80, y + 2, 160, ROWH - 8)) { ch_edit = 1; ch_eg = ch_group; ch_ei = r; ch_efresh = 1; snprintf(ch_eb, sizeof ch_eb, "%d", cur); ch_row = r; }
                }
            }
            if (ch_edit && ch_eg == ch_group && ch_ei == r) {
                rrect(cx - 80, y + 3, 160, ROWH - 10, 6, 0x0A1522, 255);
                rrect(cx - 80, y + ROWH - 8, 160, 2, 0, C_YELLOW, 255);
                text(F_BOLD, 14, cx, y + 23, C_YELLOW, 1, ch_eb);
                if (ch_blink / 3 & 1) rrect(cx + text_w(F_BOLD, 14, ch_eb) / 2 + 2, y + 9, 2, 18, 0, C_YELLOW, 255);
            } else
            text(F_BOLD, 14, cx, y + 23, C_CYAN, 1, value);
            if (clicked(lx - 14, y + 2, 28, ROWH - 8)) { act_g = ch_group; act_i = r; act_dir = -1; act_big = in->shift; ch_row = r; }
            else if (clicked(rx - 14, y + 2, 28, ROWH - 8)) { act_g = ch_group; act_i = r; act_dir = 1; act_big = in->shift; ch_row = r; }
            else if (in->mclick && hv) ch_row = r;
            if (wheel_on_value && hv) { act_g = ch_group; act_i = r; act_dir = in->wheel > 0 ? 1 : -1; act_big = in->shift; }
        } else if (kind == 3 || kind == 4) {   /* key or controller button of a command */
            float cx = X0 + w - 175;
            int wait = stg_is_captured(ch_group, r);
            char s[160];
            if (wait) snprintf(s, sizeof s, "%s", kind == 3 ? T("Aperte uma tecla…", "Press a key…") : T("Aperte um botão…", "Press a button…"));
            else if (kind == 3) key_display(value, s, sizeof s);
            else pad_display(value, s, sizeof s);
            chip(cx - 135, y + 3, 270, s, wait, hover(cx - 135, y + 3, 270, 26), 0);
            if (clicked(cx - 135, y + 3, 270, 26)) { act_g = ch_group; act_i = r; act_dir = 0; ch_row = r; }
            else if (in->mclick && hv) ch_row = r;
        } else {
            text(F_BOLD, 14, X0 + w - 16, y + 23, C_MUTED, 2, value);
            if (in->mclick && hv) ch_row = r;
        }
    }
    if (n > ROWS) {   /* scroll bar */
        float th = (float)ROWS / (float)n * (ROWS * ROWH - 4);
        float ty = 60 + (float)ch_top / (float)n * (ROWS * ROWH - 4);
        rrect(CHEAT_W - 14, 60, 4, ROWS * ROWH - 4, 2, C_LINE, 255);
        rrect(CHEAT_W - 14, ty, 4, th, 2, C_MUTED, 255);
    }
    if (act_g < 0) {   /* keyboard on the chosen row */
        int kd = pnl_item(ch_group, ch_row, label, sizeof label, value, sizeof value);
        if (kd == 0 && (in->left || in->right)) { act_g = ch_group; act_i = ch_row; act_dir = in->right ? 1 : -1; act_big = in->shift; }
        else if ((kd == 1 || kd == 3 || kd == 4) && in->enter) { act_g = ch_group; act_i = ch_row; act_dir = 0; }
        else if (kd == 0 && in->enter && pnl_choice_count(ch_group, ch_row) > 0) pick_open(ch_group, ch_row);
        else if (kd == 0 && in->enter) {
            int cur, mn, mx;
            if (pnl_num_range(ch_group, ch_row, &cur, &mn, &mx)) { ch_edit = 1; ch_eg = ch_group; ch_ei = ch_row; ch_efresh = 1; snprintf(ch_eb, sizeof ch_eb, "%d", cur); }
            else if (ch_group < stg_ngroups()) { act_g = ch_group; act_i = ch_row; act_dir = 1; }   /* a setting without a number: next value */
        }
    }
    if (act_g >= 0) pnl_adjust(act_g, act_i, act_dir, act_big);
    st = ch_group < stg_ngroups() ? stg_hint(ch_group, ch_row) : dwc_status();
    rrect(X0, CHEAT_H - 54, CHEAT_W - X0 - 24, 34, 8, 0x0F2033, 255);
    text(F_REG, 13, X0 + 14, CHEAT_H - 32, st[0] ? C_YELLOW : C_DIM, 0, st[0] ? st : T("Alterações valem para o save atual.", "Changes apply to the current save."));
    if (ch_pick) {
        enum { PX = 190, PY = 50, PW = 520, PH = 462, PROWS = 10, PRH = 32 };
        const CheatIn *o = was_pick ? orig : &blank;
        int k, len = (int)strlen(ch_q), changed = 0, chosen = -1;
        char nm[80], lab[64], val[96];
        ui_in.mx = o->mx; ui_in.my = o->my; ui_in.mclick = o->mclick;
        if (o->text[0]) {
            const char *t;
            for (t = o->text; *t; t++) if ((unsigned char)*t >= 32 && len < (int)sizeof ch_q - 1) { ch_q[len++] = *t; changed = 1; }
            ch_q[len] = 0;
        }
        if (o->back && len > 0) {   /* deletes a whole UTF-8 character */
            do len--; while (len > 0 && ((unsigned char)ch_q[len] & 0xC0) == 0x80);
            ch_q[len] = 0; changed = 1;
        }
        pick_filter();
        if (ch_sel < 0) {   /* first time: highlights the current value */
            int cur = pnl_choice_get(ch_pg, ch_pi);
            ch_sel = 0;
            for (k = 0; k < ch_nidx; k++) if (ch_idx[k] == cur) ch_sel = k;
            ch_ptop = ch_sel - PROWS / 2 > 0 ? ch_sel - PROWS / 2 : 0;
        }
        if (changed) { ch_sel = 0; ch_ptop = 0; }
        if (o->up && ch_sel > 0) ch_sel--;
        if (o->down && ch_sel < ch_nidx - 1) ch_sel++;
        if (o->tab) {   /* LB / RB (Tab, Shift+Tab): turns the page, the selection keeps its place on the screen */
            int rel = ch_sel - ch_ptop, np = ch_ptop + (o->shift ? -PROWS : PROWS);
            if (rel < 0) rel = 0;
            if (rel > PROWS - 1) rel = PROWS - 1;
            if (np > ch_nidx - PROWS) np = ch_nidx - PROWS;
            if (np < 0) np = 0;
            ch_ptop = np; ch_sel = np + rel;
            if (ch_sel > ch_nidx - 1) ch_sel = ch_nidx - 1;
            if (ch_sel < 0) ch_sel = 0;
        }
        if (o->up || o->down || changed || o->back || was_pick == 0) {   /* keyboard: the list follows the selection */
            if (ch_sel < ch_ptop) ch_ptop = ch_sel;
            if (ch_sel >= ch_ptop + PROWS) ch_ptop = ch_sel - PROWS + 1;
        }
        if (o->wheel != 0) ch_ptop += o->wheel > 0 ? -3 : 3;   /* wheel: scrolls freely, the selection stays where it is */
        if (ch_ptop > ch_nidx - PROWS) ch_ptop = ch_nidx - PROWS;
        if (ch_ptop < 0) ch_ptop = 0;
        rrect(0, 0, CHEAT_W, CHEAT_H, 0, 0x000000, 170);
        rrect_border(PX, PY, PW, PH, 12, 2, C_CYAN, C_BG, 255);
        pnl_item(ch_pg, ch_pi, lab, sizeof lab, val, sizeof val);
        text(F_BOLD, 18, PX + 24, PY + 38, C_YELLOW, 0, lab);
        rrect(PX + 24, PY + 54, PW - 48, 36, 8, 0x0F2033, 255);
        text(F_MED, 15, PX + 38, PY + 78, ch_q[0] ? C_TEXT : C_DIM, 0, ch_q[0] ? ch_q : T("Digite para buscar (nome ou número)", "Type to search (name or number)"));
        if ((ch_blink / 3) & 1) rrect(PX + 38 + (ch_q[0] ? text_w(F_MED, 15, ch_q) : 0), PY + 62, 2, 20, 0, C_YELLOW, 255);
        for (k = 0; k < PROWS && ch_ptop + k < ch_nidx; k++) {
            int r = ch_ptop + k;
            float y = PY + 100 + (float)k * PRH, w = PW - 48;
            int hv = hover(PX + 24, y, w, PRH - 2);
            pnl_choice_name(ch_pg, ch_pi, ch_idx[r], nm, sizeof nm);
            rrect(PX + 24, y, w, PRH - 2, 6, r == ch_sel ? C_PANEL2 : (hv ? C_PANEL : 0x0F2033), 255);
            if (r == ch_sel) rrect(PX + 24, y, 4, PRH - 2, 2, C_YELLOW, 255);
            text(F_MED, 14, PX + 40, y + 21, r == ch_sel ? C_TEXT : C_MUTED, 0, nm);
            if (hv && o->mclick) { ch_sel = r; chosen = ch_idx[r]; }
        }
        if (!ch_nidx) text(F_REG, 14, PX + PW / 2, PY + 200, C_DIM, 1, T("Nada encontrado", "Nothing found"));
        {
            char cnt[64];
            snprintf(cnt, sizeof cnt, T("%d resultados  ·  Enter/A escolhe  ·  LB RB páginas  ·  Esc/B volta", "%d results  ·  Enter/A picks  ·  LB RB pages  ·  Esc/B back"), ch_nidx);
            text(F_REG, 12, PX + 24, PY + PH - 16, C_MUTED, 0, cnt);
        }
        if (o->enter && ch_nidx > 0) chosen = ch_idx[ch_sel];
        if (chosen >= 0) { pnl_choice_set(ch_pg, ch_pi, chosen); ch_pick = 0; }
        else if (o->esc) ch_pick = 0;
    } else if (ch_edit && was_edit) {
        int cur, mn, mx, len = (int)strlen(ch_eb);
        const char *t;
        if (pnl_num_range(ch_eg, ch_ei, &cur, &mn, &mx)) {
            for (t = orig->text; *t; t++) {
                int ok = (*t >= '0' && *t <= '9') || (*t == '-' && mn < 0);
                if (!ok) continue;
                if (ch_efresh) { len = 0; ch_eb[0] = 0; ch_efresh = 0; }
                if (len < 9) { ch_eb[len++] = *t; ch_eb[len] = 0; }
            }
            if (orig->back) { if (ch_efresh) { len = 0; ch_efresh = 0; } else if (len > 0) len--; ch_eb[len] = 0; }
            if (orig->enter) {
                if (ch_eb[0] && strcmp(ch_eb, "-")) pnl_num_set(ch_eg, ch_ei, atoi(ch_eb));
                ch_edit = 0;
            } else if (orig->esc) ch_edit = 0;
        } else ch_edit = 0;
    } else if (orig->esc && !ch_edit) want_close = 1;
    rrect(0, 0, CHEAT_W, 2, 0, C_CYAN, 255); rrect(0, CHEAT_H - 2, CHEAT_W, 2, 0, C_CYAN, 255);
    rrect(0, 0, 2, CHEAT_H, 0, C_CYAN, 255); rrect(CHEAT_W - 2, 0, 2, CHEAT_H, 0, C_CYAN, 255);
    return want_close;
}
