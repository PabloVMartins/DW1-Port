/* Gravador de PNG minimo (RGB de 8 bits, deflate sem compressao): para as capturas de tela. */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static uint32_t crc_tab[256];
static uint32_t crc(uint32_t c, const uint8_t *p, size_t n)
{
    size_t i;
    if (!crc_tab[1]) {
        uint32_t k, j, v;
        for (k = 0; k < 256; k++) { v = k; for (j = 0; j < 8; j++) v = (v & 1) ? 0xEDB88320u ^ (v >> 1) : v >> 1; crc_tab[k] = v; }
    }
    c = ~c;
    for (i = 0; i < n; i++) c = crc_tab[(c ^ p[i]) & 255] ^ (c >> 8);
    return ~c;
}
static void be32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24); p[1] = (uint8_t)(v >> 16); p[2] = (uint8_t)(v >> 8); p[3] = (uint8_t)v; }
static void chunk(FILE *f, const char *type, const uint8_t *data, uint32_t n)
{
    uint8_t h[8];
    uint32_t c;
    be32(h, n); memcpy(h + 4, type, 4);
    fwrite(h, 1, 8, f);
    if (n) fwrite(data, 1, n, f);
    c = crc(0, h + 4, 4); c = crc(c, data, n);
    be32(h, c); fwrite(h, 1, 4, f);
}

/* rgba: pixels 0xAABBGGRR (como gpu_display_rgba); escala inteira (vizinho mais proximo) */
int dw_png_write(const char *path, const uint32_t *rgba, int w, int h, int scale)
{
    int W = w * scale, H = h * scale, x, y;
    size_t raw_n = (size_t)H * (size_t)(W * 3 + 1), z_n, pos = 0, i;
    uint8_t *raw = malloc(raw_n), *z, ihdr[13];
    uint32_t a = 1, b = 0;
    FILE *f;
    if (!raw) return -1;
    for (y = 0; y < H; y++) {
        uint8_t *r = raw + (size_t)y * (size_t)(W * 3 + 1);
        r[0] = 0;
        for (x = 0; x < W; x++) {
            uint32_t p = rgba[(y / scale) * w + x / scale];
            r[1 + x * 3] = (uint8_t)p; r[2 + x * 3] = (uint8_t)(p >> 8); r[3 + x * 3] = (uint8_t)(p >> 16);
        }
    }
    z_n = 2 + raw_n + (raw_n / 65535 + 1) * 5 + 4;
    z = malloc(z_n);
    if (!z) { free(raw); return -1; }
    z[pos++] = 0x78; z[pos++] = 0x01;
    for (i = 0; i < raw_n || i == 0;) {
        size_t n = raw_n - i > 65535 ? 65535 : raw_n - i;
        z[pos++] = (uint8_t)(i + n >= raw_n);
        z[pos++] = (uint8_t)n; z[pos++] = (uint8_t)(n >> 8);
        z[pos++] = (uint8_t)~n; z[pos++] = (uint8_t)(~n >> 8);
        memcpy(z + pos, raw + i, n); pos += n; i += n;
        if (!n) break;
    }
    for (i = 0; i < raw_n; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
    be32(z + pos, (b << 16) | a); pos += 4;
    f = fopen(path, "wb");
    if (!f) { free(raw); free(z); return -1; }
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    be32(ihdr, (uint32_t)W); be32(ihdr + 4, (uint32_t)H);
    ihdr[8] = 8; ihdr[9] = 2; ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    chunk(f, "IHDR", ihdr, 13);
    chunk(f, "IDAT", z, (uint32_t)pos);
    chunk(f, "IEND", NULL, 0);
    fclose(f);
    free(raw); free(z);
    return 0;
}
