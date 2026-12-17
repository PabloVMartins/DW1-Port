/* dwverify: compara as reimplementacoes em C das funcoes da libgte com o CODIGO ORIGINAL
   da Sony que esta dentro do executavel do jogo, executado num interpretador MIPS.
   Uso: dwverify "caminho\do\disco.bin" [iteracoes]
   Nao altera nada; so le o disco. */
#include "../src/disc/disc.h"
#include "../src/psx/psx_mem.h"
#include "../src/psx/mips.h"
#include "../src/gte/gte.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* nossas implementacoes (libgte_math.c) */
extern int rsin(int), rcos(int);
extern void dw_libgte_set_exe_ram(const uint8_t *ram);
extern long SquareRoot0(long), ratan2(long, long);
#define DECL(n) extern long n()
DECL(MulMatrix0); DECL(MulMatrix); DECL(CompMatrix); DECL(ApplyMatrix); DECL(ApplyMatrixSV);
DECL(ApplyMatrixLV); DECL(ApplyTransposeMatrixLV); DECL(RotMatrix); DECL(RotMatrixYXZ);
DECL(RotMatrixZYX); DECL(TransMatrix); DECL(ScaleMatrix); DECL(TransposeMatrix);
DECL(SetRotMatrix); DECL(SetLightMatrix); DECL(SetColorMatrix); DECL(SetTransMatrix);
DECL(PushMatrix); DECL(PopMatrix); DECL(RotTransPers); DECL(RotTransPers3); DECL(RotTransPers4);
DECL(RotNclip3); DECL(RotNclip4); DECL(NormalColorCol); DECL(NormalColorCol3);

static uint64_t rs = 88172645463325252ull;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (uint32_t)(rs >> 16); }
static int32_t rrange(int32_t lo, int32_t hi) { return lo + (int32_t)(rnd() % (uint32_t)(hi - lo + 1)); }

typedef struct { const char *name; uint32_t addr; void *fn; const char *sig; int cmp_gte; } Func;

static const Func funcs[] = {
    { "rsin", 0x8009A618, (void *)rsin, "i", 0 },
    { "rcos", 0x8009A6E8, (void *)rcos, "i", 0 },
    { "SquareRoot0", 0x8009A810, (void *)SquareRoot0, "u", 0 },
    { "ratan2", 0x800A0638, (void *)ratan2, "yy", 0 },
    { "MulMatrix0", 0x8009A8A0, (void *)MulMatrix0, "MMM", 0 },
    { "MulMatrix", 0x8009ADC0, (void *)MulMatrix, "MM", 0 },
    { "CompMatrix", 0x8009A9B0, (void *)CompMatrix, "MMM", 0 },
    { "ApplyMatrix", 0x8009AFE0, (void *)ApplyMatrix, "MSV", 0 },
    { "ApplyMatrixSV", 0x8009B030, (void *)ApplyMatrixSV, "MSS", 0 },
    { "ApplyMatrixLV", 0x8009AB10, (void *)ApplyMatrixLV, "MVV", 0 },
    { "ApplyTransposeMatrixLV", 0x800A0898, (void *)ApplyTransposeMatrixLV, "MVV", 0 },
    { "RotMatrix", 0x8009B804, (void *)RotMatrix, "AM", 0 },
    { "RotMatrixYXZ", 0x8009BA94, (void *)RotMatrixYXZ, "AM", 0 },
    { "RotMatrixZYX", 0x8009BD24, (void *)RotMatrixZYX, "AM", 0 },
    { "TransMatrix", 0x8009B090, (void *)TransMatrix, "MV", 0 },
    { "ScaleMatrix", 0x8009B0C0, (void *)ScaleMatrix, "MK", 0 },
    { "TransposeMatrix", 0x8009B7C4, (void *)TransposeMatrix, "MM", 0 },
    { "SetRotMatrix", 0x8009B200, (void *)SetRotMatrix, "M", 1 },
    { "SetLightMatrix", 0x8009B230, (void *)SetLightMatrix, "M", 1 },
    { "SetColorMatrix", 0x8009B260, (void *)SetColorMatrix, "M", 1 },
    { "SetTransMatrix", 0x8009B290, (void *)SetTransMatrix, "M", 1 },
    { "RotTransPers", 0x8009B3D4, (void *)RotTransPers, "SLLL", 0 },
    { "RotTransPers3", 0x8009B404, (void *)RotTransPers3, "SSSLLLLL", 0 },
    { "RotTransPers4", 0x8009B464, (void *)RotTransPers4, "SSSSLLLLLL", 0 },
    { "RotNclip3", 0x8009B544, (void *)RotNclip3, "SSSLLLLLL", 0 },
    { "RotNclip4", 0x8009B5D4, (void *)RotNclip4, "SSSSLLLLLLL", 0 },
    { "NormalColorCol", 0x8009B370, (void *)NormalColorCol, "SCC", 0 },
    { "NormalColorCol3", 0x8009B390, (void *)NormalColorCol3, "SSSCCCC", 0 },
};

