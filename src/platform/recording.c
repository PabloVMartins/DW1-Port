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
typedef struct { long f; int k, v; } Change;
typedef struct { long f; char text[200]; } State;   /* also the expectations */
typedef struct { long f; int x, y, w, h, lit, limit; } Black;
typedef struct { long from, to; char text[200]; int done; } Within;
static Pad *pads; static size_t n_pad, i_pad;
static Panel *pans; static size_t n_pan, i_pan;
static Change *chgs; static size_t n_ch, i_ch;
static Action *acts; static size_t n_act, i_act;
static State *sts; static size_t n_st, i_st;
static State *exps; static size_t n_ex, i_ex;
static Black *blks; static size_t n_bl, i_bl;
static Within *wths; static size_t n_wi;
static long end_frame = -1;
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
    { "rare_encounters", &dw_cfg.mod_rare }, { "buy_amounts", &dw_cfg.mod_amounts },
    { "expanded", &dw_cfg.mod_expanded }, { "new_species", &dw_cfg.new_species },
    { "original_text", &dw_tx_off }, { "no_sound", &dw_audio_off }, { "videos", &dw_cd_enable_movies },
    { "resolution", &dw_cfg.resolution },   /* drawing only: accepted, not recorded */
};
enum { NSETS = sizeof sets / sizeof sets[0], NREC = NSETS - 1 };
static int set_last[NREC];

int rec_open(const char *path) { if (out) fclose(out); out = fopen(path, "w"); return out != NULL; }
int rec_is_open(void) { return out != NULL; }
int rec_replaying(void) { return loaded; }

void rec_begin(void)
{
    int i;
    if (!out) return;
    fprintf(out, "# Digimon World native port recording, v%s\n", DW_VERSION);
    for (i = 0; i < NREC; i++) { set_last[i] = *sets[i].v; fprintf(out, "set %s %d\n", sets[i].name, set_last[i]); }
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
    dw_cfg.mod_expanded = dw_cfg.new_species = dw_cfg.mod_rare = dw_cfg.mod_amounts = 0;   /* recordings from before these options do not mention it */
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
            } else if (!strcmp(w, "change")) {
                char nm[24]; Change c;
                if (sscanf(line, "change %ld %23s %d", &c.f, nm, &c.v) == 3)
                    for (k = 0; k < NSETS; k++) if (!strcmp(nm, sets[k].name)) {
                        c.k = k; chgs = grow(chgs, n_ch, sizeof *chgs); chgs[n_ch++] = c; ok = 1;
                    }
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
            } else if (!strcmp(w, "expect")) {
                State s; int at = 0;
                if (sscanf(line, "expect %ld %n", &s.f, &at) >= 1 && at && strchr(line + at, '=')) {
                    snprintf(s.text, sizeof s.text, "%s", line + at);
                    exps = grow(exps, n_ex, sizeof *exps); exps[n_ex++] = s; ok = 1;
                }
            } else if (!strcmp(w, "within")) {
                Within s; int at = 0;
                if (sscanf(line, "within %ld %ld %n", &s.from, &s.to, &at) >= 2 && at && s.from <= s.to && strchr(line + at, '=')) {
                    snprintf(s.text, sizeof s.text, "%s", line + at);
                    s.done = 0;
                    wths = grow(wths, n_wi, sizeof *wths); wths[n_wi++] = s; ok = 1;
                }
            } else if (!strcmp(w, "black") || !strcmp(w, "lit")) {
                Black b;
                b.lit = w[0] == 'l'; b.limit = 8;
                if (sscanf(line, "%*s %ld %d %d %d %d %d", &b.f, &b.x, &b.y, &b.w, &b.h, &b.limit) >= 5) {
                    blks = grow(blks, n_bl, sizeof *blks); blks[n_bl++] = b; ok = 1;
                }
            } else if (!strcmp(w, "end")) ok = sscanf(line, "end %ld", &end_frame) == 1;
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
    extern void dw_settings_apply(void);
    int k, applied = 0;
    while (i_ch < n_ch && chgs[i_ch].f <= frame) {   /* settings changed in the middle of the game */
        const Change *c = &chgs[i_ch++];
        *sets[c->k].v = c->v; applied = 1;
        fprintf(stderr, "[replay] %ld: change %s %d\n", frame, sets[c->k].name, c->v);
    }
    if (applied) dw_settings_apply();
    if (out)
        for (k = 0; k < NREC; k++) if (*sets[k].v != set_last[k]) {
            set_last[k] = *sets[k].v;
            fprintf(out, "change %ld %s %d\n", frame, sets[k].name, set_last[k]); fflush(out);
        }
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
            if (r == 2) end_frame = frame + 1;
            if (r < 0) { bad = 1; fprintf(stderr, "[replay] %ld: unknown action or bad value: %s %d %d\n", frame, a->name, a->a, a->b); }
            else {
                fprintf(stderr, "[replay] %ld: %s %d %d\n", frame, a->name, a->a, a->b);
                if (out) fprintf(out, "do %ld %s %d %d\n", frame, a->name, a->a, a->b);
            }
        }
    }
}

