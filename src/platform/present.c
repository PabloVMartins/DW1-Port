/* SDL3 window that shows the software GPU's VRAM. */
#include "present.h"
#include "gpu.h"
#include <SDL3/SDL.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "config.h"
#include "test_panel.h"
#include "settings.h"
#include "../ui/ui.h"
extern int dw_debug;

static SDL_Window *win;
static int perf_show;            /* F10: performance in the window title */
static char win_title[128];
static uint64_t perf_wake, perf_sum, perf_max;
static int perf_n, perf_late;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static int tex_w, tex_h;
static uint64_t next_ns;
static uint32_t *px;   /* outside .bss: only the host uses it */
static void SDLCALL sdl_log_to_stderr(void *u, int cat, SDL_LogPriority pri, const char *msg)
{ (void)u; (void)cat; (void)pri; fprintf(stderr, "[sdl] %s\n", msg); }
static SDL_GLContext glctx;   /* drawing on the graphics card */
static void *gl_proc(const char *name) { return (void *)SDL_GL_GetProcAddress(name); }
void ggl_present(const Gpu *g, int ow, int oh, float dx, float dy, float dw, float dh, int linear,
                 const uint32_t *rgba, int rw, int rh);
int ggl_display_size(const Gpu *g, int *w, int *h);
void ggl_overlay(int ow, int oh, float dx, float dy, float dw, float dh, const uint32_t *rgba, int rw, int rh);

/* ---- test panel (F1) ---- */
int dw_present_is_fullscreen(void);
static CheatIn ch_in;
static int ch_pad_hold = -1, ch_pad_shift;
static uint64_t ch_pad_next;
static uint32_t *ch_fb, *ch_rgba;   /* outside .bss (16 MB data limit) */
static SDL_Texture *ch_tex;
static int ch_redraw;                   /* something happened: draw the panel again now */
static float ch_x, ch_y, ch_k = 1;      /* panel rectangle in the window */
static void cheat_rect(int ow, int oh)
{
    float k = (float)ow * 0.94f / CHEAT_W, k2 = (float)oh * 0.94f / CHEAT_H;
    ch_k = k < k2 ? k : k2;
    ch_x = ((float)ow - CHEAT_W * ch_k) / 2; ch_y = ((float)oh - CHEAT_H * ch_k) / 2;
}
static void cheat_event(const SDL_Event *e)
{
    if (e->type == SDL_EVENT_MOUSE_MOTION) { ch_in.mx = (e->motion.x - ch_x) / ch_k; ch_in.my = (e->motion.y - ch_y) / ch_k; }
    else if (e->type == SDL_EVENT_MOUSE_BUTTON_DOWN && e->button.button == SDL_BUTTON_LEFT) {
        ch_in.mx = (e->button.x - ch_x) / ch_k; ch_in.my = (e->button.y - ch_y) / ch_k; ch_in.mclick = 1;
    } else if (e->type == SDL_EVENT_MOUSE_WHEEL) ch_in.wheel += e->wheel.y;
    else if (e->type == SDL_EVENT_TEXT_INPUT) {
        size_t l = strlen(ch_in.text), n = strlen(e->text.text);
        if (l + n < sizeof ch_in.text) memcpy(ch_in.text + l, e->text.text, n + 1);
    } else if (e->type == SDL_EVENT_KEY_DOWN) {
        switch (e->key.key) {
        case SDLK_UP: ch_in.up = 1; break;
        case SDLK_DOWN: ch_in.down = 1; break;
        case SDLK_LEFT: ch_in.left = 1; break;
        case SDLK_RIGHT: ch_in.right = 1; break;
        case SDLK_RETURN: case SDLK_KP_ENTER: ch_in.enter = 1; break;
        case SDLK_BACKSPACE: ch_in.back = 1; break;
        case SDLK_TAB: ch_in.tab = 1; break;
        case SDLK_ESCAPE: ch_in.esc = 1; break;
        default: break;
        }
        ch_in.shift = (e->key.mod & SDL_KMOD_SHIFT) != 0;
    }
}
/* draws the panel (if open) and returns the RGBA pixels (bytes R,G,B,A) */
static const uint32_t *cheat_draw(int ow, int oh)
{
    int i;
    if (!dwc_open) return NULL;
    if (!ch_fb) { ch_fb = SDL_malloc(CHEAT_W * CHEAT_H * 4); ch_rgba = SDL_malloc(CHEAT_W * CHEAT_H * 4); }
    if (!ch_fb || !ch_rgba) return NULL;
    cheat_rect(ow, oh);
    {   /* drawing the panel takes several ms: only when something happens, or 6 times per second (values, cursor) */
        static int age;
        static float lx, ly;
        int busy = ch_in.mclick || ch_in.wheel != 0 || ch_in.up || ch_in.down || ch_in.left || ch_in.right || ch_in.enter ||
                   ch_in.tab || ch_in.back || ch_in.esc || ch_in.text[0] || ch_in.mx != lx || ch_in.my != ly || ch_redraw;
        lx = ch_in.mx; ly = ch_in.my;
        if (!busy && age++ < 10) return ch_rgba;
        age = 0; ch_redraw = 0;
    }
    if ((SDL_GetModState() & SDL_KMOD_SHIFT) || ch_pad_shift) ch_in.shift = 1;
    if (ui_cheat_frame(ch_fb, &ch_in)) {
        dwc_open = 0; SDL_StopTextInput(win);
        if (dw_present_is_fullscreen()) SDL_HideCursor();
    }
    ch_in.text[0] = 0; ch_in.back = ch_in.esc = 0;
    ch_in.mclick = 0; ch_in.wheel = 0; ch_in.up = ch_in.down = ch_in.left = ch_in.right = ch_in.enter = ch_in.tab = ch_in.shift = 0;
    for (i = 0; i < CHEAT_W * CHEAT_H; i++) {
        uint32_t c = ch_fb[i];
        ch_rgba[i] = (c & 0xFF00FF00u) | ((c >> 16) & 0xFF) | ((c & 0xFF) << 16);
    }
    return ch_rgba;
}

