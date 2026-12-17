/* libgs: desenho de TMD com subdivisao recursiva (GsTMDdiv*) e os auxiliares RCpoly / Add_Prim.
   Cada funcao espelha o codigo original (endereco indicado) e e conferida pelo verificador
   tools/oracle/verify_gs_div.c.

   Organizacao do scratch (8o argumento; 0x1F800000 no original):
     0..23   DivPar   (ndiv, largura, altura, clut, tpage, palavra cor+codigo, entrada da OT)
             ndiv/largura/altura sao escritos por GsSortObject4J (GsNDIV, HWD0, VWD0)
     24..    vertices do poligono original (3 ou 4 DivV de 24 bytes)
     96/120  nos da recursao (DivN3 de 88 bytes / DivN4 de 140 bytes), um por nivel

   Os auxiliares originais usam convencao propria (a0=pacote, a1=DivPar, a2=nivel, a3=no;
   Add_Prim recebe os vertices em t0..t3); aqui viram funcoes C comuns.
   Variantes sem normal (TN*) nao recebem o argumento das normais:
     (prim, vert, pacote, n, shift, ot, scratch). */
#include "gs_internal.h"

extern u_long GsTON;

/* vertice de trabalho (24 bytes) */
typedef struct DivV {
    short vx, vy, vz, pad;  /* 0: copia do SVECTOR */
    u_long uv;              /* 8: u, v (+ cba/tsb da primitiva) */
    u_long col;             /* 12: r, g, b, codigo (so nos gouraud) */
    u_long sxy;             /* 16 */
    u_long sz;              /* 20 */
} DivV;

/* bloco de parametros no inicio do scratch (24 bytes) */
typedef struct DivPar {
    u_long ndiv, w, h;
    u_short clut, tpage;
    u_long code;            /* r, g, b, codigo do pacote */
    u_long *ot;             /* entrada da OT onde os pacotes sao ligados */
} DivPar;

/* ps[] e ra guardam os mesmos valores de 32 bits que o original deixa no scratch
   (enderecos PSX dos vertices pais e o endereco de retorno salvo): o resto desses bytes
   e lido depois como cor "lixo" pelos Add_Prim gouraud (byte 15 dos vertices medios) */
typedef struct DivN3 { DivV v[3]; u_long ps[3]; u_long ra; } DivN3;  /* 88 bytes */
typedef struct DivN4 { DivV v[5]; u_long ps[4]; u_long ra; } DivN4;  /* 140 bytes */

/* endereco PSX que o scratch do host representa (0x1F800000 no jogo; os verificadores
   trocam pelo endereco do buffer emulado) */
u_long dw_gs_scratch_psx = 0x1F800000;
static u_char *div_scr;     /* scratch do host da chamada atual */
#define TOPSX(ptr) (dw_gs_scratch_psx + (u_long)((u_char *)(ptr) - div_scr))
#define NP(nd, i)  ((DivV *)(div_scr + ((nd)->ps[i] - dw_gs_scratch_psx)))

/* o layout precisa bater com o original (executavel de 32 bits) */
typedef char div_chk_v[sizeof(DivV) == 24 ? 1 : -1];
typedef char div_chk_p[sizeof(DivPar) == 24 ? 1 : -1];
typedef char div_chk_n3[sizeof(DivN3) == 88 ? 1 : -1];
typedef char div_chk_n4[sizeof(DivN4) == 140 ? 1 : -1];

#define B(x, i) (((u_char *)&(x))[i])
#define LD32(p) DW_LD32((uintptr_t)(p))
#define LD16(p) DW_LD16((uintptr_t)(p))

/* registradores do GTE */
enum { R_VXY0 = 0, R_VZ0, R_VXY1, R_VZ1, R_VXY2, R_VZ2, R_OTZ = 7, R_IR0 = 8,
       R_SXY0 = 12, R_SXY1, R_SXY2, R_SZ0 = 16, R_SZ1, R_SZ2, R_SZ3, R_MAC0 = 24 };
enum { C_OFX = 24, C_OFY = 25, C_H = 26, C_FLAG = 31 };
#define CMD_RTPS  0x0180001
#define CMD_RTPT  0x0280030
#define CMD_NCLIP 0x1400006
#define CMD_AVSZ3 0x158002D
#define CMD_AVSZ4 0x168002E

static void ld_v(int r, const DivV *v)
{
    G_MTC2(r, LD32(&v->vx));
    G_MTC2(r + 1, LD32(&v->vz));
}

/* ---- rotinas da libgte usadas aqui (mesma sequencia de GTE do original) ---- */

