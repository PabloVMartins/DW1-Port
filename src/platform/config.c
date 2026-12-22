/* Configuracoes do usuario: DigimonWorld.ini na pasta do executavel.
   Criado com os valores padrao na primeira vez. Opcoes da linha de comando tem prioridade. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "config.h"

DwConfig dw_cfg = {
    1,   /* configurador: janela de configuracoes antes do jogo */
    3,   /* escala */
    0,   /* tela_cheia */
    0,   /* suavizar */
    0,   /* proporcao: 0 = 4:3, 1 = esticar, 2 = inteiro */
    2,   /* resolucao interna (1 = original do PS1) */
    100, /* volume */
    100, /* volume_videos */
    1,   /* som */
    1,   /* videos */
    {    /* teclas (nomes do SDL) por botao do PS1 */
        "Up", "Down", "Left", "Right", "Z, K", "X, L", "A, J", "S, I",
        "Q", "W", "E", "R", "Return", "Backspace, Right Shift"
    },
    {    /* controle */
        "dpup", "dpdown", "dpleft", "dpright", "sul", "leste", "oeste", "norte",
        "lb", "rb", "lt", "rt", "start", "select"
    },
    1,   /* precisao */
    1,   /* suave (60 fps) */
    0,   /* widescreen */
    0,   /* processador */
    0,   /* mod_bonus_super */
    1,   /* mod_run */
    1,   /* mod_battle_speed */
    1,   /* mod_sprite_npcs */
    0,   /* mod_trapacas */
    -1   /* idioma: auto */
};

const char *const dw_cfg_button_names[DW_NBUTTONS] = {
    "cima", "baixo", "esquerda", "direita", "x", "circulo", "quadrado", "triangulo",
    "l1", "r1", "l2", "r2", "start", "select"
};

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
    fprintf(f,
        "; Configuracoes do Digimon World (port nativo).\n"
        "; Pode ser editado aqui ou na janela de configuracoes que abre antes do jogo.\n"
        "; Apague este arquivo para voltar aos valores padrao.\n\n"
        "[geral]\n"
        "; 0 = abre o jogo direto, sem a janela de configuracoes\n"
        "configurar_ao_abrir = %d\n"
        "; idioma do menu / launcher language: auto (do Windows / from the system), pt, en\n"
        "idioma = %s\n\n"
        "[janela]\n"
        "; tamanho inicial da janela (1 = 320x240, 2 = 640x480, 3 = 960x720...)\n"
        "escala = %d\n"
        "; 1 = comecar em tela cheia (Alt+Enter alterna durante o jogo)\n"
        "tela_cheia = %d\n"
        "; 0 = pixels nitidos, 1 = imagem suavizada\n"
        "suavizar = %d\n"
        "; resolucao interna: 1 = original do PS1 (320x240), 2, 3 ou 4 = mais nitida\n"
        "; (com 2 ou mais, os modelos 3D tambem deixam de tremer: geometria precisa)\n"
        "resolucao = %d\n"
        "; 1 = 60 quadros por segundo (quadros intermediarios; o jogo continua na mesma velocidade)\n"
        "suave = %d\n"
        "; 0 = 4:3 como no original, 1 = tela larga 16:9 (mostra mais cenario dos lados)\n"
        "widescreen = %d\n"
        "; 0 = desenha na placa de video (OpenGL), 1 = no processador\n"
        "processador = %d\n\n"
        "[mods]\n"
        "; Bonus Try com super ajuda (as roletas procuram o simbolo certo na volta toda)\n"
        "bonus_try_super_ajuda = %d\n"
        "; segurar R1 no mapa corre (o andar devagar vai para o R2)\n"
        "correr_r1 = %d\n"
        "; R2 na batalha alterna a velocidade entre x1 e x2\n"
        "velocidade_batalha_r2 = %d\n"
        "; Digimon desenhados como figura 2D no cenario viram o modelo 3D\n"
        "digimon_3d = %d\n"
        "; painel de testes sobre o jogo (F1): stats, evolucao, teleporte, itens\n"
        "painel_de_testes = %d\n\n"
        "[som]\n"
        "; 0 = sem som\n"
        "som = %d\n"
        "; volume geral e dos videos, de 0 a 100\n"
        "volume = %d\n"
        "volume_videos = %d\n\n"
        "[videos]\n"
        "; 0 = pula a abertura e os videos finais\n"
        "mostrar = %d\n\n"
        "[teclado]\n"
        "; nomes das teclas como no SDL (ex.: Up, Return, Space, Left Shift, Keypad 8);\n"
        "; mais de uma tecla por botao separadas por virgula\n",
        dw_cfg.configurador, dw_cfg.idioma == 0 ? "pt" : dw_cfg.idioma == 1 ? "en" : "auto", dw_cfg.escala, dw_cfg.tela_cheia, dw_cfg.suavizar,
        dw_cfg.resolucao, dw_cfg.suave, dw_cfg.widescreen, dw_cfg.processador, dw_cfg.mod_bonus_super, dw_cfg.mod_run, dw_cfg.mod_battle_speed, dw_cfg.mod_sprite_npcs, dw_cfg.mod_trapacas, dw_cfg.som, dw_cfg.volume, dw_cfg.volume_videos, dw_cfg.videos);
    for (i = 0; i < DW_NBUTTONS; i++) fprintf(f, "%s = %s\n", dw_cfg_button_names[i], dw_cfg.teclas[i]);
    fprintf(f, "\n[controle]\n"
               "; botoes do controle: sul, leste, oeste, norte (posicao, como no PlayStation),\n"
               "; lb, rb, lt, rt, l3, r3, start, select, dpup, dpdown, dpleft, dpright\n");
    for (i = 0; i < DW_NBUTTONS; i++) fprintf(f, "%s = %s\n", dw_cfg_button_names[i], dw_cfg.controle[i]);
    fclose(f);
}

