/* libgte (PsyQ) matrix/trigonometry functions, reimplemented.
   Use the software GTE (dw_gte) like the original. Compile with -I<PsyQ headers>. */
#include <libgte.h>
#include <math.h>
#include <string.h>
#include "gte.h"
#include "../gte/gte_macros.h"

/* ---------- trigonometry: 4096 = 360 degrees, output with 12 fractional bits ---------- */
int rsin(int a)
{
    static short tbl[4096];
    static int init;
    if (!init) {
        int i;
        for (i = 0; i < 4096; i++) tbl[i] = (short)lrint(sin(i * 6.283185307179586 / 4096.0) * 4096.0);
        init = 1;
    }
    return tbl[a & 4095];
}
int rcos(int a) { return rsin(a + 1024); }

/* libgte data tables that live in the game executable. The port loads the exe into the
   emulated RAM; dw_libgte_set_exe_ram() points to it. Without that (tests), generated
   tables are used: SQRT is identical, ratan_tbl is an approximation (differs by 1 unit in
   ~5% of the entries). */
static const uint8_t *exe_ram;
void dw_libgte_set_exe_ram(const uint8_t *ram) { exe_ram = ram; }

static int ram_s16(uint32_t addr, int *ok)
{
    if (!exe_ram) { *ok = 0; return 0; }
    *ok = 1;
    { int16_t v; memcpy(&v, exe_ram + (addr & 0x1FFFFF), 2); return v; }
}

static int sqrt_tbl(int idx)
{
    int ok, v = ram_s16(0x801174ECu + 2u * (uint32_t)idx, &ok);
    if (ok) return v;
    if (idx < 0 || idx >= 192) return 0;
    return (int)floor(sqrt((idx + 64) / 64.0) * 4096.0);
}

static int ratan_tbl(int idx)
{
    int ok, v = ram_s16(0x8011B960u + 2u * (uint32_t)idx, &ok);
    if (ok) return v;
    if (idx < 0 || idx > 1024) return 0;
    return (int)floor(atan(idx / 1024.0) * 2048.0 / 3.141592653589793 + 0.7);
}

/* counts leading bits equal to the sign bit (the GTE's LZCR register) */
static int lzcr(uint32_t x)
{
    int n = 0;
    uint32_t s = x >> 31;
    while (n < 32 && ((x >> (31 - n)) & 1) == s) n++;
    return n;
}

/* mirrors 0x8009A810 (original SquareRoot0: table + shifts) */
long SquareRoot0(long a)
{
    uint32_t x = (uint32_t)a;
    int lz, t2, t1, t3;
    dw_gte_mtc2(30, x);              /* the original uses the GTE's LZCS/LZCR */
    lz = (int)dw_gte_mfc2(31);
    int32_t t4, v;
    if (lz == 32) return 0;
    t2 = lz & ~1;
    t1 = (31 - t2) >> 1;
    t3 = t2 - 24;
    if (t3 >= 0) t4 = (int32_t)(x << (t3 & 31));
    else t4 = (int32_t)x >> ((24 - t2) & 31);
    v = sqrt_tbl(t4 - 64);
    return (long)(((uint32_t)v << (t1 & 31)) >> 12);
}

/* espelha 0x800A0638 */
long ratan2(long yl, long xl)
{
    int32_t y = (int32_t)yl, x = (int32_t)xl, r;
    int negx = 0, negy = 0;
    if (x < 0) { negx = 1; x = (int32_t)(0u - (uint32_t)x); }
    if (y < 0) { negy = 1; y = (int32_t)(0u - (uint32_t)y); }
    if (x == 0 && y == 0) return 0;
    if (y < x) {
        int32_t q = (y & 0x7FE00000) ? y / (x >> 10) : (int32_t)((uint32_t)y << 10) / x;
        r = ratan_tbl(q);
    } else {
        int32_t q = (x & 0x7FE00000) ? x / (y >> 10) : (int32_t)((uint32_t)x << 10) / y;
        r = 1024 - ratan_tbl(q);
    }
    if (negx) r = 2048 - r;
    if (negy) r = -r;
    return r;
}

/* ---------- matrizes ---------- */
static void load_rot(const MATRIX *m) { gte_SetRotMatrix(m); }

