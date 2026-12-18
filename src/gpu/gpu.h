#ifndef DW_GPU_H
#define DW_GPU_H

/* GPU do PlayStation 1 em software: VRAM de 1024x512 pixels de 16 bits e um
 * interpretador dos pacotes GP0 (os mesmos que as primitivas do PsyQ guardam
 * logo depois do campo "tag"). Independente de SDL e dos cabecalhos da Sony. */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GPU_VRAM_W 1024
#define GPU_VRAM_H 512

typedef struct Gpu {
    uint16_t vram[GPU_VRAM_H][GPU_VRAM_W];

    /* ambiente de desenho */
    int clip_x1, clip_y1, clip_x2, clip_y2;
    int ofs_x, ofs_y;
    int tp_x, tp_y;      /* base da pagina de textura (pixels) */
    int tp_abr;          /* modo de semitransparencia 0..3 */
    int tp_depth;        /* 0 = 4 bits (CLUT), 1 = 8 bits (CLUT), 2 = 15 bits */
    int tw_mask_x, tw_mask_y, tw_off_x, tw_off_y; /* janela de textura (em unidades de 8) */
    int set_mask, check_mask;
    int dither;

    /* exibicao */
    int disp_x, disp_y, disp_w, disp_h;
    int disp_rgb24;
    int disp_enabled;
    /* resolucao interna maior (so para exibir): copia da VRAM hs vezes maior em cada eixo,
       desenhada junto com a VRAM original; texturas e leituras usam sempre a original */
    int hs;
    uint16_t *hv;
    /* widescreen: area de tela (x 0..320, y 0..480 do Digimon World) desenhada num
       buffer proprio, mais largo (ws_m pixels a mais de cada lado) */
    int ws_m;
    uint16_t *wsb;
    uint32_t prims_drawn; /* estatistica: primitivas executadas */
    uint32_t prims_unknown;
} Gpu;

extern Gpu dw_gpu;

void gpu_reset(Gpu *g);

/* Executa UM pacote GP0 (n palavras de 32 bits, com a palavra de comando em w[0]). */
void gpu_gp0(Gpu *g, const uint32_t *w, int n);

/* Transferencias de VRAM (coordenadas dao a volta nas bordas, como no hardware). */
void gpu_load_image(Gpu *g, int x, int y, int w, int h, const uint16_t *src);
void gpu_store_image(Gpu *g, int x, int y, int w, int h, uint16_t *dst);
void gpu_move_image(Gpu *g, int sx, int sy, int dx, int dy, int w, int h);
void gpu_fill_rect(Gpu *g, int x, int y, int w, int h, uint8_t r, uint8_t gr, uint8_t b);

/* Escala da resolucao interna (1 = original, ate 4). */
void gpu_set_scale(Gpu *g, int s);
/* margem do widescreen em pixels do original (0 = desligado); chamar antes de gpu_set_scale */
extern int gpu_ws_margin;
/* proporcao da imagem que gpu_display_rgba entregou (largura/altura na TV) */
extern float gpu_display_aspect;
/* Threads para desenhar a imagem de alta resolucao (chamar uma vez; 1 = sem threads). */
void gpu_set_threads(int n);
/* Executa os comandos de alta resolucao pendentes (antes de ler g->hv diretamente). */
void gpu_hflush(Gpu *g);
/* 60 fps suave: quadros intermediarios interpolados (ver gpu.c) */
extern int gpu_interp_enabled;
void gpu_interp_frame_end(Gpu *g);
int  gpu_interp_render(Gpu *g, float t);
void gpu_interp_restore(Gpu *g);
void gpu_interp_snapshot(Gpu *g);

/* Converte a area de exibicao para RGBA8888 (byte 0 = R). Devolve largura/altura. */
void gpu_display_rgba(const Gpu *g, uint32_t *out, int max_w, int max_h, int *w, int *h);

static inline uint16_t gpu_rgb15(int r, int g, int b) /* 0..255 -> 15 bits */
{
    return (uint16_t)((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10));
}

#ifdef __cplusplus
}
#endif
#endif
