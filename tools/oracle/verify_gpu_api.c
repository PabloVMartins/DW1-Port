/* Verificador da libgpu (funcoes de montagem de primitivas e ambientes) contra o original. */
#include "oracle.h"
#include <sys/types.h>
#include <libgpu.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

extern void SetDrawOffset(DR_OFFSET *p, u_short *ofs);
static int bad_total, tests;
static uint32_t rs = 12345;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }

#define N 2000
/* setter de 1 argumento: buffer aleatorio de 64 bytes */
static int t_set1(const char *name, void (*fn)(void *))
{
    int i, bad = 0;
    for (i = 0; i < N && !bad; i++) {
        uint8_t init[64]; int k; OrBuf b;
        for (k = 0; k < 64; k++) init[k] = (uint8_t)rnd();
        or_reset_heaps(); b = or_alloc_copy(init, 64);
        or_call(or_sym(name), 1, b.emu);
        fn(b.host);
        /* o campo de enderecos (3 bytes do tag) nao e tocado por nenhum dos dois */
        bad += or_cmp_bytes(name, b.emu, b.host, 64);
    }
    return bad;
}
#define SET1(fn) do { int b_ = t_set1(#fn, (void (*)(void *))fn); tests++; printf("  %-16s %s\n", #fn, b_ ? "DIVERGE" : "OK"); if (b_) bad_total++; } while (0)

static int t_semi(const char *name, void (*fn)(void *, int))
{
    int i, bad = 0;
    for (i = 0; i < N && !bad; i++) {
        uint8_t init[64]; int k, a = (int)(rnd() % 3); OrBuf b;
        for (k = 0; k < 64; k++) init[k] = (uint8_t)rnd();
        or_reset_heaps(); b = or_alloc_copy(init, 64);
        or_call(or_sym(name), 2, b.emu, (uint32_t)a);
        fn(b.host, a);
        bad += or_cmp_bytes(name, b.emu, b.host, 64);
    }
    return bad;
}

int main(int argc, char **argv)
{
    int i, bad;
    if (argc < 2 || or_init(argv[1])) return 2;
    or_install_std_hooks();
    printf("verify_gpu_api:\n");
    SET1(SetPolyFT3); SET1(SetPolyF4); SET1(SetPolyFT4); SET1(SetPolyG4); SET1(SetPolyGT4);
    SET1(SetLineF2); SET1(SetLineF3); SET1(SetLineF4);
    bad = t_semi("SetSemiTrans", (void (*)(void *, int))SetSemiTrans); tests++;
    printf("  %-16s %s\n", "SetSemiTrans", bad ? "DIVERGE" : "OK"); if (bad) bad_total++;
    if (or_sym_opt("SetShadeTex")) {
        bad = t_semi("SetShadeTex", (void (*)(void *, int))SetShadeTex); tests++;
        printf("  %-16s %s\n", "SetShadeTex", bad ? "DIVERGE" : "OK"); if (bad) bad_total++;
    }
    /* GetTPage / GetClut */
    for (bad = 0, i = 0; i < 20000; i++) {
        int tp = rnd() % 4, abr = rnd() % 4, x = (int)(rnd() % 2048) - 512, y = (int)(rnd() % 1024) - 256;
        if (or_call(or_sym("GetTPage"), 4, tp, abr, x, y) != (uint32_t)(u_short)GetTPage(tp, abr, x, y)) bad++;
        if (or_call(or_sym("GetClut"), 2, x, y) != (uint32_t)(u_short)GetClut(x, y)) bad++;
    }
    tests++; printf("  %-16s %s\n", "GetTPage/GetClut", bad ? "DIVERGE" : "OK"); if (bad) bad_total++;
    /* SetDrawOffset */
    for (bad = 0, i = 0; i < N; i++) {
        uint8_t init[64]; int k; OrBuf b, o; u_short ofs[2];
        for (k = 0; k < 64; k++) init[k] = (uint8_t)rnd();
        ofs[0] = (u_short)rnd(); ofs[1] = (u_short)rnd();
        or_reset_heaps(); b = or_alloc_copy(init, 64); o = or_alloc_copy(ofs, 4);
        or_call(or_sym("SetDrawOffset"), 2, b.emu, o.emu);
        SetDrawOffset((DR_OFFSET *)b.host, (u_short *)o.host);
        bad += or_cmp_bytes("SetDrawOffset", b.emu, b.host, 64);
    }
    tests++; printf("  %-16s %s\n", "SetDrawOffset", bad ? "DIVERGE" : "OK"); if (bad) bad_total++;
    /* SetDefDrawEnv / SetDefDispEnv */
    for (bad = 0, i = 0; i < N; i++) {
        uint8_t init[128]; int k, x = rnd() % 1024, y = rnd() % 512, w = rnd() % 640 + 1, h = rnd() % 512 + 1; OrBuf b;
        for (k = 0; k < 128; k++) init[k] = (uint8_t)rnd();
        or_reset_heaps(); b = or_alloc_copy(init, 128);
        or_call(or_sym("SetDefDrawEnv"), 5, b.emu, x, y, w, h);
        SetDefDrawEnv((DRAWENV *)b.host, x, y, w, h);
        bad += or_cmp_bytes("SetDefDrawEnv", b.emu, b.host, sizeof(DRAWENV));
        or_call(or_sym("SetDefDispEnv"), 5, b.emu + 0x60, x, y, w, h);
        SetDefDispEnv((DISPENV *)(b.host + 0x60), x, y, w, h);
        bad += or_cmp_bytes("SetDefDispEnv", b.emu + 0x60, b.host + 0x60, sizeof(DISPENV));
        if (bad) break;
    }
    tests++; printf("  %-16s %s\n", "SetDefDraw/DispEnv", bad ? "DIVERGE" : "OK"); if (bad) bad_total++;
    printf("\n%d/%d testes divergentes\n", bad_total, tests);
    return bad_total != 0;
}