MATRIX *MulMatrix0(MATRIX *m0, MATRIX *m1, MATRIX *m2)
{
    int j;
    short r[3][3];
    load_rot(m0);
    for (j = 0; j < 3; j++) {
        SVECTOR c;
        c.vx = m1->m[0][j]; c.vy = m1->m[1][j]; c.vz = m1->m[2][j]; c.pad = 0;
        gte_ldv0(&c);
        gte_mvmva(1, 0, 0, 3, 0);
        r[0][j] = (short)dw_gte_mfc2(9);
        r[1][j] = (short)dw_gte_mfc2(10);
        r[2][j] = (short)dw_gte_mfc2(11);
    }
    memcpy(m2->m, r, sizeof r);
    /* the original writes IR3 of the 3rd column as a 32-bit word (m[2][2] + pad) */
    { int32_t w = r[2][2]; memcpy(&m2->m[2][2], &w, 4); }
    return m2;
}

MATRIX *MulMatrix(MATRIX *m0, MATRIX *m1) { return MulMatrix0(m0, m1, m0); }


/* CompMatrix (0x8009A9B0): rotation = m0*m1 through the GTE; m1's translation is truncated
   to 16 bits before being multiplied (original behaviour). */
MATRIX *CompMatrix(MATRIX *m0, MATRIX *m1, MATRIX *m2)
{
    int32_t c0[3], c1[3], c2[3], t[3];
    int j;
    MATRIX in = *m1;
    load_rot(m0);
    for (j = 0; j < 3; j++) {
        int32_t *c = j == 0 ? c0 : j == 1 ? c1 : c2;
        dw_gte_mtc2(0, (uint16_t)in.m[0][j] | ((uint32_t)(uint16_t)in.m[1][j] << 16));
        dw_gte_mtc2(1, (uint16_t)in.m[2][j]);
        dw_gte_cop2(0x0486012);
        c[0] = (int32_t)dw_gte_mfc2(9); c[1] = (int32_t)dw_gte_mfc2(10); c[2] = (int32_t)dw_gte_mfc2(11);
    }
    dw_gte_mtc2(0, (uint16_t)in.t[0] | ((uint32_t)(uint16_t)in.t[1] << 16));
    dw_gte_mtc2(1, (uint32_t)in.t[2]);
    dw_gte_cop2(0x0486012);
    t[0] = (int32_t)dw_gte_mfc2(25); t[1] = (int32_t)dw_gte_mfc2(26); t[2] = (int32_t)dw_gte_mfc2(27);
    for (j = 0; j < 3; j++) {
        m2->m[j][0] = (short)c0[j]; m2->m[j][1] = (short)c1[j]; m2->m[j][2] = (short)c2[j];
    }
    /* the original writes IR3 of the 3rd column as a 32-bit word (m[2][2] + pad) */
    { int32_t w = c2[2]; memcpy(&m2->m[2][2], &w, 4); }
    m2->t[0] = (long)(int32_t)((uint32_t)t[0] + (uint32_t)m0->t[0]);
    m2->t[1] = (long)(int32_t)((uint32_t)t[1] + (uint32_t)m0->t[1]);
    m2->t[2] = (long)(int32_t)((uint32_t)t[2] + (uint32_t)m0->t[2]);
    return m2;
}

/* common part of ApplyMatrixLV/ApplyTransposeMatrixLV (0x8009AB10): splits each
   component into a high part (>>15) and a low part (15 bits), with the sign handled in magnitude */
static void apply_lv_gte(const VECTOR *v0, VECTOR *v1)
{
    int32_t lo[3], hi[3], mh[3], r[3];
    int i;
    for (i = 0; i < 3; i++) {
        int32_t x = (int32_t)(&v0->vx)[i];
        if (x >= 0) { hi[i] = x >> 15; lo[i] = x & 0x7FFF; }
        else {
            int32_t ax = (int32_t)(0u - (uint32_t)x);
            hi[i] = (int32_t)(0u - (uint32_t)(ax >> 15));
            lo[i] = (int32_t)(0u - (uint32_t)(ax & 0x7FFF));
        }
    }
    dw_gte_mtc2(9, (uint32_t)hi[0]); dw_gte_mtc2(10, (uint32_t)hi[1]); dw_gte_mtc2(11, (uint32_t)hi[2]);
    dw_gte_cop2(0x041E012);
    for (i = 0; i < 3; i++) mh[i] = (int32_t)dw_gte_mfc2(25 + i);
    dw_gte_mtc2(9, (uint32_t)lo[0]); dw_gte_mtc2(10, (uint32_t)lo[1]); dw_gte_mtc2(11, (uint32_t)lo[2]);
    dw_gte_cop2(0x049E012);
    for (i = 0; i < 3; i++) r[i] = (int32_t)((uint32_t)dw_gte_mfc2(25 + i) + ((uint32_t)mh[i] << 3));
    v1->vx = r[0]; v1->vy = r[1]; v1->vz = r[2];
}

