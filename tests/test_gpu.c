/* Testes da GPU em software, pixel a pixel. Sai com 0 se tudo passar. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/gpu/gpu.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FALHA linha %d: %s\n", __LINE__, #c); fails++; } } while (0)
#define CHECK_EQ(a, b) do { long long _a = (long long)(a), _b = (long long)(b); \
    if (_a != _b) { printf("FALHA linha %d: %s = 0x%llX, esperado 0x%llX\n", __LINE__, #a, _a, _b); fails++; } } while (0)

static Gpu *G;
#define PX(x, y) (G->vram[(y)][(x)])
#define XY(x, y) ((uint32_t)(((y) & 0xFFFF) << 16) | (uint32_t)((x) & 0xFFFF))

static void fresh(void) { gpu_reset(G); }
static void gp0(const uint32_t *w, int n) { gpu_gp0(G, w, n); }
static void cmd1(uint32_t c) { gp0(&c, 1); }

static long count_nonzero(int x0, int y0, int x1, int y1)
{
    long n = 0; int x, y;
    for (y = y0; y <= y1; y++) for (x = x0; x <= x1; x++) if (PX(x, y)) n++;
    return n;
}

static void test_fill_and_vram(void)
{
    uint32_t w[3];
    uint16_t buf[6], out[6];
    int i;

    fresh();
    w[0] = 0x020000FFu; w[1] = XY(16, 32); w[2] = ((uint32_t)8 << 16) | 33;   /* 33 -> arredonda p/ 48 */
    gp0(w, 3);
    CHECK_EQ(PX(16, 32), 0x001F);                   /* vermelho 5 bits */
    CHECK_EQ(PX(16 + 47, 32 + 7), 0x001F);
    CHECK_EQ(PX(16 + 48, 32), 0);                   /* largura arredondada para multiplo de 16 */
    CHECK_EQ(PX(16, 32 + 8), 0);
    CHECK_EQ(count_nonzero(0, 0, 1023, 511), 48 * 8);

    /* carga/leitura de VRAM, com a volta nas bordas */
    for (i = 0; i < 6; i++) buf[i] = (uint16_t)(0x100 + i);
    gpu_load_image(G, 1022, 510, 3, 2, buf);        /* da a volta em x e em y */
    CHECK_EQ(PX(1022, 510), 0x100); CHECK_EQ(PX(1023, 510), 0x101); CHECK_EQ(PX(0, 510), 0x102);
    CHECK_EQ(PX(1022, 511), 0x103); CHECK_EQ(PX(0, 511), 0x105);
    gpu_store_image(G, 1022, 510, 3, 2, out);
    CHECK(memcmp(buf, out, 6 * 2) == 0);

    /* mover com sobreposicao nao corrompe */
    gpu_move_image(G, 1022, 510, 1023, 510, 3, 1);
    CHECK_EQ(PX(1023, 510), 0x100); CHECK_EQ(PX(0, 510), 0x101); CHECK_EQ(PX(1, 510), 0x102);

    /* GP0 0x80: copia VRAM->VRAM */
    fresh();
    PX(5, 5) = 0x1234; PX(6, 5) = 0x4321;
    { uint32_t c[4] = { 0x80000000u, XY(5, 5), XY(100, 200), (1u << 16) | 2 }; gp0(c, 4); }
    CHECK_EQ(PX(100, 200), 0x1234); CHECK_EQ(PX(101, 200), 0x4321);
}

