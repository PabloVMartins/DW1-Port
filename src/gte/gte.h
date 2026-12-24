#ifndef DW_GTE_H
#define DW_GTE_H

/* Software emulator of the PlayStation 1 GTE (coprocessor 2).
 * Data and control registers are kept "raw" (as the hardware
 * sees them via mtc2/mfc2/ctc2/cfc2); commands decode on demand. */

#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct DwGte {
    int32_t dr[32]; /* data registers    (cop2d) */
    int32_t cr[32]; /* control registers (cop2c) */
    uint32_t unimplemented; /* how many times an unimplemented command was called */
    /* geometry precision: screen position with a fraction for SXY0..2 (valid if
       sxy_i[k] is still equal to the register) */
    float sxy_fx[3], sxy_fy[3], sxy_fz[3];
    int32_t sxy_i[3];
    uint8_t sxy_ok[3];
    uint32_t sxy_id[3];   /* vertex identity (to interpolate frames); 0 = none */
    uint32_t vsrc[3];     /* address V0..V2 were loaded from (0 = register) */
} DwGte;

extern DwGte dw_gte;

void     dw_gte_reset(void);
void     dw_gte_mtc2(int reg, uint32_t v);
uint32_t dw_gte_mfc2(int reg);
void     dw_gte_ctc2(int reg, uint32_t v);
uint32_t dw_gte_cfc2(int reg);
void     dw_gte_cop2(uint32_t cmd);
uint32_t dw_gte_divide(uint32_t h, uint32_t sz3); /* exposed for tests */

/* Geometry precision (PGXP style): when SXY is written to memory, stores the position
   with its fraction in a per-address table; the high-resolution GPU looks it up. */
extern int dw_pgxp_enabled;   /* rastreia posicoes precisas / identidades */
extern int dw_gs_model;       /* drawing the polygons of a 3D model: its vertices keep their depth (z = 0 for the others) */
int dw_gte_area(double *a);       /* twice the precise area of SXY0..2 (as NCLIP); 0 = no precise positions */
extern int dw_pgxp_draw;      /* draw with the precise positions (precise geometry) */
void dw_gte_ldv(int reg, uintptr_t addr);          /* lwc2 of VXY0/1/2 recording the origin */
int  dw_pgxp_lookup_id(const void *addr, uint32_t val, float *fx, float *fy, float *fz, uint32_t *id);
int  dw_pgxp_vcache_get(uint32_t v, float *x, float *y, float *z, uint32_t *id);
void dw_pgxp_st(uintptr_t addr, int reg);          /* writes SXY (reg 12..14) to addr */
void dw_pgxp_move(const void *addr, uint32_t old, uint32_t val, float x, float y);   /* new position for the vertex at addr */
void dw_pgxp_cp(void *dst, const void *src);      /* copies 4 bytes carrying the fraction along */
int  dw_pgxp_lookup(const void *addr, uint32_t val, float *fx, float *fy, float *fz);

/* Host memory access without alignment problems. */
static inline uint32_t DW_LD32(uintptr_t a) { uint32_t v; __builtin_memcpy(&v, (const void *)a, 4); return v; }
static inline uint16_t DW_LD16(uintptr_t a) { uint16_t v; __builtin_memcpy(&v, (const void *)a, 2); return v; }
static inline uint8_t  DW_LD8(uintptr_t a)  { return *(const uint8_t *)a; }
static inline void DW_ST32(uintptr_t a, uint32_t v) { __builtin_memcpy((void *)a, &v, 4); }
static inline void DW_ST16(uintptr_t a, uint16_t v) { __builtin_memcpy((void *)a, &v, 2); }
static inline void DW_ST8(uintptr_t a, uint8_t v)   { *(uint8_t *)a = v; }

#ifdef __cplusplus
}
#endif
#endif