/* 0x8009B684 */
static long div_RotAverageNclip3(DivV *v0, DivV *v1, DivV *v2, u_long *sxy0, u_long *sxy1,
                             u_long *sxy2, long *p, long *otz, long *flag)
{
    long r;
    ld_v(R_VXY0, v0); ld_v(R_VXY1, v1); ld_v(R_VXY2, v2);
    G_CMD(CMD_RTPT);
    *flag = G_CFC2(C_FLAG);
    G_CMD(CMD_NCLIP);
    r = (int32_t)G_MFC2(R_MAC0);
    if (r > 0) {
        dw_pgxp_st((uintptr_t)sxy0, R_SXY0); dw_pgxp_st((uintptr_t)sxy1, R_SXY1); dw_pgxp_st((uintptr_t)sxy2, R_SXY2);
        *p = G_MFC2(R_IR0);
        G_CMD(CMD_AVSZ3);
        *otz = G_MFC2(R_OTZ);
    }
    return r;
}

/* 0x8009B4E4 */
static long div_RotAverage3(DivV *v0, DivV *v1, DivV *v2, u_long *sxy0, u_long *sxy1, u_long *sxy2,
                        long *p, long *flag)
{
    ld_v(R_VXY0, v0); ld_v(R_VXY1, v1); ld_v(R_VXY2, v2);
    G_CMD(CMD_RTPT);
    dw_pgxp_st((uintptr_t)sxy0, R_SXY0); dw_pgxp_st((uintptr_t)sxy1, R_SXY1); dw_pgxp_st((uintptr_t)sxy2, R_SXY2);
    *flag = G_CFC2(C_FLAG);
    *p = G_MFC2(R_IR0);
    G_CMD(CMD_AVSZ3);
    return G_MFC2(R_OTZ);
}

/* 0x8009B714 */
static long div_RotAverageNclip4(DivV *v0, DivV *v1, DivV *v2, DivV *v3, u_long *sxy0, u_long *sxy1,
                             u_long *sxy2, u_long *sxy3, long *p, long *otz, long *flag)
{
    long r;
    u_long f1;
    ld_v(R_VXY0, v0); ld_v(R_VXY1, v1); ld_v(R_VXY2, v2);
    G_CMD(CMD_RTPT);
    f1 = G_CFC2(C_FLAG);
    *flag = f1;
    G_CMD(CMD_NCLIP);
    r = (int32_t)G_MFC2(R_MAC0);
    if (r > 0) {
        dw_pgxp_st((uintptr_t)sxy0, R_SXY0); dw_pgxp_st((uintptr_t)sxy1, R_SXY1); dw_pgxp_st((uintptr_t)sxy2, R_SXY2);
        ld_v(R_VXY0, v3);
        G_CMD(CMD_RTPS);
        dw_pgxp_st((uintptr_t)sxy3, R_SXY2);
        *p = G_MFC2(R_IR0);
        *flag = G_CFC2(C_FLAG) | f1;
        G_CMD(CMD_AVSZ4);
        *otz = G_MFC2(R_OTZ);
    }
    return r;
}

/* 0x8009B2B0 */
static void div_ReadSZfifo3(u_long *z0, u_long *z1, u_long *z2)
{
    *z0 = G_MFC2(R_SZ1); *z1 = G_MFC2(R_SZ2); *z2 = G_MFC2(R_SZ3);
}

/* 0x8009B2D0 */
static void div_ReadSZfifo4(u_long *z0, u_long *z1, u_long *z2, u_long *z3)
{
    *z0 = G_MFC2(R_SZ0); *z1 = G_MFC2(R_SZ1); *z2 = G_MFC2(R_SZ2); *z3 = G_MFC2(R_SZ3);
}

/* ---- Add_Prim: monta um pacote e liga na entrada da OT de par ---- */

static u_long link_ot(DivPar *par, void *pk, u_long len)
{
    u_long old = *par->ot;
    *par->ot = DW_ADDR24(pk);
    return old | len;
}

/* 0x8009F5EC */
static u_long *Add_Prim_FT3(u_long *pk, DivPar *par, DivV *a, DivV *b, DivV *c)
{
    pk[3] = (u_short)a->uv + ((u_long)par->clut << 16);
    pk[5] = (u_short)b->uv + ((u_long)par->tpage << 16);
    pk[7] = (u_short)c->uv;
    pk[1] = par->code;
    dw_pgxp_cp(&pk[2], &a->sxy); dw_pgxp_cp(&pk[4], &b->sxy); dw_pgxp_cp(&pk[6], &c->sxy);
    pk[0] = link_ot(par, pk, 0x07000000);
    return pk + 8;
}

/* 0x8009FA74 */
static u_long *Add_Prim_GT3(u_long *pk, DivPar *par, DivV *a, DivV *b, DivV *c)
{
    pk[3] = (u_short)a->uv + ((u_long)par->clut << 16);
    pk[6] = (u_short)b->uv + ((u_long)par->tpage << 16);
    pk[9] = (u_short)c->uv;
    B(a->col, 3) = B(par->code, 3);
    dw_pgxp_cp(&pk[2], &a->sxy); dw_pgxp_cp(&pk[5], &b->sxy); dw_pgxp_cp(&pk[8], &c->sxy);
    {
        u_long tag = link_ot(par, pk, 0x09000000);
        pk[1] = a->col; pk[4] = b->col; pk[7] = c->col;
        pk[0] = tag;
    }
    return pk + 10;
}

