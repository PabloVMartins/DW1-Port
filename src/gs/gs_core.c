/* libgs: state, OT and coordinate functions. Each function mirrors the original code
   (endereco indicado) e e conferida pelo verificador tools/oracle/verify_gs_core.c. */
#include "gs_internal.h"
#include <stdio.h>
#include <string.h>

/* ---------------------------------------------------------------------------------
   Optional tracing of libgpu calls (the verifier records the arguments).
   In production it is NULL and costs nothing beyond a test. */
enum { GS_TR_RESETGRAPH = 1, GS_TR_PUTDRAWENV, GS_TR_PUTDISPENV, GS_TR_SETDISPMASK,
       GS_TR_DRAWOTAG, GS_TR_PRINTF };
void (*dw_gs_trace)(int fn, const void *p, long a);
#define GS_TRACE(f, p, a) do { if (dw_gs_trace) dw_gs_trace((f), (p), (long)(a)); } while (0)

/* video mode returned by GetVideoMode (0 = NTSC, 1 = PAL) */
int dw_gs_video_mode;

/* the original DSTACK holds 32-bit pointers; on a 64-bit host we use our own array
   with the same capacity (32 entries). */
#if UINTPTR_MAX == 0xFFFFFFFFu
#define GS_DSTACK ((GsCOORDINATE2 **)(void *)DSTACK)
#else
static GsCOORDINATE2 *gs_dstack64[32];
#define GS_DSTACK gs_dstack64
#endif

/* PSDOFSX/PSDOFSY/PSDGPU are declared long in gs_globals.c, but the original uses them
   as short[2] / short (same address, little-endian). */
#define OFSX(i) (((short *)(void *)&PSDOFSX)[i])
#define OFSY(i) (((short *)(void *)&PSDOFSY)[i])
#define GPUFLAG (*(short *)(void *)&PSDGPU)

/* host pointer from a 24-bit tag address */
#define P24(v) ((uint32_t *)dw_prim_ptr(v))

/* division like the MIPS div (no UB in C; the original executes break in those cases) */
static int32_t sdiv(int32_t n, int32_t d)
{
    if (d == 0) return n >= 0 ? -1 : 1;
    if (d == -1 && n == INT32_MIN) return n;
    return n / d;
}

/* ---------------------------------------------------------------------------------
   Local gaps: libgte/libetc functions the original calls that do not yet
   exist in src/gte/libgte_math.c or src/gpu/libgpu_api.c. */

/* 0x8009A788 InitGeom (without _patch_gte/cop0, which do not apply to the port) */
static void gs_InitGeom(void)
{
    G_CTC2(29, 341);        /* ZSF3 */
    G_CTC2(30, 256);        /* ZSF4 */
    G_CTC2(26, 1000);       /* H */
    G_CTC2(27, -4194);      /* DQA */
    G_CTC2(28, 0x01400000); /* DQB */
    G_CTC2(24, 0);          /* OFX */
    G_CTC2(25, 0);          /* OFY */
}
/* 0x8009B320 SetFarColor */
static void gs_SetFarColor(long r, long g, long b)
{
    G_CTC2(21, (uint32_t)r << 4); G_CTC2(22, (uint32_t)g << 4); G_CTC2(23, (uint32_t)b << 4);
}
/* 0x8009B300 SetBackColor */
static void gs_SetBackColor(long r, long g, long b)
{
    G_CTC2(13, (uint32_t)r << 4); G_CTC2(14, (uint32_t)g << 4); G_CTC2(15, (uint32_t)b << 4);
}
/* 0x8009B340 SetGeomOffset */
static void gs_SetGeomOffset(long x, long y) { G_CTC2(24, (uint32_t)x << 16); G_CTC2(25, (uint32_t)y << 16); }
/* 0x8009B360 SetGeomScreen */
static void gs_SetGeomScreen(long h) { G_CTC2(26, h); }
/* 0x80092828 GetVideoMode (libetc) */
static long gs_GetVideoMode(void) { return dw_gs_video_mode; }

