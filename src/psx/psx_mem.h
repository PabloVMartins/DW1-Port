#ifndef DW_PSX_MEM_H
#define DW_PSX_MEM_H

#include <stddef.h>
#include <stdint.h>

#include "../disc/disc.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PSX_RAM_SIZE 0x200000u /* 2 MB */

/* PS1 virtual addresses: KUSEG 0x0..., KSEG0 0x8..., KSEG1 0xA... all
   mirror the same 2 MB of RAM. This function masks and returns the offset. */
static inline uint32_t psx_ram_off(uint32_t vaddr) { return vaddr & 0x1FFFFFu; }
int psx_addr_is_ram(uint32_t vaddr); /* 1 if the address falls in the 2 MB of RAM */

typedef struct PsxMachine {
    uint8_t *ram;      /* PSX_RAM_SIZE bytes */
} PsxMachine;

int  psx_init(PsxMachine *m);
void psx_free(PsxMachine *m);

/* Copies bytes into the emulated RAM. 0 = ok, -1 = outside RAM. */
int  psx_write(PsxMachine *m, uint32_t vaddr, const void *src, size_t n);
/* Direct pointer into the emulated RAM (NULL if outside RAM / past the end). */
void *psx_ptr(PsxMachine *m, uint32_t vaddr, size_t n);

typedef struct PsxExeInfo {
    uint32_t pc, gp, load_addr, size, sp;
} PsxExeInfo;

/* Parses and loads a PS-X EXE (whole file in buf). 0 = ok. */
int psx_load_exe(PsxMachine *m, const uint8_t *buf, size_t len, PsxExeInfo *info);

/* Overlays of the US disc: name, file and load address (config/us/overlay.ld
   of the decomp). load_addr == 0 means "still unknown". */
typedef struct PsxOverlayDef {
    const char *name;
    const char *disc_path;
    uint32_t load_addr;
} PsxOverlayDef;

const PsxOverlayDef *psx_overlay_find(const char *name); /* case-insensitive */
const PsxOverlayDef *psx_overlay_table(size_t *count);

/* Loads the disc file at the overlay's address. Returns bytes copied or -1. */
long psx_load_overlay(PsxMachine *m, Disc *d, const PsxOverlayDef *ov);

/* Reads the whole file from the disc into host memory (malloc). */
uint8_t *psx_read_disc_file(Disc *d, const char *path, size_t *out_size);

#ifdef __cplusplus
}
#endif
#endif
