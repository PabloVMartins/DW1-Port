/* Videos STR: streaming do CD (St*), decodificador MDEC (DecDCT*) e audio XA.
   - O CD "le" 150 setores por segundo (velocidade dupla), avancando a cada VSync; os setores
     de video formam quadros (cabecalho 0x0160/0x8001), os de audio (XA ADPCM) vao para um
     buffer que e misturado na saida de som.
   - DecDCTvlc2 converte o bitstream (versao 2 ou 3) para os codigos run-level do MDEC;
     DecDCTout decodifica fatias de 16 pixels de largura (macroblocos em coluna), em RGB de
     24 bits (ou 15 bits), e chama o callback do jogo como a interrupcao de DMA faria. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <sys/types.h>
#include "psx_platform.h"
#include "config.h"

extern int dw_cd_read_raw(uint32_t lba, uint8_t *out2352);   /* psx_cd.c */
extern uint32_t dw_cd_get_lba(void);
void dw_busy_poll(void);

/* ======================= streaming ======================= */
#define MAXQ 4
#define FRAME_MAX (32 * 2048)
typedef struct { uint8_t hdr[40]; uint8_t *data; uint32_t frame; int nchunks, got; uint32_t mask; } Frame;
static Frame q[MAXQ];               /* quadros completos esperando o jogo */
static int q_n;
static Frame asm_;                  /* quadro em montagem */
static int streaming, ring_set;
static uint32_t st_lba, st_start_lba, st_start_frame, st_end_frame, st_last_frame;
static uint32_t sector_acc;
static uint8_t *given;              /* quadro entregue ao jogo (liberado em StFreeRing) */

int32_t StCdIntrFlag[4];
void StCdInterrupt(void) {}

static void xa_sector(const uint8_t *raw);

void StSetRing(u_long *r, u_long s) { (void)r; (void)s; ring_set = 1; }
void StClearRing(void) { q_n = 0; asm_.got = 0; }
void StUnSetRing(void) { ring_set = 0; streaming = 0; q_n = 0; asm_.got = 0; }
void StSetStream(u_long m, u_long s, u_long e, void (*f1)(), void (*f2)())
{
    (void)m; (void)f1; (void)f2;
    st_start_frame = (uint32_t)s; st_end_frame = (uint32_t)e;
    q_n = 0; asm_.got = 0;
}

/* chamado pelo CdRead2 em modo stream */
void dw_stream_start(uint32_t lba)
{
    if (!ring_set) return;
    streaming = 1;
    st_lba = st_start_lba = lba;
    sector_acc = 0;
    q_n = 0; asm_.got = 0;
}
void dw_stream_stop(void) { streaming = 0; }

static void read_one_sector(void)
{
    uint8_t raw[2352];
    const uint8_t *d;
    uint32_t fr;
    int ch, nch;
    if (dw_cd_read_raw(st_lba, raw)) { streaming = 0; return; }
    st_lba++;
    if (raw[18] & 0x04) { xa_sector(raw); return; }          /* audio */
    d = raw + 24;
    if ((d[0] | (d[1] << 8)) != 0x0160) return;
    fr = (uint32_t)(d[8] | (d[9] << 8) | (d[10] << 16) | ((uint32_t)d[11] << 24));
    ch = d[4] | (d[5] << 8); nch = d[6] | (d[7] << 8);
    if (fr < st_start_frame || nch <= 0 || nch > 32 || ch >= nch) return;
    if (!asm_.data) asm_.data = malloc(FRAME_MAX);
    if (asm_.got && asm_.frame != fr) asm_.got = 0;          /* quadro incompleto: descarta */
    if (!asm_.got) { asm_.frame = fr; asm_.nchunks = nch; asm_.mask = 0; memcpy(asm_.hdr, d, 32); }
    if (!(asm_.mask & (1u << ch))) { asm_.mask |= 1u << ch; asm_.got++; }
    memcpy(asm_.data + (size_t)ch * 2016, d + 32, 2016);
    if (asm_.got == asm_.nchunks) {
        if (q_n < MAXQ) {
            Frame *f = &q[q_n++];
            uint8_t *keep = f->data;
            *f = asm_;
            {   /* posicao do quadro no CdlLOC do cabecalho (minuto/segundo/setor) */
                uint32_t l = st_lba - 1 + 150;
                f->hdr[32] = (uint8_t)(((l / 4500) / 10) << 4 | ((l / 4500) % 10));
                f->hdr[33] = (uint8_t)((((l / 75) % 60) / 10) << 4 | (((l / 75) % 60) % 10));
                f->hdr[34] = (uint8_t)(((l % 75) / 10) << 4 | ((l % 75) % 10));
                f->hdr[35] = 0;
            }
            asm_.data = keep;                                /* troca de buffers */
        }
        asm_.got = 0;
        st_last_frame = fr;
    }
}

