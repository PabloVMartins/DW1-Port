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
#include "textos.h"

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
        if (c == 0) return -1;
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

int dw_export_texts(const char *image, const char *outdir)
{
    Disc d;
    DiscFile df;
    FILE *tmp, *out;
    uint8_t *buf;
    long size;
    uint32_t *tab;
    Page *pages = NULL;
    int npages = 0, cap = 0, m, i, total = 0;
    char path[1024];

    if (disc_open(&d, image)) { fprintf(stderr, "cannot open %s\n", image); return 1; }
    if (disc_find(&d, "/SCN/DG.SCN", &df)) { fprintf(stderr, "DG.SCN not found\n"); disc_close(&d); return 1; }
    tmp = tmpfile();
    if (!tmp || disc_extract(&d, &df, tmp, 0) < 0) { fprintf(stderr, "read error\n"); disc_close(&d); return 1; }
    disc_close(&d);
    size = ftell(tmp);
    buf = malloc(size);
    rewind(tmp);
    if (fread(buf, 1, size, tmp) != (size_t)size) { fclose(tmp); free(buf); return 1; }
    fclose(tmp);
    tab = (uint32_t *)buf;

    for (m = 1; m < MAX_MAPS; m++) {
        uint32_t a = tab[m], b = tab[m + 1];
        const uint8_t *s;
        int n;
        if (b <= a || b > (uint32_t)size) continue;
        s = buf + a; n = (int)(b - a);
        for (i = 0; i + 2 < n; i++) {
            int e, j;
            uint32_t id;
            if (s[i] != 0x1a) continue;
            e = parse_page(s, n, i + 2);
            if (e < 0) continue;
            total++;
            id = fnv(s + i + 2, e - (i + 2));
            for (j = 0; j < npages; j++) if (pages[j].id == id) break;
            if (j == npages) {
                if (npages == cap) { cap = cap ? cap * 2 : 4096; pages = realloc(pages, cap * sizeof *pages); }
                pages[j].id = id; pages[j].len = e - (i + 2); pages[j].nmaps = 0;
                pages[j].raw = malloc(pages[j].len);
                memcpy(pages[j].raw, s + i + 2, pages[j].len);
                npages++;
            }
            if (pages[j].nmaps < 16 && (pages[j].nmaps == 0 || pages[j].maps[pages[j].nmaps - 1] != m))
                pages[j].maps[pages[j].nmaps++] = m;
        }
    }

    snprintf(path, sizeof path, "%s/dialogues.txt", outdir);
    out = fopen(path, "wb");
    if (!out) { fprintf(stderr, "cannot create %s\n", path); free(buf); return 1; }
    fprintf(out,
        "# Digimon World - dialogue translation file (generated from your own disc)\n"
        "# Write the translation below each '=' line. Leave it empty to keep the original.\n"
        "# Keep tags like {NAME_A:00} {NUM:01} {MONEY:00}: the game replaces them with names/numbers.\n"
        "# Line breaks are the lines of the text box; keep about the same line length as the original.\n"
        "# Do not edit the '#id' lines. Names of items, Digimon and places are not translated.\n"
        "# %d distinct pages (%d in total)\n\n", npages, total);
    for (i = 0; i < npages; i++) {
        int k;
        fprintf(out, "#%08X maps=", pages[i].id);
        for (k = 0; k < pages[i].nmaps; k++) fprintf(out, k ? ",%d" : "%d", pages[i].maps[k]);
        fputc('\n', out);
        put_text(out, pages[i].raw, pages[i].len);
        fprintf(out, "=\n\n");
        free(pages[i].raw);
    }
    fclose(out);
    free(pages); free(buf);
    printf("%d distinct pages written to %s\n", npages, path);
    return 0;
}
