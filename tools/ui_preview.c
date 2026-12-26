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
    if (getenv("UI_NODATA")) {   /* first run: ask for the disc */
        const char *st = getenv("UI_NODATA");
        ui.data_ok = 0; ui.nrom = 1; ui.rom[0].title = "Digimon World"; ui.rom[0].serial = "SLUS-01032";
        ui.rom_focus = 0;
        if (st[0] == '1') { snprintf(ui.rom[0].path, sizeof ui.rom[0].path, "Z:\\Jogos\\Emuladores\\PS1\\Rom\\Digimon World 1.bin"); ui.rom[0].state = 1; }
        if (st[0] == '2') { snprintf(ui.rom[0].path, sizeof ui.rom[0].path, "Z:\\Jogos\\Outro Jogo.bin"); ui.rom[0].state = 3; }
        if (st[0] == '3') { snprintf(ui.rom[0].path, sizeof ui.rom[0].path, "Z:\\Jogos\\Emuladores\\PS1\\Rom\\Digimon World 1.bin"); ui.rom[0].state = 1; ui.installing = 1; ui.inst_pct = 43; }
    }
    if (getenv("UI_UPDATE")) {   /* UP_* state of the updates */
        ui.up_state = atoi(getenv("UI_UPDATE")); ui.up_pct = 43; ui.up_err = 1;
        snprintf(ui.up_version, sizeof ui.up_version, "0.9.58");
    }
    if (getenv("UI_EXPANDED")) {   /* expanded mode: 0 = ready, 1 = discs still missing, 2 = one of them wrong, 3 = installing, 4 = failed */
        int st = atoi(getenv("UI_EXPANDED"));
        dw_cfg.new_species = 1;
        if (st) {
            ui.need_species = 1; ui.nrom = 2; ui.rom_focus = 0;
            ui.rom[0].title = "Digimon Rumble Arena"; ui.rom[0].serial = "SLUS-01404";
            ui.rom[1].title = "Digimon Digital Card Battle"; ui.rom[1].serial = "SLUS-01328";
            if (st > 1) for (p = 0; p < 2; p++) { snprintf(ui.rom[p].path, sizeof ui.rom[p].path, "D:\\Jogos\\PS1\\%s (USA).bin", ui.rom[p].title); ui.rom[p].state = st == 2 && p ? 3 : 1; }
            if (st == 3) { ui.installing = 1; ui.inst_pct = 43; }
            if (st == 4) ui.inst_err = 5;
        }
    }
    for (p = 0; p < UI_NPAGES; p++) {
        memset(&in, 0, sizeof in);
        in.mx = -1; in.my = -1;
        ui.page = p;
        if (p == UI_PAGE_CONTROLS) { ui.capturing = 1; ui.cap_row = 4; ui.cap_pad = 1; }
        else ui.capturing = 0;
        if (p == UI_PAGE_PLAY) { in.mx = 900; in.my = 610; }    /* hover no Jogar */
        ui_frame(&ui, fb, w, h, sc, &in);
        snprintf(fn, sizeof fn, "%s_%d.ppm", argv[1], p);
        save(fn, fb, w, h);
    }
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
