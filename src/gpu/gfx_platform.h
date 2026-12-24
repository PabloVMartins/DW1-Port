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

/* The primitives link to each other through a 24-bit "addr" field. On the console it held a byte
   address (16 MB); packets and ordering tables are always 4-byte aligned, so the port stores the
   address divided by 4 and reaches 64 MB. Only memory linked in drawing lists needs to be there:
   - 0x000000..0x07FFFF: the "window" with the PS1 RAM, mapped at 0x80000000 (the game uses
     fixed console addresses as buffers, e.g. 0x80010000);
   - 0x080000..0xFFFFFE: the executable's own memory, 2 to 64 MB (32-bit, low base, no ASLR);
   - 0xFFFFFF: end of the list.
   Read and write the field only with dw_prim_ptr / dw_prim_link. */
#define DW_PSX_RAM_BASE  0x80000000u
#define DW_PSX_RAM_SIZE  0x00200000u
#define DW_PRIM_END      0x00FFFFFFu
#define DW_PRIM_LIMIT    0x04000000u

static inline void *dw_prim_ptr(uint32_t v)
{
    uint32_t a = (v & 0xFFFFFFu) << 2;
    return (void *)(uintptr_t)(a < DW_PSX_RAM_SIZE ? DW_PSX_RAM_BASE + a : a);
}

/* Stops the program with a clear message instead of corrupting memory. Physical PS1 addresses
   (0..0x1FFFFF, including 0) are accepted: on the console they point to RAM, like the window at
   0x80000000 does here. One warning per location. */
static inline uint32_t dw_prim_link_at(uintptr_t a, const char *file, int line)
{
    if (a == 0xFFFFFFu || a == 0xFFFFFFFFu) return DW_PRIM_END;
    if (a >= DW_PSX_RAM_BASE && a < DW_PSX_RAM_BASE + DW_PSX_RAM_SIZE) a -= DW_PSX_RAM_BASE;
    else if (a < DW_PSX_RAM_SIZE) {
        static const char *last_file; static int last_line;
        if (file != last_file || line != last_line) {
            fprintf(stderr, "[warning] primitive with physical address 0x%X in %s:%d\n", (unsigned)a, file ? file : "?", line);
            last_file = file; last_line = line;
        }
    }
    if (!(a & 3) && a < DW_PRIM_LIMIT - 4) return (uint32_t)(a >> 2);
    fprintf(stderr,
            "FATAL ERROR: address 0x%llX cannot be linked in a drawing list (%s:%d).\n"
            "Valid: 4-byte aligned, in the PS1 RAM (0x80000000-0x801FFFFF) or between 2 and 64 MB.\n",
            (unsigned long long)a, file ? file : "?", line);
    abort();
}
#define dw_prim_link(p) dw_prim_link_at((uintptr_t)(p), __FILE__, __LINE__)

#ifdef __cplusplus
}
#endif
#endif
