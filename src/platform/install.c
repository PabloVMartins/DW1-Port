/* Install: checks the user's disc image and copies it to DigimonWorld.dat
   (the installed game reads that file and no longer needs the original image).
   Accepts .bin/.img (2352 bytes per sector), .iso (2048) and .cue (reads the .bin it names). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "../disc/disc.h"
#include "../psx/psx_mem.h"
#include "converter.h"

/* the discs, recognized by their executable */
const DwDiscInfo dw_discs[DW_N_DISCS] = {
    { "Digimon World", "SLUS-01032", "SLUS_010.32", "31ec666b987d5b007dec40eecc4092d27ed9085b" },
    { "Digimon Rumble Arena", "SLUS-01404", "SLUS_014.04", "179a3f7ae84762f9f60dc1ba97994eb7e673582e" },
    { "Digimon Digital Card Battle", "SLUS-01328", "SLUS_013.28", "fa4e03b5e0671dce399a35f2747080ced492d2c3" },
    { "Digimon World 2", "SLUS-01193", "SLUS_011.93", "e55ed5bf354def07f0cbf4e1fb7fb5f99204f220" },
};

/* ---------- SHA-1 ---------- */
typedef struct { uint32_t h[5]; uint64_t len; uint8_t buf[64]; size_t n; } Sha1;
static uint32_t rol(uint32_t v, int s) { return (v << s) | (v >> (32 - s)); }
static void sha1_block(Sha1 *c, const uint8_t *p)
{
    uint32_t w[80], a, b, d, e, f, k, t, cc;
    int i;
    for (i = 0; i < 16; i++) w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    a = c->h[0]; b = c->h[1]; cc = c->h[2]; d = c->h[3]; e = c->h[4];
    for (i = 0; i < 80; i++) {
        if (i < 20) { f = (b & cc) | (~b & d); k = 0x5A827999; }
        else if (i < 40) { f = b ^ cc ^ d; k = 0x6ED9EBA1; }
        else if (i < 60) { f = (b & cc) | (b & d) | (cc & d); k = 0x8F1BBCDC; }
        else { f = b ^ cc ^ d; k = 0xCA62C1D6; }
        t = rol(a, 5) + f + e + k + w[i];
        e = d; d = cc; cc = rol(b, 30); b = a; a = t;
    }
    c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d; c->h[4] += e;
}
static void sha1_init(Sha1 *c)
{
    c->h[0] = 0x67452301; c->h[1] = 0xEFCDAB89; c->h[2] = 0x98BADCFE; c->h[3] = 0x10325476; c->h[4] = 0xC3D2E1F0;
    c->len = 0; c->n = 0;
}
static void sha1_add(Sha1 *c, const uint8_t *p, size_t n)
{
    c->len += n;
    while (n--) { c->buf[c->n++] = *p++; if (c->n == 64) { sha1_block(c, c->buf); c->n = 0; } }
}
static void sha1_hex(Sha1 *c, char out[41])
{
    uint64_t bits = c->len * 8;
    uint8_t pad = 0x80, z = 0, l[8];
    int i;
    sha1_add(c, &pad, 1);
    while (c->n != 56) sha1_add(c, &z, 1);
    for (i = 0; i < 8; i++) l[i] = (uint8_t)(bits >> (56 - 8 * i));
    sha1_add(c, l, 8);
    for (i = 0; i < 5; i++) sprintf(out + 8 * i, "%08x", c->h[i]);
}

void dw_sha1_hex(const void *data, size_t n, char out[41]) { Sha1 c; sha1_init(&c); sha1_add(&c, data, n); sha1_hex(&c, out); }

