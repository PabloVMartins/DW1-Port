#ifndef DW_CONFIG_H
#define DW_CONFIG_H
/* User settings (DigimonWorld.ini). Button order: up, down, left, right, x, circle,
   square, triangle, l1, r1, l2, r2, start, select. */
#define DW_NBUTTONS 14

/* Game modes of the launcher. A mode is a set of values for the options below (config.c); Custom is any other
   combination, and the last one used is kept so that the player can go back to it. */
enum { DW_MODE_ORIGINAL, DW_MODE_EXPANDED, DW_MODE_CUSTOM, DW_NMODES };
#define DW_NMODEOPTS 13

typedef struct {
    int show_launcher;
    int window_scale, fullscreen, smooth_filter, aspect, resolution;
    int volume, video_volume, sound, videos;
    char keys[DW_NBUTTONS][96];
    char pad[DW_NBUTTONS][96];
    int precise;    /* precise geometry (no jitter) at the higher internal resolution */
    int smooth_60;  /* 60 fps: interpolated in-between frames */
    int widescreen; /* 1 = 16:9 picture (shows more scenery at the sides) */
    int software_render; /* 1 = draw on the CPU instead of the graphics card */
    int mod_expanded;    /* expanded evolutions: opponents of the disc as partners, Mega level */
    int mod_bonus_super; /* mod: Bonus Try super help (Vicen04) */
    int mod_run;         /* mod: hold R1 in the field to run (slow walk moves to R2) */
    int mod_battle_speed; /* mod: R2 in battle toggles x1/x2 */
    int mod_sprite_npcs; /* mod: Digimon drawn as 2D pictures use their 3D models */
    int mod_rare;        /* Mamemon, MetalMamemon and Piximon show up 10% of the time instead of 3% */
    int mod_amounts;     /* characters that sell or trade one item at a time ask for the amount */
    int mod_test_panel;  /* mod: in-game test panel (F1) */
    int new_species;     /* expanded mode (Ascension in the launcher): new Digimon built from other discs, with a memory card of its own */
    char disc_path[4][1024]; /* where the images of the discs were (DW_DISC_* of converter.h) */
    int check_updates;     /* look for a newer version when the launcher opens */
    int language;          /* launcher language: -1 = auto (system), 0 = pt-BR, 1 = English */
    int has_custom, custom[DW_NMODEOPTS];   /* values of the Custom mode, once there is one */
} DwConfig;

extern DwConfig dw_cfg;
extern DwConfig dw_cfg_defaults;   /* factory values */
extern const char *const dw_cfg_button_names[DW_NBUTTONS];
void dw_config_load(const char *path);
void dw_config_save(const char *path);
extern int dw_cfg_fresh;           /* the .ini had no settings yet: the launcher starts in the Original mode */
int dw_mode_current(void);         /* DW_MODE_* that the settings amount to */
void dw_mode_set(int mode);
void dw_mode_keep_custom(void);    /* remembers the settings if they are a Custom mode */

#endif
