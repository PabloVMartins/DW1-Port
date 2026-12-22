/* Translation of menus and descriptions (strings compiled into the game).
 *
 * The game draws all of these through drawString(); the port replaces the string by its
 * translation at that point, looking it up by the exact text of the original. The list of
 * strings that can be translated is generated at build time (tools/gen_menu_strings.py);
 * the text is only written out on the player's machine by `--export-texts`
 * (<folder>/menus.txt). Translations are read from <folder>/menus*.txt.
 *
 * File format, one block per string:
 *     #<id> block=<group> len=<size of the original>
 *     <original text; <XXXX> is a two-byte symbol of the game font>
 *     =
 *     <translation>
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#endif
#include "texts.h"

typedef struct { const char *block; const char *text; } DwMenuString;
extern const DwMenuString dw_menu_strings[];

static uint32_t fnv(const uint8_t *p, int n)
{
    uint32_t h = 2166136261u;
    while (n--) { h ^= *p++; h *= 16777619u; }
    return h;
}

/* Strings that hold several labels side by side, drawn once and then cut into pieces at fixed
   pixel positions by the menu code. Each label of the translation is drawn at the position the
   original label had, and must not be wider than the room up to the next label.
   '|' marks where a label starts; jp_cells is the size of the original (Japanese) text in 12 px cells. */
typedef struct { const char *split; int jp_cells; } Comp;
static const Comp COMPS[] = {
    { "Status  |Tech", 11 },
    { "      |Disc.      |Life  |Vir. |HP|MP|night", 21 },
    { "sunup  |day      |groggy|sleepy |sunset ", 20 },
    { "Techset|Final  |Techs", 13 },
    { "help     |\201\240", 10 },
    { "S      |L      |W      |A", 12 },
    { "Battle|Record |Wins |Losses |Percentage", 15 },
    { "Player   |Chart    |Med. |Card |Fish", 18 },
    { "Medals Chart   |\201\242\201\176 Select  |Cancel", 20 },
    { "Name|Level           |Raised", 19 },
    { "Bits                |Time", 19 },
    { "Items          |Medals", 14 },
    { "Card List|\201\242Select   |\201\176Cancel", 19 },
    { "\201\242Select   |\201\176Cancel", 19 },
    { "Tree |Fresh|Training               |\201\242Select", 19 },
    { "Rookie|Champion", 14 },
    { "Year|Day", 2 },
    { "Start Game|Explain Game", 15 },   /* curling start menu: two rows cut from one string at 83 px */
};
#define N_COMPS ((int)(sizeof COMPS / sizeof COMPS[0]))
#define MAX_GROUPS 8
typedef struct { uint32_t id; int n; int start[MAX_GROUPS]; int width[MAX_GROUPS]; char orig[96]; } CompInfo;
static CompInfo comp_info[N_COMPS];
static int comp_ready;

extern int dwStringWidth(const char *s);

static void comps_init(void)
{
    int c;
    if (comp_ready) return;
    comp_ready = 1;
    for (c = 0; c < N_COMPS; c++) {
        CompInfo *ci = &comp_info[c];
        const char *p;
        int n = 1, o = 0, k, total, jp_total;
        ci->start[0] = 0;
        for (p = COMPS[c].split; *p; p++) {
            if (*p == '|') {
                ci->orig[o] = 0;
                if (n < MAX_GROUPS) ci->start[n++] = dwStringWidth(ci->orig);
            } else {
                ci->orig[o++] = *p;
            }
        }
        ci->orig[o] = 0;
        ci->n = n;
        ci->id = fnv((const uint8_t *)ci->orig, o);
        total = dwStringWidth(ci->orig);
        jp_total = COMPS[c].jp_cells * 12;
        for (k = 0; k < n; k++) {
            int end = k + 1 < n ? ci->start[k + 1] : (jp_total > total ? jp_total : total);
            ci->width[k] = end - ci->start[k];
        }
    }
}

static const CompInfo *comp_by_id(uint32_t id)
{
    int c;
    comps_init();
    for (c = 0; c < N_COMPS; c++) if (comp_info[c].id == id) return &comp_info[c];
    return NULL;
}

typedef struct { uint32_t id; uint8_t *text; const CompInfo *comp; } MTr;
static MTr *m_tab; static int m_n, m_cap;
static FILE *m_log;
static char m_log_path[1100];

/* a grid string: columns of labels laid side by side, so the length must not change */
/* accented letters and punctuation drawn from the Shift-JIS user area (see texts.c) */
extern int dw_utf8_to_extra(const unsigned char *p, int *consumed);

