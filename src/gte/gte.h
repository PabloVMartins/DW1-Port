#ifndef DW_GTE_H
#define DW_GTE_H

/* Emulador em software do GTE (coprocessador 2) do PlayStation 1.
 * Registradores de dados e de controle guardados "crus" (como o hardware os
 * enxerga via mtc2/mfc2/ctc2/cfc2); os comandos decodificam sob demanda. */

#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct DwGte {
    int32_t dr[32]; /* registradores de dados   (cop2d) */
    int32_t cr[32]; /* registradores de controle (cop2c) */
    uint32_t unimplemented; /* quantas vezes um comando nao implementado foi chamado */
    /* precisao de geometria: posicao de tela com fracao para SXY0..2 (valida se
       sxy_i[k] ainda for igual ao registrador) */
    float sxy_fx[3], sxy_fy[3], sxy_fz[3];
    int32_t sxy_i[3];
    uint8_t sxy_ok[3];
    uint32_t sxy_id[3];   /* identidade do vertice (para interpolar quadros); 0 = sem */
    uint32_t vsrc[3];     /* endereco de onde V0..V2 foram carregados (0 = registrador) */
} DwGte;

extern DwGte dw_gte;

void     dw_gte_reset(void);
void     dw_gte_mtc2(int reg, uint32_t v);
uint32_t dw_gte_mfc2(int reg);
void     dw_gte_ctc2(int reg, uint32_t v);
uint32_t dw_gte_cfc2(int reg);
void     dw_gte_cop2(uint32_t cmd);
uint32_t dw_gte_divide(uint32_t h, uint32_t sz3); /* exposta para testes */

/* Precisao de geometria (estilo PGXP): ao gravar SXY na memoria, guarda a posicao
   com fracao numa tabela por endereco; a GPU de alta resolucao consulta. */
extern int dw_pgxp_enabled;   /* rastreia posicoes precisas / identidades */
extern int dw_pgxp_draw;      /* desenha com as posicoes precisas (geometria precisa) */
void dw_gte_ldv(int reg, uintptr_t addr);          /* lwc2 de VXY0/1/2 guardando a origem */
int  dw_pgxp_lookup_id(const void *addr, uint32_t val, float *fx, float *fy, float *fz, uint32_t *id);
int  dw_pgxp_vcache_get(uint32_t v, float *x, float *y, float *z, uint32_t *id);
void dw_pgxp_st(uintptr_t addr, int reg);          /* grava SXY(reg 12..14) em addr */
void dw_pgxp_cp(void *dst, const void *src);      /* copia 4 bytes levando a fracao junto */
int  dw_pgxp_lookup(const void *addr, uint32_t val, float *fx, float *fy, float *fz);

/* Acesso a memoria do host sem problemas de alinhamento. */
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
