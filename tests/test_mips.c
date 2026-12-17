/* Testes do interpretador MIPS com programas montados a mao. */
#include "../src/psx/mips.h"
#include "../src/gte/gte.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t ram[0x200000];
static int fails;
#define CHECK(c, msg) do { if (!(c)) { printf("FALHA: %s (linha %d)\n", msg, __LINE__); fails++; } } while (0)

#define R(rs, rt, rd, sh, fn) (((rs) << 21) | ((rt) << 16) | ((rd) << 11) | ((sh) << 6) | (fn))
#define I(op, rs, rt, imm) (((op) << 26) | ((rs) << 21) | ((rt) << 16) | ((imm) & 0xFFFF))
#define NOP 0
#define JR_RA R(31, 0, 0, 0, 8)

static void put(uint32_t addr, const uint32_t *w, int n) { memcpy(ram + (addr & 0x1FFFFF), w, n * 4); }

int main(void)
{
    Mips m;
    uint32_t a[4], r;
    mips_init(&m, ram);

    /* soma 1..a0 com laco e delay slot: v0 = 0; do { v0 += a0; a0--; } while (a0 != 0) */
    {
        uint32_t p[] = {
            R(0, 0, 2, 0, 0x21),            /* addu v0,zero,zero */
            R(2, 4, 2, 0, 0x21),            /* L: addu v0,v0,a0 */
            I(9, 4, 4, -1),                 /* addiu a0,a0,-1 */
            I(5, 4, 0, -3),                 /* bne a0,zero,L */
            NOP,
            JR_RA, NOP };
        put(0x80100000, p, 7);
        a[0] = 100;
        r = mips_call(&m, 0x80100000, a, 1);
        CHECK(!m.err && r == 5050, "laco de soma");
    }
    /* delay slot de branch executa mesmo quando tomado */
    {
        uint32_t p[] = {
            I(9, 0, 2, 1),                  /* addiu v0,zero,1 */
            I(4, 0, 0, 2),                  /* beq zero,zero,+2 (pula 1 instrucao apos o slot) */
            I(9, 2, 2, 10),                 /* delay: addiu v0,v0,10 */
            I(9, 2, 2, 100),                /* pulada */
            JR_RA, NOP };
        put(0x80100100, p, 6);
        r = mips_call(&m, 0x80100100, a, 0);
        CHECK(!m.err && r == 11, "delay slot de branch");
    }
    /* atraso de load: a instrucao seguinte ve o valor ANTIGO */
    {
        uint32_t p[] = {
            I(0x23, 4, 2, 0),               /* lw v0,0(a0) */
            R(2, 0, 3, 0, 0x21),            /* addu v1,v0,zero  (ve v0 antigo = 7) */
            R(2, 0, 5, 0, 0x21),            /* addu a1,v0,zero  (ve o valor carregado) */
            R(0, 3, 2, 0, 0x21),            /* v0 = v1 ... */
            JR_RA, NOP };
        put(0x80100200, p, 6);
        mips_wr32(&m, 0x80110000, 1234);
        a[0] = 0x80110000;
        m.r[2] = 7;
        /* mips_call zera registradores; usamos a pilha para injetar v0 antigo via programa */
        uint32_t q[] = { I(9, 0, 2, 7), I(0x23, 4, 2, 0), R(2, 0, 3, 0, 0x21), R(2, 0, 5, 0, 0x21),
                         R(3, 5, 6, 0, 0x21), JR_RA, R(3, 0, 2, 0, 0x21) };
        (void)p;
        put(0x80100300, q, 7);
        r = mips_call(&m, 0x80100300, a, 1);
        CHECK(!m.err && r == 7, "atraso de load (v1 deve ser o valor antigo 7)");
        CHECK(m.r[5] == 1234, "apos o atraso o valor carregado aparece");
    }
    /* mult/div/hi/lo, signed e unsigned */
    {
        uint32_t p[] = {
            R(4, 5, 0, 0, 0x18),            /* mult a0,a1 */
            R(0, 0, 2, 0, 0x12),            /* mflo v0 */
            R(0, 0, 3, 0, 0x10),            /* mfhi v1 */
            R(4, 5, 0, 0, 0x1A),            /* div a0,a1 */
            R(0, 0, 6, 0, 0x12),            /* mflo a2 */
            R(0, 0, 7, 0, 0x10),            /* mfhi a3 */
            JR_RA, NOP };
        put(0x80100400, p, 8);
        a[0] = (uint32_t)-7; a[1] = 2;
        mips_call(&m, 0x80100400, a, 2);
        CHECK(m.r[2] == (uint32_t)-14 && m.r[3] == 0xFFFFFFFFu, "mult com sinal");
        CHECK((int32_t)m.r[6] == -3 && (int32_t)m.r[7] == -1, "div com sinal (trunca para zero)");
    }
    /* lwl/lwr: leitura nao alinhada de 0x80110011 */
    {
        uint32_t p[] = {
            I(0x22, 4, 2, 3),               /* lwl v0,3(a0) */
            I(0x26, 4, 2, 0),               /* lwr v0,0(a0) */
            NOP, JR_RA, NOP };
        uint8_t *b = ram + 0x110010;
        int i;
        for (i = 0; i < 8; i++) b[i] = (uint8_t)(0x10 + i);
        put(0x80100500, p, 5);
        a[0] = 0x80110011;
        r = mips_call(&m, 0x80100500, a, 1);
        CHECK(!m.err && r == 0x14131211u, "lwl/lwr nao alinhado");
    }
    /* swl/swr */
    {
        uint32_t p[] = { I(0x2A, 4, 5, 3), I(0x2E, 4, 5, 0), JR_RA, NOP };
        uint8_t *b = ram + 0x110020;
        memset(b, 0xEE, 8);
        put(0x80100600, p, 4);
        a[0] = 0x80110021; a[1] = 0xAABBCCDD;
        mips_call(&m, 0x80100600, a, 2);
        CHECK(b[1] == 0xDD && b[2] == 0xCC && b[3] == 0xBB && b[4] == 0xAA && b[0] == 0xEE && b[5] == 0xEE,
              "swl/swr nao alinhado");
    }
    /* argumentos na pilha (5o argumento) e chamada via jal/jr */
    {
        uint32_t p[] = {
            I(0x23, 29, 2, 16),             /* lw v0,16(sp) */
            NOP,
            R(4, 2, 2, 0, 0x21),            /* addu v0,a0,v0 */
            JR_RA, NOP };
        put(0x80100700, p, 4);
        a[0] = 3; a[1] = 0; a[2] = 0; a[3] = 0;
        { uint32_t args[5] = { 3, 0, 0, 0, 39 }; r = mips_call(&m, 0x80100700, args, 5); }
        CHECK(r == 42, "5o argumento na pilha");
    }
    /* GTE: mtc2 / mfc2 e comando (SQR) */
    {
        uint32_t p[] = {
            R(4, 0, 0, 0, 0) | 0,           /* placeholder substituido abaixo */
            JR_RA, NOP };
        (void)p;
        uint32_t q[] = {
            (0x12u << 26) | (4u << 21) | (4u << 16) | (9u << 11),    /* mtc2 a0,IR1 */
            (0x12u << 26) | (4u << 21) | (5u << 16) | (10u << 11),   /* mtc2 a1,IR2 */
            (0x12u << 26) | (4u << 21) | (6u << 16) | (11u << 11),   /* mtc2 a2,IR3 */
            (0x12u << 26) | (1u << 25) | 0x0A00428u,                 /* SQR sf=0 */
            (0x12u << 26) | (0u << 21) | (2u << 16) | (25u << 11),   /* mfc2 v0,MAC1 */
            NOP, JR_RA, NOP };
        put(0x80100800, q, 8);
        dw_gte_reset();
        a[0] = 5; a[1] = 6; a[2] = 7;
        r = mips_call(&m, 0x80100800, a, 3);
        CHECK(!m.err && r == 25, "GTE: SQR(5)=25 em MAC1");
    }
    /* acesso invalido deve ser detectado */
    {
        uint32_t p[] = { I(0x23, 4, 2, 0), NOP, JR_RA, NOP };
        put(0x80100900, p, 4);
        a[0] = 0x40000000;
        mips_call(&m, 0x80100900, a, 1);
        CHECK(m.err, "acesso fora da RAM gera erro");
    }
    if (fails) { printf("mips: %d falha(s)\n", fails); return 1; }
    printf("mips: todos os testes passaram\n");
    return 0;
}
