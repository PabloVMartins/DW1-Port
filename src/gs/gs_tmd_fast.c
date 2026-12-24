/* libgs: "fast" TMD drawing routines (no subdivision) called by GsSortObject4J.
   Each mirrors the original assembly (address given): same GTE command order,
   same writes to the packet (including those made before a late discard) and same
   OT insertion. Checked by tools/oracle/verify_gs_tmd.c.

   Conventions: p = current primitive (fixed stride per type), pk = output packet.
   "N" variants (no light) do not receive the normals table. */
#include "gs_internal.h"

/* GTE commands (25-bit word) */
#define C_RTPS  0x0180001
#define C_RTPT  0x0280030
#define C_NCLIP 0x1400006
#define C_AVSZ3 0x158002D
#define C_AVSZ4 0x168002E
#define C_NCCS  0x108041B
#define C_NCCT  0x118043F
/* GTE registers */
#define R_RGBC 6
#define R_OTZ  7
#define R_SXY0 12
#define R_SXY1 13
#define R_SXY2 14
#define R_RGB0 20
#define R_RGB1 21
#define R_RGB2 22
#define R_MAC0 24
#define R_FLAG 31

#define LW(p, o)  DW_LD32((uintptr_t)(p) + (o))
#define LHU(p, o) DW_LD16((uintptr_t)(p) + (o))
#define LB(p, o)  ((uint32_t)(int32_t)(int8_t)DW_LD8((uintptr_t)(p) + (o)))
#define SW(pk, o, v) DW_ST32((uintptr_t)(pk) + (o), (uint32_t)(v))
#define SWC2(pk, o, r) do { if ((r) >= 12 && (r) <= 14) dw_pgxp_st((uintptr_t)(pk) + (o), (r)); else SW(pk, o, G_MFC2(r)); } while (0)

/* loads the index vector idx (8-byte SVECTOR) into V0/V1/V2 (reg = 0, 2, 4) */
static inline void ldv(int reg, const void *tab, uint32_t idx)
{
    uintptr_t a = (uintptr_t)tab + idx * 8u;
    dw_gte_ldv(reg, a);
    G_MTC2(reg + 1, DW_LD32(a + 4));
}

static inline int flag_neg(void) { return (int32_t)G_CFC2(R_FLAG) < 0; }
/* Seen from behind? The game tests it in whole pixels and, in quads, only on the first half: a
   polygon seen almost from the side, or a bent quad, disappears and leaves a hole. With precise
   geometry the test uses the exact positions, and a quad goes only if both halves are turned away. */
static int quad_front;
static inline int precise_area(double *a) { return dw_pgxp_draw && dw_gs_model && dw_gte_area(a); }
static inline int nclip_ok(void)
{
    double a;
    G_CMD(C_NCLIP);
    return precise_area(&a) ? a > 0 : (int32_t)G_MFC2(R_MAC0) > 0;
}
/* quads: after NCLIP (first half) and after the projection of the 4th vertex (second half) */
static inline int quad_behind1(void)
{
    double a;
    int front = (int32_t)G_MFC2(R_MAC0) > 0;
    quad_front = 1;
    if (!precise_area(&a)) return !front;
    quad_front = a > 0;
    return 0;
}
static inline int quad_behind2(void)
{
    double a;
    if (quad_front) return 0;
    return !precise_area(&a) || a >= 0;   /* opposite winding */
}
static inline uint32_t ton25(void) { return (uint32_t)GsTON << 25; }
/* packet code from the mode byte (lb, signed) and GsTON */
static inline uint32_t code_hi(const void *p) { return (LB(p, 3) | (uint32_t)GsTON << 1) << 24; }
static inline uint32_t code_hi_odd(const void *p) { return ((LB(p, 3) | (uint32_t)GsTON << 1) >> 1) << 25; }
static inline uint32_t code_gnl(const void *p) { return (((uint32_t)GsTON << 1) | (LB(p, 3) & 2)) << 24; }