VECTOR *ApplyMatrixLV(MATRIX *m, VECTOR *v0, VECTOR *v1)
{
    VECTOR in = *v0;
    load_rot(m);
    apply_lv_gte(&in, v1);
    return v1;
}

VECTOR *ApplyTransposeMatrixLV(MATRIX *m, VECTOR *v0, VECTOR *v1)
{
    MATRIX t;
    VECTOR in = *v0;
    int i, j;
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) t.m[i][j] = m->m[j][i];
    load_rot(&t);
    apply_lv_gte(&in, v1);
    return v1;
}

VECTOR *ApplyMatrix(MATRIX *m, SVECTOR *v0, VECTOR *v1)
{
    load_rot(m);
    gte_ldv0(v0);
    gte_mvmva(1, 0, 0, 3, 0);
    v1->vx = (long)(int32_t)dw_gte_mfc2(25);
    v1->vy = (long)(int32_t)dw_gte_mfc2(26);
    v1->vz = (long)(int32_t)dw_gte_mfc2(27);
    return v1;
}

SVECTOR *ApplyMatrixSV(MATRIX *m, SVECTOR *v0, SVECTOR *v1)
{
    load_rot(m);
    gte_ldv0(v0);
    gte_mvmva(1, 0, 0, 3, 0);
    v1->vx = (short)dw_gte_mfc2(9);
    v1->vy = (short)dw_gte_mfc2(10);
    v1->vz = (short)dw_gte_mfc2(11);
    return v1;
}


/* 32-bit product like the MIPS multu/mflo, followed by an arithmetic >>12 */
static int32_t m12(int32_t a, int32_t b) { return (int32_t)((uint32_t)a * (uint32_t)b) >> 12; }
static int32_t neg_m12(int32_t a, int32_t b) { return (int32_t)(0u - (uint32_t)a * (uint32_t)b) >> 12; }

/* sine/cosine like the original RotMatrix*: a negative angle uses the mirror of the positive one */
static void dw_sincos(int a16, int32_t *s, int32_t *c)
{
    int32_t a = (int16_t)a16;
    if (a >= 0) { *s = rsin(a & 0xFFF); *c = rcos(a & 0xFFF); }
    else { int i = (-a) & 0xFFF; *s = -rsin(i); *c = rcos(i); }
}

/* RotMatrix (0x8009B804): M = Rx * Ry * Rz */
MATRIX *RotMatrix(SVECTOR *r, MATRIX *m)
{
    int32_t sx, cx, sy, cy, sz, cz, t8;
    dw_sincos(r->vx, &sx, &cx); dw_sincos(r->vy, &sy, &cy); dw_sincos(r->vz, &sz, &cz);
    m->m[0][2] = (short)sy;
    m->m[1][2] = (short)neg_m12(cy, sx);
    m->m[2][2] = (short)m12(cy, cx);
    m->m[0][0] = (short)m12(cz, cy);
    m->m[0][1] = (short)neg_m12(sz, cy);
    t8 = m12(cz, -sy);
    m->m[1][0] = (short)(m12(sz, cx) - m12(t8, sx));
    m->m[2][0] = (short)(m12(sz, sx) + m12(t8, cx));
    t8 = m12(sz, -sy);
    m->m[1][1] = (short)(m12(cz, cx) + m12(t8, sx));
    m->m[2][1] = (short)(m12(cz, sx) - m12(t8, cx));
    return m;
}