DwConfig dw_cfg_padrao;

void dw_config_load(const char *path)
{
    FILE *f = fopen(path, "r");
    char line[512], sec[32] = "";
    static int once;
    if (!once) { dw_cfg_padrao = dw_cfg; once = 1; }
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
        if (!strcmp(sec, "geral")) {
            if (!strcmp(k, "configurar_ao_abrir")) dw_cfg.configurador = n != 0;
            else if (!strcmp(k, "idioma")) dw_cfg.idioma = !strcmp(v, "pt") ? 0 : !strcmp(v, "en") ? 1 : -1;
        } else if (!strcmp(sec, "mods")) {
            if (!strcmp(k, "bonus_try_super_ajuda")) dw_cfg.mod_bonus_super = n != 0;
            else if (!strcmp(k, "correr_r1")) dw_cfg.mod_run = n != 0;
            else if (!strcmp(k, "velocidade_batalha_r2")) dw_cfg.mod_battle_speed = n != 0;
            else if (!strcmp(k, "digimon_3d")) dw_cfg.mod_sprite_npcs = n != 0;
            else if (!strcmp(k, "painel_de_testes")) dw_cfg.mod_trapacas = n != 0;
        } else if (!strcmp(sec, "janela")) {
            if (!strcmp(k, "escala") && n >= 1 && n <= 10) dw_cfg.escala = n;
            else if (!strcmp(k, "tela_cheia")) dw_cfg.tela_cheia = n != 0;
            else if (!strcmp(k, "suavizar")) dw_cfg.suavizar = n != 0;
            else if (!strcmp(k, "resolucao") && n >= 1 && n <= 4) dw_cfg.resolucao = n;
            else if (!strcmp(k, "precisao")) ;   /* sempre ligada com resolucao 2x ou mais */
            else if (!strcmp(k, "suave")) dw_cfg.suave = n != 0;
            else if (!strcmp(k, "processador")) dw_cfg.processador = n != 0;
            else if (!strcmp(k, "widescreen")) dw_cfg.widescreen = n != 0;
            else if (!strcmp(k, "proporcao")) ;   /* agora so 4:3 ou 16:9 (chave widescreen) */
        } else if (!strcmp(sec, "som")) {
            if (!strcmp(k, "som")) dw_cfg.som = n != 0;
            else if (!strcmp(k, "volume")) dw_cfg.volume = n < 0 ? 0 : (n > 100 ? 100 : n);
            else if (!strcmp(k, "volume_videos")) dw_cfg.volume_videos = n < 0 ? 0 : (n > 100 ? 100 : n);
        } else if (!strcmp(sec, "videos")) {
            if (!strcmp(k, "mostrar")) dw_cfg.videos = n != 0;
        } else if (!strcmp(sec, "teclado") || !strcmp(sec, "controle")) {
            for (i = 0; i < DW_NBUTTONS; i++)
                if (!strcmp(k, dw_cfg_button_names[i])) {
                    char *dst = !strcmp(sec, "teclado") ? dw_cfg.teclas[i] : dw_cfg.controle[i];
                    snprintf(dst, sizeof dw_cfg.teclas[i], "%s", v);
                }
        }
    }
    fclose(f);
}