static uint8_t *menu_encode(const char *txt, const char *id, int *outlen)
{
    uint8_t *o = malloc(strlen(txt) * 2 + 4);
    const unsigned char *p = (const unsigned char *)txt;
    int n = 0;
    while (*p) {
        if (*p == '<' && strlen((const char *)p) >= 6 && p[5] == '>') {
            unsigned v;
            if (sscanf((const char *)p + 1, "%4x", &v) == 1) { o[n++] = v >> 8; o[n++] = v & 255; p += 6; continue; }
        }
        if (*p < 0x80) { o[n++] = *p++; continue; }
        {
            int used = 0, code = dw_utf8_to_extra(p, &used);
            if (code) { o[n++] = code >> 8; o[n++] = code & 255; p += used; }
            else {
                int l = 1;
                if (m_log) fprintf(m_log, "#%s: a character is not available in the game font; replaced by '?'\n", id);
                while (p[l] && (p[l] & 0xc0) == 0x80) l++;
                o[n++] = '?'; p += l;
            }
        }
    }
    o[n] = 0;
    *outlen = n;
    return o;
}

/* "#" + 8 hex digits starts a block; other lines starting with '#' are text (game color codes) */
static int is_header(const char *l)
{
    int i;
    if (l[0] != '#') return 0;
    for (i = 1; i <= 8; i++) if (!((l[i] >= '0' && l[i] <= '9') || (l[i] >= 'A' && l[i] <= 'F'))) return 0;
    return l[9] == ' ' || l[9] == 0;
}

static void m_add(uint32_t id, uint8_t *t, const CompInfo *ci)
{
    int i;
    for (i = 0; i < m_n; i++) if (m_tab[i].id == id) { free(m_tab[i].text); m_tab[i].text = t; m_tab[i].comp = ci; return; }
    if (m_n == m_cap) { m_cap = m_cap ? m_cap * 2 : 256; m_tab = realloc(m_tab, m_cap * sizeof *m_tab); }
    m_tab[m_n].id = id; m_tab[m_n].text = t; m_tab[m_n].comp = ci; m_n++;
}

/* the original text of the string with this id, from the table generated at build time */
static const char *orig_by_id(uint32_t id)
{
    int i;
    for (i = 0; dw_menu_strings[i].block; i++) {
        const char *t = dw_menu_strings[i].text;
        if (fnv((const uint8_t *)t, (int)strlen(t)) == id) return t;
    }
    return NULL;
}

/* width in px of the first n bytes of an encoded string */
static int dwStringWidth_n(const uint8_t *b, int n)
{
    char tmp[512];
    if (n > 500) n = 500;
    memcpy(tmp, b, n); tmp[n] = 0;
    return dwStringWidth(tmp);
}

/* encodes a translation for the string with this id; returns NULL (and logs why) when it cannot be used */
static uint8_t *build_translation(uint32_t id, const char *idtxt, const char *txt, const CompInfo **comp_out)
{
    const CompInfo *ci = comp_by_id(id);
    const char *orig = orig_by_id(id);
    int len;
    uint8_t *b;
    *comp_out = NULL;
    if (!orig) { if (m_log) fprintf(m_log, "#%s: unknown id (is the file from another version?)\n", idtxt); return NULL; }
    if (ci) {
        /* labels separated by '|', each drawn at the pixel position of the original label */
        char *copy = strdup(txt), *part, *save;
        uint8_t *out = malloc(strlen(txt) * 2 + 2 * MAX_GROUPS + 4);
        int g = 0, o = 0, ok = 1;
        for (part = copy; ; part = save) {
            char *bar = strchr(part, '|');
            uint8_t *eb; int el, w;
            if (bar) { *bar = 0; save = bar + 1; } else save = NULL;
            if (g >= ci->n) { ok = 0; break; }
            eb = menu_encode(part, idtxt, &el);
            w = dwStringWidth((const char *)eb);
            if (w > ci->width[g]) {
                if (m_log) fprintf(m_log, "#%s: label %d (\"%s\") is %d px wide but only %d px are available; keeping the original text\n", idtxt, g + 1, part, w, ci->width[g]);
                ok = 0; free(eb); break;
            }
            out[o++] = 1; out[o++] = (uint8_t)g;
            memcpy(out + o, eb, el); o += el; free(eb);
            g++;
            if (!save) break;
        }
        if (ok && g != ci->n) {
            if (m_log) fprintf(m_log, "#%s: this string has %d labels separated by '|' and your translation has %d; keeping the original text\n", idtxt, ci->n, g);
            ok = 0;
        }
        free(copy);
        if (!ok) { free(out); return NULL; }
        out[o] = 0;
        *comp_out = ci;
        return out;
    }
    b = menu_encode(txt, idtxt, &len);
    {
        int wo = dwStringWidth(orig), wt = dwStringWidth((const char *)b);
        size_t lo = strlen(orig);
        if (lo && orig[lo - 1] >= '0' && orig[lo - 1] <= '9' && len > 1 && b[len - 1] == (uint8_t)orig[lo - 1]) {
            /* a number that the game draws over the end of the text: pin it to the pixel where the original had it */
            char *pre = malloc(lo);
            memcpy(pre, orig, lo - 1); pre[lo - 1] = 0;
            int pos = dwStringWidth(pre);
            free(pre);
            if (pos > 0 && pos < 256 && dwStringWidth_n(b, len - 1) <= pos) {
                b = realloc(b, len + 3);
                b[len] = b[len - 1]; b[len + 1] = 0;
                b[len - 1] = 1;
                memmove(b + len, b + len - 1, 0);
                /* layout: text, 0x01, 0x80|pos, digit */
                b[len - 1] = 1; b[len] = (uint8_t)(0x80 | (pos / 2)); b[len + 1] = orig[lo - 1]; b[len + 2] = 0;
                wt = wo;
                if (m_log) fprintf(m_log, "#%s: trailing number pinned at x=%d px\n", idtxt, pos);
            }
        }
        if (wt > wo + (getenv("DW_TXSTRICT") ? 0 : 8) && m_log) fprintf(m_log, "#%s: the translation is %d px wide and the original %d px; it may be cut off or run over its neighbours\n", idtxt, wt, wo);
    }
    return b;
}

