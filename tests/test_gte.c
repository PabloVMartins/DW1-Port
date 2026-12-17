/* Testes do GTE em software, com valores calculados a mao.
   Sai com 0 se tudo passar. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/gte/gte_macros.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FALHA linha %d: %s\n", __LINE__, #c); fails++; } } while (0)
#define CHECK_EQ(a, b) do { long long _a = (long long)(a), _b = (long long)(b); \
    if (_a != _b) { printf("FALHA linha %d: %s = %lld, esperado %lld\n", __LINE__, #a, _a, _b); fails++; } } while (0)

#define CMD_RTPS  0x0180001u
#define CMD_NCLIP 0x1400006u
#define CMD_OP    0x178000Cu /* sf=1, lm=0 */
#define CMD_AVSZ3 0x158002Du
#define CMD_AVSZ4 0x168002Eu
#define CMD_NCS   0x0C8041Eu /* sf=1, lm=1 */
#define CMD_NCCS  0x108041Bu
#define CMD_SQR0  0x0A00428u /* sf=0 */

static void identity(int base)
{
    dw_gte_ctc2(base + 0, 0x1000);              /* m11 = 1.0, m12 = 0 */
    dw_gte_ctc2(base + 1, 0);
    dw_gte_ctc2(base + 2, 0x1000);              /* m22 = 1.0, m23 = 0 */
    dw_gte_ctc2(base + 3, 0);
    dw_gte_ctc2(base + 4, 0x1000);              /* m33 */
}

static void set_v0(int x, int y, int z)
{
    dw_gte_mtc2(0, ((uint32_t)(y & 0xFFFF) << 16) | (uint32_t)(x & 0xFFFF));
    dw_gte_mtc2(1, (uint32_t)(z & 0xFFFF));
}

static int sx_of(uint32_t p) { return (int16_t)(p & 0xFFFF); }
static int sy_of(uint32_t p) { return (int16_t)(p >> 16); }
static uint32_t flag(void) { return dw_gte_cfc2(31); }

static void test_registers(void)
{
    dw_gte_reset();
    dw_gte_mtc2(1, 0xFFFF);                      /* VZ0 e sinalizado */
    CHECK_EQ(dw_gte_mfc2(1), 0xFFFFFFFFu);
    dw_gte_mtc2(7, 0x12345);                     /* OTZ e 16 bits sem sinal */
    CHECK_EQ(dw_gte_mfc2(7), 0x2345);

    dw_gte_mtc2(28, 0x7FFF);                     /* IRGB -> IR1..3 */
    CHECK_EQ(dw_gte_mfc2(9), 0x1F * 0x80);
    CHECK_EQ(dw_gte_mfc2(10), 0x1F * 0x80);
    CHECK_EQ(dw_gte_mfc2(11), 0x1F * 0x80);
    CHECK_EQ(dw_gte_mfc2(29), 0x7FFF);           /* ORGB devolve de volta */

    dw_gte_mtc2(15, 0x00020001);                 /* SXYP: empurra na fila */
    dw_gte_mtc2(15, 0x00040003);
    dw_gte_mtc2(15, 0x00060005);
    CHECK_EQ(dw_gte_mfc2(12), 0x00020001);
    CHECK_EQ(dw_gte_mfc2(13), 0x00040003);
    CHECK_EQ(dw_gte_mfc2(14), 0x00060005);
    CHECK_EQ(dw_gte_mfc2(15), 0x00060005);

    dw_gte_mtc2(30, 1);          CHECK_EQ(dw_gte_mfc2(31), 31);
    dw_gte_mtc2(30, 0);          CHECK_EQ(dw_gte_mfc2(31), 32);
    dw_gte_mtc2(30, 0xFFFFFFFF); CHECK_EQ(dw_gte_mfc2(31), 32);
    dw_gte_mtc2(30, 0x00010000); CHECK_EQ(dw_gte_mfc2(31), 15);
    dw_gte_mtc2(30, 0xFFFF0000); CHECK_EQ(dw_gte_mfc2(31), 16);

    dw_gte_ctc2(26, 0xFFFF);                     /* H le com extensao de sinal (bug do hardware) */
    CHECK_EQ(dw_gte_cfc2(26), 0xFFFFFFFFu);
    dw_gte_ctc2(31, 0xFFFFFFFF);                 /* FLAG: so os bits 12..30 sao gravaveis */
    CHECK_EQ(dw_gte_cfc2(31), 0xFFFFF000u);
}