/* .cue -> path of the .bin (same folder as the .cue) */
void dw_disc_resolve(const char *in, char *out, size_t sz)
{
    size_t l = strlen(in);
    FILE *f;
    char line[1024];
    snprintf(out, sz, "%s", in);
    if (l < 4 || (tolower((unsigned char)in[l - 1]) != 'e' || tolower((unsigned char)in[l - 2]) != 'u' ||
                  tolower((unsigned char)in[l - 3]) != 'c' || in[l - 4] != '.'))
        return;
    f = fopen(in, "r");
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        char *q1 = strchr(line, '"'), *q2;
        const char *s1, *s2, *sl;
        if (strncmp(line, "FILE", 4) || !q1 || !(q2 = strchr(q1 + 1, '"'))) continue;
        *q2 = 0;
        s1 = strrchr(in, '/'); s2 = strrchr(in, '\\');
        sl = s1 > s2 ? s1 : s2;
        if (sl) snprintf(out, sz, "%.*s%s", (int)(sl - in + 1), in, q1 + 1);
        else snprintf(out, sz, "%s", q1 + 1);
        break;
    }
    fclose(f);
}

/* 0 = it is the disc `which` */
static int check(int which, const char *img, char *why, size_t wsz)
{
    Disc d;
    size_t n = 0;
    uint8_t *exe;
    char hex[41];
    const DwDiscInfo *w = &dw_discs[which];
    if (disc_open(&d, img)) { snprintf(why, wsz, "Could not open the image:\n%s", img); return 2; }
    exe = psx_read_disc_file(&d, w->exe, &n);
    disc_close(&d);
    if (!exe) { snprintf(why, wsz, "This image is not the US %s (%s).", w->title, w->serial); return 3; }
    dw_sha1_hex(exe, n, hex);
    free(exe);
    if (strcmp(hex, w->sha1)) { snprintf(why, wsz, "The disc executable differs from the expected US %s\n(SHA-1 %s).", w->title, hex); return 3; }
    return 0;
}

/* used by the launcher: 0 = the right disc; 2 = cannot open; 3 = another disc */
int dw_disc_check(int which, const char *in)
{
    char img[1024], why[256];
    dw_disc_resolve(in, img, sizeof img);
    return check(which, img, why, sizeof why);
}

/* progress of dw_install_image, read by the launcher thread (0..100, -1 = failed) */
volatile int dw_inst_pct;

int dw_verify_image(const char *in)
{
    char img[1024], why[256];
    int r;
    dw_disc_resolve(in, img, sizeof img);
    r = check(DW_DISC_DW1, img, why, sizeof why);
    if (r) printf("ERROR: %s\n", why);
    else printf("OK: Digimon World (US) found.\n");
    return r;
}

int dw_install_image(const char *in, const char *dst)
{
    char img[1024], why[256], tmp[1100];
    FILE *s, *o;
    uint8_t *buf = malloc(1 << 20);
    long long total, done = 0;
    int r, last = -1;
    size_t k;
    dw_disc_resolve(in, img, sizeof img);
    dw_inst_pct = 0;
    if (!buf) return 4;
    if ((r = check(DW_DISC_DW1, img, why, sizeof why))) { printf("ERROR: %s\n", why); return r; }
    s = fopen(img, "rb");
    if (!s) { printf("ERROR: could not read %s\n", img); return 2; }
    fseek(s, 0, SEEK_END);
#ifdef _WIN32
    total = _ftelli64(s);
#else
    total = ftell(s);
#endif
    fseek(s, 0, SEEK_SET);
    snprintf(tmp, sizeof tmp, "%s.tmp", dst);
    o = fopen(tmp, "wb");
    if (!o) { fclose(s); printf("ERROR: could not create %s\n", tmp); return 4; }
    printf("Copying the game data...\n");
    dw_inst_pct = 0;
    while ((k = fread(buf, 1, 1 << 20, s)) > 0) {
        if (fwrite(buf, 1, k, o) != k) { fclose(s); fclose(o); remove(tmp); printf("ERROR: out of disk space?\n"); return 4; }
        done += (long long)k;
        if (total > 0) dw_inst_pct = (int)(done * 100 / total);
        if (total > 0 && (int)(done * 10 / total) != last) { last = (int)(done * 10 / total); printf("  %d%%\n", last * 10); fflush(stdout); }
    }
    fclose(s);
    if (fclose(o)) { remove(tmp); printf("ERROR: write failed\n"); return 4; }
    remove(dst);
    if (rename(tmp, dst)) { remove(tmp); printf("ERROR: could not write %s\n", dst); return 4; }
    dw_inst_pct = 100;
    printf("Done.\n");
    return 0;
}
