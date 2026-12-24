/* libgs: GsSortObject4J. Dispatches the primitive groups of a "packed" TMD to the
   drawing routines of the GsFCALL4 table. Mirrors the original code (address given) and is
   conferida pelo verificador tools/oracle/verify_gs_tmd.c.

   Expected layout (TMD already relocated by GsMapModelingData, objp->tmd points to the object):
     obj[0] = vert_top, obj[2] = normal_top, obj[4] = primitive_top, obj[5] = n_primitive.
   The primitives come in groups of the same type; in the header of the group's 1st primitive the half
   palavra 0 (olen/ilen) guarda a quantidade do grupo, byte 2 = flag, byte 3 = mode. */
#include "gs_internal.h"
#include <stdio.h>
#include "../platform/config.h"

extern void dw_hud_begin(int side);
extern void dw_hud_end(void);

/* routines without lighting (no normals table) */
typedef PACKET *(*GsTmdNFn)(u_long *prim, SVECTOR *vert, PACKET *pk, int n, int shift,
                            GsOT *ot, u_long *scratch);

/* 0x80099D88 */
void GsSortObject4J(GsDOBJ2 *objp, GsOT *otp, int shift, u_long *scratch)
{
    u_long attr = objp->attribute;
    u_long *obj, left;
    u_char *p;
    SVECTOR *vert, *norm;
    int div, lm;

    if ((long)attr < 0) return; /* GsDOFF */
    GsMATE_C = attr & 7;
    GsLMODE = (attr >> 3) & 3;
    GsLIGNR = (attr >> 5) & 1;
    GsLIOFF = (attr >> 6) & 1;
    GsNDIV = (attr >> 9) & 7;
    GsTON = (attr >> 30) & 1;
    div = 0;
    if (GsNDIV != 0) {
        scratch[0] = GsNDIV;
        scratch[1] = HWD0 + (dw_cfg.widescreen ? 2 * 53 : 0);   /* also keep what is in the margins */
        scratch[2] = VWD0;
        div = 1;
    }
    /* light mode: 0 normal, 1 fog, 2 no light */
    if (GsLIOFF == 1) lm = 2;
    else if (GsLIGNR == 0) lm = GsLIGHT_MODE & 1;
    else lm = GsLMODE & 1;

    obj = objp->tmd;
    p = (u_char *)(uintptr_t)obj[4];
    left = obj[5];
    vert = (SVECTOR *)(uintptr_t)obj[0];
    norm = (SVECTOR *)(uintptr_t)obj[2];
    if (left == 0) return;
    /* the pieces of a subdivided object have no projected-vertex identity,
       so the widescreen margins need the mark */
    if (div) dw_hud_begin(2);

#define CALL_L(fn) ((GsTmdFn)(fn))((u_long *)p, vert, norm, GsOUT_PACKET_P, cnt, shift, otp, scratch)
#define CALL_N(fn) ((GsTmdNFn)(fn))((u_long *)p, vert, GsOUT_PACKET_P, cnt, shift, otp, scratch)
    do {
        u_int mode = p[3] & 0xFD;
        u_int cnt = DW_LD16((uintptr_t)p);
        u_int grd = DW_LD16((uintptr_t)p + 2) & 4;
        u_int sz;
        switch (mode) {
        case 0x20: if (grd) { GsOUT_PACKET_P = CALL_L(GsFCALL4.f3g[lm]); sz = 24; }
                   else { GsOUT_PACKET_P = CALL_L(GsFCALL4.f3[div][lm]); sz = 16; } break;
        case 0x21: GsOUT_PACKET_P = CALL_N(GsFCALL4.nf3[div]); sz = 16; break;
        case 0x24: GsOUT_PACKET_P = CALL_L(GsFCALL4.tf3[div][lm]); sz = 24; break;
        case 0x25: GsOUT_PACKET_P = CALL_N(GsFCALL4.ntf3[div]); sz = 28; break;
        case 0x28: if (grd) { GsOUT_PACKET_P = CALL_L(GsFCALL4.f4g[lm]); sz = 32; }
                   else { GsOUT_PACKET_P = CALL_L(GsFCALL4.f4[div][lm]); sz = 20; } break;
        case 0x29: GsOUT_PACKET_P = CALL_N(GsFCALL4.nf4[div]); sz = 16; break;
        case 0x2C: GsOUT_PACKET_P = CALL_L(GsFCALL4.tf4[div][lm]); sz = 32; break;
        case 0x2D: GsOUT_PACKET_P = CALL_N(GsFCALL4.ntf4[div]); sz = 32; break;
        case 0x30: if (grd) { GsOUT_PACKET_P = CALL_L(GsFCALL4.g3g[lm]); sz = 28; }
                   else { GsOUT_PACKET_P = CALL_L(GsFCALL4.g3[div][lm]); sz = 20; } break;
        case 0x31: GsOUT_PACKET_P = CALL_N(GsFCALL4.ng3[div]); sz = 24; break;
        case 0x34: GsOUT_PACKET_P = CALL_L(GsFCALL4.tg3[div][lm]); sz = 28; break;
        case 0x35: GsOUT_PACKET_P = CALL_N(GsFCALL4.ntg3[div]); sz = 36; break;
        case 0x38: if (grd) { GsOUT_PACKET_P = CALL_L(GsFCALL4.g4g[lm]); sz = 36; }
                   else { GsOUT_PACKET_P = CALL_L(GsFCALL4.g4[div][lm]); sz = 24; } break;
        case 0x39: GsOUT_PACKET_P = CALL_N(GsFCALL4.ng4[div]); sz = 28; break;
        case 0x3C: GsOUT_PACKET_P = CALL_L(GsFCALL4.tg4[div][lm]); sz = 36; break;
        case 0x3D: GsOUT_PACKET_P = CALL_N(GsFCALL4.ntg4[div]); sz = 44; break;
        default:
            /* the original prints and loops forever (does not advance); here it just returns */
            printf("non supported code %x %x\n", mode, (u_int)(uintptr_t)p);
            if (div) dw_hud_end();
            return;
        }
        cnt = DW_LD16((uintptr_t)p); /* the original rereads the count after the call */
        left -= cnt;
        p += cnt * sz;
    } while (left != 0);
    if (div) dw_hud_end();
#undef CALL_L
#undef CALL_N
}

/* the newer decomp calls the variant without the J jump table; in the port both draw the same */
void GsSortObject4(GsDOBJ2 *objp, GsOT *otp, int shift, u_long *scratch)
{
    dw_gs_model = 1;
    GsSortObject4J(objp, otp, shift, scratch);
    dw_gs_model = 0;
}
