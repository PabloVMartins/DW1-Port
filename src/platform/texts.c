/* Text export for translators.
 *
 * Reads the dialogue pages of the player's own game image (\SCN\DG.SCN) and writes
 * them to an editable text file. Nothing from the game is stored in the repository:
 * the file is generated on the player's machine.
 *
 * Page layout in the script (see showTextbox() in the decomp): pairs of bytes per
 * character, plus control codes (names, numbers, line breaks). A page ends with
 * a line break (13, x) followed by a 0 byte. Pages start after the SHOW_TEXTBOX
 * opcode (0x1A) and one operand byte.
 *
 * Output format, one block per distinct page:
 *     #<id> maps=<list>
 *     <original text, one line per box line>
 *     =
 *     <translation, empty until the translator fills it>
 *     (blank line)
 * <id> is the FNV-1a hash of the page bytes, so it is the same on any copy of the game.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../disc/disc.h"
#include "texts.h"

#define MAX_MAPS 223

typedef struct { uint32_t id; int len; uint8_t *raw; int nmaps; uint8_t maps[16]; } Page;

static const struct { uint8_t code; const char *name; } TAGS[] = {
    { 1, "COLOR" }, { 4, "NUM" }, { 5, "NAME_A" }, { 6, "NAME_B" }, { 7, "DIGIMON" }, { 8, "MOVE" },
    { 9, "ITEM" }, { 10, "MONEY" }, { 11, "MERIT" }, { 16, "SHOP" }, { 17, "BGM" },
    { 18, "TOURNAMENT" }, { 19, "WON" }, { 20, "WINS" }, { 21, "LOST" },
};
/* codes whose operand is not a single byte */
static int operand_len(int c) { return c == 3 ? 3 : 1; }
static int is_control(int c)
{
    return (c >= 1 && c <= 21);
}

static const struct { uint16_t sjis; char ascii; } SPECIAL[] = {
    { 0x8140, ' ' }, { 0x8149, '!' }, { 0x8168, '"' }, { 0x8194, '#' }, { 0x8190, '$' }, { 0x8193, '%' },
    { 0x8195, '&' }, { 0x8166, 0 }, { 0x8169, '(' }, { 0x816a, ')' }, { 0x8196, '*' }, { 0x817b, '+' },
    { 0x8143, ',' }, { 0x817c, '-' }, { 0x8142, '.' }, { 0x815e, '/' }, { 0x8146, ':' }, { 0x8147, ';' },
    { 0x8171, '<' }, { 0x8181, '=' }, { 0x8172, '>' }, { 0x8148, '?' }, { 0x8197, '@' }, { 0x816d, '[' },
    { 0x816e, ']' }, { 0x8151, '_' }, { 0x8150, '~' }, { 0x8175, '\'' }, { 0x815c, '-' }, { 0x815d, '-' },
};

static int sjis_to_ascii(unsigned hi, unsigned lo)
{
    unsigned v = hi << 8 | lo;
    int i;
    if (hi == 0x82) {
        if (lo >= 0x4f && lo <= 0x58) return '0' + (lo - 0x4f);
        if (lo >= 0x60 && lo <= 0x79) return 'A' + (lo - 0x60);
        if (lo >= 0x81 && lo <= 0x9a) return 'a' + (lo - 0x81);
    }
    for (i = 0; i < (int)(sizeof SPECIAL / sizeof SPECIAL[0]); i++)
        if (SPECIAL[i].sjis == v && SPECIAL[i].ascii) return SPECIAL[i].ascii;
    return -1;
}

static int valid_pair(unsigned hi, unsigned lo)
{
    if (!((hi >= 0x81 && hi <= 0x9f) || (hi >= 0xe0 && hi <= 0xfc))) return 0;
    return lo >= 0x40 && lo <= 0xfc && lo != 0x7f;
}

/* parses one page at s[p]; returns the end offset or -1 */
static int parse_page(const uint8_t *s, int n, int p)
{
    int q = p, chars = 0;
    while (q < n) {
        int c = s[q++];
        if (c == 0) {
            /* a blank 00 00 pair left inside a few original pages (the game draws nothing after it) */
            if (q < n && s[q] == 0 && chars) { q++; chars++; continue; }
            return -1;
        }
        if (is_control(c)) {
            int k = operand_len(c);
            if (q + k > n) return -1;
            q += k;
            if (c == 13) {
                if (q < n && s[q] == 0) { q += 2; return (q <= n && chars) ? q : -1; }
            }
        } else {
            if (q >= n || !valid_pair(c, s[q])) return -1;
            q++;
            chars++;
        }
    }
    return -1;
}

