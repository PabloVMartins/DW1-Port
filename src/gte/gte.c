#include <stdlib.h>
#include "gte.h"

#include <stdio.h>

DwGte dw_gte;

/* ---- register names (indices into dr[] / cr[]) ---- */
enum {
    D_VXY0 = 0, D_VZ0, D_VXY1, D_VZ1, D_VXY2, D_VZ2, D_RGBC, D_OTZ,
    D_IR0, D_IR1, D_IR2, D_IR3, D_SXY0, D_SXY1, D_SXY2, D_SXYP,
    D_SZ0, D_SZ1, D_SZ2, D_SZ3, D_RGB0, D_RGB1, D_RGB2, D_RES1,
    D_MAC0, D_MAC1, D_MAC2, D_MAC3, D_IRGB, D_ORGB, D_LZCS, D_LZCR
};
enum {
    C_RT = 0, C_TRX = 5, C_L = 8, C_RBK = 13, C_LC = 16, C_RFC = 21,
    C_OFX = 24, C_OFY, C_H, C_DQA, C_DQB, C_ZSF3, C_ZSF4, C_FLAG
};

/* FLAG bits */
#define FL_ERR_MASK 0x7F87E000u
#define FL_IR0   12
#define FL_SY    13
#define FL_SX    14
#define FL_MAC0N 15
#define FL_MAC0P 16
#define FL_DIV   17
#define FL_SZ    18
#define FL_COLB  19 /* azul   */
#define FL_COLG  20
#define FL_COLR  21
#define FL_IR3   22
#define FL_IR2   23
#define FL_IR1   24

#define G (&dw_gte)
#define SETF(b) (G->cr[C_FLAG] |= (int32_t)(1u << (b)))

static uint32_t unr_table[257];
static int unr_ready;

static void init_unr(void)
{
    int i;
    for (i = 0; i <= 256; i++) {
        int v = ((0x40000 / (i + 0x100) + 1) / 2) - 0x101;
        unr_table[i] = v < 0 ? 0 : (uint32_t)v;
    }
    unr_ready = 1;
}

void dw_gte_reset(void)
{
    memset(&dw_gte, 0, sizeof(dw_gte));
    if (!unr_ready) init_unr();
}

/* ---------- decoding helpers ---------- */
static int16_t lo16(int32_t v) { return (int16_t)(v & 0xFFFF); }
static int16_t hi16(int32_t v) { return (int16_t)((uint32_t)v >> 16); }

/* element (i,j) of the matrix starting at control register base */
static int16_t mat_elem(int base, int i, int j)
{
    int idx = i * 3 + j;
    return lo16(G->cr[base + idx / 2] >> ((idx & 1) * 16));
}

static int16_t vec_elem(int v, int k) /* v: 0..2 = V0..V2, 3 = IR */
{
    if (v == 3) return (int16_t)G->dr[D_IR1 + k];
    return k == 0 ? lo16(G->dr[v * 2]) : k == 1 ? hi16(G->dr[v * 2]) : lo16(G->dr[v * 2 + 1]);
}

/* element of the matrix selected by mx (0=RT, 1=L, 2=LC, 3=documented garbage) */
static int16_t sel_elem(int mx, int i, int j)
{
    if (mx == 0) return mat_elem(C_RT, i, j);
    if (mx == 1) return mat_elem(C_L, i, j);
    if (mx == 2) return mat_elem(C_LC, i, j);
    {
        int16_t r = (int16_t)((G->dr[D_RGBC] & 0xFF) << 4);
        if (i == 0) return j == 0 ? (int16_t)-r : j == 1 ? r : (int16_t)G->dr[D_IR0];
        if (i == 1) return mat_elem(C_RT, 0, 2);
        return mat_elem(C_RT, 1, 1);
    }
}

/* ---------- saturation / overflow checks ---------- */
/* i = 1..3. Signed 44-bit sum; sets A1/A2/A3 (+ and -). */
static int64_t chk44(int i, int64_t v)
{
    if (v > 0x7FFFFFFFFFFLL) SETF(31 - i);
    else if (v < -0x80000000000LL) SETF(28 - i);
    return (int64_t)((uint64_t)v << 20) >> 20;
}

static int32_t sat_ir(int i, int32_t v, int lm)
{
    int32_t lo = lm ? 0 : -0x8000;
    if (v > 0x7FFF) { SETF(FL_IR1 - (i - 1)); return 0x7FFF; }
    if (v < lo)     { SETF(FL_IR1 - (i - 1)); return lo; }
    return v;
}