static SDL_AudioStream *audio;
static void audio_sink(const int16_t *pcm, int frames)
{
    static const int16_t zeros[44100 * 2 * 6 / 100];
    static float avg = 70, ratio = 1;
    int q = SDL_GetAudioStreamQueued(audio);
    float r = 1;
    /* keeps the reserve around 70 ms: outside 45..110 ms it plays up to 0.4% slower or faster (not audible), also
       because the clock of the sound card is never exactly the one of the computer */
    avg += ((float)q / (44100 * 4 / 1000.0f) - avg) / 32;
    if (avg < 45) r = 0.996f; else if (avg > 110) r = 1.004f; else if (ratio != 1 && (avg < 65 || avg > 80)) r = ratio;
    if (r != ratio && SDL_SetAudioStreamFrequencyRatio(audio, r)) ratio = r;
    /* at most ~200 ms queued: if the game falls behind, drop instead of accumulating delay */
    if (q > 44100 * 4 * 20 / 100) return;
    /* queue ran empty (late frame): restart with ~60 ms of slack, so a one-off delay
       does not turn into a series of crackles */
    if (q < 44100 * 4 / 100) SDL_PutAudioStreamData(audio, zeros, sizeof zeros);
    SDL_PutAudioStreamData(audio, pcm, frames * 4);
}

