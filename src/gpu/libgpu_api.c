#include <time.h>
/* Implementation of libgpu/libetc (graphics part) on top of the software GPU.
 * Uses the Sony libgpu.h structures (RECT, DRAWENV, DISPENV, P_TAG, TIM_IMAGE...). */
#include <libgpu.h>
#include <libetc.h>

#include <string.h>
#include <stdlib.h>
#include <stdio.h>

#include "gpu.h"
#include "gfx_platform.h"

void (*dw_vsync_hook)(void);

static int frame_count;
static int hblank_total;
static int hblank_last;
static void (*vsync_cb)(void);
static void (*drawsync_cb)(void);
static DISPENV cur_disp;
static DRAWENV cur_draw;

#define XYW(x, y) ((((uint32_t)(y) & 0xFFFFu) << 16) | ((uint32_t)(x) & 0xFFFFu))

static void gp0_1(uint32_t a) { gpu_gp0(&dw_gpu, &a, 1); }

/* ---------------- inicializacao ---------------- */
/* mode 0: resets the GPU (without clearing the VRAM, like the hardware) and turns the screen off;
   mode 1: only cancels the drawing in progress (here drawing is already synchronous: nothing to do);
   mode 3: resets keeping the current drawing/display environments. */
int ResetGraph(int mode)
{
    static uint16_t *save;
    if (mode == 1) return 0;
    if (!save) save = malloc(sizeof dw_gpu.vram);
    if (save) memcpy(save, dw_gpu.vram, sizeof dw_gpu.vram);
    if (mode == 3) {
        Gpu keep = dw_gpu;
        gpu_reset(&dw_gpu);
        dw_gpu.disp_x = keep.disp_x; dw_gpu.disp_y = keep.disp_y;
        dw_gpu.disp_w = keep.disp_w; dw_gpu.disp_h = keep.disp_h;
        dw_gpu.disp_rgb24 = keep.disp_rgb24; dw_gpu.disp_enabled = keep.disp_enabled;
    } else {
        gpu_reset(&dw_gpu);
        dw_gpu.disp_enabled = 0;           /* the game turns the screen on with SetDispMask(1) */
        frame_count = 0;
        hblank_total = hblank_last = 0;
    }
    if (save) memcpy(dw_gpu.vram, save, sizeof dw_gpu.vram);
    return 0;
}

int SetGraphDebug(int level)
{
    static int old;
    int r = old;
    old = level;
    return r;
}

int ResetCallback(void) { return 0; }

/* ---------------- tempo ---------------- */
/* Busy-wait loops (e.g. the pause does while(PAUSE_STATE) PadRead(1); without VSync).
   On the PS1 vblanks keep arriving during the loop; here, after several
   queries in the same frame, we pass a vblank: window, controller and callbacks move. */
static uint64_t last_vblank_ns;
int dw_no_real_time;   /* recordings and replays: a slow frame of the computer must not change the game */
uint64_t dw_now_ns(void);
void dw_busy_poll(void)
{
    static int last_frame = -1, polls;
    if (frame_count != last_frame) { last_frame = frame_count; polls = 0; return; }
    if (++polls < 8) return;
    /* A loop that really waits reaches 256 queries at once; a normal frame makes fewer than 20 (Horizon's 60 fps
       reads VSync(-1) several times without waiting). The vblank then comes right away and the window does the
       waiting: waiting here for a whole frame before drawing made the pause run below 60 Hz, and the sound ran dry.
       Fewer queries only count when a frame's time has already passed (never in recordings, which must not depend
       on the speed of the computer). */
    if (polls < 256 && (dw_no_real_time || (last_vblank_ns && dw_now_ns() - last_vblank_ns < 16666667ull))) return;
    polls = 0;
    frame_count++;
    hblank_total += 263;
    last_frame = frame_count;
    if (dw_vsync_hook) dw_vsync_hook();
    if (vsync_cb) vsync_cb();
    last_vblank_ns = dw_now_ns();
}

/* line counter (hblanks) like the PS1 timer 1: 263 per vblank, and within the
   frame it advances with the real time since the last vblank (63.4 us per line) */
int dw_hblank_counter(void)
{
    uint64_t d = last_vblank_ns ? dw_now_ns() - last_vblank_ns : 0;
    int l = (int)(d / 63391ull);
    if (l > 262) l = 262;
    return hblank_total + l;
}