/* 0x8009FF90 */
static u_long *Add_Prim_FT4(u_long *pk, DivPar *par, DivV *a, DivV *b, DivV *c, DivV *d)
{
    pk[3] = (u_short)a->uv + ((u_long)par->clut << 16);
    pk[5] = (u_short)b->uv + ((u_long)par->tpage << 16);
    pk[7] = (u_short)c->uv;
    pk[9] = (u_short)d->uv;
    pk[1] = par->code;
    dw_pgxp_cp(&pk[2], &a->sxy); dw_pgxp_cp(&pk[4], &b->sxy); dw_pgxp_cp(&pk[6], &c->sxy); dw_pgxp_cp(&pk[8], &d->sxy);
    pk[0] = link_ot(par, pk, 0x09000000);
    return pk + 10;
}

/* 0x800A0584 */
static u_long *Add_Prim_GT4(u_long *pk, DivPar *par, DivV *a, DivV *b, DivV *c, DivV *d)
{
    pk[3] = (u_short)a->uv + ((u_long)par->clut << 16);
    pk[6] = (u_short)b->uv + ((u_long)par->tpage << 16);
    pk[9] = (u_short)c->uv;
    pk[12] = (u_short)d->uv;
    B(a->col, 3) = B(par->code, 3);
    dw_pgxp_cp(&pk[2], &a->sxy); dw_pgxp_cp(&pk[5], &b->sxy); dw_pgxp_cp(&pk[8], &c->sxy); dw_pgxp_cp(&pk[11], &d->sxy);
    {
        u_long tag = link_ot(par, pk, 0x0C000000);
        pk[1] = a->col; pk[4] = b->col; pk[7] = c->col; pk[10] = d->col;
        pk[0] = tag;
    }
    return pk + 13;
}

/* ---- RCpoly: descarte + subdivisao recursiva ---- */

/* descarte: todos perto demais (sz < H/2) ou todos fora da tela num mesmo lado */
static int div_cull(DivPar *par, const u_long *ps, int n)
{
    DivV *p[4];
    int32_t t9, t8, hw, hh;
    int i, all;
    for (i = 0; i < n; i++) p[i] = (DivV *)(div_scr + (ps[i] - dw_gs_scratch_psx));
    t8 = (int32_t)G_CFC2(C_H) >> 1;
    for (all = 1, i = 0; i < n; i++) if (!(p[i]->sz < (u_long)t8)) all = 0;
    if (all) return 1;
    t9 = (int32_t)G_CFC2(C_OFX) >> 16;
    hw = par->w >> 1; hh = par->h >> 1;
    t8 = t9 + hw;
    for (all = 1, i = 0; i < n; i++) if (!(t8 < (short)p[i]->sxy)) all = 0;
    if (all) return 1;
    t8 = t9 - hw;
    for (all = 1, i = 0; i < n; i++) if (!((short)p[i]->sxy < t8)) all = 0;
    if (all) return 1;
    t9 = (int32_t)G_CFC2(C_OFY) >> 16;
    t8 = t9 + hh;
    for (all = 1, i = 0; i < n; i++) if (!(t8 < (short)(p[i]->sxy >> 16))) all = 0;
    if (all) return 1;
    t8 = t9 - hh;
    for (all = 1, i = 0; i < n; i++) if (!((short)(p[i]->sxy >> 16) < t8)) all = 0;
    return all;
}

/* pontos medios das arestas do triangulo (coordenadas) */
static void mid3_xyz(DivN3 *nd)
{
    DivV *a = NP(nd, 0), *b = NP(nd, 1), *c = NP(nd, 2);
    nd->v[0].vx = (a->vx + b->vx) >> 1; nd->v[1].vx = (b->vx + c->vx) >> 1; nd->v[2].vx = (c->vx + a->vx) >> 1;
    nd->v[0].vy = (a->vy + b->vy) >> 1; nd->v[1].vy = (b->vy + c->vy) >> 1; nd->v[2].vy = (c->vy + a->vy) >> 1;
    nd->v[0].vz = (a->vz + b->vz) >> 1; nd->v[1].vz = (b->vz + c->vz) >> 1; nd->v[2].vz = (c->vz + a->vz) >> 1;
}

/* media de um byte (deslocamento k) nas tres arestas */
static void mid3_b(DivN3 *nd, int k)
{
    u_char *a = (u_char *)NP(nd, 0), *b = (u_char *)NP(nd, 1), *c = (u_char *)NP(nd, 2);
    ((u_char *)&nd->v[0])[k] = (a[k] + b[k]) >> 1;
    ((u_char *)&nd->v[1])[k] = (b[k] + c[k]) >> 1;
    ((u_char *)&nd->v[2])[k] = (c[k] + a[k]) >> 1;
}