static void test_flat(void)
{
    uint32_t t[4] = { 0x20FFFFFFu, XY(0, 0), XY(10, 0), XY(0, 10) };
    uint32_t q[5] = { 0x2800FF00u, XY(20, 20), XY(30, 20), XY(20, 30), XY(30, 30) };

    fresh();
    gp0(t, 4);
    CHECK_EQ(PX(1, 1), 0x7FFF);
    CHECK_EQ(PX(0, 0), 0x7FFF);
    CHECK_EQ(PX(9, 0), 0x7FFF);
    CHECK_EQ(PX(9, 9), 0);
    CHECK_EQ(count_nonzero(0, 0, 40, 40), 55);      /* regra superior/esquerda: x+y < 10 */

    gp0(q, 5);
    CHECK_EQ(PX(20, 20), 0x03E0);
    CHECK_EQ(PX(29, 29), 0x03E0);
    CHECK_EQ(PX(30, 25), 0);                        /* borda direita/inferior excluida */
    CHECK_EQ(PX(25, 30), 0);
    CHECK_EQ(count_nonzero(20, 20, 40, 40), 100);   /* quadrilatero 10x10 sem furo na diagonal */

    /* orientacao invertida desenha igual */
    fresh();
    { uint32_t t2[4] = { 0x20FFFFFFu, XY(0, 0), XY(0, 10), XY(10, 0) }; gp0(t2, 4); }
    CHECK_EQ(count_nonzero(0, 0, 40, 40), 55);

    /* triangulo degenerado e grande demais nao desenham */
    fresh();
    { uint32_t d[4] = { 0x20FFFFFFu, XY(0, 0), XY(5, 5), XY(10, 10) }; gp0(d, 4); }
    CHECK_EQ(count_nonzero(0, 0, 40, 40), 0);
    { uint32_t d[4] = { 0x20FFFFFFu, XY(0, 0), XY(1100, 0), XY(0, 10) }; gp0(d, 4); }
    CHECK_EQ(count_nonzero(0, 0, 1023, 40), 0);
}

static void test_gouraud(void)
{
    /* quadrilatero 16x4 com gradiente horizontal preto -> branco */
    uint32_t q[9] = { 0x38000000u, XY(0, 0), 0x00FFFFFFu, XY(16, 0), 0x00000000u, XY(0, 4), 0x00FFFFFFu, XY(16, 4) };
    int r8, g8, b8;
    uint16_t p;

    fresh();
    gp0(q, 8);
    p = PX(8, 1);
    r8 = p & 31; g8 = (p >> 5) & 31; b8 = (p >> 10) & 31;
    CHECK(r8 >= 15 && r8 <= 16);                     /* metade: 128 >> 3 = 16 (+/- 1) */
    CHECK(r8 == g8 && g8 == b8);
    CHECK_EQ(PX(0, 1) & 31, 0);
    CHECK((PX(15, 1) & 31) >= 29);
}

static void setup_tex4(void)
{
    cmd1(0xE1000000u);                               /* pagina (0,0), 4 bits, abr 0 */
    PX(0, 500) = 0x0000;                             /* CLUT: indice 0 = transparente */
    PX(1, 500) = 0x03E0;                             /* indice 1 = verde */
    PX(2, 500) = 0x8001;                             /* indice 2 = vermelho com bit STP */
    PX(0, 0) = 0x1111;                               /* v=0: u=0..3 -> indice 1 */
    PX(0, 1) = 0x0000;                               /* v=1: transparente */
    PX(1, 0) = 0x2222;                               /* u=4..7 -> indice 2 */
}