/* 0x8009AED0 MulMatrix2: m1 = m0 * m1 (rotation only), through the GTE like the original */
static MATRIX *gs_MulMatrix2(MATRIX *m0, MATRIX *m1)
{
    uintptr_t a = (uintptr_t)m0, b = (uintptr_t)m1;
    uint32_t t0, t2, t3, t4, t5, t6, t7, t8, t1;
    G_CTC2(0, DW_LD32(a + 0)); G_CTC2(1, DW_LD32(a + 4)); G_CTC2(2, DW_LD32(a + 8));
    G_CTC2(3, DW_LD32(a + 12)); G_CTC2(4, DW_LD32(a + 16));
    t0 = DW_LD16(b + 0) | (DW_LD32(b + 4) & 0xFFFF0000u);
    t2 = DW_LD32(b + 12);
    G_MTC2(0, t0); G_MTC2(1, t2); G_CMD(0x486012);
    t0 = DW_LD16(b + 2) | (DW_LD32(b + 8) << 16);
    t2 = (uint32_t)(int32_t)(int16_t)DW_LD16(b + 14);
    t3 = G_MFC2(9); t4 = G_MFC2(10); t5 = G_MFC2(11);
    G_MTC2(0, t0); G_MTC2(1, t2); G_CMD(0x486012);
    t0 = DW_LD16(b + 4) | (DW_LD32(b + 8) & 0xFFFF0000u);
    t2 = DW_LD32(b + 16);
    t6 = G_MFC2(9); t7 = G_MFC2(10); t8 = G_MFC2(11);
    G_MTC2(0, t0); G_MTC2(1, t2); G_CMD(0x486012);
    DW_ST32(b + 0, (t6 << 16) | (t3 & 0xFFFF));
    DW_ST32(b + 12, (t8 << 16) | (t5 & 0xFFFF));
    t0 = G_MFC2(9); t1 = G_MFC2(10);
    DW_ST32(b + 4, (t4 << 16) | (t0 & 0xFFFF));
    DW_ST32(b + 8, (t1 << 16) | (t7 & 0xFFFF));
    DW_ST32(b + 16, G_MFC2(11));
    return m1;
}

/* ---------------------------------------------------------------------------------
   Initialization and display buffers */
void gte_init(void);

/* 0x80097610 */
void gpu_init(u_short x, u_short y, u_short intmode, u_short dith, u_short vrammode)
{
    int mode = ((intmode >> 4) & 3) == 3 ? 3 : 0;
    ResetGraph(mode);
    GS_TRACE(GS_TR_RESETGRAPH, NULL, mode);
    GsDRAWENV.ofs[1] = 0; GsDRAWENV.ofs[0] = 0;
    GsDRAWENV.tw.h = 0; GsDRAWENV.tw.w = 0; GsDRAWENV.tw.y = 0; GsDRAWENV.tw.x = 0;
    GsDRAWENV.tpage = 0;
    GsDRAWENV.dtd = (u_char)dith;
    GsDRAWENV.dfe = 0;
    GsDRAWENV.isbg = 0;
    GS_TRACE(GS_TR_PUTDRAWENV, &GsDRAWENV, 0);
    PutDrawEnv(&GsDRAWENV);
    GsDISPENV.disp.x = 0; GsDISPENV.disp.y = 0;
    GsDISPENV.disp.w = (short)x; GsDISPENV.disp.h = (short)y;
    GsDISPENV.screen.x = 0; GsDISPENV.screen.y = 0;
    GsDISPENV.screen.w = 0; GsDISPENV.screen.h = 0;
    if (gs_GetVideoMode() == 1) {
        GsDISPENV.screen.y = 24;
        GsDISPENV.pad0 = 1;
    }
    GsDISPENV.isinter = (u_char)(intmode & 1);
    GPUFLAG = (short)(intmode & 4);
    GsDISPENV.isrgb24 = (u_char)vrammode;
    GS_TRACE(GS_TR_PUTDISPENV, &GsDISPENV, 0);
    PutDispEnv(&GsDISPENV);
}