static void st_rtpt3(DivN3 *nd, int with_sz)
{
    if (with_sz) {
        nd->v[0].sz = G_MFC2(R_SZ1); nd->v[1].sz = G_MFC2(R_SZ2); nd->v[2].sz = G_MFC2(R_SZ3);
    }
    dw_pgxp_st((uintptr_t)&nd->v[0].sxy, R_SXY0); dw_pgxp_st((uintptr_t)&nd->v[1].sxy, R_SXY1); dw_pgxp_st((uintptr_t)&nd->v[2].sxy, R_SXY2);
}

static void ld_rtpt3(DivN3 *nd)
{
    ld_v(R_VXY0, &nd->v[0]); ld_v(R_VXY1, &nd->v[1]); ld_v(R_VXY2, &nd->v[2]);
}

/* filhos: tres cantos e o triangulo central */
static void kids3(DivN3 *nd, DivN3 *ch, int k)
{
    switch (k) {
    case 0: ch->ps[0] = TOPSX(NP(nd, 0)); ch->ps[1] = TOPSX(&nd->v[0]); ch->ps[2] = TOPSX(&nd->v[2]); break;
    case 1: ch->ps[0] = TOPSX(NP(nd, 1)); ch->ps[1] = TOPSX(&nd->v[1]); ch->ps[2] = TOPSX(&nd->v[0]); break;
    case 2: ch->ps[0] = TOPSX(NP(nd, 2)); ch->ps[1] = TOPSX(&nd->v[2]); ch->ps[2] = TOPSX(&nd->v[1]); break;
    default: ch->ps[0] = TOPSX(&nd->v[0]); ch->ps[1] = TOPSX(&nd->v[1]); ch->ps[2] = TOPSX(&nd->v[2]); break;
    }
}

/* 0x8009F278 */
static const u_long ra_FT3[4] = { 0x8009F574, 0x8009F594, 0x8009F5B4, 0x8009F5D4 };

/* ra: endereco de retorno que o original teria (vai para o scratch) */
static u_long *RCpolyFT3A(u_long *pk, DivPar *par, u_long lv, DivN3 *nd, u_long ra)
{
    int k;
    if (div_cull(par, nd->ps, 3)) return pk;
    mid3_xyz(nd);
    ld_rtpt3(nd);
    G_CMD(CMD_RTPT);
    mid3_b(nd, 8); mid3_b(nd, 9);
    if (par->ndiv == lv + 1) {
        st_rtpt3(nd, 0);
        pk = Add_Prim_FT3(pk, par, NP(nd, 1), &nd->v[1], &nd->v[0]);
        pk = Add_Prim_FT3(pk, par, &nd->v[0], &nd->v[1], &nd->v[2]);
        pk = Add_Prim_FT3(pk, par, NP(nd, 0), &nd->v[0], &nd->v[2]);
        pk = Add_Prim_FT3(pk, par, NP(nd, 2), &nd->v[2], &nd->v[1]);
        return pk;
    }
    st_rtpt3(nd, 1);
    nd[1].ra = ra;
    for (k = 0; k < 4; k++) { kids3(nd, nd + 1, k); pk = RCpolyFT3A(pk, par, lv + 1, nd + 1, ra_FT3[k]); }
    return pk;
}

/* 0x8009F670 */
static const u_long ra_GT3[4] = { 0x8009F9FC, 0x8009FA1C, 0x8009FA3C, 0x8009FA5C };

/* ra: endereco de retorno que o original teria (vai para o scratch) */
static u_long *RCpolyGT3A(u_long *pk, DivPar *par, u_long lv, DivN3 *nd, u_long ra)
{
    int k;
    if (div_cull(par, nd->ps, 3)) return pk;
    mid3_xyz(nd);
    ld_rtpt3(nd);
    mid3_b(nd, 8);
    G_CMD(CMD_RTPT);
    mid3_b(nd, 9);
    mid3_b(nd, 12); mid3_b(nd, 13); mid3_b(nd, 14);
    if (par->ndiv == lv + 1) {
        st_rtpt3(nd, 0);
        pk = Add_Prim_GT3(pk, par, NP(nd, 1), &nd->v[1], &nd->v[0]);
        pk = Add_Prim_GT3(pk, par, &nd->v[0], &nd->v[1], &nd->v[2]);
        pk = Add_Prim_GT3(pk, par, NP(nd, 0), &nd->v[0], &nd->v[2]);
        pk = Add_Prim_GT3(pk, par, NP(nd, 2), &nd->v[2], &nd->v[1]);
        return pk;
    }
    st_rtpt3(nd, 1);
    nd[1].ra = ra;
    for (k = 0; k < 4; k++) { kids3(nd, nd + 1, k); pk = RCpolyGT3A(pk, par, lv + 1, nd + 1, ra_GT3[k]); }
    return pk;
}

