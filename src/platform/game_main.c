#include "test_panel.h"
#include <time.h>
/* Ponto de entrada do port: prepara disco, memoria, janela e chama o main() do jogo
   (compilado como dw_game_main).
   uso: digimon_world "caminho\disco.bin" [--frames N] [--png quadro.ppm] [--debug]
        (desenvolvimento) digimon_world --sparse listagem.txt pasta ... */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif
#include "psx_platform.h"
#include "config.h"
#include "version.h"
#include "../psx/psx_mem.h"
#include "../gpu/gpu.h"
#include "../gpu/gfx_platform.h"
#ifdef DW_HAVE_SDL3
#include "present.h"
#endif

int dw_game_main(void);
extern void dw_libgte_set_exe_ram(const uint8_t *ram);
extern uint32_t dw_pad_script;

static long frame_limit = -1, frames;
static const char *ppm_out;
static int windowed;
static PsxMachine exe_ram;

static void save_ppm(const char *path)
{
    uint32_t *px = malloc((size_t)4096 * 2048 * 4);
    int w, h, i;
    FILE *f = fopen(path, "wb");
    if (!px) return;
    gpu_display_rgba(&dw_gpu, px, 4096, 2048, &w, &h);
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (i = 0; i < w * h; i++) {
        unsigned char c[3] = { (unsigned char)px[i], (unsigned char)(px[i] >> 8), (unsigned char)(px[i] >> 16) };
        fwrite(c, 1, 3, f);
    }
    fclose(f);
    free(px);
}

/* gravacao/reproducao dos controles: uma linha "quadro mascara" a cada mudanca */
static FILE *rec_out;
static struct { long f; uint32_t b; } *rep; static size_t rep_n, rep_i;
static uint32_t rep_cur;

/* chamado a cada VSync emulado */
static void on_vsync_body(void);
static void on_vsync(void)
{
    {   /* depuracao: DW_FRAMELOG mostra intervalos longos entre vblanks */
        static int on = -1; static struct timespec last;
        struct timespec now;
        if (on < 0) on = getenv("DW_FRAMELOG") != NULL;
        if (on) {
            clock_gettime(CLOCK_MONOTONIC, &now);
            if (last.tv_sec) {
                double ms = (now.tv_sec - last.tv_sec) * 1e3 + (now.tv_nsec - last.tv_nsec) / 1e6;
                if (ms > (getenv("DW_FRAMELOG")[0]=='x' ? 0 : 25)) fprintf(stderr, "[lento] vblank %u: %.1f ms\n", (unsigned)frames, ms);
            }
            last = now;
        }
    }
    on_vsync_body();
}

