/* Testes da camada libgpu (ResetGraph, PutDrawEnv, listas ordenadas, TIM...).
 * Precisa dos cabecalhos da Sony (-I) e de um executavel de 32 bits com base baixa. */
#include <libgpu.h>
#include <libetc.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/gpu/gpu.h"
#include "../src/gpu/gfx_platform.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FALHA linha %d: %s\n", __LINE__, #c); fails++; } } while (0)
#define CHECK_EQ(a, b) do { long long _a = (long long)(a), _b = (long long)(b); \
    if (_a != _b) { printf("FALHA linha %d: %s = 0x%llX, esperado 0x%llX\n", __LINE__, #a, _a, _b); fails++; } } while (0)
#define PX(x, y) (dw_gpu.vram[(y)][(x)])

/* memoria estatica: fica nos primeiros 16 MB (base baixa) */
static u_long ot[8];
static POLY_F4 red, green;
static SPRT spr;
static DR_MODE mode_pkt;
static DR_LOAD loadpkt;
static u_long tim_data[64];
static int hook_calls;
static void hook(void) { hook_calls++; }

static void mkquad(POLY_F4 *p, int x, int y, int s, int r, int g, int b)
{
    SetPolyF4(p);
    p->r0 = (u_char)r; p->g0 = (u_char)g; p->b0 = (u_char)b;
    p->x0 = (short)x;       p->y0 = (short)y;
    p->x1 = (short)(x + s); p->y1 = (short)y;
    p->x2 = (short)x;       p->y2 = (short)(y + s);
    p->x3 = (short)(x + s); p->y3 = (short)(y + s);
}

static void test_env_and_ot(void)
{
    DISPENV disp;
    DRAWENV draw;

    CHECK_EQ(ResetGraph(0), 0);
    CHECK_EQ(dw_gpu.disp_enabled, 0);
    SetDefDispEnv(&disp, 0, 240, 320, 240);
    CHECK_EQ(disp.disp.x, 0); CHECK_EQ(disp.disp.y, 240); CHECK_EQ(disp.disp.w, 320); CHECK_EQ(disp.disp.h, 240);
    PutDispEnv(&disp);
    SetDispMask(1);
    CHECK_EQ(dw_gpu.disp_x, 0); CHECK_EQ(dw_gpu.disp_y, 240);
    CHECK_EQ(dw_gpu.disp_w, 320); CHECK_EQ(dw_gpu.disp_enabled, 1);

    SetDefDrawEnv(&draw, 0, 0, 320, 240);
    draw.ofs[0] = 160; draw.ofs[1] = 120;            /* origem no centro */
    draw.isbg = 1; draw.r0 = 0; draw.g0 = 0; draw.b0 = 255;
    PutDrawEnv(&draw);
    CHECK_EQ(dw_gpu.clip_x1, 0); CHECK_EQ(dw_gpu.clip_x2, 319); CHECK_EQ(dw_gpu.clip_y2, 239);
    CHECK_EQ(dw_gpu.ofs_x, 160); CHECK_EQ(dw_gpu.ofs_y, 120);
    CHECK_EQ(PX(0, 0), 31 << 10);                    /* fundo azul pelo isbg */
    CHECK_EQ(PX(319, 239), 31 << 10);

    /* ordem: ot[0] desenha primeiro; o que entra em ot[2] fica por cima de ot[1] */
    ClearOTag(ot, 4);
    mkquad(&green, -10, -10, 20, 0, 255, 0);
    mkquad(&red, 0, 0, 20, 255, 0, 0);
    addPrim(&ot[2], &red);
    addPrim(&ot[1], &green);
    DrawOTag(ot);
    DrawSync(0);
    CHECK_EQ(PX(160 - 10, 120 - 10), 0x03E0);        /* so verde */
    CHECK_EQ(PX(160 + 5, 120 + 5), 0x001F);          /* sobreposicao: vermelho por cima */
    CHECK_EQ(PX(160 + 15, 120 + 15), 0x001F);        /* so vermelho */
    CHECK_EQ(PX(160 - 11, 120 - 11), 31 << 10);      /* fora: fundo */

    /* trocar as camadas troca quem fica por cima */
    ClearOTag(ot, 4);
    addPrim(&ot[1], &red);
    addPrim(&ot[2], &green);
    DrawOTag(ot);
    CHECK_EQ(PX(160 + 5, 120 + 5), 0x03E0);

    /* a funcao AddPrim faz o mesmo que a macro */
    ClearOTag(ot, 4);
    AddPrim(&ot[1], &red);
    AddPrim(&ot[2], &green);
    DrawOTag(ot);
    CHECK_EQ(PX(160 + 5, 120 + 5), 0x03E0);

    /* ClearOTagR: ordem inversa (o ultimo indice desenha primeiro) */
    ClearOTagR(ot, 4);
    AddPrim(&ot[1], &red);
    AddPrim(&ot[2], &green);
    DrawOTag(&ot[3]);
    CHECK_EQ(PX(160 + 5, 120 + 5), 0x001F);          /* ot[2] (verde) desenhou antes; vermelho por cima */
}

static void test_semitrans_and_modes(void)
{
    POLY_F4 q;
    ResetGraph(0);
    memset(dw_gpu.vram, 0, sizeof dw_gpu.vram);   /* ResetGraph preserva a VRAM */
    PX(5, 5) = (uint16_t)(10 | (10 << 5) | (10 << 10));
    SetPolyF4(&q);
    q.r0 = q.g0 = q.b0 = 32;
    q.x0 = 5; q.y0 = 5; q.x1 = 6; q.y1 = 5; q.x2 = 5; q.y2 = 6; q.x3 = 6; q.y3 = 6;
    SetSemiTrans(&q, 1);
    CHECK_EQ(getcode(&q), 0x2A);
    SetDrawLoad(&loadpkt, &(RECT){ 0, 0, 1, 1 });
    CHECK_EQ(getlen(&loadpkt), 4);
    SetSemiTrans(&q, 0);
    CHECK_EQ(getcode(&q), 0x28);
    CHECK_EQ(GetTPage(1, 2, 64, 256), 0xD1);
    CHECK_EQ(GetTPage(0, 0, 320, 0), 5);
    CHECK_EQ(GetClut(32, 500), (500 << 6) | 2);
    CHECK_EQ(getlen(&red) , 5);

    /* tamanho (palavras depois da tag) e codigo de cada tipo de primitiva */
    {
        LINE_F2 lf2; LINE_F3 lf3; LINE_F4 lf4; POLY_FT3 ft3; POLY_FT4 ft4; POLY_G4 g4; POLY_GT4 gt4;
        SetLineF2(&lf2);   CHECK_EQ(getlen(&lf2), 3);  CHECK_EQ(getcode(&lf2), 0x40);
        SetLineF3(&lf3);   CHECK_EQ(getlen(&lf3), 5);  CHECK_EQ(getcode(&lf3), 0x48);
        SetLineF4(&lf4);   CHECK_EQ(getlen(&lf4), 6);  CHECK_EQ(getcode(&lf4), 0x4C);
        SetPolyFT3(&ft3);  CHECK_EQ(getlen(&ft3), 7);  CHECK_EQ(getcode(&ft3), 0x24);
        SetPolyFT4(&ft4);  CHECK_EQ(getlen(&ft4), 9);  CHECK_EQ(getcode(&ft4), 0x2C);
        SetPolyG4(&g4);    CHECK_EQ(getlen(&g4), 8);   CHECK_EQ(getcode(&g4), 0x38);
        SetPolyGT4(&gt4);  CHECK_EQ(getlen(&gt4), 12); CHECK_EQ(getcode(&gt4), 0x3C);
        /* o tamanho tem de bater com a estrutura: tag + len palavras */
        CHECK_EQ(sizeof(POLY_GT4), 4 * (1 + 12));
        CHECK_EQ(sizeof(POLY_G4), 4 * (1 + 8));
        CHECK_EQ(sizeof(POLY_FT4), 4 * (1 + 9));
        CHECK_EQ(sizeof(POLY_FT3), 4 * (1 + 7));
        CHECK_EQ(sizeof(POLY_F4), 4 * (1 + 5));
        CHECK_EQ(sizeof(LINE_F3), 4 * (1 + 5));
        CHECK_EQ(sizeof(LINE_F2), 4 * (1 + 3));
        {   /* toda primitiva: tamanho da estrutura = tag + len palavras, e o codigo certo */
            union { LINE_G2 lg2; LINE_G3 lg3; LINE_G4 lg4; POLY_F3 f3; POLY_G3 g3; POLY_GT3 gt3; SPRT s; SPRT_16 s16;
                    SPRT_8 s8; TILE t; TILE_1 t1; TILE_8 t8; TILE_16 t16; } u;
#define PRIM_OK(fn, member, type, len, cd) \
            do { fn(&u.member); CHECK_EQ(getlen(&u.member), len); CHECK_EQ(getcode(&u.member), cd); \
                 CHECK_EQ(sizeof(type), 4 * (1 + (len))); } while (0)
            PRIM_OK(SetLineG2, lg2, LINE_G2, 4, 0x50);  PRIM_OK(SetLineG3, lg3, LINE_G3, 7, 0x58);
            PRIM_OK(SetLineG4, lg4, LINE_G4, 9, 0x5C);  PRIM_OK(SetPolyF3, f3, POLY_F3, 4, 0x20);
            PRIM_OK(SetPolyG3, g3, POLY_G3, 6, 0x30);   PRIM_OK(SetPolyGT3, gt3, POLY_GT3, 9, 0x34);
            PRIM_OK(SetSprt, s, SPRT, 4, 0x64);         PRIM_OK(SetSprt16, s16, SPRT_16, 3, 0x7C);
            PRIM_OK(SetSprt8, s8, SPRT_8, 3, 0x74);     PRIM_OK(SetTile, t, TILE, 3, 0x60);
            PRIM_OK(SetTile1, t1, TILE_1, 2, 0x68);     PRIM_OK(SetTile8, t8, TILE_8, 2, 0x70);
            PRIM_OK(SetTile16, t16, TILE_16, 2, 0x78);
        }
    }
}

static void test_images_and_tim(void)
{
    RECT r = { 100, 100, 4, 2 };
    uint16_t src[8] = { 1, 2, 3, 4, 5, 6, 7, 8 }, dst[8];
    RECT mv = { 100, 100, 4, 2 };
    u_long *p;
    TIM_IMAGE tim;
    uint16_t clut16[16];
    int i;

    ResetGraph(0);
    memset(dw_gpu.vram, 0, sizeof dw_gpu.vram);   /* ResetGraph preserva a VRAM */
    LoadImage(&r, (u_long *)(void *)src);
    CHECK_EQ(PX(100, 100), 1); CHECK_EQ(PX(103, 101), 8);
    StoreImage(&r, (u_long *)(void *)dst);
    CHECK(memcmp(src, dst, sizeof(src)) == 0);
    MoveImage(&mv, 200, 300);
    CHECK_EQ(PX(200, 300), 1); CHECK_EQ(PX(203, 301), 8);
    ClearImage(&(RECT){ 0, 0, 32, 4 }, 255, 0, 0);
    CHECK_EQ(PX(0, 0), 0x001F); CHECK_EQ(PX(31, 3), 0x001F); CHECK_EQ(PX(32, 0), 0);

    /* TIM 4 bits com CLUT: CLUT 16x1 em (0,500), imagem 16 texels (4 pixels de 16 bits) x 2 */
    for (i = 0; i < 16; i++) clut16[i] = (uint16_t)(i == 1 ? 0x03E0 : 0);
    p = tim_data;
    *p++ = 0x10; *p++ = 0x08;                        /* id, flag: 4 bits + CLUT */
    *p++ = 44; *p++ = (500u << 16) | 0u; *p++ = (1u << 16) | 16u;
    memcpy(p, clut16, 32); p += 8;
    *p++ = 28; *p++ = (0u << 16) | 0u; *p++ = (2u << 16) | 4u;
    *p++ = 0x11111111u; *p++ = 0x11111111u;          /* 2 linhas de 4 halfwords = 16 texels indice 1 */
    *p++ = 0x00000000u; *p++ = 0x00000000u;
    CHECK_EQ(OpenTIM(tim_data), 0);
    CHECK(ReadTIM(&tim) == &tim);
    CHECK_EQ(tim.mode, 0x08);
    CHECK(tim.crect != NULL);
    CHECK_EQ(tim.crect->x, 0); CHECK_EQ(tim.crect->y, 500); CHECK_EQ(tim.crect->w, 16); CHECK_EQ(tim.crect->h, 1);
    CHECK_EQ(tim.prect->w, 4); CHECK_EQ(tim.prect->h, 2);
    CHECK(tim.caddr == tim_data + 5 && tim.paddr == tim_data + 5 + 8 + 3);
    LoadImage(tim.crect, tim.caddr);
    LoadImage(tim.prect, tim.paddr);
    CHECK_EQ(PX(1, 500), 0x03E0);
    CHECK_EQ(PX(0, 0), 0x1111);                      /* os pixels do TIM */
    CHECK_EQ(OpenTIM(&tim_data[1]), -1);             /* nao e TIM */

    /* sprite texturizado usando o TIM */
    ResetGraph(0);
    memset(dw_gpu.vram, 0, sizeof dw_gpu.vram);   /* ResetGraph preserva a VRAM */
    LoadImage(tim.crect, tim.caddr);
    LoadImage(tim.prect, tim.paddr);
    { DRAWENV d; SetDefDrawEnv(&d, 0, 0, 320, 240); d.ofs[0] = 0; d.ofs[1] = 0; PutDrawEnv(&d); }
    memset(&spr, 0, sizeof(spr));
    setlen(&spr, 4); setcode(&spr, 0x64);            /* SPRT modulado */
    spr.r0 = spr.g0 = spr.b0 = 128;
    spr.x0 = 50; spr.y0 = 60; spr.u0 = 0; spr.v0 = 0;
    spr.clut = GetClut(0, 500);
    spr.w = 8; spr.h = 1;
    mode_pkt.tag = 0; setlen(&mode_pkt, 1); mode_pkt.code[0] = 0xE1000000u;   /* pagina 0, 4 bits */
    ClearOTag(ot, 4);
    AddPrim(&ot[1], &spr);
    AddPrim(&ot[1], &mode_pkt);
    DrawOTag(ot);
    CHECK_EQ(PX(50, 60), 0x03E0);
    CHECK_EQ(PX(57, 60), 0x03E0);
    CHECK_EQ(PX(58, 60), 0);
}

static void test_load_packet(void)
{
    RECT r = { 300, 400, 2, 1 };
    ResetGraph(0);
    memset(dw_gpu.vram, 0, sizeof dw_gpu.vram);   /* ResetGraph preserva a VRAM */
    memset(&loadpkt, 0, sizeof(loadpkt));
    SetDrawLoad(&loadpkt, &r);
    loadpkt.p[0] = 0x00220011u;                      /* 2 pixels */
    ClearOTag(ot, 2);
    AddPrim(&ot[0], &loadpkt);
    DrawOTag(ot);
    CHECK_EQ(PX(300, 400), 0x11); CHECK_EQ(PX(301, 400), 0x22);
}

static void test_vsync(void)
{
    int f;
    ResetGraph(0);
    memset(dw_gpu.vram, 0, sizeof dw_gpu.vram);   /* ResetGraph preserva a VRAM */
    dw_vsync_hook = hook;
    CHECK_EQ(VSync(-1), 0);                          /* ResetGraph zera o contador */
    f = VSync(-1);
    VSync(0);
    CHECK_EQ(VSync(-1), f + 1);
    VSync(3);
    CHECK_EQ(VSync(-1), f + 4);
    CHECK_EQ(hook_calls, 4);
    dw_vsync_hook = NULL;
}

#ifdef __linux__
extern int expect_abort(void (*fn)(void));
extern void *alloc_high(unsigned n);
static void bad_addprim(void)
{
    POLY_F4 *far_prim = (POLY_F4 *)alloc_high(sizeof(POLY_F4));   /* acima de 16 MB */
    if (!far_prim) exit(3);
    ClearOTag(ot, 2);
    addPrim(&ot[0], far_prim);                                    /* deve abortar */
}
static void ok_addprim(void)
{
    POLY_F4 *near_prim = (POLY_F4 *)malloc(sizeof(POLY_F4));      /* heap baixo: valido */
    ClearOTag(ot, 2);
    addPrim(&ot[0], near_prim);
    exit(0);
}
static void test_address_check(void)
{
    CHECK(expect_abort(bad_addprim));
    CHECK(!expect_abort(ok_addprim));                             /* e nao aborta quando cabe */
}
#endif

int main(void)
{
    CHECK(sizeof(u_long) == 4);
    CHECK((uintptr_t)ot < 0x1000000u && (uintptr_t)&red < 0x1000000u);
    test_env_and_ot();
    test_semitrans_and_modes();
    test_images_and_tim();
    test_load_packet();
    test_vsync();
#ifdef __linux__
    test_address_check();
#endif
    printf(fails ? "libgpu: HOUVE %d FALHAS\n" : "libgpu: todos os testes passaram\n", fails);
    return fails ? 1 : 0;
}
