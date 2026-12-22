/* Wraps Sony's libgpu.h: reuses the structures and macros, but makes every
 * address write into a primitive go through a 24-bit check.
 * This directory must come BEFORE the Sony headers directory in -I. */
#ifndef DW_COMPAT_LIBGPU_H
#define DW_COMPAT_LIBGPU_H

#include_next <libgpu.h>
#include "../gpu/gfx_platform.h"

#undef setaddr
#define setaddr(p, _addr) \
    (dw_check_prim_addr((uintptr_t)(_addr)), ((P_TAG *)(p))->addr = (u_long)(_addr))

#endif
