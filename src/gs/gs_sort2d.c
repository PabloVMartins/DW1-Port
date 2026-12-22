/* libgs: primitivas 2D (GsSortBoxFill, GsSortPoly, GsSortSprite, GsSortFastSprite).
   Faithful reimplementation of the SLUS_010.32 machine code (verified by the oracle). */
#include "gs_internal.h"
#include <stdio.h>
#include <string.h>

/* ReadGeomScreen (0x8009B2F0): cfc2 H */
static long read_geom_screen(void) { return (long)(int32_t)G_CFC2(26); }

/* access to words inside the packet (host addresses, alignment not guaranteed) */
#define PW(p, off, v) DW_ST32((uintptr_t)(p) + (off), (uint32_t)(v))

/* 0x80096C40 */
/* chains the packet into the OT (entry pri - offset) and returns the end of the packet */
PACKET *_make_packet(PACKET *pk, GsOT *ot, u_short pri, int len)
{
    long idx = (long)pri - (long)ot->offset;
    uint32_t *ent;
    if (idx < 0) printf("ps_sort_sprite,bg: z resolution overflow\n");
    ent = (uint32_t *)ot->org + idx;
    PW(pk, 0, *ent);                       /* old tag (including the high byte) */
    DW_ST8((uintptr_t)pk + 3, (uint8_t)len);
    *ent = (uint32_t)DW_ADDR24(pk);        /* sw ptr; sb zero,3 */
    return pk + (len & 0xFF) * 4 + 4;
}

/* 0x80096CE0 */
void GsSortBoxFill(GsBOXF *bp, GsOT *ot, u_short pri)
{
    uint32_t at = bp->attribute;
    PACKET *p;
    if ((int32_t)at < 0) return;           /* display off */
    p = GsOUT_PACKET_P;
    /* DR_MODE (semitransparencia) + TILE */
    PW(p, 4, 0xE1000200u | ((at >> 17) & 0x180) | ((at >> 23) & 0x60));
    p[8] = bp->r; p[9] = bp->g; p[10] = bp->b;
    p[11] = 0x60 | ((at >> 29) & 2);
    DW_ST16((uintptr_t)p + 12, (uint16_t)(bp->x + GsORGOFSX));
    DW_ST16((uintptr_t)p + 14, (uint16_t)(bp->y + GsORGOFSY));
    DW_ST16((uintptr_t)p + 16, bp->w);
    DW_ST16((uintptr_t)p + 18, bp->h);
    GsOUT_PACKET_P = _make_packet(p, ot, pri, 4);
}

/* 0x80096DC0 */
/* pp: libgpu POLY_* primitive (with tag); copies adjusting xy by the offset */
void GsSortPoly(void *pp, GsOT *ot, u_short pri)
{
    const uint8_t *s = pp;
    uint8_t *d = GsOUT_PACKET_P;
    int len = 4;
    uint8_t code = s[7];
    int gou = code & 0x10, quad = code & 0x08, tex = code & 0x04;
#define XY(off) do { \
        DW_ST16((uintptr_t)d + (off), (uint16_t)(DW_LD16((uintptr_t)s + (off)) + GsORGOFSX)); \
        DW_ST16((uintptr_t)d + (off) + 2, (uint16_t)(DW_LD16((uintptr_t)s + (off) + 2) + GsORGOFSY)); \
    } while (0)
#define CP(off) do { PW(d, off, DW_LD32((uintptr_t)s + (off))); s += 4; d += 4; len++; } while (0)

    PW(d, 4, DW_LD32((uintptr_t)s + 4));   /* cor0 + code */
    XY(8);
    if (tex) CP(12);
    if (gou) CP(12);
    XY(12);
    if (tex) CP(16);
    if (gou) CP(16);
    XY(16);
    if (tex) CP(20);
    if (quad) {
        if (gou) CP(20);
        XY(20);
        len++;
        if (tex) { PW(d, 24, DW_LD32((uintptr_t)s + 24)); len++; }
    }
#undef XY
#undef CP
    GsOUT_PACKET_P = _make_packet(GsOUT_PACKET_P, ot, pri, len);
}

/* clut + uv word (common to the sprites) */
static uint32_t uv_clut(const GsSPRITE *sp, uint32_t u, uint32_t v)
{
    return u | (v << 8) | ((uint32_t)(int32_t)sp->cy << 22) | (((uint32_t)(int32_t)sp->cx << 12) & 0x3F0000);
}

/* colour + code word (bit 30 = semi-transparent, bit 6 = brightness off) */
static uint32_t col_code(const GsSPRITE *sp, uint32_t at, uint32_t code)
{
    return ((at >> 5) & 0x02000000) | ((at << 18) & 0x01000000) | code |
           ((uint32_t)sp->b << 16) | ((uint32_t)sp->g << 8) | sp->r;
}