/* inserts the packet into the OT: index = ((otz - offset) >> shift) & 0xFFFF */
static inline void ot_link(GsOT *ot, uint32_t otz, int shift, void *pk, uint32_t len)
{
    uint32_t idx = ((otz - (uint32_t)ot->offset) >> (shift & 31)) & 0xFFFF;
    uintptr_t e = (uintptr_t)ot->org + idx * 4u;
    uint32_t t = DW_LD32(e);
    SW(pk, 0, (len << 24) | (t & 0xFFFFFF));
    DW_ST32(e, (t & 0xFF000000u) | DW_LINK(pk));
}

/* ---------------- no texture ---------------- */

/* 0x8009BFB4 */
PACKET *GsTMDfastF3L(u_long *prim, SVECTOR *vert, SVECTOR *norm, PACKET *pk, int n,
                     int shift, GsOT *ot, u_long *scratch)
{
    u_char *p = (u_char *)prim;
    uint32_t c, w2, w3, otz, nidx;
    for (c = (uint32_t)n; c; c--) {
        w2 = LW(p, 8); w3 = LW(p, 12);
        ldv(0, vert, w2 >> 16); ldv(2, vert, w3 & 0xFFFF); ldv(4, vert, w3 >> 16);
        G_CMD(C_RTPT);
        nidx = w2 & 0xFFFF;
        G_MTC2(R_RGBC, LW(p, 4) | ton25());
        p += 16;
        if (flag_neg() || !nclip_ok()) continue;
        G_CMD(C_AVSZ3);
        ldv(0, norm, nidx);
        otz = G_MFC2(R_OTZ);
        G_CMD(C_NCCS);
        ot_link(ot, otz, shift, pk, 4);
        SWC2(pk, 8, R_SXY0); SWC2(pk, 12, R_SXY1); SWC2(pk, 16, R_SXY2);
        SWC2(pk, 4, R_RGB2);
        pk += 20;
    }
    return pk;
}

/* 0x8009C0FC */
PACKET *GsTMDfastNF4(u_long *prim, SVECTOR *vert, PACKET *pk, int n, int shift, GsOT *ot,
                     u_long *scratch)
{
    u_char *p = (u_char *)prim;
    uint32_t c, w2, v3, otz;
    for (c = (uint32_t)n; c; c--) {
        w2 = LW(p, 8);
        ldv(0, vert, w2 & 0xFFFF); ldv(2, vert, w2 >> 16); ldv(4, vert, LHU(p, 12));
        G_CMD(C_RTPT);
        G_MTC2(R_RGB2, LW(p, 4) | ton25());
        v3 = LHU(p, 14);
        p += 16;
        if (flag_neg()) continue;
        G_CMD(C_NCLIP);
        ldv(0, vert, v3);
        if (quad_behind1()) continue;
        SWC2(pk, 4, R_RGB2);
        SWC2(pk, 8, R_SXY0); SWC2(pk, 12, R_SXY1); SWC2(pk, 16, R_SXY2);
        G_CMD(C_RTPS);
        if (flag_neg() || quad_behind2()) continue;
        G_CMD(C_AVSZ4);
        otz = G_MFC2(R_OTZ);
        SWC2(pk, 20, R_SXY2);
        ot_link(ot, otz, shift, pk, 5);
        pk += 24;
    }
    return pk;
}

/* 0x8009C264 */
PACKET *GsTMDfastF4NL(u_long *prim, SVECTOR *vert, SVECTOR *norm, PACKET *pk, int n,
                      int shift, GsOT *ot, u_long *scratch)
{
    u_char *p = (u_char *)prim;
    uint32_t c, w3, v3, otz;
    for (c = (uint32_t)n; c; c--) {
        w3 = LW(p, 12);
        ldv(0, vert, LHU(p, 10)); ldv(2, vert, w3 & 0xFFFF); ldv(4, vert, w3 >> 16);
        G_CMD(C_RTPT);
        G_MTC2(R_RGB2, LW(p, 4) | ton25());
        v3 = LHU(p, 16);
        p += 20;
        if (flag_neg()) continue;
        G_CMD(C_NCLIP);
        ldv(0, vert, v3);
        if (quad_behind1()) continue;
        SWC2(pk, 4, R_RGB2);
        SWC2(pk, 8, R_SXY0); SWC2(pk, 12, R_SXY1); SWC2(pk, 16, R_SXY2);
        G_CMD(C_RTPS);
        if (flag_neg() || quad_behind2()) continue;
        G_CMD(C_AVSZ4);
        otz = G_MFC2(R_OTZ);
        SWC2(pk, 20, R_SXY2);
        ot_link(ot, otz, shift, pk, 5);
        pk += 24;
    }
    return pk;
}

