#include <stdio.h>
/* libetc: PadInit/PadRead com teclado e gamepad (SDL3). Sem SDL: nenhum botao. */
#include <stdint.h>
#include "psx_platform.h"
#ifdef DW_HAVE_SDL3
#include <SDL3/SDL.h>
#endif

/* bits da PadRead (libetc.h) */
enum { P_L2 = 1 << 0, P_R2 = 1 << 1, P_L1 = 1 << 2, P_R1 = 1 << 3, P_TRI = 1 << 4, P_CIR = 1 << 5,
       P_CRO = 1 << 6, P_SQU = 1 << 7, P_SEL = 1 << 8, P_STA = 1 << 11, P_UP = 1 << 12,
       P_RIGHT = 1 << 13, P_DOWN = 1 << 14, P_LEFT = 1 << 15 };

uint32_t dw_pad_script;   /* entrada automatica (testes): ORed ao estado */

#ifdef DW_HAVE_SDL3
static SDL_Gamepad *pad;
#endif

uint32_t dw_pad_state(void)
{
    uint32_t b = dw_pad_script;
#ifdef DW_HAVE_SDL3
    const bool *k;
    if (!SDL_WasInit(SDL_INIT_VIDEO)) return b;
    k = SDL_GetKeyboardState(NULL);
    if (k[SDL_SCANCODE_UP]) b |= P_UP;
    if (k[SDL_SCANCODE_DOWN]) b |= P_DOWN;
    if (k[SDL_SCANCODE_LEFT]) b |= P_LEFT;
    if (k[SDL_SCANCODE_RIGHT]) b |= P_RIGHT;
    if (k[SDL_SCANCODE_Z] || k[SDL_SCANCODE_K]) b |= P_CRO;
    if (k[SDL_SCANCODE_X] || k[SDL_SCANCODE_L]) b |= P_CIR;
    if (k[SDL_SCANCODE_A] || k[SDL_SCANCODE_J]) b |= P_SQU;
    if (k[SDL_SCANCODE_S] || k[SDL_SCANCODE_I]) b |= P_TRI;
    if (k[SDL_SCANCODE_Q]) b |= P_L1;
    if (k[SDL_SCANCODE_W]) b |= P_R1;
    if (k[SDL_SCANCODE_E]) b |= P_L2;
    if (k[SDL_SCANCODE_R]) b |= P_R2;
    if (k[SDL_SCANCODE_RETURN]) b |= P_STA;
    if (k[SDL_SCANCODE_BACKSPACE] || k[SDL_SCANCODE_RSHIFT]) b |= P_SEL;
    if (pad && !SDL_GamepadConnected(pad)) {           /* desconectado */
        fprintf(stderr, "[port] controle desconectado\n");
        SDL_CloseGamepad(pad); pad = NULL;
    }
    if (!pad && SDL_WasInit(SDL_INIT_GAMEPAD)) {
        static int tick, avisou;
        if (tick-- <= 0) {                                 /* procura ~1x por segundo */
            int n = 0, nj = 0, i;
            SDL_JoystickID *ids = SDL_GetGamepads(&n);
            tick = 60;
            for (i = 0; ids && i < n && !pad; i++) pad = SDL_OpenGamepad(ids[i]);
            SDL_free(ids);
            if (pad) {
                fprintf(stderr, "[port] controle conectado: %s\n", SDL_GetGamepadName(pad));
                avisou = 0;
            } else if (!avisou) {
                SDL_JoystickID *js = SDL_GetJoysticks(&nj);
                for (i = 0; js && i < nj; i++)
                    fprintf(stderr, "[port] controle sem mapeamento (nao reconhecido como gamepad): %s\n",
                            SDL_GetJoystickNameForID(js[i]));
                SDL_free(js);
                avisou = nj > 0;
            }
        }
    }
    if (pad) {
        if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP)) b |= P_UP;
        if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN)) b |= P_DOWN;
        if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT)) b |= P_LEFT;
        if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) b |= P_RIGHT;
        if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH)) b |= P_CRO;
        if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_EAST)) b |= P_CIR;
        if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_WEST)) b |= P_SQU;
        if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_NORTH)) b |= P_TRI;
        if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER)) b |= P_L1;
        if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER)) b |= P_R1;
        if (SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 16000) b |= P_L2;
        if (SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 16000) b |= P_R2;
        if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_START)) b |= P_STA;
        if (SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_BACK)) b |= P_SEL;
        {
            int x = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX), y = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY);
            if (x < -16000) b |= P_LEFT;
            if (x > 16000) b |= P_RIGHT;
            if (y < -16000) b |= P_UP;
            if (y > 16000) b |= P_DOWN;
        }
    }
#endif
    return b;
}

void PadInit(int mode) { (void)mode; }
/* pad 1 nos 16 bits de baixo; pad 2 (nao suportado) nos de cima */
void dw_busy_poll(void);
unsigned long PadRead(int id) { (void)id; dw_busy_poll(); return dw_pad_state(); }
