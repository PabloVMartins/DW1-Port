/* User settings: DigimonWorld.ini in the executable's folder.
   Created with the default values the first time. Command-line options take priority. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stddef.h>
#include "config.h"

DwConfig dw_cfg = {
    1,   /* show_launcher: settings window before the game */
    3,   /* window_scale */
    0,   /* fullscreen */
    0,   /* smooth_filter */
    0,   /* aspect: 0 = 4:3, 1 = stretch, 2 = integer */
    2,   /* internal resolution (1 = original PS1) */
    100, /* volume */
    100, /* video_volume */
    1,   /* sound */
    1,   /* videos */
    {    /* keys (SDL names) for each PS1 button */
        "Up", "Down", "Left", "Right", "Z, K", "X, L", "A, J", "S, I",
        "Q", "W", "E", "R", "Return", "Backspace, Right Shift"
    },
    {    /* pad */
        "dpup", "dpdown", "dpleft", "dpright", "south", "east", "west", "north",
        "lb", "rb", "lt", "rt", "start", "select"
    },
    1,   /* precise */
    1,   /* smooth_60 (60 fps) */
    0,   /* widescreen */
    0,   /* software_render */
    1,   /* mod_expanded */
    0,   /* mod_bonus_super */
    1,   /* mod_run */
    1,   /* mod_battle_speed */
    1,   /* mod_sprite_npcs */
    1,   /* mod_rare */
    1,   /* mod_amounts */
    0,   /* mod_test_panel */
    0,   /* new_species */
    { "", "", "", "" }, /* disc_path */
    1,   /* check_updates */
    -1   /* language: auto */
};

const char *const dw_cfg_button_names[DW_NBUTTONS] = {
    "up", "down", "left", "right", "x", "circle", "square", "triangle",
    "l1", "r1", "l2", "r2", "start", "select"
};

/* options that make up a mode. Volume, keys, window and the like are of the player, not of the mode */
static const struct { const char *name; size_t at; int original, expanded; } mode_opts[DW_NMODEOPTS] = {
#define O(name, field, o, e) { name, offsetof(DwConfig, field), o, e }
    O("new_digimon", new_species, 0, 1), O("expanded_evolutions", mod_expanded, 0, 1), O("digimon_3d", mod_sprite_npcs, 0, 1),
    O("run_r1", mod_run, 0, 1), O("battle_speed_r2", mod_battle_speed, 0, 1), O("rare_encounters", mod_rare, 0, 1),
    O("buy_amounts", mod_amounts, 0, 1),
    O("bonus_try_super_help", mod_bonus_super, 0, 0), O("test_panel", mod_test_panel, 0, 0),
    O("resolution", resolution, 1, 4), O("widescreen", widescreen, 0, 1), O("smooth_60fps", smooth_60, 0, 1), O("smooth", smooth_filter, 0, 0)
#undef O
};
#define OPT(k) (*(int *)((char *)&dw_cfg + mode_opts[k].at))
int dw_cfg_fresh;

int dw_mode_current(void)
{
    int k, o = 1, e = 1;
    for (k = 0; k < DW_NMODEOPTS; k++) {
        if (&OPT(k) == &dw_cfg.mod_expanded && dw_cfg.new_species) continue;   /* always on with the new Digimon */
        o &= OPT(k) == mode_opts[k].original;
        e &= OPT(k) == mode_opts[k].expanded;
    }
    return o ? DW_MODE_ORIGINAL : e ? DW_MODE_EXPANDED : DW_MODE_CUSTOM;
}

void dw_mode_set(int mode)
{
    int k;
    if (mode == DW_MODE_CUSTOM && !dw_cfg.has_custom) return;
    for (k = 0; k < DW_NMODEOPTS; k++)
        OPT(k) = mode == DW_MODE_CUSTOM ? dw_cfg.custom[k] : mode == DW_MODE_EXPANDED ? mode_opts[k].expanded : mode_opts[k].original;
}