static uint32_t fnv(const uint8_t *p, int n)
{
    uint32_t h = 2166136261u;
    while (n--) { h ^= *p++; h *= 16777619u; }
    return h;
}

static void put_text(FILE *f, const uint8_t *s, int n)
{
    int q = 0;
    while (q < n) {
        int c = s[q++];
        if (c == 13) {
            int arg = s[q++];
            if (q == n - 2) break; /* last break: the page terminator */
            if (arg) fprintf(f, "{BR:%02X}", arg);
            fputc('\n', f);
        } else if (is_control(c)) {
            int i, k = operand_len(c), named = 0;
            for (i = 0; i < (int)(sizeof TAGS / sizeof TAGS[0]); i++)
                if (TAGS[i].code == c) { fprintf(f, "{%s:", TAGS[i].name); named = 1; }
            if (!named) fprintf(f, "{C%d:", c);
            while (k--) fprintf(f, "%02X", s[q++]);
            fputc('}', f);
        } else {
            int a = sjis_to_ascii(c, s[q]);
            if (a >= 0) fputc(a, f);
            else fprintf(f, "<%02X%02X>", c, s[q]);
            q++;
        }
    }
    fputc('\n', f);
}

static int tr_has(uint32_t id);
int dw_text_load(const char *dir);

/* writes the translation file; only_missing lists just the pages without a translation */
static int write_pages(const char *path, Page *pages, int npages, int total, int only_missing)
{
    FILE *out = fopen(path, "wb");
    int i, k;
    if (!out) { fprintf(stderr, "cannot create %s\n", path); return -1; }
    fprintf(out,
        "# Digimon World - dialogue translation file (generated from your own disc)\n"
        "# Write the translation below each '=' line. Leave it empty to keep the original.\n"
        "# Keep tags like {NAME_A:00} {NUM:01} {MONEY:00}: the game replaces them with names/numbers.\n"
        "# Line breaks are the lines of the text box; keep about the same line length as the original.\n"
        "# Do not edit the '#id' lines. Names of items, Digimon and places are not translated.\n"
        "# %d distinct pages (%d in total)%s\n\n", npages, total, only_missing ? " - this file lists only the pages without a translation" : "");
    for (i = 0; i < npages; i++) {
        if (only_missing && tr_has(pages[i].id)) continue;
        fprintf(out, "#%08X maps=", pages[i].id);
        for (k = 0; k < pages[i].nmaps; k++) fprintf(out, k ? ",%d" : "%d", pages[i].maps[k]);
        fputc('\n', out);
        put_text(out, pages[i].raw, pages[i].len);
        fprintf(out, "=\n\n");
    }
    fclose(out);
    return 0;
}

static Page *g_pages; static int g_np, g_cap, g_total;

/* collects the text pages of one script (map id 0 = common scripts) */
static void scan_script(const uint8_t *s, int n, int m)
{
    int i;
    for (i = 0; i + 2 < n; i++) {
        int e, j;
        uint32_t id;
        if (s[i] != 0x1a) continue;
        e = parse_page(s, n, i + 2);
        if (e < 0) continue;
        g_total++;
        id = fnv(s + i + 2, e - (i + 2));
        for (j = 0; j < g_np; j++) if (g_pages[j].id == id) break;
        if (j == g_np) {
            if (g_np == g_cap) { g_cap = g_cap ? g_cap * 2 : 4096; g_pages = realloc(g_pages, g_cap * sizeof *g_pages); }
            g_pages[j].id = id; g_pages[j].len = e - (i + 2); g_pages[j].nmaps = 0;
            g_pages[j].raw = malloc(g_pages[j].len);
            memcpy(g_pages[j].raw, s + i + 2, g_pages[j].len);
            g_np++;
        }
        if (g_pages[j].nmaps < 16 && (g_pages[j].nmaps == 0 || g_pages[j].maps[g_pages[j].nmaps - 1] != m))
            g_pages[j].maps[g_pages[j].nmaps++] = m;
    }
}

