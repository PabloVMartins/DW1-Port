/* Infraestrutura de "oraculo": executa funcoes ORIGINAIS do exe do jogo num interpretador
   MIPS e compara com as reimplementacoes do port. Ferramenta de desenvolvimento.
   Precisa do SLUS_010.32 do usuario (nunca vai para o repositorio). */
#ifndef DW_ORACLE_H
#define DW_ORACLE_H
#include <stdint.h>
#include <stddef.h>
#include "../../src/psx/mips.h"

extern Mips or_cpu;
extern uint8_t *or_ram;            /* 2 MB */

int  or_init(const char *exe_path);  /* carrega o exe; 0 = ok */
void or_reset_heaps(void);

/* Bloco de memoria espelhado: mesmo conteudo inicial no lado emulado e no host */
typedef struct OrBuf { uint32_t emu; uint8_t *host; uint32_t size; } OrBuf;
OrBuf or_alloc(uint32_t size);               /* zerado nos dois lados */
OrBuf or_alloc_copy(const void *src, uint32_t size);
void  or_sync_to_emu(OrBuf b);               /* copia host -> emu */
uint8_t *or_emu_ptr(uint32_t emu_addr);      /* ponteiro para a RAM emulada */

/* traducao de enderecos entre os lados (so para blocos criados com or_alloc) */
uint32_t  or_host2emu(const void *p);        /* 0 se nao pertence a nenhum bloco */
void     *or_emu2host(uint32_t a);           /* NULL se nao pertence */

/* chama funcao original; args sao valores de 32 bits ja no "lado emulado" */
uint32_t or_call(uint32_t addr, int nargs, ...);
uint32_t or_sym(const char *name);
uint32_t or_sym_opt(const char *name);       /* 0 se nao existir */           /* endereco pelo nome (tabela embutida) */

/* comparacoes; devolvem numero de diferencas e imprimem a primeira */
int or_cmp_bytes(const char *what, uint32_t emu, const void *host, uint32_t size);
/* compara uma OT (n entradas, enderecos crescentes) percorrendo as listas de primitivas */
int or_cmp_ot(const char *what, uint32_t emu_ot, const void *host_ot, int n);

extern int or_verbose;
#endif

/* ganchos padrao para funcoes da libgpu que mexem em DMA/GPU (ClearOTag, ClearOTagR...) */
void or_install_std_hooks(void);
/* compara um ponteiro armazenado (emu: valor de 32 bits; host: ponteiro) via traducao */
int or_cmp_ptr(const char *what, uint32_t emu_val, const void *host_val);