/* RotMatrixYXZ (0x8009BA94): M = Ry * Rx * Rz */
MATRIX *RotMatrixYXZ(SVECTOR *r, MATRIX *m)
{
    int32_t sx, cx, sy, cy, sz, cz, t8;
    dw_sincos(r->vx, &sx, &cx); dw_sincos(r->vy, &sy, &cy); dw_sincos(r->vz, &sz, &cz);
    m->m[1][2] = (short)(-sx);
    m->m[0][2] = (short)m12(sy, cx);
    m->m[2][2] = (short)m12(cy, cx);
    m->m[1][0] = (short)m12(sz, cx);
    m->m[1][1] = (short)m12(cz, cx);
    t8 = m12(sy, sx);
    m->m[0][0] = (short)(m12(cy, cz) + m12(t8, sz));
    m->m[0][1] = (short)(-m12(cy, sz) + m12(t8, cz));
    t8 = m12(cy, sx);
    m->m[2][1] = (short)(m12(sy, sz) + m12(t8, cz));
    m->m[2][0] = (short)(-m12(sy, cz) + m12(t8, sz));
    return m;
}

/* RotMatrixZYX (0x8009BD24): M = Rz * Ry * Rx */
MATRIX *RotMatrixZYX(SVECTOR *r, MATRIX *m)
{
    int32_t sx, cx, sy, cy, sz, cz, t8;
    dw_sincos(r->vx, &sx, &cx); dw_sincos(r->vy, &sy, &cy); dw_sincos(r->vz, &sz, &cz);
    m->m[2][0] = (short)(-sy);
    m->m[2][1] = (short)m12(sx, cy);
    m->m[2][2] = (short)m12(cx, cy);
    m->m[0][0] = (short)m12(cy, cz);
    m->m[1][0] = (short)m12(sz, cy);
    t8 = m12(sx, sy);
    m->m[0][1] = (short)(m12(t8, cz) - m12(sz, cx));
    m->m[1][1] = (short)(m12(t8, sz) + m12(cx, cz));
    t8 = m12(sy, cx);
    m->m[0][2] = (short)(m12(t8, cz) + m12(sx, sz));
    m->m[1][2] = (short)(m12(t8, sz) - m12(sx, cz));
    return m;
}

MATRIX *TransMatrix(MATRIX *m, VECTOR *v)
{
    m->t[0] = v->vx; m->t[1] = v->vy; m->t[2] = v->vz;
    return m;
}

/* scales the columns (M * diag(v)); confirmed by dwverify */
MATRIX *ScaleMatrix(MATRIX *m, VECTOR *v)
{
    int i;
    for (i = 0; i < 3; i++) {
        m->m[i][0] = (short)((m->m[i][0] * v->vx) >> 12);
        m->m[i][1] = (short)((m->m[i][1] * v->vy) >> 12);
        m->m[i][2] = (short)((m->m[i][2] * v->vz) >> 12);
    }
    return m;
}

MATRIX *TransposeMatrix(MATRIX *m0, MATRIX *m1)
{
    short t[3][3];
    int i, j;
    for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) t[i][j] = m0->m[j][i];
    memcpy(m1->m, t, sizeof t);
    return m1;
}

void SetRotMatrix(MATRIX *m)   { gte_SetRotMatrix(m); }
void SetLightMatrix(MATRIX *m) { gte_SetLightMatrix(m); }
void SetColorMatrix(MATRIX *m) { gte_SetColorMatrix(m); }
void SetTransMatrix(MATRIX *m) { gte_SetTransMatrix(m); }

/* Matrix stack: keeps rotation (ctrl 0-4) and translation (ctrl 5-7) */
static struct { uint32_t c[8]; } stack[20];
static int sp;
void PushMatrix(void)
{
    int i;
    if (sp >= 20) return;
    for (i = 0; i < 8; i++) stack[sp].c[i] = dw_gte_cfc2(i);
    sp++;
}
void PopMatrix(void)
{
    int i;
    if (sp <= 0) return;
    sp--;
    for (i = 0; i < 8; i++) dw_gte_ctc2(i, stack[sp].c[i]);
}

/* ---------- projecao ---------- */
long RotTransPers(SVECTOR *v0, long *sxy, long *p, long *flag)
{
    gte_ldv0(v0);
    gte_rtps();
    dw_pgxp_st((uintptr_t)sxy, 14);
    *p = (long)(int32_t)dw_gte_mfc2(8);
    *flag = (long)(int32_t)dw_gte_cfc2(31);
    return (long)(dw_gte_mfc2(19) >> 2);
}

long RotTransPers3(SVECTOR *v0, SVECTOR *v1, SVECTOR *v2, long *sxy0, long *sxy1, long *sxy2,
                   long *p, long *flag)
{
    gte_ldv3(v0, v1, v2);
    gte_rtpt();
    dw_pgxp_st((uintptr_t)sxy0, 12);
    dw_pgxp_st((uintptr_t)sxy1, 13);
    dw_pgxp_st((uintptr_t)sxy2, 14);
    *p = (long)(int32_t)dw_gte_mfc2(8);
    *flag = (long)(int32_t)dw_gte_cfc2(31);
    return (long)(dw_gte_mfc2(19) >> 2);
}