static int32_t mac0_store(int64_t v)
{
    if (v > 0x7FFFFFFFLL) SETF(FL_MAC0P);
    else if (v < -0x80000000LL) SETF(FL_MAC0N);
    return (int32_t)v;
}

static void set_mac_ir(int64_t acc[3], int sf, int lm)
{
    int i;
    for (i = 0; i < 3; i++) {
        int32_t m = (int32_t)(acc[i] >> (sf * 12));
        G->dr[D_MAC1 + i] = m;
        G->dr[D_IR1 + i] = sat_ir(i + 1, m, lm);
    }
}

static uint8_t sat_col(int comp, int32_t v) /* comp 0=R 1=G 2=B */
{
    if (v < 0)   { SETF(FL_COLR - comp); return 0; }
    if (v > 255) { SETF(FL_COLR - comp); return 255; }
    return (uint8_t)v;
}

static void push_color_from_mac(void)
{
    uint32_t r = sat_col(0, G->dr[D_MAC1] >> 4);
    uint32_t g = sat_col(1, G->dr[D_MAC2] >> 4);
    uint32_t b = sat_col(2, G->dr[D_MAC3] >> 4);
    uint32_t c = ((uint32_t)G->dr[D_RGBC] >> 24) & 0xFF;
    G->dr[D_RGB0] = G->dr[D_RGB1];
    G->dr[D_RGB1] = G->dr[D_RGB2];
    G->dr[D_RGB2] = (int32_t)(r | (g << 8) | (b << 16) | (c << 24));
}

static void push_sz(int64_t v)
{
    uint32_t s;
    if (v < 0) { SETF(FL_SZ); s = 0; }
    else if (v > 0xFFFF) { SETF(FL_SZ); s = 0xFFFF; }
    else s = (uint32_t)v;
    G->dr[D_SZ0] = G->dr[D_SZ1];
    G->dr[D_SZ1] = G->dr[D_SZ2];
    G->dr[D_SZ2] = G->dr[D_SZ3];
    G->dr[D_SZ3] = (int32_t)s;
}

static void shift_sxy_f(void)
{
    int k;
    for (k = 0; k < 2; k++) {
        G->sxy_fx[k] = G->sxy_fx[k + 1]; G->sxy_fy[k] = G->sxy_fy[k + 1]; G->sxy_fz[k] = G->sxy_fz[k + 1];
        G->sxy_i[k] = G->sxy_i[k + 1]; G->sxy_ok[k] = G->sxy_ok[k + 1]; G->sxy_id[k] = G->sxy_id[k + 1];
    }
    G->sxy_ok[2] = 0; G->sxy_id[2] = 0;
}

static void push_sxy(int32_t sx, int32_t sy, int ok, float fx, float fy, float fz, uint32_t id)
{
    G->dr[D_SXY0] = G->dr[D_SXY1];
    G->dr[D_SXY1] = G->dr[D_SXY2];
    G->dr[D_SXY2] = (int32_t)(((uint32_t)sx & 0xFFFF) | ((uint32_t)sy << 16));
    shift_sxy_f();
    G->sxy_ok[2] = (uint8_t)ok;
    G->sxy_fx[2] = fx; G->sxy_fy[2] = fy; G->sxy_fz[2] = fz;
    G->sxy_i[2] = G->dr[D_SXY2];
    G->sxy_id[2] = id;
    if (ok && dw_pgxp_enabled) {
        /* per-value cache: every polygon with this integer vertex uses the same precise
           position, even when the value reached the primitive through an untracked path
           (avoids gaps between neighbouring polygons) */
        extern void dw_pgxp_vcache_put(uint32_t v, float x, float y, float z, uint32_t id);
        dw_pgxp_vcache_put((uint32_t)G->dr[D_SXY2], fx, fy, dw_gs_model ? fz : 0, id);
    }
}

/* ---------- geometry precision: address -> position-with-fraction table ---------- */
int dw_pgxp_enabled, dw_pgxp_draw, dw_gs_model;
typedef struct { uint32_t addr, val; float x, y, z; uint32_t id, pass; } PgxpEnt;
uint32_t dw_pgxp_frame;   /* incremented for every frame shown (+2) */
/* Which drawing of the scene is being built: +1 when the buffers are swapped (the list just built is sent to the GPU right
   after), +2 when it is thrown away. A position only counts for the list it was made for: the next ones use the same
   addresses again, and something standing still where another one passed would take its fraction and shake. */
uint32_t dw_pgxp_pass;

/* vertex identity: source address + how many times it was already projected in this
   frame (the same source vertex can be used by several objects) */
