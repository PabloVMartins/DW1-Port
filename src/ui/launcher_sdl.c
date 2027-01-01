/* Launcher window (SDL3): shows what ui.c draws and translates mouse, keyboard and
   controller. "Play" writes DigimonWorld.ini, opens the game as a second process and minimizes
   the launcher; when the game closes, the launcher comes back to the screen. (If the second
   process cannot be opened, the game continues in this same one, as before.) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "ui.h"
#include "../platform/config.h"
#include "../platform/version.h"
#include "../platform/converter.h"
#include "../platform/updater.h"

#ifdef DW_HAVE_SDL3
#include <SDL3/SDL.h>
#ifdef _WIN32
#include <windows.h>
typedef HANDLE Child;
#else
#include <unistd.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
typedef pid_t Child;
#endif

/* opens the game as another process (same executable, no launcher); 0 on failure */
static int child_spawn(int debug, int en, Child *out)
{
#ifdef _WIN32
    char exe[1100], cmd[1300];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD n = GetModuleFileNameA(NULL, exe, sizeof exe);
    if (!n || n >= sizeof exe) return 0;
    snprintf(cmd, sizeof cmd, "\"%s\" --window --child --lang %s%s", exe, en ? "en" : "pt", debug ? " --record-debug" : "");
    memset(&si, 0, sizeof si); si.cb = sizeof si;
    if (!CreateProcessA(exe, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return 0;
    CloseHandle(pi.hThread);
    *out = pi.hProcess;
    return 1;
#else
    char exe[1100];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    pid_t pid;
    if (n <= 0) return 0;
    exe[n] = 0;
    pid = fork();
    if (pid < 0) return 0;
    if (pid == 0) {
        execl(exe, exe, "--window", "--child", "--lang", en ? "en" : "pt", debug ? "--record-debug" : (char *)NULL, (char *)NULL);
        _exit(127);
    }
    *out = pid;
    return 1;
#endif
}

static int child_running(Child *c)
{
#ifdef _WIN32
    if (WaitForSingleObject(*c, 0) == WAIT_TIMEOUT) return 1;
    CloseHandle(*c);
    return 0;
#else
    return waitpid(*c, NULL, WNOHANG) == 0;
#endif
}

#define REPO_URL "https://github.com/PabloVMartins/DW1-Port"

/* counts the Digimon World saves and the blocks used on the memory card */
static void card_info(Ui *ui)
{
    const char *path = dw_card_of_mode(dw_cfg.new_species);
    FILE *f = fopen(path, "rb");
    unsigned char d[2048];
    int b;
    snprintf(ui->card_path, sizeof ui->card_path, "%s", path);
    ui->card_exists = 0; ui->card_saves = 0; ui->card_blocks = 0;
    if (!f) return;
    if (fread(d, 1, sizeof d, f) == sizeof d && d[0] == 'M' && d[1] == 'C') {
        ui->card_exists = 1;
        for (b = 1; b < 16; b++) {
            const unsigned char *e = d + b * 128;
            if ((e[0] & 0xF0) == 0x50) ui->card_blocks++;
            if (e[0] == 0x51 && !memcmp(e + 10, "BASLUS-01032", 12)) ui->card_saves++;
        }
    }
    fclose(f);
}

static void backup_card(Ui *ui)
{
    char dst[1100];
    FILE *in, *out;
    unsigned char buf[4096];
    size_t n;
    time_t t = time(NULL);
    struct tm *tm = localtime(&t);
    const char *src = dw_card_of_mode(dw_cfg.new_species), *dot = strrchr(src, '.');
    snprintf(dst, sizeof dst, "%.*s_copia_%04d%02d%02d_%02d%02d%02d.mcd", (int)(dot ? dot - src : (long)strlen(src)), src,
             tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday, tm->tm_hour, tm->tm_min, tm->tm_sec);
    in = fopen(src, "rb");
    out = in ? fopen(dst, "wb") : NULL;
    if (!in || !out) { snprintf(ui->message, sizeof ui->message, "%s", dw_ui_en ? "Could not make the backup." : "Não consegui fazer a cópia."); if (in) fclose(in); return; }
    while ((n = fread(buf, 1, sizeof buf, in)) > 0) fwrite(buf, 1, n, out);
    fclose(in); fclose(out);
    {
        const char *b1 = strrchr(dst, '/'), *b2 = strrchr(dst, '\\\\');
        const char *base = b1 > b2 ? b1 : b2;
        snprintf(ui->message, sizeof ui->message, dw_ui_en ? "Backup saved: %s" : "Cópia feita: %s", base ? base + 1 : dst);
    }
}

static const char *pad_cfg_name(int button)
{
    switch (button) {
    case SDL_GAMEPAD_BUTTON_SOUTH: return "south";
    case SDL_GAMEPAD_BUTTON_EAST: return "east";
    case SDL_GAMEPAD_BUTTON_WEST: return "west";
    case SDL_GAMEPAD_BUTTON_NORTH: return "north";
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return "lb";
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return "rb";
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: return "l3";
    case SDL_GAMEPAD_BUTTON_RIGHT_STICK: return "r3";
    case SDL_GAMEPAD_BUTTON_START: return "start";
    case SDL_GAMEPAD_BUTTON_BACK: return "select";
    case SDL_GAMEPAD_BUTTON_DPAD_UP: return "dpup";
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: return "dpdown";
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: return "dpleft";
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: return "dpright";
    }
    return NULL;
}

int dw_install_image(const char *in, const char *dst);

/* what is being installed: the game (DigimonWorld.dat) or the Digimon of the expanded mode */
static struct { char image[DW_N_DISCS][1200], out[1200]; int is_species; volatile int done, rc; } job;
static int SDLCALL install_thread(void *arg)
{
    const char *im[DW_N_DISCS];
    int i;
    (void)arg;
    for (i = 0; i < DW_N_DISCS; i++) im[i] = job.image[i];
    job.rc = job.is_species ? dw_species_install(im, job.out) : dw_install_image(job.image[0], job.out);
    job.done = 1;
    return 0;
}

/* disc of each row of the Files page: the game, then the ones that the new Digimon need */
static int rom_disc[UI_MAXROM];

static char browse_path[1100];
static int browse_rom;   /* row that asked for the file */
static volatile int browse_ready;
static void SDLCALL browse_cb(void *ud, const char *const *files, int filter)
{
    (void)ud; (void)filter;
    if (files && files[0]) { snprintf(browse_path, sizeof browse_path, "%s", files[0]); browse_ready = 1; }
}

/* removes quotes, line breaks and edge spaces (paths pasted from Explorer come with quotes) */
static void clean_path(char *s)
{
    size_t i, j = 0, n = strlen(s);
    for (i = 0; i < n; i++) if (s[i] != '"' && s[i] != '\r' && s[i] != '\n') s[j++] = s[i];
    s[j] = 0;
    while (j && s[j - 1] == ' ') s[--j] = 0;
    for (i = 0; s[i] == ' '; i++) {}
    if (i) memmove(s, s + i, strlen(s + i) + 1);
}

static int rom_state(int disc, const char *path)
{
    int r = dw_disc_check(disc, path);
    return r == 0 ? 1 : (r == 3 ? 3 : 2);
}

/* the path of a row, cleaned and kept in the settings */
static const char *rom_path(Ui *ui, int i)
{
    char p[1100], *cfg = dw_cfg.disc_path[rom_disc[i]];
    snprintf(p, sizeof p, "%s", ui->rom[i].path);
    clean_path(p);
    snprintf(cfg, sizeof dw_cfg.disc_path[0], "%s", p);
    return cfg;
}

static void rom_validate(Ui *ui, int i)
{
    const char *p = rom_path(ui, i);
    ui->rom[i].state = p[0] ? rom_state(rom_disc[i], p) : 0;
}

/* what the launcher finds out by reading the disk, in a thread: on a slow disk it takes seconds,
   and the window would stay black. Only this thread writes the results; it may outlive the window. */
static struct {
    char species[1100], path[UI_MAXROM][1100];
    int disc[UI_MAXROM], n;
    SDL_AtomicInt ready, state[UI_MAXROM];   /* ready: -1 = looking; state: 4 = looking */
} look;

static int SDLCALL look_thread(void *arg)
{
    int i;
    (void)arg;
    SDL_SetAtomicInt(&look.ready, dw_species_ready(look.species));   /* first: Play waits for it */
    for (i = 0; i < look.n; i++) if (look.path[i][0]) SDL_SetAtomicInt(&look.state[i], rom_state(look.disc[i], look.path[i]));
    return 0;
}

/* passes on what the thread found; a path changed in the meantime was already checked. 1 = still looking */
static int look_update(Ui *ui)
{
    int i, more = 0;
    if (ui->checking) {
        int r = SDL_GetAtomicInt(&look.ready);
        if (r >= 0) { ui->species_ok = r; ui->checking = 0; } else more = 1;
    }
    for (i = 0; i < ui->nrom; i++)
        if (ui->rom[i].state == 4 && (ui->rom[i].state = SDL_GetAtomicInt(&look.state[i])) == 4) more = 1;
    return more;
}

static void look_start(Ui *ui, const char *species)
{
    SDL_Thread *t;
    int i;
    snprintf(look.species, sizeof look.species, "%s", species);
    look.n = ui->nrom;
    SDL_SetAtomicInt(&look.ready, -1);
    ui->checking = 1;
    for (i = 0; i < ui->nrom; i++) {
        snprintf(look.path[i], sizeof look.path[i], "%s", rom_path(ui, i));
        look.disc[i] = rom_disc[i];
        ui->rom[i].state = look.path[i][0] ? 4 : 0;
        SDL_SetAtomicInt(&look.state[i], ui->rom[i].state);
    }
    t = SDL_CreateThread(look_thread, "look", NULL);
    if (t) SDL_DetachThread(t);
    else { look_thread(NULL); look_update(ui); }
}

static void list_discs(Ui *ui)
{
    int i, k;
    ui->nrom = 0;
    for (i = 0; i < DW_N_DISCS; i++) {
        if (i != DW_DISC_DW1 && !dw_conv_needs[i]) continue;
        k = ui->nrom++;
        rom_disc[k] = i;
        ui->rom[k].title = dw_discs[i].title; ui->rom[k].serial = dw_discs[i].serial;
        snprintf(ui->rom[k].path, sizeof ui->rom[k].path, "%s", dw_cfg.disc_path[i]);
    }
}

/* installs the game or, when it is there, the new Digimon; NULL = something is missing */
static SDL_Thread *install_start(Ui *ui, const char *folder, const char *species)
{
    SDL_PropertiesID pr;
    SDL_Thread *t;
    int k;
    memset(&job, 0, sizeof job);
    job.is_species = ui->data_ok;
    if (job.is_species ? ui->species_ok : ui->rom[0].state != 1) return NULL;
    for (k = 0; k < ui->nrom; k++) {
        if (job.is_species && k && ui->rom[k].state != 1) return NULL;
        snprintf(job.image[rom_disc[k]], sizeof job.image[0], "%s", ui->rom[k].path);
        clean_path(job.image[rom_disc[k]]);
    }
    snprintf(job.out, sizeof job.out, "%s/DigimonWorld.dat", folder);
    if (job.is_species) {
        snprintf(job.image[DW_DISC_DW1], sizeof job.image[0], "%s", job.out);
        snprintf(job.out, sizeof job.out, "%s", species);
    }
    dw_inst_pct = 0;
    ui->installing = 1; ui->inst_pct = 0; ui->inst_err = 0; ui->rom_focus = -1;
    pr = SDL_CreateProperties();   /* the scripts of the converter need more stack than the default */
    SDL_SetPointerProperty(pr, SDL_PROP_THREAD_CREATE_ENTRY_FUNCTION_POINTER, (void *)install_thread);
    SDL_SetStringProperty(pr, SDL_PROP_THREAD_CREATE_NAME_STRING, "install");
    SDL_SetNumberProperty(pr, SDL_PROP_THREAD_CREATE_STACKSIZE_NUMBER, 8 << 20);
    t = SDL_CreateThreadWithProperties(pr);
    SDL_DestroyProperties(pr);
    if (!t) { ui->installing = 0; ui->inst_err = 4; }
    return t;
}

/* updates: one thread at a time, first to look for a version, later to download it */
static struct { DwUpdate info; char folder[1024], setup[1200]; int fetch; volatile int done, rc, pct; } upd;
static int SDLCALL update_thread(void *arg)
{
    (void)arg;
    if (upd.fetch) upd.rc = dw_update_fetch(&upd.info, upd.folder, &upd.pct, upd.setup, sizeof upd.setup);
    else {
        int k;
        upd.rc = dw_update_check(DW_VERSION, &upd.info);
        for (k = 0; k < 20 && !dw_update_cleanup(upd.folder); k++) SDL_Delay(250);   /* the installer that opened us is still closing */
    }
    upd.done = 1;
    return 0;
}

static SDL_Thread *update_start(Ui *ui, int fetch)
{
    SDL_Thread *t;
    upd.fetch = fetch; upd.done = 0; upd.rc = 0; upd.pct = 0;
    t = SDL_CreateThread(update_thread, "update", NULL);
    ui->up_pct = 0; ui->up_err = DW_UP_NETWORK;
    ui->up_state = !t ? (fetch ? UP_FAILED : UP_OFFLINE) : fetch ? UP_DOWNLOADING : UP_CHECKING;
    return t;
}

/* how long each step until the first picture took, for the log: a slow one leaves the window black */
static char steps[400];
static void step(const char *name)
{
    static Uint64 last;
    Uint64 now = SDL_GetTicksNS();
    size_t n = strlen(steps);
    if (name) snprintf(steps + n, sizeof steps - n, " %s %d", name, (int)((now - last) / 1000000));
    last = now;
}

int dw_launcher_run(const char *ini_path, int data_ok)
{
    SDL_Window *win;
    SDL_Renderer *ren;
    SDL_Texture *tex = NULL;
    SDL_Gamepad *pad = NULL;
    uint32_t *fb = NULL;
    int tw = 0, th = 0, result = -1, mdown = 0, trig[2] = { 0, 0 }, child_on = 0;
    Child child;
    SDL_Thread *inst_thr = NULL, *up_thr = NULL;
    char folder[1024], species[1100];
    int mode, typing = 0, looking = 1, shown = 0;
    Ui ui;

    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON, "1");
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON_SMALL, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    step(NULL);
    if (!SDL_Init(SDL_INIT_VIDEO)) return 1;
    step("video");
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) return 1;          /* no window: go on to the game */
    step("gamepad");
    /* language: the saved choice, or the system's ("auto"): Portuguese for pt*, English otherwise */
    if (dw_cfg.language == 0 || dw_cfg.language == 1) dw_ui_en = dw_cfg.language;
    else {
        int n = 0;
        SDL_Locale **loc = SDL_GetPreferredLocales(&n);
        dw_ui_en = 1;
        if (loc && n > 0 && loc[0] && loc[0]->language && !SDL_strncasecmp(loc[0]->language, "pt", 2)) dw_ui_en = 0;
        SDL_free(loc);
    }
    win = SDL_CreateWindow("Digimon World Ascension v" DW_VERSION, UI_W, UI_H, SDL_WINDOW_HIGH_PIXEL_DENSITY);
    step("window");
    /* ui.c draws everything on the processor; the graphics card would only show the finished picture, and its
       driver can take seconds to wake up (8 s after turning the computer on), with the window black */
    ren = win ? SDL_CreateRenderer(win, SDL_SOFTWARE_RENDERER) : NULL;
    if (win && !ren) ren = SDL_CreateRenderer(win, NULL);
    step("renderer");
    if (!ren) { if (win) SDL_DestroyWindow(win); return 1; }

    ui_init(&ui);
    ui.version = DW_VERSION;
    ui.url = REPO_URL;
    ui.data_ok = data_ok;
    snprintf(folder, sizeof folder, "%s", ini_path);
    {
        char *a = strrchr(folder, '/'), *b = strrchr(folder, '\\\\'), *sl = a > b ? a : b;
        if (sl) *sl = 0; else snprintf(folder, sizeof folder, ".");
    }
    snprintf(species, sizeof species, "%s/New Digimon", folder);
    if (dw_cfg_fresh) { dw_mode_set(DW_MODE_ORIGINAL); dw_cfg_fresh = 0; dw_config_save(ini_path); }
    list_discs(&ui);
    mode = dw_cfg.new_species;
    card_info(&ui);
    look_start(&ui, species);
    snprintf(upd.folder, sizeof upd.folder, "%s", folder);
    if (dw_cfg.check_updates) up_thr = update_start(&ui, 0);

    step("files");
    while (result < 0) {
        SDL_Event e;
        UiInput in;
        int pw = 0, ph = 0;
        char keyname[64] = "";
        const char *padname = NULL;
        float scale;
        memset(&in, 0, sizeof in);
        SDL_WaitEventTimeout(NULL, looking ? 30 : ui.installing || up_thr ? 100 : 250);      /* redraws only on events (or 4x per second) */
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
            case SDL_EVENT_QUIT: result = 0; break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN: if (e.button.button == SDL_BUTTON_LEFT) { mdown = 1; in.mclick = 1; } break;
            case SDL_EVENT_MOUSE_BUTTON_UP: if (e.button.button == SDL_BUTTON_LEFT) { mdown = 0; in.mrelease = 1; } break;
            case SDL_EVENT_MOUSE_WHEEL: in.wheel += e.wheel.y; break;
            case SDL_EVENT_TEXT_INPUT:
                if (strlen(in.text) + strlen(e.text.text) < sizeof in.text) strcat(in.text, e.text.text);
                break;
            case SDL_EVENT_KEY_DOWN:
                switch (e.key.scancode) {
                case SDL_SCANCODE_BACKSPACE: in.key_back = 1; break;
                case SDL_SCANCODE_DELETE: in.key_del = 1; break;
                case SDL_SCANCODE_LEFT: in.key_left = 1; break;
                case SDL_SCANCODE_RIGHT: in.key_right = 1; break;
                case SDL_SCANCODE_HOME: in.key_home = 1; break;
                case SDL_SCANCODE_END: in.key_end = 1; break;
                default: break;
                }
                if (e.key.mod & SDL_KMOD_CTRL) {   /* by letter, not by position: AZERTY has A somewhere else */
                    if (e.key.key == SDLK_A) in.key_all = 1;
                    if (e.key.key == SDLK_C) in.key_copy = 1;
                    if (e.key.key == SDLK_X) in.key_cut = 1;
                } else if (!e.key.repeat) {
                    if (e.key.key == SDLK_Q) in.tab_prev = 1;
                    if (e.key.key == SDLK_W) in.tab_next = 1;
                }
                if (e.key.key == SDLK_V && (e.key.mod & SDL_KMOD_CTRL)) {
                    char *cb = SDL_GetClipboardText();
                    if (cb && strlen(in.text) + strlen(cb) < sizeof in.text) strcat(in.text, cb);
                    SDL_free(cb);
                }
                if (e.key.repeat) break;
                if (e.key.scancode == SDL_SCANCODE_ESCAPE) in.key_esc = 1;
                else if (ui.capturing && !ui.cap_pad) snprintf(keyname, sizeof keyname, "%s", SDL_GetScancodeName(e.key.scancode));
                else if (e.key.scancode == SDL_SCANCODE_RETURN || e.key.scancode == SDL_SCANCODE_KP_ENTER) in.key_enter = 1;
                break;
            case SDL_EVENT_GAMEPAD_ADDED: if (!pad) pad = SDL_OpenGamepad(e.gdevice.which); break;
            case SDL_EVENT_GAMEPAD_REMOVED:
                if (pad && SDL_GetGamepadID(pad) == e.gdevice.which) { SDL_CloseGamepad(pad); pad = NULL; }
                break;
            case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
                if (ui.capturing && ui.cap_pad) padname = pad_cfg_name(e.gbutton.button);
                else if (e.gbutton.button == SDL_GAMEPAD_BUTTON_START) in.pad_start = 1;
                else if (e.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER) in.tab_prev = 1;
                else if (e.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER) in.tab_next = 1;
                break;
            case SDL_EVENT_GAMEPAD_AXIS_MOTION:
                if (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
                    int k = e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, on = e.gaxis.value > 16000;
                    if (on && !trig[k] && ui.capturing && ui.cap_pad) padname = k ? "rt" : "lt";
                    trig[k] = on;
                }
                break;
            }
        }
        if (!shown) step("events");
        if (child_on) {   /* the game is open: the launcher stays minimized and reacts to nothing */
            if (result == 0) result = -1;
            if (child_running(&child)) { SDL_Delay(150); continue; }
            child_on = 0; mdown = 0;
            dw_config_load(ini_path);   /* the F1 panel of the game may have changed the settings */
            card_info(&ui);
            SDL_RestoreWindow(win);
            SDL_RaiseWindow(win);
            continue;
        }
        if (result >= 0) break;
        if (!pad) {
            int n = 0;
            SDL_JoystickID *ids = SDL_GetGamepads(&n);
            if (ids && n > 0) pad = SDL_OpenGamepad(ids[0]);
            SDL_free(ids);
        }
        snprintf(ui.pad_name, sizeof ui.pad_name, "%s", pad && SDL_GetGamepadName(pad) ? SDL_GetGamepadName(pad) : "");
        if (!shown) step("pad");
        SDL_GetMouseState(&in.mx, &in.my);
        in.mdown = mdown;
        in.shift = (SDL_GetModState() & SDL_KMOD_SHIFT) != 0;
        in.key_name = keyname[0] ? keyname : NULL;
        in.pad_name = padname;
        in.time = (double)SDL_GetTicks() / 1000.0;

        SDL_GetWindowSizeInPixels(win, &pw, &ph);
        scale = (float)pw / UI_W;
        if (!tex || pw != tw || ph != th) {
            if (tex) SDL_DestroyTexture(tex);
            free(fb);
            tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, pw, ph);
            fb = malloc((size_t)pw * (size_t)ph * 4);
            tw = pw; th = ph;
        }
        if (browse_ready) {   /* the file dialog answered */
            browse_ready = 0;
            if (browse_rom < ui.nrom) { snprintf(ui.rom[browse_rom].path, sizeof ui.rom[0].path, "%s", browse_path); ui.rom_focus = -1; rom_validate(&ui, browse_rom); ui.inst_err = 0; }
        }
        if (ui.installing) {
            ui.inst_pct = dw_inst_pct;
            if (job.done) {
                SDL_WaitThread(inst_thr, NULL);
                ui.installing = 0;
                inst_thr = NULL;
                if (job.rc == 0) {
                    ui.data_ok = 1; ui.message[0] = 0;
                    ui.checking = 0;
                    ui.species_ok = dw_species_ready(species);
                    dw_config_save(ini_path);
                    if (!job.is_species && dw_cfg.new_species) inst_thr = install_start(&ui, folder, species);   /* the new Digimon too, if their discs are there */
                }
                else ui.inst_err = job.rc;
            }
        }
        looking = look_update(&ui);
        if (up_thr) {
            ui.up_pct = upd.pct;
            if (upd.done) {
                SDL_WaitThread(up_thr, NULL);
                up_thr = NULL;
                if (!upd.fetch) {
                    ui.up_state = upd.rc > 0 ? UP_AVAILABLE : upd.rc == 0 ? UP_CURRENT : UP_OFFLINE;
                    snprintf(ui.up_version, sizeof ui.up_version, "%s", upd.info.version);
                } else if (upd.rc == DW_UP_OK && !ui.installing) {   /* the installer waits for this process to end */
                    dw_config_save(ini_path);
                    if (dw_update_run(upd.setup)) { result = 0; break; }
                    ui.up_state = UP_FAILED; ui.up_err = DW_UP_WRITE;
                } else { ui.up_state = UP_FAILED; ui.up_err = upd.rc; }
            }
        }
        ui_frame(&ui, fb, pw, ph, scale, &in);
        if (ui.up_state == UP_DOWNLOADING && (ui.action == UI_PLAY || ui.action == UI_PLAY_DEBUG || ui.action == UI_INSTALL)) ui.action = UI_NONE;
        if (mode != dw_cfg.new_species) { mode = dw_cfg.new_species; ui.inst_err = 0; card_info(&ui); }
        if (typing != (ui.rom_focus >= 0)) {
            typing = !typing;
            if (typing) SDL_StartTextInput(win); else SDL_StopTextInput(win);
        }
        if (ui.clip[0]) { SDL_SetClipboardText(ui.clip); ui.clip[0] = 0; }
        if ((!ui.data_ok || (dw_cfg.new_species && !ui.species_ok)) && (ui.action == UI_PLAY || ui.action == UI_PLAY_DEBUG)) ui.action = UI_NONE;
        switch (ui.action) {
        case UI_ROM_CHANGED: ui.inst_err = 0; rom_validate(&ui, ui.rom_act); break;
        case UI_ROM_BROWSE: {
            static const SDL_DialogFileFilter filt[] = { { "Disc images (bin, iso, img, cue)", "bin;iso;img;cue" }, { "All files", "*" } };
            browse_rom = ui.rom_act;
            SDL_ShowOpenFileDialog(browse_cb, NULL, win, filt, 2, NULL, false);
            break; }
        case UI_INSTALL:
            if (!ui.installing) inst_thr = install_start(&ui, folder, species);
            break;
        case UI_PLAY:
        case UI_PLAY_DEBUG: {   /* the second one is "play while recording for debugging" */
            int dbg = ui.action == UI_PLAY_DEBUG;
            dw_config_save(ini_path);
            if (child_spawn(dbg, dw_ui_en, &child)) { child_on = 1; SDL_MinimizeWindow(win); }
            else result = dbg ? 2 : 1;
            break; }
        case UI_QUIT: result = 0; break;
        case UI_OPEN_FOLDER: SDL_OpenURL(folder); break;
        case UI_OPEN_SHOTS: {
            char shots[1100];
            snprintf(shots, sizeof shots, "%s/Screenshots", folder);
            SDL_CreateDirectory(shots);
            SDL_OpenURL(shots);
            break; }
        case UI_OPEN_URL: SDL_OpenURL(REPO_URL); break;
        case UI_UPDATE: if (!up_thr && ui.up_state >= UP_AVAILABLE) up_thr = update_start(&ui, 1); break;
        case UI_UPDATE_CHECK: if (!up_thr) up_thr = update_start(&ui, 0); break;
        case UI_UPDATE_NOTES: {
            char u[160];
            snprintf(u, sizeof u, REPO_URL "/releases/tag/v%s", ui.up_version);
            SDL_OpenURL(u);
            break; }
        case UI_BACKUP_CARD: backup_card(&ui); card_info(&ui); break;
        }
        if (!shown) step("drawing");
        SDL_UpdateTexture(tex, NULL, fb, pw * 4);
        SDL_RenderClear(ren);
        SDL_RenderTexture(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);
        if (!shown) {
            shown = 1;
            step("present");
            fprintf(stderr, "[launcher] %s, ms:%s\n", SDL_GetRendererName(ren), steps);
        }
    }
    dw_config_save(ini_path);   /* closing the window keeps the choices too */
    if (pad) SDL_CloseGamepad(pad);
    if (tex) SDL_DestroyTexture(tex);
    free(fb);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    { extern int dw_tx_off; dw_tx_off = dw_ui_en; }   /* English launcher = original English game text */
    return result;
}
#else
int dw_launcher_run(const char *ini_path, int data_ok) { (void)ini_path; (void)data_ok; return 1; }
#endif