/* quadrilatero: v0=m01, v1=m02, v2=m31, v3=m32, v4=centro */
static void mid4_xyz(DivN4 *nd)
{
    int i;
    for (i = 0; i < 3; i++) {
        int32_t a = (&NP(nd, 0)->vx)[i], b = (&NP(nd, 1)->vx)[i];
        int32_t c = (&NP(nd, 2)->vx)[i], d = (&NP(nd, 3)->vx)[i];
        int32_t s01 = a + b, s32 = d + c;
        (&nd->v[2].vx)[i] = (d + b) >> 1;
        (&nd->v[1].vx)[i] = (a + c) >> 1;
        (&nd->v[0].vx)[i] = s01 >> 1;
        (&nd->v[3].vx)[i] = s32 >> 1;
        (&nd->v[4].vx)[i] = (s01 + s32) >> 2;
    }
}

static void mid4_b(DivN4 *nd, int k)
{
    int32_t a = ((u_char *)NP(nd, 0))[k], b = ((u_char *)NP(nd, 1))[k];
    int32_t c = ((u_char *)NP(nd, 2))[k], d = ((u_char *)NP(nd, 3))[k];
    int32_t s01 = a + b, s32 = d + c;
    ((u_char *)&nd->v[2])[k] = (d + b) >> 1;
    ((u_char *)&nd->v[1])[k] = (a + c) >> 1;
    ((u_char *)&nd->v[0])[k] = s01 >> 1;
    ((u_char *)&nd->v[3])[k] = s32 >> 1;
    ((u_char *)&nd->v[4])[k] = (s01 + s32) >> 2;
}

/* primeiro RTPT (v0, v1, centro) e carga do segundo (v2, v3; VXY2 continua o centro) */
static void rtpt4_first(DivN4 *nd)
{
    ld_v(R_VXY0, &nd->v[0]); ld_v(R_VXY1, &nd->v[1]); ld_v(R_VXY2, &nd->v[4]);
    G_CMD(CMD_RTPT);
}

static void st_rtpt4_first(DivN4 *nd)
{
    dw_pgxp_st((uintptr_t)&nd->v[0].sxy, R_SXY0); dw_pgxp_st((uintptr_t)&nd->v[1].sxy, R_SXY1); dw_pgxp_st((uintptr_t)&nd->v[4].sxy, R_SXY2);
    nd->v[0].sz = G_MFC2(R_SZ1); nd->v[1].sz = G_MFC2(R_SZ2); nd->v[4].sz = G_MFC2(R_SZ3);
    ld_v(R_VXY0, &nd->v[2]); ld_v(R_VXY1, &nd->v[3]);
}

static void kids4(DivN4 *nd, DivN4 *ch, int k)
{
    static const signed char t[4][3] = { { 0, 1, 4 }, { 2, 0, 4 }, { 1, 3, 4 }, { 3, 2, 4 } };
    ch->ps[0] = TOPSX(NP(nd, k));
    ch->ps[1] = TOPSX(&nd->v[t[k][0]]); ch->ps[2] = TOPSX(&nd->v[t[k][1]]); ch->ps[3] = TOPSX(&nd->v[t[k][2]]);
}

/* 0x8009FB08 */
static const u_long ra_FT4[4] = { 0x8009FF00, 0x8009FF28, 0x8009FF50, 0x8009FF78 };

/* ra: endereco de retorno que o original teria (vai para o scratch) */
static u_long *RCpolyFT4A(u_long *pk, DivPar *par, u_long lv, DivN4 *nd, u_long ra)
{
    int k;
    if (div_cull(par, nd->ps, 4)) return pk;
    mid4_xyz(nd);
    rtpt4_first(nd);
    mid4_b(nd, 8);
    st_rtpt4_first(nd);
    G_CMD(CMD_RTPT);
    mid4_b(nd, 9);
    if (par->ndiv == lv + 1) {
        dw_pgxp_st((uintptr_t)&nd->v[2].sxy, R_SXY0); dw_pgxp_st((uintptr_t)&nd->v[3].sxy, R_SXY1);
        for (k = 0; k < 4; k++) {
            DivN4 c; kids4(nd, &c, k);
            pk = Add_Prim_FT4(pk, par, NP(&c, 0), NP(&c, 1), NP(&c, 2), NP(&c, 3));
        }
        return pk;
    }
    dw_pgxp_st((uintptr_t)&nd->v[2].sxy, R_SXY0); dw_pgxp_st((uintptr_t)&nd->v[3].sxy, R_SXY1);
    nd->v[2].sz = G_MFC2(R_SZ1); nd->v[3].sz = G_MFC2(R_SZ2);
    nd[1].ra = ra;
    for (k = 0; k < 4; k++) { kids4(nd, nd + 1, k); pk = RCpolyFT4A(pk, par, lv + 1, nd + 1, ra_FT4[k]); }
    return pk;
}

