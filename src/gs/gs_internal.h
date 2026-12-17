/* Estado interno da libgs reimplementada. Os nomes e tipos seguem a tabela de simbolos do
   executavel (config/us/symbols.txt do decomp) e o libgs.h da PsyQ. */
#ifndef DW_GS_INTERNAL_H
#define DW_GS_INTERNAL_H
#include <sys/types.h>
#include <libgpu.h>
#include <libgte.h>
#include <libgs.h>
#include <stdint.h>
#include "../gte/gte.h"

/* globais que o libgs.h nao declara (enderecos do exe original entre parenteses) */
extern u_char tmd_tim[0x20];        /* 0x80136DB4 */
extern u_char Clear[0x20];          /* 0x80136DD4 */
extern long PSDGPU;                 /* 0x80136E80 */
extern long PSDOFSX, PSDOFSY;       /* 0x80136E84 / 88 */
extern short GsORGOFSX, GsORGOFSY;  /* 0x80136E8C / 8E */
extern u_char DSTACK[0x80];         /* 0x80136E90 */
extern long GsCLIP3near, GsCLIP3far;/* 0x80136F18 / 20 */
extern MATRIX _LC;                  /* 0x80136F44 */
extern _GsFCALL GsFCALL4;           /* 0x80137000 */

/* assinatura das rotinas de desenho de TMD chamadas por GsSortObject4J pela GsFCALL4:
   (primitivas, vertices, normais, pacote, quantidade, shift, ot, scratch) -> novo pacote */
typedef PACKET *(*GsTmdFn)(u_long *prim, SVECTOR *vert, SVECTOR *norm, PACKET *pk, int n,
                           int shift, GsOT *ot, u_long *scratch);

/* acesso cru a registradores do GTE (mesmos numeros do mfc2/mtc2/cfc2/ctc2) */
#define G_MFC2(r)    dw_gte_mfc2(r)
#define G_MTC2(r, v) dw_gte_mtc2((r), (uint32_t)(v))
#define G_CFC2(r)    dw_gte_cfc2(r)
#define G_CTC2(r, v) dw_gte_ctc2((r), (uint32_t)(v))
#define G_CMD(c)     dw_gte_cop2(c)

/* P_TAG: endereco de 24 bits do host (o executavel e de 32 bits, base baixa) */
#define DW_ADDR24(p) ((u_long)(uintptr_t)(p) & 0xFFFFFF)
#endif