static Mips mips;
static uint32_t override_addr[64];
static int selftest_mode;
static uint32_t faddr(const Func *f) { return selftest_mode ? override_addr[f - funcs] : f->addr; }
static uint8_t *ram;
#define MAXARG 12
#define BUFSZ 64
static uint8_t hostbuf[MAXARG][BUFSZ];

static int bufsize(char k)
{
    switch (k) { case 'M': return 32; case 'A': case 'S': return 8; case 'V': case 'K': return 16;
                 case 'C': return 4; case 'L': return 4; default: return 0; }
}

static void fillbuf(char k, uint8_t *b)
{
    int i, big = (rnd() % 20) == 0;
    int16_t *s = (int16_t *)b; int32_t *l = (int32_t *)b;
    memset(b, 0, BUFSZ);
    switch (k) {
    case 'M':
        for (i = 0; i < 9; i++) s[i] = (int16_t)(big ? rrange(-32768, 32767) : rrange(-4096, 4096));
        for (i = 0; i < 3; i++) l[4 + i] = big ? (int32_t)rnd() : rrange(-(1 << 20), 1 << 20);
        break;
    case 'S': for (i = 0; i < 4; i++) s[i] = (int16_t)(big ? rrange(-32768, 32767) : rrange(-3000, 3000)); break;
    case 'A': for (i = 0; i < 4; i++) s[i] = (int16_t)rnd(); break;
    case 'V': for (i = 0; i < 4; i++) l[i] = big ? (int32_t)rnd() : rrange(-(1 << 18), 1 << 18); break;
    case 'K': for (i = 0; i < 3; i++) l[i] = rrange(-9000, 9000); l[3] = 0; break;
    case 'C': for (i = 0; i < 4; i++) b[i] = (uint8_t)rnd(); break;
    case 'L': l[0] = (int32_t)rnd(); break;
    }
}

typedef struct { int32_t dr[32], cr[32]; } GState;
static GState gs;

static void gen_gte(void)
{
    int i;
    memset(&gs, 0, sizeof gs);
    for (i = 0; i < 5; i++) gs.cr[i] = (int32_t)(((uint32_t)(uint16_t)rrange(-4096, 4096) << 16) | (uint16_t)rrange(-4096, 4096));
    for (i = 5; i < 8; i++) gs.cr[i] = rrange(-(1 << 16), 1 << 16);
    for (i = 8; i < 13; i++) gs.cr[i] = (int32_t)(((uint32_t)(uint16_t)rrange(-4096, 4096) << 16) | (uint16_t)rrange(-4096, 4096));
    for (i = 13; i < 16; i++) gs.cr[i] = rrange(0, 4095);
    for (i = 16; i < 21; i++) gs.cr[i] = (int32_t)(((uint32_t)(uint16_t)rrange(-4096, 4096) << 16) | (uint16_t)rrange(-4096, 4096));
    for (i = 21; i < 24; i++) gs.cr[i] = rrange(0, 4095);
    gs.cr[24] = rrange(-200, 200) << 16; gs.cr[25] = rrange(-200, 200) << 16;
    gs.cr[26] = rrange(100, 1200);
    gs.cr[27] = rrange(-2000, 2000); gs.cr[28] = rrange(-(1 << 24), 1 << 24);
    gs.cr[29] = rrange(0, 4095); gs.cr[30] = rrange(0, 4095);
    gs.dr[6] = (int32_t)rnd();
}
static void put_gte(void)
{
    int i;
    for (i = 0; i < 32; i++) { dw_gte.dr[i] = gs.dr[i]; dw_gte.cr[i] = gs.cr[i]; }
}

static void hexdump(const char *t, const uint8_t *b, int n)
{
    int i;
    printf("      %s:", t);
    for (i = 0; i < n; i++) printf(" %02X", b[i]);
    printf("\n");
}

