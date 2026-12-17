/* Verificador dos desenhos de TMD com subdivisao (GsTMDdiv*, RCpoly*, Add_Prim_*):
   compara com o codigo original rodando no interpretador. */
#include "oracle.h"
#include "../../src/gs/gs_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern u_long GsTON;
extern u_long dw_gs_scratch_psx;
PACKET *GsTMDdivTF3NL(), *GsTMDdivTNF3(), *GsTMDdivTG3NL(), *GsTMDdivTNG3();
PACKET *GsTMDdivTF4L(), *GsTMDdivTF4NL(), *GsTMDdivTNF4(), *GsTMDdivTG4NL(), *GsTMDdivTNG4();

typedef PACKET *(*Fn8)(u_long *, SVECTOR *, SVECTOR *, PACKET *, int, int, GsOT *, u_long *);
typedef PACKET *(*Fn7)(u_long *, SVECTOR *, PACKET *, int, int, GsOT *, u_long *);

typedef struct {
    const char *name;
    void *fn;
    int has_norm;   /* 8 argumentos */
    int quad;
    int stride;     /* bytes por primitiva TMD */
    int vo[4];      /* deslocamento dos indices de vertice */
    int no;         /* deslocamento do indice de normal (-1 = nenhum) */
    int psize;      /* bytes por pacote gerado */
} Rend;

static const Rend R[] = {
    { "GsTMDdivTF3NL", GsTMDdivTF3NL, 1, 0, 24, { 18, 20, 22 }, -1, 32 },
    { "GsTMDdivTNF3",  GsTMDdivTNF3,  0, 0, 28, { 20, 22, 24 }, -1, 32 },
    { "GsTMDdivTG3NL", GsTMDdivTG3NL, 1, 0, 28, { 18, 22, 26 }, -1, 40 },
    { "GsTMDdivTNG3",  GsTMDdivTNG3,  0, 0, 36, { 28, 30, 32 }, -1, 40 },
    { "GsTMDdivTF4L",  GsTMDdivTF4L,  1, 1, 32, { 22, 24, 26, 28 }, 20, 40 },
    { "GsTMDdivTF4NL", GsTMDdivTF4NL, 1, 1, 32, { 22, 24, 26, 28 }, -1, 40 },
    { "GsTMDdivTNF4",  GsTMDdivTNF4,  0, 1, 32, { 24, 26, 28, 30 }, -1, 40 },
    { "GsTMDdivTG4NL", GsTMDdivTG4NL, 1, 1, 36, { 22, 26, 30, 34 }, -1, 52 },
    { "GsTMDdivTNG4",  GsTMDdivTNG4,  0, 1, 44, { 36, 38, 40, 42 }, -1, 52 },
};

static uint32_t rng = 12345;
static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static int rr(int lo, int hi) { return lo + (int)(rnd() % (uint32_t)(hi - lo + 1)); }

#define NVERT 64
#define OTLEN 4096
#define SCR   2048
#define PKMAX 100000

static void w32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }
static uint32_t r32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }

/* compara um ponteiro de 24 bits (link de primitiva / entrada de OT) */
static int same_link(uint32_t e, uint32_t h)
{
    void *hp;
    if ((e & 0xFFFFFF) == 0xFFFFFF || (h & 0xFFFFFF) == 0xFFFFFF) return (e & 0xFFFFFF) == (h & 0xFFFFFF);
    hp = or_emu2host(0x80000000u | (e & 0xFFFFFF));
    return hp && (uint32_t)DW_ADDR24(hp) == (h & 0xFFFFFF);
}

static DwGte gte_before, gte_emu;
static long st_pk, st_cases_out, st_polys;

