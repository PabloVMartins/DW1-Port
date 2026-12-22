#ifndef DW_NEW_DIGIMON_H
#define DW_NEW_DIGIMON_H
#include <stdint.h>
/* new species from "<game folder>/New Digimon" (docs in new_digimon.c) */
int dw_new_digimon_load(const char *root);                    /* returns how many were loaded */
int dw_new_digimon_sector(uint32_t lba, uint8_t *out);        /* 1 = the sector belongs to them (2048 bytes) */
uint32_t dw_new_digimon_find(const char *name, uint32_t *size); /* first sector of N180.MMD/.TIM; 0 = not theirs */
#endif