static void on_vsync_body(void)
{
    extern void dw_snd_vsync(void), dw_stream_vsync(void);
    frames++;
    dw_stream_vsync();
    dw_snd_vsync();
    /* entrada automatica (testes): DW_PAD_SCRIPT="200:START,450:CROSS,500:DOWN" aperta cada
       botao por 4 quadros a partir do quadro indicado */
    {
        static const char *sc = (const char *)-1;
        static const struct { const char *n; uint32_t b; } names[] = {
            {"L2",1<<0},{"R2",1<<1},{"L1",1<<2},{"R1",1<<3},{"TRIANGLE",1<<4},{"CIRCLE",1<<5},
            {"CROSS",1<<6},{"SQUARE",1<<7},{"SELECT",1<<8},{"START",1<<11},{"UP",1<<12},
            {"RIGHT",1<<13},{"DOWN",1<<14},{"LEFT",1<<15} };
        const char *p;
        if (sc == (const char *)-1) sc = getenv("DW_PAD_SCRIPT");
        dw_pad_script = 0;
        for (p = sc; p && *p;) {
            long f = strtol(p, (char **)&p, 10);
            char nm[16]; int k = 0; size_t j;
            if (*p == ':') p++;
            while (*p && *p != ',' && k < 15) nm[k++] = *p++;
            nm[k] = 0;
            if (*p == ',') p++;
            if (frames >= f && frames < f + 4)
                for (j = 0; j < sizeof names / sizeof names[0]; j++) if (!strcmp(nm, names[j].n)) dw_pad_script |= names[j].b;
        }
    }
    dwc_frame(frames);
#ifdef DW_HAVE_SDL3
    if (windowed) {
        if (!dw_present_frame()) exit(0);
        dw_present_pace();
    }
#endif
    if (rep) {   /* reproducao: estado gravado vale ate a proxima mudanca */
        while (rep_i < rep_n && rep[rep_i].f <= frames) rep_cur = rep[rep_i++].b;
        dw_pad_script |= rep_cur;
    }
    if (rec_out) {
        static uint32_t last = 0;
        uint32_t b = dw_pad_state();
        if (b != last) { fprintf(rec_out, "%ld %X\n", frames, (unsigned)b); fflush(rec_out); last = b; }
    }
    if (getenv("DW_HICHECK") && dw_gpu.hv && !dw_gpu.disp_rgb24) {   /* depuracao: alta resolucao x original */
        int S = dw_gpu.hs, x, y, bad = 0, bx = -1, by = -1;
        for (y = 0; y < dw_gpu.disp_h; y++)
            for (x = 0; x < dw_gpu.disp_w; x++) {
                int X = (dw_gpu.disp_x + x) * S, Y = (dw_gpu.disp_y + y) * S;
                uint16_t a = dw_gpu.vram[(dw_gpu.disp_y + y) & 511][(dw_gpu.disp_x + x) & 1023];
                uint16_t b = dw_gpu.hv[(size_t)(Y % (512 * S)) * 1024 * S + (X % (1024 * S))];
                if ((a & 0x7FFF) != (b & 0x7FFF)) { if (!bad) { bx = x; by = y; } bad++; }
            }
        if (bad) fprintf(stderr, "[hicheck] quadro %ld: %d pixels diferentes (primeiro em %d,%d)\n", frames, bad, bx, by);
    }
    if (getenv("DW_TRACE_LAST") && frame_limit >= 0 && frames == frame_limit - 1) { extern int dw_gpu_trace; dw_gpu_trace = 1; }
    { extern uint32_t dw_pgxp_frame; dw_pgxp_frame += 2; }   /* idade do cache de geometria precisa */
    {   /* depuracao: DW_SNAP=N grava snap_<quadro>.ppm a cada N quadros */
        static long every = -1, from = 0;   /* DW_SNAP_DE=quadro: so a partir dele */
        if (every < 0) { const char *e = getenv("DW_SNAP"); every = e ? atol(e) : 0; e = getenv("DW_SNAP_DE"); from = e ? atol(e) : 0; }
        if (every > 0 && frames >= from && frames % every == 0) { char nm[64]; snprintf(nm, sizeof nm, "snap_%05ld.ppm", frames); save_ppm(nm); }
    }
    if (getenv("DW_OTDUMP") && frame_limit >= 0 && frames == frame_limit - 2) { extern FILE *dw_ot_dump; dw_ot_dump = fopen(getenv("DW_OTDUMP"), "w"); }
    if (frame_limit >= 0 && frames >= frame_limit) {
        if (ppm_out) save_ppm(ppm_out);
        if (getenv("DW_VRAM_DUMP")) {   /* depuracao: VRAM original inteira em PPM */
            FILE *vf = fopen(getenv("DW_VRAM_DUMP"), "wb");
            if (vf) {
                int vx, vy;
                fprintf(vf, "P6\n1024 512\n255\n");
                for (vy = 0; vy < 512; vy++) for (vx = 0; vx < 1024; vx++) {
                    uint16_t c = dw_gpu.vram[vy][vx];
                    fputc((c & 31) << 3, vf); fputc(((c >> 5) & 31) << 3, vf); fputc(((c >> 10) & 31) << 3, vf);
                }
                fclose(vf);
            }
        }
        if (getenv("DW_HZ_STAT")) { extern int32_t MOD_FPS_TICKS, MOD_FPS_RENDERS; fprintf(stderr, "horizon: %d ticks, %d desenhos em %ld vblanks\n", MOD_FPS_TICKS, MOD_FPS_RENDERS, (long)frames); }
        if (getenv("DW_PGXP_STAT")) { extern long dw_pgxp_cnt[2]; fprintf(stderr, "pgxp: %ld de %ld vertices\n", dw_pgxp_cnt[1], dw_pgxp_cnt[0]); }
        if (getenv("DW_TRACE_LAST")) { extern int dw_gpu_trace; dw_gpu_trace = 0; }
        if (getenv("DW_VRAM_RAW")) {   /* depuracao: VRAM crua (16 bits por pixel) */
            FILE *f = fopen(getenv("DW_VRAM_RAW"), "wb");
            if (f) { fwrite(dw_gpu.vram, 2, 1024 * 512, f); fclose(f); }
        }
        if (getenv("DW_VRAM")) {   /* depuracao: VRAM inteira */
            FILE *f = fopen(getenv("DW_VRAM"), "wb");
            int x, y;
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
        printf("[port] tela: ligada=%d em (%d,%d) %dx%d, primitivas=%u desconhecidas=%u\n", dw_gpu.disp_enabled,
               dw_gpu.disp_x, dw_gpu.disp_y, dw_gpu.disp_w, dw_gpu.disp_h, dw_gpu.prims_drawn, dw_gpu.prims_unknown);
        printf("[port] %ld quadros executados\n", frames);
#if !defined(_WIN32)
        if (getenv("DW_GL_PRESENT")) { extern void dw_gl_present_test(const char *); dw_gl_present_test(getenv("DW_GL_PRESENT")); }
#endif
        exit(0);
    }
    if (dw_debug && frames % 60 == 0) fprintf(stderr, "[port] quadro %ld\n", frames);
}

static uint8_t *read_file(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb");
    uint8_t *b; long sz;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); sz = ftell(f); fseek(f, 0, SEEK_SET);
    b = malloc(sz);
    if (fread(b, 1, sz, f) != (size_t)sz) { fclose(f); free(b); return NULL; }
    fclose(f); *n = (size_t)sz;
    return b;
}