/* reads a whole file of the disc into memory; NULL on error */
static uint8_t *read_disc_file(Disc *d, const char *name, long *size)
{
    DiscFile df;
    FILE *tmp;
    uint8_t *buf;
    if (disc_find(d, name, &df)) return NULL;
    tmp = tmpfile();
    if (!tmp || disc_extract(d, &df, tmp, 0) < 0) { if (tmp) fclose(tmp); return NULL; }
    *size = ftell(tmp);
    buf = malloc(*size);
    rewind(tmp);
    if (fread(buf, 1, *size, tmp) != (size_t)*size) { free(buf); buf = NULL; }
    fclose(tmp);
    return buf;
}

int dw_export_texts(const char *image, const char *outdir)
{
    Disc d;
    uint8_t *buf, *head;
    long size, hsize;
    uint32_t *tab;
    Page *pages;
    int npages, m, i, total;
    char path[1024];

    if (disc_open(&d, image)) { fprintf(stderr, "cannot open %s\n", image); return 1; }
    buf = read_disc_file(&d, "/SCN/DG.SCN", &size);
    head = read_disc_file(&d, "/SCN/MAPHEAD.SCN", &hsize);
    disc_close(&d);
    if (!buf) { fprintf(stderr, "DG.SCN not found or unreadable\n"); return 1; }
    tab = (uint32_t *)buf;

    for (m = 0; m < MAX_MAPS; m++) {
        uint32_t a = tab[m], b = tab[m + 1];
        if (b <= a || b > (uint32_t)size) continue;
        scan_script(buf + a, (int)(b - a), m);
    }
    if (head) scan_script(head, (int)hsize, 0);   /* scripts shared by many maps (Item Keeper, ...) */
    pages = g_pages; npages = g_np; total = g_total;
    free(head);

    snprintf(path, sizeof path, "%s/dialogues.txt", outdir);
    if (write_pages(path, pages, npages, total, 0) < 0) { free(buf); return 1; }
    printf("%d distinct pages written to %s\n", npages, path);
    /* translations already in the folder: also list only the pages they do not cover */
    if (dw_text_load(outdir) > 0) {
        int missing = 0;
        for (i = 0; i < npages; i++) if (!tr_has(pages[i].id)) missing++;
        if (missing) {
            snprintf(path, sizeof path, "%s/dialogues_new.txt", outdir);
            write_pages(path, pages, npages, total, 1);
            printf("%d pages have no translation yet: written to %s\n", missing, path);
        }
    }
    for (i = 0; i < npages; i++) free(pages[i].raw);
    free(pages); free(buf);
    { extern int dw_export_menu_texts(const char *); return dw_export_menu_texts(outdir); }
}

/* ------------------------------------------------------------------------------------
 * Import: loads <folder>/dialogues*.txt and serves translations to the dialogue code.
 * ---------------------------------------------------------------------------------- */
#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#endif

typedef struct { uint32_t id; int len; uint8_t *body; } Tr;
static Tr *tr_tab; static int tr_n, tr_cap;
static FILE *tr_log;
static char tr_log_path[1100];
int dw_tr_hits, dw_tr_loaded;

/* accented letters and extra punctuation: Shift-JIS user area F040+N (see font_extra.h) */
static const char *EXTRA_CHARS[] = {
    "\xC3\xA1", "\xC3\xA9", "\xC3\xB3", "\xC3\xBA", "\xC3\xA0", "\xC3\xA8", "\xC3\xB2", "\xC3\xAD", /* á é ó ú à è ò í */
    "\xC3\xAF", "\xC3\xBC", "\xC3\xB1", "\xC3\xA7", "\xC3\x81", "\xC3\x89", "\xC3\x93", "\xC3\x9A", /* ï ü ñ ç Á É Ó Ú */
    "\xC3\x80", "\xC3\x88", "\xC3\x92", "\xC3\x8D", "\xC3\x8F", "\xC3\x9C", "\xC3\x91", "\xC3\x87", /* À È Ò Í Ï Ü Ñ Ç */
    "\xC2\xBF", "\xC2\xA1", "\xC2\xB7", "\xC2\xAB", "\xC2\xBB", "(", ")", "&", "%", "/",              /* ¿ ¡ · « » ( ) & % / */
    "\xE2\x80\xA6", "[", "]", "#", "*", "~", "@", "\xE2\x80\x93", "\xE2\x80\x94", "\xE2\x99\xAA",     /* … [ ] # * ~ @ – — ♪ */
    "\xC3\xA3", "\xC3\xB5", "\xC3\xA2", "\xC3\xAA", "\xC3\xB4",                                       /* ã õ â ê ô */
    "\xC3\x83", "\xC3\x95", "\xC3\x82", "\xC3\x8A", "\xC3\x94",                                       /* Ã Õ Â Ê Ô */
    "\xC2\xBA",                                                                                       /* º */
};
#define N_EXTRA ((int)(sizeof EXTRA_CHARS / sizeof EXTRA_CHARS[0]))

