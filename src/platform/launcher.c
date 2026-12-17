/* Janela de configuracoes que abre antes do jogo (Windows): imagem, som, videos e
   teclas/botoes. "Jogar" grava o DigimonWorld.ini e segue para o jogo no mesmo processo.
   Arquivo separado (windows.h conflita com os tipos da Sony). */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <stdio.h>
#include <string.h>
#include <SDL3/SDL.h>
#include "config.h"
#include "version.h"

enum {
    ID_ESCALA = 100, ID_PROPORCAO, ID_TELACHEIA, ID_SUAVIZAR, ID_SOM, ID_VOL, ID_VOLV, ID_VIDEOS,
    ID_CONTROLES, ID_PASTA, ID_JOGAR, ID_SAIR, ID_SEMPRE, ID_VOLTXT, ID_VOLVTXT,
    ID_KEY0 = 200, ID_PAD0 = 300, ID_PADRAO = 400, ID_OK, ID_STATUS,
    TIMER_PAD = 1
};

static HFONT font;
static HWND hmain, hctl;
static int result, done, ctl_done;
static char folder[1024];
static const wchar_t *const nomes[DW_NBUTTONS] = {
    L"Direcional \x2191", L"Direcional \x2193", L"Direcional \x2190", L"Direcional \x2192",
    L"\x2715  (X)", L"\x25CB  (bolinha)", L"\x25A1  (quadrado)", L"\x25B3  (tri\x00E2ngulo)",
    L"L1", L"R1", L"L2", L"R2", L"Start", L"Select"
};