void dw_fatal(const char *msg);   /* fatal_msg.c */
char dw_capture_dir[1024] = "Screenshots";   /* F12 (present.c) */

int main(int argc, char **argv)
{
    static Disc disc;
    uint8_t *exe = NULL;
    size_t exe_n = 0;
    PsxExeInfo info;
    int i, have_disc = 0, cartao_dado = 0;
    static char installed[1024], ini[1024];
    int launcher_done = 0, has_opts = 0, gpu_threads_opt = 0, depuracao = 0, filho = 0;

    if (argc >= 3 && !strcmp(argv[1], "--verify")) { extern int dw_verify_image(const char *); return dw_verify_image(argv[2]); }
    if (argc >= 2 && !strcmp(argv[1], "--export-texts")) {
        /* --export-texts [disc image] [output folder]: writes Translation/dialogues.txt for translators.
           Defaults: DigimonWorld.dat and the Translation folder next to the executable. */
        extern int dw_export_texts(const char *, const char *);
        char img[1024], dir[1024];
        const char *a0 = argv[0], *s1 = strrchr(a0, '/'), *s2 = strrchr(a0, '\\');
        const char *sl = s1 > s2 ? s1 : s2;
        int base = sl ? (int)(sl - a0 + 1) : 0;
        if (argc >= 3) snprintf(img, sizeof img, "%s", argv[2]);
        else snprintf(img, sizeof img, "%.*sDigimonWorld.dat", base, a0);
        if (argc >= 4) snprintf(dir, sizeof dir, "%s", argv[3]);
        else snprintf(dir, sizeof dir, "%.*sTraducao", base, a0);
#ifdef _WIN32
        { extern int _mkdir(const char *); _mkdir(dir); }
#else
        { char c[1100]; snprintf(c, sizeof c, "mkdir -p '%s'", dir); if (system(c)) {} }
#endif
        return dw_export_texts(img, dir);
    }
    if (argc >= 4 && !strcmp(argv[1], "--install")) { extern int dw_install_image(const char *, const char *); return dw_install_image(argv[2], argv[3]); }
    {   /* memory card padrao: Saves/card1.mcd na pasta do executavel (formato .mcd, que os
           emuladores tambem abrem); o cartao antigo, solto na pasta, e movido para la */
        extern void dw_card_set_path(const char *);
        char p[1024], dir[1024], old[1024];
        const char *a0 = argv[0], *s1 = strrchr(a0, '/'), *s2 = strrchr(a0, '\\');
        const char *sl = s1 > s2 ? s1 : s2;
        int base = sl ? (int)(sl - a0 + 1) : 0;
        snprintf(dir, sizeof dir, "%.*sSaves", base, a0);
        snprintf(p, sizeof p, "%s%ccartao1.mcd", dir, sl ? *sl : '/');
        snprintf(old, sizeof old, "%.*scartao1.mcd", base, a0);
#ifdef _WIN32
        _mkdir(dir);
#else
        mkdir(dir, 0755);
#endif
        {
            FILE *fo = fopen(old, "rb"), *fn = fopen(p, "rb");
            if (fo && !fn) { fclose(fo); fo = NULL; rename(old, p); }
            if (fo) fclose(fo);
            if (fn) fclose(fn);
        }
        dw_card_set_path(p);
        if (sl) snprintf(installed, sizeof installed, "%.*sDigimonWorld.dat", (int)(sl - a0 + 1), a0);
        else snprintf(installed, sizeof installed, "DigimonWorld.dat");
    }
    {   /* DigimonWorld.ini na pasta do executavel; as opcoes da linha de comando vem depois */
        snprintf(ini, sizeof ini, "%.*sDigimonWorld.ini", (int)(strlen(installed) - strlen("DigimonWorld.dat")), installed);
        dw_config_load(ini);
        { snprintf(dw_capture_dir, sizeof dw_capture_dir, "%.*sCapturas", (int)(strlen(installed) - strlen("DigimonWorld.dat")), installed); }
        {   /* dialogue translations: <game folder>/Translation/dialogues*.txt (DW_TRADUCAO overrides the folder) */
            extern int dw_text_load(const char *);
            char td[1100];
            const char *ov = getenv("DW_TRADUCAO");
            if (ov) snprintf(td, sizeof td, "%s", ov);
            else snprintf(td, sizeof td, "%.*sTraducao", (int)(strlen(installed) - strlen("DigimonWorld.dat")), installed);
            extern int dw_menu_load(const char *);
            dw_text_load(td);
            dw_menu_load(td);
            { extern int dw_tx_off; dw_tx_off = (dw_cfg.language == 1); }
        }
        { extern int dw_audio_off, dw_cd_enable_movies; dw_audio_off = !dw_cfg.sound; dw_cd_enable_movies = dw_cfg.videos; }
    }
    for (i = 1; i < argc; i++) { if (!strcmp(argv[i], "--record-debug")) depuracao = 1; if (!strcmp(argv[i], "--child")) filho = 1; }
#ifdef _WIN32
    {   /* janela sem console: stdout/stderr vao para DigimonWorld.log, ao lado do executavel
           (log.txt no modo de depuracao) */
        char lp[1100];
        snprintf(lp, sizeof lp, "%.*sDigimonWorld.log", (int)(strlen(installed) - strlen("DigimonWorld.dat")), installed);
        if (!getenv("DW_SEM_LOG")) { freopen(lp, filho ? "a" : "w", stdout); freopen(lp, "a", stderr); }
        setvbuf(stderr, NULL, _IONBF, 0);
    }
#endif
    setvbuf(stdout, NULL, _IONBF, 0);   /* o log sai mesmo se o programa cair */
    windowed = 1;
    fprintf(stderr, "[port] v" DW_VERSAO " iniciando\n");
    if (dw_psx_ram_init()) { fprintf(stderr, "[port] falha ao reservar a memoria do PS1\n"); return 1; }
    { extern void dw_nullpage_install(void); dw_nullpage_install(); }
    for (i = 1; i < argc; i++) if (argv[i][0] == '-' && argv[i][1] == '-') has_opts = 1;
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--frames") && i + 1 < argc) { frame_limit = atol(argv[++i]); windowed = 0; }
        else if (!strcmp(argv[i], "--png") && i + 1 < argc) ppm_out = argv[++i];
        else if (!strcmp(argv[i], "--debug")) dw_debug = 1;
        else if (!strcmp(argv[i], "--record-debug")) { }
        else if (!strcmp(argv[i], "--child")) { }   /* aberto pelo menu inicial, que continua minimizado */
        else if (!strcmp(argv[i], "--lang") && i + 1 < argc) { extern int dw_tx_off; dw_tx_off = !strcmp(argv[++i], "en"); }
        else if (!strcmp(argv[i], "--window")) windowed = 1;
        else if (!strcmp(argv[i], "--threads") && i + 1 < argc) gpu_threads_opt = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--widescreen") && i + 1 < argc) dw_cfg.widescreen = atoi(argv[++i]) != 0;
        else if (!strcmp(argv[i], "--smooth60") && i + 1 < argc) dw_cfg.smooth_60 = atoi(argv[++i]) != 0;
        else if (!strcmp(argv[i], "--precise") && i + 1 < argc) dw_cfg.precise = atoi(argv[++i]) != 0;
        else if (!strcmp(argv[i], "--resolution") && i + 1 < argc) dw_cfg.resolution = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--no-videos")) { extern int dw_cd_enable_movies; dw_cd_enable_movies = 0; }
        else if (!strcmp(argv[i], "--no-sound")) { extern int dw_audio_off; dw_audio_off = 1; }
        else if (!strcmp(argv[i], "--card") && i + 1 < argc) { extern void dw_card_set_path(const char *); dw_card_set_path(argv[++i]); cartao_dado = 1; }
        else if (!strcmp(argv[i], "--record") && i + 1 < argc) {
            rec_out = fopen(argv[++i], "w");
            if (!rec_out) { fprintf(stderr, "nao consegui criar %s\n", argv[i]); return 1; }
            fprintf(stderr, "[port] gravando os controles em %s\n", argv[i]);
        } else if (!strcmp(argv[i], "--replay") && i + 1 < argc) {
            FILE *f = fopen(argv[++i], "r");
            long fr; unsigned b; size_t cap = 0;
            if (!f) { fprintf(stderr, "nao consegui abrir %s\n", argv[i]); return 1; }
            while (fscanf(f, "%ld %X", &fr, &b) == 2) {
                if (rep_n == cap) { cap = cap ? cap * 2 : 1024; rep = realloc(rep, cap * sizeof *rep); }
                rep[rep_n].f = fr; rep[rep_n].b = b; rep_n++;
            }
            fclose(f);
            fprintf(stderr, "[port] reproduzindo %zu mudancas de controle\n", rep_n);
        }
        else if (!strcmp(argv[i], "--sparse") && i + 2 < argc) {
            char p[600];
            if (dw_cd_open_sparse(argv[i + 1], argv[i + 2])) { fprintf(stderr, "listagem invalida\n"); return 1; }
            snprintf(p, sizeof p, "%s/SLUS_010.32", argv[i + 2]);
            exe = read_file(p, &exe_n);
            have_disc = 1; i += 2;
        } else if (!have_disc && argv[i][0] != '-') {
            if (disc_open(&disc, argv[i])) { char m[1200]; snprintf(m, sizeof m, "Nao consegui abrir o disco:\n%s", argv[i]); dw_fatal(m); return 1; }
            dw_cd_attach(&disc);
            exe = psx_read_disc_file(&disc, "SLUS_010.32", &exe_n);
            have_disc = 1;
        }
    }