/* 0x8009772C */
void valiable_init(u_short x, u_short y)
{
    int32_t a;
    HWD0 = x;
    VWD0 = y;
    a = sdiv((int32_t)((uint32_t)VWD0 << 14), (int32_t)HWD0);
    memset(&GsIDMATRIX.m, 0, sizeof GsIDMATRIX.m);
    GsIDMATRIX.t[0] = GsIDMATRIX.t[1] = GsIDMATRIX.t[2] = 0;
    GsIDMATRIX.m[0][0] = GsIDMATRIX.m[1][1] = GsIDMATRIX.m[2][2] = 4096;
    memcpy(&GsIDMATRIX2, &GsIDMATRIX, sizeof(MATRIX));
    memcpy(&GsLIGHTWSMATRIX, &GsIDMATRIX, sizeof(MATRIX));
    GsLIGHTWSMATRIX.m[2][2] = 0; GsLIGHTWSMATRIX.m[1][1] = 0; GsLIGHTWSMATRIX.m[0][0] = 0;
    memcpy(&_LC, &GsLIGHTWSMATRIX, sizeof(MATRIX));
    PSDBASEX[0] = PSDBASEX[1] = 0;
    PSDBASEY[0] = PSDBASEY[1] = 0;
    POSITION.offy = 0; POSITION.offx = 0;
    CLIP2.y = 0;
    GsIDMATRIX2.m[1][1] = (short)(int32_t)(((int64_t)a * 0x55555556LL >> 32) - (a >> 31));
    CLIP2.x = 0;
    Clear[3] = 3; Clear[7] = 2;
    Clear[16 + 3] = 3; Clear[16 + 7] = 2;
    PSDCNT = 1;
    CLIP2.w = (short)HWD0;
    CLIP2.h = (short)VWD0;
}

/* 0x8009794C */
void GsInitGraph(unsigned short x, unsigned short y, unsigned short intmode,
                 unsigned short dith, unsigned short varmmode)
{
    gpu_init(x, y, intmode, dith, varmmode);
    gte_init();
    PSDIDX = 0;
    valiable_init(x, y);
    GsSetDrawBuffClip();
    GsSetDrawBuffOffset();
}

/* 0x800979C0 */
void GsSortClear(unsigned char r, unsigned char g, unsigned char b, GsOT *otp)
{
    u_char *c = Clear + PSDIDX * 16;
    int i = PSDIDX;
    c[4] = r; c[5] = g; c[6] = b;
    DW_ST16((uintptr_t)(c + 8), (uint16_t)OFSX(i));
    DW_ST16((uintptr_t)(c + 14), (uint16_t)VWD0);
    DW_ST16((uintptr_t)(c + 10), (uint16_t)OFSY(i));
    if (GsDISPENV.isrgb24) {
        int32_t v = (int32_t)HWD0 * 3;
        DW_ST16((uintptr_t)(c + 12), (uint16_t)((v + (int32_t)((uint32_t)v >> 31)) >> 1));
    } else {
        DW_ST16((uintptr_t)(c + 12), (uint16_t)HWD0);
    }
    AddPrim(otp->tag, c);
}

/* 0x80097AF8 */
int GsGetActiveBuff(void) { return PSDIDX; }

/* 0x80097B08 */
void GsSetDrawBuffOffset(void)
{
    if (GPUFLAG != 0) {
        int i = PSDIDX;
        GsORGOFSY = 0;
        GsORGOFSX = 0;
        GsDRAWENV.ofs[0] = (short)(POSITION.offx + OFSX(i));
        GsDRAWENV.ofs[1] = (short)(POSITION.offy + OFSY(i));
        GS_TRACE(GS_TR_PUTDRAWENV, &GsDRAWENV, 0);
        PutDrawEnv(&GsDRAWENV);
    } else {
        /* no offset on the GPU: the original uses the index of the OTHER buffer */
        int j = PSDIDX == 0 ? 1 : 0;
        int32_t x = (int32_t)POSITION.offx + OFSX(j);
        int32_t y = (int32_t)POSITION.offy + OFSY(j);
        gs_SetGeomOffset(x, y);
        GsORGOFSX = (short)x;
        GsORGOFSY = (short)y;
    }
}

/* 0x80097C18 */
void GsSetDrawBuffClip(void)
{
    int i = PSDIDX;
    GsDRAWENV.clip.h = CLIP2.h;
    GsDRAWENV.clip.w = CLIP2.w;
    GsDRAWENV.clip.x = (short)(CLIP2.x + OFSX(i));
    GsDRAWENV.clip.y = (short)(CLIP2.y + OFSY(i));
    GS_TRACE(GS_TR_PUTDRAWENV, &GsDRAWENV, 0);
    PutDrawEnv(&GsDRAWENV);
}

/* 0x80097C98 */
void GsSwapDispBuff(void)
{
    extern uint32_t dw_pgxp_pass;
    int i = PSDIDX;
    dw_pgxp_pass++;
    GsDISPENV.disp.x = OFSX(i);
    GsDISPENV.disp.y = OFSY(i);
    GS_TRACE(GS_TR_PUTDISPENV, &GsDISPENV, 0);
    PutDispEnv(&GsDISPENV);
    GS_TRACE(GS_TR_SETDISPMASK, NULL, 1);
    SetDispMask(1);
    PSDCNT++;
    if (PSDCNT == 0) PSDCNT = 1;
    PSDIDX = PSDIDX == 0;
    GsSetDrawBuffClip();
    GsSetDrawBuffOffset();
}

