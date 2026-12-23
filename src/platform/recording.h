/* Recordings and test scenarios: one text file with the controls, the settings that change the
   game, the test panel actions and checkpoints of the game state (format: docs/RECORDINGS.md). */
#ifndef DW_RECORDING_H
#define DW_RECORDING_H
#include <stdint.h>

int rec_open(const char *path);      /* starts a recording; 0 = failed */
int rec_is_open(void);
void rec_begin(void);                /* writes the header; call it when the settings are final */
int rec_load(const char *path);      /* loads a file to replay and applies its settings; 0 = failed */
int rec_replaying(void);
int rec_finished(long frame);        /* the action "finish" ran */
long rec_end_frame(void);            /* "end FRAME" of the file or its last checkpoint; -1 = none */
int rec_card_copy(const char *src, const char *replay_path);   /* the replay plays on a copy of the card */
/* once per frame: start (before the window, whose panel records changes), actions, controls, end */
void rec_frame_start(long frame);
void rec_frame_actions(long frame);
uint32_t rec_frame_pad(long frame);  /* controls of the replay */
void rec_frame_end(long frame, uint32_t pad);
/* the test panel reports what it is about to change (kind: 'a' adjust, 'n' number, 'c' choice) */
void rec_panel(char kind, int g, int i, int a, int b);
int rec_finish(void);                /* prints the result; 0 = ok, 3 = diverged or an action did not run */

#endif
