/* libgs verifier (2D primitives): GsSortBoxFill, GsSortPoly, GsSortSprite,
   GsSortFastSprite e _make_packet, contra o codigo original no interpretador.
   uso: verify_gs_2d SLUS_010.32 [casos] */
#include "oracle.h"
#include "../../src/gs/gs_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

PACKET *_make_packet(PACKET *pk, GsOT *ot, u_short pri, int len);

static int ncases = 400;
static int total_bad, total_tests;
#define TEST(name) static int name(void)
#define RUN(t) do { int _b; or_reset_heaps(); _b = t(); total_tests++; \
    printf("  %-28s %s\n", #t, _b ? "DIVERGE" : "OK"); if (_b) total_bad++; } while (0)

static uint32_t G(const char *n) { return or_sym(n); }
static uint32_t rd32(uint32_t a) { uint32_t v; memcpy(&v, or_emu_ptr(a), 4); return v; }

/* xorshift */
static uint32_t rs = 0x2468ACE1u;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static uint32_t rr(uint32_t n) { return rnd() % n; }

#define PKSZ 2048
/* random high byte in the OT entries (GsSortFastSprite adds 5 to it: turns it off) */
static int ot_hi_rand = 1;

/* environment of a case: OT + packet buffer on both sides */
typedef struct Env { OrBuf ot, tags, pk; int n; } Env;

static void env_new(Env *e)
{
    int len = 1 + rr(8), i;
    uint32_t off = rr(4) ? 0 : rr(300);
    GsOT *h;
    e->n = 1 << len;
    e->ot = or_alloc(sizeof(GsOT));
    e->tags = or_alloc(4u * e->n);
    e->pk = or_alloc(PKSZ);
    for (i = 0; i < PKSZ; i++) e->pk.host[i] = (uint8_t)rnd();
    or_sync_to_emu(e->pk);
    h = (GsOT *)e->ot.host;
    h->length = len; h->org = (GsOT_TAG *)e->tags.host; h->offset = off; h->point = 0; h->tag = 0;
    mips_wr32(&or_cpu, e->ot.emu + 0, len); mips_wr32(&or_cpu, e->ot.emu + 4, e->tags.emu);
    mips_wr32(&or_cpu, e->ot.emu + 8, off);
    /* OT chained like ClearOTag (with a random high byte sometimes) */
    for (i = 0; i < e->n; i++) {
        uint32_t hi = (!ot_hi_rand || rr(8)) ? 0 : (rnd() & 0xFF000000u);
        uint32_t he = (i + 1 < e->n) ? (uint32_t)DW_ADDR24(e->tags.host + 4 * (i + 1)) : 0xFFFFFF;
        uint32_t ee = (i + 1 < e->n) ? ((e->tags.emu + 4 * (i + 1)) & 0xFFFFFF) : 0xFFFFFF;
        DW_ST32((uintptr_t)e->tags.host + 4 * i, hi | he);
        mips_wr32(&or_cpu, e->tags.emu + 4 * i, hi | ee);
    }
    /* globais */
    GsOUT_PACKET_P = e->pk.host;
    mips_wr32(&or_cpu, G("GsOUT_PACKET_P"), e->pk.emu);
    GsORGOFSX = (short)(rr(3) ? rr(640) : rnd()); GsORGOFSY = (short)(rr(3) ? rr(480) : rnd());
    memcpy(or_emu_ptr(G("GsORGOFSX")), &GsORGOFSX, 2);
    memcpy(or_emu_ptr(G("GsORGOFSY")), &GsORGOFSY, 2);
    memset(&GsIDMATRIX, 0, sizeof GsIDMATRIX);
    GsIDMATRIX.m[0][0] = GsIDMATRIX.m[1][1] = GsIDMATRIX.m[2][2] = 4096;
    if (!rr(4)) { int a, b; for (a = 0; a < 3; a++) for (b = 0; b < 3; b++) GsIDMATRIX.m[a][b] = (short)(rnd() % 8192 - 4096);
                  GsIDMATRIX.t[0] = rnd(); GsIDMATRIX.t[1] = rnd(); GsIDMATRIX.t[2] = rnd(); }
    memcpy(or_emu_ptr(G("GsIDMATRIX")), &GsIDMATRIX, sizeof GsIDMATRIX);
    /* GTE H (screen distance) */
    G_CTC2(26, rr(4) ? 256 + rr(1024) : rnd() & 0xFFFF);
}

static u_short env_pri(Env *e)
{
    GsOT *h = (GsOT *)e->ot.host;
    return (u_short)(h->offset + rr(e->n));
}

/* compares packets in sequence (translating the link) and the rest of the buffer */
static int env_cmp(Env *e)
{
    int bad = 0;
    uint32_t pos = 0, endp;
    uint8_t *eb = or_emu_ptr(e->pk.emu), *hb = e->pk.host;
    bad += or_cmp_ptr("GsOUT_PACKET_P", rd32(G("GsOUT_PACKET_P")), GsOUT_PACKET_P);
    if (bad) return bad;
    endp = (uint32_t)(GsOUT_PACKET_P - hb);
    while (pos < endp && !bad) {
        uint32_t et, ht, el, hl, hlink, elink;
        memcpy(&et, eb + pos, 4); memcpy(&ht, hb + pos, 4);
        el = et >> 24; hl = ht >> 24;
        elink = et & 0xFFFFFF; hlink = ht & 0xFFFFFF;
        if (el != hl) { printf("    pacote @%u: len %u vs %u\n", pos, el, hl); bad++; break; }
        if (elink != 0xFFFFFF || hlink != 0xFFFFFF) {
            uint32_t t = or_host2emu((void *)(uintptr_t)hlink);
            if (!t || (t & 0xFFFFFF) != elink) { printf("    pacote @%u: link %06X vs %06X\n", pos, elink, hlink); bad++; }
        }
        if (memcmp(eb + pos + 4, hb + pos + 4, 4 * el)) bad += or_cmp_bytes("pacote", e->pk.emu + pos + 4, hb + pos + 4, 4 * el);
        pos += 4 + 4 * el;
    }
    if (!bad && pos < PKSZ) bad += or_cmp_bytes("resto do buffer", e->pk.emu + pos, hb + pos, PKSZ - pos);
    bad += or_cmp_ot("OT", e->tags.emu, e->tags.host, e->n);
    /* high byte of the OT entries */
    {
        int i;
        for (i = 0; i < e->n; i++) if ((rd32(e->tags.emu + 4 * i) >> 24) != (DW_LD32((uintptr_t)e->tags.host + 4 * i) >> 24)) {
            printf("    OT[%d]: byte alto difere\n", i); bad++; break;
        }
    }
    return bad;
}

/* estado do GTE: roda original, guarda, restaura e roda o nosso */
static DwGte gte_pre, gte_emu;
static void gte_save_pre(void) { gte_pre = dw_gte; }
static void gte_after_emu(void) { gte_emu = dw_gte; dw_gte = gte_pre; }
static int gte_cmp(void)
{
    if (memcmp(&gte_emu, &dw_gte, sizeof dw_gte)) {
        int i;
        for (i = 0; i < 32; i++) if (gte_emu.dr[i] != dw_gte.dr[i]) { printf("    GTE dr[%d] %08X vs %08X\n", i, gte_emu.dr[i], dw_gte.dr[i]); break; }
        for (i = 0; i < 32; i++) if (gte_emu.cr[i] != dw_gte.cr[i]) { printf("    GTE cr[%d] %08X vs %08X\n", i, gte_emu.cr[i], dw_gte.cr[i]); break; }
        return 1;
    }
    return 0;
}

static uint32_t rnd_attr(void)
{
    uint32_t a = rnd() & 0x7FFFFFFFu;
    if (rr(2)) a &= ~0x08000000u;          /* half without the "no rotation" bit */
    if (rr(2)) a &= ~0x00C00000u;          /* half without flip */
    if (!rr(12)) a |= 0x80000000u;         /* display off */
    return a;
}

static void rnd_sprite(GsSPRITE *s)
{
    uint8_t *b = (uint8_t *)s;
    int i;
    for (i = 0; i < (int)sizeof *s; i++) b[i] = (uint8_t)rnd();
    s->attribute = rnd_attr();
    if (rr(2)) { s->x = (short)(rr(640) - 160); s->y = (short)(rr(480) - 120); }
    s->w = rr(16) ? (rr(2) ? 1 + rr(300) : (u_short)rnd()) : 0;
    s->h = rr(16) ? (rr(2) ? 1 + rr(300) : (u_short)rnd()) : 0;
    if (rr(2)) { s->mx = (short)(rr(2) ? s->w / 2 : rr(64)); s->my = (short)(rr(2) ? s->h / 2 : rr(64)); }
    switch (rr(4)) {
    case 0: case 1: s->scalex = s->scaley = 0x1000; break;
    case 2: s->scalex = (short)(rr(0x6000) - 0x3000); s->scaley = (short)(rr(0x6000) - 0x3000); break;
    default: break;                         /* aleatorio */
    }
    switch (rr(4)) {
    case 0: case 1: s->rotate = 0; break;
    case 2: s->rotate = (long)(rnd() % (360 * 4096 * 4)) - 360 * 4096 * 2; break;
    default: s->rotate = (long)rnd(); break;
    }
}

TEST(t_make_packet)
{
    int bad = 0, c, k;
    for (c = 0; c < ncases && !bad; c++) {
        Env e;
        or_reset_heaps(); env_new(&e);
        for (k = 1 + rr(6); k > 0; k--) {
            u_short pri = env_pri(&e);
            int len = rr(20) ? 1 + rr(16) : 256 + rr(16);
            uint32_t r = or_call(G("_make_packet"), 4, rd32(G("GsOUT_PACKET_P")), e.ot.emu, (uint32_t)pri, (uint32_t)len);
            mips_wr32(&or_cpu, G("GsOUT_PACKET_P"), r);
            GsOUT_PACKET_P = _make_packet(GsOUT_PACKET_P, (GsOT *)e.ot.host, pri, len);
            if (or_cmp_ptr("retorno", r, GsOUT_PACKET_P)) { bad++; break; }
            /* so as not to overflow the buffer */
            if (GsOUT_PACKET_P - e.pk.host > PKSZ - 1100) break;
        }
        if (!bad) bad += env_cmp(&e);
    }
    return bad;
}

/* runs n calls of a function with objects generated by gen */
typedef void (*HostFn)(void *, GsOT *, u_short);
static int run_fn(const char *sym, HostFn fn, void (*gen)(uint8_t *), int objsz, int maxpk, int gte)
{
    int bad = 0, c, k;
    for (c = 0; c < ncases && !bad; c++) {
        Env e;
        or_reset_heaps(); env_new(&e);
        for (k = 1 + rr(8); k > 0 && !bad; k--) {
            uint8_t tmp[64];
            OrBuf o;
            u_short pri = env_pri(&e);
            if (GsOUT_PACKET_P - e.pk.host > PKSZ - maxpk) break;
            gen(tmp);
            o = or_alloc_copy(tmp, objsz);
            if (gte) gte_save_pre();
            or_call(G(sym), 3, o.emu, e.ot.emu, (uint32_t)pri);
            if (gte) gte_after_emu();
            fn(o.host, (GsOT *)e.ot.host, pri);
            if (gte) bad += gte_cmp();
            bad += or_cmp_bytes("objeto", o.emu, o.host, objsz);
            bad += or_cmp_ptr("GsOUT_PACKET_P", rd32(G("GsOUT_PACKET_P")), GsOUT_PACKET_P);
        }
        if (!bad) bad += env_cmp(&e);
        if (bad) printf("    (caso %d)\n", c);
    }
    return bad;
}

static void gen_boxf(uint8_t *b)
{
    GsBOXF *x = (GsBOXF *)b;
    int i;
    for (i = 0; i < (int)sizeof *x; i++) b[i] = (uint8_t)rnd();
    x->attribute = rnd_attr();
}
static void gen_sprite(uint8_t *b) { rnd_sprite((GsSPRITE *)b); }
static void gen_poly(uint8_t *b)
{
    int i;
    for (i = 0; i < 64; i++) b[i] = (uint8_t)rnd();
    b[7] = 0x20 | (rnd() & 0x1F);
}

static void h_box(void *p, GsOT *o, u_short pri) { GsSortBoxFill(p, o, pri); }
static void h_poly(void *p, GsOT *o, u_short pri) { GsSortPoly(p, o, pri); }
static void h_spr(void *p, GsOT *o, u_short pri) { GsSortSprite(p, o, pri); }
static void h_fspr(void *p, GsOT *o, u_short pri) { GsSortFastSprite(p, o, pri); }

TEST(t_boxfill)    { return run_fn("GsSortBoxFill", h_box, gen_boxf, sizeof(GsBOXF), 32, 0); }
TEST(t_poly)       { return run_fn("GsSortPoly", h_poly, gen_poly, 64, 64, 0); }
TEST(t_sprite)     { return run_fn("GsSortSprite", h_spr, gen_sprite, sizeof(GsSPRITE), 48, 1); }
TEST(t_fastsprite) { ot_hi_rand = 0; return run_fn("GsSortFastSprite", h_fspr, gen_sprite, sizeof(GsSPRITE), 32, 0); }

int main(int argc, char **argv)
{
    if (argc < 2 || or_init(argv[1])) { fprintf(stderr, "uso: verify_gs_2d SLUS_010.32 [casos]\n"); return 2; }
    if (argc > 2) ncases = atoi(argv[2]);
    if (getenv("DW_CASES")) ncases = atoi(getenv("DW_CASES"));
    or_install_std_hooks();
    printf("verify_gs_2d (%d casos/funcao):\n", ncases);
    RUN(t_make_packet);
    RUN(t_boxfill);
    RUN(t_poly);
    RUN(t_sprite);
    RUN(t_fastsprite);
    printf("\n%d/%d testes divergentes\n", total_bad, total_tests);
    return total_bad != 0;
}
