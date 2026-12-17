#ifndef DW_MIPS_H
#define DW_MIPS_H
/* Interpretador minimo de MIPS I (R3000A) + COP2 (GTE). Serve para executar as
   funcoes originais da Sony que estao dentro do executavel do jogo e comparar com as
   reimplementacoes em C do port (ferramenta dwverify). Nao e um emulador de PS1 completo. */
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
    int ld_reg;            /* load pendente (atraso de 1 instrucao) */
    uint32_t ld_val;
    int nhooks;
    uint32_t hook_addr[64];
    MipsHook hook_fn[64];
    /* opcionais (port nativo): registradores de hardware 0x1F801000-0x1F802FFF,
       ponteiros do proprio programa (fora da RAM/scratchpad/IO do PS1: acesso direto),
       valores iniciais de $gp/$sp em mips_call e syscall tratado como nop */
    uint32_t (*io_rd)(uint32_t a, int n);
    void (*io_wr)(uint32_t a, uint32_t v, int n);
    int host_ptrs;
    uint32_t init_gp, init_sp;
    int syscall_nop;
} Mips;

void mips_init(Mips *m, uint8_t *ram);
/* Ganchos "HLE": quando o PC chega em addr, executa fn em C (que le a0..a3 e grava v0)
   e retorna para ra. Usado para funcoes que mexem em hardware (DMA, GPU). */
void mips_hook(Mips *m, uint32_t addr, MipsHook fn);
/* Chama a funcao em addr com ate 4 args em registradores e o resto na pilha (ABI o32).
   Devolve v0; m->err indica falha. */
uint32_t mips_call(Mips *m, uint32_t addr, const uint32_t *args, int nargs);

uint32_t mips_rd32(Mips *m, uint32_t a);
void mips_wr32(Mips *m, uint32_t a, uint32_t v);

#ifdef __cplusplus
}
#endif
#endif