static void test_divide(void)
{
    uint32_t h, z;
    unsigned worst = 0;
    long checked = 0;

    dw_gte_reset();
    /* contra a divisao exata: h * 65536 / sz3, limitada a 0x1FFFF */
    for (z = 1; z <= 0xFFFF; z += (z < 64 ? 1 : 97)) {
        uint32_t hs[4] = { 1, z / 2 + 1, z, z * 2 - 1 > 0xFFFF ? 0xFFFF : z * 2 - 1 };
        int k;
        for (k = 0; k < 4; k++) {
            uint64_t exact;
            uint32_t got, err;
            h = hs[k];
            if (h >= z * 2) continue;
            exact = ((uint64_t)h << 16) / z;
            if (exact > 0x1FFFF) exact = 0x1FFFF;
            got = dw_gte_divide(h, z);
            err = got > exact ? got - (uint32_t)exact : (uint32_t)exact - got;
            if (err > worst) worst = err;
            checked++;
        }
    }
    printf("  divisao: %ld casos, maior erro vs exato = %u\n", checked, worst);
    CHECK(worst <= 2);
    CHECK_EQ(dw_gte_divide(1000, 300), 0x1FFFF);          /* h >= 2*sz3: estouro */
    CHECK((flag() & (1u << 17)) != 0);
    CHECK_EQ(dw_gte_divide(1, 1), 0x10000);               /* 1/1 em 16.16 */
}

static void test_rtps(void)
{
    uint32_t sxy;
    dw_gte_reset();
    identity(0);
    dw_gte_ctc2(26, 200);                         /* H */
    dw_gte_ctc2(28, 0x800000);                    /* DQB */
    set_v0(100, 200, 300);
    dw_gte_cop2(CMD_RTPS);
    CHECK_EQ(dw_gte_mfc2(25), 100);               /* MAC1 */
    CHECK_EQ(dw_gte_mfc2(26), 200);
    CHECK_EQ(dw_gte_mfc2(27), 300);
    CHECK_EQ(dw_gte_mfc2(19), 300);               /* SZ3 */
    sxy = dw_gte_mfc2(14);
    CHECK_EQ(sx_of(sxy), 66);                     /* 100 * 200/300 */
    CHECK_EQ(sy_of(sxy), 133);                    /* 200 * 200/300 */
    CHECK_EQ(dw_gte_mfc2(8), 0x800);              /* IR0 = DQB >> 12 */
    CHECK_EQ(flag(), 0);

    /* deslocamento da tela (OFX em 16.16) */
    dw_gte_ctc2(24, 160u << 16);
    dw_gte_cop2(CMD_RTPS);
    CHECK_EQ(sx_of(dw_gte_mfc2(14)), 226);

    /* saturacao de IR1 por translacao enorme */
    dw_gte_reset();
    identity(0);
    dw_gte_ctc2(26, 200);
    dw_gte_ctc2(5, 0x100000);                     /* TRX */
    set_v0(100, 0, 300);
    dw_gte_cop2(CMD_RTPS);
    CHECK_EQ(dw_gte_mfc2(9), 0x7FFF);
    CHECK((flag() & (1u << 24)) != 0);            /* IR1 saturou */
    CHECK((flag() & 0x80000000u) != 0);           /* bit de erro */
}

static void test_rtpt_and_clip(void)
{
    dw_gte_reset();
    identity(0);
    dw_gte_ctc2(26, 100);
    dw_gte_mtc2(0, 0);          dw_gte_mtc2(1, 100);                      /* V0 = (0,0,100)  */
    dw_gte_mtc2(2, 100);        dw_gte_mtc2(3, 100);                      /* V1 = (100,0,100) */
    dw_gte_mtc2(4, 100u << 16); dw_gte_mtc2(5, 100);                      /* V2 = (0,100,100) */
    dw_gte_cop2(0x0280030u);                                              /* RTPT */
    /* H = SZ = 100 -> escala 1.0 */
    CHECK_EQ(sx_of(dw_gte_mfc2(12)), 0);    CHECK_EQ(sy_of(dw_gte_mfc2(12)), 0);
    CHECK_EQ(sx_of(dw_gte_mfc2(13)), 100);  CHECK_EQ(sy_of(dw_gte_mfc2(13)), 0);
    CHECK_EQ(sx_of(dw_gte_mfc2(14)), 0);    CHECK_EQ(sy_of(dw_gte_mfc2(14)), 100);
    dw_gte_cop2(CMD_NCLIP);
    CHECK_EQ((int32_t)dw_gte_mfc2(24), 100 * 100);                        /* sentido horario */
    /* inverter dois vertices inverte o sinal */
    dw_gte_reset();
    dw_gte_mtc2(15, 0); dw_gte_mtc2(15, 0x0000000A);                      /* (10,0) */
    dw_gte_mtc2(15, 0x000A0000);                                          /* (0,10) */
    dw_gte_cop2(CMD_NCLIP);                                               /* SXY0=(0,0) SXY1=(10,0) SXY2=(0,10) */
    CHECK_EQ((int32_t)dw_gte_mfc2(24), 100);
    dw_gte_mtc2(15, 0x0000000A);                                          /* agora (10,0),(0,10),(10,0) */
    dw_gte_cop2(CMD_NCLIP);
    CHECK_EQ((int32_t)dw_gte_mfc2(24), 0);                                /* degenerado */
}

