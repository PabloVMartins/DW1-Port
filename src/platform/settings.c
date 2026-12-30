/* Settings groups of the F1 panel. They change dw_cfg; dw_settings_apply (game_main.c) puts it into effect. */
#include <stdio.h>
#include <string.h>
#include "config.h"
#include "settings.h"

extern int dw_ui_en;
extern int dw_cd_enable_movies, dw_cd_movies_possible;   /* psx_cd.c */
void dw_present_set_scale(int scale);                     /* present.c */
void dw_present_set_fullscreen(int on);
int dw_present_is_fullscreen(void);
void dw_pad_remap(void);                                  /* psx_pad.c */

#define T(pt, en) (dw_ui_en ? (en) : (pt))
int stg_capture, dw_settings_dirty;
static int cap_row;

enum { SG_IMAGE, SG_SOUND, SG_KEYS, SG_PAD, SG_EXTRAS, SG_N };
enum { I_RES, I_ASPECT, I_PIXELS, I_60, I_FULL, I_WINDOW, I_N };
enum { A_VOL, A_MVOL, A_MOVIES, A_N };
enum { E_EXPANDED, E_3D, E_BONUS, E_RUN, E_SPEED, E_RARE, E_AMOUNTS, E_TEST, E_N };

int stg_ngroups(void) { return SG_N; }
const char *stg_group_name(int g)
{
    static const char *const n[2][SG_N] = { { "Imagem", "Som e vídeos", "Teclado", "Controle", "Extras" },
                                            { "Picture", "Sound and movies", "Keyboard", "Controller", "Extras" } };
    return n[dw_ui_en ? 1 : 0][g];
}
int stg_nitems(int g)
{
    static const int n[SG_N] = { I_N, A_N, DW_NBUTTONS + 1, DW_NBUTTONS + 1, E_N };
    return n[g];
}

static int *toggle_of(int g, int i)
{
    if (g == SG_IMAGE) return i == I_ASPECT ? &dw_cfg.widescreen : i == I_PIXELS ? &dw_cfg.smooth_filter : i == I_60 ? &dw_cfg.smooth_60 : NULL;
    if (g == SG_SOUND) return i == A_MOVIES ? &dw_cfg.videos : NULL;
    if (g == SG_EXTRAS) {
        static int *const e[E_N] = { &dw_cfg.mod_expanded, &dw_cfg.mod_sprite_npcs, &dw_cfg.mod_bonus_super, &dw_cfg.mod_run, &dw_cfg.mod_battle_speed, &dw_cfg.mod_rare, &dw_cfg.mod_amounts, &dw_cfg.mod_test_panel };
        return e[i];
    }
    return NULL;
}

int stg_item(int g, int i, char *label, int ln, char *value, int vn)
{
    static const char *const btn[2][DW_NBUTTONS] = {
        { "Direcional ↑", "Direcional ↓", "Direcional ←", "Direcional →", "✕  (X)", "○  (Bolinha)", "□  (Quadrado)", "△  (Triângulo)", "L1", "R1", "L2", "R2", "START", "SELECT" },
        { "D-pad ↑", "D-pad ↓", "D-pad ←", "D-pad →", "✕  (Cross)", "○  (Circle)", "□  (Square)", "△  (Triangle)", "L1", "R1", "L2", "R2", "START", "SELECT" } };
    const char *l = "", *v = "";
    int *t = toggle_of(g, i);
    if (g == SG_KEYS || g == SG_PAD) {
        if (i == DW_NBUTTONS) { snprintf(label, (size_t)ln, "%s", T("Voltar ao padrão", "Restore the defaults")); snprintf(value, (size_t)vn, "%s", T("Restaurar", "Restore")); return 1; }
        snprintf(label, (size_t)ln, "%s", btn[dw_ui_en ? 1 : 0][i]);
        snprintf(value, (size_t)vn, "%s", g == SG_KEYS ? dw_cfg.keys[i] : dw_cfg.pad[i]);
        return g == SG_KEYS ? 3 : 4;
    }
    if (t) v = *t ? T("Ligado", "On") : T("Desligado", "Off");
    value[0] = 0;
    if (g == SG_IMAGE) {
        if (i == I_RES) { l = T("Resolução interna", "Internal resolution"); snprintf(value, (size_t)vn, "%dx", dw_cfg.resolution); v = NULL; }
        else if (i == I_ASPECT) { l = T("Proporção", "Aspect ratio"); v = dw_cfg.widescreen ? "16:9" : "4:3"; }
        else if (i == I_PIXELS) { l = "Pixels"; v = dw_cfg.smooth_filter ? T("Suavizados", "Smoothed") : T("Nítidos", "Sharp"); }
        else if (i == I_60) l = T("60 fps suave", "Smooth 60 fps");
        else if (i == I_FULL) { l = T("Tela cheia", "Fullscreen"); v = dw_present_is_fullscreen() ? T("Ligado", "On") : T("Desligado", "Off"); }
        else { l = T("Tamanho da janela", "Window size"); snprintf(value, (size_t)vn, "%dx", dw_cfg.window_scale); v = NULL; }
    } else if (g == SG_SOUND) {
        if (i == A_MOVIES) l = T("Mostrar vídeos", "Show movies");
        else { l = i == A_VOL ? T("Volume geral", "Master volume") : T("Volume dos vídeos", "Movie volume");
               snprintf(value, (size_t)vn, "%d%%", i == A_VOL ? dw_cfg.volume : dw_cfg.video_volume); v = NULL; }
    } else {
        static const char *const e[2][E_N] = {
            { "Evoluções expandidas", "Digimon 3D no cenário", "Bonus Try com super ajuda", "Correr no R1", "Velocidade da batalha no R2", "Encontros raros", "Escolher a quantidade", "Painel de testes" },
            { "Expanded evolutions", "3D Digimon in the scenery", "Bonus Try super help", "Run with R1", "Battle speed with R2", "Rare encounters", "Choose the amount", "Test panel" } };
        l = e[dw_ui_en ? 1 : 0][i];
    }
    snprintf(label, (size_t)ln, "%s", l);
    if (v) snprintf(value, (size_t)vn, "%s", v);
    return 0;
}

