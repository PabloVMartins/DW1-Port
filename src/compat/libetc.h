/* Wrapper for Sony's libetc.h: the scratchpad (0x1F800000) becomes a host buffer. */
#ifndef DW_COMPAT_LIBETC_H
#define DW_COMPAT_LIBETC_H
#include_next <libetc.h>
#undef getScratchAddr
extern unsigned long dw_scratchpad[256];
#define getScratchAddr(offset) ((u_long *)(dw_scratchpad + (offset)))
#endif
