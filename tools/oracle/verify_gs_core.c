/* Verificador da libgs (nucleo): compara com o codigo original rodando no interpretador.
   uso: DW_SYMBOLS=<decomp>/config/us/symbols.txt verify_gs_core SLUS_010.32 */
#include "oracle.h"
#include "../../src/gs/gs_internal.h"
#include <stdio.h>
#include <string.h>

static int total_bad, total_tests;
static long total_cases;
#define TEST(name) static int name(void)
#define RUN(t) do { int _b; long _c0 = total_cases; or_reset_heaps(); _b = t(); total_tests++; \
    printf("  %-28s %-8s (%ld casos)\n", #t, _b ? "DIVERGE" : "OK", total_cases - _c0); \
    if (_b) total_bad++; } while (0)
/* para no primeiro caso divergente de um teste (evita inundar a saida) */
#define CASE_END(bad) do { total_cases++; if (bad) return bad; } while (0)

static uint32_t G(const char *n) { return or_sym(n); }
static uint32_t rd32(uint32_t a) { uint32_t v; memcpy(&v, or_emu_ptr(a), 4); return v; }
static void wr32(uint32_t a, uint32_t v) { memcpy(or_emu_ptr(a), &v, 4); }
static uint32_t S32(int v) { return (uint32_t)v; }

/* ---- prototipos das rotinas internas do gs_core.c ---- */
void gpu_init(u_short x, u_short y, u_short intmode, u_short dith, u_short vrammode);
void valiable_init(u_short x, u_short y);
void gte_init(void);
void gte_set_lc(MATRIX *m);
void gte_read_lc(MATRIX *m);
void Gssub_make_matrix(MATRIX *m, short s, short c, char axis);
long select_max_param(long *p);
long len_param(long a);
void scale_view_param(GsRVIEW2 *pv, long *out);
void gte_rotate_z_matrix(MATRIX *m, long rz);
void GsSetNearClip(long n);
void GsSetLightMode(int mode);
void dw_libgte_set_exe_ram(const uint8_t *ram);
extern void (*dw_gs_trace)(int fn, const void *p, long a);
extern int dw_gs_video_mode;
enum { GS_TR_RESETGRAPH = 1, GS_TR_PUTDRAWENV, GS_TR_PUTDISPENV, GS_TR_SETDISPMASK,
       GS_TR_DRAWOTAG, GS_TR_PRINTF };

/* ---- aleatorio deterministico ---- */
static uint32_t rs = 0x12345678u;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static int rr(int lo, int hi) { return lo + (int)(rnd() % (uint32_t)(hi - lo + 1)); }
static void rfill(void *p, size_t n) { uint8_t *q = p; while (n--) *q++ = (uint8_t)rnd(); }

/* valor de 16 bits "de matriz": quase sempre +-4096, as vezes extremo */
static short rm16(void)
{
    switch (rnd() % 8) {
    case 0: return (short)rnd();
    case 1: return (short)(rnd() & 1 ? 4096 : -4096);
    default: return (short)rr(-4096, 4096);
    }
}
static int32_t rt32(void)
{
    switch (rnd() % 6) {
    case 0: return (int32_t)rnd();
    case 1: return rr(-100, 100);
    default: return rr(-40000, 40000);
    }
}
static void rmat(MATRIX *m)
{
    int i, j;
    rfill(m, sizeof *m); /* inclusive o preenchimento */
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) m->m[i][j] = rm16();
    for (i = 0; i < 3; i++) m->t[i] = rt32();
}

/* ---- dois modos ----
   strict = 0: a libgte compartilhada roda nativa dos dois lados; mascara apenas o que ela
              comprovadamente faz diferente do original (MulMatrix/MulMatrix0 nao gravam o
              preenchimento da matriz -- o original faz swc2 IR3 de 32 bits -- e SquareRoot0
              nao usa LZCS/LZCR do GTE).
   strict = 1: o oraculo chama as NOSSAS MulMatrix/MulMatrix0/SquareRoot0 (ganchos HLE),
              isolando a libgs; aqui tudo tem de bater bit a bit, sem mascara. */
static int strict;
/* compara bytes de uma regiao que contem matrizes em offs (preenchimento ignorado se !strict) */
static int cmp_mats(const char *w, uint32_t emu, const void *host, uint32_t size, const uint32_t *offs, int n)
{
    uint8_t tmp[256];
    int i;
    if (strict || size > sizeof tmp) return or_cmp_bytes(w, emu, host, size);
    memcpy(tmp, host, size);
    for (i = 0; i < n; i++) memcpy(tmp + offs[i] + 18, or_emu_ptr(emu + offs[i] + 18), 2);
    return or_cmp_bytes(w, emu, tmp, size);
}
static const uint32_t off0[] = {0};

/* ---- estado do GTE: o original e o nosso partem do mesmo estado ---- */
static DwGte gte0, gte_e;
static void gte_rand(void)
{
    int i;
    for (i = 0; i < 32; i++) { dw_gte.cr[i] = (int32_t)rnd(); dw_gte.dr[i] = (int32_t)rnd(); }
    /* registradores de dados com efeito colateral ficam "neutros" */
    dw_gte.cr[31] = 0;
}
static void gte_begin(void) { gte0 = dw_gte; }
static void gte_mid(void) { gte_e = dw_gte; dw_gte = gte0; }
static int gte_cmp(void)
{
    int i, bad = 0;
    for (i = 0; i < 32; i++) {
        uint32_t cm = !strict && (i == 4 || i == 12 || i == 20) ? 0xFFFFu : 0xFFFFFFFFu;
        uint32_t dm = !strict && (i == 30 || i == 31) ? 0 : 0xFFFFFFFFu;
        if (((uint32_t)gte_e.cr[i] ^ (uint32_t)dw_gte.cr[i]) & cm) {
            if (bad < 6) printf("    GTE ctrl %d: original=%08X nosso=%08X\n", i, gte_e.cr[i], dw_gte.cr[i]);
            bad++;
        }
        if (((uint32_t)gte_e.dr[i] ^ (uint32_t)dw_gte.dr[i]) & dm) {
            if (bad < 6) printf("    GTE dado %d: original=%08X nosso=%08X\n", i, gte_e.dr[i], dw_gte.dr[i]);
            bad++;
        }
    }
    return bad;
}

