#ifndef DW_PSX_MEM_H
#define DW_PSX_MEM_H

#include <stddef.h>
#include <stdint.h>

#include "../disc/disc.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PSX_RAM_SIZE 0x200000u /* 2 MB */

/* Enderecos virtuais do PS1: KUSEG 0x0..., KSEG0 0x8..., KSEG1 0xA... todos
   espelham os mesmos 2 MB de RAM. Esta funcao mascara e devolve o offset. */
static inline uint32_t psx_ram_off(uint32_t vaddr) { return vaddr & 0x1FFFFFu; }
int psx_addr_is_ram(uint32_t vaddr); /* 1 se o endereco cai nos 2 MB de RAM */

typedef struct PsxMachine {
    uint8_t *ram;      /* PSX_RAM_SIZE bytes */
} PsxMachine;

int  psx_init(PsxMachine *m);
void psx_free(PsxMachine *m);

/* Copia bytes para a RAM emulada. 0 = ok, -1 = fora da RAM. */
int  psx_write(PsxMachine *m, uint32_t vaddr, const void *src, size_t n);
/* Ponteiro direto para a RAM emulada (NULL se fora da RAM / alem do fim). */
void *psx_ptr(PsxMachine *m, uint32_t vaddr, size_t n);

typedef struct PsxExeInfo {
    uint32_t pc, gp, load_addr, size, sp;
} PsxExeInfo;

/* Interpreta e carrega um PS-X EXE (arquivo inteiro em buf). 0 = ok. */
int psx_load_exe(PsxMachine *m, const uint8_t *buf, size_t len, PsxExeInfo *info);

/* Overlays do disco USA: nome, arquivo e endereco de carga (config/us/overlay.ld
   do decomp). load_addr == 0 significa "ainda desconhecido". */
typedef struct PsxOverlayDef {
    const char *name;
    const char *disc_path;
    uint32_t load_addr;
} PsxOverlayDef;

const PsxOverlayDef *psx_overlay_find(const char *name); /* sem diferenciar maiusculas */
const PsxOverlayDef *psx_overlay_table(size_t *count);

/* Carrega o arquivo do disco no endereco do overlay. Devolve bytes copiados ou -1. */
long psx_load_overlay(PsxMachine *m, Disc *d, const PsxOverlayDef *ov);

/* Le o arquivo inteiro do disco para a memoria do host (malloc). */
uint8_t *psx_read_disc_file(Disc *d, const char *path, size_t *out_size);

#ifdef __cplusplus
}
#endif
#endif
