/* Translation of menus and descriptions (strings compiled into the game).
 *
 * The game draws all of these through drawString(); the port replaces the string by its
 * translation at that point, looking it up by the exact text of the original. The list of
 * strings that can be translated is generated at build time (tools/gen_menu_strings.py);
 * the text is only written out on the player's machine by `--exportar-textos`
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
#include "textos.h"

typedef struct { const char *block; const char *text; } DwMenuString;
extern const DwMenuString dw_menu_strings[];

typedef struct { uint32_t id; int fixed; int origlen; uint8_t *text; } MTr;
static MTr *m_tab; static int m_n, m_cap;
static FILE *m_log;
static char m_log_path[1100];

static uint32_t fnv(const uint8_t *p, int n)
{
    uint32_t h = 2166136261u;
    while (n--) { h ^= *p++; h *= 16777619u; }
    return h;
}

/* a grid string: columns of labels laid side by side, so the length must not change */
/* characters as the player sees them: a two-byte symbol counts as one */
static int units(const uint8_t *s)
{
    int n = 0;
    while (*s) { s += (*s >= 0x80 && s[1]) ? 2 : 1; n++; }
    return n;
}

static int is_fixed(const char *t)
{
    return strstr(t, "  ") != NULL;
}

/* accented letters and punctuation drawn from the Shift-JIS user area (see textos.c) */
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

static void m_add(uint32_t id, uint8_t *t, int fixed, int origlen)
{
    int i;
    for (i = 0; i < m_n; i++) if (m_tab[i].id == id) { free(m_tab[i].text); m_tab[i].text = t; return; }
    if (m_n == m_cap) { m_cap = m_cap ? m_cap * 2 : 256; m_tab = realloc(m_tab, m_cap * sizeof *m_tab); }
    m_tab[m_n].id = id; m_tab[m_n].text = t; m_tab[m_n].fixed = fixed; m_tab[m_n].origlen = origlen; m_n++;
}

static void m_load_file(const char *path)
{
    FILE *f = fopen(path, "rb");
    char line[1024], id[16] = "", buf[2048];
    int state = 0, any = 0, fixed = 0, origlen = 0;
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
                int len; uint8_t *b = menu_encode(buf, id, &len);
                int u = units(b);
                if (fixed && u != origlen) {
                    if (u > origlen) { if (m_log) fprintf(m_log, "#%s: this string is part of a column layout and must have exactly %d characters (yours has %d); keeping the original text\n", id, origlen, u); free(b); b = NULL; }
                    else { b = realloc(b, len + (origlen - u) + 1); memset(b + len, ' ', origlen - u); b[len + origlen - u] = 0; }
                }
                if (b) { m_add((uint32_t)strtoul(id, NULL, 16), b, fixed, origlen); any++; }
            }
            state = 0;
            if (!r) break;
        }
        if (state == 0 && is_header(line)) {
            char *lp = strstr(line, "len=");
            memcpy(id, line + 1, 8); id[8] = 0; state = 1; buf[0] = 0;
            origlen = lp ? atoi(lp + 4) : 0;
            fixed = strstr(line, "fixed") != NULL;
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

/* Called by drawString() with the text to draw. Returns the translation or the same pointer. */
const char *dwMenuLookup(const char *s)
{
    static uint32_t cache_key[256]; /* 0 = unused; remembers lookups that missed */
    uint32_t id;
    int i, n;
    if (!m_n) return s;
    n = (int)strlen(s);
    if (n == 0 || n > 200) return s;
    id = fnv((const uint8_t *)s, n);
    for (i = 0; i < m_n; i++) if (m_tab[i].id == id) return (const char *)m_tab[i].text;
    (void)cache_key;
    return s;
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

/* writes <dir>/menus.txt (and menus_new.txt with the strings not translated yet) */
int dw_export_menu_texts(const char *dir)
{
    char path[1100];
    int pass, i, count = 0;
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
            "# '<81A2>' and similar are symbols of the game font: copy them as they are.\n"
            "# Strings marked 'fixed' are laid out in columns: the translation must have the same length\n"
            "# as the original (len=), and each word must stay in its column. Shorter text is padded.\n"
            "# Do not edit the '#id' lines. One line per string.\n\n");
        for (i = 0; dw_menu_strings[i].block; i++) {
            const char *t = dw_menu_strings[i].text;
            uint32_t id = fnv((const uint8_t *)t, (int)strlen(t));
            int j, dup = 0, have = 0;
            for (j = 0; j < i; j++) if (fnv((const uint8_t *)dw_menu_strings[j].text, (int)strlen(dw_menu_strings[j].text)) == id) { dup = 1; break; }
            if (dup) continue;
            for (j = 0; j < m_n; j++) if (m_tab[j].id == id) have = 1;
            if (pass && have) continue;
            fprintf(f, "#%08X block=%s len=%d%s\n", id, dw_menu_strings[i].block, units((const uint8_t *)t), is_fixed(t) ? " fixed" : "");
            put_orig(f, t);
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