/* a cada VSync: 150 setores/s */
void dw_stream_vsync(void)
{
    if (!streaming) return;
    sector_acc += 150;
    while (sector_acc >= 60 && streaming) {
        if (q_n >= MAXQ - 1) { sector_acc = 60; break; }    /* anel cheio: o CD espera */
        sector_acc -= 60;
        read_one_sector();
    }
}

u_long StGetNext(u_long **addr, u_long **header)
{
    if (!q_n) { dw_busy_poll(); return 1; }
    if (given) return 1;                                     /* o jogo ainda nao liberou o anterior */
    {
        static uint8_t hdr_out[40];
        static uint8_t *cur;
        Frame f = q[0];
        memmove(q, q + 1, sizeof q[0] * (size_t)(q_n - 1));
        q[q_n - 1].data = cur;                               /* recicla o buffer antigo */
        q_n--;
        cur = f.data;
        given = cur;
        memcpy(hdr_out, f.hdr, sizeof hdr_out);
        *addr = (u_long *)cur;
        *header = (u_long *)hdr_out;
    }
    return 0;
}

u_long StFreeRing(u_long *b) { if ((uint8_t *)b == given) given = NULL; return 0; }
int StGetBackloc(void *loc) { (void)loc; return -1; }

/* ======================= audio XA ======================= */
#define XA_RING 65536
static int16_t *xa_ring;
static uint32_t xa_w, xa_r;          /* em amostras estereo */
static int32_t xa_hist[2][2];
static uint32_t xa_pos;              /* fase de reamostragem (16.16) */
static int16_t xa_last[2];

static void xa_put(int l, int r)
{
    if (!xa_ring && !(xa_ring = calloc(XA_RING * 2, sizeof(int16_t)))) return;
    if (xa_w - xa_r >= XA_RING - 1) xa_r++;                  /* cheio: descarta o mais antigo */
    xa_ring[(xa_w % XA_RING) * 2] = (int16_t)l;
    xa_ring[(xa_w % XA_RING) * 2 + 1] = (int16_t)r;
    xa_w++;
}