/* 0x800A0020 */
static const u_long ra_GT4[4] = { 0x800A04F4, 0x800A051C, 0x800A0544, 0x800A056C };

/* ra: endereco de retorno que o original teria (vai para o scratch) */
static u_long *RCpolyGT4A(u_long *pk, DivPar *par, u_long lv, DivN4 *nd, u_long ra)
{
    int k;
    if (div_cull(par, nd->ps, 4)) return pk;
    mid4_xyz(nd);
    rtpt4_first(nd);
    mid4_b(nd, 8); mid4_b(nd, 9);
    st_rtpt4_first(nd);
    G_CMD(CMD_RTPT);
    mid4_b(nd, 12); mid4_b(nd, 13); mid4_b(nd, 14);
    dw_pgxp_st((uintptr_t)&nd->v[2].sxy, R_SXY0); dw_pgxp_st((uintptr_t)&nd->v[3].sxy, R_SXY1);
    nd->v[2].sz = G_MFC2(R_SZ1); nd->v[3].sz = G_MFC2(R_SZ2);
    if (par->ndiv == lv + 1) {
        for (k = 0; k < 4; k++) {
            DivN4 c; kids4(nd, &c, k);
            pk = Add_Prim_GT4(pk, par, NP(&c, 0), NP(&c, 1), NP(&c, 2), NP(&c, 3));
        }
        return pk;
    }
    nd[1].ra = ra;
    for (k = 0; k < 4; k++) { kids4(nd, nd + 1, k); pk = RCpolyGT4A(pk, par, lv + 1, nd + 1, ra_GT4[k]); }
    return pk;
}

/* ---- renderizadores ---- */

typedef struct DivCtx3 { DivPar *par; DivV *v; DivN3 *root; } DivCtx3;
typedef struct DivCtx4 { DivPar *par; DivV *v; DivN4 *root; } DivCtx4;

static DivCtx3 ctx3(u_long *scr)
{
    DivCtx3 c;
    c.par = (DivPar *)scr;
    c.v = (DivV *)((u_char *)scr + 24);
    c.root = (DivN3 *)((u_char *)scr + 96);
    div_scr = (u_char *)scr;
    c.root->ps[0] = TOPSX(&c.v[0]); c.root->ps[1] = TOPSX(&c.v[1]); c.root->ps[2] = TOPSX(&c.v[2]);
    return c;
}

static DivCtx4 ctx4(u_long *scr)
{
    DivCtx4 c;
    c.par = (DivPar *)scr;
    c.v = (DivV *)((u_char *)scr + 24);
    c.root = (DivN4 *)((u_char *)scr + 120);
    div_scr = (u_char *)scr;
    c.root->ps[0] = TOPSX(&c.v[0]); c.root->ps[1] = TOPSX(&c.v[1]);
    c.root->ps[2] = TOPSX(&c.v[2]); c.root->ps[3] = TOPSX(&c.v[3]);
    return c;
}

static void cp_vert(DivV *d, SVECTOR *vert, const u_char *pidx)
{
    memcpy(d, (u_char *)vert + ((u_long)LD16(pidx) << 3), 8);
}

static u_long *ot_entry(GsOT *ot, long otz, int shift)
{
    u_long z = ((u_long)(u_short)otz - ot->offset) >> (shift & 31);
    return (u_long *)((uintptr_t)ot->org + (uint32_t)(z << 2));
}

static void set_code(DivPar *par, const u_char *p, int mask)
{
    B(par->code, 3) = (p[3] & mask) | (u_char)((u_char)GsTON << 1);
}

/* triangulo: projeta, ordena na OT e preenche clut/tpage/uv; 0 = descartado */
static int prep3(DivCtx3 *c, const u_char *p, int twosided_ok, long *otz)
{
    long pp, flag;
    DivV *v = c->v;
    if (twosided_ok && (p[2] & 2)) {
        *otz = (u_short)div_RotAverage3(&v[0], &v[1], &v[2], &v[0].sxy, &v[1].sxy, &v[2].sxy, &pp, &flag);
    } else if (div_RotAverageNclip3(&v[0], &v[1], &v[2], &v[0].sxy, &v[1].sxy, &v[2].sxy, &pp, otz, &flag) <= 0)
        return 0;
    div_ReadSZfifo3(&v[0].sz, &v[1].sz, &v[2].sz);
    return 1;
}

static void tail3(DivCtx3 *c, const u_char *p)
{
    c->par->clut = LD16(p + 6);
    c->par->tpage = LD16(p + 10);
}

static void uv3(DivCtx3 *c, const u_char *p)
{
    c->v[0].uv = LD32(p + 4); c->v[1].uv = LD32(p + 8); c->v[2].uv = LD32(p + 12);
}

