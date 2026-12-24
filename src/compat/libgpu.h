/* Wraps Sony's libgpu.h: reuses the structures and macros, but makes every
 * address write into a primitive go through dw_prim_link (see gfx_platform.h).
 * This directory must come BEFORE the Sony headers directory in -I. */
#ifndef DW_COMPAT_LIBGPU_H
#define DW_COMPAT_LIBGPU_H

#include_next <libgpu.h>
#include "../gpu/gfx_platform.h"

#undef setaddr
#define setaddr(p, _addr) \
    (((P_TAG *)(p))->addr = dw_prim_link(_addr))
#undef getaddr
#define getaddr(p)  ((u_long)(uintptr_t)dw_prim_ptr(((P_TAG *)(p))->addr))
#undef nextPrim
#define nextPrim(p) dw_prim_ptr(((P_TAG *)(p))->addr)
#undef isendprim
#define isendprim(p) (((P_TAG *)(p))->addr == DW_PRIM_END)
/* the original joins lists through getaddr, which no longer returns the raw field */
#undef addPrim
#define addPrim(ot, p) \
    (((P_TAG *)(p))->addr = ((P_TAG *)(ot))->addr, setaddr(ot, p))
#undef addPrims
#define addPrims(ot, p0, p1) \
    (((P_TAG *)(p1))->addr = ((P_TAG *)(ot))->addr, setaddr(ot, p0))

#endif
