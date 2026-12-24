/* Settings that can be changed with the game open: the first groups of the F1 panel. */
#ifndef DW_SETTINGS_H
#define DW_SETTINGS_H

/* row kinds: 0 = value with arrows, 1 = action, 3 = keyboard key, 4 = controller button (3 and 4: the value is the
   text of DigimonWorld.ini) */
int stg_ngroups(void);
const char *stg_group_name(int g);
int stg_nitems(int g);
int stg_item(int g, int i, char *label, int ln, char *value, int vn);
void stg_adjust(int g, int i, int dir, int big);
int stg_num_range(int g, int i, int *val, int *mn, int *mx);
void stg_num_set(int g, int i, int v);
const char *stg_hint(int g, int i);

/* waiting for the new key (1) or controller button (2) of a command; the window calls stg_captured with its name */
extern int stg_capture;
int stg_is_captured(int g, int i);
void stg_captured(const char *name);   /* NULL = give up */

extern int dw_settings_dirty;          /* something changed: dw_settings_apply runs at the next refresh */
void dw_settings_apply(void);          /* game_main.c: puts dw_cfg into effect */
void dw_settings_save(void);           /* game_main.c: writes DigimonWorld.ini if something changed */
#endif