const char *stg_hint(int g, int i)
{
    if (stg_capture == 1) return T("Aperte a nova tecla (Esc desiste).", "Press the new key (Esc gives up).");
    if (stg_capture == 2) return T("Aperte o novo botão no controle (Esc no teclado desiste).", "Press the new controller button (Esc on the keyboard gives up).");
    if (g == SG_IMAGE) {
        if (i == I_RES) return T("Maior = mais nítido, sem tremor nos modelos 3D.", "Higher = sharper, with no jitter on 3D models.");
        if (i == I_ASPECT) return T("16:9 mostra mais cenário dos lados.", "16:9 shows more scenery on the sides.");
        if (i == I_60) return T("Quadros intermediários; a velocidade do jogo não muda.", "In-between frames; the game speed does not change.");
        if (i == I_FULL) return T("Alt+Enter também alterna.", "Alt+Enter also toggles it.");
        if (i == I_WINDOW) return T("Não vale em tela cheia.", "Not used in fullscreen.");
    } else if (g == SG_SOUND) {
        if (i == A_MOVIES) return T("Abertura e finais (o START pula).", "Opening and endings (START skips).");
        if (!dw_cfg.sound) return T("O som está desligado no menu inicial.", "Sound is turned off in the launcher.");
    } else if (g == SG_KEYS || g == SG_PAD) {
        if (i < DW_NBUTTONS) return T("Enter / A escolhe outro. Se já estiver em uso, os dois trocam de lugar.", "Enter / A picks another one. If it is already used, the two swap.");
    } else if (g == SG_EXTRAS) {
        if (i == E_EXPANDED) return T("Digimon que eram só inimigos viram parceiros, e existe o nível Mega.", "Digimon that were only enemies can be raised, and there is a Mega level.");
        if (i == E_3D) return T("Vale a partir do próximo mapa.", "Takes effect on the next map.");
        if (i == E_BONUS) return T("As roletas procuram o símbolo certo na volta toda (do Vicen04).", "Reels look for the right symbol all the way round (by Vicen04).");
        if (i == E_RUN) return T("Segurar R1 no mapa corre; andar devagar passa para o R2.", "Hold R1 in the field to run; slow walk moves to R2.");
        if (i == E_SPEED) return T("R2 na batalha alterna entre x1 e x2.", "R2 in battle switches between x1 and x2.");
        if (i == E_RARE) return T("Mamemon, MetalMamemon e Piximon: 10% de chance ao entrar no mapa deles, em vez de 3%.", "Mamemon, MetalMamemon and Piximon: 10% chance when entering their maps, instead of 3%.");
        if (i == E_AMOUNTS) return T("Quem vende ou troca um item por vez (Palmon, Mojyamon, clínica...) pergunta quantos.", "Those who sell or trade one item at a time (Palmon, Mojyamon, clinic...) ask how many.");
        return T("Abas de teste (stats, evolução, teleporte, itens). Só aparecem com uma partida aberta.", "Test groups (stats, evolution, teleport, items). They only show with a game in progress.");
    }
    return T("As mudanças valem na hora e ficam gravadas.", "Changes take effect at once and are saved.");
}

