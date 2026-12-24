/* Internal state of the reimplemented libgs. The names and types follow the executable's
   symbol table (config/us/symbols.txt of the decomp) and PsyQ's libgs.h. */
#ifndef DW_GS_INTERNAL_H
#define DW_GS_INTERNAL_H
#include <sys/types.h>
#include <libgpu.h>
#include <libgte.h>
#include <libgs.h>
#include <stdint.h>
#include "../gte/gte.h"

/* globals that libgs.h does not declare (original exe addresses in parentheses) */
extern u_char tmd_tim[0x20];        /* 0x80136DB4 */
extern u_char Clear[0x20];          /* 0x80136DD4 */
extern long PSDGPU;                 /* 0x80136E80 */
extern long PSDOFSX, PSDOFSY;       /* 0x80136E84 / 88 */
extern short GsORGOFSX, GsORGOFSY;  /* 0x80136E8C / 8E */
extern u_char DSTACK[0x80];         /* 0x80136E90 */
extern long GsCLIP3near, GsCLIP3far;/* 0x80136F18 / 20 */
extern MATRIX _LC;                  /* 0x80136F44 */
extern _GsFCALL GsFCALL4;           /* 0x80137000 */

/* signature of the TMD drawing routines called by GsSortObject4J through GsFCALL4:
   (primitives, vertices, normals, packet, count, shift, ot, scratch) -> new packet */
typedef PACKET *(*GsTmdFn)(u_long *prim, SVECTOR *vert, SVECTOR *norm, PACKET *pk, int n,
                           int shift, GsOT *ot, u_long *scratch);

/* raw access to GTE registers (same numbers as mfc2/mtc2/cfc2/ctc2) */
#define G_MFC2(r)    dw_gte_mfc2(r)
#define G_MTC2(r, v) dw_gte_mtc2((r), (uint32_t)(v))
#define G_CFC2(r)    dw_gte_cfc2(r)
#define G_CTC2(r, v) dw_gte_ctc2((r), (uint32_t)(v))
#define G_CMD(c)     dw_gte_cop2(c)

/* value of a link in the 24-bit field of an OT entry or packet (see gfx_platform.h) */
#define DW_LINK(p) ((u_long)dw_prim_link(p))
#endif
