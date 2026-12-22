#ifndef DW_CONFIG_H
#define DW_CONFIG_H
/* Configuracoes do usuario (DigimonWorld.ini). Ordem dos botoes: cima, baixo, esquerda,
   direita, x, circulo, quadrado, triangulo, l1, r1, l2, r2, start, select. */
#define DW_NBUTTONS 14

typedef struct {
    int configurador;
    int escala, tela_cheia, suavizar, proporcao, resolucao;
    int volume, volume_videos, som, videos;
    char teclas[DW_NBUTTONS][96];
    char controle[DW_NBUTTONS][96];
    int precisao;   /* geometria precisa (sem tremor) na resolucao interna maior */
    int suave;      /* 60 fps: quadros intermediarios interpolados */
    int widescreen; /* 1 = imagem 16:9 (mostra mais cenario dos lados) */
    int processador; /* 1 = desenha no processador em vez da placa de video */
    int mod_bonus_super; /* mod: Bonus Try com super ajuda (Vicen04) */
    int mod_run;         /* mod: segurar R1 no mapa corre (andar devagar vai para o R2) */
    int mod_battle_speed; /* mod: R2 na batalha alterna x1/x2 */
    int mod_sprite_npcs; /* mod: Digimon em figura 2D viram modelo 3D */
    int mod_trapacas;    /* mod: painel de testes (F1) */
    int idioma;          /* launcher language: -1 = auto (system), 0 = pt-BR, 1 = English */
} DwConfig;

extern DwConfig dw_cfg;
extern DwConfig dw_cfg_padrao;   /* valores de fabrica */
extern const char *const dw_cfg_button_names[DW_NBUTTONS];
void dw_config_load(const char *path);
void dw_config_save(const char *path);

#endif