static void set_font(HWND w)
{
    HWND c;
    SendMessageW(w, WM_SETFONT, (WPARAM)font, TRUE);
    for (c = GetWindow(w, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) SendMessageW(c, WM_SETFONT, (WPARAM)font, TRUE);
}

static HWND mk(HWND parent, const wchar_t *cls, const wchar_t *txt, DWORD style, int x, int y, int w, int h, int id)
{
    return CreateWindowExW(0, cls, txt, WS_CHILD | WS_VISIBLE | style, x, y, w, h, parent, (HMENU)(INT_PTR)id, GetModuleHandleW(NULL), NULL);
}

/* ---------- nomes exibidos ---------- */
static void key_label(const char *cfgv, wchar_t *out, int n)
{
    static const struct { const char *a; const wchar_t *b; } tr[] = {
        {"Up", L"Seta \x2191"}, {"Down", L"Seta \x2193"}, {"Left", L"Seta \x2190"}, {"Right", L"Seta \x2192"},
        {"Return", L"Enter"}, {"Space", L"Espa\x00E7o"}, {"Left Shift", L"Shift esq."}, {"Right Shift", L"Shift dir."},
        {"Left Ctrl", L"Ctrl esq."}, {"Right Ctrl", L"Ctrl dir."}, {"Left Alt", L"Alt"}, {"Right Alt", L"AltGr"} };
    char tmp[96], *tok, *save = NULL;
    int first = 1;
    out[0] = 0;
    snprintf(tmp, sizeof tmp, "%s", cfgv);
    for (tok = strtok_s(tmp, ",", &save); tok; tok = strtok_s(NULL, ",", &save)) {
        wchar_t w[64];
        size_t i, l;
        while (*tok == ' ') tok++;
        l = strlen(tok); while (l && tok[l - 1] == ' ') tok[--l] = 0;
        MultiByteToWideChar(CP_UTF8, 0, tok, -1, w, 64);
        for (i = 0; i < sizeof tr / sizeof tr[0]; i++) if (!strcmp(tok, tr[i].a)) { wcsncpy(w, tr[i].b, 63); w[63] = 0; }
        if (!first) wcsncat(out, L"  ou  ", (size_t)n - wcslen(out) - 1);
        wcsncat(out, w, (size_t)n - wcslen(out) - 1);
        first = 0;
    }
    if (!out[0]) wcsncpy(out, L"(nenhuma)", (size_t)n);
}

static const struct { const char *cfg; const wchar_t *txt; int btn, axis; } padnames[] = {
    {"sul", L"Bot\x00E3o de baixo (A / \x2715)", SDL_GAMEPAD_BUTTON_SOUTH, -1},
    {"leste", L"Bot\x00E3o da direita (B / \x25CB)", SDL_GAMEPAD_BUTTON_EAST, -1},
    {"oeste", L"Bot\x00E3o da esquerda (X / \x25A1)", SDL_GAMEPAD_BUTTON_WEST, -1},
    {"norte", L"Bot\x00E3o de cima (Y / \x25B3)", SDL_GAMEPAD_BUTTON_NORTH, -1},
    {"lb", L"LB / L1", SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, -1}, {"rb", L"RB / R1", SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, -1},
    {"lt", L"LT / L2", -1, SDL_GAMEPAD_AXIS_LEFT_TRIGGER}, {"rt", L"RT / R2", -1, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER},
    {"l3", L"L3 (anal\x00F3gico esq.)", SDL_GAMEPAD_BUTTON_LEFT_STICK, -1}, {"r3", L"R3 (anal\x00F3gico dir.)", SDL_GAMEPAD_BUTTON_RIGHT_STICK, -1},
    {"start", L"Start", SDL_GAMEPAD_BUTTON_START, -1}, {"select", L"Select / Back", SDL_GAMEPAD_BUTTON_BACK, -1},
    {"dpup", L"Direcional \x2191", SDL_GAMEPAD_BUTTON_DPAD_UP, -1}, {"dpdown", L"Direcional \x2193", SDL_GAMEPAD_BUTTON_DPAD_DOWN, -1},
    {"dpleft", L"Direcional \x2190", SDL_GAMEPAD_BUTTON_DPAD_LEFT, -1}, {"dpright", L"Direcional \x2192", SDL_GAMEPAD_BUTTON_DPAD_RIGHT, -1},
};

static void pad_label(const char *cfgv, wchar_t *out, int n)
{
    char tmp[96], *tok, *save = NULL;
    int first = 1;
    size_t i;
    out[0] = 0;
    snprintf(tmp, sizeof tmp, "%s", cfgv);
    for (tok = strtok_s(tmp, ",", &save); tok; tok = strtok_s(NULL, ",", &save)) {
        const wchar_t *w = NULL;
        while (*tok == ' ') tok++;
        { size_t l = strlen(tok); while (l && tok[l - 1] == ' ') tok[--l] = 0; }
        for (i = 0; i < sizeof padnames / sizeof padnames[0]; i++) if (!_stricmp(tok, padnames[i].cfg)) w = padnames[i].txt;
        if (!w) continue;
        if (!first) wcsncat(out, L"  ou  ", (size_t)n - wcslen(out) - 1);
        wcsncat(out, w, (size_t)n - wcslen(out) - 1);
        first = 0;
    }
    if (!out[0]) wcsncpy(out, L"(nenhum)", (size_t)n);
}

/* scancode do teclado (conjunto 1 do PC, como o Windows entrega em lParam) -> SDL */
static SDL_Scancode sc_from_lparam(LPARAM lp)
{
    int sc = (int)((lp >> 16) & 0xFF), ext = (int)((lp >> 24) & 1);
    static const SDL_Scancode base[0x59] = {
        0, SDL_SCANCODE_ESCAPE, SDL_SCANCODE_1, SDL_SCANCODE_2, SDL_SCANCODE_3, SDL_SCANCODE_4, SDL_SCANCODE_5,
        SDL_SCANCODE_6, SDL_SCANCODE_7, SDL_SCANCODE_8, SDL_SCANCODE_9, SDL_SCANCODE_0, SDL_SCANCODE_MINUS,
        SDL_SCANCODE_EQUALS, SDL_SCANCODE_BACKSPACE, SDL_SCANCODE_TAB, SDL_SCANCODE_Q, SDL_SCANCODE_W, SDL_SCANCODE_E,
        SDL_SCANCODE_R, SDL_SCANCODE_T, SDL_SCANCODE_Y, SDL_SCANCODE_U, SDL_SCANCODE_I, SDL_SCANCODE_O, SDL_SCANCODE_P,
        SDL_SCANCODE_LEFTBRACKET, SDL_SCANCODE_RIGHTBRACKET, SDL_SCANCODE_RETURN, SDL_SCANCODE_LCTRL, SDL_SCANCODE_A,
        SDL_SCANCODE_S, SDL_SCANCODE_D, SDL_SCANCODE_F, SDL_SCANCODE_G, SDL_SCANCODE_H, SDL_SCANCODE_J, SDL_SCANCODE_K,
        SDL_SCANCODE_L, SDL_SCANCODE_SEMICOLON, SDL_SCANCODE_APOSTROPHE, SDL_SCANCODE_GRAVE, SDL_SCANCODE_LSHIFT,
        SDL_SCANCODE_BACKSLASH, SDL_SCANCODE_Z, SDL_SCANCODE_X, SDL_SCANCODE_C, SDL_SCANCODE_V, SDL_SCANCODE_B,
        SDL_SCANCODE_N, SDL_SCANCODE_M, SDL_SCANCODE_COMMA, SDL_SCANCODE_PERIOD, SDL_SCANCODE_SLASH, SDL_SCANCODE_RSHIFT,
        SDL_SCANCODE_KP_MULTIPLY, SDL_SCANCODE_LALT, SDL_SCANCODE_SPACE, SDL_SCANCODE_CAPSLOCK, SDL_SCANCODE_F1,
        SDL_SCANCODE_F2, SDL_SCANCODE_F3, SDL_SCANCODE_F4, SDL_SCANCODE_F5, SDL_SCANCODE_F6, SDL_SCANCODE_F7,
        SDL_SCANCODE_F8, SDL_SCANCODE_F9, SDL_SCANCODE_F10, SDL_SCANCODE_NUMLOCKCLEAR, SDL_SCANCODE_SCROLLLOCK,
        SDL_SCANCODE_KP_7, SDL_SCANCODE_KP_8, SDL_SCANCODE_KP_9, SDL_SCANCODE_KP_MINUS, SDL_SCANCODE_KP_4,
        SDL_SCANCODE_KP_5, SDL_SCANCODE_KP_6, SDL_SCANCODE_KP_PLUS, SDL_SCANCODE_KP_1, SDL_SCANCODE_KP_2,
        SDL_SCANCODE_KP_3, SDL_SCANCODE_KP_0, SDL_SCANCODE_KP_PERIOD, 0, 0, SDL_SCANCODE_NONUSBACKSLASH,
        SDL_SCANCODE_F11, SDL_SCANCODE_F12 };
    if (ext) {
        switch (sc) {
        case 0x1C: return SDL_SCANCODE_KP_ENTER;   case 0x1D: return SDL_SCANCODE_RCTRL;
        case 0x35: return SDL_SCANCODE_KP_DIVIDE;  case 0x38: return SDL_SCANCODE_RALT;
        case 0x47: return SDL_SCANCODE_HOME;       case 0x48: return SDL_SCANCODE_UP;
        case 0x49: return SDL_SCANCODE_PAGEUP;     case 0x4B: return SDL_SCANCODE_LEFT;
        case 0x4D: return SDL_SCANCODE_RIGHT;      case 0x4F: return SDL_SCANCODE_END;
        case 0x50: return SDL_SCANCODE_DOWN;       case 0x51: return SDL_SCANCODE_PAGEDOWN;
        case 0x52: return SDL_SCANCODE_INSERT;     case 0x53: return SDL_SCANCODE_DELETE;
        default: return SDL_SCANCODE_UNKNOWN;
        }
    }
    if (sc == 0x73) return SDL_SCANCODE_INTERNATIONAL1;   /* tecla /? do ABNT2 */
    if (sc == 0x7E) return SDL_SCANCODE_KP_COMMA;         /* ponto do teclado numerico ABNT2 */
    return sc < 0x59 ? base[sc] : SDL_SCANCODE_UNKNOWN;
}

/* ---------- janela "Teclado e controle" ---------- */
static int cap_row = -1, cap_pad;
static SDL_Gamepad *gp;
static int gp_prev[SDL_GAMEPAD_BUTTON_COUNT + 2];

static void refresh_rows(void)
{
    int i;
    wchar_t w[200];
    for (i = 0; i < DW_NBUTTONS; i++) {
        key_label(dw_cfg.teclas[i], w, 200); SetDlgItemTextW(hctl, ID_KEY0 + i, w);
        pad_label(dw_cfg.controle[i], w, 200); SetDlgItemTextW(hctl, ID_PAD0 + i, w);
    }
}

static void status(const wchar_t *s) { SetDlgItemTextW(hctl, ID_STATUS, s); }

static void gp_snapshot(void)
{
    int b;
    SDL_UpdateGamepads();
    if (gp && !SDL_GamepadConnected(gp)) { SDL_CloseGamepad(gp); gp = NULL; }
    if (!gp) {
        int n = 0;
        SDL_JoystickID *ids = SDL_GetGamepads(&n);
        if (ids && n > 0) gp = SDL_OpenGamepad(ids[0]);
        SDL_free(ids);
        SDL_UpdateGamepads();
    }
    for (b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; b++) gp_prev[b] = gp ? SDL_GetGamepadButton(gp, (SDL_GamepadButton)b) : 0;
    gp_prev[SDL_GAMEPAD_BUTTON_COUNT] = gp ? SDL_GetGamepadAxis(gp, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 16000 : 0;
    gp_prev[SDL_GAMEPAD_BUTTON_COUNT + 1] = gp ? SDL_GetGamepadAxis(gp, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 16000 : 0;
}

static void start_capture(int row, int pad)
{
    wchar_t s[200];
    cap_row = row; cap_pad = pad;
    if (pad) {
        gp_snapshot();
        swprintf(s, 200, gp ? L"Aperte no controle o bot\x00E3o para \"%ls\"   (Esc cancela)"
                            : L"Nenhum controle encontrado. Conecte um e aperte o bot\x00E3o para \"%ls\" (Esc cancela)", nomes[row]);
        SetTimer(hctl, TIMER_PAD, 30, NULL);
    } else swprintf(s, 200, L"Aperte a tecla para \"%ls\"   (Esc cancela)", nomes[row]);
    status(s);
    SetFocus(hctl);
}

static void end_capture(const wchar_t *msg)
{
    KillTimer(hctl, TIMER_PAD);
    cap_row = -1;
    status(msg ? msg : L"Clique num campo e aperte a tecla ou o bot\x00E3o do controle.");
    refresh_rows();
}

static LRESULT CALLBACK ctl_proc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id >= ID_KEY0 && id < ID_KEY0 + DW_NBUTTONS) start_capture(id - ID_KEY0, 0);
        else if (id >= ID_PAD0 && id < ID_PAD0 + DW_NBUTTONS) start_capture(id - ID_PAD0, 1);
        else if (id == ID_PADRAO) {
            int i;
            for (i = 0; i < DW_NBUTTONS; i++) { strcpy(dw_cfg.teclas[i], dw_cfg_padrao.teclas[i]); strcpy(dw_cfg.controle[i], dw_cfg_padrao.controle[i]); }
            end_capture(L"Teclas e bot\x00F5es voltaram ao padr\x00E3o.");
        } else if (id == ID_OK) ctl_done = 1;
        return 0; }
    case WM_KEYDOWN: case WM_SYSKEYDOWN:
        if (cap_row >= 0) {
            SDL_Scancode sc;
            if (wp == VK_ESCAPE) { end_capture(NULL); return 0; }
            if (cap_pad) return 0;
            sc = sc_from_lparam(lp);
            if (sc == SDL_SCANCODE_UNKNOWN || !SDL_GetScancodeName(sc)[0]) { status(L"Essa tecla n\x00E3o pode ser usada; escolha outra."); return 0; }
            snprintf(dw_cfg.teclas[cap_row], sizeof dw_cfg.teclas[0], "%s", SDL_GetScancodeName(sc));
            end_capture(NULL);
            return 0;
        }
        break;
    case WM_TIMER:
        if (wp == TIMER_PAD && cap_row >= 0 && cap_pad) {
            size_t i;
            int now[SDL_GAMEPAD_BUTTON_COUNT + 2], b;
            SDL_UpdateGamepads();
            if (!gp) { gp_snapshot(); if (gp) start_capture(cap_row, 1); return 0; }
            for (b = 0; b < SDL_GAMEPAD_BUTTON_COUNT; b++) now[b] = SDL_GetGamepadButton(gp, (SDL_GamepadButton)b);
            now[SDL_GAMEPAD_BUTTON_COUNT] = SDL_GetGamepadAxis(gp, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 16000;
            now[SDL_GAMEPAD_BUTTON_COUNT + 1] = SDL_GetGamepadAxis(gp, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 16000;
            for (i = 0; i < sizeof padnames / sizeof padnames[0]; i++) {
                int idx = padnames[i].btn >= 0 ? padnames[i].btn
                          : (padnames[i].axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? SDL_GAMEPAD_BUTTON_COUNT : SDL_GAMEPAD_BUTTON_COUNT + 1);
                if (now[idx] && !gp_prev[idx]) {
                    snprintf(dw_cfg.controle[cap_row], sizeof dw_cfg.controle[0], "%s", padnames[i].cfg);
                    end_capture(NULL);
                    return 0;
                }
            }
            memcpy(gp_prev, now, sizeof now);
        }
        return 0;
    case WM_CLOSE: ctl_done = 1; return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

static void open_controls(void)
{
    int i, y;
    RECT r = { 0, 0, 560, 540 };
    MSG msg;
    AdjustWindowRect(&r, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, FALSE);
    hctl = CreateWindowExW(WS_EX_DLGMODALFRAME, L"DWControles", L"Teclado e controle",
                           WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, CW_USEDEFAULT, CW_USEDEFAULT,
                           r.right - r.left, r.bottom - r.top, hmain, NULL, GetModuleHandleW(NULL), NULL);
    mk(hctl, L"STATIC", L"Comando", 0, 16, 12, 130, 18, -1);
    mk(hctl, L"STATIC", L"Teclado", 0, 160, 12, 180, 18, -1);
    mk(hctl, L"STATIC", L"Controle", 0, 350, 12, 190, 18, -1);
    for (i = 0; i < DW_NBUTTONS; i++) {
        y = 36 + i * 30;
        mk(hctl, L"STATIC", nomes[i], 0, 16, y + 5, 140, 18, -1);
        mk(hctl, L"BUTTON", L"", BS_PUSHBUTTON, 160, y, 180, 26, ID_KEY0 + i);
        mk(hctl, L"BUTTON", L"", BS_PUSHBUTTON, 350, y, 194, 26, ID_PAD0 + i);
    }
    mk(hctl, L"STATIC", L"", SS_LEFT, 16, 462, 528, 34, ID_STATUS);
    mk(hctl, L"BUTTON", L"Restaurar padr\x00E3o", BS_PUSHBUTTON, 16, 500, 150, 30, ID_PADRAO);
    mk(hctl, L"BUTTON", L"OK", BS_DEFPUSHBUTTON, 444, 500, 100, 30, ID_OK);
    set_font(hctl);
    refresh_rows();
    end_capture(NULL);
    EnableWindow(hmain, FALSE);
    ShowWindow(hctl, SW_SHOW);
    ctl_done = 0;
    while (!ctl_done && GetMessageW(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    KillTimer(hctl, TIMER_PAD);
    EnableWindow(hmain, TRUE);
    DestroyWindow(hctl);
    hctl = NULL;
    SetForegroundWindow(hmain);
}

/* ---------- janela principal ---------- */
static void vol_text(int id, int v) { wchar_t s[16]; swprintf(s, 16, L"%d%%", v); SetDlgItemTextW(hmain, id, s); }

static void read_main(void)
{
    dw_cfg.escala = (int)SendDlgItemMessageW(hmain, ID_ESCALA, CB_GETCURSEL, 0, 0) + 1;
    dw_cfg.proporcao = (int)SendDlgItemMessageW(hmain, ID_PROPORCAO, CB_GETCURSEL, 0, 0);
    dw_cfg.tela_cheia = IsDlgButtonChecked(hmain, ID_TELACHEIA) == BST_CHECKED;
    dw_cfg.suavizar = IsDlgButtonChecked(hmain, ID_SUAVIZAR) == BST_CHECKED;
    dw_cfg.som = IsDlgButtonChecked(hmain, ID_SOM) == BST_CHECKED;
    dw_cfg.videos = IsDlgButtonChecked(hmain, ID_VIDEOS) == BST_CHECKED;
    dw_cfg.configurador = IsDlgButtonChecked(hmain, ID_SEMPRE) == BST_CHECKED;
    dw_cfg.volume = (int)SendDlgItemMessageW(hmain, ID_VOL, TBM_GETPOS, 0, 0);
    dw_cfg.volume_videos = (int)SendDlgItemMessageW(hmain, ID_VOLV, TBM_GETPOS, 0, 0);
}

static LRESULT CALLBACK main_proc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case ID_JOGAR: case IDOK: result = 1; done = 1; break;
        case IDCANCEL: result = 0; done = 1; break;
        case ID_SAIR: result = 0; done = 1; break;
        case ID_CONTROLES: open_controls(); break;
        case ID_PASTA: {
            wchar_t wf[1024];
            MultiByteToWideChar(CP_ACP, 0, folder, -1, wf, 1024);
            ShellExecuteW(w, L"open", wf, NULL, NULL, SW_SHOWNORMAL);
            break; }
        }
        return 0;
    case WM_HSCROLL:
        vol_text(ID_VOLTXT, (int)SendDlgItemMessageW(w, ID_VOL, TBM_GETPOS, 0, 0));
        vol_text(ID_VOLVTXT, (int)SendDlgItemMessageW(w, ID_VOLV, TBM_GETPOS, 0, 0));
        return 0;
    case WM_CLOSE: result = 0; done = 1; return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

/* devolve 1 para jogar, 0 para sair; grava o .ini ao jogar */
int dw_launcher_run(const char *ini_path)
{
    WNDCLASSW wc;
    INITCOMMONCONTROLSEX icc;
    RECT r = { 0, 0, 470, 470 };
    MSG msg;
    HDC dc;
    int i;
    const char *sl;
    icc.dwSize = sizeof icc; icc.dwICC = ICC_BAR_CLASSES | ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_InitSubSystem(SDL_INIT_GAMEPAD);
    snprintf(folder, sizeof folder, "%s", ini_path);
    sl = strrchr(folder, '\\');
    if (!sl) sl = strrchr(folder, '/');
    if (sl) folder[sl - folder] = 0; else snprintf(folder, sizeof folder, ".");

    dc = GetDC(NULL);
    font = CreateFontW(-MulDiv(9, GetDeviceCaps(dc, LOGPIXELSY), 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                       0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    ReleaseDC(NULL, dc);

    memset(&wc, 0, sizeof wc);
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.hIcon = LoadIconW(wc.hInstance, MAKEINTRESOURCEW(1));
    wc.lpfnWndProc = main_proc; wc.lpszClassName = L"DWConfig";
    RegisterClassW(&wc);
    wc.lpfnWndProc = ctl_proc; wc.lpszClassName = L"DWControles";
    RegisterClassW(&wc);

    AdjustWindowRect(&r, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);
    hmain = CreateWindowExW(0, L"DWConfig", L"Digimon World (port nativo) v" DW_VERSAO_W,
                            WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, CW_USEDEFAULT, CW_USEDEFAULT,
                            r.right - r.left, r.bottom - r.top, NULL, NULL, wc.hInstance, NULL);

    mk(hmain, L"BUTTON", L"Imagem", BS_GROUPBOX, 12, 8, 446, 150, -1);
    mk(hmain, L"STATIC", L"Tamanho da janela:", 0, 28, 36, 140, 20, -1);
    mk(hmain, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 180, 32, 200, 200, ID_ESCALA);
    mk(hmain, L"STATIC", L"Propor\x00E7\x00E3o:", 0, 28, 66, 140, 20, -1);
    mk(hmain, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, 180, 62, 260, 200, ID_PROPORCAO);
    mk(hmain, L"BUTTON", L"Come\x00E7\x0061r em tela cheia  (Alt+Enter alterna durante o jogo)", BS_AUTOCHECKBOX | WS_TABSTOP, 28, 96, 420, 22, ID_TELACHEIA);
    mk(hmain, L"BUTTON", L"Imagem suavizada  (desmarcado: pixels n\x00EDtidos)", BS_AUTOCHECKBOX | WS_TABSTOP, 28, 122, 420, 22, ID_SUAVIZAR);

    mk(hmain, L"BUTTON", L"Som e v\x00EDdeos", BS_GROUPBOX, 12, 166, 446, 150, -1);
    mk(hmain, L"BUTTON", L"Som ligado", BS_AUTOCHECKBOX | WS_TABSTOP, 28, 190, 200, 22, ID_SOM);
    mk(hmain, L"STATIC", L"Volume geral:", 0, 28, 222, 130, 20, -1);
    mk(hmain, TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, 160, 218, 230, 28, ID_VOL);
    mk(hmain, L"STATIC", L"", 0, 398, 222, 50, 20, ID_VOLTXT);
    mk(hmain, L"STATIC", L"Volume dos v\x00EDdeos:", 0, 28, 254, 130, 20, -1);
    mk(hmain, TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_NOTICKS | WS_TABSTOP, 160, 250, 230, 28, ID_VOLV);
    mk(hmain, L"STATIC", L"", 0, 398, 254, 50, 20, ID_VOLVTXT);
    mk(hmain, L"BUTTON", L"Mostrar os v\x00EDdeos (abertura e finais)", BS_AUTOCHECKBOX | WS_TABSTOP, 28, 284, 400, 22, ID_VIDEOS);

    mk(hmain, L"BUTTON", L"Teclado e controle...", BS_PUSHBUTTON | WS_TABSTOP, 12, 330, 200, 32, ID_CONTROLES);
    mk(hmain, L"BUTTON", L"Pasta do jogo (saves)", BS_PUSHBUTTON | WS_TABSTOP, 222, 330, 170, 32, ID_PASTA);
    mk(hmain, L"BUTTON", L"Mostrar esta janela ao abrir o jogo", BS_AUTOCHECKBOX | WS_TABSTOP, 12, 376, 440, 22, ID_SEMPRE);
    mk(hmain, L"BUTTON", L"Jogar", BS_DEFPUSHBUTTON | WS_TABSTOP, 250, 420, 100, 36, ID_JOGAR);
    mk(hmain, L"BUTTON", L"Sair", BS_PUSHBUTTON | WS_TABSTOP, 358, 420, 100, 36, ID_SAIR);
    set_font(hmain);

    for (i = 1; i <= 6; i++) {
        wchar_t s[64];
        swprintf(s, 64, L"%dx  (%d \x00D7 %d)", i, 320 * i, 240 * i);
        SendDlgItemMessageW(hmain, ID_ESCALA, CB_ADDSTRING, 0, (LPARAM)s);
    }
    SendDlgItemMessageW(hmain, ID_ESCALA, CB_SETCURSEL, (WPARAM)((dw_cfg.escala >= 1 && dw_cfg.escala <= 6 ? dw_cfg.escala : 3) - 1), 0);
    SendDlgItemMessageW(hmain, ID_PROPORCAO, CB_ADDSTRING, 0, (LPARAM)L"4:3  (como na TV)");
    SendDlgItemMessageW(hmain, ID_PROPORCAO, CB_ADDSTRING, 0, (LPARAM)L"Esticar  (ocupa a janela toda)");
    SendDlgItemMessageW(hmain, ID_PROPORCAO, CB_ADDSTRING, 0, (LPARAM)L"Inteiro  (sem distor\x00E7\x00E3o, pode sobrar borda)");
    SendDlgItemMessageW(hmain, ID_PROPORCAO, CB_SETCURSEL, (WPARAM)dw_cfg.proporcao, 0);
    CheckDlgButton(hmain, ID_TELACHEIA, dw_cfg.tela_cheia ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hmain, ID_SUAVIZAR, dw_cfg.suavizar ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hmain, ID_SOM, dw_cfg.som ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hmain, ID_VIDEOS, dw_cfg.videos ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hmain, ID_SEMPRE, dw_cfg.configurador ? BST_CHECKED : BST_UNCHECKED);
    SendDlgItemMessageW(hmain, ID_VOL, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
    SendDlgItemMessageW(hmain, ID_VOL, TBM_SETPOS, TRUE, dw_cfg.volume);
    SendDlgItemMessageW(hmain, ID_VOLV, TBM_SETRANGE, TRUE, MAKELPARAM(0, 100));
    SendDlgItemMessageW(hmain, ID_VOLV, TBM_SETPOS, TRUE, dw_cfg.volume_videos);
    vol_text(ID_VOLTXT, dw_cfg.volume);
    vol_text(ID_VOLVTXT, dw_cfg.volume_videos);

    ShowWindow(hmain, SW_SHOW);
    SetFocus(GetDlgItem(hmain, ID_JOGAR));
    done = 0; result = 0;
    while (!done && GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(hmain, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    if (result) { read_main(); dw_config_save(ini_path); }
    DestroyWindow(hmain);
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    if (gp) { SDL_CloseGamepad(gp); gp = NULL; }
    DeleteObject(font);
    return result;
}
/* Shift apertado ao abrir: mostra a janela mesmo se foi desativada */
int dw_launcher_shift(void) { return (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0; }
#else
int dw_launcher_run(const char *ini_path) { (void)ini_path; return 1; }
int dw_launcher_shift(void) { return 0; }
#endif
