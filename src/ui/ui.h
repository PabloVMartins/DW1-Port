#ifndef DW_UI_H
#define DW_UI_H
/* Menu inicial (configuracoes antes do jogo), desenhado em software num buffer de pixels.
   Independe do SDL: launcher_sdl.c cuida da janela e dos eventos; tools/ui_preview.c
   gera imagens das telas para conferencia. */
#include <stdint.h>

#define UI_W 1000      /* tamanho logico da janela */
#define UI_H 640

enum { UI_NONE, UI_PLAY, UI_QUIT, UI_OPEN_FOLDER, UI_OPEN_URL, UI_BACKUP_CARD, UI_OPEN_SHOTS, UI_PLAY_DEBUG,
       UI_ROM_BROWSE, UI_ROM_CHANGED, UI_INSTALL };
#define UI_MAXROM 4
enum { UI_PAGE_PLAY, UI_PAGE_IMAGE, UI_PAGE_SOUND, UI_PAGE_CONTROLS, UI_PAGE_SAVES, UI_PAGE_MODS, UI_PAGE_ABOUT, UI_NPAGES };

typedef struct {
    float mx, my;        /* mouse em coordenadas logicas */
    int mdown, mclick, mrelease;
    float wheel;
    int key_enter, key_esc, key_back;
    char text[1100];        /* texto digitado/colado neste quadro (UTF-8) */
    const char *key_name;   /* tecla apertada (nome SDL) durante a captura */
    const char *pad_name;   /* botao do controle (nome do .ini) durante a captura */
    int pad_start;          /* Start do controle (fora da captura) */
    double time;            /* segundos (animacoes) */
} UiInput;

typedef struct {
    int page;
    int capturing, cap_row, cap_pad;   /* captura de tecla/botao na tela Controles */
    int drag;                          /* slider sendo arrastado (id) */
    int action;
    char message[160];                 /* aviso na tela Saves etc. */
    /* informacoes mostradas (preenchidas pela janela) */
    int data_ok;
    /* ROMs needed by the game (filled by the window; one entry for each game the port uses) */
    int nrom;
    struct {
        const char *title;      /* e.g. "Digimon World (USA)" */
        const char *serial;     /* e.g. "SLUS-01032" */
        char path[1100];        /* typed / chosen path */
        int state;              /* 0 = empty, 1 = valid, 2 = cannot open, 3 = wrong game */
    } rom[UI_MAXROM];
    int rom_focus;              /* text field with the keyboard focus (-1 = none) */
    int rom_act;                /* row of the last browse / change action */
    int installing, inst_pct, inst_err;   /* install running / progress / error code (0 = none) */
    int card_exists, card_saves, card_blocks;
    char card_path[512];
    char pad_name[96];
    const char *version;
    const char *url;
} Ui;

void ui_init(Ui *ui);
/* desenha um quadro em fb (fw x fh pixels, escala = pixels por unidade logica) e trata a entrada */
void ui_frame(Ui *ui, uint32_t *fb, int fw, int fh, float scale, const UiInput *in);

/* Painel de trapacas (F1 no jogo): desenhado por cima da imagem do jogo */
#define CHEAT_W 900
#define CHEAT_H 540
typedef struct {
    float mx, my;        /* mouse em coordenadas do painel */
    int mclick;
    float wheel;
    int up, down, left, right, enter, tab, shift, back, esc;   /* teclas (inclui repeticao) */
    char text[32];       /* texto digitado neste quadro (UTF-8) */
} CheatIn;
int ui_cheat_frame(uint32_t *fb, const CheatIn *in);   /* devolve 1 = fechar o painel */   /* fb: CHEAT_W x CHEAT_H, 0xFFRRGGBB */

extern int dw_ui_en;   /* launcher language: 0 = pt-BR, 1 = English */

#endif