long RotTransPers4(SVECTOR *v0, SVECTOR *v1, SVECTOR *v2, SVECTOR *v3, long *sxy0, long *sxy1,
                   long *sxy2, long *sxy3, long *p, long *flag)
{
    uint32_t f;
    gte_ldv3(v0, v1, v2);
    gte_rtpt();
    dw_pgxp_st((uintptr_t)sxy0, 12);
    dw_pgxp_st((uintptr_t)sxy1, 13);
    dw_pgxp_st((uintptr_t)sxy2, 14);
    f = dw_gte_cfc2(31);
    gte_ldv0(v3);
    gte_rtps();
    dw_pgxp_st((uintptr_t)sxy3, 14);
    *p = (long)(int32_t)dw_gte_mfc2(8);
    *flag = (long)(int32_t)(f | dw_gte_cfc2(31));
    return (long)(dw_gte_mfc2(19) >> 2);
}

/* RotNclip3 (0x8009B544): back-facing face (MAC0 <= 0) only writes the flag */
long RotNclip3(SVECTOR *v0, SVECTOR *v1, SVECTOR *v2, long *sxy0, long *sxy1, long *sxy2,
               long *p, long *otz, long *flag)
{
    long mac0;
    gte_ldv3(v0, v1, v2);
    gte_rtpt();
    *flag = (long)(int32_t)dw_gte_cfc2(31);
    gte_nclip();
    mac0 = (long)(int32_t)dw_gte_mfc2(24);
    if (mac0 <= 0) return mac0;
    dw_pgxp_st((uintptr_t)sxy0, 12);
    dw_pgxp_st((uintptr_t)sxy1, 13);
    dw_pgxp_st((uintptr_t)sxy2, 14);
    *p = (long)(int32_t)dw_gte_mfc2(8);
    *otz = (long)((int32_t)dw_gte_mfc2(19) >> 2);
    return mac0;
}

/* RotNclip4 (0x8009B5D4): with the face visible, the original returns the FLAGS (rtpt|rtps),
   not MAC0 -- reproduced on purpose */
long RotNclip4(SVECTOR *v0, SVECTOR *v1, SVECTOR *v2, SVECTOR *v3, long *sxy0, long *sxy1,
               long *sxy2, long *sxy3, long *p, long *otz, long *flag)
{
    long mac0;
    uint32_t f1, f2;
    gte_ldv3(v0, v1, v2);
    gte_rtpt();
    f1 = dw_gte_cfc2(31);
    gte_nclip();
    *flag = (long)(int32_t)f1;
    mac0 = (long)(int32_t)dw_gte_mfc2(24);
    if (mac0 <= 0) return mac0;
    dw_pgxp_st((uintptr_t)sxy0, 12);
    dw_pgxp_st((uintptr_t)sxy1, 13);
    dw_pgxp_st((uintptr_t)sxy2, 14);
    gte_ldv0(v3);
    gte_rtps();
    dw_pgxp_st((uintptr_t)sxy3, 14);
    *p = (long)(int32_t)dw_gte_mfc2(8);
    f2 = dw_gte_cfc2(31);
    *otz = (long)((int32_t)dw_gte_mfc2(19) >> 2);
    *flag = (long)(int32_t)(f2 | f1);
    return (long)(int32_t)(f2 | f1);
}

void NormalColorCol(SVECTOR *v0, CVECTOR *v1, CVECTOR *v2)
{
    gte_ldv0(v0);
    gte_ldrgb(v1);
    gte_nccs();
    gte_strgb(v2);
}

void NormalColorCol3(SVECTOR *v0, SVECTOR *v1, SVECTOR *v2, CVECTOR *v3, CVECTOR *v4,
                     CVECTOR *v5, CVECTOR *v6)
{
    gte_ldv3(v0, v1, v2);
    gte_ldrgb(v3);
    gte_ncct();
    gte_strgb3(v4, v5, v6);
}

/* projection distance (the GTE's H register, read as 16 bits unsigned) */
long ReadGeomScreen(void)
{
    return (long)(dw_gte_cfc2(26) & 0xFFFF);
}
