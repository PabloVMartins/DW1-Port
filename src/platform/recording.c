/* Recordings and test scenarios. See recording.h and docs/RECORDINGS.md. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"
#include "recording.h"
#include "test_panel.h"
#include "version.h"

enum { STATE_EVERY = 60 };

extern int dw_tx_off, dw_audio_off, dw_cd_enable_movies;

/* ---- recording ---- */
static FILE *out;
static long now;                 /* current frame */
static uint32_t out_pad;

/* ---- replay ---- */
typedef struct { long f; uint32_t b; } Pad;
typedef struct { long f; char kind; int v[4]; } Panel;
typedef struct { long f; char name[24]; int a, b; } Action;
typedef struct { long f; char text[160]; } State;
static Pad *pads; static size_t n_pad, i_pad;
static Panel *pans; static size_t n_pan, i_pan;
static Action *acts; static size_t n_act, i_act;
static State *sts; static size_t n_st, i_st;
static uint32_t cur_pad;
static int loaded, in_action, bad;
static long checked, first_bad = -1;

static void *grow(void *p, size_t n, size_t sz)
{
    if (n & (n - 1)) return p;               /* grows at 0, 1, 2, 4, 8... entries */
    p = realloc(p, (n ? n * 2 : 1) * sz);
    if (!p) { fprintf(stderr, "[replay] out of memory\n"); exit(1); }
    return p;
}

/* the settings that change what the game does (drawing-only settings stay out) */
static struct { const char *name; int *v; } sets[] = {
    { "smooth_60", &dw_cfg.smooth_60 }, { "widescreen", &dw_cfg.widescreen },
    { "bonus_super", &dw_cfg.mod_bonus_super }, { "run", &dw_cfg.mod_run },
    { "battle_speed", &dw_cfg.mod_battle_speed }, { "digimon_3d", &dw_cfg.mod_sprite_npcs },
    { "original_text", &dw_tx_off }, { "no_sound", &dw_audio_off }, { "videos", &dw_cd_enable_movies },
};
enum { NSETS = sizeof sets / sizeof sets[0] };

int rec_open(const char *path) { if (out) fclose(out); out = fopen(path, "w"); return out != NULL; }
int rec_is_open(void) { return out != NULL; }
int rec_replaying(void) { return loaded; }

void rec_begin(void)
{
    int i;
    if (!out) return;
    fprintf(out, "# Digimon World native port recording, v%s\n", DW_VERSION);
    for (i = 0; i < NSETS; i++) fprintf(out, "set %s %d\n", sets[i].name, *sets[i].v);
    fflush(out);
}

void rec_panel(char kind, int g, int i, int a, int b)
{
    if (!out || in_action) return;           /* a scenario action is written as itself, not as panel changes */
    fprintf(out, "panel %ld %c %d %d %d %d\n", now, kind, g, i, a, b);
    fflush(out);
}

int rec_load(const char *path)
{
    FILE *f = fopen(path, "r");
    char line[256];
    int ln = 0;
    if (!f) return 0;
    while (fgets(line, sizeof line, f)) {
        char w[24]; int k, ok = 0;
        ln++;
        line[strcspn(line, "\r\n")] = 0;
        if (!line[strspn(line, " \t")] || line[0] == '#') continue;
        if (line[0] >= '0' && line[0] <= '9') {
            long fr; unsigned b;
            if (sscanf(line, "%ld %X", &fr, &b) == 2) {
                pads = grow(pads, n_pad, sizeof *pads);
                pads[n_pad].f = fr; pads[n_pad++].b = b; ok = 1;
            }
        } else if (sscanf(line, "%23s", w) == 1) {
            if (!strcmp(w, "set")) {
                char nm[24]; int v;
                if (sscanf(line, "set %23s %d", nm, &v) == 2)
                    for (k = 0; k < NSETS; k++) if (!strcmp(nm, sets[k].name)) { *sets[k].v = v; ok = 1; }
            } else if (!strcmp(w, "panel")) {
                Panel p;
                if (sscanf(line, "panel %ld %c %d %d %d %d", &p.f, &p.kind, &p.v[0], &p.v[1], &p.v[2], &p.v[3]) == 6) {
                    pans = grow(pans, n_pan, sizeof *pans); pans[n_pan++] = p; ok = 1;
                }
            } else if (!strcmp(w, "do")) {
                Action a; a.a = a.b = 0;
                if (sscanf(line, "do %ld %23s %d %d", &a.f, a.name, &a.a, &a.b) >= 2) {
                    acts = grow(acts, n_act, sizeof *acts); acts[n_act++] = a; ok = 1;
                }
            } else if (!strcmp(w, "state")) {
                State s; int at = 0;
                if (sscanf(line, "state %ld %n", &s.f, &at) >= 1 && at) {
                    snprintf(s.text, sizeof s.text, "%s", line + at);
                    sts = grow(sts, n_st, sizeof *sts); sts[n_st++] = s; ok = 1;
                }
            }
        }
        if (!ok) { fprintf(stderr, "[replay] %s:%d: not understood: %s\n", path, ln, line); fclose(f); return 0; }
    }
    fclose(f);
    loaded = 1;
    fprintf(stderr, "[replay] %s: %zu control changes, %zu panel actions, %zu scenario actions, %zu checkpoints\n",
            path, n_pad, n_pan, n_act, n_st);
    return 1;
}