static int run_one(const Func *f, int verbose)
{
    int n = (int)strlen(f->sig), i, ok = 1;
    uint32_t sargs[MAXARG];
    uintptr_t hargs[MAXARG + 1] = { 0 };
    uint8_t before[MAXARG][BUFSZ], simout[MAXARG][BUFSZ];
    uint32_t sret, hret;
    int32_t cr_sim[8], cr_mine[8];
    char *p = (char *)f->sig;
    (void)p;
    gen_gte();
    for (i = 0; i < n; i++) {
        char k = f->sig[i];
        int sz = bufsize(k);
        if (sz) {
            fillbuf(k, hostbuf[i]);
            memcpy(before[i], hostbuf[i], BUFSZ);
            sargs[i] = 0x80180000u + (uint32_t)i * 0x100u;
            memcpy(ram + (sargs[i] & 0x1FFFFF), hostbuf[i], BUFSZ);
            hargs[i] = (uintptr_t)hostbuf[i];
        } else {
            int32_t v = 0;
            if (k == 'i') v = rrange(-9000, 9000);
            else if (k == 'u') v = (int32_t)(rnd() >> 1) >> (rnd() % 20);
            else if (k == 'y') v = (rnd() % 8 == 0) ? (int32_t)rnd() >> 8 : rrange(-5000, 5000);
            sargs[i] = (uint32_t)v; hargs[i] = (uintptr_t)v;
        }
    }
    put_gte();
    sret = mips_call(&mips, faddr(f), sargs, n);
    if (mips.err) { if (verbose) printf("      erro do interpretador: %s\n", mips.errmsg); return 0; }
    for (i = 0; i < 8; i++) cr_sim[i] = dw_gte.cr[i];
    for (i = 0; i < n; i++)
        if (bufsize(f->sig[i])) memcpy(simout[i], ram + (sargs[i] & 0x1FFFFF), BUFSZ);
    put_gte();
    hret = (uint32_t)((long (*)(uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t,
                                uintptr_t, uintptr_t, uintptr_t, uintptr_t))f->fn)(
        hargs[0], hargs[1], hargs[2], hargs[3], hargs[4], hargs[5], hargs[6], hargs[7], hargs[8], hargs[9], hargs[10]);
    for (i = 0; i < 8; i++) cr_mine[i] = dw_gte.cr[i];
    /* o valor de retorno so conta se a funcao retorna algo (as void deixam lixo em v0) */
    if (strncmp(f->name, "Set", 3) && strncmp(f->name, "Normal", 6)) {
        /* retorno que e ponteiro para um argumento: compara "qual argumento", nao o endereco */
        int j, isptr = 0;
        for (j = 0; j < n; j++)
            if (bufsize(f->sig[j]) && sret == sargs[j]) { isptr = 1; if (hret != (uint32_t)hargs[j]) ok = 0; }
        if (!isptr && sret != hret) ok = 0;
    }
    for (i = 0; i < n; i++) {
        int sz = bufsize(f->sig[i]);
        if (!sz) continue;
        /* o byte de "pad" dos vetores nao e comparado */
        if (memcmp(simout[i], hostbuf[i], sz)) {
            int j, bad = 0;
            for (j = 0; j < sz; j++) {
                int pad = (f->sig[i] == 'S' || f->sig[i] == 'A') ? (j >= 6 && j < 8) : (f->sig[i] == 'V' || f->sig[i] == 'K') ? (j >= 12 && j < 16) : 0;
                if (f->sig[i] == 'M' && j >= 18 && j < 20) pad = 1;
                if (simout[i][j] != hostbuf[i][j] && !pad) bad = 1;
            }
            if (bad) ok = 0;
        }
    }
    if (f->cmp_gte && memcmp(cr_sim, cr_mine, sizeof cr_sim)) ok = 0;
    if (!ok && verbose) {
        printf("      retorno: original=0x%08X  nosso=0x%08X\n", sret, hret);
        for (i = 0; i < n; i++) {
            int sz = bufsize(f->sig[i]);
            if (!sz) { printf("      arg%d = %d\n", i, (int)sargs[i]); continue; }
            printf("      arg%d (%c)\n", i, f->sig[i]);
            hexdump("entrada ", before[i], sz);
            hexdump("original", simout[i], sz);
            hexdump("nosso   ", hostbuf[i], sz);
        }
        if (f->cmp_gte) { hexdump("cr original", (uint8_t *)cr_sim, 32); hexdump("cr nosso   ", (uint8_t *)cr_mine, 32); }
    }
    return ok;
}