/* 0x8009C3D0 */
PACKET *GsTMDfastF4L(u_long *prim, SVECTOR *vert, SVECTOR *norm, PACKET *pk, int n,
                     int shift, GsOT *ot, u_long *scratch)
{
    u_char *p = (u_char *)prim;
    uint32_t c, w2, w3, v3, nidx, otz;
    for (c = (uint32_t)n; c; c--) {
        w2 = LW(p, 8); w3 = LW(p, 12);
        ldv(0, vert, w2 >> 16); ldv(2, vert, w3 & 0xFFFF); ldv(4, vert, w3 >> 16);
        G_CMD(C_RTPT);
        nidx = w2 & 0xFFFF;
        v3 = LHU(p, 16);
        G_MTC2(R_RGBC, LW(p, 4) | ton25());
        p += 20;
        if (flag_neg()) continue;
        G_CMD(C_NCLIP);
        ldv(0, vert, v3);
        if (quad_behind1()) continue;
        SWC2(pk, 8, R_SXY0); SWC2(pk, 12, R_SXY1); SWC2(pk, 16, R_SXY2);
        G_CMD(C_RTPS);
        if (flag_neg() || quad_behind2()) continue;
        G_CMD(C_AVSZ4);
        ldv(0, norm, nidx);
        otz = G_MFC2(R_OTZ);
        G_CMD(C_NCCS);
        ot_link(ot, otz, shift, pk, 5);
        SWC2(pk, 20, R_SXY2);
        SWC2(pk, 4, R_RGB2);
        pk += 24;
    }
    return pk;
}

/* 0x8009C548 */
PACKET *GsTMDfastG3L(u_long *prim, SVECTOR *vert, SVECTOR *norm, PACKET *pk, int n,
                     int shift, GsOT *ot, u_long *scratch)
{
    int front;
    u_char *p = (u_char *)prim;
    uint32_t c, w2, w3, w4, otz;
    for (c = (uint32_t)n; c; c--) {
        w2 = LW(p, 8); w3 = LW(p, 12); w4 = LW(p, 16);
        ldv(0, vert, w2 >> 16); ldv(2, vert, w3 >> 16); ldv(4, vert, w4 >> 16);
        G_CMD(C_RTPT);
        if (flag_neg()) { p += 20; continue; }
        front = nclip_ok();
        G_MTC2(R_RGBC, LW(p, 4) | ton25());
        if (!front) { p += 20; continue; }
        G_CMD(C_AVSZ3);
        ldv(0, norm, w2 & 0xFFFF); ldv(2, norm, w3 & 0xFFFF); ldv(4, norm, w4 & 0xFFFF);
        otz = G_MFC2(R_OTZ);
        G_CMD(C_NCCT);
        p += 20;
        ot_link(ot, otz, shift, pk, 6);
        SWC2(pk, 8, R_SXY0); SWC2(pk, 16, R_SXY1); SWC2(pk, 24, R_SXY2);
        SWC2(pk, 4, R_RGB0); SWC2(pk, 12, R_RGB1); SWC2(pk, 20, R_RGB2);
        pk += 28;
    }
    return pk;
}

