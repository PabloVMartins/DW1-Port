#ifndef DW_TEXTOS_H
#define DW_TEXTOS_H
/* Exports the dialogue pages of the player's disc to <outdir>/dialogues.txt. 0 = ok. */
int dw_export_texts(const char *image, const char *outdir);
/* Loads <dir>/dialogues*.txt translations (see dw_export_texts). Returns the page count. */
int dw_text_load(const char *dir);
#endif