#ifdef DW_HAVE_SDL3
    if (!have_disc && windowed && !has_opts) {   /* primeira vez: sem DigimonWorld.dat o menu abre direto, pedindo o disco */
        FILE *t = fopen(installed, "rb");
        if (t) fclose(t);
        else {
            extern int dw_launcher_run(const char *, int);
            int lr;
            fprintf(stderr, "[port] jogo ainda nao instalado: abrindo o menu para instalar\n");
            lr = dw_launcher_run(ini, 0);
            if (!lr) return 0;
            if (lr == 2) depuracao = 1;
            launcher_done = 1;
            { extern int dw_audio_off, dw_cd_enable_movies; dw_audio_off = !dw_cfg.sound; dw_cd_enable_movies = dw_cfg.videos && dw_cd_enable_movies; }
        }
    }
#endif
    if (!have_disc) {   /* jogo instalado: DigimonWorld.dat na pasta do executavel */
        if (disc_open(&disc, installed)) {
            dw_fatal("Os dados do jogo (DigimonWorld.dat) nao foram encontrados.\n"
                     "Abra o DigimonWorld.exe sem opcoes para instalar pelo menu, ou passe o caminho\n"
                     "da imagem do disco:\n"
                     "  DigimonWorld.exe \"Digimon World.bin\"");
            return 1;
        }
        dw_cd_attach(&disc);
        exe = psx_read_disc_file(&disc, "SLUS_010.32", &exe_n);
        have_disc = 1;
    }
    if (!exe) { dw_fatal("SLUS_010.32 nao encontrado: o port precisa do disco americano do Digimon World."); return 1; }
    /* o exe original fica carregado numa RAM emulada so para consulta de tabelas da Sony */
    psx_init(&exe_ram);
    if (psx_load_exe(&exe_ram, exe, exe_n, &info)) { fprintf(stderr, "exe invalido\n"); return 1; }
    memcpy(dw_psx_ram, exe_ram.ram, 0x200000);
    dw_libgte_set_exe_ram(dw_psx_ram);
    dw_sys_init();