/* ---- globais da libgs (espelhados nos dois lados) ---- */
typedef struct { const char *name; void *host; uint32_t size; } Glob;
static Glob globs[] = {
    {"PSDBASEX", PSDBASEX, 4}, {"PSDBASEY", PSDBASEY, 4}, {"POSITION", &POSITION, 4},
    {"CLIP2", &CLIP2, 8}, {"PSDCNT", &PSDCNT, 4}, {"PSDIDX", &PSDIDX, 2},
    {"GsDRAWENV", &GsDRAWENV, sizeof(DRAWENV)}, {"GsDISPENV", &GsDISPENV, sizeof(DISPENV)},
    {"PSDGPU", &PSDGPU, 4}, {"PSDOFSX", &PSDOFSX, 4}, {"PSDOFSY", &PSDOFSY, 4},
    {"GsORGOFSX", &GsORGOFSX, 2}, {"GsORGOFSY", &GsORGOFSY, 2}, {"HWD0", &HWD0, 4},
    {"VWD0", &VWD0, 4}, {"GsCLIP3near", &GsCLIP3near, 4}, {"GsLIGHT_MODE", &GsLIGHT_MODE, 4},
    {"GsCLIP3far", &GsCLIP3far, 4}, {"GsLIGHTWSMATRIX", &GsLIGHTWSMATRIX, 32}, {"_LC", &_LC, 32},
    {"GsIDMATRIX", &GsIDMATRIX, 32}, {"GsWSMATRIX", &GsWSMATRIX, 32},
    {"GsWSMATRIX_ORG", &GsWSMATRIX_ORG, 32}, {"GsIDMATRIX2", &GsIDMATRIX2, 32},
};
#define NGLOBS ((int)(sizeof globs / sizeof globs[0]))

static void globs_put(void)
{
    int i;
    for (i = 0; i < NGLOBS; i++) memcpy(or_emu_ptr(G(globs[i].name)), globs[i].host, globs[i].size);
    memcpy(or_emu_ptr(G("Clear")), Clear, 32);
    memset(DSTACK, 0, sizeof DSTACK);
    memset(or_emu_ptr(G("DSTACK")), 0, sizeof DSTACK);
}
/* estado aleatorio, com valores minimamente sensatos onde o codigo exige */
static void globs_rand(void)
{
    int i;
    for (i = 0; i < NGLOBS; i++) rfill(globs[i].host, globs[i].size);
    rfill(Clear, 32);
    Clear[3] = 3; Clear[7] = 2; Clear[19] = 3; Clear[23] = 2;
    PSDIDX = (short)(rnd() & 1);
    HWD0 = rr(1, 1024); VWD0 = rr(1, 512);
    if (rnd() % 4 == 0) PSDCNT = rnd() % 3; else PSDCNT = rnd();
    globs_put();
}
static int globs_cmp(void)
{
    int i, bad = 0;
    for (i = 0; i < NGLOBS; i++)
        bad += cmp_mats(globs[i].name, G(globs[i].name), globs[i].host, globs[i].size, off0, globs[i].size == 32);
    /* Clear: tudo menos os enderecos de 24 bits das tags (conferidos via OT) */
    bad += or_cmp_bytes("Clear[0]", G("Clear") + 3, Clear + 3, 13);
    bad += or_cmp_bytes("Clear[1]", G("Clear") + 19, Clear + 19, 13);
    for (i = 0; i < 32; i++)
        bad += or_cmp_ptr("DSTACK", rd32(G("DSTACK") + 4 * i), ((void **)(void *)DSTACK)[i]);
    return bad;
}

/* ---- registro de chamadas a libgpu (ganchos no interpretador x rastreio do nosso C) ---- */
typedef struct { int fn; uint8_t d[32]; uint32_t a; } Ev;
static Ev eev[64], hev[64];
static int ne, nh;
static uint32_t emu_vmode;
static Ev *eadd(int fn) { Ev *e = &eev[ne < 63 ? ne++ : 63]; memset(e, 0, sizeof *e); e->fn = fn; return e; }
static void hk_reset(Mips *m) { eadd(GS_TR_RESETGRAPH)->a = m->r[4]; m->r[2] = 0; }
static void hk_putdraw(Mips *m) { memcpy(eadd(GS_TR_PUTDRAWENV)->d, or_emu_ptr(m->r[4]), 28); m->r[2] = m->r[4]; }
static void hk_putdisp(Mips *m) { memcpy(eadd(GS_TR_PUTDISPENV)->d, or_emu_ptr(m->r[4]), 20); m->r[2] = m->r[4]; }
static void hk_mask(Mips *m) { eadd(GS_TR_SETDISPMASK)->a = m->r[4]; m->r[2] = 0; }
static void hk_drawot(Mips *m) { eadd(GS_TR_DRAWOTAG)->a = 0x80000000u | (m->r[4] & 0x1FFFFF); m->r[2] = 0; }
static void hk_printf(Mips *m)
{
    Ev *e = eadd(GS_TR_PRINTF);
    strncpy((char *)e->d, (const char *)or_emu_ptr(m->r[4]), 31);
    e->a = m->r[5]; m->r[2] = 0;
}
static void hk_vmode(Mips *m) { m->r[2] = emu_vmode; }
static void hk_nop(Mips *m) { (void)m; }
static void hk_mulmatrix0(Mips *m)
{
    MulMatrix0((MATRIX *)or_emu_ptr(m->r[4]), (MATRIX *)or_emu_ptr(m->r[5]), (MATRIX *)or_emu_ptr(m->r[6]));
    m->r[2] = m->r[6];
}
static void hk_mulmatrix(Mips *m)
{
    MulMatrix((MATRIX *)or_emu_ptr(m->r[4]), (MATRIX *)or_emu_ptr(m->r[5]));
    m->r[2] = m->r[4];
}
static void hk_sqrt0(Mips *m) { m->r[2] = (uint32_t)SquareRoot0((long)(int32_t)m->r[4]); }
static void host_trace(int fn, const void *p, long a)
{
    Ev *e = &hev[nh < 63 ? nh++ : 63];
    memset(e, 0, sizeof *e);
    e->fn = fn; e->a = (uint32_t)a;
    if (fn == GS_TR_PUTDRAWENV) memcpy(e->d, p, 28);
    else if (fn == GS_TR_PUTDISPENV) memcpy(e->d, p, 20);
    else if (fn == GS_TR_DRAWOTAG) e->a = or_host2emu(p);
    else if (fn == GS_TR_PRINTF) strncpy((char *)e->d, (const char *)p, 31);
}
static void ev_clear(void) { ne = nh = 0; }
static int ev_cmp(void)
{
    int i;
    if (ne != nh) { printf("    chamadas libgpu: original=%d nosso=%d\n", ne, nh); return 1; }
    for (i = 0; i < ne; i++)
        if (eev[i].fn != hev[i].fn || eev[i].a != hev[i].a || memcmp(eev[i].d, hev[i].d, 32)) {
            int k;
            printf("    chamada libgpu %d (fn %d/%d, a %08X/%08X) difere\n      original:", i, eev[i].fn,
                   hev[i].fn, eev[i].a, hev[i].a);
            for (k = 0; k < 28; k++) printf(" %02X", eev[i].d[k]);
            printf("\n      nosso   :");
            for (k = 0; k < 28; k++) printf(" %02X", hev[i].d[k]);
            printf("\n");
            return 1;
        }
    return 0;
}