static int test_pushpop(void)
{
    int i, t, bad = 0;
    uint32_t none[1] = { 0 };
    for (t = 0; t < 200; t++) {
        GState A, B;
        int32_t rsim[8], rmine[8];
        gen_gte(); A = gs;
        gen_gte(); B = gs;
        gs = A; put_gte(); mips_call(&mips, 0x8009AC70, none, 0);
        gs = B; put_gte(); mips_call(&mips, 0x8009AD14, none, 0);
        if (mips.err) { printf("      erro do interpretador: %s\n", mips.errmsg); return -1; }
        for (i = 0; i < 8; i++) rsim[i] = dw_gte.cr[i];
        gs = A; put_gte(); ((void (*)(void))PushMatrix)();
        gs = B; put_gte(); ((void (*)(void))PopMatrix)();
        for (i = 0; i < 8; i++) rmine[i] = dw_gte.cr[i];
        if (memcmp(rsim, rmine, sizeof rsim)) bad++;
    }
    return bad;
}

/* --dump disco.bin saida.txt : grava palavras de codigo/dados do exe (para engenharia reversa) */
static const struct { const char *name; uint32_t a, b; } dumps[] = {
    { "SquareRoot0", 0x8009A810, 0x8009A8A0 }, { "CompMatrix", 0x8009A9B0, 0x8009AB10 },
    { "ApplyMatrixLV", 0x8009AB10, 0x8009AC70 }, { "RotNclip3", 0x8009B544, 0x8009B5D4 },
    { "RotNclip4", 0x8009B5D4, 0x8009B684 }, { "RotMatrix", 0x8009B804, 0x8009BA94 },
    { "RotMatrixYXZ", 0x8009BA94, 0x8009BD24 }, { "RotMatrixZYX", 0x8009BD24, 0x8009BFB4 },
    { "ratan2", 0x800A0638, 0x800A07EC }, { "ApplyTransposeMatrixLV", 0x800A0898, 0x800A09F0 },
    { "DADOS_SQRT", 0x801174EC, 0x8011766C }, { "DADOS_ratan_tbl", 0x8011B960, 0x8011C170 },
};

static int do_dump(const char *outpath)
{
    FILE *f = fopen(outpath, "w");
    size_t k;
    uint32_t a;
    if (!f) { perror(outpath); return 1; }
    for (k = 0; k < sizeof dumps / sizeof dumps[0]; k++) {
        fprintf(f, "# %s\n", dumps[k].name);
        for (a = dumps[k].a; a < dumps[k].b; a += 4) fprintf(f, "%08X %08X\n", a, mips_rd32(&mips, a));
    }
    fclose(f);
    printf("gravado %s\n", outpath);
    return 0;
}