#define OCC_BITS 15
static struct { uint32_t addr, stamp, n; } occ_tab[1 << OCC_BITS];
static uint32_t vertex_id(uint32_t src)
{
    uint32_t h, i, n, stk;
    char here;
    if (!src) return 0;
    /* source on the stack (shadows, effects): marked in bit 1 of the identity */
    stk = (src + 0x10000u > (uint32_t)(uintptr_t)&here && src < (uint32_t)(uintptr_t)&here + 0x100000u) ? 2u : 0u;
    h = (src * 2654435761u) >> (32 - OCC_BITS);
    for (i = 0; i < 8; i++) {
        uint32_t k = (h + i) & ((1u << OCC_BITS) - 1);
        if (occ_tab[k].stamp != dw_pgxp_frame || occ_tab[k].addr == src) {
            if (occ_tab[k].stamp != dw_pgxp_frame) { occ_tab[k].stamp = dw_pgxp_frame; occ_tab[k].addr = src; occ_tab[k].n = 0; }
            n = occ_tab[k].n++;
            h = src * 0x9E3779B1u ^ (n + 1) * 0x85EBCA77u;
            h ^= h >> 15; h *= 0xC2B2AE3Du; h ^= h >> 13;
            return (h & ~3u) | 1u | stk;
        }
    }
    return 0;
}

int dw_gte_area(double *a)
{
    const float *x = G->sxy_fx, *y = G->sxy_fy;
    if (!G->sxy_ok[0] || !G->sxy_ok[1] || !G->sxy_ok[2]) return 0;
    *a = ((double)x[1] - x[0]) * ((double)y[2] - y[0]) - ((double)y[1] - y[0]) * ((double)x[2] - x[0]);
    return 1;
}

void dw_gte_ldv(int reg, uintptr_t addr)
{
    dw_gte_mtc2(reg, DW_LD32(addr));
    if (reg == 0 || reg == 2 || reg == 4) {
        /* vertices built on the stack (shadows, effects) work too: the identity uses
           address + order of use in the frame, which repeats from one frame to the next */
        G->vsrc[reg >> 1] = (uint32_t)addr;
    }
}
#define PGXP_BITS 18
static PgxpEnt *pgxp_tab;

void dw_pgxp_st(uintptr_t addr, int reg)
{
    uint32_t v = dw_gte_mfc2(reg);
    int k = reg - D_SXY0;
    DW_ST32(addr, v);
    if (!dw_pgxp_enabled || k < 0 || k > 2) return;
    if (!pgxp_tab) {
        pgxp_tab = (PgxpEnt *)calloc((size_t)1 << PGXP_BITS, sizeof *pgxp_tab);
        if (!pgxp_tab) { dw_pgxp_enabled = 0; return; }
    }
    {
        PgxpEnt *e = &pgxp_tab[((uint32_t)addr >> 2) & ((1u << PGXP_BITS) - 1)];
        if (G->sxy_ok[k] && G->sxy_i[k] == (int32_t)v) {
            e->addr = (uint32_t)addr; e->val = v; e->x = G->sxy_fx[k]; e->y = G->sxy_fy[k]; e->z = dw_gs_model ? G->sxy_fz[k] : 0;
            e->id = G->sxy_id[k]; e->pass = dw_pgxp_pass;
        } else if (e->addr == (uint32_t)addr) e->addr = 0;
    }
}

void dw_pgxp_move(const void *addr, uint32_t old, uint32_t val, float x, float y)
{
    PgxpEnt *e;
    if (!dw_pgxp_enabled) return;
    if (!pgxp_tab) {
        pgxp_tab = (PgxpEnt *)calloc((size_t)1 << PGXP_BITS, sizeof *pgxp_tab);
        if (!pgxp_tab) { dw_pgxp_enabled = 0; return; }
    }
    e = &pgxp_tab[((uint32_t)(uintptr_t)addr >> 2) & ((1u << PGXP_BITS) - 1)];
    /* not a vertex projected by the GTE (2D drawing): z = -1 */
    if (e->addr != (uint32_t)(uintptr_t)addr || e->val != old) { e->addr = (uint32_t)(uintptr_t)addr; e->z = -1; e->id = 0; }
    e->val = val; e->x = x; e->y = y; e->pass = dw_pgxp_pass;
}

void dw_pgxp_cp(void *dst, const void *src)
{
    uint32_t v, id;
    float x, y, z;
    memcpy(&v, src, 4);
    memcpy(dst, &v, 4);
    if (!pgxp_tab) return;
    {
        PgxpEnt *e = &pgxp_tab[((uint32_t)(uintptr_t)dst >> 2) & ((1u << PGXP_BITS) - 1)];
        if (dw_pgxp_lookup_id(src, v, &x, &y, &z, &id)) { e->addr = (uint32_t)(uintptr_t)dst; e->val = v; e->x = x; e->y = y; e->z = z; e->id = id; e->pass = dw_pgxp_pass; }
        else if (e->addr == (uint32_t)(uintptr_t)dst) e->addr = 0;
    }
}