int VSync(int mode)
{
    int n, i, ret;
    if (mode < 0) { dw_busy_poll(); return frame_count; }
    if (mode == 1) return dw_hblank_counter() - hblank_total;   /* lines since the last vblank */
    n = mode == 0 ? 1 : mode;
    for (i = 0; i < n; i++) {
        frame_count++;
        hblank_total += 263;
        if (dw_vsync_hook) dw_vsync_hook();
        if (vsync_cb) vsync_cb();
        last_vblank_ns = dw_now_ns();
    }
    ret = hblank_total - hblank_last;
    hblank_last = hblank_total;
    return ret;
}

int VSyncCallback(void (*f)(void)) { vsync_cb = f; return 0; }

/* Rasterization is synchronous: there is never a pending draw. */
int DrawSync(int mode) { (void)mode; if (drawsync_cb) drawsync_cb(); return 0; }
u_long DrawSyncCallback(void (*func)()) { u_long old = (u_long)(uintptr_t)drawsync_cb; drawsync_cb = func; return old; }

/* ---------------- ambientes ---------------- */
/* 0x80092A44 */
DISPENV *SetDefDispEnv(DISPENV *env, int x, int y, int w, int h)
{
    env->disp.x = (short)x; env->disp.y = (short)y; env->disp.w = (short)w; env->disp.h = (short)h;
    env->screen.x = 0; env->screen.y = 0; env->screen.w = 0; env->screen.h = 0;
    env->isinter = 0; env->isrgb24 = 0; env->pad0 = 0; env->pad1 = 0;
    return env;
}

DISPENV *PutDispEnv(DISPENV *env)
{
    cur_disp = *env;
    dw_gpu.disp_x = env->disp.x;
    dw_gpu.disp_y = env->disp.y;
    dw_gpu.disp_w = env->disp.w;
    dw_gpu.disp_h = env->disp.h;
    dw_gpu.disp_rgb24 = env->isrgb24 ? 1 : 0;
    return env;
}

DISPENV *GetDispEnv(DISPENV *env) { *env = cur_disp; return env; }

void SetDispMask(int mask) { dw_gpu.disp_enabled = mask ? 1 : 0; }

/* 0x80092990 (NTSC); dr_env is not touched, tpage = 10 as in the original */
DRAWENV *SetDefDrawEnv(DRAWENV *env, int x, int y, int w, int h)
{
    env->clip.x = (short)x; env->clip.y = (short)y; env->clip.w = (short)w; env->clip.h = (short)h;
    env->tw.x = env->tw.y = env->tw.w = env->tw.h = 0;
    env->r0 = env->g0 = env->b0 = 0;
    env->dtd = 1;
    env->dfe = h < 257 ? 1 : 0;
    env->ofs[0] = (short)x; env->ofs[1] = (short)y;
    env->tpage = 10;
    env->isbg = 0;
    return env;
}

static uint32_t tw_bits(int x, int y, int w, int h)
{
    uint32_t mx = w ? (uint32_t)((-w) & 0xFF) >> 3 : 0, my = h ? (uint32_t)((-h) & 0xFF) >> 3 : 0;
    uint32_t ox = w ? (uint32_t)(x & (w - 1)) >> 3 : 0, oy = h ? (uint32_t)(y & (h - 1)) >> 3 : 0;
    return mx | (my << 5) | (ox << 10) | (oy << 15);
}

DRAWENV *PutDrawEnv(DRAWENV *env)
{
    cur_draw = *env;
    gp0_1(0xE1000000u | (env->tpage & 0x1FFu) | ((uint32_t)(env->dtd & 1) << 9) | ((uint32_t)(env->dfe & 1) << 10));
    gp0_1(0xE2000000u | tw_bits(env->tw.x, env->tw.y, env->tw.w, env->tw.h));
    gp0_1(0xE3000000u | ((uint32_t)env->clip.x & 0x3FFu) | (((uint32_t)env->clip.y & 0x3FFu) << 10));
    gp0_1(0xE4000000u | (((uint32_t)env->clip.x + env->clip.w - 1) & 0x3FFu) |
          ((((uint32_t)env->clip.y + env->clip.h - 1) & 0x3FFu) << 10));
    gp0_1(0xE5000000u | ((uint32_t)env->ofs[0] & 0x7FFu) | (((uint32_t)env->ofs[1] & 0x7FFu) << 11));
    if (env->isbg) ClearImage(&env->clip, env->r0, env->g0, env->b0);
    return env;
}

DRAWENV *GetDrawEnv(DRAWENV *env) { *env = cur_draw; return env; }

/* ---------------- VRAM ---------------- */
/* 0x80094818 / _clr: with x and w multiples of 64 it uses the fast fill (GP0 02, which the
   hardware rounds in blocks of 16); otherwise the original draws an exact rectangle. */