/* 0x8009C6D8 */
PACKET *GsTMDfastG4L(u_long *prim, SVECTOR *vert, SVECTOR *norm, PACKET *pk, int n,
                     int shift, GsOT *ot, u_long *scratch)
{
    u_char *p = (u_char *)prim;
    uint32_t c, w2, w3, w4, w5, otz;
    for (c = (uint32_t)n; c; c--) {
        w2 = LW(p, 8); w3 = LW(p, 12); w4 = LW(p, 16);
        ldv(0, vert, w2 >> 16); ldv(2, vert, w3 >> 16); ldv(4, vert, w4 >> 16);
        G_CMD(C_RTPT);
        w5 = LW(p, 20);
        if (flag_neg()) { p += 24; continue; }
        G_CMD(C_NCLIP);
        ldv(0, vert, w5 >> 16);
        if (quad_behind1()) { p += 24; continue; }
        SWC2(pk, 8, R_SXY0); SWC2(pk, 16, R_SXY1); SWC2(pk, 24, R_SXY2);
        G_CMD(C_RTPS);
        G_MTC2(R_RGBC, LW(p, 4) | ton25());
        ldv(2, norm, w3 & 0xFFFF); ldv(4, norm, w4 & 0xFFFF);
        if (flag_neg() || quad_behind2()) { p += 24; continue; }
        G_CMD(C_AVSZ4);
        ldv(0, norm, w5 & 0xFFFF);
        otz = G_MFC2(R_OTZ);
        G_CMD(C_NCCS);
        SWC2(pk, 28, R_RGB2);
        ldv(0, norm, w2 & 0xFFFF);
        G_CMD(C_NCCT);
        p += 24;
        ot_link(ot, otz, shift, pk, 8);
        SWC2(pk, 32, R_SXY2);
        SWC2(pk, 4, R_RGB0); SWC2(pk, 12, R_RGB1); SWC2(pk, 20, R_RGB2);
        pk += 36;
    }
    return pk;
}

/* ---------------- texturizadas, triangulos ---------------- */

/* 0x8009C8B8 */
PACKET *GsTMDfastTNF3(u_long *prim, SVECTOR *vert, PACKET *pk, int n, int shift, GsOT *ot,
                      u_long *scratch)
{
    u_char *p = (u_char *)prim;
    uint32_t c, w5, otz;
    for (c = (uint32_t)n; c; c--) {
        w5 = LW(p, 20);
        ldv(0, vert, w5 & 0xFFFF); ldv(2, vert, w5 >> 16); ldv(4, vert, LHU(p, 24));
        G_CMD(C_RTPT);
        G_MTC2(R_RGB2, code_hi_odd(p) | (LW(p, 16) & 0xFFFFFF));
        SW(pk, 12, LW(p, 4)); SW(pk, 20, LW(p, 8)); SW(pk, 28, LW(p, 12));
        p += 28;
        if (flag_neg() || !nclip_ok()) continue;
        G_CMD(C_AVSZ3);
        otz = G_MFC2(R_OTZ);
        ot_link(ot, otz, shift, pk, 7);
        SWC2(pk, 4, R_RGB2);
        SWC2(pk, 8, R_SXY0); SWC2(pk, 16, R_SXY1); SWC2(pk, 24, R_SXY2);
        pk += 32;
    }
    return pk;
}

/* 0x8009CA24 */
PACKET *GsTMDfastTF3NL(u_long *prim, SVECTOR *vert, SVECTOR *norm, PACKET *pk, int n,
                       int shift, GsOT *ot, u_long *scratch)
{
    u_char *p = (u_char *)prim;
    uint32_t c, w5, otz;
    for (c = (uint32_t)n; c; c--) {
        w5 = LW(p, 20);
        ldv(0, vert, LHU(p, 18)); ldv(2, vert, w5 & 0xFFFF); ldv(4, vert, w5 >> 16);
        G_CMD(C_RTPT);
        SW(pk, 12, LW(p, 4)); SW(pk, 20, LW(p, 8)); SW(pk, 28, LW(p, 12));
        SW(pk, 4, 0x808080 | code_hi(p));
        p += 24;
        if (flag_neg() || !nclip_ok()) continue;
        G_CMD(C_AVSZ3);
        otz = G_MFC2(R_OTZ);
        ot_link(ot, otz, shift, pk, 7);
        SWC2(pk, 8, R_SXY0); SWC2(pk, 16, R_SXY1); SWC2(pk, 24, R_SXY2);
        pk += 32;
    }
    return pk;
}