#define VC_BITS 16
static PgxpEnt *vcache;
void dw_pgxp_vcache_put(uint32_t v, float x, float y, float z, uint32_t id)
{
    PgxpEnt *e;
    if (!vcache) { vcache = (PgxpEnt *)calloc((size_t)1 << VC_BITS, sizeof *vcache); if (!vcache) return; }
    e = &vcache[(v * 2654435761u) >> (32 - VC_BITS)];
    e->addr = dw_pgxp_frame | 1u; e->val = v; e->x = x; e->y = y; e->z = z; e->id = id;
}
int dw_pgxp_vcache_get(uint32_t v, float *x, float *y, float *z, uint32_t *id)
{
    const PgxpEnt *e;
    if (!vcache) return 0;
    e = &vcache[(v * 2654435761u) >> (32 - VC_BITS)];
    if (!e->addr || e->val != v || (dw_pgxp_frame | 1u) - e->addr > 2u) return 0;
    *x = e->x; *y = e->y; *z = e->z; *id = e->id;
    return 1;
}

int dw_pgxp_lookup_id(const void *addr, uint32_t val, float *fx, float *fy, float *fz, uint32_t *id)
{
    const PgxpEnt *e;
    if (!pgxp_tab) return 0;
    e = &pgxp_tab[((uint32_t)(uintptr_t)addr >> 2) & ((1u << PGXP_BITS) - 1)];
    if (e->addr != (uint32_t)(uintptr_t)addr || e->val != val || dw_pgxp_pass - e->pass > 1u) return 0;
    *fx = e->x; *fy = e->y; *fz = e->z; *id = e->id;
    return 1;
}
int dw_pgxp_lookup(const void *addr, uint32_t val, float *fx, float *fy, float *fz)
{
    uint32_t id;
    return dw_pgxp_lookup_id(addr, val, fx, fy, fz, &id);
}

/* GTE fixed-point division (Newton-Raphson with the UNR table) */
uint32_t dw_gte_divide(uint32_t h, uint32_t sz3)
{
    if (h < sz3 * 2) {
        int z = 0;
        uint64_t n, d, u, q;
        uint32_t t = sz3;
        while (z < 16 && !(t & 0x8000)) { t <<= 1; z++; }
        n = (uint64_t)h << z;
        d = (uint64_t)sz3 << z;
        u = unr_table[(d - 0x7FC0) >> 7] + 0x101;
        d = (0x2000080u - d * u) >> 8;
        d = (0x80u + d * u) >> 8;
        q = (n * d + 0x8000) >> 16;
        return q > 0x1FFFF ? 0x1FFFF : (uint32_t)q;
    }
    SETF(FL_DIV);
    return 0x1FFFF;
}

/* ---------- comandos ---------- */

/* MAC = (translation<<12 + M*V) >> (sf*12), with the FC particularities. */
static void cmd_mvmva(int sf, int mx, int v, int cv, int lm)
{
    int64_t acc[3];
    int i;
    for (i = 0; i < 3; i++) {
        int32_t tr = cv == 0 ? G->cr[C_TRX + i] : cv == 1 ? G->cr[C_RBK + i] : cv == 2 ? G->cr[C_RFC + i] : 0;
        int64_t a = (int64_t)tr << 12;
        if (cv == 2) {
            /* hardware bug: the 1st term only affects the flags; the result uses the other two */
            int64_t t = chk44(i + 1, a + (int64_t)sel_elem(mx, i, 0) * vec_elem(v, 0));
            (void)sat_ir(i + 1, (int32_t)(t >> (sf * 12)), 0);
            a = chk44(i + 1, (int64_t)sel_elem(mx, i, 1) * vec_elem(v, 1));
            a = chk44(i + 1, a + (int64_t)sel_elem(mx, i, 2) * vec_elem(v, 2));
        } else {
            a = chk44(i + 1, a + (int64_t)sel_elem(mx, i, 0) * vec_elem(v, 0));
            a = chk44(i + 1, a + (int64_t)sel_elem(mx, i, 1) * vec_elem(v, 1));
            a = chk44(i + 1, a + (int64_t)sel_elem(mx, i, 2) * vec_elem(v, 2));
        }
        acc[i] = a;
    }
    set_mac_ir(acc, sf, lm);
}