int ClearImage(RECT *rect, u_char r, u_char g, u_char b)
{
    uint32_t w[3];
    if ((rect->x & 0x3F) || (rect->w & 0x3F)) {
        int rw = rect->w < 0 ? 0 : rect->w > 1023 ? 1023 : rect->w;
        int rh = rect->h < 0 ? 0 : rect->h > 511 ? 511 : rect->h;
        gpu_fill_rect(&dw_gpu, rect->x, rect->y, rw, rh, r, g, b);
        return 0;
    }
    w[0] = 0x02000000u | r | ((uint32_t)g << 8) | ((uint32_t)b << 16);
    w[1] = XYW(rect->x, rect->y);
    w[2] = XYW(rect->w, rect->h);
    gpu_gp0(&dw_gpu, w, 3);
    return 0;
}

int LoadImage(RECT *rect, u_long *p)
{
    gpu_load_image(&dw_gpu, rect->x, rect->y, rect->w, rect->h, (const uint16_t *)(const void *)p);
    return 0;
}

int StoreImage(RECT *rect, u_long *p)
{
    gpu_store_image(&dw_gpu, rect->x, rect->y, rect->w, rect->h, (uint16_t *)(void *)p);
    return 0;
}

int MoveImage(RECT *rect, int x, int y)
{
    gpu_move_image(&dw_gpu, rect->x, rect->y, x, y, rect->w, rect->h);
    return 0;
}

u_short GetClut(int x, int y) { return (u_short)(((y) << 6) | (((x) >> 4) & 0x3F)); }

u_short GetTPage(int tp, int abr, int x, int y)
{
    return (u_short)(((tp & 3) << 7) | ((abr & 3) << 5) | ((y & 0x100) >> 4) | ((x & 0x3FF) >> 6) | ((y & 0x200) << 2));
}

u_short LoadClut(u_long *clut, int x, int y)
{
    RECT r;
    r.x = (short)x; r.y = (short)y; r.w = 256; r.h = 1;
    LoadImage(&r, clut);
    return GetClut(x, y);
}

/* ---------------- TIM ---------------- */
static u_long *tim_cur;

int OpenTIM(u_long *addr)
{
    if (!addr || addr[0] != 0x10) return -1;   /* TIM identifier */
    tim_cur = addr + 2;
    return 0;
}

TIM_IMAGE *ReadTIM(TIM_IMAGE *img)
{
    u_long *p = tim_cur;
    u_long flag;
    if (!p) return 0;
    flag = p[-1];
    img->mode = flag;
    if (flag & 8) {                             /* has a CLUT */
        img->crect = (RECT *)(void *)(p + 1);
        img->caddr = p + 3;
        p += p[0] / 4;
    } else {
        img->crect = 0;
        img->caddr = 0;
    }
    img->prect = (RECT *)(void *)(p + 1);
    img->paddr = p + 3;
    return img;
}

/* ---------------- primitivas ---------------- */
void AddPrim(void *ot, void *p)
{
    if ((uintptr_t)p < 0x200000u || (((P_TAG *)ot)->addr == 0)) {
        static void *last;
        void *ra = __builtin_return_address(0);
        if (ra != last) { fprintf(stderr, "[warning] AddPrim(ot=%p [%08X], p=%p) called from %p\n", ot, (unsigned)*(u_long *)ot, p, ra); last = ra; }
    }
    addPrim(ot, p);
}

/* 0x80092B38: turns the "texture without modulation" bit of the code on/off */
void SetShadeTex(void *p, int tge)
{
    P_TAG *t = (P_TAG *)p;
    t->code = (u_char)(tge ? (t->code | 1) : (t->code & ~1));
}

void SetSemiTrans(void *p, int abe)
{
    P_TAG *t = (P_TAG *)p;
    t->code = (u_char)(abe ? (t->code | 2) : (t->code & ~2));
}

void SetDrawLoad(DR_LOAD *p, RECT *rect)
{
    int n = ((rect->w * rect->h) + 1) / 2;      /* data words */
    p->tag = 0;
    setlen(p, 3 + n);
    p->code[0] = 0xA0000000u;
    p->code[1] = XYW(rect->x, rect->y);
    p->code[2] = XYW(rect->w, rect->h);
}

