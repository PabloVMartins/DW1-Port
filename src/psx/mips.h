#ifndef DW_MIPS_H
#define DW_MIPS_H
/* Minimal MIPS I (R3000A) + COP2 (GTE) interpreter. It runs the original
   Sony functions that are inside the game executable and compares them with the
   port's C reimplementations (dwverify tool). It is not a full PS1 emulator. */
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define MIPS_SENTINEL 0xFFFFFFF0u

struct Mips;
typedef void (*MipsHook)(struct Mips *m);

typedef struct Mips {
    uint32_t r[32], pc, npc, hi, lo;
    uint8_t *ram;          /* 2 MB */
    uint8_t scratch[1024]; /* 0x1F800000 */
    uint64_t steps;
    int err;               /* != 0: acesso invalido / instrucao desconhecida */
    char errmsg[96];
    int ld_reg;            /* pending load (1-instruction delay) */
    uint32_t ld_val;
    int nhooks;
    uint32_t hook_addr[64];
    MipsHook hook_fn[64];
    /* optional (native port): hardware registers 0x1F801000-0x1F802FFF,
       the program's own pointers (outside the PS1 RAM/scratchpad/IO: direct access),
       initial $gp/$sp values in mips_call and syscall handled as a nop */
    uint32_t (*io_rd)(uint32_t a, int n);
    void (*io_wr)(uint32_t a, uint32_t v, int n);
    int host_ptrs;
    uint32_t init_gp, init_sp;
    int syscall_nop;
} Mips;

void mips_init(Mips *m, uint8_t *ram);
/* "HLE" hooks: when the PC reaches addr, runs fn in C (which reads a0..a3 and writes v0)
   and returns to ra. Used for functions that touch hardware (DMA, GPU). */
void mips_hook(Mips *m, uint32_t addr, MipsHook fn);
/* Calls the function at addr with up to 4 args in registers and the rest on the stack (o32 ABI).
   Devolve v0; m->err indica falha. */
uint32_t mips_call(Mips *m, uint32_t addr, const uint32_t *args, int nargs);

uint32_t mips_rd32(Mips *m, uint32_t a);
void mips_wr32(Mips *m, uint32_t a, uint32_t v);

#ifdef __cplusplus
}
#endif
#endif