/* 0x8009CB88 */
PACKET *GsTMDfastTF3L(u_long *prim, SVECTOR *vert, SVECTOR *norm, PACKET *pk, int n,
                      int shift, GsOT *ot, u_long *scratch)
{
    u_char *p = (u_char *)prim;
    uint32_t c, w4, w5, nidx, otz;
    for (c = (uint32_t)n; c; c--) {
        w4 = LW(p, 16); w5 = LW(p, 20);
        ldv(0, vert, w4 >> 16); ldv(2, vert, w5 & 0xFFFF); ldv(4, vert, w5 >> 16);
        G_CMD(C_RTPT);
        nidx = w4 & 0xFFFF;
        G_MTC2(R_RGBC, 0x808080 | code_hi(p));
        SW(pk, 12, LW(p, 4)); SW(pk, 20, LW(p, 8)); SW(pk, 28, LW(p, 12));
        p += 24;
        if (flag_neg() || !nclip_ok()) continue;
        G_CMD(C_AVSZ3);
        ldv(0, norm, nidx);
        otz = G_MFC2(R_OTZ);
        G_CMD(C_NCCS);
        ot_link(ot, otz, shift, pk, 7);
        SWC2(pk, 8, R_SXY0); SWC2(pk, 16, R_SXY1); SWC2(pk, 24, R_SXY2);
        SWC2(pk, 4, R_RGB2);
        pk += 32;
    }
    return pk;
}

/* ---------------- texturizadas, quadrilateros ---------------- */

/* copies the 4 UV words of primitive q into POLY_FT4/GT4 (stride st between them) */
static inline void copy_uv4(void *pk, const void *q, int base, int st)
{
    SW(pk, base, LW(q, 4)); SW(pk, base + st, LW(q, 8));
    SW(pk, base + 2 * st, LW(q, 12)); SW(pk, base + 3 * st, LW(q, 16));
}

/* 0x8009CCF8 */
PACKET *GsTMDfastTNF4(u_long *prim, SVECTOR *vert, PACKET *pk, int n, int shift, GsOT *ot,
                      u_long *scratch)
{
    u_char *p = (u_char *)prim, *q;
    uint32_t c, w6, v3, otz;
    for (c = (uint32_t)n; c; c--) {
        w6 = LW(p, 24);
        ldv(0, vert, w6 & 0xFFFF); ldv(2, vert, w6 >> 16); ldv(4, vert, LHU(p, 28));
        G_CMD(C_RTPT);
        v3 = LHU(p, 30);
        SW(pk, 4, code_hi_odd(p) | (LW(p, 20) & 0xFFFFFF));
        q = p; p += 32;
        if (flag_neg()) continue;
        G_CMD(C_NCLIP);
        ldv(0, vert, v3);
        if (quad_behind1()) continue;
        SWC2(pk, 8, R_SXY0); SWC2(pk, 16, R_SXY1); SWC2(pk, 24, R_SXY2);
        G_CMD(C_RTPS);
        copy_uv4(pk, q, 12, 8);
        if (flag_neg() || quad_behind2()) continue;
        G_CMD(C_AVSZ4);
        otz = G_MFC2(R_OTZ);
        SWC2(pk, 32, R_SXY2);
        ot_link(ot, otz, shift, pk, 9);
        pk += 40;
    }
    return pk;
}

