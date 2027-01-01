#ifndef DW_UI_H
#define DW_UI_H
/* Launcher (settings before the game), drawn in software into a pixel buffer.
   SDL-independent: launcher_sdl.c handles the window and the events; tools/ui_preview.c
   renders images of the screens for checking. */
#include <stdint.h>

#define UI_W 1000      /* logical size of the window */
#define UI_H 640

enum { UI_NONE, UI_PLAY, UI_QUIT, UI_OPEN_FOLDER, UI_OPEN_URL, UI_BACKUP_CARD, UI_OPEN_SHOTS, UI_PLAY_DEBUG,
       UI_ROM_BROWSE, UI_ROM_CHANGED, UI_INSTALL,
       UI_UPDATE, UI_UPDATE_CHECK, UI_UPDATE_NOTES };
/* updates: not checked, looking, none, could not look, newer version, downloading, download failed */
enum { UP_IDLE, UP_CHECKING, UP_CURRENT, UP_OFFLINE, UP_AVAILABLE, UP_DOWNLOADING, UP_FAILED };
#define UI_MAXROM 4
enum { UI_PAGE_HOME, UI_PAGE_SETTINGS, UI_PAGE_FILES, UI_PAGE_SAVES, UI_PAGE_ABOUT, UI_NPAGES };
enum { UI_TAB_GAME, UI_TAB_VIDEO, UI_TAB_GRAPHICS, UI_TAB_AUDIO, UI_TAB_CONTROLS, UI_TAB_MODS, UI_TAB_INTERFACE, UI_NTABS };   /* tabs of the Settings page */

typedef struct {
    float mx, my;        /* mouse in logical coordinates */
    int mdown, mclick, mrelease;
    float wheel;
    int key_enter, key_esc, key_back;
    int key_left, key_right, key_home, key_end, key_del, key_all, key_copy, key_cut, shift;   /* editing of a text field */
    int tab_prev, tab_next;     /* Q / W, LB / RB: tabs of the Settings page */
    char text[1100];        /* text typed/pasted in this frame (UTF-8) */
    const char *key_name;   /* key pressed (SDL name) during the capture */
    const char *pad_name;   /* controller button (.ini name) during the capture */
    int pad_start;          /* controller Start (outside the capture) */
    double time;            /* segundos (animacoes) */
} UiInput;

typedef struct {
    int page, tab;                     /* UI_PAGE_*, UI_TAB_* */
    int capturing, cap_row, cap_pad;   /* key/button capture on the Controls page */
    int drag;                          /* slider being dragged (id) */
    int more;                          /* the menu beside Play is open */
    int action;
    char message[160];                 /* notice on the Saves page etc. */
    /* information shown (filled in by the window) */
    int data_ok;
    int species_ok;                    /* the new Digimon are built */
    int checking;                      /* still looking whether they are (species_ok is not known yet) */
    /* ROMs used by the port (filled by the window): the first is the game, the others are for the new Digimon */
    int nrom;
    struct {
        const char *title;      /* e.g. "Digimon World (USA)" */
        const char *serial;     /* e.g. "SLUS-01032" */
        char path[1100];        /* typed / chosen path */
        int state;              /* 0 = empty, 1 = valid, 2 = cannot open, 3 = wrong game, 4 = still looking */
    } rom[UI_MAXROM];
    int rom_focus;              /* text field with the keyboard focus (-1 = none) */
    int caret, sel, view;       /* of that field, in bytes: cursor, other end of the selection, first byte shown */
    char clip[1100];            /* text to put in the clipboard (the window empties it) */
    int rom_act;                /* row of the last browse / change action */
    int installing, inst_pct, inst_err;   /* install running / progress / error code (0 = none) */
    int up_state, up_pct, up_err;         /* UP_*, progress, DW_UP_* code of the failure */
    char up_version[32];                  /* the newer version */
    int card_exists, card_saves, card_blocks;
    char card_path[512];
    char pad_name[96];
    const char *version;
    const char *url;
} Ui;

void ui_init(Ui *ui);
/* draws a frame into fb (fw x fh pixels, scale = pixels per logical unit) and handles the input */
void ui_frame(Ui *ui, uint32_t *fb, int fw, int fh, float scale, const UiInput *in);

/* Test panel (F1 in game): drawn on top of the game image */
#define CHEAT_W 900
#define CHEAT_H 540
typedef struct {
    float mx, my;        /* mouse in panel coordinates */
    int mclick;
    float wheel;
    int up, down, left, right, enter, tab, shift, back, esc;   /* teclas (inclui repeticao) */
    char text[32];       /* text typed in this frame (UTF-8) */
} CheatIn;
int ui_cheat_frame(uint32_t *fb, const CheatIn *in);   /* returns 1 = close the panel */   /* fb: CHEAT_W x CHEAT_H, 0xFFRRGGBB */

extern int dw_ui_en;   /* launcher language: 0 = pt-BR, 1 = English */

#endif
