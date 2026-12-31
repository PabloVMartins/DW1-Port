/* Pictures of the port (the first screens of the Ascension mode) drawn at the internal resolution.
   Packet 0x1Fnnnnnn, unused by the PS1: picture n over the whole screen, margins included. It takes its turn in the
   drawing list, so fades and menus cover it like any other background. */
const GpuPicture *gpu_pictures;
int gpu_npictures;

typedef struct { int n, S, M; uint32_t *rgba; uint16_t *p15; } PicCache;
static PicCache pic_1x = { -1 }, pic_hi = { -1 };

/* resizes to (320 + 2M) x 240 pixels times S: linear when it grows, average of the area when it shrinks */
static const PicCache *pic_get(PicCache *c, int n, int S, int M)
{
    static const uint8_t bayer[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };
    const GpuPicture *p = &gpu_pictures[n];
    int W = (WS_W + 2 * M) * S, H = 240 * S, x, y, i, j;
    double k = p->h / (double)H, rad = k > 1 ? k : 1;
    size_t strip = 768 + (size_t)p->w * GPU_PICTURE_STRIP;
    if (c->n == n && c->S == S && c->M == M) return c;
    free(c->rgba); free(c->p15);
    c->n = -1;
    c->rgba = (uint32_t *)malloc((size_t)W * H * 4); c->p15 = (uint16_t *)malloc((size_t)W * H * 2);
    if (!c->rgba || !c->p15) { free(c->rgba); free(c->p15); c->rgba = NULL; c->p15 = NULL; return NULL; }
    for (y = 0; y < H; y++) {
        double sy = (y + 0.5) * k - 0.5;
        int y0 = (int)ceil(sy - rad), y1 = (int)floor(sy + rad);
        for (x = 0; x < W; x++) {
            double sx = (x + 0.5 - W / 2.0) * k + p->w / 2.0 - 0.5, sum = 0, ch[3] = { 0, 0, 0 };
            int x0 = (int)ceil(sx - rad), x1 = (int)floor(sx + rad), v[3], d[3];
            for (j = y0; j <= y1; j++) {
                int jj = imax(0, imin(p->h - 1, j));
                const uint8_t *pal = p->data + (size_t)(jj / GPU_PICTURE_STRIP) * strip;
                const uint8_t *row = pal + 768 + (size_t)(jj % GPU_PICTURE_STRIP) * p->w;
                double wy = 1 - fabs(j - sy) / rad;
                for (i = x0; i <= x1; i++) {
                    const uint8_t *q = pal + 3 * row[imax(0, imin(p->w - 1, i))];
                    double w = wy * (1 - fabs(i - sx) / rad);
                    ch[0] += w * q[0]; ch[1] += w * q[1]; ch[2] += w * q[2]; sum += w;
                }
            }
            for (i = 0; i < 3; i++) {
                v[i] = imin(255, (int)(ch[i] / sum + 0.5));
                d[i] = imin(255, v[i] * 248 / 255 + bayer[y & 3][x & 3] / 2);   /* 5 bits per channel, dithered */
            }
            c->rgba[(size_t)y * W + x] = (uint32_t)v[0] | (uint32_t)v[1] << 8 | (uint32_t)v[2] << 16;   /* alpha 0 = mask bit off */
            c->p15[(size_t)y * W + x] = gpu_rgb15(d[0], d[1], d[2]);
        }
    }
    c->n = n; c->S = S; c->M = M;
    return c;
}

static void gpu_picture(Gpu *g, int n)
{
    int x0 = g->ofs_x - WS_W / 2, y0 = g->ofs_y - 120, S = g->hs, M = g->wsb ? g->ws_m : 0, W, y;
    const PicCache *c;
    if (n >= gpu_npictures || x0 < 0 || y0 < 0 || x0 + WS_W > GPU_VRAM_W || y0 + 240 > GPU_VRAM_H) return;
    if (!(c = pic_get(&pic_1x, n, 1, 0))) return;
    for (y = 0; y < 240; y++) memcpy(&g->vram[y0 + y][x0], &c->p15[y * WS_W], WS_W * 2);
    if (!g->hv) return;
    gpu_hflush(g);
    if (x0 != WS_X0 || y0 + 240 > WS_H) M = 0;     /* the margins belong to the screen area only */
    if (!(c = pic_get(&pic_hi, n, S, M))) return;
    W = (WS_W + 2 * M) * S;
    if (ggl_on) {
        ggl_dirty(x0, y0, WS_W, 240);
        ggl_draw_batch();
        b_fb = (GLuint)-1;
        p_glActiveTexture(GL_TEXTURE0);
        p_glBindTexture(GL_TEXTURE_2D, g->wsb && x0 == WS_X0 && y0 + 240 <= WS_H ? ggl_tex_wide : ggl_tex_main);
        p_glTexSubImage2D(GL_TEXTURE_2D, 0, x0 * S, y0 * S, W, 240 * S, GL_RGBA, GL_UNSIGNED_BYTE, c->rgba);
        p_glBindTexture(GL_TEXTURE_2D, ggl_tex_vram);
        return;
    }
    for (y = 0; y < 240 * S; y++) {
        uint16_t *d = hv_run(g, (x0 - M) * S, y0 * S + y, W);
        if (d) memcpy(d, &c->p15[(size_t)y * W], (size_t)W * 2);
    }
}