static void xa_sector(const uint8_t *raw)
{
    static const int k0[4] = { 0, 60, 115, 98 }, k1[4] = { 0, 0, -52, -55 };
    int coding = raw[19], stereo = coding & 1, rate = (coding & 4) ? 18900 : 37800, bits8 = (coding & 0x10) != 0;
    int16_t out[2][4032];
    int n[2] = { 0, 0 }, g, u, j, c;
    const uint8_t *d = raw + 24;
    if (bits8) return;                                       /* nao usado pelo jogo */
    for (g = 0; g < 18; g++) {
        const uint8_t *grp = d + g * 128;
        for (u = 0; u < 8; u++) {
            int par = grp[4 + u], shift = par & 15, filt = (par >> 4) & 3;
            int chn = stereo ? (u & 1) : 0;
            for (j = 0; j < 28; j++) {
                int b = grp[16 + j * 4 + (u >> 1)], nib = (u & 1) ? (b >> 4) : (b & 15);
                int s = ((int16_t)(nib << 12)) >> shift;
                s += (xa_hist[chn][0] * k0[filt] + xa_hist[chn][1] * k1[filt] + 32) >> 6;
                if (s > 32767) s = 32767; else if (s < -32768) s = -32768;
                xa_hist[chn][1] = xa_hist[chn][0]; xa_hist[chn][0] = s;
                out[chn][n[chn]++] = (int16_t)s;
            }
        }
    }
    if (!stereo) { memcpy(out[1], out[0], sizeof(int16_t) * (size_t)n[0]); n[1] = n[0]; }
    /* reamostra para 44100 Hz (linear) */
    {
        uint32_t step = (uint32_t)(((uint64_t)rate << 16) / 44100);
        int cnt = n[0] < n[1] ? n[0] : n[1];
        for (;;) {
            uint32_t i = xa_pos >> 16, fr = xa_pos & 0xFFFF;
            int16_t a0, a1, b0, b1;
            if ((int)i >= cnt) break;
            a0 = i ? out[0][i - 1] : xa_last[0]; a1 = out[0][i];
            b0 = i ? out[1][i - 1] : xa_last[1]; b1 = out[1][i];
            c = 0;
            xa_put(a0 + (((a1 - a0) * (int32_t)fr) >> 16), b0 + (((b1 - b0) * (int32_t)fr) >> 16));
            xa_pos += step;
            (void)c;
        }
        xa_pos -= (uint32_t)cnt << 16;
        xa_last[0] = out[0][cnt - 1]; xa_last[1] = out[1][cnt - 1];
    }
}

/* chamado por psx_snd.c antes de enviar o audio */
void dw_xa_mix(int16_t *pcm, int frames)
{
    int i;
    if ((!streaming && xa_w == xa_r) || !xa_ring) return;
    for (i = 0; i < frames && xa_r < xa_w; i++, xa_r++) {
        int l = pcm[2 * i] + xa_ring[(xa_r % XA_RING) * 2] * dw_cfg.volume_videos / 100;
        int r = pcm[2 * i + 1] + xa_ring[(xa_r % XA_RING) * 2 + 1] * dw_cfg.volume_videos / 100;
        pcm[2 * i] = (int16_t)(l > 32767 ? 32767 : l < -32768 ? -32768 : l);
        pcm[2 * i + 1] = (int16_t)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
    }
    if (!streaming && xa_r == xa_w) { xa_hist[0][0] = xa_hist[0][1] = xa_hist[1][0] = xa_hist[1][1] = 0; }
}

/* ======================= MDEC ======================= */
static const uint8_t zz[64] = { 0,1,8,16,9,2,3,10,17,24,32,25,18,11,4,5,12,19,26,33,40,48,41,34,27,20,13,6,7,14,21,28,
    35,42,49,56,57,50,43,36,29,22,15,23,30,37,44,51,58,59,52,45,38,31,39,46,53,60,61,54,47,55,62,63 };
static const uint8_t qt[64] = { 2,16,19,22,26,27,29,34,16,16,22,24,27,29,34,37,19,22,26,27,29,34,34,38,22,22,26,27,29,34,37,40,
    22,26,27,29,32,35,40,48,26,27,29,32,35,40,48,58,26,27,29,34,38,46,56,69,27,29,35,38,46,56,69,83 };

/* ---- bitstream -> run-level ---- */
typedef struct { const uint16_t *w; uint32_t pos, nbits; } Bits;
static uint32_t peek(Bits *b, int n)
{
    uint32_t v = 0;
    int i;
    for (i = 0; i < n; i++) {
        uint32_t p = b->pos + (uint32_t)i;
        v = (v << 1) | (p < b->nbits ? ((b->w[p >> 4] >> (15 - (p & 15))) & 1u) : 0);
    }
    return v;
}
static uint32_t get(Bits *b, int n) { uint32_t v = peek(b, n); b->pos += (uint32_t)n; return v; }