int main(int argc, char **argv)
{
    Disc d;
    size_t exe_size = 0, k;
    uint8_t *exe;
    PsxMachine m;
    PsxExeInfo info;
    int iters = 2000, total_bad = 0, selftest = argc > 1 && !strcmp(argv[1], "--selftest");
    int fromdump = argc > 2 && !strcmp(argv[1], "--fromdump");
    int exe_mode = 0;

    if (argc < 2) { fprintf(stderr, "uso: %s disco.bin [iteracoes]\n", argv[0]); return 2; }
    if (argc > 2 && !strcmp(argv[1], "--exe")) {
        /* executavel avulso (desenvolvimento) */
        FILE *fe = fopen(argv[2], "rb");
        long n;
        if (!fe) { perror(argv[2]); return 1; }
        fseek(fe, 0, SEEK_END); n = ftell(fe); fseek(fe, 0, SEEK_SET);
        exe = malloc(n);
        if (fread(exe, 1, n, fe) != (size_t)n) return 1;
        fclose(fe);
        psx_init(&m);
        if (psx_load_exe(&m, exe, n, &info)) { fprintf(stderr, "exe invalido\n"); return 1; }
        if (argc > 3) iters = atoi(argv[3]);
        selftest = 0;
        exe_mode = 1;
    } else if (fromdump) {
        /* RAM montada a partir de um dump (--dump) + tabela seno/cosseno gerada: so para desenvolvimento */
        FILE *fd = fopen(argv[2], "r");
        char line[128];
        unsigned a, wv;
        if (!fd) { perror(argv[2]); return 1; }
        psx_init(&m);
        for (k = 0; k < 4096; k++) {
            extern int rsin(int), rcos(int);
            uint32_t v = (uint16_t)rsin((int)k) | ((uint32_t)(uint16_t)rcos((int)k) << 16);
            memcpy(m.ram + (0x80117960u & 0x1FFFFF) + 4 * k, &v, 4);
        }
        while (fgets(line, sizeof line, fd))
            if (line[0] != '#' && sscanf(line, "%x %x", &a, &wv) == 2) memcpy(m.ram + (a & 0x1FFFFF), &wv, 4);
        fclose(fd);
        selftest = 1;
        for (k = 0; k < sizeof funcs / sizeof funcs[0]; k++) {
            uint32_t w0;
            memcpy(&w0, m.ram + (funcs[k].addr & 0x1FFFFF), 4);
            override_addr[k] = w0 ? funcs[k].addr : 0;
        }
        if (argc > 3) iters = atoi(argv[3]);
    } else if (selftest) {
        /* autoteste do proprio verificador: programa MIPS "falso" + mapa nome->endereco */
        FILE *fb = fopen(argv[2], "rb"), *fm = fopen(argv[3], "r");
        char nm[64]; unsigned ad;
        if (!fb || !fm) { fprintf(stderr, "autoteste: arquivos ausentes\n"); return 1; }
        psx_init(&m);
        fread(m.ram + 0x100000, 1, 0x10000, fb);
        for (k = 0; k < sizeof funcs / sizeof funcs[0]; k++) override_addr[k] = 0;
        while (fscanf(fm, "%63s %x", nm, &ad) == 2)
            for (k = 0; k < sizeof funcs / sizeof funcs[0]; k++)
                if (!strcmp(nm, funcs[k].name)) override_addr[k] = ad | 0x80000000u;
        if (argc > 4) iters = atoi(argv[4]);
    } else {
        if (argc > 2 && argv[2][0] != '-') iters = atoi(argv[2]);
        if (disc_open(&d, argv[1]) != 0) { fprintf(stderr, "nao consegui abrir o disco\n"); return 1; }
        exe = psx_read_disc_file(&d, "SLUS_010.32", &exe_size);
        if (!exe) exe = psx_read_disc_file(&d, "SLUS_010.32;1", &exe_size);
        if (!exe) { fprintf(stderr, "SLUS_010.32 nao encontrado\n"); return 1; }
        psx_init(&m);
        if (psx_load_exe(&m, exe, exe_size, &info)) { fprintf(stderr, "exe invalido\n"); return 1; }
    }
    selftest_mode = selftest;
    ram = m.ram;
    dw_libgte_set_exe_ram(ram);
    mips_init(&mips, ram);
    if (!selftest && !exe_mode && argc > 3 && !strcmp(argv[2], "--dump")) { int r = do_dump(argv[3]); disc_close(&d); return r; }
    printf("dwverify: comparando %d funcoes da libgte (%d casos cada)\n", (int)(sizeof funcs / sizeof funcs[0]), iters);

    for (k = 0; k < sizeof funcs / sizeof funcs[0]; k++) {
        int i, good = 0, shown = 0, err = 0;
        if (selftest && !override_addr[k]) continue;
        for (i = 0; i < iters; i++) {
            uint64_t s0 = rs;
            int r = run_one(&funcs[k], 0);
            if (mips.err) { err++; if (err == 1) printf("      erro do interpretador: %s\n", mips.errmsg); }
            if (r) good++;
            else if (shown < 2 && !mips.err) {
                if (shown == 0) printf("  %-24s exemplo de divergencia:\n", funcs[k].name);
                shown++;
                rs = s0; run_one(&funcs[k], 1);
            }
        }
        printf("  %-24s %s  %d/%d%s\n", funcs[k].name, good == iters ? "OK    " : "DIVERGE", good, iters, err ? "  (erros do interpretador)" : "");
        if (good != iters) total_bad++;
    }
    if (!selftest || exe_mode) {
        int pp = test_pushpop();
        printf("  %-24s %s\n", "PushMatrix/PopMatrix", pp == 0 ? "OK    " : "DIVERGE");
        if (pp != 0) total_bad++;
    }
    printf("\nResumo: %d funcao(oes) divergente(s).\n", total_bad);
    if (!selftest && !exe_mode) disc_close(&d);
    return total_bad ? 1 : 0;
}