static void setup_gte(void)
{
    SVECTOR ang; MATRIX m; int i; long zsf;
    ang.vx = rnd(); ang.vy = rnd(); ang.vz = rnd();
    RotMatrix(&ang, &m);
    if (rnd() & 1) for (i = 0; i < 9; i++) m.m[i / 3][i % 3] = (short)(m.m[i / 3][i % 3] * rr(1, 3) / 2);
    m.t[0] = rr(-600, 600); m.t[1] = rr(-600, 600);
    {
        int h = rr(1, 4) == 1 ? rr(100, 2000) : 512;
        G_CTC2(26, h);
        /* 1/4 dos casos perto do plano de descarte (sz ~ H/2) */
        m.t[2] = (rnd() & 3) ? ((rnd() & 1) ? rr(100, 3000) : rr(-200, 8000)) : rr(h / 4, h);
    }
    SetRotMatrix(&m); SetTransMatrix(&m);
    for (i = 8; i <= 23; i++) if (i <= 12 || (i >= 16 && i <= 20)) G_CTC2(i, rnd());
    for (i = 13; i <= 15; i++) G_CTC2(i, rr(0, 4000));
    for (i = 21; i <= 23; i++) G_CTC2(i, rr(0, 4000));
    G_CTC2(24, (uint32_t)rr(0, 320) << 16 | (rnd() & 0xFFFF));
    G_CTC2(25, (uint32_t)rr(0, 240) << 16 | (rnd() & 0xFFFF));
    G_CTC2(27, rnd()); G_CTC2(28, rnd());
    zsf = rr(1, 0x400);
    G_CTC2(29, zsf); G_CTC2(30, zsf * 3 / 4);
}

