/* "Window" with the PS1 RAM at 0x80000000 (2 MB). The game uses fixed console addresses
   (buffers at 0x80010000, OTs at 0x8008C000, the overlay area...). By mapping real memory
   exactly there, those pointers work without changing the decomp code.
   On Windows it requires a 32-bit "large address aware" executable running on 64-bit Windows. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../gpu/gfx_platform.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#endif

uint8_t *dw_psx_ram;

int dw_psx_ram_init(void)
{
    void *want = (void *)(uintptr_t)DW_PSX_RAM_BASE, *p;
#ifdef _WIN32
    p = VirtualAlloc(want, DW_PSX_RAM_SIZE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#else
    p = mmap(want, DW_PSX_RAM_SIZE, PROT_READ | PROT_WRITE,
             MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (p == MAP_FAILED) p = NULL;
#endif
    if (p != want) {
        fprintf(stderr,
                "ERROR: could not reserve the PS1 memory at 0x80000000.\n"
                "On Windows this requires 64-bit Windows (the executable is 32-bit).\n");
        return -1;
    }
    memset(p, 0, DW_PSX_RAM_SIZE);
    dw_psx_ram = p;
    return 0;
}
