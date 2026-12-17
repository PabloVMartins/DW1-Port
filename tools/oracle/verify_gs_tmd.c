/* Verificador da libgs (GsSortObject4J + rotinas GsTMDfast*): roda o codigo original no
   interpretador e compara com src/gs/gs_sortobj.c e src/gs/gs_tmd_fast.c em cenas
   aleatorias (OT, bytes do pacote, ponteiro devolvido, scratch, globais e estado do GTE).
   uso: DW_SYMBOLS=<decomp>/config/us/symbols.txt verify_gs_tmd SLUS_010.32 [semente] */
#include "oracle.h"
#include "../../src/gs/gs_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* prototipos das rotinas reimplementadas (o libgs.h nao as declara) */
typedef PACKET *(*NFn)(u_long *, SVECTOR *, PACKET *, int, int, GsOT *, u_long *);
#define DECL_L(f) PACKET *f(u_long *, SVECTOR *, SVECTOR *, PACKET *, int, int, GsOT *, u_long *);
#define DECL_N(f) PACKET *f(u_long *, SVECTOR *, PACKET *, int, int, GsOT *, u_long *);
DECL_L(GsTMDfastF3L) DECL_N(GsTMDfastNF4) DECL_L(GsTMDfastF4NL) DECL_L(GsTMDfastF4L)
DECL_L(GsTMDfastG3L) DECL_L(GsTMDfastG4L) DECL_N(GsTMDfastTNF3) DECL_L(GsTMDfastTF3NL)
DECL_L(GsTMDfastTF3L) DECL_N(GsTMDfastTNF4) DECL_L(GsTMDfastTF4NL) DECL_L(GsTMDfastTF4L)
DECL_N(GsTMDfastTNG3) DECL_L(GsTMDfastTG3NL) DECL_L(GsTMDfastTG3L) DECL_N(GsTMDfastTNG4)
DECL_L(GsTMDfastTG4NL) DECL_L(GsTMDfastTG4L)
/* rotinas com subdivisao (src/gs/gs_tmd_div.c), so para o teste de integracao */
DECL_L(GsTMDdivTF3NL) DECL_N(GsTMDdivTNF3) DECL_L(GsTMDdivTG3NL) DECL_N(GsTMDdivTNG3)
DECL_L(GsTMDdivTF4L) DECL_L(GsTMDdivTF4NL) DECL_N(GsTMDdivTNF4) DECL_L(GsTMDdivTG4NL)
DECL_N(GsTMDdivTNG4)

/* cobertura: primitivas tentadas e pacotes emitidos (lado original) */
static unsigned long st_prims, st_drawn;
static uint32_t G(const char *n) { return or_sym(n); }
static uint32_t rd32(uint32_t a) { uint32_t v; memcpy(&v, or_emu_ptr(a), 4); return v; }
static void wr32(uint32_t a, uint32_t v) { memcpy(or_emu_ptr(a), &v, 4); }

