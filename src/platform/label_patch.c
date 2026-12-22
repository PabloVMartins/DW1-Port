/* Translated label images.
 *
 * Some labels of the game are pictures inside the textures (PROFILE, NAME, ITEM, ...). A label
 * patch file (<Translation folder>/labels*.txt) replaces the pixels of such a label after the
 * game uploads its texture to the VRAM. The patches hold palette indexes only (the game's own
 * palette is used), never any of the original picture.
 *
 * File format (4-bit textures, X in 4-bit pixels = VRAM word x * 4 + pixel):
 *     # comment
 *     @ <X> <Y> <w> <h> <crc32 of the original pixels, hex>
 *     <h rows of w characters: 0-9a-f = new palette index, '.' = keep the original pixel>
 *   8-bit textures use "@8" instead of "@", X in 8-bit pixels (VRAM word x * 2 + pixel) and two
 *   characters per pixel ("ff" = index 255, ".." = keep).
 *
 * The crc guards against patching another texture that is loaded at the same place: the patch
 * is applied only when the pixels in the VRAM are exactly the ones it was made for.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#endif

#define VW 1024
#define VH 512

typedef struct { int x, y, w, h, bpp; uint32_t crc; short *px; } LabelPatch;   /* px: -1 = keep */
static LabelPatch *lp;
static int lp_n, lp_cap;
extern int dw_tx_off;
int dw_labels_loaded;

static uint32_t crc32_update(uint32_t c, const unsigned char *p, size_t n)
{
    size_t i; int k;
    for (i = 0; i < n; i++) { c ^= p[i]; for (k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
    return c;
}

static void lp_add(LabelPatch *p)
{
    if (lp_n == lp_cap) { lp_cap = lp_cap ? lp_cap * 2 : 64; lp = (LabelPatch *)realloc(lp, (size_t)lp_cap * sizeof *lp); }
    lp[lp_n++] = *p;
}

static void lp_load_file(const char *path)
{
    FILE *f = fopen(path, "r");
    char line[1024];
    LabelPatch cur; int row = 0, have = 0;
    if (!f) return;
    memset(&cur, 0, sizeof cur);
    while (fgets(line, sizeof line, f)) {
        size_t n = strlen(line);
        while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
        if (line[0] == '@') {
            unsigned x, y, w, h, crc; int b8 = (line[1] == '8');
            if (have && row == cur.h) lp_add(&cur);
            have = 0;
            if (sscanf(line + 1 + b8, "%u %u %u %u %x", &x, &y, &w, &h, &crc) == 5 && w && h && w <= 256 && h <= 256) {
                cur.bpp = b8 ? 8 : 4; cur.x = (int)x; cur.y = (int)y; cur.w = (int)w; cur.h = (int)h; cur.crc = crc;
                cur.px = (short *)malloc((size_t)w * h * sizeof(short));
                memset(cur.px, 0xFF, (size_t)w * h * sizeof(short));
                row = 0; have = 1;
            }
        } else if (have && line[0] != '#' && row < cur.h) {
            int i, cpp = cur.bpp / 4;
            for (i = 0; i < cur.w && line[i * cpp]; i++) {
                int v = 0, k, ok = 1;
                for (k = 0; k < cpp; k++) {
                    char ch = line[i * cpp + k];
                    int d = (ch >= '0' && ch <= '9') ? ch - '0' : (ch >= 'a' && ch <= 'f') ? ch - 'a' + 10 : -1;
                    if (d < 0) { ok = 0; break; }
                    v = v * 16 + d;
                }
                cur.px[row * cur.w + i] = ok ? (short)v : (short)-1;
            }
            row++;
        }
    }
    if (have && row == cur.h) lp_add(&cur); else if (have) free(cur.px);
    fclose(f);
}

int dw_labels_load(const char *dir)
{
    char path[1100];
#ifdef _WIN32
    WIN32_FIND_DATAA fd; HANDLE h;
    snprintf(path, sizeof path, "%s\\labels*.txt", dir);
    h = FindFirstFileA(path, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do { snprintf(path, sizeof path, "%s\\%s", dir, fd.cFileName); lp_load_file(path); } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
#else
    DIR *d = opendir(dir); struct dirent *e;
    if (d) {
        while ((e = readdir(d))) {
            int l = (int)strlen(e->d_name);
            if (!strncmp(e->d_name, "labels", 6) && l > 4 && !strcmp(e->d_name + l - 4, ".txt")) {
                snprintf(path, sizeof path, "%s/%s", dir, e->d_name); lp_load_file(path);
            }
        }
        closedir(d);
    }
#endif
    dw_labels_loaded = lp_n;
    return lp_n;
}

/* called after the game uploads a rectangle (VRAM words) to the VRAM */
void dw_labels_apply(uint16_t (*vram)[VW], int rx, int ry, int rw, int rh)
{
    int k;
    if (!lp_n || dw_tx_off) return;
    for (k = 0; k < lp_n; k++) {
        const LabelPatch *p = &lp[k];
        int ppw = 16 / p->bpp, mask = (1 << p->bpp) - 1;
        int wx0 = p->x / ppw, wx1 = (p->x + p->w - 1) / ppw;
        uint32_t c = 0xFFFFFFFFu; int i, j;
        if (wx0 < rx || wx1 >= rx + rw || p->y < ry || p->y + p->h > ry + rh) continue;
        for (j = 0; j < p->h; j++)
            for (i = 0; i < p->w; i++) {
                int X = p->x + i; unsigned char v = (unsigned char)((vram[p->y + j][X / ppw] >> ((X % ppw) * p->bpp)) & mask);
                c = crc32_update(c, &v, 1);
            }
        if ((c ^ 0xFFFFFFFFu) != p->crc) { if (getenv("DW_LABELS_LOG")) fprintf(stderr, "label patch %d (%d,%d %dx%d): crc mismatch\n", k, p->x, p->y, p->w, p->h); continue; }
        if (getenv("DW_LABELS_LOG")) fprintf(stderr, "label patch %d applied\n", k);
        for (j = 0; j < p->h; j++)
            for (i = 0; i < p->w; i++) {
                int X = p->x + i, sh = (X % ppw) * p->bpp; short v = p->px[j * p->w + i];
                uint16_t *wp = &vram[p->y + j][X / ppw];
                if (v < 0) continue;
                *wp = (uint16_t)((*wp & ~(mask << sh)) | ((unsigned)v << sh));
            }
    }
}
