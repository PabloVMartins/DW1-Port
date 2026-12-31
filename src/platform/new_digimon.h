#ifndef DW_NEW_DIGIMON_H
#define DW_NEW_DIGIMON_H
#include <stdint.h>
/* new species from "<game folder>/New Digimon" (docs in new_digimon.c) */
int dw_new_digimon_load(const char *root);                    /* returns how many were loaded */
int dw_new_digimon_sector(uint32_t lba, uint8_t *out);        /* 1 = the sector belongs to them (2048 bytes) */
uint32_t dw_new_digimon_find(const char *name, uint32_t *size); /* first sector of N180.MMD/.TIM; 0 = not theirs */
int dw_new_species(int type);                                 /* loaded */
int dw_new_species_body(int type, const int8_t **map);        /* species whose animations complete it; 0 = it needs none */
uint8_t *dw_new_species_model(int type, uint32_t *size);
int dw_new_species_link(int from, int to);                    /* evolution given in either file */
const uint16_t *dw_new_species_icon(int type, const uint8_t **pixels); /* 16 colors and 16x16 of 4 bits; NULL = it has none */
/* finishers.c */
int dw_finisher_key(int type, const char *key, const char *text, const int *v, int n);
int dw_finisher_scene(int type, uint8_t *data, uint32_t size);
int dw_own_finisher(int type);
#endif