/* shared: scratch reaproveitado (sem reiniciar); offs: testa ot->offset != 0 */
static int run_case(const Rend *r, int ndiv, OrBuf *shared, int offs)
{
    int nv = r->quad ? 4 : 3, n, i, k, bad = 0, shift;
    int maxn = PKMAX / (r->psize << (2 * ndiv));
    uint32_t maxotz, zsf3, zsf4;
    OrBuf prim, vert, norm, pk, ot, got, scr;
    uint32_t ret_e; PACKET *ret_h;
    GsOT *hot;
    int range = (int[]){ 40, 200, 800, 3000, 12000 }[rr(0, 4)];

    if (shared) {
        /* reinicia o heap mantendo o scratch no mesmo endereco (primeiro bloco) e conteudo */
        static uint8_t se[SCR], sh[SCR];
        memcpy(se, or_emu_ptr(shared->emu), SCR); memcpy(sh, shared->host, SCR);
        or_reset_heaps();
        *shared = or_alloc(SCR);
        memcpy(or_emu_ptr(shared->emu), se, SCR); memcpy(shared->host, sh, SCR);
    } else or_reset_heaps();
    setup_gte();
    if (maxn < 1) maxn = 1;
    n = rr(0, maxn < 24 ? maxn : 24);
    /* shift tal que a OT nao estoure */
    zsf3 = G_CFC2(29) & 0xFFFF; zsf4 = G_CFC2(30) & 0xFFFF;
    maxotz = (4u * 0xFFFF * (zsf3 > zsf4 ? zsf3 : zsf4)) >> 12;
    if (maxotz > 0xFFFF) maxotz = 0xFFFF;
    for (shift = 0; (maxotz >> shift) >= OTLEN; shift++) ;
    shift += rr(0, 2);
    /* com shift >= 20 qualquer (otz - offset) de 32 bits cai dentro da OT de 4096 */
    if (offs) shift = rr(20, 31);

    {
        uint8_t *buf = malloc(n * r->stride + 4);
        SVECTOR vb[NVERT];
        for (i = 0; i < n * r->stride; i++) buf[i] = rnd();
        for (i = 0; i < n; i++) {
            uint8_t *p = buf + i * r->stride;
            for (k = 0; k < nv; k++) { uint16_t ix = rr(0, NVERT - 1); memcpy(p + r->vo[k], &ix, 2); }
            if (r->no >= 0) { uint16_t ix = rr(0, NVERT - 1); memcpy(p + r->no, &ix, 2); }
            if (rnd() & 1) p[2] &= ~2;
        }
        prim = or_alloc_copy(buf, n * r->stride + 4);
        free(buf);
        for (i = 0; i < NVERT; i++) {
            vb[i].vx = rr(-range, range); vb[i].vy = rr(-range, range); vb[i].vz = rr(-range, range);
            vb[i].pad = rnd();
        }
        vert = or_alloc_copy(vb, sizeof vb);
        for (i = 0; i < NVERT; i++) { vb[i].vx = rnd(); vb[i].vy = rnd(); vb[i].vz = rnd() % 4097; vb[i].pad = rnd(); }
        norm = or_alloc_copy(vb, sizeof vb);
    }
    pk = or_alloc(PKMAX);
    ot = or_alloc(OTLEN * 4);
    for (i = 0; i < OTLEN; i++) {
        w32(or_emu_ptr(ot.emu + 4 * i), i ? ((ot.emu + 4 * (i - 1)) & 0xFFFFFF) : 0xFFFFFF);
        w32(ot.host + 4 * i, i ? DW_ADDR24(ot.host + 4 * (i - 1)) : 0xFFFFFF);
    }
    got = or_alloc(sizeof(GsOT));
    hot = (GsOT *)got.host;
    hot->length = 12; hot->org = (GsOT_TAG *)ot.host; hot->offset = 0; hot->point = 0;
    hot->tag = (GsOT_TAG *)ot.host;
    w32(or_emu_ptr(got.emu), 12); w32(or_emu_ptr(got.emu + 4), ot.emu);
    w32(or_emu_ptr(got.emu + 8), 0); w32(or_emu_ptr(got.emu + 12), 0); w32(or_emu_ptr(got.emu + 16), ot.emu);
    if (shared) {
        scr = *shared;
        w32(or_emu_ptr(scr.emu), ndiv); w32(scr.host, ndiv);
    } else {
        uint8_t sb[SCR];
        for (i = 0; i < SCR; i++) sb[i] = rnd();
        w32(sb, ndiv);
        w32(sb + 4, (rnd() & 3) ? 320 : rr(0, 1024));
        w32(sb + 8, (rnd() & 3) ? 240 : rr(0, 1024));
        scr = or_alloc_copy(sb, SCR);
    }
    dw_gs_scratch_psx = scr.emu;
    if (offs) {
        uint32_t o = (rnd() & 1) ? rnd() : rnd() & 0xFFFF;
        hot->offset = o; w32(or_emu_ptr(got.emu + 8), o);
    }
    GsTON = (rnd() & 1) ? (rnd() & 1) : rnd();
    w32(or_emu_ptr(or_sym("GsTON")), GsTON);

    memcpy(&gte_before, &dw_gte, sizeof dw_gte);
    if (r->has_norm)
        ret_e = or_call(or_sym(r->name), 8, prim.emu, vert.emu, norm.emu, pk.emu, n, shift, got.emu, scr.emu);
    else
        ret_e = or_call(or_sym(r->name), 7, prim.emu, vert.emu, pk.emu, n, shift, got.emu, scr.emu);
    memcpy(&gte_emu, &dw_gte, sizeof dw_gte);
    memcpy(&dw_gte, &gte_before, sizeof dw_gte);
    if (r->has_norm)
        ret_h = ((Fn8)r->fn)((u_long *)prim.host, (SVECTOR *)vert.host, (SVECTOR *)norm.host,
                             (PACKET *)pk.host, n, shift, hot, (u_long *)scr.host);
    else
        ret_h = ((Fn7)r->fn)((u_long *)prim.host, (SVECTOR *)vert.host, (PACKET *)pk.host, n, shift,
                             hot, (u_long *)scr.host);

    bad += or_cmp_ptr("retorno", ret_e, ret_h);
    if (memcmp(gte_emu.dr, dw_gte.dr, sizeof dw_gte.dr) || memcmp(gte_emu.cr, dw_gte.cr, sizeof dw_gte.cr)) {
        if (or_verbose) printf("    estado do GTE difere\n");
        bad++;
    }
    /* pacotes: palavras iguais, links traduzidos */
    {
        uint32_t used = ret_e - pk.emu, off;
        if (used > PKMAX) used = 0;
        st_pk += used / r->psize; st_polys += n; if (used) st_cases_out++;
        for (off = 0; off < used; off += 4) {
            uint32_t e = r32(or_emu_ptr(pk.emu + off)), h = r32(pk.host + off);
            int ok = (off % r->psize) ? e == h : ((e >> 24) == (h >> 24) && same_link(e, h));
            if (!ok) {
                if (or_verbose) printf("    pacote byte %u: original %08X nosso %08X\n", off, e, h);
                bad++; break;
            }
        }
        if (used < PKMAX) bad += or_cmp_bytes("resto do buffer", pk.emu + used, pk.host + used, PKMAX - used > 64 ? 64 : PKMAX - used);
    }
    for (i = 0; i < OTLEN; i++) {
        uint32_t e = r32(or_emu_ptr(ot.emu + 4 * i)), h = r32(ot.host + 4 * i);
        if ((e >> 24) != (h >> 24) || !same_link(e, h)) {
            if (or_verbose) printf("    OT[%d]: original %08X nosso %08X\n", i, e, h);
            bad++; break;
        }
    }
    bad += or_cmp_ot("OT", ot.emu, ot.host, OTLEN);
    /* scratch inteiro; a palavra 20 (entrada da OT) e comparada por traducao */
    {
        uint8_t e[SCR], h[SCR];
        memcpy(e, or_emu_ptr(scr.emu), SCR); memcpy(h, scr.host, SCR);
        if (r32(e + 20) != r32(h + 20) && !same_link(r32(e + 20), r32(h + 20))) {
            if (or_verbose) printf("    scratch: entrada de OT difere\n");
            bad++;
        }
        memcpy(e + 20, h + 20, 4);
        bad += or_cmp_bytes("scratch", scr.emu, h, 20);
        bad += or_cmp_bytes("scratch", scr.emu + 24, h + 24, SCR - 24);
    }
    return bad;
}