/* 0x8009DBC8 */
PACKET *GsTMDdivTF3NL(u_long *prim, SVECTOR *vert, SVECTOR *norm, PACKET *pk, int n, int shift,
                      GsOT *ot, u_long *scr)
{
    DivCtx3 c = ctx3(scr);
    const u_char *p = (const u_char *)prim;
    u_long i;
    long otz;
    for (i = 0; i < (u_long)n; i++, p += 24) {
        cp_vert(&c.v[0], vert, p + 18); cp_vert(&c.v[1], vert, p + 20); cp_vert(&c.v[2], vert, p + 22);
        if (!prep3(&c, p, 1, &otz)) continue;
        c.par->code = 0x24808080;
        c.par->ot = ot_entry(ot, otz, shift);
        set_code(c.par, p, 0xFF);
        tail3(&c, p);
        uv3(&c, p);
        pk = (PACKET *)RCpolyFT3A((u_long *)pk, c.par, 0, c.root, 0x8009DE24);
    }
    return pk;
}

/* 0x8009DE78 */
PACKET *GsTMDdivTNF3(u_long *prim, SVECTOR *vert, PACKET *pk, int n, int shift, GsOT *ot,
                     u_long *scr)
{
    DivCtx3 c = ctx3(scr);
    const u_char *p = (const u_char *)prim;
    u_long i;
    long otz;
    for (i = 0; i < (u_long)n; i++, p += 28) {
        cp_vert(&c.v[0], vert, p + 20); cp_vert(&c.v[1], vert, p + 22); cp_vert(&c.v[2], vert, p + 24);
        if (!prep3(&c, p, 1, &otz)) continue;
        c.par->ot = ot_entry(ot, otz, shift);
        c.par->code = LD32(p + 16);
        set_code(c.par, p, 0xFE);
        tail3(&c, p);
        uv3(&c, p);
        pk = (PACKET *)RCpolyFT3A((u_long *)pk, c.par, 0, c.root, 0x8009E0D4);
    }
    return pk;
}

/* 0x8009E128 */
PACKET *GsTMDdivTG3NL(u_long *prim, SVECTOR *vert, SVECTOR *norm, PACKET *pk, int n, int shift,
                      GsOT *ot, u_long *scr)
{
    DivCtx3 c = ctx3(scr);
    const u_char *p = (const u_char *)prim;
    u_long i;
    long otz;
    for (i = 0; i < (u_long)n; i++, p += 28) {
        cp_vert(&c.v[0], vert, p + 18); cp_vert(&c.v[1], vert, p + 22); cp_vert(&c.v[2], vert, p + 26);
        if (!prep3(&c, p, 0, &otz)) continue;
        c.par->ot = ot_entry(ot, otz, shift);
        set_code(c.par, p, 0xFF);
        tail3(&c, p);
        c.v[0].col = c.v[1].col = c.v[2].col = 0x34808080;
        uv3(&c, p);
        pk = (PACKET *)RCpolyGT3A((u_long *)pk, c.par, 0, c.root, 0x8009E308);
    }
    return pk;
}

/* 0x8009E358 */
PACKET *GsTMDdivTNG3(u_long *prim, SVECTOR *vert, PACKET *pk, int n, int shift, GsOT *ot,
                     u_long *scr)
{
    DivCtx3 c = ctx3(scr);
    const u_char *p = (const u_char *)prim;
    u_long i;
    long otz;
    for (i = 0; i < (u_long)n; i++, p += 36) {
        cp_vert(&c.v[0], vert, p + 28); cp_vert(&c.v[1], vert, p + 30); cp_vert(&c.v[2], vert, p + 32);
        if (!prep3(&c, p, 0, &otz)) continue;
        c.par->ot = ot_entry(ot, otz, shift);
        set_code(c.par, p, 0xFE);
        tail3(&c, p);
        c.v[0].col = LD32(p + 16); c.v[1].col = LD32(p + 20); c.v[2].col = LD32(p + 24);
        uv3(&c, p);
        pk = (PACKET *)RCpolyGT3A((u_long *)pk, c.par, 0, c.root, 0x8009E548);
    }
    return pk;
}

/* quadrilatero: vertices nos deslocamentos vo[0..3] da primitiva */
static int prep4(DivCtx4 *c, SVECTOR *vert, const u_char *p, const int *vo, long *otz)
{
    long pp, flag;
    DivV *v = c->v;
    int k;
    for (k = 0; k < 4; k++) cp_vert(&v[k], vert, p + vo[k]);
    if (div_RotAverageNclip4(&v[0], &v[1], &v[2], &v[3], &v[0].sxy, &v[1].sxy, &v[2].sxy, &v[3].sxy,
                         &pp, otz, &flag) <= 0)
        return 0;
    div_ReadSZfifo4(&v[0].sz, &v[1].sz, &v[2].sz, &v[3].sz);
    return 1;
}

static void uv4(DivCtx4 *c, const u_char *p)
{
    c->par->clut = LD16(p + 6);
    c->par->tpage = LD16(p + 10);
    c->v[0].uv = LD32(p + 4); c->v[1].uv = LD32(p + 8);
    c->v[2].uv = LD32(p + 12); c->v[3].uv = LD32(p + 16);
}