/* 0x80096F90 */
void GsSortSprite(GsSPRITE *sp, GsOT *ot, u_short pri)
{
    uint32_t at = sp->attribute, fast;
    PACKET *p;
    uint32_t scl;
    if ((int32_t)at < 0 || sp->w == 0 || sp->h == 0) return;
    memcpy(&scl, &sp->scalex, 4);
    p = GsOUT_PACKET_P;
    fast = (at >> 27) & 1;
    if (scl == 0x10001000u && sp->rotate == 0 && (at & 0x00C00000) == 0) fast = 1;

    if (fast) {
        /* DR_MODE + SPRT */
        int32_t x = sp->x + GsORGOFSX - sp->mx, y = sp->y + GsORGOFSY - sp->my;
        PW(p, 4, 0xE1000200u | ((at >> 17) & 0x180) | (sp->tpage & 0x1F) | ((at >> 23) & 0x60));
        PW(p, 8, col_code(sp, at, 0x64000000u));
        PW(p, 12, ((uint32_t)x & 0xFFFF) | ((uint32_t)y << 16));
        PW(p, 16, uv_clut(sp, sp->u, sp->v));
        PW(p, 20, sp->w | ((uint32_t)sp->h << 16));
        GsOUT_PACKET_P = _make_packet(p, ot, pri, 5);
    } else {
        /* rotation/scale/flip through the GTE -> POLY_FT4 */
        MATRIX m;
        SVECTOR r, v[4];
        VECTOR t;
        long sxy[4], dp, fl;
        short mx = -sp->mx, my = -sp->my;
        uint32_t u0, u1, v0, v1, tp;
        if (sp->rotate == 0) m = GsIDMATRIX;
        else {
            r.vx = 0; r.vy = 0; r.vz = (short)(sp->rotate / 360);
            RotMatrix(&r, &m);
        }
        if (scl != 0x10001000u) {
            t.vx = sp->scalex; t.vy = sp->scaley; t.vz = 0;
            ScaleMatrix(&m, &t);
        }
        t.vx = sp->x; t.vy = sp->y; t.vz = read_geom_screen();
        TransMatrix(&m, &t);
        SetRotMatrix(&m);
        SetTransMatrix(&m);
        v[0].vx = mx;                         v[0].vy = my;                         v[0].vz = 0;
        v[1].vx = (short)(sp->w + mx);        v[1].vy = my;                         v[1].vz = 0;
        v[2].vx = mx;                         v[2].vy = (short)(sp->h + my);        v[2].vz = 0;
        v[3].vx = (short)(sp->w + mx);        v[3].vy = (short)(sp->h + my);        v[3].vz = 0;
        RotTransPers4(&v[0], &v[1], &v[2], &v[3], &sxy[0], &sxy[1], &sxy[2], &sxy[3], &dp, &fl);
        /* only the low byte of w/h goes into the uv computation */
        if (at & 0x00800000) { u0 = sp->u + (sp->w & 0xFF) - 1; u1 = sp->u; }
        else                 { u0 = sp->u; u1 = sp->u + (sp->w & 0xFF) - 1; }
        if (at & 0x00400000) { v0 = sp->v + (sp->h & 0xFF) - 1; v1 = sp->v; }
        else                 { v0 = sp->v; v1 = sp->v + (sp->h & 0xFF) - 1; }
        u0 &= 0xFF; u1 &= 0xFF; v0 = (v0 & 0xFF) << 8; v1 = (v1 & 0xFF) << 8;
        tp = ((uint32_t)(sp->tpage & 0x1F) << 16) | ((at >> 1) & 0x01800000) | ((at >> 7) & 0x00600000);
        PW(p, 4, col_code(sp, at, 0x2C000000u));
        PW(p, 8, sxy[0]);
        PW(p, 12, u0 | v0 | ((uint32_t)(int32_t)sp->cy << 22) | (((uint32_t)(int32_t)sp->cx << 12) & 0x3F0000));
        PW(p, 16, sxy[1]);
        PW(p, 20, u1 | v0 | tp);
        PW(p, 24, sxy[2]);
        PW(p, 28, u0 | v1);
        PW(p, 32, sxy[3]);
        PW(p, 36, u1 | v1);
        GsOUT_PACKET_P = _make_packet(p, ot, pri, 9);
    }
}

/* 0x80097490 */
void GsSortFastSprite(GsSPRITE *sp, GsOT *ot, u_short pri)
{
    uint32_t at = sp->attribute, *ent;
    PACKET *p;
    if ((int32_t)at < 0 || sp->w == 0 || sp->h == 0) return;
    p = GsOUT_PACKET_P;
    PW(p, 4, 0xE1000200u | ((at >> 17) & 0x180) | (sp->tpage & 0x1F) | ((at >> 23) & 0x60));
    PW(p, 12, ((uint32_t)(uint16_t)(sp->x + GsORGOFSX)) | ((uint32_t)(sp->y + GsORGOFSY) << 16));
    PW(p, 8, col_code(sp, at, 0x64000000u));
    PW(p, 16, uv_clut(sp, sp->u, sp->v));
    PW(p, 20, sp->w | ((uint32_t)sp->h << 16));
    /* OT insertion done inline (adds 5 to the size byte) */
    ent = (uint32_t *)((uint8_t *)ot->org + (uint32_t)pri * 4 - (uint32_t)ot->offset * 4);
    PW(p, 0, *ent + 0x05000000u);
    *ent = (uint32_t)DW_ADDR24(p);
    GsOUT_PACKET_P = p + 24;
}