#define SETPRIM(name, type, len, code) void name(type *p) { setlen(p, len); setcode(p, code); }
SETPRIM(SetLineF2, LINE_F2, 3, 0x40)
/* polygonal lines: the last field is the 0x55555555 terminator */
void SetLineF3(LINE_F3 *p) { setlen(p, 5); setcode(p, 0x48); p->pad = 0x55555555; }
void SetLineF4(LINE_F4 *p) { setlen(p, 6); setcode(p, 0x4C); p->pad = 0x55555555; }
SETPRIM(SetPolyF4, POLY_F4, 5, 0x28)
SETPRIM(SetPolyFT3, POLY_FT3, 7, 0x24)
SETPRIM(SetPolyFT4, POLY_FT4, 9, 0x2C)
SETPRIM(SetPolyG4, POLY_G4, 8, 0x38)
SETPRIM(SetPolyGT4, POLY_GT4, 12, 0x3C)
SETPRIM(SetLineG2, LINE_G2, 4, 0x50)
void SetLineG3(LINE_G3 *p) { setlen(p, 7); setcode(p, 0x58); p->pad = 0x55555555; }
void SetLineG4(LINE_G4 *p) { setlen(p, 9); setcode(p, 0x5C); p->pad = 0x55555555; }
SETPRIM(SetPolyF3, POLY_F3, 4, 0x20)
SETPRIM(SetPolyG3, POLY_G3, 6, 0x30)
SETPRIM(SetPolyGT3, POLY_GT3, 9, 0x34)
SETPRIM(SetSprt, SPRT, 4, 0x64)
SETPRIM(SetSprt16, SPRT_16, 3, 0x7C)
SETPRIM(SetSprt8, SPRT_8, 3, 0x74)
SETPRIM(SetTile, TILE, 3, 0x60)
SETPRIM(SetTile1, TILE_1, 2, 0x68)
SETPRIM(SetTile8, TILE_8, 2, 0x70)
SETPRIM(SetTile16, TILE_16, 2, 0x78)

u_long *ClearOTag(u_long *ot, int n)
{
    int i;
    for (i = 0; i < n - 1; i++) { ot[i] = 0; setaddr(&ot[i], &ot[i + 1]); }
    ot[n - 1] = 0;
    setaddr(&ot[n - 1], 0xFFFFFFu);
    return ot;
}

/* As in the original (0x80094A20), the list ends in two empty packets. GsSortOt cuts the last
   two when it joins lists: without them it would cut two real primitives. */
u_long *ClearOTagR(u_long *ot, int n)
{
    static u_long end[2];
    int i;
    end[1] = 0; setaddr(&end[1], 0xFFFFFFu);
    end[0] = 0; setaddr(&end[0], &end[1]);
    ot[0] = 0;
    setaddr(&ot[0], &end[0]);
    for (i = 1; i < n; i++) { ot[i] = 0; setaddr(&ot[i], &ot[i - 1]); }
    return ot;
}

/* walks the sorted list and runs each primitive on the GPU */
/* debug: dw_ot_dump != NULL writes the primitives of the next DrawOTag to that file */
FILE *dw_ot_dump;
void dw_hud_packet(const void *p);
void dw_hud_frame_end(void);
extern int dw_hud_cur;
void DrawOTag(u_long *p)
{
    unsigned guard = 0;
    FILE *dump = dw_ot_dump;
    { extern void gpu_ws_frame_start(Gpu *g); gpu_ws_frame_start(&dw_gpu); }
    gpu_depth_begin(&dw_gpu);
    dw_ot_dump = NULL;
    for (;;) {
        P_TAG *t = (P_TAG *)p;
        unsigned len = t->len;
        uint32_t next = t->addr;
        if (dump && len) {
            unsigned k;
            for (k = 1; k <= len; k++) fprintf(dump, "%08X ", (unsigned)p[k]);
            fputc('\n', dump);
        }
        if (len) { dw_hud_packet(p); gpu_gp0(&dw_gpu, (const uint32_t *)(const void *)(p + 1), (int)len); }
        if (next == DW_PRIM_END) break;
        p = (u_long *)dw_prim_ptr(next);
        if (++guard > 8000000u) {
            if (dump) fclose(dump);
            fprintf(stderr, "FATAL ERROR: primitive list with a loop or corrupted\n");
            abort();
        }
    }
    dw_hud_cur = 0;
    dw_hud_frame_end();
    if (dump) { fclose(dump); fprintf(stderr, "[port] primitive list written\n"); }
}

void DrawPrim(void *p)
{
    P_TAG *t = (P_TAG *)p;
    if (t->len) gpu_gp0(&dw_gpu, (const uint32_t *)p + 1, (int)t->len);
}