/* ---- buffers de matriz espelhados ---- */
static OrBuf mat_new(void) { MATRIX m; rmat(&m); return or_alloc_copy(&m, 32); }
static int mat_cmp(const char *w, OrBuf b) { return cmp_mats(w, b.emu, b.host, 32, off0, 1); }

/* ---- hierarquias de GsCOORDINATE2 ---- */
#define CSZ 80u
static GsCOORDINATE2 *HC(OrBuf b, int i) { return (GsCOORDINATE2 *)b.host + i; }
static uint32_t EC(OrBuf b, int i) { return b.emu + CSZ * (uint32_t)i; }
static uint32_t xlate(const void *p) { uint32_t e = or_host2emu(p); return e ? e : (uint32_t)(uintptr_t)p; }
static void coords_sync(OrBuf b, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        GsCOORDINATE2 *h = HC(b, i);
        memcpy(or_emu_ptr(EC(b, i)), h, 68);
        wr32(EC(b, i) + 68, xlate(h->param));
        wr32(EC(b, i) + 72, xlate(h->super));
        wr32(EC(b, i) + 76, xlate(h->sub));
    }
}
static int ptr_cmp(const char *w, uint32_t e, const void *h)
{
    if ((uintptr_t)h < 2 && e == (uint32_t)(uintptr_t)h) return 0;
    return or_cmp_ptr(w, e, h);
}
static int coords_cmp(OrBuf b, int n)
{
    int i, bad = 0;
    for (i = 0; i < n; i++) {
        GsCOORDINATE2 *h = HC(b, i);
        char w[32];
        snprintf(w, sizeof w, "coord[%d]", i);
        static const uint32_t co[] = {4, 36};
        bad += cmp_mats(w, EC(b, i), h, 68, co, 2);
        bad += ptr_cmp("param", rd32(EC(b, i) + 68), h->param);
        bad += ptr_cmp("super", rd32(EC(b, i) + 72), h->super);
        bad += ptr_cmp("sub", rd32(EC(b, i) + 76), h->sub);
    }
    return bad;
}

/* =================================== testes =================================== */

TEST(t_workbase)
{
    OrBuf pk = or_alloc(64);
    int bad = 0;
    or_call(G("GsSetWorkBase"), 1, pk.emu);
    GsSetWorkBase((PACKET *)pk.host);
    bad += or_cmp_ptr("GsOUT_PACKET_P", rd32(G("GsOUT_PACKET_P")), GsOUT_PACKET_P);
    bad += or_cmp_ptr("GsGetWorkBase", or_call(G("GsGetWorkBase"), 0), GsGetWorkBase());
    total_cases++;
    return bad;
}

TEST(t_clearot)
{
    int bad = 0, len;
    for (len = 1; len <= 8; len++) {
        OrBuf ot = or_alloc(sizeof(GsOT)), tags = or_alloc(4u << len);
        GsOT *h = (GsOT *)ot.host;
        uint32_t e = ot.emu;
        h->length = len; h->org = (GsOT_TAG *)tags.host;
        mips_wr32(&or_cpu, e + 0, len); mips_wr32(&or_cpu, e + 4, tags.emu);
        or_call(G("GsClearOt"), 3, 0x1234u, 0x55u, e);
        GsClearOt(0x1234, 0x55, h);
        bad += or_cmp_bytes("offset/point", e + 8, &h->offset, 8);
        bad += or_cmp_ptr("tag", rd32(e + 16), h->tag);
        bad += or_cmp_ot("OT", tags.emu, tags.host, 1 << len);
        total_cases++;
    }
    return bad;
}

TEST(t_initcoord)
{
    int k, bad = 0;
    for (k = 0; k < 200; k++) {
        OrBuf b;
        int sel = rr(0, 2);
        or_reset_heaps();
        globs_rand();
        b = or_alloc(CSZ * 2);
        rfill(b.host, CSZ * 2);
        HC(b, 0)->super = HC(b, 1)->super = NULL; HC(b, 0)->sub = HC(b, 1)->sub = NULL;
        HC(b, 0)->param = HC(b, 1)->param = NULL;
        coords_sync(b, 2);
        {
            GsCOORDINATE2 *hs = sel == 0 ? NULL : sel == 1 ? (GsCOORDINATE2 *)1 : HC(b, 1);
            uint32_t es = sel == 0 ? 0 : sel == 1 ? 1 : EC(b, 1);
            or_call(G("GsInitCoordinate2"), 2, es, EC(b, 0));
            GsInitCoordinate2(hs, HC(b, 0));
        }
        bad += coords_cmp(b, 2) + globs_cmp();
        CASE_END(bad);
    }
    return bad;
}

TEST(t_mulcoord)
{
    int k, bad = 0;
    for (k = 0; k < 1500; k++) {
        OrBuf a, b, c;
        int f = k % 3, alias = rr(0, 4);
        or_reset_heaps();
        gte_rand();
        a = mat_new(); b = mat_new(); c = mat_new();
        gte_begin();
        if (f == 0) {
            uint32_t e3 = alias == 0 ? b.emu : alias == 1 ? a.emu : c.emu;
            MATRIX *h3 = alias == 0 ? (MATRIX *)b.host : alias == 1 ? (MATRIX *)a.host : (MATRIX *)c.host;
            or_call(G("GsMulCoord0"), 3, a.emu, b.emu, e3);
            gte_mid();
            GsMulCoord0((MATRIX *)a.host, (MATRIX *)b.host, h3);
        } else if (f == 1) {
            or_call(G("GsMulCoord2"), 2, a.emu, b.emu);
            gte_mid();
            GsMulCoord2((MATRIX *)a.host, (MATRIX *)b.host);
        } else {
            or_call(G("GsMulCoord3"), 2, a.emu, b.emu);
            gte_mid();
            GsMulCoord3((MATRIX *)a.host, (MATRIX *)b.host);
        }
        bad += mat_cmp("m1", a) + mat_cmp("m2", b) + mat_cmp("m3", c) + gte_cmp();
        if (bad) printf("    funcao GsMulCoord%d alias %d\n", f == 0 ? 0 : f == 1 ? 2 : 3, alias);
        CASE_END(bad);
    }
    return bad;
}