/* tabela B.14 do MPEG-1 (sem o bit de sinal): codigo, tamanho, run, level */
static const struct { uint16_t code; uint8_t len, run, level; } ac_tab[] = {
    {0x3,2,0,1},{0x3,3,1,1},{0x4,4,0,2},{0x5,4,2,1},{0x5,5,0,3},{0x7,5,3,1},{0x6,5,4,1},
    {0x6,6,1,2},{0x7,6,5,1},{0x5,6,6,1},{0x4,6,7,1},{0x6,7,0,4},{0x4,7,2,2},{0x7,7,8,1},{0x5,7,9,1},
    {0x26,8,0,5},{0x21,8,0,6},{0x25,8,1,3},{0x24,8,3,2},{0x27,8,10,1},{0x23,8,11,1},{0x22,8,12,1},{0x20,8,13,1},
    {0xA,10,0,7},{0xC,10,1,4},{0xB,10,2,3},{0xF,10,4,2},{0x9,10,5,2},{0xE,10,14,1},{0xD,10,15,1},{0x8,10,16,1},
    {0x1D,12,0,8},{0x18,12,0,9},{0x13,12,0,10},{0x10,12,0,11},{0x1B,12,1,5},{0x14,12,2,4},{0x1C,12,3,3},{0x12,12,4,3},
    {0x1E,12,6,2},{0x15,12,7,2},{0x11,12,8,2},{0x1F,12,17,1},{0x1A,12,18,1},{0x19,12,19,1},{0x17,12,20,1},{0x16,12,21,1},
    {0x1A,13,0,12},{0x19,13,0,13},{0x18,13,0,14},{0x17,13,0,15},{0x16,13,1,6},{0x15,13,1,7},{0x14,13,2,5},{0x13,13,3,4},
    {0x12,13,5,3},{0x11,13,9,2},{0x10,13,10,2},{0x1F,13,22,1},{0x1E,13,23,1},{0x1D,13,24,1},{0x1C,13,25,1},{0x1B,13,26,1},
    {0x1F,14,0,16},{0x1E,14,0,17},{0x1D,14,0,18},{0x1C,14,0,19},{0x1B,14,0,20},{0x1A,14,0,21},{0x19,14,0,22},{0x18,14,0,23},
    {0x17,14,0,24},{0x16,14,0,25},{0x15,14,0,26},{0x14,14,0,27},{0x13,14,0,28},{0x12,14,0,29},{0x11,14,0,30},{0x10,14,0,31},
    {0x18,15,0,32},{0x17,15,0,33},{0x16,15,0,34},{0x15,15,0,35},{0x14,15,0,36},{0x13,15,0,37},{0x12,15,0,38},{0x11,15,0,39},
    {0x10,15,0,40},{0x1F,15,1,8},{0x1E,15,1,9},{0x1D,15,1,10},{0x1C,15,1,11},{0x1B,15,1,12},{0x1A,15,1,13},{0x19,15,1,14},
    {0x13,16,1,15},{0x12,16,1,16},{0x11,16,1,17},{0x10,16,1,18},{0x14,16,6,3},{0x1A,16,11,2},{0x19,16,12,2},{0x18,16,13,2},
    {0x17,16,14,2},{0x16,16,15,2},{0x15,16,16,2},{0x1F,16,27,1},{0x1E,16,28,1},{0x1D,16,29,1},{0x1C,16,30,1},{0x1B,16,31,1},
};
static int16_t *lut_run, *lut_lev;
static uint8_t *lut_len;
static void build_lut(void)
{
    static int done;
    size_t i;
    if (done) return;
    done = 1;
    lut_run = calloc(1 << 16, 2); lut_lev = calloc(1 << 16, 2); lut_len = calloc(1 << 16, 1);
    for (i = 0; i < sizeof ac_tab / sizeof ac_tab[0]; i++) {
        uint32_t base = (uint32_t)ac_tab[i].code << (16 - ac_tab[i].len), cnt = 1u << (16 - ac_tab[i].len), k;
        for (k = 0; k < cnt; k++) { lut_len[base + k] = ac_tab[i].len; lut_run[base + k] = ac_tab[i].run; lut_lev[base + k] = ac_tab[i].level; }
    }
}

