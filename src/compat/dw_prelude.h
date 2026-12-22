/* Included before every decomp file (-include). The decomp redeclares memcpy and
 * strlen with the old Sony types; here we redirect those two names to the port's own
 * functions, without touching the decomp code. The functions live in src/rt/. */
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
