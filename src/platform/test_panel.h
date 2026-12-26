/* Test/cheat panel model (game side). Implemented in test_panel_game.c, which is compiled
 * together with the decomp (it reads and changes game globals). The panel (ui.c) only
 * sees this plain interface, so it needs no decomp headers. */
#ifndef DW_TRAPACAS_H
#define DW_TRAPACAS_H

extern int dwc_en;       /* 1 = English labels, 0 = pt-BR (set by the panel) */
extern int dwc_open;     /* panel visible: the game ignores the keyboard/gamepad */

int dwc_ngroups(void);   /* 0 = no game in progress: there is nothing to change yet */
const char *dwc_group_name(int g);
int dwc_nitems(int g);
/* fills label and value text. Returns the kind: 0 = value row (arrows), 1 = action (button),
   2 = information only. */
int dwc_item(int g, int i, char *label, int ln, char *value, int vn);
/* dir: -1/+1 change the value; 0 = run the action. big: 1 = large step. */
void dwc_adjust(int g, int i, int dir, int big);
/* rows that choose one entry of a long list (Digimon, move, map, item) get a searchable picker */
int dwc_choice_count(int g, int i);                    /* 0 = not a list row */
void dwc_choice_name(int g, int i, int idx, char *out, int n);   /* "" = invalid entry */
int dwc_choice_get(int g, int i);
void dwc_choice_set(int g, int i, int idx);
/* numeric rows can be typed: returns 1 and fills the current value and the limits */
int dwc_num_range(int g, int i, int *val, int *mn, int *mx);
void dwc_num_set(int g, int i, int v);   /* clamps to the row limits */
const char *dwc_status(void);
/* called once per frame from the game loop (applies queued work, test hook) */
void dwc_frame(long frame);
/* scenario actions (docs/RECORDINGS.md): 1 = done, 2 = done and the run ends, 0 = the game cannot take it yet, -1 = unknown or bad value */
int dwc_command(const char *name, int a, int b);
int dwc_select_free(void);  /* 1 = the game does not use Select now: it opens the panel */
int dwc_mash(long frame);   /* the action "mash" is holding Cross in this frame */
/* one line with the main values of the game (checkpoints of the recordings) */
void dwc_state(char *out, int n);
void dwc_care_state(char *out, int n);

#endif