int dw_present_init(const char *title, int scale)
{
    SDL_strlcpy(win_title, title, sizeof win_title);
    SDL_SetLogOutputFunction(sdl_log_to_stderr, NULL);
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON, "1");        /* executable icon (resource 1) */
    SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON_SMALL, "1");
    if (!SDL_Init(SDL_INIT_VIDEO)) { SDL_Log("SDL_Init: %s", SDL_GetError()); return 1; }
    /* controllers: separate subsystem; a failure does not stop the game (keyboard only) */
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) fprintf(stderr, "[port] controles indisponiveis: %s\n", SDL_GetError());
    {   /* audio: 44.1 kHz stereo, fed every frame by psx_snd.c */
        extern int dw_audio_off;
        extern void (*dw_audio_sink)(const int16_t *pcm, int frames);
        SDL_AudioSpec spec;
        spec.format = SDL_AUDIO_S16;
        spec.channels = 2;
        spec.freq = 44100;
        if (dw_audio_off) {
        } else if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
            fprintf(stderr, "[port] audio indisponivel: %s\n", SDL_GetError());
        } else if (!(audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL))) {
            fprintf(stderr, "[port] could not open the audio: %s\n", SDL_GetError());
        } else {
            SDL_ResumeAudioStreamDevice(audio);
            dw_audio_sink = audio_sink;
        }
    }
    {
        /* drawing on the graphics card (OpenGL 3.3); without it (or DW_CPU=1), the CPU draws */
        extern int ggl_load(void *(*getproc)(const char *));
        const char *cpu = SDL_getenv("DW_CPU");
        if (!(cpu && *cpu && *cpu != '0') && !dw_cfg.software_render) {
            fprintf(stderr, "[port] creating the OpenGL window\n");
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
            SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
            SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
            win = SDL_CreateWindow(title, (dw_cfg.widescreen ? 427 : 320) * scale, 240 * scale,
                                   SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | (dw_cfg.fullscreen ? SDL_WINDOW_FULLSCREEN : 0));
            fprintf(stderr, "[port] window %s\n", win ? "created" : SDL_GetError());
            if (win) glctx = SDL_GL_CreateContext(win);
            fprintf(stderr, "[port] contexto OpenGL %s\n", glctx ? "criado" : SDL_GetError());
            if (win && glctx && SDL_GL_MakeCurrent(win, glctx) && ggl_load(gl_proc) == 0) {
                SDL_GL_SetSwapInterval(0);   /* the 60 Hz pacing is done by the port itself */
                fprintf(stderr, "[port] drawing on the graphics card (OpenGL)\n");
            } else {
                fprintf(stderr, "[port] OpenGL unavailable (%s): drawing on the CPU\n", SDL_GetError());
                if (glctx) SDL_GL_DestroyContext(glctx);
                glctx = NULL;
                if (win) SDL_DestroyWindow(win);
                win = NULL;
            }
        }
    }
    if (!win) {
        win = SDL_CreateWindow(title, (dw_cfg.widescreen ? 427 : 320) * scale, 240 * scale,
                               SDL_WINDOW_RESIZABLE | (dw_cfg.fullscreen ? SDL_WINDOW_FULLSCREEN : 0));
        ren = win ? SDL_CreateRenderer(win, NULL) : NULL;
        if (!ren) { SDL_Log("window: %s", SDL_GetError()); return 1; }
    }
    if (dw_cfg.fullscreen) SDL_HideCursor();
    next_ns = SDL_GetTicksNS();
    px = SDL_malloc((size_t)1024 * 4 * 512 * 4 * 4);   /* up to the 4x internal resolution */
    return px ? 0 : 1;
}

/* F12: saves the screen as a PNG (2x) in the Screenshots folder next to the executable.
   With --debug it also writes the whole VRAM (vram_NNN.ppm) for debugging. */
