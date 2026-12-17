/* Envolve o libgpu.h da Sony: reaproveita as estruturas e macros, mas faz toda
 * gravacao de endereco em primitiva passar por uma checagem de 24 bits.
 * Este diretorio precisa vir ANTES do diretorio dos cabecalhos da Sony no -I. */
#ifndef DW_COMPAT_LIBGPU_H
#define DW_COMPAT_LIBGPU_H

#include_next <libgpu.h>
#include "../gpu/gfx_platform.h"

#undef setaddr
#define setaddr(p, _addr) \
    (dw_check_prim_addr((uintptr_t)(_addr)), ((P_TAG *)(p))->addr = (u_long)(_addr))

#endif