int main(int argc, char **argv)
{
    int ri, total_bad = 0, total = 0, per = 300;
    const char *only = getenv("DIV_ONLY");
    if (argc < 2 || or_init(argv[1])) { fprintf(stderr, "uso: verify_gs_div SLUS_010.32\n"); return 2; }
    if (getenv("DIV_N")) per = atoi(getenv("DIV_N"));
    or_install_std_hooks();
    printf("verify_gs_div:\n");
    for (ri = 0; ri < (int)(sizeof R / sizeof R[0]); ri++) {
        int c, bad = 0, nbadcase = 0;
        st_pk = st_cases_out = st_polys = 0;
        if (only && strcmp(only, R[ri].name)) continue;
        for (c = 0; c < per; c++) {
            int ndiv = 1 + c % 5, b;
            b = run_case(&R[ri], ndiv, NULL, c % 7 == 6);
            if (b) { nbadcase++; if (nbadcase <= 3) printf("    ^ caso %d (ndiv=%d)\n", c, ndiv); }
            bad += b;
        }
        printf("  %-16s %4d casos  %s (%d divergentes)  [%ld poligonos, %ld casos com saida, %ld pacotes]\n",
               R[ri].name, per, nbadcase ? "DIVERGE" : "OK", nbadcase, st_polys, st_cases_out, st_pk);
        total++; if (nbadcase) total_bad++;
    }
    /* quad seguido de triangulo (e vice-versa) no mesmo scratch, como em GsSortObject4J */
    if (!only) {
        int c, nb = 0;
        for (c = 0; c < per; c++) {
            const Rend *a = &R[4 + rr(0, 4)], *b = &R[rr(0, 3)];
            OrBuf sc; uint8_t sb[SCR]; int i, x = 0;
            if (c & 1) { const Rend *t = a; a = b; b = t; }
            or_reset_heaps();
            for (i = 0; i < SCR; i++) sb[i] = rnd();
            w32(sb + 4, 320); w32(sb + 8, 240);
            sc = or_alloc_copy(sb, SCR);
            x += run_case(a, rr(1, 3), &sc, 0);
            x += run_case(b, rr(1, 3), &sc, 0);
            x += run_case(a, rr(1, 3), &sc, 0);
            if (x) { nb++; if (nb <= 3) printf("    ^ mix caso %d (%s/%s)\n", c, a->name, b->name); }
        }
        printf("  %-16s %4d casos  %s (%d divergentes)\n", "mix quad/tri", per, nb ? "DIVERGE" : "OK", nb);
        total++; if (nb) total_bad++;
    }
    printf("\n%d/%d funcoes divergentes\n", total_bad, total);
    return total_bad != 0;
}