extern char dw_capture_dir[1024];   /* game_main.c */
int dw_png_write(const char *path, const uint32_t *rgba, int w, int h, int scale);
void dw_present_snapshot(void)
{
    static int n;
    char nm[1200];
    int w = 0, h = 0;
    SDL_Time t = 0;
    SDL_DateTime dt;
    n++;
    SDL_CreateDirectory(dw_capture_dir);
    SDL_GetCurrentTime(&t);
    SDL_TimeToDateTime(t, &dt, true);
    gpu_display_rgba(&dw_gpu, px, 4096, 2048, &w, &h);
    snprintf(nm, sizeof nm, "%s/digimon_%04d%02d%02d_%02d%02d%02d.png", dw_capture_dir,
             dt.year, dt.month, dt.day, dt.hour, dt.minute, dt.second);
    if (w > 0 && dw_png_write(nm, px, w, h, w <= 368 ? 2 : 1) == 0) fprintf(stderr, "[port] F12: %s\n", nm);
    if (dw_debug) {
        FILE *f;
        int x, y;
        snprintf(nm, sizeof nm, "%s/vram_%03d.ppm", dw_capture_dir, n);
        f = fopen(nm, "wb");
        if (f) {
            fprintf(f, "P6\n1024 512\n255\n");
            for (y = 0; y < 512; y++) for (x = 0; x < 1024; x++) {
                uint16_t c = dw_gpu.vram[y][x];
                unsigned char rgb[3] = { (unsigned char)((c & 31) << 3), (unsigned char)(((c >> 5) & 31) << 3), (unsigned char)(((c >> 10) & 31) << 3) };
                fwrite(rgb, 1, 3, f);
            }
            fclose(f);
        }
    }
}

/* window changes asked by the F1 panel */
int dw_present_is_fullscreen(void) { return win && (SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN) != 0; }
void dw_present_set_fullscreen(int on)
{
    SDL_SetWindowFullscreen(win, on != 0);
    if (on && !dwc_open) SDL_HideCursor(); else SDL_ShowCursor();
}
void dw_present_set_scale(int scale)
{
    if (dw_present_is_fullscreen()) return;
    SDL_RestoreWindow(win);
    SDL_SetWindowSize(win, (dw_cfg.widescreen ? 427 : 320) * scale, 240 * scale);
}
void dw_present_set_wide(int wide)      /* same height, new shape */
{
    int w, h;
    if (SDL_GetWindowFlags(win) & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED)) return;
    SDL_GetWindowSize(win, &w, &h);
    SDL_SetWindowSize(win, h * (wide ? 427 : 320) / 240, h);
}