static void test_textured(void)
{
    uint32_t clut = (uint32_t)((500 << 6) | 0) << 16;
    uint32_t s[4];

    fresh(); setup_tex4();
    s[0] = 0x65808080u; s[1] = XY(100, 100); s[2] = clut | 0x0000; s[3] = (2u << 16) | 4;  /* raw */
    PX(100, 101) = 0x7FFF;                           /* fundo nao nulo */
    gp0(s, 4);
    CHECK_EQ(PX(100, 100), 0x03E0);
    CHECK_EQ(PX(103, 100), 0x03E0);
    CHECK_EQ(PX(104, 100), 0);
    CHECK_EQ(PX(100, 101), 0x7FFF);                  /* texel 0 = transparente: fundo intacto */

    fresh(); setup_tex4();
    s[0] = 0x64808080u;                              /* modulado por 0x80 = identidade */
    gp0(s, 4);
    CHECK_EQ(PX(100, 100), 0x03E0);

    fresh(); setup_tex4();
    s[0] = 0x64404040u;                              /* metade da cor: 31*64>>7 = 15 */
    gp0(s, 4);
    CHECK_EQ(PX(100, 100), 15 << 5);

    /* bit STP do texel e preservado no VRAM */
    fresh(); setup_tex4();
    s[0] = 0x65808080u; s[2] = clut | 0x0004; s[3] = (1u << 16) | 1;                       /* u=4 -> indice 2 */
    gp0(s, 4);
    CHECK_EQ(PX(100, 100), 0x8001);

    /* poligono texturizado: quadrado 8x1 com o mesmo mapeamento 1:1 */
    fresh(); setup_tex4();
    {
        uint32_t q[9] = { 0x2D808080u, XY(50, 50), clut | 0x0000, XY(54, 50), (0u << 16) | 0x0004,
                          XY(50, 51), 0x0100, XY(54, 51), 0x0104 };
        /* quad texturizado raw (0x2D): v0=(50,50) uv(0,0) clut; v1=(54,50) uv(4,0) tpage 0; v2=(50,51) uv(0,1); v3=(54,51) uv(4,1) */
        gp0(q, 9);
        CHECK_EQ(PX(50, 50), 0x03E0);
        CHECK_EQ(PX(53, 50), 0x03E0);
        CHECK_EQ(PX(54, 50), 0);
        CHECK_EQ(PX(50, 51), 0);                     /* ainda a linha transparente */
    }
}

static void test_textured_more(void)
{
    uint32_t clut = (uint32_t)((500 << 6) | 0) << 16;
    uint32_t s[4];

    /* modulacao nos 3 canais: texel branco (31,31,31) * cor (0x40,0x20,0x60)/128 */
    fresh(); setup_tex4();
    PX(3, 500) = 0x7FFF;
    PX(2, 0) = 0x3333;                               /* u=8..11 -> indice 3 */
    s[0] = 0x64604020u; s[1] = XY(10, 10); s[2] = clut | 0x0008; s[3] = (1u << 16) | 1;
    gp0(s, 4);
    CHECK_EQ(PX(10, 10) & 31, (31 * 0x20) >> 7);            /* R = 7  */
    CHECK_EQ((PX(10, 10) >> 5) & 31, (31 * 0x40) >> 7);     /* G = 15 */
    CHECK_EQ((PX(10, 10) >> 10) & 31, (31 * 0x60) >> 7);    /* B = 23 */
    /* modulacao satura em 31 */
    s[0] = 0x64FFFFFFu; s[1] = XY(11, 10);
    gp0(s, 4);
    CHECK_EQ(PX(11, 10), 0x7FFF);

    /* poligono: texel 0 e transparente, e o deslocamento de desenho vale para poligonos */
    fresh(); setup_tex4();
    cmd1(0xE5000000u | (3u << 11) | 2u);             /* deslocamento (2,3) */
    {
        uint32_t q[9] = { 0x2D808080u, XY(50, 50), clut | 0x0000, XY(54, 50), 0x0004,
                          XY(50, 52), 0x0200, XY(54, 52), 0x0204 };   /* 4x2: v=0 verde, v=1 transparente */
        PX(52, 54) = 0x7FFF; PX(55, 54) = 0x7FFF;      /* fundo nao nulo: transparente nao pode escurecer */
        gp0(q, 9);
        CHECK_EQ(PX(52, 53), 0x03E0);                /* (50,50) + (2,3) */
        CHECK_EQ(PX(55, 53), 0x03E0);
        CHECK_EQ(PX(52, 54), 0x7FFF);                /* linha v=1: transparente, fundo intacto */
        CHECK_EQ(PX(55, 54), 0x7FFF);
        CHECK_EQ(PX(50, 50), 0);                     /* sem deslocamento, nada */
    }
}

