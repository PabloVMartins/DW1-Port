/* Generates images (PPM) of the launcher screens, to check without Windows.
   usage: ui_preview <prefix> [scale] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/ui/ui.h"
#include "../src/platform/config.h"
#include "../src/platform/settings.h"

/* what the game provides to the F1 panel */
int dw_cd_enable_movies = 1, dw_cd_movies_possible = 1, dwc_en, dwc_open;
void dw_present_set_scale(int s) { (void)s; }
void dw_present_set_fullscreen(int on) { (void)on; }
int dw_present_is_fullscreen(void) { return dw_cfg.fullscreen; }
void dw_pad_remap(void) {}
int dwc_ngroups(void) { return 4; }
const char *dwc_group_name(int g) { static const char *const n[] = { "Digimon", "Evolução e técnicas", "Teleporte e tempo", "Itens e dinheiro" }; return n[g]; }
int dwc_nitems(int g) { (void)g; return 1; }
int dwc_item(int g, int i, char *l, int ln, char *v, int vn) { (void)g; (void)i; snprintf(l, (size_t)ln, "HP"); snprintf(v, (size_t)vn, "1000"); return 0; }
void dwc_adjust(int g, int i, int d, int b) { (void)g; (void)i; (void)d; (void)b; }
int dwc_choice_count(int g, int i) { (void)g; (void)i; return 0; }
void dwc_choice_name(int g, int i, int k, char *o, int n) { (void)g; (void)i; (void)k; (void)n; o[0] = 0; }
int dwc_choice_get(int g, int i) { (void)g; (void)i; return 0; }
void dwc_choice_set(int g, int i, int k) { (void)g; (void)i; (void)k; }
int dwc_num_range(int g, int i, int *v, int *a, int *b) { (void)g; (void)i; (void)v; (void)a; (void)b; return 0; }
void dwc_num_set(int g, int i, int v) { (void)g; (void)i; (void)v; }
const char *dwc_status(void) { return ""; }

static void save(const char *fn, const uint32_t *fb, int w, int h)
{
    FILE *f = fopen(fn, "wb");
    int i;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (i = 0; i < w * h; i++) { unsigned char c[3] = { (unsigned char)(fb[i] >> 16), (unsigned char)(fb[i] >> 8), (unsigned char)fb[i] }; fwrite(c, 1, 3, f); }
    fclose(f);
}

int main(int argc, char **argv)
{
    float sc = argc > 2 ? (float)atof(argv[2]) : 1.0f;
    int w = (int)(UI_W * sc), h = (int)(UI_H * sc), p;
    uint32_t *fb = malloc((size_t)w * h * 4);
    Ui ui;
    UiInput in;
    char fn[256];
    dw_config_load("/tmp/ui_preview.ini");
    ui_init(&ui);
    if (getenv("UI_EN")) dw_ui_en = 1;   /* preview the English launcher */
    ui.version = "0.2"; ui.url = "https://github.com/PabloVMartins/DW1-Port";
    ui.data_ok = 1; ui.card_exists = 1; ui.card_saves = 1; ui.card_blocks = 1;
    snprintf(ui.card_path, sizeof ui.card_path, "C:\\Users\\Pablo\\AppData\\Local\\Programs\\Digimon World\\card1.mcd");
    snprintf(ui.pad_name, sizeof ui.pad_name, "8BitDo Pro 2");
    ui.species_ok = 1; ui.nrom = 4;
    for (p = 0; p < 4; p++) {
        static const char *const disc[4][2] = { { "Digimon World", "SLUS-01032" }, { "Digimon Rumble Arena", "SLUS-01404" },
            { "Digimon Digital Card Battle", "SLUS-01328" }, { "Digimon World 2", "SLUS-01193" } };
        ui.rom[p].title = disc[p][0]; ui.rom[p].serial = disc[p][1];
    }
    if (getenv("UI_MODE")) dw_mode_set(atoi(getenv("UI_MODE")));   /* DW_MODE_* */
    if (getenv("UI_DISCS")) {   /* 0 = nothing installed, 1 = the game is, 2 = one disc wrong, 3 = installing, 4 = failed, 5 = still looking */
        int st = atoi(getenv("UI_DISCS"));
        ui.data_ok = st > 0; ui.species_ok = 0;
        if (st > 1) for (p = 0; p < 4; p++) {
            snprintf(ui.rom[p].path, sizeof ui.rom[p].path, "D:\\Jogos\\Emuladores\\PlayStation\\Imagens de disco\\%s (USA)\\%s (USA).bin", ui.rom[p].title, ui.rom[p].title);
            ui.rom[p].state = st == 2 && p == 2 ? 3 : 1;
        }
        if (st == 2) { ui.rom_focus = 1; ui.sel = 20; ui.caret = 40; }
        if (st == 3) { ui.installing = 1; ui.inst_pct = 43; }
        if (st == 4) ui.inst_err = 5;
        if (st == 5) { ui.checking = 1; for (p = 0; p < 4; p++) ui.rom[p].state = 4; }
    }
    if (getenv("UI_UPDATE")) {   /* UP_* state of the updates */
        ui.up_state = atoi(getenv("UI_UPDATE")); ui.up_pct = 43; ui.up_err = 1;
        snprintf(ui.up_version, sizeof ui.up_version, "0.9.58");
    }
    for (p = 0; p < UI_NPAGES + UI_NTABS; p++) {   /* the pages, then the tabs of Settings */
        memset(&in, 0, sizeof in);
        in.mx = -1; in.my = -1;
        ui.page = p < UI_NPAGES ? p : UI_PAGE_SETTINGS;
        ui.tab = p < UI_NPAGES ? 0 : p - UI_NPAGES;
        ui.capturing = p == UI_NPAGES + UI_TAB_CONTROLS;
        ui.cap_row = 4; ui.cap_pad = 1;
        if (p == UI_PAGE_HOME) { in.mx = 900; in.my = 610; }    /* hover no Jogar */
        if (p == UI_PAGE_FILES && getenv("UI_DISCS") && atoi(getenv("UI_DISCS")) == 2) ui.rom_focus = 1;
        ui_frame(&ui, fb, w, h, sc, &in);
        snprintf(fn, sizeof fn, p < UI_NPAGES ? "%s_%d.ppm" : "%s_tab%d.ppm", argv[1], p < UI_NPAGES ? p : p - UI_NPAGES);
        save(fn, fb, w, h);
    }
    memset(&in, 0, sizeof in);
    in.mx = 800; in.my = 545;
    ui.page = UI_PAGE_HOME; ui.more = 1;   /* menu beside Play */
    ui_frame(&ui, fb, w, h, sc, &in);
    snprintf(fn, sizeof fn, "%s_more.ppm", argv[1]);
    save(fn, fb, w, h);
    for (p = 0; p < 6; p++) {   /* F1 panel: each settings group, then waiting for a key */
        CheatIn ci;
        memset(&ci, 0, sizeof ci);
        ci.mx = ci.my = -1;
        dw_cfg.mod_test_panel = p >= 4;
        if (p == 5) { ci.tab = ci.shift = 1; ui_cheat_frame(fb, &ci); ui_cheat_frame(fb, &ci); ci.tab = ci.shift = 0; ci.enter = 1; ui_cheat_frame(fb, &ci); ci.enter = 0; }
        else if (p) ci.tab = 1;
        ui_cheat_frame(fb, &ci);
        snprintf(fn, sizeof fn, "%s_panel%d.ppm", argv[1], p);
        save(fn, fb, CHEAT_W, CHEAT_H);
    }
    return 0;
}
