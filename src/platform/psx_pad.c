#include "test_panel.h"
#include <stdio.h>
/* libetc: PadInit/PadRead with keyboard and gamepad (SDL3). Without SDL: no buttons. */
#include <stdint.h>
#include "psx_platform.h"
#ifdef DW_HAVE_SDL3
#include <SDL3/SDL.h>
#endif

/* PadRead bits (libetc.h) */
enum { P_L2 = 1 << 0, P_R2 = 1 << 1, P_L1 = 1 << 2, P_R1 = 1 << 3, P_TRI = 1 << 4, P_CIR = 1 << 5,
       P_CRO = 1 << 6, P_SQU = 1 << 7, P_SEL = 1 << 8, P_STA = 1 << 11, P_UP = 1 << 12,
       P_RIGHT = 1 << 13, P_DOWN = 1 << 14, P_LEFT = 1 << 15 };

uint32_t dw_pad_script;   /* automatic input (tests): ORed into the state */

#ifdef DW_HAVE_SDL3
#include <string.h>
#include "config.h"
static SDL_Gamepad *pad;
void dw_present_toggle_panel(void);   /* present.c */
/* mapping from DigimonWorld.ini, in dw_cfg_button_names order */
static const uint32_t bit_of[DW_NBUTTONS] = { P_UP, P_DOWN, P_LEFT, P_RIGHT, P_CRO, P_CIR, P_SQU, P_TRI,
                                              P_L1, P_R1, P_L2, P_R2, P_STA, P_SEL };
#define MAXK 4
static SDL_Scancode keys[DW_NBUTTONS][MAXK];
static int padb[DW_NBUTTONS][MAXK];   /* >= 0: botao; -1 - eixo: gatilho; -100: nada */
static int mapped;

static int pad_name(const char *n)
{
    static const struct { const char *n; int v; } t[] = {
        {"south", SDL_GAMEPAD_BUTTON_SOUTH}, {"east", SDL_GAMEPAD_BUTTON_EAST}, {"west", SDL_GAMEPAD_BUTTON_WEST},
        {"north", SDL_GAMEPAD_BUTTON_NORTH}, {"lb", SDL_GAMEPAD_BUTTON_LEFT_SHOULDER}, {"rb", SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER},
        {"l3", SDL_GAMEPAD_BUTTON_LEFT_STICK}, {"r3", SDL_GAMEPAD_BUTTON_RIGHT_STICK}, {"start", SDL_GAMEPAD_BUTTON_START},
        {"select", SDL_GAMEPAD_BUTTON_BACK}, {"back", SDL_GAMEPAD_BUTTON_BACK}, {"dpup", SDL_GAMEPAD_BUTTON_DPAD_UP},
        {"dpdown", SDL_GAMEPAD_BUTTON_DPAD_DOWN}, {"dpleft", SDL_GAMEPAD_BUTTON_DPAD_LEFT}, {"dpright", SDL_GAMEPAD_BUTTON_DPAD_RIGHT},
        {"lt", -1 - SDL_GAMEPAD_AXIS_LEFT_TRIGGER}, {"rt", -1 - SDL_GAMEPAD_AXIS_RIGHT_TRIGGER} };
    size_t i;
    for (i = 0; i < sizeof t / sizeof t[0]; i++) if (!SDL_strcasecmp(n, t[i].n)) return t[i].v;
    return -100;
}

static void build_map(void)
{
    int i, j;
    mapped = 1;
    for (i = 0; i < DW_NBUTTONS; i++) {
        char tmp[96], *tok, *save = NULL;
        for (j = 0; j < MAXK; j++) { keys[i][j] = SDL_SCANCODE_UNKNOWN; padb[i][j] = -100; }
        snprintf(tmp, sizeof tmp, "%s", dw_cfg.keys[i]);
        for (j = 0, tok = SDL_strtok_r(tmp, ",", &save); tok && j < MAXK; tok = SDL_strtok_r(NULL, ",", &save)) {
            while (*tok == ' ') tok++;
            { size_t l = strlen(tok); while (l && tok[l - 1] == ' ') tok[--l] = 0; }
            keys[i][j] = SDL_GetScancodeFromName(tok);
            if (keys[i][j] == SDL_SCANCODE_UNKNOWN) fprintf(stderr, "[port] tecla desconhecida no DigimonWorld.ini: %s\n", tok);
            else j++;
        }
        snprintf(tmp, sizeof tmp, "%s", dw_cfg.pad[i]);
        for (j = 0, tok = SDL_strtok_r(tmp, ",", &save); tok && j < MAXK; tok = SDL_strtok_r(NULL, ",", &save)) {
            while (*tok == ' ') tok++;
            { size_t l = strlen(tok); while (l && tok[l - 1] == ' ') tok[--l] = 0; }
            padb[i][j] = pad_name(tok);
            if (padb[i][j] == -100) fprintf(stderr, "[port] botao desconhecido no DigimonWorld.ini: %s\n", tok);
            else j++;
        }
    }
}
void dw_pad_remap(void) { mapped = 0; }   /* the commands changed in the F1 panel */
#endif

