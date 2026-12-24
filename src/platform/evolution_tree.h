/* Expanded evolutions: Digimon of the original disc that were only opponents become partners,
   with their own requirements, and Machinedramon opens the Mega level. */
#ifndef DW_EVOLUTION_TREE_H
#define DW_EVOLUTION_TREE_H

extern int dw_expanded;                      /* the option; the new partners' data is there either way, so saves always open */
void dw_expanded_apply(int on);              /* fills the tables of the game (first call) and switches levels and moves */
int dw_new_partner_donor(int type);          /* partner whose animations and data fill what a new partner lacks; 0 = none */
void dw_partner_changed(int type);           /* a model was loaded as the partner */
extern int dw_care_anims_error;              /* animations that could not be built (tests) */
#endif
