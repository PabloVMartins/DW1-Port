/* gpu_demo: renderiza quadros de teste com a cadeia completa do port:
 *   GTE em software -> primitivas da Sony (POLY_G4, POLY_FT4...) -> lista ordenada
 *   -> DrawOTag -> GPU em software -> imagem.
 *
 *   gpu_demo quadro.ppm [angulo_em_graus]
 *
 * Precisa dos cabecalhos da Sony (-I) e de um executavel de 32 bits com base baixa
 * (as listas de primitivas guardam enderecos de 24 bits). */
#include <libgpu.h>
#include <libgte.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/gpu/gpu.h"
#include "../src/gte/gte_macros.h"
#ifdef DW_HAVE_SDL3
#include "../src/platform/present.h"
#endif

#define OT_LEN 256
static u_long ot[OT_LEN];
static POLY_G4 faces[8];
static POLY_FT4 ft4;
static POLY_F3 tri;
static LINE_F2 lines[4];
static DR_MODE mode_semi, mode_opaque;
static u_long tex_words[64];

typedef struct { short x, y, z, pad; } SVEC;
static const SVEC cube[8] = {
    { -100, -100, -100, 0 }, { 100, -100, -100, 0 }, { 100, 100, -100, 0 }, { -100, 100, -100, 0 },
    { -100, -100, 100, 0 },  { 100, -100, 100, 0 },  { 100, 100, 100, 0 },  { -100, 100, 100, 0 },
};
static const int face_idx[6][4] = {
    { 0, 1, 3, 2 }, { 5, 4, 6, 7 }, { 4, 0, 7, 3 }, { 1, 5, 2, 6 }, { 4, 5, 0, 1 }, { 3, 2, 7, 6 },
};
static const unsigned char face_col[6][3] = {
    { 255, 80, 80 }, { 80, 255, 80 }, { 80, 120, 255 }, { 255, 255, 80 }, { 255, 80, 255 }, { 80, 255, 255 },
};

static void set_rotation(double ax, double ay)
{
    double cx = cos(ax), sx = sin(ax), cy = cos(ay), sy = sin(ay);
    /* R = Rx * Ry, em ponto fixo 4.12 */
    double m[3][3] = {
        { cy, 0, sy },
        { sx * sy, cx, -sx * cy },
        { -cx * sy, sx, cx * cy },
    };
    int16_t e[9];
    int i, j;
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) e[i * 3 + j] = (int16_t)lrint(m[i][j] * 4096.0);
    dw_gte_ctc2(0, ((uint32_t)(uint16_t)e[1] << 16) | (uint16_t)e[0]);
    dw_gte_ctc2(1, ((uint32_t)(uint16_t)e[3] << 16) | (uint16_t)e[2]);
    dw_gte_ctc2(2, ((uint32_t)(uint16_t)e[5] << 16) | (uint16_t)e[4]);
    dw_gte_ctc2(3, ((uint32_t)(uint16_t)e[7] << 16) | (uint16_t)e[6]);
    dw_gte_ctc2(4, (uint16_t)e[8]);
}

static void write_ppm(const char *path)
{
    static uint32_t px[1024 * 512];
    int w, h, i;
    FILE *f;
    gpu_display_rgba(&dw_gpu, px, 1024, 512, &w, &h);
    f = fopen(path, "wb");
    if (!f) { perror(path); exit(1); }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (i = 0; i < w * h; i++) {
        unsigned char c[3] = { (unsigned char)(px[i] & 0xFF), (unsigned char)((px[i] >> 8) & 0xFF),
                               (unsigned char)((px[i] >> 16) & 0xFF) };
        fwrite(c, 1, 3, f);
    }
    fclose(f);
}

static DRAWENV g_draw;