#ifndef DW_HAVE_SDL3
    windowed = 0;
    if (frame_limit < 0) frame_limit = 600;
#else
    {   /* janela de configuracoes antes do jogo (so quando aberto sem opcoes) */
        extern int dw_launcher_run(const char *, int), dw_launcher_shift(void);
        if (windowed && !has_opts && !launcher_done && (dw_cfg.show_launcher || dw_launcher_shift())) {
            fprintf(stderr, "[port] menu inicial\n");
            {
                int lr = dw_launcher_run(ini, exe != NULL);
                if (!lr) return 0;
                if (lr == 2) depuracao = 1;   /* "Jogar gravando para depuracao" na aba Saves */
            }
            fprintf(stderr, "[port] menu inicial fechado\n");
            { extern int dw_audio_off, dw_cd_enable_movies; dw_audio_off = !dw_cfg.sound; dw_cd_enable_movies = dw_cfg.videos && dw_cd_enable_movies; }
        }
    }
    {
        extern DwConfig dw_cfg;
        if (windowed && dw_present_init("Digimon World (port nativo) v" DW_VERSAO, dw_cfg.window_scale)) { fprintf(stderr, "[port] falha ao abrir a janela\n"); return 1; }
    }
#endif
    if (depuracao) {
        /* jogar gravando para depuracao: controles, log e o save do comeco ficam na pasta
           Debug, dentro da pasta do jogo, para enviar quando algo der errado */
        int base = (int)(strlen(installed) - strlen("DigimonWorld.dat"));
        char sep = base > 0 ? installed[base - 1] : '/';
        char dir[1100], src[1200], dst[1200];
        FILE *fi, *fo;
        snprintf(dir, sizeof dir, "%.*sDepuracao", base, installed);
#ifdef _WIN32
        _mkdir(dir);
#else
        mkdir(dir, 0755);
#endif
        snprintf(src, sizeof src, "%.*sSaves%ccartao1.mcd", base, installed, sep);
        snprintf(dst, sizeof dst, "%s%ccartao1_inicio.mcd", dir, sep);
        if ((fi = fopen(src, "rb")) != NULL) {
            if ((fo = fopen(dst, "wb")) != NULL) {
                char b[8192]; size_t n;
                while ((n = fread(b, 1, sizeof b, fi)) > 0) fwrite(b, 1, n, fo);
                fclose(fo);
            }
            fclose(fi);
        }
        snprintf(dst, sizeof dst, "%s%ccontroles.txt", dir, sep);
        if (!rec_out) rec_out = fopen(dst, "w");
        snprintf(dst, sizeof dst, "%s%clog.txt", dir, sep);
        if (!getenv("DW_SEM_LOG")) {
            fprintf(stderr, "[port] gravando para depuracao em %s\n", dir);
            freopen(dst, "w", stdout);
            freopen(dst, "a", stderr);
            setvbuf(stdout, NULL, _IONBF, 0);
            setvbuf(stderr, NULL, _IONBF, 0);
        }
        fprintf(stderr, "[port] v" DW_VERSAO " gravando para depuracao (inputs.txt: %s)\n", rec_out ? "ok" : "falhou");
        dw_debug = 1;
    }
    dw_vsync_hook = on_vsync;
    printf("[port] iniciando o jogo\n");
    {   /* threads da GPU de alta resolucao: uma por processador (ate 16) */
        extern int dw_cpu_count(void);
        int n = gpu_threads_opt > 0 ? gpu_threads_opt : dw_cpu_count();
        gpu_set_threads(n > 16 ? 16 : n);
    }
    {   /* mods (aba Mods do menu) */
        extern int dw_mod_bonus_super, dw_mod_run, dw_mod_battle_speed;
        dw_mod_bonus_super = dw_cfg.mod_bonus_super;
        dw_mod_run = dw_cfg.mod_run;
        dw_mod_battle_speed = dw_cfg.mod_battle_speed;
        { extern int dw_mod_sprite_npcs; dw_mod_sprite_npcs = dw_cfg.mod_sprite_npcs; }
    }
    {   /* 60 fps do Horizon: o proprio jogo desenha 3 vezes por tick, interpolando camera,
           personagens e ossos */
        extern int32_t MOD_FPS_MODE;
        MOD_FPS_MODE = dw_cfg.smooth_60 ? 2 : 0;
    }
