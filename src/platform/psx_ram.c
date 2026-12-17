/* "Janela" com a RAM do PS1 em 0x80000000 (2 MB). O jogo usa enderecos fixos do console
   (buffers em 0x80010000, OTs em 0x8008C000, area dos overlays...). Mapeando memoria real
   exatamente ali, esses ponteiros funcionam sem alterar o codigo do decomp.
   No Windows exige executavel de 32 bits "large address aware" rodando em Windows 64 bits. */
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
                "ERRO: nao consegui reservar a memoria do PS1 em 0x80000000.\n"
                "No Windows isso exige um Windows de 64 bits (o executavel e de 32 bits).\n");
        return -1;
    }
    memset(p, 0, DW_PSX_RAM_SIZE);
    dw_psx_ram = p;
    return 0;
}