/* the F1 panel waits for a key or button to assign: 1 = the event was used */
static const char *pad_cfg_name(int b)
{
    static const struct { int b; const char *n; } t[] = {
        { SDL_GAMEPAD_BUTTON_SOUTH, "south" }, { SDL_GAMEPAD_BUTTON_EAST, "east" }, { SDL_GAMEPAD_BUTTON_WEST, "west" },
        { SDL_GAMEPAD_BUTTON_NORTH, "north" }, { SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, "lb" }, { SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, "rb" },
        { SDL_GAMEPAD_BUTTON_LEFT_STICK, "l3" }, { SDL_GAMEPAD_BUTTON_RIGHT_STICK, "r3" }, { SDL_GAMEPAD_BUTTON_START, "start" },
        { SDL_GAMEPAD_BUTTON_BACK, "select" }, { SDL_GAMEPAD_BUTTON_DPAD_UP, "dpup" }, { SDL_GAMEPAD_BUTTON_DPAD_DOWN, "dpdown" },
        { SDL_GAMEPAD_BUTTON_DPAD_LEFT, "dpleft" }, { SDL_GAMEPAD_BUTTON_DPAD_RIGHT, "dpright" } };
    size_t i;
    for (i = 0; i < sizeof t / sizeof t[0]; i++) if (t[i].b == b) return t[i].n;
    return NULL;
}
static int capture_event(const SDL_Event *e)
{
    if (e->type == SDL_EVENT_KEY_DOWN) {
        SDL_Keycode k = e->key.key;
        if (e->key.repeat) return 1;
        if (k == SDLK_ESCAPE) stg_captured(NULL);
        else if (stg_capture == 1 && k != SDLK_F1 && k != SDLK_F10 && k != SDLK_F11 && k != SDLK_F12)
            stg_captured(SDL_GetScancodeName(e->key.scancode));
        return 1;
    }
    if (e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
        if (stg_capture == 2) stg_captured(pad_cfg_name(e->gbutton.button));
        else if (e->gbutton.button == SDL_GAMEPAD_BUTTON_EAST) stg_captured(NULL);
        return 1;
    }
    if (e->type == SDL_EVENT_GAMEPAD_AXIS_MOTION && stg_capture == 2 && e->gaxis.value > 16000 &&
        (e->gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || e->gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) {
        stg_captured(e->gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? "lt" : "rt");
        return 1;
    }
    return e->type == SDL_EVENT_TEXT_INPUT || e->type == SDL_EVENT_MOUSE_BUTTON_DOWN || e->type == SDL_EVENT_MOUSE_WHEEL;
}

/* Select (psx_pad.c), F1 or L3+R3: opens or closes the panel (settings and, if turned on, the test groups) */
static void cheat_toggle(void)
{
    dwc_open = !dwc_open;
    stg_capture = 0;
    if (dwc_open) SDL_StartTextInput(win); else SDL_StopTextInput(win);
    ch_in.mclick = 0; ch_redraw = 1;
    if (SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN) { if (dwc_open) SDL_ShowCursor(); else SDL_HideCursor(); }
}
void dw_present_toggle_panel(void) { cheat_toggle(); ch_pad_hold = -1; }

/* controller in the panel: d-pad = arrows (with auto-repeat), A = Enter, B = Esc, X held = big step,
   LB/RB = previous/next group */
static void cheat_pad_press(int b)
{
    switch (b) {
    case SDL_GAMEPAD_BUTTON_DPAD_UP: ch_in.up = 1; break;
    case SDL_GAMEPAD_BUTTON_DPAD_DOWN: ch_in.down = 1; break;
    case SDL_GAMEPAD_BUTTON_DPAD_LEFT: ch_in.left = 1; break;
    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: ch_in.right = 1; break;
    case SDL_GAMEPAD_BUTTON_SOUTH: ch_in.enter = 1; break;
    case SDL_GAMEPAD_BUTTON_EAST: ch_in.esc = 1; break;
    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: ch_in.tab = 1; ch_in.shift = 1; break;
    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: ch_in.tab = 1; break;
    default: break;
    }
}
static void cheat_pad_event(const SDL_Event *e)
{
    int b = e->gbutton.button, down = e->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
    SDL_Gamepad *g = SDL_GetGamepadFromID(e->gbutton.which);
    if (down && g && (b == SDL_GAMEPAD_BUTTON_LEFT_STICK || b == SDL_GAMEPAD_BUTTON_RIGHT_STICK) &&
        SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_LEFT_STICK) && SDL_GetGamepadButton(g, SDL_GAMEPAD_BUTTON_RIGHT_STICK)) {
        cheat_toggle(); ch_pad_hold = -1; return;
    }
    if (!dwc_open) return;
    if (down && b == SDL_GAMEPAD_BUTTON_BACK) { dw_present_toggle_panel(); return; }   /* Select also closes it */
    if (b == SDL_GAMEPAD_BUTTON_WEST) { ch_pad_shift = down; return; }
    if (!down) { if (b == ch_pad_hold) ch_pad_hold = -1; return; }
    cheat_pad_press(b);
    if (b >= SDL_GAMEPAD_BUTTON_DPAD_UP && b <= SDL_GAMEPAD_BUTTON_DPAD_RIGHT) { ch_pad_hold = b; ch_pad_next = SDL_GetTicks() + 350; }
}