/* UTF-8 character at p -> Shift-JIS user-area code (F0xx), or 0 when the font has no glyph */
int dw_utf8_to_extra(const unsigned char *p, int *consumed)
{
    int i;
    for (i = 0; i < N_EXTRA; i++) {
        int l = (int)strlen(EXTRA_CHARS[i]);
        if (l > 1 && !strncmp((const char *)p, EXTRA_CHARS[i], l)) {
            int code = 0x40 + i;
            if (code >= 0x7f) code++;
            *consumed = l;
            return 0xf000 | code;
        }
    }
    return 0;
}

static void tr_warn(const char *fmt, const char *a, const char *b)
{
    if (!tr_log) return;
    fprintf(tr_log, fmt, a, b);
    fputc('\n', tr_log);
}

/* encodes one translation (lines joined by '\n') into script bytes; NULL on error */
static uint8_t *tr_encode(const char *txt, const char *id, int *outlen)
{
    uint8_t *o = malloc(strlen(txt) * 3 + 16);
    int n = 0, linestart = 0;
    const unsigned char *p = (const unsigned char *)txt;
    while (*p) {
        int c = *p;
        if (c == '\n') {
            if (n - linestart > 64) { tr_warn("#%s: line too long (limit 32 characters), keeping the original text", id, ""); free(o); return NULL; }
            o[n++] = 13; o[n++] = 0; linestart = n; p++;
        } else if (c == '{') {
            char name[24]; unsigned v; int k = 0, code = -1, i;
            const unsigned char *q = p + 1;
            while (*q && *q != ':' && *q != '}' && k < 20) name[k++] = *q++;
            name[k] = 0;
            if (*q == ':') q++;
            {   /* tag operands: hex bytes, 1 byte for most codes, 3 for code 3 */
                static const struct { const char *n; int c; } T[] = { {"COLOR",1},{"NUM",4},{"NAME_A",5},{"NAME_B",6},{"DIGIMON",7},{"MOVE",8},{"ITEM",9},{"MONEY",10},{"MERIT",11},{"SHOP",16},{"BGM",17},{"TOURNAMENT",18},{"WON",19},{"WINS",20},{"LOST",21} };
                for (i = 0; i < (int)(sizeof T / sizeof T[0]); i++) if (!strcmp(T[i].n, name)) code = T[i].c;
                if (code < 0 && name[0] == 'C' && name[1]) code = atoi(name + 1);
                if (!strcmp(name, "BR")) {   /* {BR:xx}: line break with an explicit argument */
                    sscanf((const char *)q, "%2x", &v);
                    o[n++] = 13; o[n++] = v; linestart = n;
                    while (*q && *q != '}') q++;
                    p = *q ? q + 1 : q; continue;
                }
            }
            if (code < 1 || code > 21) { tr_warn("#%s: unknown tag {%s}, keeping the original text", id, name); free(o); return NULL; }
            o[n++] = code;
            for (i = 0; i < (code == 3 ? 3 : 1); i++) { if (sscanf((const char *)q, "%2x", &v) != 1) { tr_warn("#%s: bad tag {%s}", id, name); free(o); return NULL; } o[n++] = v; q += 2; }
            if (*q != '}') { tr_warn("#%s: bad tag {%s}", id, name); free(o); return NULL; }
            p = q + 1;
        } else if (c == '<' && p[1] && p[5] == '>') {
            unsigned v;
            if (sscanf((const char *)p + 1, "%4x", &v) == 1) { o[n++] = v >> 8; o[n++] = v & 255; p += 6; } else { p++; }
        } else {
            int sj = 0, i;
            if (c >= '0' && c <= '9') sj = 0x824f + c - '0';
            else if (c >= 'A' && c <= 'Z') sj = 0x8260 + c - 'A';
            else if (c >= 'a' && c <= 'z') sj = 0x8281 + c - 'a';
            else if (c == '\'') sj = 0x8175;
            else {
                for (i = 0; i < (int)(sizeof SPECIAL / sizeof SPECIAL[0]); i++)
                    if (SPECIAL[i].ascii == c) { sj = SPECIAL[i].sjis; break; }
                if (!sj) {
                    for (i = 0; i < N_EXTRA; i++) {
                        int l = (int)strlen(EXTRA_CHARS[i]);
                        if (!strncmp((const char *)p, EXTRA_CHARS[i], l)) {
                            int code = 0x40 + i;
                            if (code >= 0x7f) code++;
                            sj = 0xf000 | code; p += l - 1; break;
                        }
                    }
                }
                if (!sj) {
                    char ch[8]; int l = 1;
                    while (p[l] && (p[l] & 0xc0) == 0x80 && l < 4) l++;
                    memcpy(ch, p, l); ch[l] = 0;
                    tr_warn("#%s: character '%s' is not available in the game font; replaced by '?'", id, ch);
                    sj = 0x8148; p += l - 1;
                }
            }
            if (c == ' ') sj = 0x8140;
            o[n++] = sj >> 8; o[n++] = sj & 255; p++;
        }
    }
    if (n - linestart > 64) { tr_warn("#%s: line too long (limit 32 characters), keeping the original text", id, ""); free(o); return NULL; }
    *outlen = n;
    return o;
}

