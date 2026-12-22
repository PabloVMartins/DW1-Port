#ifndef DW_GFX_PLATFORM_H
#define DW_GFX_PLATFORM_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Called once at every emulated VSync. The platform layer (SDL3) uses it to
   present the frame and hold the 60 Hz pace. NULL = does nothing (tests). */
extern void (*dw_vsync_hook)(void);

/* Port memory as seen by the GPU primitives (24-bit "addr" field):
   - 0x000000..0x1FFFFF: the "window" with the PS1 RAM, mapped at 0x80000000 (the game uses
     fixed console addresses as buffers, e.g. 0x80010000);
   - 0x200000..0xFFFFFF: the executable's own memory (32-bit, low base, no ASLR).
   This check stops the program with a clear message instead of corrupting memory. */
#define DW_PSX_RAM_BASE  0x80000000u
#define DW_PSX_RAM_SIZE  0x00200000u

static inline void *dw_addr24_ptr(uint32_t a)
{
    a &= 0xFFFFFFu;
    return (void *)(uintptr_t)(a < DW_PSX_RAM_SIZE ? DW_PSX_RAM_BASE + a : a);
}

/* physical PS1 addresses (0..0x1FFFFF, including 0) are accepted: on the console they
   point to RAM, like the window at 0x80000000 does here. One warning per location. */
static inline void dw_check_prim_addr_at(uintptr_t a, const char *file, int line)
{
    if (a == 0xFFFFFFu || a == 0xFFFFFFFFu) return;
    if (a >= DW_PSX_RAM_BASE && a < DW_PSX_RAM_BASE + DW_PSX_RAM_SIZE) return;
    if (a >= DW_PSX_RAM_SIZE && a <= 0xFFFFFFu) return;
    if (a < DW_PSX_RAM_SIZE) {
        static const char *last_file; static int last_line;
        if (file != last_file || line != last_line) {
            fprintf(stderr, "[warning] primitive with physical address 0x%X in %s:%d\n", (unsigned)a, file ? file : "?", line);
            last_file = file; last_line = line;
        }
        return;
    }
    fprintf(stderr,
            "FATAL ERROR: address 0x%llX cannot go in the 24-bit field of a primitive (%s:%d).\n"
            "Valid: PS1 RAM (0x80000000-0x801FFFFF) or executable memory between 2 and 16 MB.\n",
            (unsigned long long)a, file ? file : "?", line);
    abort();
}
#define dw_check_prim_addr(a) dw_check_prim_addr_at((a), __FILE__, __LINE__)

#ifdef __cplusplus
}
#endif
#endif