/* 0x8009CE98 */
PACKET *GsTMDfastTF4NL(u_long *prim, SVECTOR *vert, SVECTOR *norm, PACKET *pk, int n,
                       int shift, GsOT *ot, u_long *scratch)
{
    u_char *p = (u_char *)prim, *q;
    uint32_t c, w6, v3, otz;
    for (c = (uint32_t)n; c; c--) {
        w6 = LW(p, 24);
        ldv(0, vert, LHU(p, 22)); ldv(2, vert, w6 & 0xFFFF); ldv(4, vert, w6 >> 16);
        G_CMD(C_RTPT);
        v3 = LHU(p, 28);
        q = p; p += 32;
        if (flag_neg()) continue;
        G_CMD(C_NCLIP);
        ldv(0, vert, v3);
        if (quad_behind1()) continue;
        SWC2(pk, 8, R_SXY0); SWC2(pk, 16, R_SXY1); SWC2(pk, 24, R_SXY2);
        G_CMD(C_RTPS);
        copy_uv4(pk, q, 12, 8);
        SW(pk, 4, code_hi(q) | 0x808080);
        if (flag_neg() || quad_behind2()) continue;
        G_CMD(C_AVSZ4);
        otz = G_MFC2(R_OTZ);
        SWC2(pk, 32, R_SXY2);
        ot_link(ot, otz, shift, pk, 9);
        pk += 40;
    }
    return pk;
}

/* 0x8009D034 */
PACKET *GsTMDfastTF4L(u_long *prim, SVECTOR *vert, SVECTOR *norm, PACKET *pk, int n,
                      int shift, GsOT *ot, u_long *scratch)
{
    u_char *p = (u_char *)prim, *q;
    uint32_t c, w5, w6, v3, nidx, otz;
    for (c = (uint32_t)n; c; c--) {
        w5 = LW(p, 20); w6 = LW(p, 24);
        ldv(0, vert, w5 >> 16); ldv(2, vert, w6 & 0xFFFF); ldv(4, vert, w6 >> 16);
        G_CMD(C_RTPT);
        G_MTC2(R_RGBC, code_hi(p) | 0x808080);
        nidx = w5 & 0xFFFF;
        v3 = LHU(p, 28);
        q = p; p += 32;
        if (flag_neg()) continue;
        G_CMD(C_NCLIP);
        ldv(0, vert, v3);
        if (quad_behind1()) continue;
        SWC2(pk, 8, R_SXY0); SWC2(pk, 16, R_SXY1); SWC2(pk, 24, R_SXY2);
        G_CMD(C_RTPS);
        copy_uv4(pk, q, 12, 8);
        if (flag_neg() || quad_behind2()) continue;
        G_CMD(C_AVSZ4);
        ldv(0, norm, nidx);
        otz = G_MFC2(R_OTZ);
        G_CMD(C_NCCS);
        ot_link(ot, otz, shift, pk, 9);
        SWC2(pk, 32, R_SXY2);
        SWC2(pk, 4, R_RGB2);
        pk += 40;
    }
    return pk;
}

/* ---------------- texturizadas gouraud, triangulos ---------------- */

/* 0x8009D1E0 */
PACKET *GsTMDfastTNG3(u_long *prim, SVECTOR *vert, PACKET *pk, int n, int shift, GsOT *ot,
                      u_long *scratch)
{
    u_char *p = (u_char *)prim;
    uint32_t c, w7, otz;
    for (c = (uint32_t)n; c; c--) {
        w7 = LW(p, 28);
        ldv(0, vert, w7 & 0xFFFF); ldv(2, vert, w7 >> 16); ldv(4, vert, LHU(p, 32));
        G_CMD(C_RTPT);
        G_MTC2(R_RGB0, code_hi_odd(p) | (LW(p, 16) & 0xFFFFFF));
        G_MTC2(R_RGB1, LW(p, 20));
        G_MTC2(R_RGB2, LW(p, 24));
        SW(pk, 12, LW(p, 4)); SW(pk, 24, LW(p, 8)); SW(pk, 36, LW(p, 12));
        p += 36;
        if (flag_neg() || !nclip_ok()) continue;
        G_CMD(C_AVSZ3);
        otz = G_MFC2(R_OTZ);
        SWC2(pk, 8, R_SXY0); SWC2(pk, 20, R_SXY1); SWC2(pk, 32, R_SXY2);
        SWC2(pk, 4, R_RGB0); SWC2(pk, 16, R_RGB1); SWC2(pk, 28, R_RGB2);
        ot_link(ot, otz, shift, pk, 9);
        pk += 40;
    }
    return pk;
}

