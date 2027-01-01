/* Port launcher (see ui.h). Palette taken from the art of the launcher: violet of the
   wings, green to blue of the name, orange of the fire. Boxes have corners in pixel steps; titles use a pixel font of our own. */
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
extern const unsigned char dw_font_regular[], dw_font_medium[], dw_font_bold[];
extern const unsigned char dw_logo[];   /* assets/logo.pal256: 256 colours + LOGO_W x LOGO_H indexes */
enum { LOGO_W = 400, LOGO_H = 432 };

/* ---------- cores ---------- */
#define C_BG        0x0B0915
#define C_SIDE      0x120E22
#define C_PANEL     0x1C1735
#define C_PANEL2    0x2A224D
#define C_LINE      0x352C60
#define C_TEXT      0xF1EEFB
#define C_MUTED     0xA9A1CC
#define C_DIM       0x776EA0
#define C_ACCENT    0x4FE3A4   /* what is chosen or can be changed */
#define C_ORANGE    0xFF7A2E
#define C_CYAN      0x4CC3F5
#define C_GREEN     0x4FE36A
#define C_RED       0xFF5468
#define C_DARK      0x100A1E
#define C_HOVER     0x3A2F68   /* under the mouse */
#define C_CHOSEN    0x14302F   /* inside of a chosen box */
#define C_WAIT      0xFFC24A   /* something to do or to know */
#define C_FIRE0     0xFFC24A   /* gradient of the main buttons */
#define C_FIRE1     0xFF6A2A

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

/* rectangle with corners in pixel steps (logical coordinates); alpha 0..255.
   r is how round it is: from 5 on, two steps of 2 units; from 3, one; below that, a plain rectangle */