/* 0x80097D48 */
void GsSetOrign(long x, long y)
{
    POSITION.offx = (short)x;
    POSITION.offy = (short)y;
}

/* 0x80098038 */
void GsDefDispBuff(unsigned short x0, unsigned short y0, unsigned short x1, unsigned short y1)
{
    OFSX(0) = (short)x0; OFSX(1) = (short)x1;
    OFSY(0) = (short)y0; OFSY(1) = (short)y1;
    if (GPUFLAG != 0) {
        PSDBASEX[0] = PSDBASEX[1] = 0;
        PSDBASEY[0] = PSDBASEY[1] = 0;
    } else {
        PSDBASEX[0] = (short)x0; PSDBASEX[1] = (short)x1;
        PSDBASEY[0] = (short)y0; PSDBASEY[1] = (short)y1;
    }
    GsSetDrawBuffClip();
    GsSetDrawBuffOffset();
}

/* 0x80098808 */
void GsDrawOt(GsOT *ot)
{
    GS_TRACE(GS_TR_DRAWOTAG, ot->tag, 0);
    DrawOTag((u_long *)ot->tag);
}

/* ---------------------------------------------------------------------------------
   GTE / 3D */

/* 0x80098A18 */
void gte_init(void)
{
    gs_InitGeom();
    gs_SetFarColor(0, 0, 0);
    gs_SetGeomOffset(0, 0);
    GsORGOFSY = 0;
    GsORGOFSX = 0;
}

/* 0x800980D8 */
void GsInit3D(void)
{
    POSITION.offx = (short)((int32_t)HWD0 / 2);
    POSITION.offy = (short)((int32_t)VWD0 / 2);
    GsSetDrawBuffOffset();
    GsCLIP3near = 10;
    GsLIGHT_MODE = 0;
    GsCLIP3far = 16383;
}

/* 0x80098028 */
void GsSetNearClip(long n) { GsCLIP3near = n; }

/* 0x800981C8 */
void GsSetProjection(long h) { gs_SetGeomScreen(h); }

/* 0x800987D8 */
void GsSetAmbient(long r, long g, long b)
{
    gs_SetBackColor((int32_t)r >> 4, (int32_t)g >> 4, (int32_t)b >> 4);
}

/* 0x80098758 */
void GsSetLightMode(int mode)
{
    switch (mode) {
    case 0: GsLIGHT_MODE = 0; break;
    case 1: case 2: case 3: GsLIGHT_MODE = mode; break;
    default:
        GS_TRACE(GS_TR_PRINTF, "not supported light mode %d\n", mode);
        printf("not supported light mode %d\n", mode);
        break;
    }
}

/* 0x800981E8 */
void gte_set_lc(MATRIX *m)
{
    memcpy(&_LC, m, sizeof(MATRIX));
    SetColorMatrix(m);
}

/* 0x8009824C */
void gte_read_lc(MATRIX *m) { memcpy(m, &_LC, sizeof(MATRIX)); }

/* colour 0..255 -> 0..4096 (the original's magic multiplication: (c<<12)/255) */
static short lc_col(int c)
{
    int32_t t = (int32_t)((uint32_t)c << 12);
    int32_t hi = (int32_t)(((int64_t)t * (int32_t)0x80808081u) >> 32);
    return (short)((hi + t) >> 7);
}

/* 0x800982A0 */
int GsSetFlatLight(int id, GsF_LIGHT *lt)
{
    int r = lt->r, g = lt->g, b = lt->b;
    MATRIX ws, lc;
    int32_t len;
    memcpy(&ws, &GsLIGHTWSMATRIX, sizeof(MATRIX));
    gte_read_lc(&lc);
    len = (int32_t)SquareRoot0((long)(int32_t)((uint32_t)lt->vx * (uint32_t)lt->vx +
                                               (uint32_t)lt->vy * (uint32_t)lt->vy +
                                               (uint32_t)lt->vz * (uint32_t)lt->vz));
    if (len == 0) return -1;
    if (id >= 0 && id <= 2) {
        ws.m[id][0] = (short)sdiv((int32_t)((0u - (uint32_t)lt->vx) << 12), len);
        ws.m[id][1] = (short)sdiv((int32_t)((0u - (uint32_t)lt->vy) << 12), len);
        ws.m[id][2] = (short)sdiv((int32_t)((0u - (uint32_t)lt->vz) << 12), len);
        lc.m[0][id] = lc_col(r);
        lc.m[1][id] = lc_col(g);
        lc.m[2][id] = lc_col(b);
    }
    memcpy(&GsLIGHTWSMATRIX, &ws, sizeof(MATRIX));
    gte_set_lc(&lc);
    return 0;
}