static int render(double deg)
{
    PutDrawEnv(&g_draw);   /* limpa o fundo (isbg) a cada quadro */
    int f, nface = 0, i, j;
    short sx[4], sy[4];
    ClearOTag(ot, OT_LEN);

    /* GTE: projecao, plano de tela a 300 de distancia */
    dw_gte_ctc2(26, 300);                          /* H */
    dw_gte_ctc2(5, 0); dw_gte_ctc2(6, 0); dw_gte_ctc2(7, 700);   /* translacao (0,0,700) */
    set_rotation(deg * 0.017453 * 0.7, deg * 0.017453);

    for (f = 0; f < 6; f++) {
        POLY_G4 *p = &faces[nface];
        int otz, k;
        long area;
        uint32_t sxy[4];
        uint32_t sz3 = 0, sz_sum = 0;

        for (k = 0; k < 4; k++) {
            gte_ldv0(&cube[face_idx[f][k]]);
            gte_rtps();
            gte_stsxy(&sxy[k]);
            gte_stsz(&sz3);
            sz_sum += sz3;
            sx[k] = (short)(sxy[k] & 0xFFFF); sy[k] = (short)(sxy[k] >> 16);
        }
        /* descarte de faces de costas: area com sinal do triangulo 0,1,2 */
        area = (long)(sx[1] - sx[0]) * (sy[2] - sy[0]) - (long)(sx[2] - sx[0]) * (sy[1] - sy[0]);
        if (area <= 0) continue;

        SetPolyG4(p);
        for (k = 0; k < 4; k++) {
            int shade = 150 + 105 * ((k & 1) ^ (k >> 1) ? 0 : 1);
            (&p->x0)[k * 2] = sx[k]; (&p->x0)[k * 2 + 1] = sy[k];
            (void)shade;
        }
        p->x0 = sx[0]; p->y0 = sy[0]; p->x1 = sx[1]; p->y1 = sy[1];
        p->x2 = sx[2]; p->y2 = sy[2]; p->x3 = sx[3]; p->y3 = sy[3];
        p->r0 = face_col[f][0];         p->g0 = face_col[f][1];         p->b0 = face_col[f][2];
        p->r1 = face_col[f][0] / 2;     p->g1 = face_col[f][1] / 2;     p->b1 = face_col[f][2] / 2;
        p->r2 = face_col[f][0] / 2;     p->g2 = face_col[f][1] / 2;     p->b2 = face_col[f][2] / 2;
        p->r3 = face_col[f][0] / 4;     p->g3 = face_col[f][1] / 4;     p->b3 = face_col[f][2] / 4;
        otz = (int)(sz_sum / 4 / 4);                /* profundidade media / 4 */
        if (otz >= OT_LEN) otz = OT_LEN - 1;
        AddPrim(&ot[OT_LEN - 1 - otz], p);
        nface++;
    }

    /* quadrado texturizado (xadrez com CLUT) a esquerda, na frente de tudo */
    SetPolyFT4(&ft4);
    ft4.r0 = ft4.g0 = ft4.b0 = 128;
    ft4.x0 = -150; ft4.y0 = -100; ft4.x1 = -86; ft4.y1 = -100;
    ft4.x2 = -150; ft4.y2 = -36;  ft4.x3 = -86; ft4.y3 = -36;
    ft4.u0 = 0;  ft4.v0 = 0;  ft4.u1 = 15; ft4.v1 = 0;
    ft4.u2 = 0;  ft4.v2 = 15; ft4.u3 = 15; ft4.v3 = 15;
    ft4.clut = GetClut(0, 480);
    ft4.tpage = GetTPage(0, 0, 320, 0);
    AddPrim(&ot[2], &ft4);

    /* triangulo semitransparente (modo aditivo) sobre o cubo */
    SetPolyF3(&tri);
    tri.r0 = 90; tri.g0 = 90; tri.b0 = 90;
    tri.x0 = 20; tri.y0 = 10; tri.x1 = 150; tri.y1 = 60; tri.x2 = 40; tri.y2 = 100;
    SetSemiTrans(&tri, 1);
    setlen(&mode_semi, 1); mode_semi.tag = 0; setlen(&mode_semi, 1);
    mode_semi.code[0] = 0xE1000000u | (1u << 5);   /* abr = 1: B + F */
    setlen(&mode_opaque, 1);
    mode_opaque.code[0] = 0xE1000000u;
    AddPrim(&ot[1], &mode_opaque);
    AddPrim(&ot[1], &tri);
    AddPrim(&ot[1], &mode_semi);

    /* moldura em linhas */
    for (i = 0; i < 4; i++) {
        short x0 = (short)(i == 1 ? 155 : -155), x1 = (short)(i == 3 ? -155 : 155);
        short y0 = (short)(i == 0 ? -115 : 115), y1 = (short)(i == 2 ? -115 : 115);
        SetLineF2(&lines[i]);
        lines[i].r0 = 255; lines[i].g0 = 255; lines[i].b0 = 255;
        if (i == 0) { lines[i].x0 = -155; lines[i].y0 = -115; lines[i].x1 = 155; lines[i].y1 = -115; }
        if (i == 1) { lines[i].x0 = 155;  lines[i].y0 = -115; lines[i].x1 = 155; lines[i].y1 = 115; }
        if (i == 2) { lines[i].x0 = 155;  lines[i].y0 = 115;  lines[i].x1 = -155; lines[i].y1 = 115; }
        if (i == 3) { lines[i].x0 = -155; lines[i].y0 = 115;  lines[i].x1 = -155; lines[i].y1 = -115; }
        (void)x0; (void)x1; (void)y0; (void)y1;
        AddPrim(&ot[0], &lines[i]);
    }

    DrawOTag(ot);
    DrawSync(0);
    return nface;
}