/* tamanho do DC (versao 3) */
static int dc_size(Bits *b, int luma)
{
    static const struct { uint8_t code, len, size; } yl[] = { {4,3,0},{0,2,1},{1,2,2},{5,3,3},{6,3,4},{14,4,5},{30,5,6},{62,6,7},{126,7,8} };
    static const struct { uint8_t code, len, size; } cl[] = { {0,2,0},{1,2,1},{2,2,2},{6,3,3},{14,4,4},{30,5,5},{62,6,6},{126,7,7},{254,8,8} };
    int i;
    for (i = 0; i < 9; i++) {
        int len = luma ? yl[i].len : cl[i].len, code = luma ? yl[i].code : cl[i].code;
        if ((int)peek(b, len) == code) { b->pos += (uint32_t)len; return luma ? yl[i].size : cl[i].size; }
    }
    return -1;
}

int DecDCTvlc2(u_long *bs, u_long *buf, void *table)
{
    const uint16_t *h = (const uint16_t *)bs;
    uint16_t *out = (uint16_t *)buf + 4, *start = out;
    int qscale = h[2] & 63, ver = h[3], mbs, blk, i;
    int pred[3] = { 0, 0, 0 };
    uint32_t total = (uint32_t)h[0] * 2;    /* codigos run-level do quadro (multiplo de 32) */
    Bits b;
    (void)table;
    build_lut();
    b.w = h + 4;
    b.pos = 0;
    b.nbits = FRAME_MAX * 8;
    mbs = 0;
    for (;;) {
        for (blk = 0; blk < 6; blk++) {
            int dc;
            if (ver >= 3) {
                int comp = blk == 0 ? 0 : (blk == 1 ? 1 : 2), sz = dc_size(&b, comp == 2);
                int diff = 0;
                if (sz < 0) goto done;
                if (sz) { diff = (int)get(&b, sz); if (!(diff >> (sz - 1))) diff -= (1 << sz) - 1; }
                pred[comp] += diff * 4;
                dc = pred[comp];
            } else {
                dc = (int)get(&b, 10);
                if (dc & 512) dc -= 1024;
            }
            *out++ = (uint16_t)((qscale << 10) | (dc & 0x3FF));
            for (i = 0; i < 64; i++) {
                uint32_t v = peek(&b, 16);
                if ((v >> 14) == 2) { b.pos += 2; break; }                 /* fim de bloco */
                if ((v >> 10) == 1) {                                     /* escape */
                    b.pos += 6;
                    *out++ = (uint16_t)get(&b, 16);
                } else {
                    int len = lut_len[v], lev;
                    if (!len) goto done;
                    b.pos += (uint32_t)len;
                    lev = lut_lev[v];
                    if (get(&b, 1)) lev = -lev;
                    *out++ = (uint16_t)((lut_run[v] << 10) | (lev & 0x3FF));
                }
            }
            *out++ = 0xFE00;
        }
        mbs++;
        if ((uint32_t)(out - start) + 12 > total || mbs >= 1200 || b.pos >= b.nbits) break;
    }
done:
    ((uint32_t *)buf)[0] = (uint32_t)(out - start);                    /* meias-palavras */
    ((uint32_t *)buf)[1] = (uint32_t)mbs;
    return 0;
}

/* ---- run-level -> pixels ---- */
static const uint16_t *in_p, *in_end;
static int in_mode;
static float cosm[8][8];
static void (*out_cb)(void);
static int in_cb, out_pending;
static u_long *out_buf;
static int out_size;

void DecDCTReset(int mode)
{
    int u, x;
    (void)mode;
    for (u = 0; u < 8; u++)
        for (x = 0; x < 8; x++)
            cosm[u][x] = (float)((u == 0 ? sqrt(0.5) : 1.0) * cos((2 * x + 1) * u * 3.14159265358979 / 16) / 2);
    in_p = in_end = NULL;
}
void DecDCTvlcBuild(u_short *t) { (void)t; build_lut(); }
int DecDCToutCallback(void (*f)()) { out_cb = (void (*)(void))f; return 0; }
void DecDCTin(u_long *buf, int mode)
{
    uint32_t n = ((uint32_t *)buf)[0];
    in_p = (const uint16_t *)buf + 4;
    in_end = in_p + n;
    in_mode = mode;
    if (cosm[0][0] == 0) DecDCTReset(0);
}