/* 0x80097DD8 */
void GsSetLsMatrix(MATRIX *mp)
{
    SetRotMatrix(mp);
    SetTransMatrix(mp);
}

/* 0x80097E04 */
void GsSetLightMatrix(MATRIX *mp)
{
    MATRIX m;
    memcpy(&m, &GsLIGHTWSMATRIX, sizeof(MATRIX));
    PushMatrix();
    MulMatrix(&m, mp);
    PopMatrix();
    SetLightMatrix(&m);
}

/* ---------------------------------------------------------------------------------
   Coordenadas */

/* 0x80097D68 */
void GsInitCoordinate2(GsCOORDINATE2 *super, GsCOORDINATE2 *base)
{
    memcpy(&base->coord, &GsIDMATRIX, sizeof(MATRIX));
    base->super = super;
    base->flg = 0;
    if ((uintptr_t)super >= 2) base->super->sub = base; /* nem WORLD nem SCREEN */
}

/* 0x80097E98 */
void GsMulCoord0(MATRIX *m1, MATRIX *m2, MATRIX *m3)
{
    ApplyMatrixLV(m1, (VECTOR *)m2->t, (VECTOR *)m3->t);
    MulMatrix0(m1, m2, m3);
    m3->t[0] = (int32_t)((uint32_t)m3->t[0] + (uint32_t)m1->t[0]);
    m3->t[1] = (int32_t)((uint32_t)m3->t[1] + (uint32_t)m1->t[1]);
    m3->t[2] = (int32_t)((uint32_t)m3->t[2] + (uint32_t)m1->t[2]);
}

/* 0x80097F28 */
void GsMulCoord2(MATRIX *m1, MATRIX *m2)
{
    VECTOR v;
    ApplyMatrixLV(m1, (VECTOR *)m2->t, &v);
    gs_MulMatrix2(m1, m2);
    m2->t[0] = (int32_t)((uint32_t)v.vx + (uint32_t)m1->t[0]);
    m2->t[1] = (int32_t)((uint32_t)v.vy + (uint32_t)m1->t[1]);
    m2->t[2] = (int32_t)((uint32_t)v.vz + (uint32_t)m1->t[2]);
}

/* 0x80097FA8 */
void GsMulCoord3(MATRIX *m1, MATRIX *m2)
{
    VECTOR v;
    ApplyMatrixLV(m1, (VECTOR *)m2->t, &v);
    MulMatrix(m1, m2);
    m1->t[0] = (int32_t)((uint32_t)v.vx + (uint32_t)m1->t[0]);
    m1->t[1] = (int32_t)((uint32_t)v.vy + (uint32_t)m1->t[1]);
    m1->t[2] = (int32_t)((uint32_t)v.vz + (uint32_t)m1->t[2]);
}

/* Common core of GsGetLw/GsGetLs/GsGetLws: climbs the chain until a valid matrix is found
   in the cache (flg == PSDCNT) or the root, and descends recomputing workm. flg == 0 marks the
   changed node; a root with an old flg reuses the workm above the highest changed node. */
static void gs_get_lw(GsCOORDINATE2 *co, MATRIX *out)
{
    GsCOORDINATE2 **ds = GS_DSTACK;
    GsCOORDINATE2 *c = co;
    int n = 0, dirty = 100;
    for (;;) {
        ds[n] = c;
        if (c->super == NULL) {
            if (c->flg == PSDCNT || c->flg == 0) {
                memcpy(&c->workm, &c->coord, sizeof(MATRIX));
                memcpy(out, &c->workm, sizeof(MATRIX));
                c->flg = PSDCNT;
            } else if (dirty == 100) {
                memcpy(out, &ds[0]->workm, sizeof(MATRIX));
                n = 0;
            } else {
                n = dirty + 1;
                memcpy(out, &ds[n]->workm, sizeof(MATRIX));
            }
            break;
        }
        if (c->flg == PSDCNT) {
            memcpy(out, &c->workm, sizeof(MATRIX));
            break;
        }
        if (c->flg == 0) dirty = n;
        c = c->super;
        n++;
    }
    while (n > 0) {
        GsCOORDINATE2 *p = ds[n - 1];
        GsMulCoord3(out, &p->coord);
        n--;
        memcpy(&p->workm, out, sizeof(MATRIX));
        p->flg = PSDCNT;
    }
}