int dw_present_frame(void)
{
    extern void dw_watchdog_tick(void);
    SDL_Event e;
    int w = 0, h = 0, running = 1;
    dw_watchdog_tick();
    while (SDL_PollEvent(&e))
        if (dwc_open && stg_capture && capture_event(&e)) ch_redraw = 1;
        else if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F1 && !e.key.repeat) {
            cheat_toggle();
        }
        else if (dwc_open && (e.type == SDL_EVENT_MOUSE_MOTION || e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                              e.type == SDL_EVENT_MOUSE_WHEEL || e.type == SDL_EVENT_TEXT_INPUT ||
                              (e.type == SDL_EVENT_KEY_DOWN && e.key.key != SDLK_F12 && e.key.key != SDLK_F10 &&
                               e.key.key != SDLK_F11 && !(e.key.mod & SDL_KMOD_ALT)))) cheat_event(&e);
        else if ((e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || e.type == SDL_EVENT_GAMEPAD_BUTTON_UP)) cheat_pad_event(&e);
        else if (e.type == SDL_EVENT_QUIT) running = 0;
        else if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F12 && !e.key.repeat) dw_present_snapshot();
        else if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F10 && !e.key.repeat) {
            perf_show = !perf_show;
            if (!perf_show) SDL_SetWindowTitle(win, win_title);
        }
        else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && (e.key.mod & SDL_KMOD_ALT) &&
                 (e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER)) {          /* Alt+Enter: fullscreen */
            int full = (SDL_GetWindowFlags(win) & SDL_WINDOW_FULLSCREEN) != 0;
            SDL_SetWindowFullscreen(win, !full);
            dw_cfg.fullscreen = !full;
            if (full || dwc_open) SDL_ShowCursor(); else SDL_HideCursor();
        }
        else if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_F11 && !e.key.repeat) {
            extern FILE *dw_ot_dump;
            static int n;
            char nm[64];
            snprintf(nm, sizeof nm, "prims_%03d.txt", ++n);
            dw_ot_dump = fopen(nm, "w");
        }

    if (dwc_open && ch_pad_hold >= 0 && SDL_GetTicks() >= ch_pad_next) { cheat_pad_press(ch_pad_hold); ch_pad_next += 90; }
    if (glctx) {
        /* graphics card: the high-resolution picture goes straight from the framebuffer to the window */
        int ow = 0, oh = 0, hires = ggl_display_size(&dw_gpu, &w, &h);
        float tw, th, k, dw, dh;
        if (!hires) {
            gpu_display_rgba(&dw_gpu, px, 4096, 2048, &w, &h);
            if (w <= 0 || h <= 0) { w = 320; h = 240; SDL_memset(px, 0, 320 * 240 * 4); }
        }
        SDL_GetWindowSizeInPixels(win, &ow, &oh);
        tw = 4.0f * gpu_display_aspect / (4.0f / 3.0f); th = 3.0f;
        k = (float)ow / tw < (float)oh / th ? (float)ow / tw : (float)oh / th;
        dw = tw * k; dh = th * k;
        ggl_present(&dw_gpu, ow, oh, ((float)ow - dw) / 2, ((float)oh - dh) / 2, dw, dh,
                    dw_cfg.smooth_filter || (float)w > dw + 0.5f, hires ? NULL : px, w, h);
        {
            const uint32_t *ov = cheat_draw(ow, oh);
            if (ov) ggl_overlay(ow, oh, ch_x, ch_y, CHEAT_W * ch_k, CHEAT_H * ch_k, ov, CHEAT_W, CHEAT_H);
        }
        SDL_GL_SwapWindow(win);
        return running;
    }
    gpu_display_rgba(&dw_gpu, px, 4096, 2048, &w, &h);
    if (w <= 0 || h <= 0) { w = 320; h = 240; SDL_memset(px, 0, 320 * 240 * 4); }
    if (!tex || w != tex_w || h != tex_h) {
        if (tex) SDL_DestroyTexture(tex);
        tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        if (tex) SDL_SetTextureScaleMode(tex, dw_cfg.smooth_filter ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
        tex_w = w; tex_h = h;
    }
    if (tex) SDL_UpdateTexture(tex, NULL, px, w * 4);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    if (tex) {
        /* the TV shows any PS1 mode (256..640 x 240/480) as 4:3 */
        int ow = 0, oh = 0;
        SDL_FRect dst;
        SDL_GetRenderOutputSize(ren, &ow, &oh);
        if (dw_cfg.aspect == 1) { dst.x = 0; dst.y = 0; dst.w = (float)ow; dst.h = (float)oh; }
        else {
            float tw = 4.0f * gpu_display_aspect / (4.0f / 3.0f), th = 3.0f, k;
            if (dw_cfg.aspect == 2) {                 /* integer: exact multiple of 320x240 */
                int m = ow / 320 < oh / 240 ? ow / 320 : oh / 240;
                if (m < 1) m = 1;
                tw = (float)(320 * m) * gpu_display_aspect / (4.0f / 3.0f); th = (float)(240 * m);
                k = 1.0f;
            } else k = (float)ow / tw < (float)oh / th ? (float)ow / tw : (float)oh / th;
            dst.w = tw * k; dst.h = th * k;
            dst.x = ((float)ow - dst.w) / 2; dst.y = ((float)oh - dst.h) / 2;
        }
        /* picture larger than the area on screen (high internal resolution): downscale with a linear filter */
        SDL_SetTextureScaleMode(tex, (dw_cfg.smooth_filter || (float)tex_w > dst.w + 0.5f) ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
        SDL_RenderTexture(ren, tex, NULL, &dst);
    }
    {
        int ow = 0, oh = 0;
        SDL_GetRenderOutputSize(ren, &ow, &oh);
        if (cheat_draw(ow, oh)) {
            SDL_FRect dst;
            if (!ch_tex) {
                ch_tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, CHEAT_W, CHEAT_H);
                if (ch_tex) SDL_SetTextureScaleMode(ch_tex, SDL_SCALEMODE_LINEAR);
            }
            if (ch_tex) {
                dst.x = ch_x; dst.y = ch_y; dst.w = CHEAT_W * ch_k; dst.h = CHEAT_H * ch_k;
                SDL_UpdateTexture(ch_tex, NULL, ch_rgba, CHEAT_W * 4);
                SDL_RenderTexture(ren, ch_tex, NULL, &dst);
            }
        }
    }
    SDL_RenderPresent(ren);
    return running;
}