#if !defined(_WIN32)
    if (getenv("DW_GL")) {   /* testes sem janela: OpenGL por software (OSMesa) */
        extern int dw_gl_headless(void);
        if (dw_gl_headless()) fprintf(stderr, "[port] DW_GL: sem OpenGL, desenhando no processador\n");
    }
#endif
    gpu_ws_margin = dw_cfg.widescreen ? 53 : 0;   /* 320 + 2*53 = 426 de largura = 16:9 */
    gpu_set_scale(&dw_gpu, dw_cfg.resolution);
    {
        extern int dw_pgxp_enabled, dw_pgxp_draw;
        dw_pgxp_draw = dw_cfg.precise && dw_cfg.resolution > 1;
        dw_pgxp_enabled = dw_pgxp_draw;
    }
    return dw_game_main();
}

#if !defined(_WIN32)
#include <dlfcn.h>
/* contexto OpenGL 3.3 sem janela (Mesa por software), para testar o desenho na placa */
int dw_gl_headless(void)
{
    extern int ggl_load(void *(*getproc)(const char *));
    void *h = dlopen("libOSMesa.so.8", RTLD_NOW);
    void *(*create)(const int *, void *);
    int (*make)(void *, void *, unsigned, int, int);
    static void *(*gp)(const char *);
    static unsigned char buf[16 * 16 * 4];
    static const int at[] = { 0x22, 0x1908, 0x33, 0x34, 0x36, 3, 0x37, 3, 0 };
    void *ctx;
    if (!h) { fprintf(stderr, "[gl] %s\n", dlerror()); return 1; }
    create = (void *(*)(const int *, void *))dlsym(h, "OSMesaCreateContextAttribs");
    make = (int (*)(void *, void *, unsigned, int, int))dlsym(h, "OSMesaMakeCurrent");
    gp = (void *(*)(const char *))dlsym(h, "OSMesaGetProcAddress");
    if (!create || !make || !gp) return 1;
    ctx = create(at, NULL);
    if (!ctx || !make(ctx, buf, 0x1401, 16, 16)) { fprintf(stderr, "[gl] sem contexto 3.3\n"); return 1; }
    return ggl_load(gp);
}
#endif