int stg_num_range(int g, int i, int *val, int *mn, int *mx)
{
    if (g != SG_SOUND || i == A_MOVIES) return 0;
    *val = i == A_VOL ? dw_cfg.volume : dw_cfg.video_volume; *mn = 0; *mx = 100;
    return 1;
}
static int clampi(int v, int a, int b) { return v < a ? a : v > b ? b : v; }
void stg_num_set(int g, int i, int v)
{
    if (g != SG_SOUND || i == A_MOVIES) return;
    *(i == A_VOL ? &dw_cfg.volume : &dw_cfg.video_volume) = clampi(v, 0, 100);
    dw_settings_dirty = 1;
}

void stg_adjust(int g, int i, int dir, int big)
{
    int *t = toggle_of(g, i);
    if (g == SG_KEYS || g == SG_PAD) {
        if (dir) return;
        if (i == DW_NBUTTONS) {
            if (g == SG_KEYS) memcpy(dw_cfg.keys, dw_cfg_defaults.keys, sizeof dw_cfg.keys);
            else memcpy(dw_cfg.pad, dw_cfg_defaults.pad, sizeof dw_cfg.pad);
            dw_pad_remap(); dw_settings_dirty = 1;
        } else { stg_capture = g == SG_KEYS ? 1 : 2; cap_row = i; }
        return;
    }
    if (!dir) return;
    if (t) {
        *t = !*t;
        if (t == &dw_cfg.videos) dw_cd_enable_movies = *t && dw_cd_movies_possible;
    } else if (g == SG_IMAGE && i == I_RES) dw_cfg.resolution = clampi(dw_cfg.resolution + dir, 1, 4);
    else if (g == SG_IMAGE && i == I_WINDOW) {
        dw_cfg.window_scale = clampi(dw_cfg.window_scale + dir, 1, 5);
        dw_present_set_scale(dw_cfg.window_scale);
    } else if (g == SG_IMAGE && i == I_FULL) { dw_cfg.fullscreen = !dw_present_is_fullscreen(); dw_present_set_fullscreen(dw_cfg.fullscreen); }
    else if (g == SG_SOUND) stg_num_set(g, i, (i == A_VOL ? dw_cfg.volume : dw_cfg.video_volume) + dir * (big ? 20 : 5));
    dw_settings_dirty = 1;
}

int stg_is_captured(int g, int i) { return stg_capture && i == cap_row && g == (stg_capture == 1 ? SG_KEYS : SG_PAD); }

static int same(const char *a, const char *b)
{
    for (; *a && *b; a++, b++) {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x = (char)(x + 32);
        if (y >= 'A' && y <= 'Z') y = (char)(y + 32);
        if (x != y) return 0;
    }
    return *a == *b;
}
/* takes name out of a list like "Z, K"; 1 = it was there */
static int take_out(char *list, const char *name)
{
    char tmp[96], out[96] = "", *t;
    int found = 0;
    snprintf(tmp, sizeof tmp, "%s", list);
    for (t = strtok(tmp, ","); t; t = strtok(NULL, ",")) {
        size_t l;
        while (*t == ' ') t++;
        for (l = strlen(t); l && t[l - 1] == ' ';) t[--l] = 0;
        if (same(t, name)) { found = 1; continue; }
        if (out[0]) strncat(out, ", ", sizeof out - strlen(out) - 1);
        strncat(out, t, sizeof out - strlen(out) - 1);
    }
    if (found) snprintf(list, 96, "%s", out);
    return found;
}

void stg_captured(const char *name)
{
    char (*tab)[96] = stg_capture == 1 ? dw_cfg.keys : dw_cfg.pad, old[96];
    int k;
    if (!stg_capture) return;
    stg_capture = 0;
    if (!name || !name[0]) return;
    snprintf(old, sizeof old, "%s", tab[cap_row]);
    snprintf(tab[cap_row], 96, "%s", name);
    take_out(old, name);
    for (k = 0; k < DW_NBUTTONS; k++)   /* a command left with nothing gets what this one had */
        if (k != cap_row && take_out(tab[k], name) && !tab[k][0]) snprintf(tab[k], 96, "%s", old);
    dw_pad_remap();
    dw_settings_dirty = 1;
}