/* hierarquia aleatoria; varios quadros com GsGetLw/GsGetLs/GsGetLws e cache por PSDCNT */
TEST(t_getlw)
{
    int k, bad = 0;
    for (k = 0; k < 150; k++) {
        int n = rr(1, 12), i, fr;
        OrBuf b, out, out2;
        or_reset_heaps();
        globs_rand();
        if (PSDCNT == 0) PSDCNT = 1;
        b = or_alloc(CSZ * (uint32_t)n);
        out = or_alloc(32); out2 = or_alloc(32);
        for (i = 0; i < n; i++) {
            GsCOORDINATE2 *c = HC(b, i);
            int r = rr(0, 3);
            rmat(&c->coord); rmat(&c->workm);
            c->flg = r == 0 ? 0 : r == 1 ? PSDCNT : r == 2 ? PSDCNT - 1 : rnd();
            c->param = NULL; c->sub = NULL;
            /* cadeia: em geral o pai e o anterior, as vezes um no qualquer mais antigo */
            c->super = i == 0 || rnd() % 5 == 0 ? (i == 0 || rnd() % 2 ? NULL : HC(b, rr(0, i - 1)))
                                                : HC(b, i - 1);
        }
        coords_sync(b, n);
        globs_put();
        for (fr = 0; fr < 6; fr++) {
            int q;
            for (q = 0; q < 4; q++) {
                int who = rr(0, n - 1), f = rr(0, 2);
                gte_rand();
                rmat((MATRIX *)out.host); rmat((MATRIX *)out2.host);
                or_sync_to_emu(out); or_sync_to_emu(out2);
                rmat(&GsWSMATRIX); globs_put();
                memset(DSTACK, 0, sizeof DSTACK); /* (globs_put ja zera os dois lados) */
                gte_begin();
                if (f == 0) or_call(G("GsGetLw"), 2, EC(b, who), out.emu);
                else if (f == 1) or_call(G("GsGetLs"), 2, EC(b, who), out.emu);
                else or_call(G("GsGetLws"), 3, EC(b, who), out.emu, out2.emu);
                gte_mid();
                if (f == 0) GsGetLw(HC(b, who), (MATRIX *)out.host);
                else if (f == 1) GsGetLs(HC(b, who), (MATRIX *)out.host);
                else GsGetLws(HC(b, who), (MATRIX *)out.host, (MATRIX *)out2.host);
                bad += mat_cmp("out", out) + mat_cmp("out2", out2) + coords_cmp(b, n) + globs_cmp() + gte_cmp();
                if (bad) { printf("    quadro %d f=%d no=%d n=%d\n", fr, f, who, n); return bad; }
                total_cases++;
            }
            /* proximo quadro: PSDCNT avanca (com volta), alguns nos mudam */
            PSDCNT++;
            if (rnd() % 8 == 0) PSDCNT = 0;
            for (i = 0; i < n; i++)
                if (rnd() % 4 == 0) { rmat(&HC(b, i)->coord); HC(b, i)->flg = rnd() % 3 ? 0 : rnd(); }
            coords_sync(b, n);
            globs_put();
        }
    }
    return bad;
}

TEST(t_setlsmatrix)
{
    int k, bad = 0;
    for (k = 0; k < 600; k++) {
        OrBuf m;
        int f = k & 1;
        or_reset_heaps();
        globs_rand(); gte_rand();
        m = mat_new();
        gte_begin();
        or_call(G(f ? "GsSetLightMatrix" : "GsSetLsMatrix"), 1, m.emu);
        gte_mid();
        if (f) GsSetLightMatrix((MATRIX *)m.host); else GsSetLsMatrix((MATRIX *)m.host);
        bad += mat_cmp("mp", m) + globs_cmp() + gte_cmp();
        if (bad) printf("    %s\n", f ? "GsSetLightMatrix" : "GsSetLsMatrix");
        CASE_END(bad);
    }
    return bad;
}

TEST(t_setview2)
{
    int k, bad = 0;
    for (k = 0; k < 400; k++) {
        OrBuf v, cb;
        GsVIEW2 *h;
        int n = rr(1, 4), i, sup = rnd() % 3 != 0;
        or_reset_heaps();
        globs_rand(); gte_rand();
        cb = or_alloc(CSZ * (uint32_t)n);
        for (i = 0; i < n; i++) {
            GsCOORDINATE2 *c = HC(cb, i);
            rmat(&c->coord); rmat(&c->workm);
            c->flg = rnd() % 2 ? 0 : PSDCNT;
            c->param = NULL; c->sub = NULL; c->super = i ? HC(cb, i - 1) : NULL;
        }
        coords_sync(cb, n);
        v = or_alloc(sizeof(GsVIEW2));
        h = (GsVIEW2 *)v.host;
        rmat(&h->view);
        h->super = sup ? HC(cb, n - 1) : NULL;
        memcpy(or_emu_ptr(v.emu), h, 32);
        wr32(v.emu + 32, sup ? EC(cb, n - 1) : 0);
        gte_begin();
        {
            uint32_t re = or_call(G("GsSetView2"), 1, v.emu);
            int rh;
            gte_mid();
            rh = GsSetView2(h);
            if ((int)re != rh) { printf("    retorno %d x %d\n", re, rh); bad++; }
        }
        bad += coords_cmp(cb, n) + globs_cmp() + gte_cmp();
        CASE_END(bad);
    }
    return bad;
}