#if !defined(_WIN32)
/* teste: mostra a imagem como na janela (1000x500, com faixas) num buffer do OSMesa */
void dw_gl_present_test(const char *path)
{
    extern void ggl_present(const Gpu *g, int ow, int oh, float dx, float dy, float dw, float dh, int linear,
                            const uint32_t *rgba, int rw, int rh);
    extern int ggl_display_size(const Gpu *g, int *w, int *h);
    void *h = dlopen("libOSMesa.so.8", RTLD_NOW);
    void *(*cur)(void) = (void *(*)(void))dlsym(h, "OSMesaGetCurrentContext");
    int (*make)(void *, void *, unsigned, int, int) = (int (*)(void *, void *, unsigned, int, int))dlsym(h, "OSMesaMakeCurrent");
    unsigned char *buf = malloc(1000 * 500 * 4);
    int W = 1000, H = 500, w, hh, y;
    float dw, dh;
    FILE *f;
    if (!make(cur(), buf, 0x1401, W, H)) return;
    if (!ggl_display_size(&dw_gpu, &w, &hh)) {
        uint32_t *px = malloc(1024 * 512 * 4);
        gpu_display_rgba(&dw_gpu, px, 1024, 512, &w, &hh);
        dh = (float)H; dw = dh * 4.0f / 3.0f * gpu_display_aspect / (4.0f / 3.0f);
        ggl_present(&dw_gpu, W, H, (W - dw) / 2, 0, dw, dh, 0, px, w, hh);
    } else {
        dh = (float)H; dw = dh * 4.0f / 3.0f * gpu_display_aspect / (4.0f / 3.0f);
        ggl_present(&dw_gpu, W, H, (W - dw) / 2, 0, dw, dh, 1, NULL, 0, 0);
    }
    {   /* glFinish */
        void *(*gp)(const char *) = (void *(*)(const char *))dlsym(h, "OSMesaGetProcAddress");
        ((void (*)(void))gp("glFinish"))();
    }
    f = fopen(path, "wb");
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (y = H - 1; y >= 0; y--) {   /* OSMesa: linha 0 embaixo */
        int x;
        for (x = 0; x < W; x++) fwrite(&buf[(y * W + x) * 4], 1, 3, f);
    }
    fclose(f);
}
#endif

int dw_mod_bonus_super;   /* mod: Bonus Try com super ajuda (patch 0014) */
int dw_mod_run = 1, dw_mod_battle_speed = 1, dw_mod_sprite_npcs = 1;   /* mods: correr no R1, velocidade da batalha no R2 (patch 0015) */