/* 0x80099348 */
void GsGetLw(GsCOORDINATE2 *m, MATRIX *out) { gs_get_lw(m, out); }

/* 0x80099608 */
void GsGetLs(GsCOORDINATE2 *m, MATRIX *out)
{
    gs_get_lw(m, out);
    GsMulCoord2(&GsWSMATRIX, out);
}

/* 0x800998D8 */
void GsGetLws(GsCOORDINATE2 *m, MATRIX *outw, MATRIX *outs)
{
    gs_get_lw(m, outw);
    memcpy(outs, outw, sizeof(MATRIX));
    GsMulCoord2(&GsWSMATRIX, outs);
}

/* ---------------------------------------------------------------------------------
   Visao */

/* 0x80098958 */
void gte_rotate_z_matrix(MATRIX *m, long rz)
{
    int32_t r = (int32_t)rz;
    int32_t a = (int32_t)((((int64_t)r * (int32_t)0xB60B60B7u) >> 32) + r) >> 8;
    int c, s;
    a -= r >> 31; /* r / 360 */
    c = rcos(a);
    s = rsin(a);
    if (r != 0) {
        MATRIX t;
        memset(&t, 0, sizeof t);
        t.m[0][0] = (short)c; t.m[0][1] = (short)-s; t.m[0][2] = 0;
        t.m[1][0] = (short)s; t.m[1][1] = (short)c; t.m[1][2] = 0;
        t.m[2][0] = 0; t.m[2][1] = 0; t.m[2][2] = 4096;
        MulMatrix(m, &t);
    }
}

/* 0x80098B58 */
void Gssub_make_matrix(MATRIX *m, short s, short c, char axis)
{
    int k = (signed char)(axis - 88);
    memcpy(m, &GsIDMATRIX, sizeof(MATRIX));
    if ((unsigned)k >= 35) return;
    switch (k + 88) {
    case 'X': case 'x':
        m->m[1][1] = c; m->m[2][2] = c; m->m[1][2] = (short)-s; m->m[2][1] = s; break;
    case 'Y': case 'y':
        m->m[0][0] = c; m->m[2][2] = c; m->m[0][2] = s; m->m[2][0] = (short)-s; break;
    case 'Z': case 'z':
        m->m[0][0] = c; m->m[1][1] = c; m->m[0][1] = (short)-s; m->m[1][0] = s; break;
    default: break;
    }
}

/* 0x80098D34 */
long select_max_param(long *p)
{
    int32_t mx = (int32_t)p[0], v;
    int i;
    if (mx < 0) mx = (int32_t)(0u - (uint32_t)mx);
    for (i = 1; i < 6; i++) {
        v = (int32_t)p[i];
        if (v < 0) v = (int32_t)(0u - (uint32_t)v);
        if (mx < v) mx = v;
    }
    return mx;
}

/* 0x80098DFC */
long len_param(long a)
{
    int32_t x = (int32_t)a, n = 0;
    if (x > 0) do { x >>= 1; n++; } while (x > 0);
    return n;
}

/* 0x80098C48 */
void scale_view_param(GsRVIEW2 *pv, long *out)
{
    long *in = &pv->vpx;
    int32_t n = (int32_t)len_param(select_max_param(in));
    int i;
    if (n < 16) {
        for (i = 0; i < 6; i++) out[i] = in[i];
    } else {
        int sh = (n - 15) & 31;
        for (i = 0; i < 6; i++) out[i] = (int32_t)in[i] >> sh;
    }
}