TEST(t_setrefview2)
{
    int k, bad = 0;
    for (k = 0; k < 1500; k++) {
        OrBuf v, cb;
        GsRVIEW2 *h;
        int n = rr(1, 3), i, sup = rnd() % 4 == 0, kind = rr(0, 6);
        long *p;
        or_reset_heaps();
        globs_rand(); gte_rand();
        cb = or_alloc(CSZ * (uint32_t)n);
        for (i = 0; i < n; i++) {
            GsCOORDINATE2 *c = HC(cb, i);
            rmat(&c->coord); rmat(&c->workm);
            c->flg = rnd() % 2 ? 0 : PSDCNT;
            c->param = NULL; c->sub = NULL; c->super = i ? HC(cb, i - 1) : NULL;
        }
        coords_sync(cb, n);
        v = or_alloc(sizeof(GsRVIEW2));
        h = (GsRVIEW2 *)v.host;
        p = &h->vpx;
        for (i = 0; i < 6; i++)
            p[i] = kind == 0 ? (int32_t)rnd() : kind == 1 ? rr(-100, 100) : kind == 2 ? rr(-2000000, 2000000)
                                                                               : rr(-30000, 30000);
        if (kind == 3) { p[3] = p[0]; p[4] = p[1]; p[5] = p[2]; }           /* degenerado */
        if (kind == 4) { p[3] = p[0]; p[5] = p[2]; }                         /* vertical */
        h->rz = rnd() % 3 == 0 ? 0 : rnd() % 2 ? rr(-720 * 4096, 720 * 4096) : (int32_t)rnd();
        h->super = sup ? HC(cb, n - 1) : NULL;
        memcpy(or_emu_ptr(v.emu), h, 28);
        wr32(v.emu + 28, sup ? EC(cb, n - 1) : 0);
        gte_begin();
        {
            uint32_t re = or_call(G("GsSetRefView2"), 1, v.emu);
            int rh;
            gte_mid();
            rh = GsSetRefView2(h);
            if ((int)re != rh) { printf("    retorno %d x %d\n", re, rh); bad++; }
        }
        bad += coords_cmp(cb, n) + globs_cmp() + gte_cmp();
        if (bad) printf("    tipo %d super %d\n", kind, sup);
        CASE_END(bad);
    }
    return bad;
}

/* funcoes simples de estado do GTE/globais */
TEST(t_simple3d)
{
    int k, bad = 0;
    for (k = 0; k < 1200; k++) {
        int f = k % 6;
        int32_t a = (int32_t)rnd(), b = (int32_t)rnd(), c = (int32_t)rnd();
        if (rnd() & 1) { a = rr(-300, 300); b = rr(-300, 300); c = rr(-300, 300); }
        or_reset_heaps();
        globs_rand(); gte_rand();
        ev_clear();
        gte_begin();
        switch (f) {
        case 0: or_call(G("GsSetProjection"), 1, S32(a)); break;
        case 1: or_call(G("GsSetAmbient"), 3, S32(a), S32(b), S32(c)); break;
        case 2: or_call(G("GsSetNearClip"), 1, S32(a)); break;
        case 3: or_call(G("GsInit3D"), 0); break;
        case 4: a = rnd() % 64 ? rr(0, 3) : rnd() % 2 ? rr(-1, 4) : a; or_call(G("GsSetLightMode"), 1, S32(a)); break;
        case 5: or_call(G("GsSetOrign"), 2, S32(a), S32(b)); break;
        }
        gte_mid();
        switch (f) {
        case 0: GsSetProjection(a); break;
        case 1: GsSetAmbient(a, b, c); break;
        case 2: GsSetNearClip(a); break;
        case 3: GsInit3D(); break;
        case 4: GsSetLightMode(a); break;
        case 5: GsSetOrign(a, b); break;
        }
        bad += globs_cmp() + gte_cmp() + ev_cmp();
        if (bad) printf("    funcao %d args %d %d %d\n", f, a, b, c);
        CASE_END(bad);
    }
    return bad;
}

TEST(t_flatlight)
{
    int k, bad = 0;
    for (k = 0; k < 1500; k++) {
        OrBuf l;
        GsF_LIGHT *h;
        int id = rnd() % 8 ? rr(0, 2) : rr(-2, 6);
        or_reset_heaps();
        globs_rand(); gte_rand();
        l = or_alloc(sizeof(GsF_LIGHT));
        h = (GsF_LIGHT *)l.host;
        rfill(h, sizeof *h);
        switch (rnd() % 5) {
        case 0: h->vx = (int)rnd(); h->vy = (int)rnd(); h->vz = (int)rnd(); break;
        case 1: h->vx = h->vy = h->vz = 0; if (rnd() & 1) h->vy = rr(-2, 2); break;
        default: h->vx = rr(-4096, 4096); h->vy = rr(-4096, 4096); h->vz = rr(-4096, 4096); break;
        }
        or_sync_to_emu(l);
        gte_begin();
        {
            uint32_t re = or_call(G("GsSetFlatLight"), 2, S32(id), l.emu);
            int rh;
            gte_mid();
            rh = GsSetFlatLight(id, h);
            if ((int)re != rh) { printf("    retorno %d x %d\n", re, rh); bad++; }
        }
        bad += globs_cmp() + gte_cmp();
        if (bad) printf("    id %d v %d %d %d\n", id, h->vx, h->vy, h->vz);
        CASE_END(bad);
    }
    return bad;
}

