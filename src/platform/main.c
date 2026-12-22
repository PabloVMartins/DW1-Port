/* dw_port: entry point of the native Digimon World port.
 *
 * Phase 1: opens the disc, reads SYSTEM.CNF, locates the main executable
 * (PS-X EXE) and shows its header. With SDL3 available it also opens a
 * 320x240 window (scaled) that will be the target of the GPU layer.
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../disc/disc.h"
#include "../psx/psx_mem.h"

#ifdef DW_HAVE_SDL3
#include <SDL3/SDL.h>
#endif

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* Reads a whole file from the disc into memory. */
static uint8_t *load_file(Disc *d, const DiscFile *f, size_t *out_size)
{
    FILE *tmp = tmpfile();
    uint8_t *buf;
    long n;

    if (!tmp) return NULL;
    n = disc_extract(d, f, tmp, 0);
    if (n < 0) { fclose(tmp); return NULL; }
    buf = (uint8_t *)malloc((size_t)n + 1);
    if (!buf) { fclose(tmp); return NULL; }
    rewind(tmp);
    if (fread(buf, 1, (size_t)n, tmp) != (size_t)n) { free(buf); fclose(tmp); return NULL; }
    buf[n] = 0;
    fclose(tmp);
    *out_size = (size_t)n;
    return buf;
}

/* "BOOT = cdrom:\SLUS_010.32;1"  ->  "SLUS_010.32" */
static int parse_boot_name(const char *cnf, char *out, size_t outsz)
{
    const char *p = strstr(cnf, "BOOT");
    const char *start;
    size_t k = 0;

    if (!p) return -1;
    p = strchr(p, '=');
    if (!p) return -1;
    p++;
    start = p;
    /* skips to after the last '\' or ':' of the line */
    while (*p && *p != '\r' && *p != '\n') {
        if (*p == '\\' || *p == ':') start = p + 1;
        p++;
    }
    while (*start == ' ' || *start == '\\' || *start == '/') start++;
    while (*start && *start != ';' && *start != '\r' && *start != '\n' && *start != ' ' && k + 1 < outsz)
        out[k++] = *start++;
    out[k] = 0;
    return k ? 0 : -1;
}

int main(int argc, char **argv)
{
    Disc disc;
    DiscFile f;
    uint8_t *cnf, *exe;
    size_t cnf_size, exe_size;
    char boot[64];

    if (argc < 2) {
        fprintf(stderr, "usage: %s <disc.bin|disc.iso>\n", argv[0]);
        return 2;
    }
    if (disc_open(&disc, argv[1]) != 0) {
        fprintf(stderr, "error: disc image not recognized: %s\n", argv[1]);
        return 1;
    }

    if (disc_find(&disc, "/SYSTEM.CNF", &f) != 0) {
        fprintf(stderr, "error: SYSTEM.CNF not found (is it a PS1 disc?)\n");
        return 1;
    }
    cnf = load_file(&disc, &f, &cnf_size);
    if (!cnf) { fprintf(stderr, "error reading SYSTEM.CNF\n"); return 1; }
    printf("--- SYSTEM.CNF ---\n%s\n------------------\n", (const char *)cnf);

    if (parse_boot_name((const char *)cnf, boot, sizeof(boot)) != 0) {
        fprintf(stderr, "error: BOOT line not found\n");
        return 1;
    }
    free(cnf);
    printf("main executable: %s\n", boot);

    {
        char path[80];
        snprintf(path, sizeof(path), "/%s", boot);
        if (disc_find(&disc, path, &f) != 0) {
            fprintf(stderr, "error: %s not found on the disc\n", boot);
            return 1;
        }
    }
    exe = load_file(&disc, &f, &exe_size);
    if (!exe || exe_size < 0x800 || memcmp(exe, "PS-X EXE", 8) != 0) {
        fprintf(stderr, "error: %s is not a valid PS-X EXE\n", boot);
        return 1;
    }
    printf("PS-X EXE: PC=0x%08X GP=0x%08X load=0x%08X size=%u SP=0x%08X\n",
           rd32(exe + 0x10), rd32(exe + 0x14), rd32(exe + 0x18), rd32(exe + 0x1C), rd32(exe + 0x30));
    /* Phase 2: loads the executable and each overlay into the emulated 2 MB RAM */
    {
        PsxMachine m;
        PsxExeInfo info;
        size_t i, n;
        const PsxOverlayDef *t;

        if (psx_init(&m) != 0) { fprintf(stderr, "error: out of memory\n"); return 1; }
        if (psx_load_exe(&m, exe, exe_size, &info) != 0) {
            fprintf(stderr, "error: could not load %s into the emulated RAM\n", boot);
            return 1;
        }
        printf("RAM: executable at 0x%08X..0x%08X\n", info.load_addr, info.load_addr + info.size);
        t = psx_overlay_table(&n);
        for (i = 0; i < n; i++) {
            long sz;
            if (t[i].load_addr == 0) {
                printf("overlay %-5s unknown address (not loaded yet)\n", t[i].name);
                continue;
            }
            /* each overlay is tested in an overlay-free RAM: copies only the region */
            sz = psx_load_overlay(&m, &disc, &t[i]);
            if (sz < 0)
                printf("overlay %-5s FAILED (does not fit in RAM or file missing)\n", t[i].name);
            else
                printf("overlay %-5s 0x%08X..0x%08X (%ld bytes)%s\n", t[i].name, t[i].load_addr,
                       t[i].load_addr + (uint32_t)sz,
                       sz,
                       t[i].load_addr + (uint32_t)sz > info.load_addr ? "  [invade a area do executavel!]" : "");
        }
        psx_free(&m);
    }
    free(exe);

#ifdef DW_HAVE_SDL3
    {
        SDL_Window *win;
        SDL_Renderer *ren;
        int running = 1;

        if (!SDL_Init(SDL_INIT_VIDEO)) {
            fprintf(stderr, "SDL_Init falhou: %s\n", SDL_GetError());
            return 1;
        }
        win = SDL_CreateWindow("Digimon World (port)", 960, 720, SDL_WINDOW_RESIZABLE);
        ren = win ? SDL_CreateRenderer(win, NULL) : NULL;
        if (!win || !ren) {
            fprintf(stderr, "error creating the window: %s\n", SDL_GetError());
            return 1;
        }
        SDL_SetRenderLogicalPresentation(ren, 320, 240, SDL_LOGICAL_PRESENTATION_LETTERBOX);
        while (running) {
            SDL_Event e;
            while (SDL_PollEvent(&e))
                if (e.type == SDL_EVENT_QUIT) running = 0;
            SDL_SetRenderDrawColor(ren, 16, 24, 64, 255);
            SDL_RenderClear(ren);
            SDL_RenderPresent(ren);
        }
        SDL_DestroyRenderer(ren);
        SDL_DestroyWindow(win);
        SDL_Quit();
    }
#else
    printf("(built without SDL3: window disabled)\n");
#endif
    disc_close(&disc);
    return 0;
}