static void m_load_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    char line[1024], id[16] = "", buf[2048];
    int state = 0, any = 0;
    if (!f) return;
    for (;;) {
        char *r = fgets(line, sizeof line, f);
        int l;
        if (r) {
            l = (int)strlen(line);
            while (l && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = 0;
            if (!strncmp(line, "\xEF\xBB\xBF", 3)) memmove(line, line + 3, l - 2);
        }
        if (!r || (state == 2 && (is_header(line) || line[0] == 0)) || (state == 1 && is_header(line))) {
            if (state == 2 && buf[0]) {
                const CompInfo *ci;
                uint32_t nid = (uint32_t)strtoul(id, NULL, 16);
                uint8_t *b = build_translation(nid, id, buf, &ci);
                if (b) { m_add(nid, b, ci); any++; }
            }
            state = 0;
            if (!r) break;
        }
        if (state == 0 && is_header(line)) {
            memcpy(id, line + 1, 8); id[8] = 0; state = 1; buf[0] = 0;
        } else if (state == 1 && line[0] == '=' && line[1] == 0) {
            state = 2; buf[0] = 0;
        } else if (state == 2) {
            if (strlen(buf) + strlen(line) + 2 < sizeof buf) { if (buf[0]) strcat(buf, " "); strcat(buf, line); }
        }
    }
    fclose(f);
    if (m_log) fprintf(m_log, "%s: %d translations loaded\n", path, any);
}