/* 0x80098E18 */
int GsSetRefView2(GsRVIEW2 *pv)
{
    long p[6];
    MATRIX m, w;
    VECTOR v;
    int32_t len, s, c, l2, dx, dy, dz;
    memcpy(&GsWSMATRIX, &GsIDMATRIX2, sizeof(MATRIX));
    gte_rotate_z_matrix(&GsWSMATRIX, (int32_t)(0u - (uint32_t)pv->rz));
    scale_view_param(pv, p);
    dx = (int32_t)((uint32_t)p[3] - (uint32_t)p[0]);
    dy = (int32_t)((uint32_t)p[4] - (uint32_t)p[1]);
    dz = (int32_t)((uint32_t)p[5] - (uint32_t)p[2]);
    len = (int32_t)SquareRoot0((int32_t)((uint32_t)dx * (uint32_t)dx + (uint32_t)dy * (uint32_t)dy +
                                         (uint32_t)dz * (uint32_t)dz));
    if (len == 0) return 1;
    s = sdiv((int32_t)((uint32_t)((int32_t)((uint32_t)p[1] - (uint32_t)p[4])) << 12), len);
    s = (int32_t)(0u - (uint32_t)s);
    l2 = (int32_t)SquareRoot0((int32_t)((uint32_t)dx * (uint32_t)dx + (uint32_t)dz * (uint32_t)dz));
    c = sdiv((int32_t)((uint32_t)l2 << 12), len);
    Gssub_make_matrix(&m, (short)s, (short)c, 'x');
    MulMatrix(&GsWSMATRIX, &m);
    if (l2 != 0) {
        s = sdiv((int32_t)((uint32_t)dx << 12), l2);
        c = sdiv((int32_t)((uint32_t)dz << 12), l2);
        Gssub_make_matrix(&m, (short)-s, (short)c, 'y');
        MulMatrix(&GsWSMATRIX, &m);
    }
    v.vx = (int32_t)(0u - (uint32_t)pv->vpx);
    v.vy = (int32_t)(0u - (uint32_t)pv->vpy);
    v.vz = (int32_t)(0u - (uint32_t)pv->vpz);
    ApplyMatrixLV(&GsWSMATRIX, &v, (VECTOR *)GsWSMATRIX.t);
    if (pv->super != NULL) {
        GsGetLw(pv->super, &m);
        TransposeMatrix(&m, &w);
        ApplyMatrixLV(&w, (VECTOR *)m.t, &v);
        w.t[0] = (int32_t)(0u - (uint32_t)v.vx);
        w.t[1] = (int32_t)(0u - (uint32_t)v.vy);
        w.t[2] = (int32_t)(0u - (uint32_t)v.vz);
        GsMulCoord2(&GsWSMATRIX, &w);
        memcpy(&GsWSMATRIX, &w, sizeof(MATRIX));
    }
    memcpy(&GsWSMATRIX_ORG, &GsWSMATRIX, sizeof(MATRIX));
    return 0;
}

/* 0x800991E8 */
int GsSetView2(GsVIEW2 *pv)
{
    MATRIX m, w;
    VECTOR v;
    memcpy(&GsWSMATRIX, &pv->view, sizeof(MATRIX));
    if (pv->super != NULL) {
        GsGetLw(pv->super, &m);
        TransposeMatrix(&m, &w);
        ApplyMatrixLV(&w, (VECTOR *)m.t, &v);
        w.t[0] = (int32_t)(0u - (uint32_t)v.vx);
        w.t[1] = (int32_t)(0u - (uint32_t)v.vy);
        w.t[2] = (int32_t)(0u - (uint32_t)v.vz);
        GsMulCoord2(&GsWSMATRIX, &w);
        memcpy(&GsWSMATRIX, &w, sizeof(MATRIX));
    }
    memcpy(&GsWSMATRIX_ORG, &GsWSMATRIX, sizeof(MATRIX));
    return 0;
}

/* ---------------------------------------------------------------------------------
   Model, OT and TIM data */

/* 0x80098158 */
void GsMapModelingData(unsigned long *p)
{
    uint32_t *w = (uint32_t *)p, base;
    int32_t n, i;
    if (w[0] & 1) return;
    w[0] |= 1;
    n = (int32_t)w[1];
    w += 2;
    base = (uint32_t)(uintptr_t)w;
    for (i = 0; i < n; i++) {
        uint32_t *o = w + 7 * i;
        o[0] += base; /* vert_top */
        o[4] += base; /* primitive_top */
        o[2] += base; /* normal_top */
    }
}

