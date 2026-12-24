/* Expanded evolutions: Digimon of the original disc that were only opponents become partners,
   with their own requirements, and Machinedramon opens the Mega level. */
#ifndef DW_EVOLUTION_TREE_H
#define DW_EVOLUTION_TREE_H

extern int dw_expanded;                      /* the option; the new partners' data is there either way, so saves always open */
void dw_expanded_apply(int on);              /* fills the tables of the game (first call) and switches levels and moves */
int dw_new_partner_donor(int type);          /* partner whose animations and data fill what a new partner lacks; 0 = none */
void dw_partner_changed(int type);           /* a model was loaded as the partner */
extern int dw_chart_full;                    /* test panel: the chart shows every species as raised (evolution_chart.c) */
int dw_is_partner_species(int type);         /* can be a partner with the option on */
int dw_standing_model(int type, const unsigned char **file, unsigned *size, float rot[][3][3], float pos[][3], short *object);
/* 4 bits per pixel, 32 pixels a line; returns the size: 16 (of the disc) or 32 (made from the model). species_icons.c */
int dw_species_icon(int type, int frame, unsigned char out[32][16], int *palette);
enum { DW_ICON_PALETTES = 9 };
const unsigned short *dw_icon_palette(int palette);                                  /* 16 colors */
extern int dw_care_anims_error;              /* animations that could not be built (tests) */
#endif
