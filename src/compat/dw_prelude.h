/* Incluido antes de cada arquivo do decomp (-include). O decomp redeclara memcpy e
 * strlen com os tipos antigos da Sony; aqui desviamos esses dois nomes para funcoes
 * proprias do port, sem tocar no codigo do decomp. As funcoes ficam em src/rt/. */
#ifndef DW_PRELUDE_H
#define DW_PRELUDE_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define strlen dw_strlen
#define memcpy dw_memcpy
int32_t dw_strlen(char *s);
void dw_memcpy(uint8_t *dst, uint8_t *src, uint32_t size);
#endif