int main(int argc, char **argv)
{
    DISPENV disp;
    int nface = 0, i, j, janela = argc > 1 && !strcmp(argv[1], "--window");
    double deg = argc > 2 ? atof(argv[2]) : 35.0;
    uint16_t tex[16 * 16 / 4], clut[16];
    RECT r;

    if (argc < 2) { fprintf(stderr, "uso: %s quadro.ppm [graus]\n", argv[0]); return 2; }
    if ((uintptr_t)ot > 0xFFFFFF) { fprintf(stderr, "executavel precisa de base baixa\n"); return 1; }

    dw_gte_reset();
    ResetGraph(0);
    SetDefDispEnv(&disp, 0, 0, 320, 240);
    PutDispEnv(&disp);
    SetDispMask(1);
    SetDefDrawEnv(&g_draw, 0, 0, 320, 240);
    g_draw.ofs[0] = 160; g_draw.ofs[1] = 120;
    g_draw.isbg = 1; g_draw.r0 = 20; g_draw.g0 = 24; g_draw.b0 = 48;

    /* textura 4 bits 16x16 (xadrez) em (320,0) e CLUT em (0,480) */
    for (i = 0; i < 16 * 16 / 4; i++) tex[i] = 0;
    for (j = 0; j < 16; j++)
        for (i = 0; i < 16; i++) {
            int idx = (((i >> 2) + (j >> 2)) & 1) ? 1 : 2;
            if (i == 0 || j == 0) idx = 3;
            tex[j * 4 + i / 4] |= (uint16_t)(idx << ((i & 3) * 4));
        }
    for (i = 0; i < 16; i++) clut[i] = 0;
    clut[1] = (uint16_t)gpu_rgb15(255, 220, 60);
    clut[2] = (uint16_t)gpu_rgb15(200, 60, 40);
    clut[3] = (uint16_t)gpu_rgb15(255, 255, 255);
    r.x = 320; r.y = 0; r.w = 4; r.h = 16;     LoadImage(&r, (u_long *)(void *)tex);
    r.x = 0;   r.y = 480; r.w = 16; r.h = 1;   LoadImage(&r, (u_long *)(void *)clut);
    (void)tex_words;

    nface = render(deg);
#ifdef DW_HAVE_SDL3
    if (janela) {
        if (dw_present_init("Digimon World port - demo GPU", 3)) return 1;
        do {
            deg += 1.0;
            nface = render(deg);
            VSync(0);
        } while (dw_present_frame());
        dw_present_quit();
        return 0;
    }
#endif
    if (!janela) write_ppm(argv[1]);
    fprintf(stderr, "ok: %d faces visiveis, %u primitivas, %u desconhecidas, flag GTE=0x%08X\n",
            nface, dw_gpu.prims_drawn, dw_gpu.prims_unknown, dw_gte_cfc2(31));
    return 0;
}