/* 0x8009D358 */
PACKET *GsTMDfastTG3NL(u_long *prim, SVECTOR *vert, SVECTOR *norm, PACKET *pk, int n,
                       int shift, GsOT *ot, u_long *scratch)
{
    u_char *p = (u_char *)prim;
    uint32_t c, otz;
    for (c = (uint32_t)n; c; c--) {
        ldv(0, vert, LHU(p, 18)); ldv(2, vert, LHU(p, 22)); ldv(4, vert, LHU(p, 26));
        G_CMD(C_RTPT);
        /* the UV words go through the GTE's RGB FIFO (side effect of the original) */
        G_MTC2(R_RGB0, LW(p, 4)); G_MTC2(R_RGB1, LW(p, 8)); G_MTC2(R_RGB2, LW(p, 12));
        SW(pk, 4, 0x25808080u | code_gnl(p));
        p += 28;
        if (flag_neg() || !nclip_ok()) continue;
        G_CMD(C_AVSZ3);
        otz = G_MFC2(R_OTZ);
        SWC2(pk, 12, R_RGB0); SWC2(pk, 20, R_RGB1); SWC2(pk, 28, R_RGB2);
        SWC2(pk, 8, R_SXY0); SWC2(pk, 16, R_SXY1); SWC2(pk, 24, R_SXY2);
        ot_link(ot, otz, shift, pk, 7);
        pk += 32;
    }
    return pk;
}

/* 0x8009D4B4 */
PACKET *GsTMDfastTG3L(u_long *prim, SVECTOR *vert, SVECTOR *norm, PACKET *pk, int n,
                      int shift, GsOT *ot, u_long *scratch)
{
    u_char *p = (u_char *)prim;
    uint32_t c, w4, w5, w6, otz;
    for (c = (uint32_t)n; c; c--, p += 28) {
        w4 = LW(p, 16); w5 = LW(p, 20); w6 = LW(p, 24);
        ldv(0, vert, w4 >> 16); ldv(2, vert, w5 >> 16); ldv(4, vert, w6 >> 16);
        G_CMD(C_RTPT);
        G_MTC2(R_RGBC, code_hi(p) | 0x808080);
        if (flag_neg() || !nclip_ok()) continue;
        G_CMD(C_AVSZ3);
        ldv(0, norm, w4 & 0xFFFF); ldv(2, norm, w5 & 0xFFFF); ldv(4, norm, w6 & 0xFFFF);
        otz = G_MFC2(R_OTZ);
        G_CMD(C_NCCT);
        ot_link(ot, otz, shift, pk, 9);
        SW(pk, 12, LW(p, 4)); SW(pk, 24, LW(p, 8)); SW(pk, 36, LW(p, 12));
        SWC2(pk, 8, R_SXY0); SWC2(pk, 20, R_SXY1); SWC2(pk, 32, R_SXY2);
        SWC2(pk, 4, R_RGB0); SWC2(pk, 16, R_RGB1); SWC2(pk, 28, R_RGB2);
        pk += 40;
    }
    return pk;
}

/* ---------------- texturizadas gouraud, quadrilateros ---------------- */

/* 0x8009D668 */
PACKET *GsTMDfastTNG4(u_long *prim, SVECTOR *vert, PACKET *pk, int n, int shift, GsOT *ot,
                      u_long *scratch)
{
    u_char *p = (u_char *)prim, *q;
    uint32_t c, w9, v3, otz;
    for (c = (uint32_t)n; c; c--) {
        w9 = LW(p, 36);
        ldv(0, vert, w9 & 0xFFFF); ldv(2, vert, w9 >> 16); ldv(4, vert, LHU(p, 40));
        G_CMD(C_RTPT);
        G_MTC2(R_RGB0, code_hi_odd(p) | (LW(p, 20) & 0xFFFFFF));
        G_MTC2(R_RGB1, LW(p, 24));
        G_MTC2(R_RGB2, LW(p, 28));
        G_MTC2(R_RGBC, LW(p, 32));
        v3 = LHU(p, 42);
        q = p; p += 44;
        if (flag_neg()) continue;
        G_CMD(C_NCLIP);
        ldv(0, vert, v3);
        if (quad_behind1()) continue;
        SWC2(pk, 8, R_SXY0); SWC2(pk, 20, R_SXY1); SWC2(pk, 32, R_SXY2);
        G_CMD(C_RTPS);
        if (flag_neg() || quad_behind2()) continue;
        G_CMD(C_AVSZ4);
        copy_uv4(pk, q, 12, 12);
        otz = G_MFC2(R_OTZ);
        SWC2(pk, 44, R_SXY2);
        SWC2(pk, 4, R_RGB0); SWC2(pk, 16, R_RGB1); SWC2(pk, 28, R_RGB2); SWC2(pk, 40, R_RGBC);
        ot_link(ot, otz, shift, pk, 12);
        pk += 52;
    }
    return pk;
}