static void test_semitrans(void)
{
    uint16_t back = (uint16_t)(10 | (10 << 5) | (10 << 10));
    uint32_t r[2] = { 0x6A202020u, XY(50, 50) };     /* 1x1 semitransparente, frente 32>>3 = 4 */
    int mode;
    int expect[4] = { (10 + 4) >> 1, 14, 6, 11 };

    for (mode = 0; mode < 4; mode++) {
        int c;
        fresh();
        PX(50, 50) = back;
        cmd1(0xE1000000u | ((uint32_t)mode << 5));
        gp0(r, 2);
        c = PX(50, 50) & 31;
        if (c != expect[mode]) { printf("  modo %d: obtido %d, esperado %d\n", mode, c, expect[mode]); fails++; }
        CHECK_EQ((PX(50, 50) >> 5) & 31, expect[mode]);
        CHECK_EQ((PX(50, 50) >> 10) & 31, expect[mode]);
    }
    /* sem a flag de semitransparencia, substitui */
    fresh(); PX(50, 50) = back;
    { uint32_t o[2] = { 0x68202020u, XY(50, 50) }; gp0(o, 2); }              /* 0x68 = 1x1 opaco */
    CHECK_EQ(PX(50, 50) & 31, 4);
}

static void test_clip_offset_mask(void)
{
    uint32_t big[4] = { 0x20FFFFFFu, XY(0, 0), XY(60, 0), XY(0, 60) };

    fresh();
    cmd1(0xE3000000u | (10u << 10) | 10u);           /* topo-esquerdo (10,10) */
    cmd1(0xE4000000u | (20u << 10) | 20u);           /* base-direita (20,20) */
    gp0(big, 4);
    CHECK_EQ(PX(9, 9), 0); CHECK_EQ(PX(10, 10), 0x7FFF); CHECK_EQ(PX(20, 20), 0x7FFF);
    CHECK_EQ(PX(21, 21), 0); CHECK_EQ(PX(10, 21), 0);
    CHECK_EQ(count_nonzero(0, 0, 100, 100), 11 * 11);

    fresh();
    cmd1(0xE5000000u | (7u << 11) | 5u);             /* deslocamento (5,7) */
    { uint32_t r[2] = { 0x68FFFFFFu, XY(0, 0) }; gp0(r, 2); }
    CHECK_EQ(PX(5, 7), 0x7FFF); CHECK_EQ(PX(0, 0), 0);
    cmd1(0xE5000000u | (0x7FFu << 11) | 0x7FFu);     /* deslocamento negativo (-1,-1) */
    { uint32_t r[2] = { 0x68FFFFFFu, XY(10, 10) }; gp0(r, 2); }
    CHECK_EQ(PX(9, 9), 0x7FFF);

    fresh();                                         /* mascara: marcar e checar */
    cmd1(0xE6000001u);                               /* set_mask */
    { uint32_t r[2] = { 0x68FF0000u, XY(3, 3) }; gp0(r, 2); }
    CHECK_EQ(PX(3, 3) >> 15, 1);
    cmd1(0xE6000002u);                               /* check_mask: nao sobrescreve pixels marcados */
    { uint32_t r[2] = { 0x680000FFu, XY(3, 3) }; gp0(r, 2); }
    CHECK_EQ(PX(3, 3) & 0x7FFF, 31 << 10);          /* continua azul: o 2o desenho (vermelho) foi bloqueado */
    CHECK_EQ(PX(3, 3) >> 15, 1);
}

static void test_cpu_to_vram(void)
{
    /* cabecalho + 3 palavras = 6 pixels de uma imagem 3x2 em (7,9) */
    uint32_t p[6] = { 0xA0000000u, XY(7, 9), (2u << 16) | 3, 0x00020001u, 0x00040003u, 0x00060005u };
    fresh();
    gp0(p, 6);
    CHECK_EQ(PX(7, 9), 1); CHECK_EQ(PX(8, 9), 2); CHECK_EQ(PX(9, 9), 3);
    CHECK_EQ(PX(7, 10), 4); CHECK_EQ(PX(8, 10), 5); CHECK_EQ(PX(9, 10), 6);
    CHECK_EQ(PX(10, 9), 0);
    /* pacote curto: so grava o que veio */
    fresh();
    gp0(p, 4);
    CHECK_EQ(PX(7, 9), 1); CHECK_EQ(PX(8, 9), 2); CHECK_EQ(PX(9, 9), 0);
}