void dw_present_pace(void)
{
    uint64_t now = SDL_GetTicksNS();
    if (perf_wake) {   /* work time of this update (without the wait) */
        uint64_t work = now - perf_wake;
        perf_sum += work; if (work > perf_max) perf_max = work;
        if (work > 16666667ull) perf_late++;
        if (++perf_n == 60) {
            if (perf_show && win) {
                char t[200];
                SDL_snprintf(t, sizeof t, "%s  |  media %.1f ms  pior %.1f ms  atrasos %d/60  (limite 16.7 ms)",
                             win_title, perf_sum / 60 / 1e6, perf_max / 1e6, perf_late);
                SDL_SetWindowTitle(win, t);
            }
            perf_n = 0; perf_sum = perf_max = 0; perf_late = 0;
        }
    }
    next_ns += 16666667ull;
    if (next_ns > now) SDL_DelayNS(next_ns - now);
    else if (now - next_ns > 100000000ull) next_ns = now;   /* long stop (loading): start again from here */
    /* else: a little late; the next frames wait less until the lost time is recovered. Restarting the clock at every
       late frame lost that time for good, and the reserve of sound shrank until it ran out */
    perf_wake = SDL_GetTicksNS();
}

void dw_present_quit(void)
{
    if (tex) SDL_DestroyTexture(tex);
    if (ren) SDL_DestroyRenderer(ren);
    if (glctx) SDL_GL_DestroyContext(glctx);
    if (win) SDL_DestroyWindow(win);
    SDL_Quit();
}