int rec_card_copy(const char *src, const char *replay_path)
{
    extern void dw_card_set_path(const char *);
    char dst[1100], b[4096];
    FILE *fi, *fo; size_t n; int ok = 1;
    snprintf(dst, sizeof dst, "%s.card.mcd", replay_path);
    remove(dst);                             /* no source card: the replay starts with a new one */
    if ((fi = fopen(src, "rb")) != NULL) {
        if ((fo = fopen(dst, "wb")) == NULL) { fclose(fi); return 0; }
        while ((n = fread(b, 1, sizeof b, fi)) > 0) if (fwrite(b, 1, n, fo) != n) ok = 0;
        if (fclose(fo)) ok = 0;
        fclose(fi);
    }
    dw_card_set_path(dst);
    return ok;
}

void rec_frame_start(long frame) { now = frame; }

void rec_frame_actions(long frame)
{
    while (i_pan < n_pan && pans[i_pan].f <= frame) {
        const Panel *p = &pans[i_pan++];
        if (p->kind == 'a') dwc_adjust(p->v[0], p->v[1], p->v[2], p->v[3]);
        else if (p->kind == 'n') dwc_num_set(p->v[0], p->v[1], p->v[2]);
        else if (p->kind == 'c') dwc_choice_set(p->v[0], p->v[1], p->v[2]);
        fprintf(stderr, "[replay] %ld: panel %c %d %d %d %d\n", frame, p->kind, p->v[0], p->v[1], p->v[2], p->v[3]);
    }
    if (i_act < n_act && acts[i_act].f <= frame) {   /* in order; each one waits until the game can take it */
        const Action *a = &acts[i_act];
        int r;
        in_action = 1; r = dwc_command(a->name, a->a, a->b); in_action = 0;
        if (r) {
            i_act++;
            if (r < 0) { bad = 1; fprintf(stderr, "[replay] %ld: unknown action or bad value: %s %d %d\n", frame, a->name, a->a, a->b); }
            else {
                fprintf(stderr, "[replay] %ld: %s %d %d\n", frame, a->name, a->a, a->b);
                if (out) fprintf(out, "do %ld %s %d %d\n", frame, a->name, a->a, a->b);
            }
        }
    }
}

uint32_t rec_frame_pad(long frame)
{
    while (i_pad < n_pad && pads[i_pad].f <= frame) cur_pad = pads[i_pad++].b;
    return cur_pad;
}

void rec_frame_end(long frame, uint32_t pad)
{
    if (out && pad != out_pad) { fprintf(out, "%ld %X\n", frame, (unsigned)pad); fflush(out); out_pad = pad; }
    if (out && frame % STATE_EVERY == 0) {
        char s[160];
        dwc_state(s, sizeof s);
        fprintf(out, "state %ld %s\n", frame, s); fflush(out);
    }
    while (i_st < n_st && sts[i_st].f <= frame) {
        const State *c = &sts[i_st++];
        char s[160];
        if (c->f != frame) continue;
        dwc_state(s, sizeof s);
        checked++;
        if (strcmp(s, c->text) && first_bad < 0) {
            first_bad = frame;
            fprintf(stderr, "[replay] DIVERGED at frame %ld\n[replay]   recorded: %s\n[replay]   now:      %s\n", frame, c->text, s);
        }
    }
}

int rec_finish(void)
{
    if (!loaded) return 0;
    for (; i_act < n_act; i_act++) { bad = 1; fprintf(stderr, "[replay] action never ran: %s (frame %ld)\n", acts[i_act].name, acts[i_act].f); }
    if (first_bad >= 0) { fprintf(stderr, "[replay] RESULT: diverged at frame %ld\n", first_bad); return 3; }
    fprintf(stderr, "[replay] RESULT: %s, %ld checkpoints matched\n", bad ? "FAILED" : "ok", checked);
    return bad ? 3 : 0;
}