/* 0x8009D824 */
PACKET *GsTMDfastTG4NL(u_long *prim, SVECTOR *vert, SVECTOR *norm, PACKET *pk, int n,
                       int shift, GsOT *ot, u_long *scratch)
{
    u_char *p = (u_char *)prim, *q;
    uint32_t c, v3, otz;
    for (c = (uint32_t)n; c; c--) {
        ldv(0, vert, LHU(p, 22)); ldv(2, vert, LHU(p, 26)); ldv(4, vert, LHU(p, 30));
        G_CMD(C_RTPT);
        v3 = LHU(p, 34);
        q = p; p += 36;
        if (flag_neg()) continue;
        G_CMD(C_NCLIP);
        ldv(0, vert, v3);
        if (quad_behind1()) continue;
        SWC2(pk, 8, R_SXY0); SWC2(pk, 16, R_SXY1); SWC2(pk, 24, R_SXY2);
        G_CMD(C_RTPS);
        SW(pk, 4, code_gnl(q) | 0x2D808080u);
        if (flag_neg() || quad_behind2()) continue;
        G_CMD(C_AVSZ4);
        copy_uv4(pk, q, 12, 8);
        otz = G_MFC2(R_OTZ);
        SWC2(pk, 32, R_SXY2);
        ot_link(ot, otz, shift, pk, 9);
        pk += 40;
    }
    return pk;
}

/* 0x8009D9BC */
PACKET *GsTMDfastTG4L(u_long *prim, SVECTOR *vert, SVECTOR *norm, PACKET *pk, int n,
                      int shift, GsOT *ot, u_long *scratch)
{
    u_char *p = (u_char *)prim;
    uint32_t c, w5, w6, w7, w8, otz;
    for (c = (uint32_t)n; c; c--, p += 36) {
        w5 = LW(p, 20); w6 = LW(p, 24); w7 = LW(p, 28);
        ldv(0, vert, w5 >> 16); ldv(2, vert, w6 >> 16); ldv(4, vert, w7 >> 16);
        G_CMD(C_RTPT);
        G_MTC2(R_RGBC, code_hi(p) | 0x808080);
        w8 = LW(p, 32);
        if (flag_neg()) continue;
        G_CMD(C_NCLIP);
        ldv(0, vert, w8 >> 16);
        if (quad_behind1()) continue;
        SWC2(pk, 8, R_SXY0); SWC2(pk, 20, R_SXY1); SWC2(pk, 32, R_SXY2);
        G_CMD(C_RTPS);
        ldv(2, norm, w6 & 0xFFFF); ldv(4, norm, w7 & 0xFFFF);
        if (flag_neg() || quad_behind2()) continue;
        G_CMD(C_AVSZ4);
        ldv(0, norm, w8 & 0xFFFF);
        otz = G_MFC2(R_OTZ);
        G_CMD(C_NCCS);
        copy_uv4(pk, p, 12, 12);
        SWC2(pk, 40, R_RGB2);
        ldv(0, norm, w5 & 0xFFFF);
        G_CMD(C_NCCT);
        ot_link(ot, otz, shift, pk, 12);
        SWC2(pk, 44, R_SXY2);
        SWC2(pk, 4, R_RGB0); SWC2(pk, 16, R_RGB1); SWC2(pk, 28, R_RGB2);
        pk += 52;
    }
    return pk;
}
