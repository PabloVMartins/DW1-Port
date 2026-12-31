#ifndef DW_GPU_H
#define DW_GPU_H

/* Software PlayStation 1 GPU: 1024x512 VRAM of 16-bit pixels and an
 * interpreter of the GP0 packets (the same ones the PsyQ primitives keep
 * right after the "tag" field). Independent of SDL and the Sony headers. */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GPU_VRAM_W 1024
#define GPU_VRAM_H 512

typedef struct Gpu {
    uint16_t vram[GPU_VRAM_H][GPU_VRAM_W];

    /* drawing environment */
    int clip_x1, clip_y1, clip_x2, clip_y2;
    int ofs_x, ofs_y;
    int tp_x, tp_y;      /* texture page base (pixels) */
    int tp_abr;          /* semi-transparency mode 0..3 */
    int tp_depth;        /* 0 = 4 bits (CLUT), 1 = 8 bits (CLUT), 2 = 15 bits */
    int tw_mask_x, tw_mask_y, tw_off_x, tw_off_y; /* texture window (in units of 8) */
    int set_mask, check_mask;
    int dither;

    /* exibicao */
    int disp_x, disp_y, disp_w, disp_h;
    int disp_rgb24;
    int disp_enabled;
    /* higher internal resolution (display only): copy of the VRAM hs times larger on each axis,
       drawn together with the original VRAM; textures and reads always use the original */
    int hs;
    uint16_t *hv;
    /* widescreen: screen area (x 0..320, y 0..480 of Digimon World) drawn in its
       own, wider buffer (ws_m extra pixels on each side) */
    int ws_m;
    uint16_t *wsb;
    uint32_t prims_drawn; /* estatistica: primitivas executadas */
    uint32_t prims_unknown;
} Gpu;

extern Gpu dw_gpu;

void gpu_reset(Gpu *g);

/* Runs ONE GP0 packet (n 32-bit words, with the command word in w[0]). */
void gpu_gp0(Gpu *g, const uint32_t *w, int n);

/* VRAM transfers (coordinates wrap around the edges, like the hardware). */
extern void (*gpu_load_hook)(uint16_t (*vram)[GPU_VRAM_W], int x, int y, int w, int h);
void gpu_load_image(Gpu *g, int x, int y, int w, int h, const uint16_t *src);
void gpu_store_image(Gpu *g, int x, int y, int w, int h, uint16_t *dst);
void gpu_move_image(Gpu *g, int sx, int sy, int dx, int dy, int w, int h);
void gpu_fill_rect(Gpu *g, int x, int y, int w, int h, uint8_t r, uint8_t gr, uint8_t b);

/* Pictures of the port, drawn by the packet 0x1Fnnnnnn (gpu_picture.inc): strips of GPU_PICTURE_STRIP rows,
   each with 256 colours (R, G, B) and then its palette indexes. Rows cover the 240 lines of the screen. */
#define GPU_PICTURE_STRIP 32
typedef struct { int w, h; const uint8_t *data; } GpuPicture;
extern const GpuPicture *gpu_pictures;
extern int gpu_npictures;

/* Internal resolution scale (1 = original, up to 4). */
void gpu_set_scale(Gpu *g, int s);
/* A new ordering table starts: the depth of the models drawn before no longer counts. */
void gpu_depth_begin(Gpu *g);
/* widescreen margin in original pixels (0 = off); call before gpu_set_scale */
extern int gpu_ws_margin;
/* aspect of the image gpu_display_rgba delivered (width/height on the TV) */
extern float gpu_display_aspect;
/* Threads for drawing the high-resolution image (call once; 1 = no threads). */
void gpu_set_threads(int n);
/* Runs the pending high-resolution commands (before reading g->hv directly). */
void gpu_hflush(Gpu *g);

/* Converts the display area to RGBA8888 (byte 0 = R). Returns width/height. */
void gpu_display_rgba(const Gpu *g, uint32_t *out, int max_w, int max_h, int *w, int *h);

static inline uint16_t gpu_rgb15(int r, int g, int b) /* 0..255 -> 15 bits */
{
    return (uint16_t)((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10));
}

#ifdef __cplusplus
}
#endif
#endif
