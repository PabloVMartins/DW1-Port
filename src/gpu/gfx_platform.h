#ifndef DW_GFX_PLATFORM_H
#define DW_GFX_PLATFORM_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Chamado uma vez a cada VSync emulado. A camada de plataforma (SDL3) usa isto para
   apresentar o quadro e segurar o ritmo de 60 Hz. NULL = nao faz nada (testes). */
extern void (*dw_vsync_hook)(void);

/* Memoria do port vista pelas primitivas da GPU (campo "addr" de 24 bits):
   - 0x000000..0x1FFFFF: a "janela" com a RAM do PS1, mapeada em 0x80000000 (o jogo usa
     enderecos fixos do console como buffers, ex. 0x80010000);
   - 0x200000..0xFFFFFF: memoria do proprio executavel (32 bits, base baixa, sem ASLR).
   Esta checagem para o programa com uma mensagem clara em vez de corromper memoria. */
#define DW_PSX_RAM_BASE  0x80000000u
#define DW_PSX_RAM_SIZE  0x00200000u

static inline void *dw_addr24_ptr(uint32_t a)
{
    a &= 0xFFFFFFu;
    return (void *)(uintptr_t)(a < DW_PSX_RAM_SIZE ? DW_PSX_RAM_BASE + a : a);
}

/* enderecos fisicos do PS1 (0..0x1FFFFF, inclusive 0) sao aceitos: no console eles
   apontam para a RAM, como a janela em 0x80000000 faz aqui. Um aviso por local. */
static inline void dw_check_prim_addr_at(uintptr_t a, const char *file, int line)
{
    if (a == 0xFFFFFFu || a == 0xFFFFFFFFu) return;
    if (a >= DW_PSX_RAM_BASE && a < DW_PSX_RAM_BASE + DW_PSX_RAM_SIZE) return;
    if (a >= DW_PSX_RAM_SIZE && a <= 0xFFFFFFu) return;
    if (a < DW_PSX_RAM_SIZE) {
        static const char *last_file; static int last_line;
        if (file != last_file || line != last_line) {
            fprintf(stderr, "[aviso] primitiva com endereco fisico 0x%X em %s:%d\n", (unsigned)a, file ? file : "?", line);
            last_file = file; last_line = line;
        }
        return;
    }
    fprintf(stderr,
            "ERRO FATAL: endereco 0x%llX nao pode ir no campo de 24 bits de uma primitiva (%s:%d).\n"
            "Validos: RAM do PS1 (0x80000000-0x801FFFFF) ou memoria do executavel entre 2 e 16 MB.\n",
            (unsigned long long)a, file ? file : "?", line);
    abort();
}
#define dw_check_prim_addr(a) dw_check_prim_addr_at((a), __FILE__, __LINE__)

#ifdef __cplusplus
}
#endif
#endif