static void tr_add(uint32_t id, uint8_t *body, int len)
{
    int i;
    for (i = 0; i < tr_n; i++) if (tr_tab[i].id == id) { free(tr_tab[i].body); tr_tab[i].body = body; tr_tab[i].len = len; return; }
    if (tr_n == tr_cap) { tr_cap = tr_cap ? tr_cap * 2 : 1024; tr_tab = realloc(tr_tab, tr_cap * sizeof *tr_tab); }
    tr_tab[tr_n].id = id; tr_tab[tr_n].body = body; tr_tab[tr_n].len = len; tr_n++;
}

static int tr_has(uint32_t id)
{
    int i;
    for (i = 0; i < tr_n; i++) if (tr_tab[i].id == id) return 1;
    return 0;
}

/* "#" + 8 hex digits starts a block; other lines starting with '#' are text (game color codes) */
static int is_header(const char *l)
{
    int i;
    if (l[0] != '#') return 0;
    for (i = 1; i <= 8; i++) if (!((l[i] >= '0' && l[i] <= '9') || (l[i] >= 'A' && l[i] <= 'F'))) return 0;
    return l[9] == ' ' || l[9] == 0;
}

static void tr_load_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    char line[1024], id[16] = "", buf[8192];
    int state = 0, any = 0;   /* 0 = outside, 1 = original text, 2 = translation */
    if (!f) return;
    buf[0] = 0;
    for (;;) {
        char *r = fgets(line, sizeof line, f);
        int l;
        if (r) {
            l = (int)strlen(line);
            while (l && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = 0;
            if (!strncmp(line, "\xEF\xBB\xBF", 3)) memmove(line, line + 3, l - 2);
        }
        if (!r || (state == 2 && (is_header(line) || line[0] == 0)) || (state == 1 && is_header(line))) {
            if (state == 2) {
                int bl = (int)strlen(buf);
                while (bl && buf[bl - 1] == '\n') buf[--bl] = 0;
                if (bl) {
                    int len; uint8_t *b = tr_encode(buf, id, &len);
                    if (b) { tr_add((uint32_t)strtoul(id, NULL, 16), b, len); any++; }
                }
                state = 0;
            }
            if (!r) break;
        }
        if (state == 0 && is_header(line)) {
            memcpy(id, line + 1, 8); id[8] = 0; state = 1; buf[0] = 0;
        } else if (state == 1 && line[0] == '=' && line[1] == 0) {
            state = 2; buf[0] = 0;
        } else if (state == 2) {
            if (strlen(buf) + strlen(line) + 2 < sizeof buf) { if (buf[0]) strcat(buf, "\n"); strcat(buf, line); }
        }
    }
    fclose(f);
    if (tr_log) fprintf(tr_log, "%s: %d translations loaded\n", path, any);
}