static void cmd_rtp(int n, int sf, int lm, int last)
{
    int64_t acc[3];
    int i;
    int32_t ir3_flagval;
    uint32_t div;
    int64_t m0;

    for (i = 0; i < 3; i++) {
        int64_t a = (int64_t)G->cr[C_TRX + i] << 12;
        a = chk44(i + 1, a + (int64_t)mat_elem(C_RT, i, 0) * vec_elem(n, 0));
        a = chk44(i + 1, a + (int64_t)mat_elem(C_RT, i, 1) * vec_elem(n, 1));
        a = chk44(i + 1, a + (int64_t)mat_elem(C_RT, i, 2) * vec_elem(n, 2));
        acc[i] = a;
    }
    G->dr[D_MAC1] = (int32_t)(acc[0] >> (sf * 12));
    G->dr[D_MAC2] = (int32_t)(acc[1] >> (sf * 12));
    G->dr[D_MAC3] = (int32_t)(acc[2] >> (sf * 12));
    G->dr[D_IR1] = sat_ir(1, G->dr[D_MAC1], lm);
    G->dr[D_IR2] = sat_ir(2, G->dr[D_MAC2], lm);
    /* IR3: the flag uses MAC3>>12 with fixed limits, the value uses lm */
    ir3_flagval = (int32_t)(acc[2] >> 12);
    if (ir3_flagval > 0x7FFF || ir3_flagval < -0x8000) SETF(FL_IR3);
    {
        int32_t lo = lm ? 0 : -0x8000, v = G->dr[D_MAC3];
        G->dr[D_IR3] = v > 0x7FFF ? 0x7FFF : v < lo ? lo : v;
    }
    push_sz(acc[2] >> 12);

    div = dw_gte_divide((uint16_t)G->cr[C_H], (uint16_t)G->dr[D_SZ3]);

    m0 = (int64_t)div * (int16_t)G->dr[D_IR1] + G->cr[C_OFX];
    G->dr[D_MAC0] = mac0_store(m0);
    {
        int32_t sx = (int32_t)(m0 >> 16);
        int32_t sy;
        int ok = 1;
        float fx = 0, fy = 0, fz = (float)((double)acc[2] / 4096.0);
        if (sx > 0x3FF) { SETF(FL_SX); sx = 0x3FF; ok = 0; } else if (sx < -0x400) { SETF(FL_SX); sx = -0x400; ok = 0; }
        m0 = (int64_t)div * (int16_t)G->dr[D_IR2] + G->cr[C_OFY];
        G->dr[D_MAC0] = mac0_store(m0);
        sy = (int32_t)(m0 >> 16);
        if (sy > 0x3FF) { SETF(FL_SY); sy = 0x3FF; ok = 0; } else if (sy < -0x400) { SETF(FL_SY); sy = -0x400; ok = 0; }
        if (ok && dw_pgxp_enabled) {
            /* same computation, but with the camera coordinate untruncated (MAC with 12 fractional
               bits when sf=0) and without discarding the screen fraction */
            double ix = (double)acc[0] / (sf ? 4096.0 : 1.0), iy = (double)acc[1] / (sf ? 4096.0 : 1.0);
            if (ix > 32767 || ix < -32768 || iy > 32767 || iy < -32768) ok = 0;
            else {
                fx = (float)((div * ix + G->cr[C_OFX]) / 65536.0);
                fy = (float)((div * iy + G->cr[C_OFY]) / 65536.0);
                /* sanity: it must round down to the same pixel (or a neighbour) */
                if (fx < sx - 1 || fx > sx + 2 || fy < sy - 1 || fy > sy + 2) ok = 0;
            }
        } else ok = 0;
        if (fz < 1.0f) ok = 0;
        push_sxy(sx, sy, ok, fx, fy, fz, dw_pgxp_enabled ? vertex_id(G->vsrc[n]) : 0);
    }
    (void)last;
    m0 = (int64_t)div * (int16_t)G->cr[C_DQA] + G->cr[C_DQB];
    G->dr[D_MAC0] = mac0_store(m0);
    {
        int32_t ir0 = (int32_t)(m0 >> 12);
        if (ir0 > 0x1000) { SETF(FL_IR0); ir0 = 0x1000; } else if (ir0 < 0) { SETF(FL_IR0); ir0 = 0; }
        G->dr[D_IR0] = ir0;
    }
}

static void cmd_nclip(void)
{
    int32_t sx0 = lo16(G->dr[D_SXY0]), sy0 = hi16(G->dr[D_SXY0]);
    int32_t sx1 = lo16(G->dr[D_SXY1]), sy1 = hi16(G->dr[D_SXY1]);
    int32_t sx2 = lo16(G->dr[D_SXY2]), sy2 = hi16(G->dr[D_SXY2]);
    int64_t v = (int64_t)sx0 * sy1 + (int64_t)sx1 * sy2 + (int64_t)sx2 * sy0
              - (int64_t)sx0 * sy2 - (int64_t)sx1 * sy0 - (int64_t)sx2 * sy1;
    G->dr[D_MAC0] = mac0_store(v);
}