static void rrect(float x, float y, float w, float h, float r, uint32_t c, int alpha)
{
    float X0 = x * S, Y0 = y * S, X1 = (x + w) * S, Y1 = (y + h) * S, U = floorf(2 * S + 0.5f);
    int steps = r >= 5 ? 2 : r >= 3 ? 1 : 0;
    int ix0 = (int)floorf(X0), iy0 = (int)floorf(Y0), ix1 = (int)ceilf(X1), iy1 = (int)ceilf(Y1), px, py;
    if (U < 1) U = 1;
    while (steps && 4 * (float)steps * U > fminf(X1 - X0, Y1 - Y0) + 0.5f) steps--;   /* small boxes keep straight sides */
    for (py = iy0; py < iy1; py++) {
        float cy = (float)py + 0.5f;
        for (px = ix0; px < ix1; px++) {
            float cx = (float)px + 0.5f, cov, dx, dy;   /* dx, dy: distance to the nearest side */
            /* coverage at the straight edges */
            float cxl = clampf(cx + 0.5f - X0, 0, 1) * clampf(X1 - (cx - 0.5f), 0, 1);
            float cyl = clampf(cy + 0.5f - Y0, 0, 1) * clampf(Y1 - (cy - 0.5f), 0, 1);
            cov = cxl * cyl;
            dx = fminf(cx - X0, X1 - cx); dy = fminf(cy - Y0, Y1 - cy);
            if (steps && floorf(fmaxf(dx, 0) / U) + floorf(fmaxf(dy, 0) / U) < (float)steps) continue;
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
enum { F_REG, F_MED, F_BOLD, F_N };
static stbtt_fontinfo fonts[F_N];
typedef struct GlyphC { int font, px, cp, w, h, xo, yo; unsigned char *bmp; struct GlyphC *next; } GlyphC;
static GlyphC *gcache[1024];

static void fonts_init(void)
{
    static int done;
    const unsigned char *src[F_N] = { dw_font_regular, dw_font_medium, dw_font_bold };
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

/* ---------- pixel font ----------
   Capitals of our own, 7 cells high, for titles and buttons; small letters are drawn as capitals.
   Each row holds its cells from the left, in the low bits. */
static const struct { char ch; unsigned char w, row[7]; } pixels[] = {
    { 'A', 5, { 14, 17, 17, 31, 17, 17, 17 } },
    { 'B', 5, { 15, 17, 17, 15, 17, 17, 15 } },
    { 'C', 5, { 30,  1,  1,  1,  1,  1, 30 } },
    { 'D', 5, { 15, 17, 17, 17, 17, 17, 15 } },
    { 'E', 5, { 31,  1,  1, 15,  1,  1, 31 } },
    { 'F', 5, { 31,  1,  1, 15,  1,  1,  1 } },
    { 'G', 5, { 30,  1,  1, 29, 17, 17, 30 } },
    { 'H', 5, { 17, 17, 17, 31, 17, 17, 17 } },
    { 'I', 3, {  7,  2,  2,  2,  2,  2,  7 } },
    { 'J', 5, { 16, 16, 16, 16, 17, 17, 14 } },
    { 'K', 5, { 17,  9,  5,  3,  5,  9, 17 } },
    { 'L', 5, {  1,  1,  1,  1,  1,  1, 31 } },
    { 'M', 5, { 17, 27, 21, 21, 17, 17, 17 } },
    { 'N', 5, { 17, 19, 19, 21, 25, 25, 17 } },
    { 'O', 5, { 14, 17, 17, 17, 17, 17, 14 } },
    { 'P', 5, { 15, 17, 17, 15,  1,  1,  1 } },
    { 'Q', 5, { 14, 17, 17, 17, 21,  9, 22 } },
    { 'R', 5, { 15, 17, 17, 15,  5,  9, 17 } },
    { 'S', 5, { 30,  1,  1, 14, 16, 16, 15 } },
    { 'T', 5, { 31,  4,  4,  4,  4,  4,  4 } },
    { 'U', 5, { 17, 17, 17, 17, 17, 17, 14 } },
    { 'V', 5, { 17, 17, 17, 17, 17, 10,  4 } },
    { 'W', 5, { 17, 17, 17, 21, 21, 27, 17 } },
    { 'X', 5, { 17, 17, 10,  4, 10, 17, 17 } },
    { 'Y', 5, { 17, 17, 10,  4,  4,  4,  4 } },
    { 'Z', 5, { 31, 16,  8,  4,  2,  1, 31 } },
    { '0', 5, { 14, 17, 25, 21, 19, 17, 14 } },
    { '1', 3, {  2,  3,  2,  2,  2,  2,  7 } },
    { '2', 5, { 14, 17, 16, 12,  2,  1, 31 } },
    { '3', 5, { 15, 16, 16, 14, 16, 16, 15 } },
    { '4', 5, {  9,  9,  9, 31,  8,  8,  8 } },
    { '5', 5, { 31,  1, 15, 16, 16, 17, 14 } },
    { '6', 5, { 14,  1,  1, 15, 17, 17, 14 } },
    { '7', 5, { 31, 16,  8,  4,  4,  4,  4 } },
    { '8', 5, { 14, 17, 17, 14, 17, 17, 14 } },
    { '9', 5, { 14, 17, 17, 30, 16, 16, 14 } },
    { '%', 5, { 19, 19,  8,  4,  2, 25, 25 } },
    { '.', 1, {  0,  0,  0,  0,  0,  0,  1 } },
    { '-', 3, {  0,  0,  0,  7,  0,  0,  0 } },
};

/* takes the accent off a letter of Portuguese: 0 none, 1 acute, 2 grave, 3 circumflex, 4 tilde, 5 cedilla */
static int plain(int cp, int *accent)
{
    static const struct { short cp; char ch, accent; } t[] = { { 0xC1, 'A', 1 }, { 0xC0, 'A', 2 }, { 0xC2, 'A', 3 }, { 0xC3, 'A', 4 }, { 0xC7, 'C', 5 },
        { 0xC9, 'E', 1 }, { 0xCA, 'E', 3 }, { 0xCD, 'I', 1 }, { 0xD3, 'O', 1 }, { 0xD4, 'O', 3 }, { 0xD5, 'O', 4 }, { 0xDA, 'U', 1 } };
    size_t i;
    *accent = 0;
    if (cp >= 'a' && cp <= 'z') return cp - 32;
    if (cp >= 0xE0 && cp <= 0xFE) cp -= 32;
    for (i = 0; i < sizeof t / sizeof t[0]; i++) if (t[i].cp == cp) { *accent = t[i].accent; return t[i].ch; }
    return cp;
}

/* text in the pixel font: cell = size of one of its pixels; align and result as in text(). draw = 0 only measures */
static float ptext(float cell, float x, float y, uint32_t c, int align, const char *s, int draw)
{
    static const unsigned char mark[6][2] = { { 0, 0 }, { 4, 2 }, { 1, 2 }, { 2, 5 }, { 10, 5 }, { 0, 0 } };   /* the two rows above the letter */
    float u = floorf(cell * S + 0.5f) / S, w = 0;
    int pass;
    if (u <= 0) u = 1 / S;
    for (pass = 0; pass < (draw ? 2 : 1); pass++) {
        const char *p = s;
        float pen = 0;
        if (pass) { x -= align == 1 ? w / 2 : align == 2 ? w : 0; x = floorf(x * S + 0.5f) / S; y = floorf(y * S + 0.5f) / S; }
        while (*p) {
            int accent, ch = plain(utf8(&p), &accent), i, j;
            size_t k;
            for (k = 0; k < sizeof pixels / sizeof pixels[0] && pixels[k].ch != ch; k++) {}
            if (k == sizeof pixels / sizeof pixels[0]) { pen += 3 * u; continue; }   /* a space */
            if (pass) {
                float gx = x + pen, off = pixels[k].w == 3 ? -1 : 0;
                for (j = 0; j < 7; j++) for (i = 0; i < pixels[k].w; i++)
                    if (pixels[k].row[j] >> i & 1) rrect(gx + (float)i * u, y - (float)(7 - j) * u, u, u, 0, c, 255);
                if (accent == 5) rrect(gx + 2 * u, y, u, 2 * u, 0, c, 255);
                else if (accent) for (j = 0; j < 2; j++) for (i = 0; i < 5; i++)
                    if (mark[accent][j] >> i & 1) rrect(gx + ((float)i + off) * u, y - (float)(10 - j) * u, u, u, 0, c, 255);
            }
            pen += (float)(pixels[k].w + 1) * u;
        }
        w = pen > 0 ? pen - u : 0;
    }
    return w;
}

/* ---------- input ---------- */
static const UiInput *IN;
static int hover(float x, float y, float w, float h) { return IN->mx >= x && IN->mx < x + w && IN->my >= y && IN->my < y + h; }
static int clicked(float x, float y, float w, float h) { return IN->mclick && hover(x, y, w, h); }

/* ---------- componentes ---------- */
static int button(float x, float y, float w, float h, const char *t, int primary);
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
        if (i == sel) rrect(x, y + 4, bw, h - 8, 6, C_ACCENT, 255);
        else if (hv) rrect(x, y + 4, bw, h - 8, 6, C_HOVER, 255);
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

/* title of a group of rows; returns 1 when its link is clicked */
static int section(float y, const char *t, const char *link)
{
    rrect(MAIN_X, y - 8, 4, 8, 0, C_ACCENT, 255);   /* a small stair, like the corners */
    rrect(MAIN_X + 4, y - 4, 4, 4, 0, C_CYAN, 255);
    text(F_BOLD, 11.5f, MAIN_X + 15, y, C_MUTED, 0, t);
    if (link) {
        float w = text_w(F_MED, 13, link);
        int hv = hover(MAIN_X + MAIN_W - w - 18, y - 14, w + 18, 20);
        text(F_MED, 13, MAIN_X + MAIN_W - 18, y, hv ? C_ACCENT : C_TEXT, 2, link);
        tri(MAIN_X + MAIN_W - 10, y - 9, MAIN_X + MAIN_W - 10, y - 1, MAIN_X + MAIN_W - 4, y - 5, hv ? C_ACCENT : C_TEXT);
        return IN->mclick && hv;
    }
    return 0;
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
    rrect(x, ty - 3, w * (float)v / 100, 6, 3, C_ACCENT, 255);
    rrect(x + w * (float)v / 100 - 9, ty - 9, 18, 18, 9, C_TEXT, 255);
    rrect(x + w * (float)v / 100 - 5, ty - 5, 10, 10, 5, C_ORANGE, 255);
    snprintf(s, sizeof s, "%d%%", v);
    text(F_MED, 14, right, ty + 5, C_TEXT, 2, s);
    return v;
}

static void dot(float x, float y, uint32_t c, int hollow)
{
    if (hollow) rrect_border(x, y, 8, 8, 4, 2, c, C_BG, 255);
    else rrect(x, y, 8, 8, 4, c, 255);
}

/* sidebar icons (simple drawings) */
static void icon(int k, float x, float y, uint32_t c)
{
    switch (k) {
    case 0: tri(x + 3, y + 2, x + 3, y + 14, x + 14, y + 8, c); break;                       /* jogar */
    case 1: rrect(x, y + 3, 16, 1.6f, 0.8f, c, 255); rrect(x, y + 8, 16, 1.6f, 0.8f, c, 255); rrect(x, y + 13, 16, 1.6f, 0.8f, c, 255);   /* settings (sliders) */
            rrect(x + 10, y + 1.3f, 5, 5, 2.5f, c, 255); rrect(x + 2, y + 6.3f, 5, 5, 2.5f, c, 255); rrect(x + 8, y + 11.3f, 5, 5, 2.5f, c, 255); break;
    case 2: rrect(x, y + 1, 8, 5, 1.5f, c, 255); rrect_border(x, y + 3.5f, 17, 11.5f, 2, 1.6f, c, C_SIDE, 255); break;   /* files (folder) */
    case 3: rrect_border(x + 1, y + 1, 14, 15, 2, 1.6f, c, C_SIDE, 255);                        /* memory card */
            rrect(x + 4, y + 4, 8, 4, 1, c, 255); break;
    case 4: rrect_border(x, y, 16, 16, 8, 2, c, C_SIDE, 255);                                /* about */
            rrect(x + 7.2f, y + 7, 1.6f, 5.5f, 0.8f, c, 255); rrect(x + 7.2f, y + 3.6f, 1.6f, 1.6f, 0.8f, c, 255); break;
    }
}

/* ---------- telas ---------- */
static const char *const page_names_l[2][UI_NPAGES] = { { "Início", "Ajustes", "Arquivos", "Saves", "Sobre" },
    { "Home", "Settings", "Files", "Saves", "About" } };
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

/* what the chosen mode still needs before the game can start */
static int must_install(const Ui *ui) { return !ui->data_ok || (dw_cfg.new_species && !ui->species_ok && !ui->checking); }

/* the chosen mode needs the new Digimon, and it is not known yet whether they are there */
static int must_wait(const Ui *ui) { return ui->data_ok && dw_cfg.new_species && ui->checking; }

/* the discs of the next thing to install are all there: the game first, then the new Digimon */
static int can_install(const Ui *ui)
{
    int i;
    if (ui->installing || !ui->nrom) return 0;
    if (!ui->data_ok) return ui->rom[0].state == 1;
    if (ui->species_ok || ui->checking) return 0;
    for (i = 1; i < ui->nrom; i++) if (ui->rom[i].state != 1) return 0;
    return 1;
}

static const char *install_error(int code)
{
    if (code == 5) return T("O resultado saiu diferente do esperado: a imagem de um dos discos pode estar danificada.", "The result is not the expected one: the image of one of the discs may be damaged.");
    if (code == 4) return T("Falhou ao gravar: falta espaço no disco ou a pasta não permite gravar.", "Failed to write: out of disk space or the folder is read-only.");
    return T("A instalação falhou. Confira o arquivo do disco e tente de novo.", "The install failed. Check the disc file and try again.");
}

/* box with the state of the install: what is missing, the progress or the error. Returns 1 when its button is clicked */
static int install_box(const Ui *ui, float y, const char *btn)
{
    char s[160];
    const char *t, *d;
    int need = must_install(ui), done = ui->data_ok && ui->species_ok;
    uint32_t c = ui->inst_err ? C_RED : done ? C_GREEN : need ? C_WAIT : C_CYAN;
    rrect(MAIN_X, y, MAIN_W, 58, 10, C_PANEL, 255);
    rrect(MAIN_X, y, 4, 58, 2, c, 255);
    if (ui->installing) {
        snprintf(s, sizeof s, ui->data_ok ? T("Montando os Digimon novos... %d%%  (não feche o menu)", "Building the new Digimon... %d%%  (do not close the menu)") :
                 T("Instalando o jogo... %d%%  (não feche o menu)", "Installing the game... %d%%  (do not close the menu)"), ui->inst_pct);
        text(F_BOLD, 14, MAIN_X + 22, y + 25, C_TEXT, 0, s);
        rrect(MAIN_X + 22, y + 36, MAIN_W - 44, 10, 5, C_PANEL2, 255);
        if (ui->inst_pct > 0) rrect(MAIN_X + 22, y + 36, (MAIN_W - 44) * (float)ui->inst_pct / 100.0f, 10, 5, C_ACCENT, 255);
        return 0;
    }
    if (ui->inst_err) { t = T("A instalação falhou", "The install failed"); d = install_error(ui->inst_err); btn = NULL; }
    else if (!ui->data_ok) {
        t = T("Falta instalar o jogo", "The game still needs to be installed");
        d = T("Indique o disco de Digimon World. É feito uma vez só.", "Point to the Digimon World disc. It is done only once.");
    } else if (ui->checking) {
        t = T("Conferindo os arquivos...", "Checking the files...");
        d = T("Em um disco lento, pode levar alguns segundos.", "On a slow disk, it may take a few seconds.");
    } else if (!ui->species_ok) {
        t = need ? T("Falta montar os Digimon novos", "The new Digimon still need to be built") : T("Digimon novos: só para o modo Ascension", "New Digimon: only for the Ascension mode");
        d = T("Eles são feitos a partir dos seus outros discos, uma vez só.", "They are made from your other discs, only once.");
    } else {
        t = T("Tudo instalado", "Everything is installed");
        d = T("O jogo e os Digimon novos já estão na pasta do jogo. Os discos não são mais necessários.", "The game and the new Digimon are in the game folder. The discs are not needed any more.");
    }
    text(F_BOLD, 14, MAIN_X + 22, y + 25, C_TEXT, 0, t);
    text(F_REG, 12.5f, MAIN_X + 22, y + 44, C_MUTED, 0, d);
    return btn && button(MAIN_X + MAIN_W - 172, y + 12, 158, 34, btn, 0);
}

/* ---------- text field of a path ---------- */
static int u8_next(const char *s, int i) { if (s[i]) i++; while (((unsigned char)s[i] & 0xC0) == 0x80) i++; return i; }
static int u8_prev(const char *s, int i) { if (i > 0) i--; while (i > 0 && ((unsigned char)s[i] & 0xC0) == 0x80) i--; return i; }

/* width of the bytes a..b of s */
static float part_w(const char *s, int a, int b)
{
    char t[1100];
    if (b <= a) return 0;
    snprintf(t, sizeof t, "%.*s", b - a, s + a);
    return text_w(F_MED, 14, t);
}

static void field_replace(Ui *ui, char *s, size_t cap, const char *with)
{
    int a = ui->caret < ui->sel ? ui->caret : ui->sel, b = ui->caret < ui->sel ? ui->sel : ui->caret, n = 0;
    char in[1100];
    for (; *with; with++) if (*with != '"' && (unsigned char)*with >= 32) in[n++] = *with;   /* "Copy as path" of Explorer brings quotes */
    in[n] = 0;
    if (strlen(s) - (size_t)(b - a) + (size_t)n >= cap) return;
    memmove(s + a + n, s + b, strlen(s + b) + 1);
    memcpy(s + a, in, (size_t)n);
    ui->caret = ui->sel = a + n;
}

/* keyboard of the focused field; 1 = the text changed */
static int field_keys(Ui *ui, char *s, size_t cap)
{
    int len = (int)strlen(s), a, b, moved = 0, changed = 0;
    if (ui->caret > len) ui->caret = len;
    if (ui->sel > len) ui->sel = len;
    a = ui->caret < ui->sel ? ui->caret : ui->sel; b = ui->caret < ui->sel ? ui->sel : ui->caret;
    if (IN->key_all) { ui->sel = 0; ui->caret = len; }
    if ((IN->key_copy || IN->key_cut) && b > a) snprintf(ui->clip, sizeof ui->clip, "%.*s", b - a, s + a);
    if (IN->key_left) { ui->caret = a < b && !IN->shift ? a : u8_prev(s, ui->caret); moved = 1; }
    if (IN->key_right) { ui->caret = a < b && !IN->shift ? b : u8_next(s, ui->caret); moved = 1; }
    if (IN->key_home) { ui->caret = 0; moved = 1; }
    if (IN->key_end) { ui->caret = len; moved = 1; }
    if (moved && !IN->shift) ui->sel = ui->caret;
    if (IN->key_back || IN->key_del || (IN->key_cut && b > a)) {
        if (ui->caret == ui->sel) ui->sel = IN->key_back ? u8_prev(s, ui->caret) : u8_next(s, ui->caret);
        if (ui->caret != ui->sel) { field_replace(ui, s, cap, ""); changed = 1; }
    }
    if (IN->text[0]) { field_replace(ui, s, cap, IN->text); changed = 1; }
    return changed;
}

static void path_field(Ui *ui, int i, float x, float y, float w, float h)
{
    char *s = ui->rom[i].path, t[1100];
    int foc = ui->rom_focus == i, hv = hover(x, y, w, h), len = (int)strlen(s), end;
    float in = w - 28, tx = x + 14;
    if (ui->installing) hv = foc = 0;
    if (hv && IN->mclick) {   /* the cursor goes where the click was */
        int k = foc ? ui->view : (int)(fit_tail(F_MED, 14, s, in) - s), n;
        if (!foc) ui->view = k;
        while (k < len) { n = u8_next(s, k); if (tx + (part_w(s, ui->view, k) + part_w(s, ui->view, n)) / 2 > IN->mx) break; k = n; }
        ui->rom_focus = i; ui->caret = k; foc = 1;
        if (!IN->shift) ui->sel = k;
    } else if (IN->mclick && foc && !hv) { ui->rom_focus = -1; foc = 0; }
    if (foc && field_keys(ui, s, sizeof ui->rom[i].path)) { ui->action = UI_ROM_CHANGED; ui->rom_act = i; }
    len = (int)strlen(s);
    rrect_border(x, y, w, h, 8, foc ? 2 : 1, foc ? C_ACCENT : (hv ? C_MUTED : C_LINE), C_BG, 255);
    if (!foc) {
        if (len) text(F_MED, 14, tx, y + 25, C_TEXT, 0, fit_tail(F_MED, 14, s, in));
        else text(F_REG, 14, tx, y + 25, C_DIM, 0, T("Caminho do .bin, .iso ou .cue (cole aqui ou use Procurar)", "Path of the .bin, .iso or .cue (paste here or use Browse)"));
        return;
    }
    /* scrolls just enough to show the cursor, and never leaves room to spare at the end */
    if (ui->view > len) ui->view = len;
    if (ui->caret < ui->view) ui->view = ui->caret;
    while (part_w(s, ui->view, ui->caret) > in) ui->view = u8_next(s, ui->view);
    while (ui->view > 0 && part_w(s, u8_prev(s, ui->view), len) <= in) ui->view = u8_prev(s, ui->view);
    for (end = len; end > ui->view && part_w(s, ui->view, end) > in; end = u8_prev(s, end)) {}
    if (ui->caret != ui->sel) {
        int a = ui->caret < ui->sel ? ui->caret : ui->sel, b = ui->caret < ui->sel ? ui->sel : ui->caret;
        float x0, x1;
        if (a < ui->view) a = ui->view;
        if (b > end) b = end;
        x0 = part_w(s, ui->view, a); x1 = part_w(s, ui->view, b);
        if (x1 > x0) rrect(tx + x0, y + 9, x1 - x0, 20, 2, 0x4A3B8C, 255);
    }
    snprintf(t, sizeof t, "%.*s", end - ui->view, s + ui->view);
    text(F_MED, 14, tx, y + 25, C_TEXT, 0, t);
    if (!((int)(IN->time * 2) & 1)) rrect(tx + part_w(s, ui->view, ui->caret), y + 9, 2, 20, 0, C_ACCENT, 255);
}

static void page_files(Ui *ui, float y)
{
    int i;
    char s[200];
    text(F_REG, 13.5f, MAIN_X, y, C_MUTED, 0, T("Imagens dos seus discos americanos. Cole ou edite o caminho, ou use Procurar.", "Images of your US discs. Paste or edit the path, or use Browse."));
    y += 14;
    for (i = 0; i < ui->nrom; i++, y += 78) {
        int ok = i ? ui->species_ok : ui->data_ok, st = ui->rom[i].state;
        const char *m;
        uint32_t c = C_MUTED;
        float w;
        snprintf(s, sizeof s, "%s  ·  %s", ui->rom[i].title, ui->rom[i].serial);
        w = text(F_BOLD, 14, MAIN_X, y + 22, C_TEXT, 0, s);
        text(F_REG, 12, MAIN_X + w + 12, y + 22, C_DIM, 0, i ? T("Digimon novos", "new Digimon") : T("o jogo", "the game"));
        if (st == 4) m = T("Conferindo...", "Checking...");
        else if (st == 1) { m = ok ? T("Instalado", "Installed") : T("Disco reconhecido", "Disc recognized"); c = C_GREEN; }
        else if (ok) { m = st ? T("Já instalado (este arquivo não serve)", "Already installed (this file is not usable)") : T("Instalado", "Installed"); c = st ? C_MUTED : C_GREEN; }
        else if (st == 2) { m = T("Não consegui abrir este arquivo", "Could not open this file"); c = C_RED; }
        else if (st == 3) { snprintf(s, sizeof s, T("Não é o disco certo (%s)", "Not the right disc (%s)"), ui->rom[i].serial); m = s; c = C_RED; }
        else m = T("Aguardando o caminho", "Waiting for the path");
        w = text(F_REG, 13, MAIN_X + MAIN_W, y + 22, c, 2, m);
        dot(MAIN_X + MAIN_W - w - 16, y + 13, c, c == C_MUTED);
        path_field(ui, i, MAIN_X, y + 32, MAIN_W - 130, 38);
        if (button(MAIN_X + MAIN_W - 118, y + 32, 118, 38, T("Procurar...", "Browse..."), 0) && !ui->installing) { ui->action = UI_ROM_BROWSE; ui->rom_act = i; }
    }
    /* the footer has the Install button of what the mode needs; this one is for getting the new Digimon ready before choosing Ascension */
    if (install_box(ui, 508, !must_install(ui) && can_install(ui) ? T("Instalar", "Install") : NULL)) ui->action = UI_INSTALL;
}

static const char *mode_name(int m)
{
    static const char *const n[2][DW_NMODES] = { { "Original", "Ascension", "Custom" }, { "Original", "Ascension", "Custom" } };
    return n[dw_ui_en][m];
}

/* one item of what the mode has */
static void feature(int k, float y, int on, const char *t, const char *d)
{
    float x = MAIN_X + (float)(k & 1) * (MAIN_W / 2 + 6);
    y += (float)(k / 2) * 46;
    dot(x + 2, y + 6, on ? C_GREEN : C_DIM, !on);
    text(F_MED, 14, x + 22, y + 15, on ? C_TEXT : C_MUTED, 0, t);
    text(F_REG, 12, x + 22, y + 32, on ? C_MUTED : C_DIM, 0, d);
}

static void page_home(Ui *ui, float y)
{
    int cur = dw_mode_current(), i;
    float w = (MAIN_W - 28) / 3;
    const char *d1, *d2;
    char s[200], r[80];
    for (i = 0; i < DW_NMODES; i++) {
        float x = MAIN_X + (float)i * (w + 14);
        int sel = i == cur, can = i != DW_MODE_CUSTOM || sel || dw_cfg.has_custom, hv = can && !ui->installing && hover(x, y, w, 72);
        const char *t = i == DW_MODE_ORIGINAL ? T("Como no PlayStation", "Like on the PlayStation") :
                        i == DW_MODE_EXPANDED ? T("Todas as melhorias e adições", "All improvements and additions") :
                        can ? T("Do jeito que você ajustou", "The way you set it up") : T("Mude algo nos Ajustes", "Change something in Settings");
        rrect_border(x, y, w, 72, 10, sel ? 2 : 1, sel ? C_ACCENT : hv ? C_MUTED : C_LINE, sel ? C_CHOSEN : can ? (hv ? C_PANEL2 : C_PANEL) : C_BG, 255);
        ptext(2, x + 18, y + 33, can ? (sel ? C_ACCENT : C_TEXT) : C_DIM, 0, mode_name(i), 1);
        text(F_REG, 12.5f, x + 18, y + 53, can ? C_MUTED : C_DIM, 0, t);
        rrect_border(x + w - 34, y + 16, 18, 18, 9, 2, sel ? C_ACCENT : can ? C_MUTED : C_LINE, sel ? C_CHOSEN : C_BG, 255);
        if (sel) rrect(x + w - 30, y + 20, 10, 10, 5, C_ACCENT, 255);
        if (hv && IN->mclick) dw_mode_set(i);
    }
    cur = dw_mode_current();
    y += 104;
    if (section(y, T("O QUE TEM NESTE MODO", "WHAT IS IN THIS MODE"), T("Mudar nos Ajustes", "Change in Settings"))) { ui->page = UI_PAGE_SETTINGS; ui->tab = UI_TAB_GAME; }
    if (cur == DW_MODE_ORIGINAL) {
        d1 = T("O jogo do disco, com a imagem e as regras do PlayStation, mais as correções de erros do port.", "The game of the disc, with the picture and rules of the PlayStation, plus the bug fixes of the port.");
        d2 = T("Só precisa do disco de Digimon World.", "It only needs the Digimon World disc.");
    } else if (cur == DW_MODE_EXPANDED) {
        d1 = T("Mais Digimon para criar, imagem melhor e controles mais rápidos.", "More Digimon to raise, a better picture and faster controls.");
        d2 = T("Usa também os seus outros discos (aba Arquivos) e tem um memory card separado.", "It also uses your other discs (Files tab) and has a memory card of its own.");
    } else {
        d1 = T("As suas escolhas em Ajustes. Elas ficam guardadas se você trocar de modo.", "Your choices in Settings. They are kept if you switch to another mode.");
        snprintf(s, sizeof s, T("Mods ligados: %s%s%s.", "Mods turned on: %s%s%s."), dw_cfg.mod_bonus_super ? T("Bonus Try com super ajuda", "Bonus Try super help") : "",
                 dw_cfg.mod_bonus_super && dw_cfg.mod_test_panel ? ", " : "", dw_cfg.mod_test_panel ? T("painel de testes (F1)", "test panel (F1)") : dw_cfg.mod_bonus_super ? "" : T("nenhum", "none"));
        d2 = s;
    }
    text(F_REG, 13.5f, MAIN_X, y + 26, C_TEXT, 0, d1);
    text(F_REG, 13.5f, MAIN_X, y + 46, C_MUTED, 0, d2);
    y += 64;
    i = dw_cfg.new_species;
    feature(0, y, i, T("Digimon novos", "New Digimon"), i ? T("Veemon, Tailmon, Angewomon e outros", "Veemon, Tailmon, Angewomon and others") : T("Só os do disco de Digimon World", "Only those of the Digimon World disc"));
    i = dw_cfg.new_species || dw_cfg.mod_expanded;
    feature(1, y, i, T("Evoluções expandidas", "Expanded evolutions"), i ? T("Inimigos viram parceiros e existe o nível Mega", "Enemies can be partners, and there is a Mega level") : T("As evoluções do jogo original", "The evolutions of the original game"));
    i = dw_cfg.mod_sprite_npcs;
    feature(2, y, i, T("Digimon 3D no cenário", "3D Digimon in the scenery"), i ? T("Os que eram figuras planas usam o modelo 3D", "Those that were flat pictures use 3D models") : T("Alguns são figuras planas, como no original", "Some are flat pictures, like the original"));
    i = dw_cfg.mod_run;
    feature(3, y, i, T("Correr", "Running"), i ? T("Segure R1 no mapa", "Hold R1 in the field") : T("Só a velocidade normal", "Only the normal speed"));
    i = dw_cfg.mod_battle_speed;
    feature(4, y, i, T("Batalha acelerada", "Faster battles"), i ? T("R2 alterna entre x1 e x2", "R2 switches between x1 and x2") : T("Só a velocidade normal", "Only the normal speed"));
    i = dw_cfg.widescreen;
    feature(5, y, i, i ? T("Tela larga 16:9", "16:9 widescreen") : T("Tela 4:3", "4:3 picture"), i ? T("Mostra mais cenário dos lados", "Shows more scenery on the sides") : T("A proporção do original", "The original aspect ratio"));
    i = dw_cfg.smooth_60;
    feature(6, y, i, i ? T("60 quadros por segundo", "60 frames per second") : T("20 quadros por segundo", "20 frames per second"), i ? T("Movimento suave, na mesma velocidade de jogo", "Smooth movement, same game speed") : T("Como o jogo original desenha", "The way the original game draws"));
    i = dw_cfg.resolution > 1;
    snprintf(r, sizeof r, T("Resolução %d×", "%d× resolution"), dw_cfg.resolution);
    feature(7, y, i, r, i ? T("Mais nítida e sem tremor nos modelos 3D", "Sharper, with no jitter on 3D models") : T("A do PlayStation (320×240)", "The PlayStation's (320×240)"));
    if (ui->installing || ui->inst_err || must_install(ui)) {
        if (install_box(ui, 508, T("Abrir Arquivos", "Open Files"))) ui->page = UI_PAGE_FILES;
    } else {   /* the box takes the place of this row */
        i = dw_cfg.mod_rare;
        feature(8, y, i, T("Encontros raros", "Rare encounters"), i ? T("Mamemon, MetalMamemon e Piximon: 10% de chance", "Mamemon, MetalMamemon and Piximon: 10% chance") : T("Mamemon, MetalMamemon e Piximon: 3% de chance", "Mamemon, MetalMamemon and Piximon: 3% chance"));
        i = dw_cfg.mod_amounts;
        feature(9, y, i, T("Escolher a quantidade", "Choose the amount"), i ? T("Palmon, Mojyamon, clínica e outros", "Palmon, Mojyamon, clinic and others") : T("Alguns vendem só um item por vez", "Some sell only one item at a time"));
    }
}

/* ---------- settings ---------- */
#define ROW_H 54
static float toggle(float y, const char *t, const char *d, int *v)
{
    row(y, t, d);
    *v = segmented(MAIN_X + MAIN_W, y + 10, onoff, 2, *v);
    return y + ROW_H;
}

static void tab_game(Ui *ui, float y)
{
    int v = dw_cfg.new_species, on = 1;
    section(y, T("DIGIMON", "DIGIMON"), NULL);
    y = toggle(y + 8, T("Digimon novos", "New Digimon"), T("Feitos dos seus outros discos (aba Arquivos), com memory card separado", "Made from your other discs (Files tab), with a memory card of their own"), &v);
    if (!ui->installing) dw_cfg.new_species = v;
    if (dw_cfg.new_species) y = toggle(y, T("Evoluções expandidas", "Expanded evolutions"), T("Sempre ligadas com os Digimon novos", "Always on with the new Digimon"), &on);
    else y = toggle(y, T("Evoluções expandidas", "Expanded evolutions"), T("Digimon que eram só inimigos viram parceiros, e existe o nível Mega", "Digimon that were only enemies can be raised, and there is a Mega level"), &dw_cfg.mod_expanded);
    y = toggle(y, T("Digimon 3D no cenário", "3D Digimon in the scenery"), T("Digimon que o jogo desenha como figura plana viram o modelo 3D", "Digimon the game draws as flat pictures use their 3D models"), &dw_cfg.mod_sprite_npcs);
    y = toggle(y, T("Encontros raros", "Rare encounters"), T("Mamemon, MetalMamemon e Piximon aparecem 10% das vezes, em vez de 3%", "Mamemon, MetalMamemon and Piximon show up 10% of the time, instead of 3%"), &dw_cfg.mod_rare);
    y = toggle(y, T("Escolher a quantidade", "Choose the amount"), T("Quem vende ou troca um item por vez (Palmon, Mojyamon...) pergunta quantos", "Those who sell or trade one item at a time (Palmon, Mojyamon...) ask how many"), &dw_cfg.mod_amounts);
    y += 24;
    section(y, T("RITMO", "PACE"), NULL);
    y = toggle(y + 8, T("Correr no R1", "Run with R1"), T("Segurar R1 no mapa corre; andar devagar passa para o R2", "Hold R1 in the field to run; slow walk moves to R2"), &dw_cfg.mod_run);
    toggle(y, T("Velocidade da batalha no R2", "Battle speed with R2"), T("R2 na batalha alterna entre x1 e x2", "R2 in battle switches between x1 and x2"), &dw_cfg.mod_battle_speed);
}

static void tab_video(float y)
{
    section(y, T("JANELA", "WINDOW"), NULL);
    y += 8;
    row(y, T("Tamanho da janela", "Window size"), T("Tamanho inicial; a janela pode ser redimensionada", "Starting size; the window can be resized"));
    dw_cfg.window_scale = segmented(MAIN_X + MAIN_W, y + 10, escalas, 5, (dw_cfg.window_scale > 5 ? 5 : dw_cfg.window_scale) - 1) + 1;
    y = toggle(y + ROW_H, T("Tela cheia", "Fullscreen"), T("Alt+Enter também alterna durante o jogo", "Alt+Enter also toggles it while playing"), &dw_cfg.fullscreen);
    row(y, T("Proporção", "Aspect ratio"), T("4:3 como no original · 16:9 mostra mais cenário dos lados", "4:3 like the original · 16:9 shows more scenery on the sides"));
    dw_cfg.widescreen = segmented(MAIN_X + MAIN_W, y + 10, props, 2, dw_cfg.widescreen ? 1 : 0);
    dw_cfg.aspect = 0;
    y += ROW_H + 24;
    section(y, T("VÍDEOS DO JOGO", "GAME MOVIES"), NULL);
    y += 8;
    row(y, T("Mostrar vídeos", "Show movies"), T("Abertura e finais (o START pula)", "Opening and endings (START skips)"));
    dw_cfg.videos = segmented(MAIN_X + MAIN_W, y + 10, noyes, 2, dw_cfg.videos);
}

static void tab_graphics(float y)
{
    static const char *const render_l[2][2] = { { "Placa de vídeo", "Processador" }, { "Graphics card", "Processor" } };
    section(y, T("QUALIDADE", "QUALITY"), NULL);
    y += 8;
    row(y, T("Resolução interna", "Internal resolution"), T("Mais nítido e sem tremor nos modelos 3D", "Sharper, and no jitter on 3D models"));
    dw_cfg.resolution = segmented(MAIN_X + MAIN_W, y + 10, resol, 4, dw_cfg.resolution - 1) + 1;
    y += ROW_H;
    row(y, T("Pixels", "Pixels"), T("Nítidos como no original ou suavizados", "Sharp like the original, or smoothed"));
    dw_cfg.smooth_filter = segmented(MAIN_X + MAIN_W, y + 10, imgq, 2, dw_cfg.smooth_filter);
    y = toggle(y + ROW_H, T("60 fps suave", "Smooth 60 fps"), T("Quadros intermediários; o jogo continua na mesma velocidade", "In-between frames; the game keeps the same speed"), &dw_cfg.smooth_60) + 24;
    section(y, T("DESEMPENHO", "PERFORMANCE"), NULL);
    y += 8;
    row(y, T("Desenho", "Rendering"), T("Placa de vídeo é bem mais rápida; processador se der problema", "Graphics card is much faster; use the processor if it has problems"));
    dw_cfg.software_render = segmented(MAIN_X + MAIN_W, y + 10, render_l[dw_ui_en], 2, dw_cfg.software_render);
}

static void tab_audio(Ui *ui, float y)
{
    section(y, T("SOM", "SOUND"), NULL);
    y = toggle(y + 8, T("Som", "Sound"), T("Música e efeitos (o código de som original do jogo)", "Music and effects (the game's original sound code)"), &dw_cfg.sound) + 24;
    section(y, T("VOLUME", "VOLUME"), NULL);
    y += 8;
    row(y, T("Volume geral", "Master volume"), NULL);
    dw_cfg.volume = slider(ui, 1, MAIN_X + MAIN_W, y + 10, dw_cfg.volume);
    y += ROW_H;
    row(y, T("Volume dos vídeos", "Movie volume"), NULL);
    dw_cfg.video_volume = slider(ui, 2, MAIN_X + MAIN_W, y + 10, dw_cfg.video_volume);
}

static void tab_mods(float y)
{
    section(y, T("FORA DO MODO ASCENSION", "NOT IN THE ASCENSION MODE"), NULL);
    y = toggle(y + 8, T("Bonus Try com super ajuda", "Bonus Try super help"), T("Roletas procuram o símbolo certo na volta toda (do Vicen04)", "Reels look for the right symbol all the way round (by Vicen04)"), &dw_cfg.mod_bonus_super);
    toggle(y, T("Painel de testes (F1)", "Test panel (F1)"), T("Abas a mais no F1: stats, evolução, teleporte, tempo, itens e dinheiro", "More groups in F1: stats, evolution, teleport, time, items and money"), &dw_cfg.mod_test_panel);
}

static void chip(float x, float y, float w, const char *s, int active, int hv, double t)
{
    if (active) {
        int a = (int)(160 + 95 * sin(t * 6));
        rrect_border(x, y, w, 26, 7, 1.5f, C_ACCENT, C_CHOSEN, 255);
        text(F_MED, 12.5f, x + w / 2, y + 17.5f, C_ACCENT, 1, s);
        (void)a;
    } else {
        rrect(x, y, w, 26, 7, hv ? C_HOVER : C_PANEL, 255);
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
        text(F_MED, 13, MAIN_X + MAIN_W, 64, hv ? C_ACCENT : C_CYAN, 2, T("Restaurar padrão", "Restore defaults"));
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
    if (primary) rrect_grad(x, y, w, h, 9, hv ? 0xFFD98A : C_FIRE0, hv ? 0xFF8A4A : C_FIRE1);
    else rrect(x, y, w, h, 9, hv ? C_HOVER : C_PANEL2, 255);
    text(F_MED, 14, x + w / 2, y + h / 2 + 5, primary ? C_DARK : C_TEXT, 1, t);
    return clicked(x, y, w, h);
}

static void page_saves(Ui *ui, float y)
{
    char s[200];
    rrect(MAIN_X, y, MAIN_W, 150, 12, C_PANEL, 255);
    icon(3, MAIN_X + 24, y + 26, C_ACCENT);
    text(F_BOLD, 17, MAIN_X + 54, y + 40, C_TEXT, 0, dw_cfg.new_species ? T("Memory card do modo Ascension", "Memory card of the Ascension mode") : T("Memory card (porta 1)", "Memory card (slot 1)"));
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
    section(y, T("DICAS", "TIPS"), NULL);
    text(F_REG, 13.5f, MAIN_X, y + 30, C_TEXT, 0, T("• O arquivo card1.mcd tem o formato dos emuladores (DuckStation .mcd, ePSXe .mcr).", "• card1.mcd uses the emulator format (DuckStation .mcd, ePSXe .mcr)."));
    text(F_REG, 13.5f, MAIN_X, y + 54, C_TEXT, 0, T("• Para usar um save de emulador, copie o arquivo para a pasta com o nome card1.mcd.", "• To use an emulator save, copy it into the folder named card1.mcd."));
    text(F_REG, 13.5f, MAIN_X, y + 78, C_TEXT, 0, T("• O modo Ascension usa o card1_expanded.mcd, que começa como uma cópia do card1.mcd.", "• The Ascension mode uses card1_expanded.mcd, which starts as a copy of card1.mcd."));
    if (ui->message[0]) text(F_MED, 13.5f, MAIN_X, y + 116, C_GREEN, 0, ui->message);
    y += 140;
    section(y, T("QUANDO ALGO DER ERRADO", "WHEN SOMETHING GOES WRONG"), NULL);
    text(F_REG, 13.5f, MAIN_X, y + 30, C_TEXT, 0, T("Jogue gravando, repita o problema e feche o jogo. Os arquivos ficam na pasta Debug.", "Play while recording, repeat the problem and close the game. The files go to the Debug folder."));
    if (button(MAIN_X, y + 46, 280, 34, T("Jogar gravando para depuração", "Play while recording"), 0)) ui->action = UI_PLAY_DEBUG;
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
    rrect(10, 558, 200, h, 10, C_CHOSEN, 255);
    rrect(10, 558, 4, h, 2, C_ACCENT, 255);
    if (!offer) {
        if (ui->up_state == UP_CHECKING) st = T("verificando...", "checking...");
        if (ui->up_state == UP_CURRENT) st = T("atualizado", "up to date");
        snprintf(s, sizeof s, "v%s", ui->version);
        text(F_REG, 12, 26 + text(F_BOLD, 13.5f, 26, 583, C_ACCENT, 0, s) + 10, 583, C_MUTED, 0, st);
        return;
    }
    if (ui->up_state == UP_DOWNLOADING) {
        snprintf(s, sizeof s, T("Baixando v%s  %d%%", "Downloading v%s  %d%%"), ui->up_version, ui->up_pct);
        text(F_BOLD, 12.5f, 26, 583, C_TEXT, 0, s);
        rrect(26, 602, 172, 8, 4, C_PANEL2, 255);
        if (ui->up_pct > 0) rrect(26, 602, 172 * (float)ui->up_pct / 100.0f, 8, 4, C_ACCENT, 255);
        return;
    }
    snprintf(s, sizeof s, ui->up_state == UP_FAILED ? T("A atualização falhou", "The update failed") : T("v%s disponível", "v%s available"), ui->up_version);
    text(F_BOLD, 12.5f, 26, 578, ui->up_state == UP_FAILED ? C_RED : C_ACCENT, 0, s);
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

static void tab_interface(Ui *ui, float y)
{
    section(y, T("MENU INICIAL", "LAUNCHER"), NULL);
    y = lang_row(y + 8) - 16;
    row(y, T("Mostrar este menu ao abrir o jogo", "Show this menu when the game starts"), T("Desligado, segure Shift ao abrir para ver o menu", "When off, hold Shift on start to see the menu"));
    dw_cfg.show_launcher = segmented(MAIN_X + MAIN_W, y + 10, noyes, 2, dw_cfg.show_launcher);
    y += ROW_H + 24;
    section(y, T("ATUALIZAÇÕES", "UPDATES"), NULL);
    update_row(ui, y + 8);
}

static void page_settings(Ui *ui, float y)
{
    static const char *const tabs_l[2][UI_NTABS] = { { "Jogo", "Vídeo", "Gráficos", "Áudio", "Controles", "Mods", "Interface" },
        { "Game", "Video", "Graphics", "Audio", "Controls", "Mods", "Interface" } };
    const char *const *tabs = tabs_l[dw_ui_en];
    float x = MAIN_X + 36, by = 84, h = 36, gap = MAIN_W - 72;
    int i;
    if (!ui->capturing && IN->tab_prev) ui->tab = (ui->tab + UI_NTABS - 1) % UI_NTABS;
    if (!ui->capturing && IN->tab_next) ui->tab = (ui->tab + 1) % UI_NTABS;
    rrect(MAIN_X, by, MAIN_W, h, 8, C_SIDE, 255);
    for (i = 0; i < 2; i++) {   /* Q and W: previous and next */
        float kx = i ? MAIN_X + MAIN_W - 36 : MAIN_X;
        int hv = hover(kx, by, 36, h);
        text(F_BOLD, 14, kx + 18, by + 23, hv ? C_TEXT : C_ACCENT, 1, i ? "W" : "Q");
        if (hv && IN->mclick) { ui->tab = (ui->tab + (i ? 1 : UI_NTABS - 1)) % UI_NTABS; ui->capturing = 0; }
    }
    for (i = 0; i < UI_NTABS; i++) gap -= text_w(F_MED, 14, tabs[i]);
    gap /= UI_NTABS;
    for (i = 0; i < UI_NTABS; i++) {
        float w = text_w(F_MED, 14, tabs[i]) + gap;
        int hv = hover(x, by, w, h);
        if (hv && IN->mclick) { ui->tab = i; ui->capturing = 0; }
        if (ui->tab == i) { rrect(x, by, w, h, 0, C_PANEL2, 255); rrect(x, by + h - 3, w, 3, 0, C_ACCENT, 255); }
        text(F_MED, 14, x + w / 2, by + 23, ui->tab == i || hv ? C_TEXT : C_MUTED, 1, tabs[i]);
        x += w;
    }
    switch (ui->tab) {
    case UI_TAB_GAME: tab_game(ui, y); break;
    case UI_TAB_VIDEO: tab_video(y); break;
    case UI_TAB_GRAPHICS: tab_graphics(y); break;
    case UI_TAB_AUDIO: tab_audio(ui, y); break;
    case UI_TAB_CONTROLS: page_controls(ui, y - 4); break;
    case UI_TAB_MODS: tab_mods(y); break;
    default: tab_interface(ui, y); break;
    }
}

static void page_about(Ui *ui, float y)
{
    char s[160];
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
    section(y, T("ATALHOS NO JOGO", "IN-GAME SHORTCUTS"), NULL);
    text(F_REG, 13.5f, MAIN_X, y + 30, C_TEXT, 0, T("F1 ou Select  configurações     Alt+Enter  tela cheia     F12  foto da tela     Shift ao abrir  este menu", "F1 or Select  settings     Alt+Enter  fullscreen     F12  screenshot     Shift on start  this menu"));
    y += 38;
    text(F_REG, 11.5f, MAIN_X, y + 20, C_DIM, 0, T("Digimon World © Bandai. Fonte Poppins (SIL Open Font License).", "Digimon World © Bandai. Poppins font (SIL Open Font License)."));
}

/* the banner, scaled to w x h (average of the covered pixels) with corners in steps, like the boxes */
static void logo(float x, float y, float w, float h)
{
    int X0 = (int)(x * S + 0.5f), Y0 = (int)(y * S + 0.5f), WW = (int)(w * S + 0.5f), HH = (int)(h * S + 0.5f), i, j, U = (int)(2 * S + 0.5f);
    if (U < 1) U = 1;
    for (j = 0; j < HH; j++) {
        int v0 = j * LOGO_H / HH, v1 = (j + 1) * LOGO_H / HH;
        if (v1 <= v0) v1 = v0 + 1;
        for (i = 0; i < WW; i++) {
            int u0 = i * LOGO_W / WW, u1 = (i + 1) * LOGO_W / WW, u, v, n = 0, c[3] = { 0, 0, 0 };
            int dx = i < WW - 1 - i ? i : WW - 1 - i, dy = j < HH - 1 - j ? j : HH - 1 - j;
            if (dx / U + dy / U < 2) continue;
            if (u1 <= u0) u1 = u0 + 1;
            for (v = v0; v < v1; v++) for (u = u0; u < u1; u++) {
                const unsigned char *p = dw_logo + 3 * dw_logo[768 + v * LOGO_W + u];
                c[0] += p[0]; c[1] += p[1]; c[2] += p[2]; n++;
            }
            blend(X0 + i, Y0 + j, (uint32_t)(c[0] / n) << 16 | (uint32_t)(c[1] / n) << 8 | (uint32_t)(c[2] / n), 255);
        }
    }
}

/* mix of two colours, t from 0 to 1 */
static uint32_t mix(uint32_t a, uint32_t b, float t)
{
    uint32_t c = 0;
    int k;
    for (k = 0; k <= 16; k += 8) c |= (uint32_t)((float)(a >> k & 255) * (1 - t) + (float)(b >> k & 255) * t) << k;
    return c;
}

/* green to blue to violet, as the name in the art */
static uint32_t name_color(float t) { return t < 0.5f ? mix(0x35DD7C, 0x2F8FF0, t * 2) : mix(0x2F8FF0, 0x7A3BE8, t * 2 - 1); }

/* checks of the name, in a box with straight sides */
static void checks(float x, float y, float w, float h, float cell)
{
    int i, j, nx = (int)(w / cell), ny = (int)(h / cell);
    for (j = 0; j < ny; j++) for (i = 0; i < nx; i++) {
        uint32_t c = name_color((float)j / (float)(ny > 1 ? ny - 1 : 1));
        rrect(x + (float)i * cell, y + (float)j * cell, cell, cell, 0, (i + j) & 1 ? mix(c, 0xFFFFFF, 0.18f) : c, 255);
    }
}

/* behind the pages: a grid of points, pieces of data that come loose at the top right, and the edge of the sidebar */
static void backdrop(void)
{
    int i, j;
    for (j = 0; j < 36; j++) for (i = 0; i < 49; i++) rrect(228 + (float)i * 16, 8 + (float)j * 16, 1, 1, 0, C_LINE, 150);
    for (j = 0; j < 9; j++) for (i = 0; i < 34; i++) {
        unsigned h = (unsigned)(i * 7919 + j * 104729 + 13) * 2654435761u;
        float near = (float)i / 34 - (float)j / 11;   /* more of them near the corner */
        h = (h ^ h >> 15) * 2246822519u; h ^= h >> 13;
        if ((float)(h & 255) / 255 < near * 0.6f) rrect(728 + (float)i * 8, (float)j * 8, 8, 8, 0, name_color((float)(h >> 8 & 255) / 255), (int)(near * 95));
    }
    checks(218, 0, 4, UI_H, 4);
}

/* ---------- frame ---------- */
void ui_init(Ui *ui)
{
    memset(ui, 0, sizeof *ui);
    ui->page = UI_PAGE_HOME;
    ui->rom_focus = -1;
    ui->version = "";
    ui->url = "";
}

void ui_frame(Ui *ui, uint32_t *fb, int fw, int fh, float scale, const UiInput *in)
{
    int i, was_capturing = ui->capturing, was_focus = ui->rom_focus;
    float y;
    const UiInput *real = in;
    UiInput masked;
    int menu = ui->more;
    if (menu) {   /* the open menu takes the mouse and the keys; the page under it gets nothing */
        double t = in->time;
        memset(&masked, 0, sizeof masked);
        masked.mx = masked.my = -1000; masked.time = t;
        in = &masked;
    }
    fonts_init();
    FB = fb; FW = fw; FH = fh; S = scale; IN = in;
    if (ui->page != UI_PAGE_FILES) ui->rom_focus = was_focus = -1;
    clip_y0 = 0; clip_y1 = 1e9f;
    ui->action = UI_NONE;
    for (i = 0; i < fw * fh; i++) fb[i] = 0xFF000000u | C_BG;

    /* barra lateral */
    rrect(0, 0, 220, UI_H, 0, C_SIDE, 255);
    backdrop();
    logo(10, 10, 200, 216);   /* the name is part of the art */
    for (i = 0; i < UI_NPAGES; i++) {
        float iy = 238 + (float)i * 43;
        int sel = ui->page == i, hv = hover(10, iy, 200, 40) && !ui->capturing;
        if (sel) { rrect(10, iy, 200, 40, 9, C_PANEL2, 255); checks(14, iy + 8, 6, 24, 3); }
        else if (hv) rrect(10, iy, 200, 40, 9, C_PANEL, 255);
        icon(i, 32, iy + 12, sel ? C_ACCENT : (hv ? C_TEXT : C_MUTED));
        ptext(2, 62, iy + 27, sel || hv ? C_TEXT : C_MUTED, 0, page_names[i], 1);
        if (hv && in->mclick) { ui->page = i; ui->drag = 0; }
    }
    /* cards in the sidebar footer */
    {
        int hv = hover(10, 494, 200, 54);
        rrect(10, 494, 200, 54, 10, hv ? C_HOVER : C_PANEL2, 255);
        text(F_BOLD, 13, 24, 516, C_TEXT, 0, T("Código no GitHub", "Code on GitHub"));
        text(F_REG, 11, 24, 534, C_MUTED, 0, "PabloVMartins/DW1-Port");
        if (hv && in->mclick) ui->action = UI_OPEN_URL;
    }
    version_card(ui);

    /* cabecalho */
    ptext(4, MAIN_X + 3, 69, 0x4A2FA0, 0, page_names[ui->page], 1);
    ptext(4, MAIN_X, 66, C_TEXT, 0, page_names[ui->page], 1);
    if (ui->page != UI_PAGE_SETTINGS) {   /* there, the tabs take this place */
    text(F_REG, 13.5f, MAIN_X, 92, C_MUTED, 0, T("Digimon World  ·  PlayStation (EUA, SLUS-01032)", "Digimon World  ·  PlayStation (US, SLUS-01032)"));
        float x = MAIN_X;
        char s[160];
        dot(x, 108, ui->data_ok ? C_GREEN : C_RED, 0);
        x += 14 + text(F_REG, 13, x + 14, 116, C_TEXT, 0, ui->data_ok ? T("Dados do jogo", "Game data") : T("Dados do jogo não encontrados", "Game data not found")) + 22;
        if (ui->card_exists) { snprintf(s, sizeof s, "Memory card · %d %s", ui->card_saves, ui->card_saves == 1 ? "save" : "saves"); dot(x, 108, C_GREEN, 0); }
        else { snprintf(s, sizeof s, T("Memory card · novo", "Memory card · new")); dot(x, 108, C_ACCENT, 0); }
        x += 14 + text(F_REG, 13, x + 14, 116, C_TEXT, 0, s) + 22;
        if (ui->pad_name[0]) { snprintf(s, sizeof s, T("Controle · %s", "Controller · %s"), ui->pad_name); dot(x, 108, C_CYAN, 0); }
        else { snprintf(s, sizeof s, T("Nenhum controle (teclado)", "No controller (keyboard)")); dot(x, 108, C_MUTED, 1); }
        text(F_REG, 13, x + 14, 116, C_TEXT, 0, s);
    }

    /* conteudo */
    y = 150;
    switch (ui->page) {
    case UI_PAGE_HOME: page_home(ui, y - 6); break;
    case UI_PAGE_SETTINGS: page_settings(ui, y + 2); break;
    case UI_PAGE_FILES: page_files(ui, y + 2); break;
    case UI_PAGE_SAVES: page_saves(ui, y); break;
    default: page_about(ui, y + 10); break;
    }

    /* rodape */
    rrect(220, UI_H - 62, UI_W - 220, 1, 0, C_LINE, 255);
    {
        float w = text(F_REG, 13, MAIN_X, UI_H - 25, C_MUTED, 0, T("Modo de jogo", "Game mode"));
        text(F_BOLD, 13.5f, MAIN_X + w + 8, UI_H - 25, C_ACCENT, 0, mode_name(dw_mode_current()));
    }
    if (button(UI_W - 32 - 190 - 110, UI_H - 52, 100, 42, T("Sair", "Quit"), 0)) ui->action = UI_QUIT;
    {
        float bx = UI_W - 32 - 190, by = UI_H - 52;
        int hv = hover(bx, by, 190, 42);
        if (must_install(ui)) {   /* the big button is Install until everything the mode needs exists */
            int can = can_install(ui) || (!ui->installing && ui->page != UI_PAGE_FILES);   /* without the discs, it goes to where they are asked for */
            char lb[48];
            if (can) rrect_grad(bx, by, 190, 42, 10, hv ? 0xFFD98A : C_FIRE0, hv ? 0xFF8A4A : C_FIRE1);
            else rrect(bx, by, 190, 42, 10, C_PANEL2, 255);
            if (ui->installing) snprintf(lb, sizeof lb, T("Instalando %d%%", "Installing %d%%"), ui->inst_pct);
            else snprintf(lb, sizeof lb, "%s", !can_install(ui) && ui->page != UI_PAGE_FILES ? T("Indicar os discos", "Add the discs") : T("Instalar", "Install"));
            if (ptext(2, 0, 0, 0, 0, lb, 0) > 166) text(F_BOLD, 16, bx + 95, by + 27, can ? C_DARK : C_DIM, 1, lb);   /* too long for the pixel font */
            else ptext(2, bx + 95, by + 28, can ? C_DARK : C_DIM, 1, lb, 1);
            if (can && clicked(bx, by, 190, 42)) {
                if (can_install(ui)) ui->action = UI_INSTALL;
                else ui->page = UI_PAGE_FILES;
            }
        } else {
        int wait = must_wait(ui), off = wait || ui->up_state == UP_DOWNLOADING;   /* the update is about to close the launcher */
        const char *lb = wait ? T("Aguarde", "Wait") : T("Jogar", "Play");
        float w = off ? 190 : 146, mx = bx + w + 3, tx = bx + w / 2 - (ptext(2, 0, 0, 0, 0, lb, 0) + 22) / 2;   /* Play and, beside it, the button of the other ways to play */
        if (off) rrect(bx, by, w, 42, 10, C_PANEL2, 255);
        else {
            int hm = hover(mx, by, 41, 42) || menu;
            hv = hover(bx, by, w, 42);
            rrect_grad(bx, by, w, 42, 10, hv ? 0xFFD98A : C_FIRE0, hv ? 0xFF8A4A : C_FIRE1);
            rrect_grad(mx, by, 41, 42, 10, hm ? 0xFFD98A : C_FIRE0, hm ? 0xFF8A4A : C_FIRE1);
            line(mx + 14.5f, by + 24, mx + 20.8f, by + 17.5f, 2.4f, C_DARK);
            line(mx + 20.2f, by + 17.5f, mx + 26.5f, by + 24, 2.4f, C_DARK);
            if (clicked(mx, by, 41, 42)) ui->more = 1;
        }
        tri(tx, by + 14, tx, by + 28, tx + 12, by + 21, off ? C_DIM : C_DARK);
        ptext(2, tx + 22, by + 28, off ? C_DIM : C_DARK, 0, lb, 1);
        if (!off && clicked(bx, by, w, 42)) ui->action = UI_PLAY;
        }
    }
    if (was_focus >= 0) {   /* the path field has the keyboard */
        if (in->key_enter || in->key_esc) ui->rom_focus = -1;
    } else if (!was_capturing) {
        if (!must_install(ui) && !must_wait(ui) && (in->key_enter || in->pad_start)) ui->action = UI_PLAY;
        else if (must_install(ui) && in->key_enter && can_install(ui)) ui->action = UI_INSTALL;
        if (in->key_esc) ui->action = UI_QUIT;
    }
    if (menu) {   /* only with the button on Play: an install or an update closes it */
        float w = 330, h = 62, x = UI_W - 32 - w, my = UI_H - 52 - h - 8;
        int hv;
        IN = real;
        hv = hover(x + 5, my + 5, w - 10, h - 10);
        if (must_install(ui) || ui->up_state == UP_DOWNLOADING) ui->more = 0;
        else {
            rrect_border(x, my, w, h, 10, 1, C_MUTED, C_PANEL, 255);
            if (hv) rrect(x + 5, my + 5, w - 10, h - 10, 7, C_HOVER, 255);
            rrect(x + 20, my + 25, 12, 12, 6, C_RED, 255);
            text(F_MED, 14, x + 46, my + 27, C_TEXT, 0, T("Jogar gravando para depuração", "Play while recording"));
            text(F_REG, 12, x + 46, my + 45, C_MUTED, 0, T("Para relatar um problema (pasta Debug)", "To report a problem (Debug folder)"));
            if ((real->mclick && hv) || real->key_enter) ui->action = UI_PLAY_DEBUG;
            if (real->mclick || real->key_enter || real->key_esc) ui->more = 0;
        }
    }
    dw_mode_keep_custom();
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
    ptext(2, 20, 40, C_ACCENT, 0, T("Configurações", "Settings"), 1);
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
        else if (hv) rrect(10, iy, 200, gh, 9, C_PANEL, 255);
        text(sel ? F_BOLD : F_MED, 14.5f, 24, iy + gh / 2 + 5, sel || hv ? C_TEXT : C_MUTED, 0, pnl_group_name(i));
        if (hv && in->mclick) { ch_group = i; ch_row = ch_top = 0; }
    }
    text(F_REG, 11.5f, 20, CHEAT_H - 100, C_DIM, 0, T("↑ ↓ escolhe a linha", "↑ ↓ pick a row"));
    text(F_REG, 11.5f, 20, CHEAT_H - 82, C_DIM, 0, T("← → muda; clique digita", "← → change; click to type"));
    text(F_REG, 11.5f, 20, CHEAT_H - 64, C_DIM, 0, T("Shift / X: passo grande", "Shift / X: big step"));
    text(F_REG, 11.5f, 20, CHEAT_H - 46, C_DIM, 0, T("Enter / A: ação / editar", "Enter / A: action / edit"));
    text(F_REG, 11.5f, 20, CHEAT_H - 28, C_DIM, 0, T("Tab / LB RB: troca de grupo", "Tab / LB RB: change group"));

    ptext(2, X0, 40, C_TEXT, 0, pnl_group_name(ch_group), 1);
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
        rrect(X0, y, w, ROWH - 4, 8, sel ? C_PANEL2 : (hv ? C_PANEL : 0x151129), 255);
        if (sel) rrect(X0, y, 4, ROWH - 4, 2, C_ACCENT, 255);
        text(F_MED, 14.5f, X0 + 16, y + 23, C_TEXT, 0, label);
        if (kind == 1) {
            float bw = 190, bx = X0 + w - bw - 10;
            int bh = hover(bx, y + 4, bw, ROWH - 12);
            rrect(bx, y + 4, bw, ROWH - 12, 7, bh ? 0x9AF5CC : C_ACCENT, 255);
            text(F_BOLD, 13, bx + bw / 2, y + 22, C_DARK, 1, value[0] ? value : "OK");
            if (clicked(bx, y + 4, bw, ROWH - 12)) { act_g = ch_group; act_i = r; act_dir = 0; ch_row = r; }
        } else if (kind == 0) {
            float cx = X0 + w - 175, lx = cx - 150, rx = cx + 150;   /* arrows at the ends of the value */
            int hl = hover(lx - 14, y + 2, 28, ROWH - 8), hr = hover(rx - 14, y + 2, 28, ROWH - 8);
            tri(lx + 5, y + 10, lx + 5, y + 24, lx - 5, y + 17, hl ? C_ACCENT : C_MUTED);
            tri(rx - 5, y + 10, rx - 5, y + 24, rx + 5, y + 17, hr ? C_ACCENT : C_MUTED);
            if (pnl_choice_count(ch_group, r) > 0) {
                int hv2 = hover(cx - 135, y + 2, 270, ROWH - 8);
                if (hv2) rrect(cx - 135, y + 3, 270, ROWH - 10, 6, C_HOVER, 255);
                if (clicked(cx - 135, y + 2, 270, ROWH - 8)) { pick_open(ch_group, r); ch_row = r; }
            }
            {
                int cur, mn, mx;
                if (pnl_num_range(ch_group, r, &cur, &mn, &mx)) {
                    int hv2 = hover(cx - 80, y + 2, 160, ROWH - 8);
                    if (hv2 && !(ch_edit && ch_eg == ch_group && ch_ei == r)) rrect(cx - 80, y + 3, 160, ROWH - 10, 6, C_HOVER, 255);
                    if (clicked(cx - 80, y + 2, 160, ROWH - 8)) { ch_edit = 1; ch_eg = ch_group; ch_ei = r; ch_efresh = 1; snprintf(ch_eb, sizeof ch_eb, "%d", cur); ch_row = r; }
                }
            }
            if (ch_edit && ch_eg == ch_group && ch_ei == r) {
                rrect(cx - 80, y + 3, 160, ROWH - 10, 6, C_BG, 255);
                rrect(cx - 80, y + ROWH - 8, 160, 2, 0, C_ACCENT, 255);
                text(F_BOLD, 14, cx, y + 23, C_ACCENT, 1, ch_eb);
                if (ch_blink / 3 & 1) rrect(cx + text_w(F_BOLD, 14, ch_eb) / 2 + 2, y + 9, 2, 18, 0, C_ACCENT, 255);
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
    rrect(X0, CHEAT_H - 54, CHEAT_W - X0 - 24, 34, 8, 0x151129, 255);
    text(F_REG, 13, X0 + 14, CHEAT_H - 32, st[0] ? C_ACCENT : C_DIM, 0, st[0] ? st : T("Alterações valem para o save atual.", "Changes apply to the current save."));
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
        text(F_BOLD, 18, PX + 24, PY + 38, C_ACCENT, 0, lab);
        rrect(PX + 24, PY + 54, PW - 48, 36, 8, 0x151129, 255);
        text(F_MED, 15, PX + 38, PY + 78, ch_q[0] ? C_TEXT : C_DIM, 0, ch_q[0] ? ch_q : T("Digite para buscar (nome ou número)", "Type to search (name or number)"));
        if ((ch_blink / 3) & 1) rrect(PX + 38 + (ch_q[0] ? text_w(F_MED, 15, ch_q) : 0), PY + 62, 2, 20, 0, C_ACCENT, 255);
        for (k = 0; k < PROWS && ch_ptop + k < ch_nidx; k++) {
            int r = ch_ptop + k;
            float y = PY + 100 + (float)k * PRH, w = PW - 48;
            int hv = hover(PX + 24, y, w, PRH - 2);
            pnl_choice_name(ch_pg, ch_pi, ch_idx[r], nm, sizeof nm);
            rrect(PX + 24, y, w, PRH - 2, 6, r == ch_sel ? C_PANEL2 : (hv ? C_PANEL : 0x151129), 255);
            if (r == ch_sel) rrect(PX + 24, y, 4, PRH - 2, 2, C_ACCENT, 255);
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