int dw_text_load(const char *dir)
{
    char path[1100];
#ifdef _WIN32
    WIN32_FIND_DATAA fd;
    HANDLE h;
#else
    DIR *d; struct dirent *e;
#endif
    snprintf(path, sizeof path, "%s/translation_log.txt", dir);
    snprintf(tr_log_path, sizeof tr_log_path, "%s", path);
    tr_log = fopen(path, "w");
#ifdef _WIN32
    snprintf(path, sizeof path, "%s\\dialogues*.txt", dir);
    h = FindFirstFileA(path, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do { snprintf(path, sizeof path, "%s\\%s", dir, fd.cFileName); tr_load_file(path); } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
#else
    d = opendir(dir);
    if (d) {
        while ((e = readdir(d))) {
            int l = (int)strlen(e->d_name);
            if (!strncmp(e->d_name, "dialogues", 9) && l > 4 && !strcmp(e->d_name + l - 4, ".txt")) {
                snprintf(path, sizeof path, "%s/%s", dir, e->d_name); tr_load_file(path);
            }
        }
        closedir(d);
    }
#endif
    if (tr_log) { fprintf(tr_log, "total: %d translated pages\n", tr_n); fclose(tr_log); tr_log = NULL; }
    dw_tr_loaded = tr_n;
    return tr_n;
}


/* Appends pages that are shown without a translation to the log (first time only), so the
   translator can see what is missing. */
static void tr_report(uint32_t id, const uint8_t *page, int e)
{
    static uint32_t seen[512]; static int ns;
    uint32_t key = id ? id : fnv(page, 16);
    int w, k;
    FILE *lf;
    for (w = 0; w < ns; w++) if (seen[w] == key) return;
    if (ns >= 512) return;
    seen[ns++] = key;
    lf = fopen(tr_log_path, "a");
    if (!lf) return;
    if (id) fprintf(lf, "#%08X: shown without translation (no entry in the translation files)\n", id);
    else fprintf(lf, "page not recognised (this text is not in the export); first bytes:");
    if (!id) { for (k = 0; k < 48; k++) fprintf(lf, " %02X", page[k]); fputc('\n', lf); }
    else { put_text(lf, page, e); }
    fclose(lf);
}

/* Called by showTextbox() with the start of a page. Returns the translated page (same
   layout, ending with the original terminator and the byte that follows the page) and the
   length of the original page, or NULL to keep the original. */
int dw_tx_off;   /* 1 = launcher language is English: translations are not applied */

uint8_t *dwTextLookup(const uint8_t *page, int *origLen)
{
    static uint8_t out[4096];
    int e, i, rows_o = 0, rows_t = 0;
    uint32_t id;
    if (!tr_n || dw_tx_off) return NULL;
    e = parse_page(page, 2048, 0);
    if (e < 4) { tr_report(0, page, 0); return NULL; }
    id = fnv(page, e);
    for (i = 0; i < tr_n; i++) if (tr_tab[i].id == id) break;
    if (getenv("DW_TXLOG")) fprintf(stderr, "page %08X %s\n", id, i == tr_n ? "original" : "translated");
    if (i == tr_n) { tr_report(id, page, e); return NULL; }
    {
        int k;
        for (k = 0; k < e - 4; k++) {
            int c = page[k];
            if (c == 13) { rows_o++; k++; }
            else if (c == 3) k += 3;
            else k++;
        }
        for (k = 0; k < tr_tab[i].len; k++) if (tr_tab[i].body[k] == 13) rows_t++;
        if (rows_t > rows_o || tr_tab[i].len + 8 > (int)sizeof out) {
            static uint32_t warned[64]; static int nw; int w;
            for (w = 0; w < nw; w++) if (warned[w] == id) break;
            if (w == nw && nw < 64) {
                FILE *lf = fopen(tr_log_path, "a");
                warned[nw++] = id;
                if (lf) { fprintf(lf, "#%08X: the translation has %d lines but the original has %d; keeping the original text\n", id, rows_t + 1, rows_o + 1); fclose(lf); }
            }
            return NULL;
        }
    }
    memcpy(out, tr_tab[i].body, tr_tab[i].len);
    memcpy(out + tr_tab[i].len, page + e - 4, 4);   /* original terminator: 13, x, 0, y */
    out[tr_tab[i].len + 4] = page[e];                /* the byte that follows the page */
    *origLen = e;
    dw_tr_hits++;
    return out;
}