static void cmd_op(int sf, int lm)
{
    int32_t d1 = mat_elem(C_RT, 0, 0), d2 = mat_elem(C_RT, 1, 1), d3 = mat_elem(C_RT, 2, 2);
    int32_t i1 = (int16_t)G->dr[D_IR1], i2 = (int16_t)G->dr[D_IR2], i3 = (int16_t)G->dr[D_IR3];
    int64_t acc[3];
    acc[0] = chk44(1, (int64_t)i3 * d2 - (int64_t)i2 * d3);
    acc[1] = chk44(2, (int64_t)i1 * d3 - (int64_t)i3 * d1);
    acc[2] = chk44(3, (int64_t)i2 * d1 - (int64_t)i1 * d2);
    set_mac_ir(acc, sf, lm);
}

static void cmd_sqr(int sf, int lm)
{
    int64_t acc[3];
    int i;
    for (i = 0; i < 3; i++) {
        int64_t v = (int16_t)G->dr[D_IR1 + i];
        acc[i] = chk44(i + 1, v * v);
    }
    set_mac_ir(acc, sf, lm);
}

static void cmd_avsz(int four)
{
    int64_t v;
    if (four) {
        v = (int64_t)(int16_t)G->cr[C_ZSF4] * ((uint16_t)G->dr[D_SZ0] + (uint16_t)G->dr[D_SZ1] +
                                                (uint16_t)G->dr[D_SZ2] + (uint16_t)G->dr[D_SZ3]);
    } else {
        v = (int64_t)(int16_t)G->cr[C_ZSF3] * ((uint16_t)G->dr[D_SZ1] + (uint16_t)G->dr[D_SZ2] +
                                                (uint16_t)G->dr[D_SZ3]);
    }
    G->dr[D_MAC0] = mac0_store(v);
    v >>= 12;
    if (v < 0) { SETF(FL_SZ); v = 0; } else if (v > 0xFFFF) { SETF(FL_SZ); v = 0xFFFF; }
    G->dr[D_OTZ] = (int32_t)v;
}

/* MAC += (FC - MAC) * IR0, in the hardware's form */
static void interpolate_fc(int64_t acc[3], int sf)
{
    int i;
    for (i = 0; i < 3; i++) {
        int64_t d = chk44(i + 1, ((int64_t)G->cr[C_RFC + i] << 12) - acc[i]);
        int32_t t = sat_ir(i + 1, (int32_t)(d >> (sf * 12)), 0);
        acc[i] = chk44(i + 1, (int64_t)t * (int16_t)G->dr[D_IR0] + acc[i]);
    }
}

static void finish_color(int64_t acc[3], int sf, int lm)
{
    set_mac_ir(acc, sf, lm);
    push_color_from_mac();
}

/* common part of NCS/NCCS/NCDS: light + ambient colour */
static void light_stage(int n, int sf, int lm)
{
    int64_t acc[3];
    int i;
    cmd_mvmva(sf, 1, n, 3, lm);              /* L * Vn */
    for (i = 0; i < 3; i++) {
        int64_t a = (int64_t)G->cr[C_RBK + i] << 12;
        a = chk44(i + 1, a + (int64_t)mat_elem(C_LC, i, 0) * (int16_t)G->dr[D_IR1]);
        a = chk44(i + 1, a + (int64_t)mat_elem(C_LC, i, 1) * (int16_t)G->dr[D_IR2]);
        a = chk44(i + 1, a + (int64_t)mat_elem(C_LC, i, 2) * (int16_t)G->dr[D_IR3]);
        acc[i] = a;
    }
    set_mac_ir(acc, sf, lm);
}

static void rgb_times_ir(int64_t acc[3])
{
    uint32_t c = (uint32_t)G->dr[D_RGBC];
    acc[0] = chk44(1, ((int64_t)(c & 0xFF) * (int16_t)G->dr[D_IR1]) << 4);
    acc[1] = chk44(2, ((int64_t)((c >> 8) & 0xFF) * (int16_t)G->dr[D_IR2]) << 4);
    acc[2] = chk44(3, ((int64_t)((c >> 16) & 0xFF) * (int16_t)G->dr[D_IR3]) << 4);
}

static void cmd_ncs(int n, int sf, int lm)
{
    light_stage(n, sf, lm);
    {
        /* MAC is already shifted by light_stage; the colour comes straight from MAC */
        push_color_from_mac();
    }
}