void dw_mode_keep_custom(void)
{
    int k;
    if (dw_cfg_fresh || dw_mode_current() != DW_MODE_CUSTOM) return;
    dw_cfg.has_custom = 1;
    for (k = 0; k < DW_NMODEOPTS; k++) dw_cfg.custom[k] = OPT(k);
}

static void trim(char *s)
{
    char *e;
    while (isspace((unsigned char)*s)) memmove(s, s + 1, strlen(s));
    e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
}

void dw_config_save(const char *path)
{
    FILE *f = fopen(path, "w");
    int i;
    if (!f) return;
    dw_mode_keep_custom();
    fprintf(f,
        "; Digimon World (native port) settings.\n"
        "; Edit here or in the settings window that opens before the game.\n"
        "; Delete this file to go back to the defaults.\n\n"
        "[general]\n"
        "; 0 = open the game directly, without the settings window\n"
        "show_launcher = %d\n"
        "; menu language: auto (from the system), pt, en\n"
        "language = %s\n"
        "; 1 = the menu looks for a newer version on GitHub when it opens\n"
        "check_updates = %d\n"
        "; original, or expanded (Ascension in the launcher): new Digimon built from your other discs, with a memory card of its own\n"
        "mode = %s\n\n"
        "[window]\n"
        "; initial window size (1 = 320x240, 2 = 640x480, 3 = 960x720...)\n"
        "scale = %d\n"
        "; 1 = start in fullscreen (Alt+Enter toggles while playing)\n"
        "fullscreen = %d\n"
        "; 0 = sharp pixels, 1 = smoothed picture\n"
        "smooth = %d\n"
        "; internal resolution: 1 = original PS1 (320x240), 2, 3 or 4 = sharper\n"
        "; (with 2 or more, 3D models also stop jittering: precise geometry)\n"
        "resolution = %d\n"
        "; 1 = 60 frames per second (in-between frames; the game keeps the same speed)\n"
        "smooth_60fps = %d\n"
        "; 0 = 4:3 like the original, 1 = 16:9 widescreen (shows more scenery at the sides)\n"
        "widescreen = %d\n"
        "; 0 = draw on the graphics card (OpenGL), 1 = on the CPU\n"
        "software_render = %d\n\n"
        "[mods]\n"
        "; expanded evolutions: Digimon that were only opponents can be raised, and there is a Mega level\n"
        "expanded_evolutions = %d\n"
        "; Bonus Try super help (the reels look for the right symbol all the way round)\n"
        "bonus_try_super_help = %d\n"
        "; hold R1 in the field to run (slow walk moves to R2)\n"
        "run_r1 = %d\n"
        "; R2 in battle toggles the speed between x1 and x2\n"
        "battle_speed_r2 = %d\n"
        "; Digimon drawn as 2D pictures in the scenery use their 3D models\n"
        "digimon_3d = %d\n"
        "; Mamemon, MetalMamemon and Piximon show up 10%% of the time in their maps, instead of 3%%\n"
        "rare_encounters = %d\n"
        "; the characters that sell or trade one item at a time ask how many\n"
        "buy_amounts = %d\n"
        "; in-game test panel (F1): stats, evolution, teleport, items\n"
        "test_panel = %d\n\n"
        "[sound]\n"
        "; 0 = no sound\n"
        "sound = %d\n"
        "; overall and video volume, from 0 to 100\n"
        "volume = %d\n"
        "video_volume = %d\n\n"
        "[videos]\n"
        "; 0 = skip the intro and the ending videos\n"
        "show = %d\n\n"
        "[keyboard]\n"
        "; key names as in SDL (e.g. Up, Return, Space, Left Shift, Keypad 8);\n"
        "; more than one key per button, separated by commas\n",
        dw_cfg.show_launcher, dw_cfg.language == 0 ? "pt" : dw_cfg.language == 1 ? "en" : "auto", dw_cfg.check_updates, dw_cfg.new_species ? "expanded" : "original", dw_cfg.window_scale, dw_cfg.fullscreen, dw_cfg.smooth_filter,
        dw_cfg.resolution, dw_cfg.smooth_60, dw_cfg.widescreen, dw_cfg.software_render, dw_cfg.mod_expanded, dw_cfg.mod_bonus_super, dw_cfg.mod_run, dw_cfg.mod_battle_speed, dw_cfg.mod_sprite_npcs, dw_cfg.mod_rare, dw_cfg.mod_amounts, dw_cfg.mod_test_panel, dw_cfg.sound, dw_cfg.volume, dw_cfg.video_volume, dw_cfg.videos);
    for (i = 0; i < DW_NBUTTONS; i++) fprintf(f, "%s = %s\n", dw_cfg_button_names[i], dw_cfg.keys[i]);
    fprintf(f, "\n[controller]\n"
               "; controller buttons: south, east, west, north (position, as on the PlayStation),\n"
               "; lb, rb, lt, rt, l3, r3, start, select, dpup, dpdown, dpleft, dpright\n");
    for (i = 0; i < DW_NBUTTONS; i++) fprintf(f, "%s = %s\n", dw_cfg_button_names[i], dw_cfg.pad[i]);
    fprintf(f, "\n[discs]\n; last place of the disc images\ndigimon_world = %s\nrumble_arena = %s\ndigital_card_battle = %s\ndigimon_world_2 = %s\n", dw_cfg.disc_path[0], dw_cfg.disc_path[1], dw_cfg.disc_path[2], dw_cfg.disc_path[3]);
    if (dw_cfg.has_custom) {
        fprintf(f, "\n[custom]\n; what the Custom mode of the launcher goes back to; the values in use are the ones above\n");
        for (i = 0; i < DW_NMODEOPTS; i++) fprintf(f, "%s = %d\n", mode_opts[i].name, dw_cfg.custom[i]);
    }
    fclose(f);
}