int dw_menu_load(const char *dir)
{
    char path[1100];
#ifdef _WIN32
    WIN32_FIND_DATAA fd; HANDLE h;
#else
    DIR *d; struct dirent *e;
#endif
    snprintf(m_log_path, sizeof m_log_path, "%s/translation_log.txt", dir);
    m_log = fopen(m_log_path, "a");
#ifdef _WIN32
    snprintf(path, sizeof path, "%s\\menus*.txt", dir);
    h = FindFirstFileA(path, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do { snprintf(path, sizeof path, "%s\\%s", dir, fd.cFileName); m_load_file(path); } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
#else
    d = opendir(dir);
    if (d) {
        while ((e = readdir(d))) {
            int l = (int)strlen(e->d_name);
            if (!strncmp(e->d_name, "menus", 5) && l > 4 && !strcmp(e->d_name + l - 4, ".txt")) {
                snprintf(path, sizeof path, "%s/%s", dir, e->d_name); m_load_file(path);
            }
        }
        closedir(d);
    }
#endif
    if (m_log) { fprintf(m_log, "total: %d translated menu strings\n", m_n); fclose(m_log); m_log = NULL; }
    return m_n;
}

static const CompInfo *cur_comp;

/* Called by drawString() with the text to draw. Returns the translation or the same pointer. */
extern int dw_tx_off;

const char *dwMenuLookup(const char *s)
{
    uint32_t id;
    int i, n;
    if (!m_n || dw_tx_off) return s;
    n = (int)strlen(s);
    if (n == 0 || n > 200) return s;
    id = fnv((const uint8_t *)s, n);
    for (i = 0; i < m_n; i++) if (m_tab[i].id == id) { cur_comp = m_tab[i].comp; return (const char *)m_tab[i].text; }
    return s;
}

/* pixel position where label k of the string being drawn starts */
int dwMenuSegX(int k)
{
    if (k >= 0x80) return (k - 0x80) * 2;   /* absolute pixel position, 2 px units (end-of-string numbers) */
    return cur_comp && k >= 0 && k < cur_comp->n ? cur_comp->start[k] : 0;
}

static void put_orig(FILE *f, const char *s)
{
    for (; *s; s++) {
        unsigned char c = *s;
        if (c < 0x80) fputc(c, f);
        else if (s[1]) { fprintf(f, "<%02X%02X>", c, (unsigned char)s[1]); s++; }
        else fprintf(f, "<%02X>", c);
    }
}

/* the original with '|' where each label of a column layout starts */
static void put_orig_groups(FILE *f, const char *s, const CompInfo *ci)
{
    int k = 1, w = 0;
    char piece[2];
    for (; *s; s++) {
        unsigned char c = *s;
        if (k < ci->n && w == ci->start[k]) { fputc('|', f); k++; }
        if (c < 0x80) { fputc(c, f); piece[0] = c; piece[1] = 0; w += dwStringWidth(piece); }
        else if (s[1]) { char two[3] = { (char)c, s[1], 0 }; fprintf(f, "<%02X%02X>", c, (unsigned char)s[1]); w += dwStringWidth(two); s++; }
    }
}

/* writes <dir>/menus.txt (and menus_new.txt with the strings not translated yet) */
int dw_export_menu_texts(const char *dir)
{
    char path[1100];
    int pass, i, count = 0;
    comps_init();
    dw_menu_load(dir);   /* existing translations, to compute the "new" file */
    for (pass = 0; pass < 2; pass++) {
        FILE *f;
        int written = 0;
        snprintf(path, sizeof path, pass ? "%s/menus_new.txt" : "%s/menus.txt", dir);
        f = fopen(path, "wb");
        if (!f) return 1;
        fprintf(f,
            "# Digimon World - menu and description translation file (generated from your own game)\n"
            "# Write the translation below each '=' line. Leave it empty to keep the original.\n"
            "# Names of items, Digimon, moves and places are not included.\n"
            "# '<81A2>' and similar are symbols of the game font (buttons): copy them as they are.\n"
            "# Codes like #C1, #R and #W are colors and pauses of the game: keep them where they are.\n"
            "# One line per string. Strings with 'labels=' hold several labels side by side (tabs, column\n"
            "# headings): the original is shown with '|' before each label. Write the same number of labels\n"
            "# separated by '|'. 'room=' gives the width available to each label in pixels; an average\n"
            "# letter is 8 px wide (capitals 12, i and l 4). A label that is too wide is rejected.\n"
            "# Strings that end with a number: keep the number at the end.\n"
            "# Do not edit the '#id' lines.\n\n");
        for (i = 0; dw_menu_strings[i].block; i++) {
            const char *t = dw_menu_strings[i].text;
            uint32_t id = fnv((const uint8_t *)t, (int)strlen(t));
            int j, dup = 0, have = 0;
            const CompInfo *ci = comp_by_id(id);
            for (j = 0; j < i; j++) if (fnv((const uint8_t *)dw_menu_strings[j].text, (int)strlen(dw_menu_strings[j].text)) == id) { dup = 1; break; }
            if (dup) continue;
            for (j = 0; j < m_n; j++) if (m_tab[j].id == id) have = 1;
            if (pass && have) continue;
            fprintf(f, "#%08X block=%s", id, dw_menu_strings[i].block);
            if (ci) {
                int k;
                fprintf(f, " labels=%d room=", ci->n);
                for (k = 0; k < ci->n; k++) fprintf(f, k ? ",%d" : "%d", ci->width[k]);
                fputc('\n', f);
                put_orig_groups(f, t, ci);
            } else {
                fprintf(f, " px=%d\n", dwStringWidth(t));
                put_orig(f, t);
            }
            fprintf(f, "\n=\n\n");
            written++;
        }
        fclose(f);
        if (!pass) count = written;
        if (pass && written == 0) remove(path);
    }
    printf("%d menu/description strings written to %s/menus.txt\n", count, dir);
    return 0;
}
