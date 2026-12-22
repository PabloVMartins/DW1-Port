/* Gera imagens (PPM) das telas do menu inicial, para conferencia sem Windows.
   uso: ui_preview <prefixo> [escala] */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/ui/ui.h"
#include "../src/platform/config.h"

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
    snprintf(ui.card_path, sizeof ui.card_path, "C:\\Users\\Pablo\\AppData\\Local\\Programs\\Digimon World\\cartao1.mcd");
    snprintf(ui.pad_name, sizeof ui.pad_name, "8BitDo Pro 2");
    if (getenv("UI_NODATA")) {   /* first run: ask for the disc */
        const char *st = getenv("UI_NODATA");
        ui.data_ok = 0; ui.nrom = 1; ui.rom[0].title = "Digimon World"; ui.rom[0].serial = "SLUS-01032";
        ui.rom_focus = 0;
        if (st[0] == '1') { snprintf(ui.rom[0].path, sizeof ui.rom[0].path, "Z:\\Jogos\\Emuladores\\PS1\\Rom\\Digimon World 1.bin"); ui.rom[0].state = 1; }
        if (st[0] == '2') { snprintf(ui.rom[0].path, sizeof ui.rom[0].path, "Z:\\Jogos\\Outro Jogo.bin"); ui.rom[0].state = 3; }
        if (st[0] == '3') { snprintf(ui.rom[0].path, sizeof ui.rom[0].path, "Z:\\Jogos\\Emuladores\\PS1\\Rom\\Digimon World 1.bin"); ui.rom[0].state = 1; ui.installing = 1; ui.inst_pct = 43; }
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
    return 0;
}