static void test_ops(void)
{
    dw_gte_reset();
    identity(0);
    dw_gte_mtc2(9, 1); dw_gte_mtc2(10, 2); dw_gte_mtc2(11, 3);            /* IR = (1,2,3) */
    dw_gte_cop2(CMD_OP);                                                  /* cross com diag(1,1,1) */
    CHECK_EQ((int32_t)dw_gte_mfc2(25), 1);
    CHECK_EQ((int32_t)dw_gte_mfc2(26), -2);
    CHECK_EQ((int32_t)dw_gte_mfc2(27), 1);

    /* AVSZ3 / AVSZ4 */
    dw_gte_reset();
    dw_gte_mtc2(17, 100); dw_gte_mtc2(18, 200); dw_gte_mtc2(19, 300);     /* SZ1..3 */
    dw_gte_ctc2(29, 341);                                                 /* ZSF3 */
    dw_gte_cop2(CMD_AVSZ3);
    CHECK_EQ(dw_gte_mfc2(7), (341 * 600) >> 12);                          /* 49 */
    dw_gte_mtc2(16, 100); dw_gte_mtc2(17, 200); dw_gte_mtc2(18, 300); dw_gte_mtc2(19, 400);
    dw_gte_ctc2(30, 0x100);                                               /* ZSF4 */
    dw_gte_cop2(CMD_AVSZ4);
    CHECK_EQ(dw_gte_mfc2(7), (0x100 * 1000) >> 12);                       /* 62 */

    /* SQR sem deslocamento */
    dw_gte_reset();
    dw_gte_mtc2(9, 3); dw_gte_mtc2(10, (uint32_t)-4); dw_gte_mtc2(11, 5);
    dw_gte_cop2(CMD_SQR0);
    CHECK_EQ((int32_t)dw_gte_mfc2(25), 9);
    CHECK_EQ((int32_t)dw_gte_mfc2(26), 16);
    CHECK_EQ((int32_t)dw_gte_mfc2(27), 25);

    /* MVMVA com IR como vetor, lm=0 e lm=1 */
    dw_gte_reset();
    identity(0);
    dw_gte_mtc2(9, 5); dw_gte_mtc2(10, (uint32_t)-6); dw_gte_mtc2(11, 7);
    /* monta o comando explicitamente: sf=1, mx=0 (RT), v=3 (IR), cv=3 (nenhum), lm=0 */
    dw_gte_cop2(0x0400012u | (1u << 19) | (0u << 17) | (3u << 15) | (3u << 13));
    CHECK_EQ((int32_t)dw_gte_mfc2(9), 5);
    CHECK_EQ((int32_t)dw_gte_mfc2(10), -6);
    CHECK_EQ(flag(), 0);
    dw_gte_cop2(0x0400012u | (1u << 19) | (3u << 15) | (3u << 13) | (1u << 10));   /* lm=1 */
    CHECK_EQ((int32_t)dw_gte_mfc2(10), 0);                                /* negativo vira 0 */
    CHECK((flag() & (1u << 23)) != 0);                                    /* e levanta a flag de IR2 */
}

static void test_colors(void)
{
    dw_gte_reset();
    identity(8);   /* matriz de luz L */
    identity(16);  /* matriz de cor LC */
    dw_gte_mtc2(6, 0x20808080u);                  /* RGBC: cor (128,128,128), codigo 0x20 */
    set_v0(0x1000, 0x800, 0);
    dw_gte_cop2(CMD_NCS);
    /* MAC = (4096,2048,0); cor = MAC>>4 = (256->255, 128, 0) */
    CHECK_EQ(dw_gte_mfc2(22), 0x200080FF);
    CHECK((flag() & (1u << 21)) != 0);            /* R saturou */

    dw_gte_cop2(CMD_NCCS);
    /* MAC1 = (0x80*IR1)<<4 >> 12 ; com IR1=0x1000 -> 0x800 -> cor 0x80; G: IR2=0x800 -> 0x40 */
    CHECK_EQ(dw_gte_mfc2(22), 0x20004080);
}

static void test_macros(void)
{
    int16_t vec[4] = { 100, 200, 300, 0 };
    uint32_t sxy = 0, otz = 0;

    dw_gte_reset();
    identity(0);
    dw_gte_ctc2(26, 200);
    gte_ldv0(vec);                                /* macros geradas do inline_n.h */
    gte_rtps();
    gte_stsxy(&sxy);
    gte_stszotz(&otz);
    CHECK_EQ(sx_of(sxy), 66);
    CHECK_EQ(sy_of(sxy), 133);
    CHECK_EQ(otz, 300 >> 2);

    {
        int32_t lz = 0;
        gte_ldlzc(0x00010000);
        gte_stlzc(&lz);
        CHECK_EQ(lz, 15);
    }
    {
        int32_t trx = 0;
        gte_ldtr(10, 20, 30);
        CHECK_EQ(dw_gte_cfc2(5), 10);
        CHECK_EQ(dw_gte_cfc2(6), 20);
        CHECK_EQ(dw_gte_cfc2(7), 30);
        (void)trx;
    }
}

int main(void)
{
    test_registers();
    test_divide();
    test_rtps();
    test_rtpt_and_clip();
    test_ops();
    test_colors();
    test_macros();
    printf(fails ? "gte: HOUVE %d FALHAS\n" : "gte: todos os testes passaram\n", fails);
    return fails ? 1 : 0;
}