static void cmd_nccs(int n, int sf, int lm)
{
    int64_t acc[3];
    light_stage(n, sf, lm);
    rgb_times_ir(acc);
    finish_color(acc, sf, lm);
}

static void cmd_ncds(int n, int sf, int lm)
{
    int64_t acc[3];
    light_stage(n, sf, lm);
    rgb_times_ir(acc);
    interpolate_fc(acc, sf);
    finish_color(acc, sf, lm);
}

static void cmd_cc(int sf, int lm)
{
    int64_t acc[3];
    int i;
    for (i = 0; i < 3; i++) {
        int64_t a = (int64_t)G->cr[C_RBK + i] << 12;
        a = chk44(i + 1, a + (int64_t)mat_elem(C_LC, i, 0) * (int16_t)G->dr[D_IR1]);
        a = chk44(i + 1, a + (int64_t)mat_elem(C_LC, i, 1) * (int16_t)G->dr[D_IR2]);
        a = chk44(i + 1, a + (int64_t)mat_elem(C_LC, i, 2) * (int16_t)G->dr[D_IR3]);
        acc[i] = a;
    }
    set_mac_ir(acc, sf, lm);
    rgb_times_ir(acc);
    finish_color(acc, sf, lm);
}

static void cmd_cdp(int sf, int lm)
{
    int64_t acc[3];
    int i;
    for (i = 0; i < 3; i++) {
        int64_t a = (int64_t)G->cr[C_RBK + i] << 12;
        a = chk44(i + 1, a + (int64_t)mat_elem(C_LC, i, 0) * (int16_t)G->dr[D_IR1]);
        a = chk44(i + 1, a + (int64_t)mat_elem(C_LC, i, 1) * (int16_t)G->dr[D_IR2]);
        a = chk44(i + 1, a + (int64_t)mat_elem(C_LC, i, 2) * (int16_t)G->dr[D_IR3]);
        acc[i] = a;
    }
    set_mac_ir(acc, sf, lm);
    rgb_times_ir(acc);
    interpolate_fc(acc, sf);
    finish_color(acc, sf, lm);
}

static void cmd_dpc(uint32_t rgb, int sf, int lm)
{
    int64_t acc[3];
    acc[0] = (int64_t)(rgb & 0xFF) << 16;
    acc[1] = (int64_t)((rgb >> 8) & 0xFF) << 16;
    acc[2] = (int64_t)((rgb >> 16) & 0xFF) << 16;
    interpolate_fc(acc, sf);
    finish_color(acc, sf, lm);
}

static void cmd_intpl(int sf, int lm)
{
    int64_t acc[3];
    int i;
    for (i = 0; i < 3; i++) acc[i] = (int64_t)(int16_t)G->dr[D_IR1 + i] << 12;
    interpolate_fc(acc, sf);
    finish_color(acc, sf, lm);
}

static void cmd_dcpl(int sf, int lm)
{
    int64_t acc[3];
    rgb_times_ir(acc);
    interpolate_fc(acc, sf);
    finish_color(acc, sf, lm);
}

static void cmd_gpf(int sf, int lm, int gpl)
{
    int64_t acc[3];
    int i;
    for (i = 0; i < 3; i++) {
        int64_t base = gpl ? ((int64_t)G->dr[D_MAC1 + i] << (sf * 12)) : 0;
        acc[i] = chk44(i + 1, base + (int64_t)(int16_t)G->dr[D_IR0] * (int16_t)G->dr[D_IR1 + i]);
    }
    finish_color(acc, sf, lm);
}