DwConfig dw_cfg_defaults;

void dw_config_load(const char *path)
{
    FILE *f = fopen(path, "r");
    char line[1200], sec[32] = "";
    static int once;
    int seen = 0, rare = 0, amounts = 0, k, in_custom[DW_NMODEOPTS] = { 0 };
    if (!once) { dw_cfg_defaults = dw_cfg; once = 1; }
    dw_cfg_fresh = !f;
    if (!f) { dw_config_save(path); return; }
    while (fgets(line, sizeof line, f)) {
        char *eq, *k, *v;
        int i, n;
        trim(line);
        if (!line[0] || line[0] == ';' || line[0] == '#') continue;
        if (line[0] == '[') { snprintf(sec, sizeof sec, "%.*s", (int)strcspn(line + 1, "]"), line + 1); continue; }
        if (!(eq = strchr(line, '='))) continue;
        *eq = 0; k = line; v = eq + 1;
        trim(k); trim(v);
        for (i = 0; k[i]; i++) k[i] = (char)tolower((unsigned char)k[i]);
        n = atoi(v);
        if (!strcmp(sec, "general")) {
            if (!strcmp(k, "show_launcher")) dw_cfg.show_launcher = n != 0;
            else if (!strcmp(k, "check_updates")) dw_cfg.check_updates = n != 0;
            else if (!strcmp(k, "mode")) dw_cfg.new_species = !strcmp(v, "expanded");
            else if (!strcmp(k, "language")) dw_cfg.language = !strcmp(v, "pt") ? 0 : !strcmp(v, "en") ? 1 : -1;
        } else if (!strcmp(sec, "mods")) {
            if (!strcmp(k, "expanded_evolutions")) dw_cfg.mod_expanded = n != 0;
            else if (!strcmp(k, "bonus_try_super_help")) dw_cfg.mod_bonus_super = n != 0;
            else if (!strcmp(k, "run_r1")) dw_cfg.mod_run = n != 0;
            else if (!strcmp(k, "battle_speed_r2")) dw_cfg.mod_battle_speed = n != 0;
            else if (!strcmp(k, "digimon_3d")) dw_cfg.mod_sprite_npcs = n != 0;
            else if (!strcmp(k, "rare_encounters")) { dw_cfg.mod_rare = n != 0; rare = 1; }
            else if (!strcmp(k, "buy_amounts")) { dw_cfg.mod_amounts = n != 0; amounts = 1; }
            else if (!strcmp(k, "test_panel")) dw_cfg.mod_test_panel = n != 0;
        } else if (!strcmp(sec, "custom")) {
            for (i = 0; i < DW_NMODEOPTS; i++) if (!strcmp(k, mode_opts[i].name)) {
                dw_cfg.custom[i] = !strcmp(k, "resolution") ? (n < 1 ? 1 : n > 4 ? 4 : n) : n != 0;
                in_custom[i] = 1;
                dw_cfg.has_custom = 1;
            }
        } else if (!strcmp(sec, "window")) {
            seen = 1;
            if (!strcmp(k, "scale") && n >= 1 && n <= 10) dw_cfg.window_scale = n;
            else if (!strcmp(k, "fullscreen")) dw_cfg.fullscreen = n != 0;
            else if (!strcmp(k, "smooth")) dw_cfg.smooth_filter = n != 0;
            else if (!strcmp(k, "resolution") && n >= 1 && n <= 4) dw_cfg.resolution = n;
            else if (!strcmp(k, "smooth_60fps")) dw_cfg.smooth_60 = n != 0;
            else if (!strcmp(k, "software_render")) dw_cfg.software_render = n != 0;
            else if (!strcmp(k, "widescreen")) dw_cfg.widescreen = n != 0;
        } else if (!strcmp(sec, "sound")) {
            if (!strcmp(k, "sound")) dw_cfg.sound = n != 0;
            else if (!strcmp(k, "volume")) dw_cfg.volume = n < 0 ? 0 : (n > 100 ? 100 : n);
            else if (!strcmp(k, "video_volume")) dw_cfg.video_volume = n < 0 ? 0 : (n > 100 ? 100 : n);
        } else if (!strcmp(sec, "discs")) {
            static const char *const names[4] = { "digimon_world", "rumble_arena", "digital_card_battle", "digimon_world_2" };
            for (i = 0; i < 4; i++) if (!strcmp(k, names[i])) snprintf(dw_cfg.disc_path[i], sizeof dw_cfg.disc_path[i], "%s", v);
        } else if (!strcmp(sec, "videos")) {
            if (!strcmp(k, "show")) dw_cfg.videos = n != 0;
        } else if (!strcmp(sec, "keyboard") || !strcmp(sec, "controller")) {
            for (i = 0; i < DW_NBUTTONS; i++)
                if (!strcmp(k, dw_cfg_button_names[i])) {
                    char *dst = !strcmp(sec, "keyboard") ? dw_cfg.keys[i] : dw_cfg.pad[i];
                    snprintf(dst, sizeof dw_cfg.keys[i], "%s", v);
                }
        }
    }
    fclose(f);
    /* settings saved before these options: on, except in the Original mode, which must stay the Original mode */
    if (!rare) dw_cfg.mod_rare = 0;
    if (!amounts) dw_cfg.mod_amounts = 0;
    if (dw_mode_current() != DW_MODE_ORIGINAL) {
        if (!rare) dw_cfg.mod_rare = 1;
        if (!amounts) dw_cfg.mod_amounts = 1;
    }
    if (dw_cfg.has_custom)
        for (k = 0; k < DW_NMODEOPTS; k++)
            if (!in_custom[k] && (&OPT(k) == &dw_cfg.mod_rare || &OPT(k) == &dw_cfg.mod_amounts)) dw_cfg.custom[k] = 1;
    dw_cfg_fresh = !seen;   /* the installer writes only the language */
    dw_mode_keep_custom();
}
