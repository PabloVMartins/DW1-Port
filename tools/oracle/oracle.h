/* "Oracle" infrastructure: runs ORIGINAL functions of the game exe in a MIPS interpreter
   and compares with the port's reimplementations. Development tool.
   Needs the user's SLUS_010.32 (it never goes into the repository). */
#ifndef DW_ORACLE_H
#define DW_ORACLE_H
#include <stdint.h>
#include <stddef.h>
#include "../../src/psx/mips.h"

extern Mips or_cpu;
extern uint8_t *or_ram;            /* 2 MB */

int  or_init(const char *exe_path);  /* loads the exe; 0 = ok */
void or_reset_heaps(void);

/* Mirrored memory block: same initial content on the emulated side and on the host */
typedef struct OrBuf { uint32_t emu; uint8_t *host; uint32_t size; } OrBuf;
OrBuf or_alloc(uint32_t size);               /* zeroed on both sides */
OrBuf or_alloc_copy(const void *src, uint32_t size);
void  or_sync_to_emu(OrBuf b);               /* copies host -> emu */
uint8_t *or_emu_ptr(uint32_t emu_addr);      /* pointer into the emulated RAM */

/* address translation between the sides (only for blocks created with or_alloc) */
uint32_t  or_host2emu(const void *p);        /* 0 if it belongs to no block */
void     *or_emu2host(uint32_t a);           /* NULL if it does not belong */

/* calls the original function; args are 32-bit values already on the "emulated side" */
uint32_t or_call(uint32_t addr, int nargs, ...);
uint32_t or_sym(const char *name);
uint32_t or_sym_opt(const char *name);       /* 0 if it does not exist */           /* address by name (embedded table) */

/* comparisons; return the number of differences and print the first */
int or_cmp_bytes(const char *what, uint32_t emu, const void *host, uint32_t size);
/* compares an OT (n entries, increasing addresses) walking the primitive lists */
int or_cmp_ot(const char *what, uint32_t emu_ot, const void *host_ot, int n);

extern int or_verbose;
#endif

/* default hooks for libgpu functions that touch DMA/GPU (ClearOTag, ClearOTagR...) */
void or_install_std_hooks(void);
/* compares a stored pointer (emu: 32-bit value; host: pointer) through translation */
int or_cmp_ptr(const char *what, uint32_t emu_val, const void *host_val);