void dw_gte_cop2(uint32_t cmd)
{
    int sf = (cmd >> 19) & 1, mx = (cmd >> 17) & 3, v = (cmd >> 15) & 3, cv = (cmd >> 13) & 3;
    int lm = (cmd >> 10) & 1;

    if (!unr_ready) init_unr();
    G->cr[C_FLAG] = 0;
    switch (cmd & 0x3F) {
    case 0x01: cmd_rtp(0, sf, lm, 1); break;
    case 0x06: cmd_nclip(); break;
    case 0x0C: cmd_op(sf, lm); break;
    case 0x10: cmd_dpc((uint32_t)G->dr[D_RGBC], sf, lm); break;
    case 0x11: cmd_intpl(sf, lm); break;
    case 0x12: cmd_mvmva(sf, mx, v, cv, lm); break;
    case 0x13: cmd_ncds(0, sf, lm); break;
    case 0x14: cmd_cdp(sf, lm); break;
    case 0x16: cmd_ncds(0, sf, lm); cmd_ncds(1, sf, lm); cmd_ncds(2, sf, lm); break;
    case 0x1B: cmd_nccs(0, sf, lm); break;
    case 0x1C: cmd_cc(sf, lm); break;
    case 0x1E: cmd_ncs(0, sf, lm); break;
    case 0x20: cmd_ncs(0, sf, lm); cmd_ncs(1, sf, lm); cmd_ncs(2, sf, lm); break;
    case 0x28: cmd_sqr(sf, lm); break;
    case 0x29: cmd_dcpl(sf, lm); break;
    case 0x2A: cmd_dpc((uint32_t)G->dr[D_RGB0], sf, lm);
               cmd_dpc((uint32_t)G->dr[D_RGB0], sf, lm);
               cmd_dpc((uint32_t)G->dr[D_RGB0], sf, lm); break;
    case 0x2D: cmd_avsz(0); break;
    case 0x2E: cmd_avsz(1); break;
    case 0x30: cmd_rtp(0, sf, lm, 0); cmd_rtp(1, sf, lm, 0); cmd_rtp(2, sf, lm, 1); break;
    case 0x3D: cmd_gpf(sf, lm, 0); break;
    case 0x3E: cmd_gpf(sf, lm, 1); break;
    case 0x3F: cmd_nccs(0, sf, lm); cmd_nccs(1, sf, lm); cmd_nccs(2, sf, lm); break;
    default:
        G->unimplemented++;
        fprintf(stderr, "GTE: command 0x%02X not implemented\n", (unsigned)(cmd & 0x3F));
        break;
    }
}

/* ---------- acesso a registradores ---------- */
static uint32_t orgb_value(void)
{
    int i;
    uint32_t r = 0;
    for (i = 0; i < 3; i++) {
        int32_t c = (int16_t)G->dr[D_IR1 + i] / 0x80;
        if (c < 0) c = 0; else if (c > 0x1F) c = 0x1F;
        r |= (uint32_t)c << (5 * i);
    }
    return r;
}

void dw_gte_mtc2(int reg, uint32_t v)
{
    if (reg == 0 || reg == 2 || reg == 4) G->vsrc[reg >> 1] = 0;
    switch (reg) {
    case D_VZ0: case D_VZ1: case D_VZ2:
    case D_IR0: case D_IR1: case D_IR2: case D_IR3:
        G->dr[reg] = (int16_t)v; break;
    case D_OTZ: case D_SZ0: case D_SZ1: case D_SZ2: case D_SZ3:
        G->dr[reg] = (int32_t)(v & 0xFFFF); break;
    case D_SXYP:
        G->dr[D_SXY0] = G->dr[D_SXY1];
        G->dr[D_SXY1] = G->dr[D_SXY2];
        G->dr[D_SXY2] = (int32_t)v;
        shift_sxy_f();
        G->dr[D_SXYP] = (int32_t)v;
        break;
    case D_IRGB:
        G->dr[D_IRGB] = (int32_t)(v & 0x7FFF);
        G->dr[D_IR1] = (int32_t)(v & 0x1F) * 0x80;
        G->dr[D_IR2] = (int32_t)((v >> 5) & 0x1F) * 0x80;
        G->dr[D_IR3] = (int32_t)((v >> 10) & 0x1F) * 0x80;
        break;
    case D_ORGB: case D_LZCR: break; /* read-only */
    case D_LZCS: {
        uint32_t x = (int32_t)v < 0 ? ~v : v;
        int n = 0;
        while (n < 32 && !(x & 0x80000000u)) { x <<= 1; n++; }
        G->dr[D_LZCS] = (int32_t)v;
        G->dr[D_LZCR] = n;
        break;
    }
    default: G->dr[reg] = (int32_t)v; break;
    }
}

uint32_t dw_gte_mfc2(int reg)
{
    switch (reg) {
    case D_SXYP: return (uint32_t)G->dr[D_SXY2];
    case D_IRGB: case D_ORGB: return orgb_value();
    default: return (uint32_t)G->dr[reg];
    }
}

void dw_gte_ctc2(int reg, uint32_t v)
{
    if (reg == C_FLAG) G->cr[reg] = (int32_t)(v & 0x7FFFF000u);
    else G->cr[reg] = (int32_t)v;
}

uint32_t dw_gte_cfc2(int reg)
{
    uint32_t v = (uint32_t)G->cr[reg];
    switch (reg) {
    case 4: case 12: case 20: case C_H: case C_DQA: case C_ZSF3: case C_ZSF4:
        return (uint32_t)(int32_t)(int16_t)v;
    case C_FLAG:
        if (v & FL_ERR_MASK) v |= 0x80000000u;
        return v;
    default: return v;
    }
}