int rec_finished(long frame) { return n_act && i_act == n_act && end_frame >= 0 && frame >= end_frame; }

long rec_end_frame(void) { return end_frame >= 0 ? end_frame : n_st ? sts[n_st - 1].f : -1; }

/* every "name=value" of want must be in the state line */
static int state_has(const char *state, const char *want)
{
    char t[200], *w;
    snprintf(t, sizeof t, "%s", want);
    for (w = strtok(t, " "); w; w = strtok(NULL, " ")) {
        const char *p = state; size_t n = strlen(w); int found = 0;
        while ((p = strstr(p, w)) != NULL) {
            if ((p == state || p[-1] == ' ') && (p[n] == ' ' || !p[n])) { found = 1; break; }
            p += n;
        }
        if (!found) return 0;
    }
    return 1;
}

static void check(int ok, long frame, const char *what, const char *got)
{
    checked++;
    if (ok) return;
    bad = 1;
    fprintf(stderr, "[replay] FAILED at frame %ld: %s\n[replay]   now: %s\n", frame, what, got);
}

static void run_checks(long frame)
{
    extern int dw_screen_lit(int x, int y, int w, int h, int limit, char *got, int n);
    char s[600], what[260];
    size_t k;
    while (i_ex < n_ex && exps[i_ex].f <= frame) {
        const State *e = &exps[i_ex++];
        dwc_state(s, sizeof s);
        dwc_care_state(s + strlen(s), (int)(sizeof s - strlen(s)));
        snprintf(what, sizeof what, "expected %s", e->text);
        check(state_has(s, e->text), frame, what, s);
    }
    for (k = 0; k < n_wi; k++) {   /* true at some frame of the interval is enough */
        Within *t = &wths[k];
        int ok;
        if (t->done || frame < t->from) continue;
        dwc_state(s, sizeof s);
        dwc_care_state(s + strlen(s), (int)(sizeof s - strlen(s)));
        ok = state_has(s, t->text);
        if (!ok && frame < t->to) continue;
        t->done = 1;
        snprintf(what, sizeof what, "expected since frame %ld: %s", t->from, t->text);
        check(ok, frame, what, s);
    }
    while (i_bl < n_bl && blks[i_bl].f <= frame) {
        const Black *b = &blks[i_bl++];
        int lit = dw_screen_lit(b->x, b->y, b->w, b->h, b->limit, s, sizeof s);
        int ok = b->lit ? lit >= 98 : lit == 0;
        snprintf(what, sizeof what, "expected a %s area at %d,%d %dx%d (limit %d)", b->lit ? "lit" : "black", b->x, b->y, b->w, b->h, b->limit);
        check(ok, frame, what, s);
    }
}

uint32_t rec_frame_pad(long frame)
{
    while (i_pad < n_pad && pads[i_pad].f <= frame) cur_pad = pads[i_pad++].b;
    return dwc_mash(frame) ? cur_pad | 0x40 : cur_pad;
}

void rec_frame_end(long frame, uint32_t pad)
{
    if (out && pad != out_pad) { fprintf(out, "%ld %X\n", frame, (unsigned)pad); fflush(out); out_pad = pad; }
    if (out && frame % STATE_EVERY == 0) {
        char s[200];
        dwc_state(s, sizeof s);
        fprintf(out, "state %ld %s\n", frame, s); fflush(out);
    }
    run_checks(frame);
    while (i_st < n_st && sts[i_st].f <= frame) {
        const State *c = &sts[i_st++];
        char s[200];
        if (c->f != frame) continue;
        dwc_state(s, sizeof s);
        checked++;
        if (!state_has(s, c->text) && first_bad < 0) {
            first_bad = frame;
            fprintf(stderr, "[replay] DIVERGED at frame %ld\n[replay]   recorded: %s\n[replay]   now:      %s\n", frame, c->text, s);
        }
    }
}

int rec_finish(void)
{
    size_t k;
    if (!loaded) return 0;
    for (; i_act < n_act; i_act++) { bad = 1; fprintf(stderr, "[replay] action never ran: %s (frame %ld)\n", acts[i_act].name, acts[i_act].f); }
    for (; i_ex < n_ex; i_ex++) { bad = 1; fprintf(stderr, "[replay] check never ran: frame %ld\n", exps[i_ex].f); }
    for (k = 0; k < n_wi; k++) if (!wths[k].done) { bad = 1; fprintf(stderr, "[replay] never happened: %s (frames %ld to %ld)\n", wths[k].text, wths[k].from, wths[k].to); }
    for (; i_bl < n_bl; i_bl++) { bad = 1; fprintf(stderr, "[replay] check never ran: frame %ld\n", blks[i_bl].f); }
    if (first_bad >= 0) { fprintf(stderr, "[replay] RESULT: diverged at frame %ld\n", first_bad); return 3; }
    fprintf(stderr, "[replay] RESULT: %s, %ld checks\n", bad ? "FAILED" : "ok", checked);
    return bad ? 3 : 0;
}