/* rotinas internas: Gssub_make_matrix, scale/select/len_param, gte_rotate_z_matrix, lc */
TEST(t_helpers)
{
    int k, bad = 0;
    for (k = 0; k < 256 * 3; k++) {  /* Gssub_make_matrix: todos os eixos possiveis */
        OrBuf m;
        short s = rm16(), c = rm16();
        or_reset_heaps(); globs_rand();
        m = mat_new();
        or_call(G("Gssub_make_matrix"), 4, m.emu, S32(s), S32(c), (uint32_t)(k & 255));
        Gssub_make_matrix((MATRIX *)m.host, s, c, (char)(k & 255));
        bad += mat_cmp("Gssub_make_matrix", m) + globs_cmp();
        if (bad) printf("    eixo %d\n", k & 255);
        CASE_END(bad);
    }
    for (k = 0; k < 2000; k++) {
        OrBuf v, o;
        int32_t w[6], i, sh = rr(0, 31);
        uint32_t re; long rh;
        or_reset_heaps(); globs_rand();
        for (i = 0; i < 6; i++) w[i] = (int32_t)rnd() >> sh;
        if (k % 50 == 0) w[rr(0, 5)] = INT32_MIN;
        v = or_alloc(sizeof(GsRVIEW2)); o = or_alloc(32);
        memcpy(v.host, w, 24); or_sync_to_emu(v);
        rfill(o.host, 32); or_sync_to_emu(o);
        re = or_call(G("select_max_param"), 1, v.emu);
        rh = select_max_param((long *)v.host);
        if ((int32_t)re != (int32_t)rh) { printf("    select_max_param %d x %ld\n", re, rh); bad++; }
        re = or_call(G("len_param"), 1, S32(w[0]));
        rh = len_param(w[0]);
        if ((int32_t)re != (int32_t)rh) { printf("    len_param %d x %ld\n", re, rh); bad++; }
        or_call(G("scale_view_param"), 2, v.emu, o.emu);
        scale_view_param((GsRVIEW2 *)v.host, (long *)o.host);
        bad += or_cmp_bytes("scale_view_param", o.emu, o.host, 32) + globs_cmp();
        CASE_END(bad);
    }
    for (k = 0; k < 1000; k++) {
        OrBuf m;
        int32_t rz = k % 3 == 0 ? (int32_t)rnd() : k % 3 == 1 ? rr(-3000000, 3000000) : rr(-400, 400);
        if (k % 97 == 0) rz = 0;
        or_reset_heaps(); globs_rand(); gte_rand();
        m = mat_new();
        gte_begin();
        or_call(G("gte_rotate_z_matrix"), 2, m.emu, S32(rz));
        gte_mid();
        gte_rotate_z_matrix((MATRIX *)m.host, rz);
        bad += mat_cmp("gte_rotate_z_matrix", m) + globs_cmp() + gte_cmp();
        if (bad) printf("    rz %d\n", rz);
        CASE_END(bad);
    }
    for (k = 0; k < 300; k++) {
        OrBuf m;
        int f = k % 3;
        or_reset_heaps(); globs_rand(); gte_rand();
        m = mat_new();
        gte_begin();
        or_call(G(f == 0 ? "gte_set_lc" : f == 1 ? "gte_read_lc" : "gte_init"), 1, m.emu);
        gte_mid();
        if (f == 0) gte_set_lc((MATRIX *)m.host);
        else if (f == 1) gte_read_lc((MATRIX *)m.host);
        else gte_init();
        bad += mat_cmp("m", m) + globs_cmp() + gte_cmp();
        if (bad) printf("    funcao %d\n", f);
        CASE_END(bad);
    }
    return bad;
}

TEST(t_mapmodel)
{
    int k, bad = 0;
    for (k = 0; k < 400; k++) {
        OrBuf b;
        uint32_t *w, i, nobj = (uint32_t)rr(0, 6), eb;
        uint32_t *hb;
        or_reset_heaps();
        b = or_alloc(8 + 28 * 8);
        w = (uint32_t *)b.host;
        rfill(w, 8 + 28 * 8);
        w[0] = rnd() % 4 ? (w[0] & ~1u) : (w[0] | 1u);
        w[1] = k % 40 == 0 ? (uint32_t)rr(-3, -1) : nobj;
        for (i = 0; i < 8; i++) { w[2 + 7 * i] &= 0xFFFF; w[2 + 7 * i + 2] &= 0xFFFF; w[2 + 7 * i + 4] &= 0xFFFF; }
        or_sync_to_emu(b);
        or_call(G("GsMapModelingData"), 1, b.emu);
        GsMapModelingData((unsigned long *)b.host);
        /* campos convertidos: compara o deslocamento relativo a base de cada lado */
        hb = w + 2; eb = b.emu + 8;
        for (i = 0; i < 2 + 7 * 8; i++) {
            uint32_t e = rd32(b.emu + 4 * i), h = w[i];
            int isptr = i >= 2 && ((i - 2) % 7 == 0 || (i - 2) % 7 == 2 || (i - 2) % 7 == 4);
            if (isptr && e != h && (e - eb) != (h - (uint32_t)(uintptr_t)hb)) {
                printf("    palavra %u: original %08X nosso %08X\n", i, e, h); bad++; break;
            }
            if (!isptr && e != h) { printf("    palavra %u: original %08X nosso %08X\n", i, e, h); bad++; break; }
        }
        CASE_END(bad);
    }
    return bad;
}

/* tamanho em palavras de cada primitiva (mesma tabela do original), 0 = invalida */
static int prim_words(int mode, int flag)
{
    switch (mode & 0xFD) {
    case 0x20: return flag & 4 ? 6 : 4;
    case 0x21: case 0x29: return 4;
    case 0x24: case 0x31: return 6;
    case 0x25: case 0x34: case 0x39: return 7;
    case 0x28: return flag & 4 ? 8 : 5;
    case 0x2C: case 0x2D: return 8;
    case 0x30: return flag & 4 ? 7 : 5;
    case 0x35: case 0x3C: return 9;
    case 0x38: return flag & 4 ? 9 : 6;
    case 0x3D: return 11;
    }
    return 0;
}

TEST(t_linkobject4)
{
    static const int modes[] = {0x20, 0x21, 0x22, 0x24, 0x25, 0x26, 0x28, 0x29, 0x2C, 0x2D, 0x2E, 0x30, 0x31,
                                0x34, 0x35, 0x36, 0x38, 0x39, 0x3C, 0x3D, 0x3F};
    int k, bad = 0;
    for (k = 0; k < 400; k++) {
        OrBuf tb, ob;
        uint32_t nobj = (uint32_t)rr(1, 4), sel = (uint32_t)rr(0, (int)nobj - 1), np, i, pos = 0;
        uint32_t *w, ptop;
        int inval = k % 100 == 99;
        or_reset_heaps();
        tb = or_alloc(28 * 4 + 4 * 2000);
        ob = or_alloc(sizeof(GsDOBJ2));
        w = (uint32_t *)tb.host;
        rfill(w, 28 * 4 + 4 * 2000);
        ptop = 7 * 4;
        np = (uint32_t)rr(0, 120);
        /* primitivas em grupos (mesmo modo/flag repetidos) */
        for (i = 0; i < np;) {
            int mode = modes[rr(0, (int)(sizeof modes / sizeof modes[0]) - 1)], flag = rr(0, 255);
            int run = rr(1, 8), j;
            for (j = 0; j < run && i < np; j++, i++) {
                int nw = prim_words(mode, flag);
                if (inval && i == np - 1) { mode = 0x50; nw = 0; }
                w[ptop + pos] = (w[ptop + pos] & 0xFFFF) | ((uint32_t)flag << 16) | ((uint32_t)mode << 24);
                pos += nw;
            }
        }
        or_sync_to_emu(tb);
        w[7 * sel + 4] = (uint32_t)(uintptr_t)(w + ptop); w[7 * sel + 5] = np;
        wr32(tb.emu + 28 * sel + 16, tb.emu + 4 * ptop); wr32(tb.emu + 28 * sel + 20, np);
        rfill(ob.host, sizeof(GsDOBJ2)); ((GsDOBJ2 *)ob.host)->tmd = NULL; ((GsDOBJ2 *)ob.host)->coord2 = NULL;
        or_sync_to_emu(ob);
        ev_clear();
        or_call(G("GsLinkObject4"), 3, tb.emu, ob.emu, sel);
        GsLinkObject4((unsigned long)(uintptr_t)tb.host, (GsDOBJ2 *)ob.host, (int)sel);
        bad += or_cmp_ptr("objp->tmd", rd32(ob.emu + 8), ((GsDOBJ2 *)ob.host)->tmd);
        bad += or_cmp_bytes("objp", ob.emu, ob.host, 8);
        bad += or_cmp_bytes("prims", tb.emu + 4 * ptop, w + ptop, 4 * 1900);
        bad += ev_cmp();
        CASE_END(bad);
    }
    return bad;
}