static uint32_t rng = 0x12345678;
static uint32_t R(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static int RR(int lo, int hi) { return lo + (int)(R() % (uint32_t)(hi - lo + 1)); }

/* ---------- descritores das rotinas ---------- */
typedef struct {
    const char *name; void *host; int nolight; int stride;
    int ioff; const char *idx; /* indices: 'v' vertice, 'n' normal (meias palavras) */
} Rd;
enum { F3L, NF4, F4NL, F4L, G3L, G4L, TNF3, TF3NL, TF3L, TNF4, TF4NL, TF4L,
       TNG3, TG3NL, TG3L, TNG4, TG4NL, TG4L, NRD };
static const Rd rds[NRD] = {
    { "GsTMDfastF3L",   GsTMDfastF3L,   0, 16,  8, "nvvv" },
    { "GsTMDfastNF4",   GsTMDfastNF4,   1, 16,  8, "vvvv" },
    { "GsTMDfastF4NL",  GsTMDfastF4NL,  0, 20,  8, "nvvvv" },
    { "GsTMDfastF4L",   GsTMDfastF4L,   0, 20,  8, "nvvvv" },
    { "GsTMDfastG3L",   GsTMDfastG3L,   0, 20,  8, "nvnvnv" },
    { "GsTMDfastG4L",   GsTMDfastG4L,   0, 24,  8, "nvnvnvnv" },
    { "GsTMDfastTNF3",  GsTMDfastTNF3,  1, 28, 20, "vvv" },
    { "GsTMDfastTF3NL", GsTMDfastTF3NL, 0, 24, 16, "nvvv" },
    { "GsTMDfastTF3L",  GsTMDfastTF3L,  0, 24, 16, "nvvv" },
    { "GsTMDfastTNF4",  GsTMDfastTNF4,  1, 32, 24, "vvvv" },
    { "GsTMDfastTF4NL", GsTMDfastTF4NL, 0, 32, 20, "nvvvv" },
    { "GsTMDfastTF4L",  GsTMDfastTF4L,  0, 32, 20, "nvvvv" },
    { "GsTMDfastTNG3",  GsTMDfastTNG3,  1, 36, 28, "vvv" },
    { "GsTMDfastTG3NL", GsTMDfastTG3NL, 0, 28, 16, "nvnvnv" },
    { "GsTMDfastTG3L",  GsTMDfastTG3L,  0, 28, 16, "nvnvnv" },
    { "GsTMDfastTNG4",  GsTMDfastTNG4,  1, 44, 36, "vvvv" },
    { "GsTMDfastTG4NL", GsTMDfastTG4NL, 0, 36, 20, "nvnvnvnv" },
    { "GsTMDfastTG4L",  GsTMDfastTG4L,  0, 36, 20, "nvnvnvnv" },
};

/* ---------- OT grande (65536 entradas: qualquer indice de 16 bits e valido) ---------- */
#define OTN 0x10000
#define BIG_OT_EMU 0x80180000u /* area livre (BSS do jogo, que nao roda aqui) */
static uint32_t big_ot_h[OTN] __attribute__((aligned(16)));

static void init_big_ot(void)
{
    uint32_t i, *e = (uint32_t *)or_emu_ptr(BIG_OT_EMU);
    e[0] = 0xFFFFFF; big_ot_h[0] = 0xFFFFFF;
    for (i = 1; i < OTN; i++) {
        e[i] = (BIG_OT_EMU + 4 * (i - 1)) & 0xFFFFFF;
        big_ot_h[i] = DW_ADDR24(&big_ot_h[i - 1]);
    }
}

/* GsOT espelhado (org difere entre os lados) */
static OrBuf make_ot(uint32_t offset, uint32_t point)
{
    OrBuf b = or_alloc(sizeof(GsOT));
    GsOT *h = (GsOT *)b.host;
    h->length = 16; h->org = (GsOT_TAG *)big_ot_h; h->offset = offset; h->point = point;
    h->tag = (GsOT_TAG *)&big_ot_h[OTN - 1];
    wr32(b.emu + 0, 16); wr32(b.emu + 4, BIG_OT_EMU); wr32(b.emu + 8, offset);
    wr32(b.emu + 12, point); wr32(b.emu + 16, BIG_OT_EMU + 4 * (OTN - 1));
    return b;
}

/* traduz um link de 24 bits do host para o lado emulado */
static int tr_bad;
static uint32_t tr24(uint32_t l)
{
    const uint8_t *p = (const uint8_t *)(uintptr_t)l;
    uint32_t e;
    if (l == 0xFFFFFF) return l;
    if (p >= (const uint8_t *)big_ot_h && p < (const uint8_t *)(big_ot_h + OTN))
        return (BIG_OT_EMU + (uint32_t)(p - (const uint8_t *)big_ot_h)) & 0xFFFFFF;
    e = or_host2emu(p);
    if (!e) { tr_bad++; return 0xBADBAD; }
    return e & 0xFFFFFF;
}

/* compara OT + buffer de pacotes byte a byte, depois de traduzir os links do host */
static uint32_t tmp_ot[OTN];
static uint8_t tmp_pk[0x10000];
static int cmp_scene(OrBuf pk)
{
    int bad = 0, i, guard = 0;
    memcpy(tmp_ot, big_ot_h, sizeof tmp_ot);
    memcpy(tmp_pk, pk.host, pk.size);
    tr_bad = 0;
    for (i = 0; i < OTN; i++) {
        uint32_t w = big_ot_h[i], l = w & 0xFFFFFF;
        tmp_ot[i] = (w & 0xFF000000u) | tr24(l);
        /* segue a cadeia enquanto estiver dentro do buffer de pacotes */
        while (l != 0xFFFFFF) {
            uint8_t *q = (uint8_t *)(uintptr_t)l;
            uint32_t pw;
            if (q < pk.host || q + 4 > pk.host + pk.size) break;
            memcpy(&pw, q, 4);
            l = pw & 0xFFFFFF;
            pw = (pw & 0xFF000000u) | tr24(l);
            memcpy(tmp_pk + (q - pk.host), &pw, 4);
            if (++guard > 200000) { printf("    laco na OT do host\n"); return 1; }
        }
    }
    if (tr_bad) { printf("    %d links do host nao traduziveis\n", tr_bad); bad++; }
    bad += or_cmp_bytes("pacotes", pk.emu, tmp_pk, pk.size);
    bad += or_cmp_bytes("OT", BIG_OT_EMU, tmp_ot, sizeof tmp_ot);
    bad += or_cmp_ot("OT(lista)", BIG_OT_EMU, big_ot_h, OTN);
    return bad;
}

/* ---------- GTE ---------- */
static DwGte gte0, gte_emu;
static int S16(int lo, int hi) { return RR(lo, hi) & 0xFFFF; }
static void random_gte(void)
{
    int i;
    dw_gte_reset();
    for (i = 0; i < 28; i++) if (i != 15) G_MTC2(i, R());
    for (i = 0; i < 5; i++) G_CTC2(i, S16(-4096, 4096) | S16(-4096, 4096) << 16);
    G_CTC2(5, RR(-300, 300)); G_CTC2(6, RR(-300, 300));
    G_CTC2(7, R() % 8 == 0 ? RR(-500, 500) : RR(200, 3000));
    for (i = 8; i < 13; i++) G_CTC2(i, S16(-4096, 4096) | S16(-4096, 4096) << 16);
    for (i = 13; i < 16; i++) G_CTC2(i, RR(-0x4000, 0x40000));
    for (i = 16; i < 21; i++) G_CTC2(i, S16(-1024, 6000) | S16(-1024, 6000) << 16);
    for (i = 21; i < 24; i++) G_CTC2(i, RR(0, 0x100000));
    G_CTC2(24, RR(0, 640) << 16); G_CTC2(25, RR(0, 480) << 16);
    G_CTC2(26, RR(100, 1000));
    G_CTC2(27, RR(-0x8000, 0x7FFF)); G_CTC2(28, RR(0, 0x2000000));
    G_CTC2(29, RR(0, 0x800)); G_CTC2(30, RR(0, 0x800));
    G_CTC2(31, 0);
    gte0 = dw_gte;
}
static void gte_before_emu(void) { dw_gte = gte0; }
static void gte_after_emu(void) { gte_emu = dw_gte; dw_gte = gte0; }
static int cmp_gte(void)
{
    int i, bad = 0;
    for (i = 0; i < 32; i++) {
        if (gte_emu.dr[i] != dw_gte.dr[i]) { if (!bad) printf("    GTE dr[%d] original=%08X nosso=%08X\n", i, gte_emu.dr[i], dw_gte.dr[i]); bad++; }
        if (gte_emu.cr[i] != dw_gte.cr[i]) { if (!bad) printf("    GTE cr[%d] original=%08X nosso=%08X\n", i, gte_emu.cr[i], dw_gte.cr[i]); bad++; }
    }
    if (dw_gte.unimplemented) { printf("    GTE: comando nao implementado\n"); bad++; }
    return bad;
}

/* ---------- dados aleatorios ---------- */
#define NV 48
static int vscale;
static OrBuf make_verts(int normals)
{
    SVECTOR v[NV];
    int i, s = normals ? 4096 : vscale;
    for (i = 0; i < NV; i++) {
        v[i].vx = RR(-s, s); v[i].vy = RR(-s, s); v[i].vz = RR(-s, s); v[i].pad = R();
    }
    return or_alloc_copy(v, sizeof v);
}
/* preenche n primitivas do layout r a partir de buf (passo r->stride) */
static void fill_prims(uint8_t *buf, const Rd *r, int n, int stride)
{
    int i, k;
    for (i = 0; i < n; i++) {
        uint8_t *p = buf + i * stride;
        for (k = 0; r->idx[k]; k++) {
            uint16_t x = (uint16_t)(R() % NV);
            memcpy(p + r->ioff + 2 * k, &x, 2);
        }
    }
}
extern u_long dw_gs_scratch_psx;

static OrBuf make_random(uint32_t size)
{
    static uint8_t b[0x10000];
    uint32_t i;
    for (i = 0; i < size; i++) b[i] = (uint8_t)R();
    return or_alloc_copy(b, size);
}
static void set_ton(uint32_t t) { GsTON = t; wr32(G("GsTON"), t); }

/* ---------- teste direto de uma rotina ---------- */
static int test_direct(int ri)
{
    const Rd *r = &rds[ri];
    int n = R() % 4 == 0 ? RR(0, 3) : RR(1, 48), bad = 0, shift = RR(0, 20);
    OrBuf vt, nt, pr, pk, ot, sc;
    uint8_t *tmp;
    uint32_t er, offset = R() % 2 ? 0 : (R() & 0xFFFF), psz = (uint32_t)n * r->stride + 64;
    PACKET *hr;

    or_reset_heaps();
    vscale = RR(50, 3000);
    random_gte();
    set_ton(R() & 1);
    init_big_ot();
    vt = make_verts(0); nt = make_verts(1);
    tmp = malloc(psz);
    for (er = 0; er < psz; er++) tmp[er] = (uint8_t)R();
    fill_prims(tmp, r, n, r->stride);
    pr = or_alloc_copy(tmp, psz); free(tmp);
    pk = make_random((uint32_t)n * 52 + 64);
    ot = make_ot(offset, R());
    sc = make_random(64);
    dw_gs_scratch_psx = sc.emu;

    gte_before_emu();
    if (r->nolight)
        er = or_call(G(r->name), 7, pr.emu, vt.emu, pk.emu, (uint32_t)n, (uint32_t)shift, ot.emu, sc.emu);
    else
        er = or_call(G(r->name), 8, pr.emu, vt.emu, nt.emu, pk.emu, (uint32_t)n, (uint32_t)shift, ot.emu, sc.emu);
    gte_after_emu();
    if (r->nolight)
        hr = ((NFn)r->host)((u_long *)pr.host, (SVECTOR *)vt.host, (PACKET *)pk.host, n, shift,
                            (GsOT *)ot.host, (u_long *)sc.host);
    else
        hr = ((GsTmdFn)r->host)((u_long *)pr.host, (SVECTOR *)vt.host, (SVECTOR *)nt.host,
                                (PACKET *)pk.host, n, shift, (GsOT *)ot.host, (u_long *)sc.host);
    st_prims += (unsigned long)n;
    {
        static const int psz_tab[NRD] = { 20, 24, 24, 24, 28, 36, 32, 32, 32, 40, 40, 40, 40, 32, 40, 52, 40, 52 };
        st_drawn += (er - pk.emu) / psz_tab[ri];
    }
    bad += or_cmp_ptr("retorno", er, hr);
    bad += cmp_scene(pk);
    bad += cmp_gte();
    bad += or_cmp_bytes("scratch", sc.emu, sc.host, 64);
    return bad;
}

/* ---------- GsSortObject4J ---------- */
/* tipos de grupo: modo, grd, passo do GsSortObject4J, rotina usada no layout dos dados */
typedef struct { int mode, grd, sstep, lay; } Gt;
static const Gt gts[] = {
    { 0x20, 0, 16, F3L }, { 0x20, 1, 24, F3L }, { 0x21, 0, 16, NF4 }, { 0x24, 0, 24, TF3L },
    { 0x25, 0, 28, TNF3 }, { 0x28, 0, 20, F4L }, { 0x28, 1, 32, F4L }, { 0x29, 0, 16, NF4 },
    { 0x2C, 0, 32, TF4L }, { 0x2D, 0, 32, TNF4 }, { 0x30, 0, 20, G3L }, { 0x30, 1, 28, G3L },
    { 0x31, 0, 24, NF4 }, { 0x34, 0, 28, TG3L }, { 0x35, 0, 36, TNG3 }, { 0x38, 0, 24, G4L },
    { 0x38, 1, 36, G4L }, { 0x39, 0, 28, TNF3 }, { 0x3C, 0, 36, TG4L }, { 0x3D, 0, 44, TNG4 },
};
#define NGT ((int)(sizeof gts / sizeof gts[0]))

/* deslocamentos dos campos da _GsFCALL */
enum { O_F3 = 0x00, O_NF3 = 0x18, O_G3 = 0x20, O_NG3 = 0x38, O_TF3 = 0x40, O_NTF3 = 0x58,
       O_TG3 = 0x60, O_NTG3 = 0x78, O_F4 = 0x80, O_NF4 = 0x98, O_G4 = 0xA0, O_NG4 = 0xB8,
       O_TF4 = 0xC0, O_NTF4 = 0xD8, O_TG4 = 0xE0, O_NTG4 = 0xF8, O_F3G = 0x100, O_G3G = 0x10C,
       O_F4G = 0x118, O_G4G = 0x124 };
static void slot(int off, int ri)
{
    ((void **)&GsFCALL4)[off / 4] = ri < 0 ? NULL : rds[ri].host;
    wr32(G("GsFCALL4") + off, ri < 0 ? 0 : G(rds[ri].name));
}
static void slot_l(int off, int d, int l, int ri) { slot(off + d * 12 + l * 4, ri); }

/* tabela exatamente como initializeGsTMDMap (graphics.c), sem as div */
static void fcall_game(void)
{
    memset(&GsFCALL4, 0, sizeof GsFCALL4);
    memset(or_emu_ptr(G("GsFCALL4")), 0, 0x130);
    slot_l(O_F3, 0, 0, F3L); slot_l(O_TF3, 0, 0, TF3L); slot_l(O_TF3, 0, 2, TF3NL);
    slot(O_NTF3, TNF3); slot_l(O_G3, 0, 0, G3L); slot_l(O_TG3, 0, 0, TG3L);
    slot_l(O_TG3, 0, 2, TG3NL); slot(O_NTG3, TNG3); slot_l(O_F4, 0, 0, F4L);
    slot_l(O_TF4, 0, 0, TF4L); slot_l(O_TF4, 0, 2, TF4NL); slot(O_NTF4, TNF4);
    slot_l(O_G4, 0, 0, G4L); slot_l(O_TG4, 0, 0, TG4L); slot_l(O_TG4, 0, 2, TG4NL);
    slot(O_NTG4, TNG4); slot_l(O_F4, 0, 2, F4NL); slot(O_NF4, NF4);
}
/* entradas div da tabela do jogo (graphics.c) */
static void dslot(int off, const char *name, void *fn)
{
    ((void **)&GsFCALL4)[off / 4] = fn;
    wr32(G("GsFCALL4") + off, G(name));
}
static void fcall_game_div(void)
{
    fcall_game();
    dslot(O_TF4 + 12 + 0, "GsTMDdivTF4L", GsTMDdivTF4L);
    dslot(O_TF4 + 12 + 8, "GsTMDdivTF4NL", GsTMDdivTF4NL);
    dslot(O_TF3 + 12 + 8, "GsTMDdivTF3NL", GsTMDdivTF3NL);
    dslot(O_TG4 + 12 + 8, "GsTMDdivTG4NL", GsTMDdivTG4NL);
    dslot(O_TG3 + 12 + 8, "GsTMDdivTG3NL", GsTMDdivTG3NL);
    dslot(O_NTG4 + 4, "GsTMDdivTNG4", GsTMDdivTNG4);
    dslot(O_NTG3 + 4, "GsTMDdivTNG3", GsTMDdivTNG3);
    dslot(O_NTF4 + 4, "GsTMDdivTNF4", GsTMDdivTNF4);
    dslot(O_NTF3 + 4, "GsTMDdivTNF3", GsTMDdivTNF3);
}
/* com as div, por padrao cada cena so tem triangulos ou so quadrilateros: misturar expoe
   uma diferenca de estado do scratch entre chamadas das div (ver div_mix) */
static int div_mix, div_quad;
static int div_ok(const Gt *g, int lm)
{
    if (g->grd) return 0;
    if (!div_mix && ((g->mode & 8) != 0) != div_quad) return 0;
    switch (g->mode) {
    case 0x25: case 0x35: case 0x2D: case 0x3D: return 1;
    case 0x2C: return lm != 1;
    case 0x24: case 0x34: case 0x3C: return lm == 2;
    }
    return 0;
}

/* tabela completa: todas as entradas preenchidas (div = mesmas rotinas fast) */
static void fcall_full(void)
{
    int d, l;
    memset(&GsFCALL4, 0, sizeof GsFCALL4);
    memset(or_emu_ptr(G("GsFCALL4")), 0, 0x130);
    for (d = 0; d < 2; d++) {
        for (l = 0; l < 3; l++) {
            slot_l(O_F3, d, l, F3L); slot_l(O_G3, d, l, G3L); slot_l(O_G4, d, l, G4L);
            slot_l(O_TF3, d, l, l == 2 ? TF3NL : TF3L); slot_l(O_TG3, d, l, l == 2 ? TG3NL : TG3L);
            slot_l(O_F4, d, l, l == 2 ? F4NL : F4L); slot_l(O_TF4, d, l, l == 2 ? TF4NL : TF4L);
            slot_l(O_TG4, d, l, l == 2 ? TG4NL : TG4L);
        }
        slot(O_NF3 + 4 * d, NF4); slot(O_NG3 + 4 * d, NF4); slot(O_NTF3 + 4 * d, TNF3);
        slot(O_NTG3 + 4 * d, TNG3); slot(O_NF4 + 4 * d, NF4); slot(O_NG4 + 4 * d, TNF3);
        slot(O_NTF4 + 4 * d, TNF4); slot(O_NTG4 + 4 * d, TNG4);
    }
    for (l = 0; l < 3; l++) {
        slot(O_F3G + 4 * l, F3L); slot(O_G3G + 4 * l, G3L);
        slot(O_F4G + 4 * l, F4L); slot(O_G4G + 4 * l, G4L);
    }
}
/* o tipo tem rotina na tabela do jogo para o modo de luz lm? */
static int game_ok(const Gt *g, int lm)
{
    if (g->grd) return 0;
    switch (g->mode) {
    case 0x25: case 0x35: case 0x2D: case 0x3D: case 0x29: return 1;
    case 0x20: case 0x30: case 0x38: return lm == 0;
    case 0x24: case 0x34: case 0x2C: case 0x3C: case 0x28: return lm != 1;
    }
    return 0;
}

static const char *gl_names[6] = { "GsMATE_C", "GsLMODE", "GsLIGNR", "GsLIOFF", "GsNDIV", "GsTON" };
static u_long *gl_host[6] = { &GsMATE_C, &GsLMODE, &GsLIGNR, &GsLIOFF, &GsNDIV, &GsTON };

/* modo: 0 tabela do jogo (NDIV=0), 1 tabela completa, 2 tabela do jogo com as div */
static int test_sort(int mode)
{
    uint8_t *buf;
    int ng, i, k, bad = 0, lm, shift = RR(0, 20), cand[NGT], nc;
    uint32_t attr, total = 0, off = 0, lmode;
    OrBuf vt, nt, pr, pk, ot, sc, obj, dobj;
    static uint8_t prim_tmp[0x8000];

    or_reset_heaps();
    vscale = RR(50, 3000);
    random_gte();
    init_big_ot();
    int full = mode == 1, dv = mode == 2;
    uint32_t scsz = dv ? 2048 : 64;
    if (full) fcall_full(); else if (dv) fcall_game_div(); else fcall_game();

    attr = R() & 0x7FFFFFFF;
    if (R() % 25 == 0) attr |= 0x80000000u;
    if (!full) attr &= ~(7u << 9);
    div_quad = R() & 1;
    if (dv) attr = (attr & ~0x80000000u) | (uint32_t)RR(1, 3) << 9;
    lmode = R() & 3;
    GsLIGHT_MODE = lmode; wr32(G("GsLIGHT_MODE"), lmode);
    HWD0 = dv ? (R() % 4 ? 320 : RR(0, 1024)) : (long)R(); wr32(G("HWD0"), HWD0);
    VWD0 = dv ? (R() % 4 ? 240 : RR(0, 1024)) : (long)R(); wr32(G("VWD0"), VWD0);
    for (i = 0; i < 6; i++) { uint32_t g = R(); *gl_host[i] = g; wr32(G(gl_names[i]), g); }
    /* modo de luz que o GsSortObject4J vai escolher (para restringir a tabela do jogo) */
    lm = (attr >> 6) & 1 ? 2 : ((attr >> 5) & 1 ? (attr >> 3) & 1 : lmode & 1);
    for (nc = 0, k = 0; k < NGT; k++) if (full || (dv ? div_ok(&gts[k], lm) : game_ok(&gts[k], lm))) cand[nc++] = k;

    /* grupos */
    memset(prim_tmp, 0, sizeof prim_tmp);
    for (i = 0; i < (int)sizeof prim_tmp; i++) prim_tmp[i] = (uint8_t)R();
    ng = dv ? RR(1, 3) : RR(1, 8);
    for (i = 0; i < ng && nc; i++) {
        const Gt *g = &gts[cand[R() % nc]];
        int cnt = dv ? RR(1, 3) : RR(1, 12);
        uint8_t *p = prim_tmp + off;
        uint16_t c16 = (uint16_t)cnt;
        fill_prims(p, &rds[g->lay], cnt, rds[g->lay].stride);
        memcpy(p, &c16, 2);
        p[2] = (uint8_t)((R() & ~4u) | (g->grd ? 4 : 0));
        p[3] = (uint8_t)(g->mode | (R() & 2));
        off += (uint32_t)cnt * g->sstep; total += cnt;
    }
    buf = prim_tmp;
    pr = or_alloc_copy(buf, off + 64);
    vt = make_verts(0); nt = make_verts(1);
    pk = make_random(dv ? 0xC000 : total * 52 + 64);
    /* as div nao mascaram o indice da OT: offset 0 para nao sair da OT */
    ot = make_ot(dv || R() % 2 ? 0 : (R() & 0xFFFF), R());
    sc = make_random(scsz);
    dw_gs_scratch_psx = sc.emu;
    /* objeto do TMD (ponteiros diferem entre os lados) */
    obj = or_alloc(28);
    {
        u_long *h = (u_long *)obj.host;
        h[0] = (u_long)(uintptr_t)vt.host; h[1] = NV; h[2] = (u_long)(uintptr_t)nt.host; h[3] = NV;
        h[4] = (u_long)(uintptr_t)pr.host; h[5] = total; h[6] = 0;
        wr32(obj.emu + 0, vt.emu); wr32(obj.emu + 4, NV); wr32(obj.emu + 8, nt.emu);
        wr32(obj.emu + 12, NV); wr32(obj.emu + 16, pr.emu); wr32(obj.emu + 20, total);
        wr32(obj.emu + 24, 0);
    }
    dobj = or_alloc(sizeof(GsDOBJ2));
    {
        GsDOBJ2 *d = (GsDOBJ2 *)dobj.host;
        d->attribute = attr; d->coord2 = NULL; d->tmd = (u_long *)obj.host; d->id = 7;
        wr32(dobj.emu, attr); wr32(dobj.emu + 4, 0); wr32(dobj.emu + 8, obj.emu); wr32(dobj.emu + 12, 7);
    }
    GsOUT_PACKET_P = (PACKET *)pk.host; wr32(G("GsOUT_PACKET_P"), pk.emu);

    gte_before_emu();
    or_call(G("GsSortObject4J"), 4, dobj.emu, ot.emu, (uint32_t)shift, sc.emu);
    gte_after_emu();
    GsSortObject4J((GsDOBJ2 *)dobj.host, (GsOT *)ot.host, shift, (u_long *)sc.host);

    bad += or_cmp_ptr("GsOUT_PACKET_P", rd32(G("GsOUT_PACKET_P")), GsOUT_PACKET_P);
    for (i = 0; i < 6; i++)
        if (rd32(G(gl_names[i])) != (uint32_t)*gl_host[i]) {
            printf("    %s original=%08X nosso=%08X\n", gl_names[i], rd32(G(gl_names[i])), (uint32_t)*gl_host[i]);
            bad++;
        }
    bad += cmp_scene(pk);
    bad += cmp_gte();
    /* com as div so os parametros iniciais do scratch (o resto e area de trabalho com
       ponteiros, conferida por verify_gs_div) */
    bad += or_cmp_bytes("scratch", sc.emu, sc.host, dv ? 20 : scsz);
    return bad;
}

int main(int argc, char **argv)
{
    int i, k, bad, total_bad = 0, total = 0, iters = 300;
    if (argc < 2 || or_init(argv[1])) { fprintf(stderr, "uso: verify_gs_tmd SLUS_010.32 [semente] [iter] [mix]\n"); return 2; }
    if (argc > 2) rng = (uint32_t)strtoul(argv[2], NULL, 0) | 1;
    if (argc > 3) iters = atoi(argv[3]);
    if (argc > 4 && !strcmp(argv[4], "mix")) div_mix = 1;
    or_install_std_hooks();
    printf("verify_gs_tmd (semente 0x%08X, %d iteracoes por grupo):\n", rng, iters);
    for (k = 0; k < NRD; k++) {
        int nb = 0;
        for (i = 0; i < iters; i++) {
            bad = test_direct(k);
            if (bad) { nb++; if (nb == 1) printf("  ^ %s iteracao %d\n", rds[k].name, i); }
            total++;
        }
        printf("  %-28s %s (%d/%d divergentes; %lu/%lu primitivas desenhadas)\n", rds[k].name,
               nb ? "DIVERGE" : "OK", nb, iters, st_drawn, st_prims);
        st_drawn = st_prims = 0;
        total_bad += nb;
    }
    for (k = 0; k < 3; k++) {
        static const char *mn[3] = { "tab.jogo", "tab.completa", "tab.jogo+div" };
        int nb = 0;
        for (i = 0; i < iters * 2; i++) {
            bad = test_sort(k);
            if (bad) { nb++; if (nb == 1) printf("  ^ GsSortObject4J(%s) iteracao %d\n", mn[k], i); }
            total++;
        }
        printf("  GsSortObject4J %-13s %s (%d/%d divergentes)\n", mn[k], nb ? "DIVERGE" : "OK", nb, iters * 2);
        total_bad += nb;
    }
    printf("\n%d/%d testes divergentes\n", total_bad, total);
    return total_bad != 0;
}