/* 0x80099BF8 */
void GsLinkObject4(unsigned long tmd_base, GsDOBJ2 *objp, int n)
{
    uint32_t *obj = (uint32_t *)(uintptr_t)(uint32_t)(tmd_base + (uint32_t)n * 28u);
    uint32_t *pr, *hdr;
    uint32_t mode = 0, flag = 0, cnt = 0, np, i;
    objp->tmd = (u_long *)obj;
    pr = (uint32_t *)(uintptr_t)obj[4];
    np = obj[5];
    hdr = pr;
    for (i = 0; i < np; i++, cnt++) {
        uint32_t w = pr[0], pm = mode & 0xFF, pf = flag & 0xFF;
        mode = w >> 24;
        flag = w >> 16;
        /* new group when the mode or flag changes: writes the previous one's count */
        if (pm != 0 && (mode != pm || (flag & 0xFF) != pf)) {
            DW_ST16((uintptr_t)hdr, (uint16_t)cnt);
            cnt = 0;
            hdr = pr;
        }
        switch (mode & 0xFD) {
        case 0x20: pr += (flag & 4) ? 6 : 4; break;
        case 0x21: case 0x29: pr += 4; break;
        case 0x24: case 0x31: pr += 6; break;
        case 0x25: case 0x34: case 0x39: pr += 7; break;
        case 0x28: pr += (flag & 4) ? 8 : 5; break;
        case 0x2C: case 0x2D: pr += 8; break;
        case 0x30: pr += (flag & 4) ? 7 : 5; break;
        case 0x35: case 0x3C: pr += 9; break;
        case 0x38: pr += (flag & 4) ? 9 : 6; break;
        case 0x3D: pr += 11; break;
        default:
            GS_TRACE(GS_TR_PRINTF, "GPU CODE %02xH not assigned.\n", mode);
            printf("GPU CODE %02xH not assigned.\n", (unsigned)mode);
            break;
        }
    }
    DW_ST16((uintptr_t)hdr, (uint16_t)cnt);
}

/* 0x80098A68 */
void GsGetTimInfo(unsigned long *im, GsIMAGE *tim)
{
    uint32_t *a = (uint32_t *)im, *pix;
    tim->pmode = a[0];
    if ((a[0] >> 3) & 1) {
        a++;
        pix = (uint32_t *)((u_char *)a + (a[0] & ~3u)); /* skips the CLUT block */
        a++;
        tim->cx = (short)DW_LD16((uintptr_t)a);
        tim->cy = (short)DW_LD16((uintptr_t)a + 2);
        a++;
        tim->cw = DW_LD16((uintptr_t)a);
        tim->ch = DW_LD16((uintptr_t)a + 2);
        a++;
        tim->clut = (unsigned long *)a;
        pix++;
        tim->px = (short)DW_LD16((uintptr_t)pix);
        tim->py = (short)DW_LD16((uintptr_t)pix + 2);
        pix++;
        tim->pw = DW_LD16((uintptr_t)pix);
        tim->ph = DW_LD16((uintptr_t)pix + 2);
        pix++;
        tim->pixel = (unsigned long *)pix;
    } else {
        a += 2;
        tim->px = (short)DW_LD16((uintptr_t)a);
        tim->py = (short)DW_LD16((uintptr_t)a + 2);
        a++;
        tim->pw = DW_LD16((uintptr_t)a);
        tim->ph = DW_LD16((uintptr_t)a + 2);
        a++;
        tim->pixel = (unsigned long *)a;
    }
}

/* 0x80098C28 */
void GsSetWorkBase(PACKET *base_addr) { GsOUT_PACKET_P = base_addr; }
/* 0x80098C38 */
PACKET *GsGetWorkBase(void) { return GsOUT_PACKET_P; }

/* 0x80098838 */
void GsClearOt(unsigned short offset, unsigned short point, GsOT *otp)
{
    otp->offset = offset;
    otp->point = point;
    otp->tag = (GsOT_TAG *)((u_char *)otp->org + (4u << otp->length) - 4);
    ClearOTagR((u_long *)otp->org, 1 << otp->length);
}

/* 0x80098898 */
GsOT *GsSortOt(GsOT *src, GsOT *dst)
{
    uint32_t *a2 = (uint32_t *)src->org, *a3 = a2, *t0 = a2, *e;
    int32_t idx = (int32_t)((uint32_t)src->point - (uint32_t)dst->offset);
    if ((*t0 & 0xFFFFFF) != 0xFFFFFF) {
        do {
            t0 = a3;
            a3 = a2;
            a2 = P24(*a2);
        } while ((*a2 & 0xFFFFFF) != 0xFFFFFF);
    }
    e = (uint32_t *)((u_char *)dst->org + (uint32_t)idx * 4u);
    *t0 = (*t0 & 0xFF000000u) | (*e & 0xFFFFFFu);
    *e = (*e & 0xFF000000u) | (uint32_t)DW_LINK(src->tag);
    return dst;
}