TEST(t_timinfo)
{
    int k, bad = 0;
    for (k = 0; k < 500; k++) {
        OrBuf t, im;
        uint32_t *w;
        GsIMAGE *g;
        or_reset_heaps();
        t = or_alloc(4 * 64);
        im = or_alloc(sizeof(GsIMAGE));
        w = (uint32_t *)t.host;
        rfill(w, 4 * 64);
        if (rnd() & 1) w[0] |= 8; else w[0] &= ~8u;
        w[1] = (w[1] & 0xFFFFFF03u & 0x3u) | ((uint32_t)rr(3, 40) << 2);
        or_sync_to_emu(t);
        g = (GsIMAGE *)im.host;
        rfill(g, sizeof *g); g->pixel = NULL; g->clut = NULL;
        or_sync_to_emu(im);
        or_call(G("GsGetTimInfo"), 2, t.emu, im.emu);
        GsGetTimInfo((unsigned long *)t.host, g);
        bad += or_cmp_bytes("pmode..ph", im.emu, g, 12);
        bad += or_cmp_ptr("pixel", rd32(im.emu + 12), g->pixel);
        bad += or_cmp_bytes("cx..ch", im.emu + 16, &g->cx, 8);
        bad += or_cmp_ptr("clut", rd32(im.emu + 24), g->clut);
        CASE_END(bad);
    }
    return bad;
}

/* OT espelhada: GsOT + tags, limpa pelos dois lados */
typedef struct { OrBuf ot, tags; int n; } MOt;
static MOt mot_new(int len, int offset, int point)
{
    MOt m;
    GsOT *h;
    m.n = 1 << len;
    m.ot = or_alloc(sizeof(GsOT)); m.tags = or_alloc(4u * (uint32_t)m.n);
    h = (GsOT *)m.ot.host;
    h->length = (u_long)len; h->org = (GsOT_TAG *)m.tags.host;
    wr32(m.ot.emu, (uint32_t)len); wr32(m.ot.emu + 4, m.tags.emu);
    or_call(G("GsClearOt"), 3, (uint32_t)offset, (uint32_t)point, m.ot.emu);
    GsClearOt((u_short)offset, (u_short)point, h);
    return m;
}
/* insere primitivas iguais nos dois lados em entradas aleatorias */
static void mot_addprims(MOt *m, int cnt, int allow0)
{
    int i;
    for (i = 0; i < cnt; i++) {
        int nw = rr(1, 6), e = rr(allow0 ? 0 : 1, m->n - 1);
        OrBuf p = or_alloc(4u * (uint32_t)(nw + 1));
        rfill(p.host, 4u * (uint32_t)(nw + 1));
        ((uint8_t *)p.host)[3] = (uint8_t)nw;
        or_sync_to_emu(p);
        or_call(G("AddPrim"), 2, m->tags.emu + 4u * (uint32_t)e, p.emu);
        AddPrim((u_long *)m->tags.host + e, p.host);
    }
}

TEST(t_sortot)
{
    int k, bad = 0;
    for (k = 0; k < 400; k++) {
        int sl = rr(1, 6), dl = rr(2, 8);
        int doff = rr(0, 1000), sidx = rr(0, (1 << dl) - 1);
        MOt s, d;
        uint32_t re;
        GsOT *rh;
        or_reset_heaps();
        s = mot_new(sl, rr(0, 500), doff + sidx);
        d = mot_new(dl, doff, rr(0, 100));
        mot_addprims(&s, rr(0, 20), rnd() % 3 == 0);
        mot_addprims(&d, rr(0, 20), 1);
        re = or_call(G("GsSortOt"), 2, s.ot.emu, d.ot.emu);
        rh = GsSortOt((GsOT *)s.ot.host, (GsOT *)d.ot.host);
        bad += or_cmp_ptr("retorno", re, rh);
        bad += or_cmp_ot("dest", d.tags.emu, d.tags.host, d.n);
        bad += or_cmp_ot("src", s.tags.emu, s.tags.host, s.n);
        bad += or_cmp_bytes("GsOT src", s.ot.emu + 8, (uint8_t *)s.ot.host + 8, 8);
        bad += or_cmp_bytes("GsOT dst", d.ot.emu + 8, (uint8_t *)d.ot.host + 8, 8);
        CASE_END(bad);
    }
    return bad;
}

/* ---- buffers de exibicao ---- */
static void disp_sane(void)
{
    PSDIDX = (short)(rnd() & 1);
    HWD0 = rr(1, 1024); VWD0 = rr(1, 512);
    globs_put();
}