static void test_lines(void)
{
    uint32_t l[3] = { 0x40FFFFFFu, XY(0, 0), XY(9, 0) };
    uint32_t d[3] = { 0x40FFFFFFu, XY(0, 5), XY(9, 14) };

    fresh();
    gp0(l, 3);
    CHECK_EQ(count_nonzero(0, 0, 20, 20), 10);
    CHECK_EQ(PX(0, 0), 0x7FFF); CHECK_EQ(PX(9, 0), 0x7FFF);
    gp0(d, 3);
    CHECK_EQ(PX(0, 5), 0x7FFF); CHECK_EQ(PX(9, 14), 0x7FFF); CHECK_EQ(PX(4, 9), 0x7FFF);

    /* linha em polilinha com terminador */
    fresh();
    { uint32_t p[6] = { 0x48FFFFFFu, XY(0, 0), XY(4, 0), XY(4, 4), 0x55555555u, 0 };
      gp0(p, 6);
      CHECK_EQ(count_nonzero(0, 0, 20, 20), 5 + 4); }
}

static void test_display(void)
{
    uint32_t out[16 * 4];
    int w, h;

    fresh();
    G->disp_x = 100; G->disp_y = 50; G->disp_w = 4; G->disp_h = 2;
    PX(100, 50) = 0x001F;                            /* vermelho */
    PX(101, 50) = 0x03E0;                            /* verde */
    PX(102, 50) = 0x7C00;                            /* azul */
    PX(103, 50) = 0x7FFF;
    gpu_display_rgba(G, out, 16, 4, &w, &h);
    CHECK_EQ(w, 4); CHECK_EQ(h, 2);
    CHECK_EQ(out[0], 0xFF0000FFu);                   /* RGBA em memoria: R no byte baixo */
    CHECK_EQ(out[1], 0xFF00FF00u);
    CHECK_EQ(out[2], 0xFFFF0000u);
    CHECK_EQ(out[3], 0xFFFFFFFFu);

    /* modo 24 bits: pixels de 3 bytes (R,G,B) em sequencia */
    fresh();
    G->disp_x = 0; G->disp_y = 0; G->disp_w = 2; G->disp_h = 1; G->disp_rgb24 = 1;
    PX(0, 0) = 0x2211;                               /* bytes 0x11, 0x22 */
    PX(1, 0) = 0x4433;                               /* 0x33, 0x44 */
    PX(2, 0) = 0x6655;                               /* 0x55, 0x66 */
    gpu_display_rgba(G, out, 16, 4, &w, &h);
    CHECK_EQ(out[0], 0xFF332211u);                   /* pixel 0 = R 11, G 22, B 33 */
    CHECK_EQ(out[1], 0xFF665544u);                   /* pixel 1 = R 44, G 55, B 66 */

    G->disp_enabled = 0;
    gpu_display_rgba(G, out, 16, 4, &w, &h);
    CHECK_EQ(out[0], 0xFF000000u);
}

int main(void)
{
    G = (Gpu *)malloc(sizeof(Gpu));
    if (!G) return 2;
    test_fill_and_vram();
    test_flat();
    test_gouraud();
    test_textured();
    test_textured_more();
    test_semitrans();
    test_clip_offset_mask();
    test_cpu_to_vram();
    test_lines();
    test_display();
    printf(fails ? "gpu: HOUVE %d FALHAS\n" : "gpu: todos os testes passaram\n", fails);
    free(G);
    return fails ? 1 : 0;
}