static void decode_block(float blk[64])
{
    float c[64], tmp[64];
    int k = 0, i, u, v, x, y;
    uint16_t n;
    int qs, val;
    memset(c, 0, sizeof c);
    while (in_p < in_end && *in_p == 0xFE00) in_p++;
    if (in_p >= in_end) { memset(blk, 0, sizeof(float) * 64); return; }
    n = *in_p++;
    qs = (n >> 10) & 63;
    val = (int16_t)(n << 6) >> 6;
    val *= qt[0];
    if (val < -1024) val = -1024; else if (val > 1023) val = 1023;
    c[qs ? zz[0] : 0] = (float)val;
    while (in_p < in_end) {
        n = *in_p++;
        if (n == 0xFE00) break;
        k += ((n >> 10) & 63) + 1;
        if (k > 63) { while (in_p < in_end && *in_p++ != 0xFE00) {} break; }
        val = (int16_t)(n << 6) >> 6;
        if (qs) val = (val * qt[k] * qs + 4) / 8;
        else val *= 2;
        if (val < -1024) val = -1024; else if (val > 1023) val = 1023;
        c[qs ? zz[k] : k] = (float)val;
    }
    /* IDCT separavel */
    for (y = 0; y < 8; y++)
        for (x = 0; x < 8; x++) {
            float s = 0;
            for (u = 0; u < 8; u++) s += cosm[u][x] * c[y * 8 + u];
            tmp[y * 8 + x] = s;
        }
    for (x = 0; x < 8; x++)
        for (y = 0; y < 8; y++) {
            float s = 0;
            for (v = 0; v < 8; v++) s += cosm[v][y] * tmp[v * 8 + x];
            blk[y * 8 + x] = s;
        }
    (void)i;
}

static int clamp8(float v) { int i = (int)lrintf(v); return i < -128 ? -128 : (i > 127 ? 127 : i); }

/* um macrobloco 16x16 em out (RGB 24 bits: 768 bytes; 15 bits: 512 bytes) */
static void decode_mb(uint8_t *out, int rgb24)
{
    float cr[64], cb[64], y[4][64];
    int b, py, px;
    decode_block(cr); decode_block(cb);
    for (b = 0; b < 4; b++) decode_block(y[b]);
    for (py = 0; py < 16; py++)
        for (px = 0; px < 16; px++) {
            int ci = (py >> 1) * 8 + (px >> 1), yb = (py >> 3) * 2 + (px >> 3);
            float Y = y[yb][(py & 7) * 8 + (px & 7)], R = 1.402f * cr[ci], G = -0.3437f * cb[ci] - 0.7143f * cr[ci], B = 1.772f * cb[ci];
            int r = clamp8(Y + R) + 128, g = clamp8(Y + G) + 128, bl = clamp8(Y + B) + 128;
            if (rgb24) { uint8_t *p = out + (py * 16 + px) * 3; p[0] = (uint8_t)r; p[1] = (uint8_t)g; p[2] = (uint8_t)bl; }
            else {
                uint16_t v = (uint16_t)((r >> 3) | ((g >> 3) << 5) | ((bl >> 3) << 10) | ((in_mode & 2) ? 0x8000 : 0));
                memcpy(out + (py * 16 + px) * 2, &v, 2);
            }
        }
}

void DecDCTout(u_long *buf, int size)
{
    out_buf = buf; out_size = size; out_pending = 1;
    if (in_cb) return;                                   /* chamado de dentro do callback */
    while (out_pending) {
        int rgb24 = in_mode & 1, mbbytes = rgb24 ? 768 : 512, n = (out_size * 4) / mbbytes, i;
        uint8_t *o = (uint8_t *)out_buf;
        out_pending = 0;
        for (i = 0; i < n; i++) decode_mb(o + (size_t)i * mbbytes, rgb24);
        if (out_cb) { in_cb = 1; out_cb(); in_cb = 0; }
    }
}
int DecDCTinSync(int m) { (void)m; return 0; }
int DecDCToutSync(int m) { (void)m; return 0; }