TEST(t_initgraph)
{
    static const int xs[] = {256, 320, 368, 384, 512, 640}, ys[] = {240, 256, 480, 512};
    int k, bad = 0;
    for (k = 0; k < 300; k++) {
        int x = rnd() % 10 ? xs[rr(0, 5)] : rr(1, 0xFFFF), y = rnd() % 10 ? ys[rr(0, 3)] : rr(0, 0xFFFF);
        int im = rnd() % 3 ? rr(0, 0x3F) : rr(0, 0xFFFF), di = rr(0, 1), vm = rnd() % 4 ? rr(0, 1) : rr(0, 0xFFFF);
        int f = k % 3;
        or_reset_heaps();
        globs_rand(); gte_rand();
        emu_vmode = dw_gs_video_mode = rnd() % 4 == 0;
        ev_clear();
        gte_begin();
        if (f == 0) or_call(G("GsInitGraph"), 5, S32(x), S32(y), S32(im), S32(di), S32(vm));
        else if (f == 1) or_call(G("gpu_init"), 5, S32(x), S32(y), S32(im), S32(di), S32(vm));
        else or_call(G("valiable_init"), 2, S32(x), S32(y));
        gte_mid();
        if (f == 0) GsInitGraph((u_short)x, (u_short)y, (u_short)im, (u_short)di, (u_short)vm);
        else if (f == 1) gpu_init((u_short)x, (u_short)y, (u_short)im, (u_short)di, (u_short)vm);
        else valiable_init((u_short)x, (u_short)y);
        bad += globs_cmp() + gte_cmp() + ev_cmp();
        if (bad) printf("    f=%d x=%d y=%d im=%d di=%d vm=%d vmode=%d\n", f, x, y, im, di, vm, dw_gs_video_mode);
        CASE_END(bad);
    }
    return bad;
}

/* sequencia de quadros como o jogo faz: DefDispBuff, Init3D, Orign, SortClear, DrawOt, Swap */
TEST(t_dispbuf)
{
    int k, bad = 0;
    for (k = 0; k < 120; k++) {
        int fr;
        or_reset_heaps();
        globs_rand(); gte_rand();
        emu_vmode = dw_gs_video_mode = 0;
        disp_sane();
        if (k == 1) { PSDCNT = 0xFFFFFFFEu; globs_put(); }  /* volta do contador */
        for (fr = 0; fr < 12; fr++) {
            int f = rr(0, 8), a = rr(0, 1023), b = rr(0, 511), c = rr(0, 1023), d = rr(0, 511);
            MOt o;
            uint32_t re = 0; int rh = 0;
            or_reset_heaps();
            o = mot_new(rr(1, 6), 0, 0);
            if (rnd() % 6 == 0) { PSDGPU = rnd() & 4; globs_put(); }
            if (rnd() % 6 == 0) { GsDISPENV.isrgb24 = (u_char)(rnd() & 1); globs_put(); }
            ev_clear();
            gte_begin();
            switch (f) {
            case 0: or_call(G("GsDefDispBuff"), 4, S32(a), S32(b), S32(c), S32(d)); break;
            case 1: or_call(G("GsSwapDispBuff"), 0); break;
            case 2: re = or_call(G("GsGetActiveBuff"), 0); break;
            case 3: or_call(G("GsSetDrawBuffOffset"), 0); break;
            case 4: or_call(G("GsSetDrawBuffClip"), 0); break;
            case 5: or_call(G("GsSortClear"), 4, S32(a & 255), S32(b & 255), S32(c & 255), o.ot.emu); break;
            case 6: or_call(G("GsDrawOt"), 1, o.ot.emu); break;
            case 7: or_call(G("GsSetOrign"), 2, S32(a - 512), S32(b - 256)); break;
            case 8: or_call(G("GsInit3D"), 0); break;
            }
            gte_mid();
            switch (f) {
            case 0: GsDefDispBuff((u_short)a, (u_short)b, (u_short)c, (u_short)d); break;
            case 1: GsSwapDispBuff(); break;
            case 2: rh = GsGetActiveBuff(); break;
            case 3: GsSetDrawBuffOffset(); break;
            case 4: GsSetDrawBuffClip(); break;
            case 5: GsSortClear((u_char)a, (u_char)b, (u_char)c, (GsOT *)o.ot.host); break;
            case 6: GsDrawOt((GsOT *)o.ot.host); break;
            case 7: GsSetOrign(a - 512, b - 256); break;
            case 8: GsInit3D(); break;
            }
            if ((int)re != rh) { printf("    retorno %d x %d\n", re, rh); bad++; }
            bad += globs_cmp() + gte_cmp() + ev_cmp() + or_cmp_ot("OT", o.tags.emu, o.tags.host, o.n);
            if (bad) { printf("    quadro %d funcao %d\n", fr, f); return bad; }
            total_cases++;
        }
    }
    return bad;
}

int main(int argc, char **argv)
{
    if (argc < 2 || or_init(argv[1])) { fprintf(stderr, "uso: verify_gs_core SLUS_010.32\n"); return 2; }
    or_install_std_hooks();
    dw_libgte_set_exe_ram(or_ram);
    mips_hook(&or_cpu, G("ResetGraph"), hk_reset);
    mips_hook(&or_cpu, G("PutDrawEnv"), hk_putdraw);
    mips_hook(&or_cpu, G("PutDispEnv"), hk_putdisp);
    mips_hook(&or_cpu, G("SetDispMask"), hk_mask);
    mips_hook(&or_cpu, G("DrawOTag"), hk_drawot);
    mips_hook(&or_cpu, G("printf"), hk_printf);
    mips_hook(&or_cpu, G("GetVideoMode"), hk_vmode);
    mips_hook(&or_cpu, G("_patch_gte"), hk_nop);
    dw_gs_trace = host_trace;
    for (strict = 0; strict < 2; strict++) {
    if (strict) {
        mips_hook(&or_cpu, G("MulMatrix0"), hk_mulmatrix0);
        mips_hook(&or_cpu, G("MulMatrix"), hk_mulmatrix);
        mips_hook(&or_cpu, G("SquareRoot0"), hk_sqrt0);
    }
    rs = 0x12345678u + (uint32_t)strict * 0x9E3779B9u;
    printf("verify_gs_core (%s):\n", strict ? "estrito: libgte do oraculo = nossa, sem mascaras"
                                            : "libgte nativa dos dois lados, preenchimento mascarado");
    RUN(t_workbase);
    RUN(t_clearot);
    RUN(t_initcoord);
    RUN(t_mulcoord);
    RUN(t_getlw);
    RUN(t_setlsmatrix);
    RUN(t_setview2);
    RUN(t_setrefview2);
    RUN(t_simple3d);
    RUN(t_flatlight);
    RUN(t_helpers);
    RUN(t_mapmodel);
    RUN(t_linkobject4);
    RUN(t_timinfo);
    RUN(t_sortot);
    RUN(t_initgraph);
    RUN(t_dispbuf);
    }
    printf("\n%d/%d testes divergentes, %ld casos\n", total_bad, total_tests, total_cases);
    return total_bad != 0;
}