/* 0x8009E598 */
PACKET *GsTMDdivTF4L(u_long *prim, SVECTOR *vert, SVECTOR *norm, PACKET *pk, int n, int shift,
                     GsOT *ot, u_long *scr)
{
    static const int vo[4] = { 22, 24, 26, 28 };
    DivCtx4 c = ctx4(scr);
    const u_char *p = (const u_char *)prim;
    u_long i, col = 0x2C808080;
    long otz;
    for (i = 0; i < (u_long)n; i++, p += 32) {
        if (!prep4(&c, vert, p, vo, &otz)) continue;
        NormalColorCol((SVECTOR *)((u_char *)norm + ((u_long)LD16(p + 20) << 3)), (CVECTOR *)&col,
                       (CVECTOR *)&c.par->code);
        c.par->ot = ot_entry(ot, otz, shift);
        set_code(c.par, p, 0xFF);
        uv4(&c, p);
        pk = (PACKET *)RCpolyFT4A((u_long *)pk, c.par, 0, c.root, 0x8009E7E4);
    }
    return pk;
}

/* 0x8009E838 */
PACKET *GsTMDdivTF4NL(u_long *prim, SVECTOR *vert, SVECTOR *norm, PACKET *pk, int n, int shift,
                      GsOT *ot, u_long *scr)
{
    static const int vo[4] = { 22, 24, 26, 28 };
    DivCtx4 c = ctx4(scr);
    const u_char *p = (const u_char *)prim;
    u_long i;
    long otz;
    for (i = 0; i < (u_long)n; i++, p += 32) {
        if (!prep4(&c, vert, p, vo, &otz)) continue;
        c.par->code = 0x2C808080;
        c.par->ot = ot_entry(ot, otz, shift);
        set_code(c.par, p, 0xFF);
        uv4(&c, p);
        pk = (PACKET *)RCpolyFT4A((u_long *)pk, c.par, 0, c.root, 0x8009EA68);
    }
    return pk;
}

/* 0x8009EAB8 */
PACKET *GsTMDdivTNF4(u_long *prim, SVECTOR *vert, PACKET *pk, int n, int shift, GsOT *ot,
                     u_long *scr)
{
    static const int vo[4] = { 24, 26, 28, 30 };
    DivCtx4 c = ctx4(scr);
    const u_char *p = (const u_char *)prim;
    u_long i;
    long otz;
    for (i = 0; i < (u_long)n; i++, p += 32) {
        if (!prep4(&c, vert, p, vo, &otz)) continue;
        c.par->ot = ot_entry(ot, otz, shift);
        c.par->code = LD32(p + 20);
        set_code(c.par, p, 0xFE);
        uv4(&c, p);
        pk = (PACKET *)RCpolyFT4A((u_long *)pk, c.par, 0, c.root, 0x8009ECEC);
    }
    return pk;
}

/* 0x8009ED38 */
PACKET *GsTMDdivTG4NL(u_long *prim, SVECTOR *vert, SVECTOR *norm, PACKET *pk, int n, int shift,
                      GsOT *ot, u_long *scr)
{
    static const int vo[4] = { 22, 26, 30, 34 };
    DivCtx4 c = ctx4(scr);
    const u_char *p = (const u_char *)prim;
    u_long i;
    long otz;
    for (i = 0; i < (u_long)n; i++, p += 36) {
        if (!prep4(&c, vert, p, vo, &otz)) continue;
        c.par->ot = ot_entry(ot, otz, shift);
        set_code(c.par, p, 0xFF);
        c.v[0].col = c.v[1].col = c.v[2].col = c.v[3].col = 0x3C808080;
        uv4(&c, p);
        pk = (PACKET *)RCpolyGT4A((u_long *)pk, c.par, 0, c.root, 0x8009EF70);
    }
    return pk;
}

/* 0x8009EFC8 */
PACKET *GsTMDdivTNG4(u_long *prim, SVECTOR *vert, PACKET *pk, int n, int shift, GsOT *ot,
                     u_long *scr)
{
    static const int vo[4] = { 36, 38, 40, 42 };
    DivCtx4 c = ctx4(scr);
    const u_char *p = (const u_char *)prim;
    u_long i;
    long otz;
    for (i = 0; i < (u_long)n; i++, p += 44) {
        if (!prep4(&c, vert, p, vo, &otz)) continue;
        c.par->ot = ot_entry(ot, otz, shift);
        set_code(c.par, p, 0xFE);
        c.v[0].col = LD32(p + 20); c.v[1].col = LD32(p + 24);
        c.v[2].col = LD32(p + 28); c.v[3].col = LD32(p + 32);
        uv4(&c, p);
        pk = (PACKET *)RCpolyGT4A((u_long *)pk, c.par, 0, c.root, 0x8009F220);
    }
    return pk;
}