uint32_t dw_pad_state(void)
{
    uint32_t b = dw_pad_script;
    static int let_go;         /* panel just closed: the button that closed it does not reach the game */
    if (dwc_open) { let_go = 1; return 0; }    /* panel open: the game receives no input */
#ifdef DW_HAVE_SDL3
    const bool *k;
    if (!SDL_WasInit(SDL_INIT_VIDEO)) return b;
    k = SDL_GetKeyboardState(NULL);
    if (!mapped) build_map();
    {
        int i, j;
        for (i = 0; i < DW_NBUTTONS; i++)
            for (j = 0; j < MAXK; j++)
                if (keys[i][j] != SDL_SCANCODE_UNKNOWN && k[keys[i][j]]) b |= bit_of[i];
    }
    if (pad && !SDL_GamepadConnected(pad)) {           /* desconectado */
        fprintf(stderr, "[port] controle desconectado\n");
        SDL_CloseGamepad(pad); pad = NULL;
    }
    if (!pad && SDL_WasInit(SDL_INIT_GAMEPAD)) {
        static int tick, warned;
        if (tick-- <= 0) {                                 /* scans ~once per second */
            int n = 0, nj = 0, i;
            SDL_JoystickID *ids = SDL_GetGamepads(&n);
            tick = 60;
            for (i = 0; ids && i < n && !pad; i++) pad = SDL_OpenGamepad(ids[i]);
            SDL_free(ids);
            if (pad) {
                fprintf(stderr, "[port] controle conectado: %s\n", SDL_GetGamepadName(pad));
                warned = 0;
            } else if (!warned) {
                SDL_JoystickID *js = SDL_GetJoysticks(&nj);
                for (i = 0; js && i < nj; i++)
                    fprintf(stderr, "[port] controller without a mapping (not recognized as a gamepad): %s\n",
                            SDL_GetJoystickNameForID(js[i]));
                SDL_free(js);
                warned = nj > 0;
            }
        }
    }
    if (pad) {
        static int was;
        uint32_t keyboard = b;
        int i, j, sel;
        b = 0;
        for (i = 0; i < DW_NBUTTONS; i++)
            for (j = 0; j < MAXK; j++) {
                int v = padb[i][j];
                if (v == -100) continue;
                if (v >= 0 ? SDL_GetGamepadButton(pad, (SDL_GamepadButton)v)
                           : SDL_GetGamepadAxis(pad, (SDL_GamepadAxis)(-1 - v)) > 16000) b |= bit_of[i];
            }
        {
            int x = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX), y = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
            if (x < -16000) b |= P_LEFT;
            if (x > 16000) b |= P_RIGHT;
            if (y < -16000) b |= P_UP;
            if (y > 16000) b |= P_DOWN;
        }
        sel = (b & P_SEL) != 0;   /* Select of the controller opens the settings (the keyboard has F1) */
        i = sel && !was; was = sel;
        b |= keyboard;
        if (i && !let_go && dwc_select_free()) { dw_present_toggle_panel(); let_go = 1; return 0; }
    }
#endif
    if (let_go) { if (b) return 0; let_go = 0; }
    return b;
}

/* the controls are read once per frame, so the game sees exactly what a recording saves */
static uint32_t pad_now;
uint32_t dw_pad_sample(void) { return pad_now = dw_pad_state(); }

void PadInit(int mode) { (void)mode; }
/* pad 1 in the low 16 bits; pad 2 (unsupported) in the high ones */
void dw_busy_poll(void);
unsigned long PadRead(int id) { (void)id; dw_busy_poll(); return pad_now; }
