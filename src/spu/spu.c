/* SPU do PlayStation em software (ver spu.h).
   Baseado na documentacao publica do hardware (psx-spx): ADPCM de 16 bytes por bloco,
   envelope ADSR com passos/ciclos, varredura de volume, ruido e o algoritmo de reverb.
   Interpolacao entre amostras: gaussiana de 4 pontos, com a tabela do hardware. */
#include "spu.h"
#include <string.h>
#include "spu_gauss.h"

#define RAM_BYTES 0x80000

typedef struct {
    int level;        /* 0..0x7FFF */
    int counter;      /* ciclos restantes ate o proximo passo */
} Env;

enum { PH_OFF, PH_ATTACK, PH_DECAY, PH_SUSTAIN, PH_RELEASE };

typedef struct {
    uint32_t addr;        /* bloco atual (bytes) */
    uint32_t repeat;      /* endereco de repeticao (bytes) */
    uint32_t counter;     /* posicao fracionaria (12 bits) */
    int pos;              /* amostra dentro do bloco (0..28) */
    int16_t buf[28];
    int16_t hist[2];      /* duas ultimas amostras decodificadas (filtro ADPCM) */
    int16_t h[4];         /* 4 ultimas amostras (mais antiga primeiro) para a interpolacao */
    uint8_t flags;        /* flags do bloco atual */
    int phase;
    Env env;
    Env vol[2];           /* varredura de volume esquerda/direita */
    int out;              /* ultima saida (para modulacao de pitch) */
    int need_block;
} Voice;

static uint16_t ram[RAM_BYTES / 2];
static uint16_t regs[0x200];
static Voice voices[24];
static uint32_t transfer_addr;
static uint32_t endx;
static Env mvol[2];
static int noise_level = 1, noise_timer;
static uint32_t rv_cur;
static int rv_phase;
static int32_t rv_out_l, rv_out_r, rv_in_l, rv_in_r;

#define R(off) regs[(off) >> 1]

void spu_reset(void)
{
    memset(ram, 0, sizeof ram);
    memset(regs, 0, sizeof regs);
    memset(voices, 0, sizeof voices);
    transfer_addr = 0; endx = 0;
    memset(mvol, 0, sizeof mvol);
    noise_level = 1; noise_timer = 0;
    rv_cur = 0; rv_phase = 0;
    rv_out_l = rv_out_r = rv_in_l = rv_in_r = 0;
}

static int clamp16(int v) { return v < -32768 ? -32768 : (v > 32767 ? 32767 : v); }

/* ---------- envelope (ADSR e varredura) ---------- */
/* um passo de envelope a 44,1 kHz; devolve o novo nivel */
static void env_tick(Env *e, int exp_mode, int decrease, int shift, int step_v)
{
    int cycles, step;
    if (e->counter > 0) { e->counter--; if (e->counter > 0) return; }
    step = decrease ? (-8 + step_v) : (7 - step_v);
    cycles = 1 << (shift - 11 > 0 ? shift - 11 : 0);
    step = step << (11 - shift > 0 ? 11 - shift : 0);
    if (exp_mode && !decrease && e->level > 0x6000) cycles *= 4;
    if (exp_mode && decrease) step = (int)(((int64_t)step * e->level) >> 15);
    e->level += step;
    if (e->level < 0) e->level = 0;
    if (e->level > 0x7FFF) e->level = 0x7FFF;
    e->counter = cycles;
}

static void adsr_tick(Voice *v, int i)
{
    uint16_t a1 = R(i * 16 + 8), a2 = R(i * 16 + 10);
    switch (v->phase) {
    case PH_ATTACK:
        env_tick(&v->env, a1 >> 15, 0, (a1 >> 10) & 0x1F, (a1 >> 8) & 3);
        if (v->env.level >= 0x7FFF) { v->phase = PH_DECAY; v->env.counter = 0; }
        break;
    case PH_DECAY: {
        int sustain = ((a1 & 0xF) + 1) * 0x800;
        env_tick(&v->env, 1, 1, (a1 >> 4) & 0xF, 0);
        if (v->env.level <= sustain) { v->phase = PH_SUSTAIN; v->env.counter = 0; }
        break; }
    case PH_SUSTAIN:
        env_tick(&v->env, a2 >> 15, (a2 >> 14) & 1, (a2 >> 8) & 0x1F, (a2 >> 6) & 3);
        break;
    case PH_RELEASE:
        env_tick(&v->env, (a2 >> 5) & 1, 1, a2 & 0x1F, 0);
        if (v->env.level <= 0) { v->env.level = 0; v->phase = PH_OFF; }
        break;
    default:
        break;
    }
    R(i * 16 + 12) = (uint16_t)v->env.level;
}

/* volume de 16 bits (fixo ou varredura) -> -0x8000..0x7FFF */
static int volume(uint16_t reg, Env *e)
{
    if (!(reg & 0x8000)) return (int16_t)(reg << 1);
    env_tick(e, (reg >> 14) & 1, (reg >> 13) & 1, (reg >> 2) & 0x1F, reg & 3);
    return (reg & 0x1000) ? -e->level : e->level;
}

/* ---------- ADPCM ---------- */
static const int f0[5] = { 0, 60, 115, 98, 122 };
static const int f1[5] = { 0, 0, -52, -55, -60 };

static void decode_block(Voice *v)
{
    const uint8_t *b = (const uint8_t *)ram + (v->addr & (RAM_BYTES - 1) & ~15u);
    int shift = b[0] & 15, filter = (b[0] >> 4) & 7, i;
    if (shift > 12) shift = 9;
    if (filter > 4) filter = 4;
    v->flags = b[1];
    if (v->flags & 4) v->repeat = v->addr;
    for (i = 0; i < 28; i++) {
        int nib = (b[2 + i / 2] >> ((i & 1) * 4)) & 15;
        int s = (int16_t)(nib << 12) >> shift;
        s += (v->hist[0] * f0[filter] + v->hist[1] * f1[filter] + 32) >> 6;
        s = clamp16(s);
        v->hist[1] = v->hist[0];
        v->hist[0] = (int16_t)s;
        v->buf[i] = (int16_t)s;
    }
    v->pos = 0;
    v->need_block = 0;
}

static void next_sample(Voice *v, int i)
{
    if (v->need_block) decode_block(v);
    v->h[0] = v->h[1]; v->h[1] = v->h[2]; v->h[2] = v->h[3];
    v->h[3] = v->buf[v->pos++];
    if (v->pos >= 28) {           /* fim do bloco */
        if (v->flags & 1) {
            endx |= 1u << i;
            v->addr = v->repeat;
            if (!(v->flags & 2)) { v->phase = PH_OFF; v->env.level = 0; R(i * 16 + 12) = 0; }
        } else {
            v->addr = (v->addr + 16) & (RAM_BYTES - 1);
        }
        v->need_block = 1;
    }
}

static void key_on(int i)
{
    Voice *v = &voices[i];
    v->addr = (uint32_t)R(i * 16 + 6) * 8;
    v->counter = 0;
    v->hist[0] = v->hist[1] = 0;
    memset(v->h, 0, sizeof v->h);
    v->need_block = 1;
    v->phase = PH_ATTACK;
    v->env.level = 0;
    v->env.counter = 0;
    endx &= ~(1u << i);
    next_sample(v, i);            /* carrega a primeira amostra */
}

static void key_off(int i)
{
    Voice *v = &voices[i];
    if (v->phase != PH_OFF) { v->phase = PH_RELEASE; v->env.counter = 0; }
}

/* ---------- registradores ---------- */
uint16_t spu_read(uint32_t addr)
{
    uint32_t off = (addr - 0x1F801C00u) & 0x3FE;
    if (off == 0x19C) return (uint16_t)endx;
    if (off == 0x19E) return (uint16_t)(endx >> 16);
    if (off == 0x1AE) return (uint16_t)(R(0x1AA) & 0x3F);      /* nunca ocupado */
    if (off == 0x1A8) { uint16_t v = ram[(transfer_addr >> 1) & (RAM_BYTES / 2 - 1)]; transfer_addr += 2; return v; }
    if (off == 0x1B8) return (uint16_t)mvol[0].level;
    if (off == 0x1BA) return (uint16_t)mvol[1].level;
    if (off < 0x180 && (off & 15) == 12) return (uint16_t)voices[off >> 4].env.level;
    return R(off);
}

void spu_write(uint32_t addr, uint16_t v)
{
    uint32_t off = (addr - 0x1F801C00u) & 0x3FE;
    int i;
    R(off) = v;
    switch (off) {
    case 0x188: for (i = 0; i < 16; i++) if (v & (1u << i)) key_on(i); break;
    case 0x18A: for (i = 0; i < 8; i++) if (v & (1u << i)) key_on(16 + i); break;
    case 0x18C: for (i = 0; i < 16; i++) if (v & (1u << i)) key_off(i); break;
    case 0x18E: for (i = 0; i < 8; i++) if (v & (1u << i)) key_off(16 + i); break;
    case 0x1A6: transfer_addr = (uint32_t)v * 8; break;
    case 0x1A8: ram[(transfer_addr >> 1) & (RAM_BYTES / 2 - 1)] = v; transfer_addr += 2; break;
    case 0x1A2: rv_cur = (uint32_t)v * 8; break;
    default:
        if (off < 0x180 && (off & 15) == 14) voices[off >> 4].repeat = (uint32_t)v * 8;
        break;
    }
}

void spu_dma_write(const uint16_t *src, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) { ram[(transfer_addr >> 1) & (RAM_BYTES / 2 - 1)] = src[i]; transfer_addr += 2; }
}

void spu_dma_read(uint16_t *dst, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) { dst[i] = ram[(transfer_addr >> 1) & (RAM_BYTES / 2 - 1)]; transfer_addr += 2; }
}

/* ---------- reverb ---------- */
static uint32_t rv_base(void) { return (uint32_t)R(0x1A2) * 8; }
static uint32_t rv_wrap(int32_t rel)
{
    uint32_t base = rv_base(), size = RAM_BYTES - base;
    int64_t a;
    if (size == 0) return 0;
    a = (int64_t)rv_cur - base + rel;
    a %= (int64_t)size;
    if (a < 0) a += size;
    return (uint32_t)(base + a) & (RAM_BYTES - 2);
}
static int rv_rd(int32_t rel) { return (int16_t)ram[rv_wrap(rel) >> 1]; }
static void rv_wr(int32_t rel, int v) { ram[rv_wrap(rel) >> 1] = (uint16_t)clamp16(v); }
#define RG(o) ((int16_t)R(o))
#define RA(o) ((int32_t)R(o) * 8)
#define MUL(a, b) (((int32_t)(a) * (int32_t)(b)) >> 15)

static void reverb_step(int lin_raw, int rin_raw)
{
    int dAPF1 = RA(0x1C0), dAPF2 = RA(0x1C2);
    int vIIR = RG(0x1C4), vC1 = RG(0x1C6), vC2 = RG(0x1C8), vC3 = RG(0x1CA), vC4 = RG(0x1CC);
    int vWALL = RG(0x1CE), vAPF1 = RG(0x1D0), vAPF2 = RG(0x1D2);
    int mLSAME = RA(0x1D4), mRSAME = RA(0x1D6), mLC1 = RA(0x1D8), mRC1 = RA(0x1DA);
    int mLC2 = RA(0x1DC), mRC2 = RA(0x1DE), dLSAME = RA(0x1E0), dRSAME = RA(0x1E2);
    int mLDIFF = RA(0x1E4), mRDIFF = RA(0x1E6), mLC3 = RA(0x1E8), mRC3 = RA(0x1EA);
    int mLC4 = RA(0x1EC), mRC4 = RA(0x1EE), dLDIFF = RA(0x1F0), dRDIFF = RA(0x1F2);
    int mLAPF1 = RA(0x1F4), mRAPF1 = RA(0x1F6), mLAPF2 = RA(0x1F8), mRAPF2 = RA(0x1FA);
    int vLIN = RG(0x1FC), vRIN = RG(0x1FE);
    int lin = MUL(vLIN, lin_raw), rin = MUL(vRIN, rin_raw), l, r, t;

    if (R(0x1AA) & 0x80) {
        rv_wr(mLSAME, MUL(lin + MUL(rv_rd(dLSAME), vWALL) - rv_rd(mLSAME - 2), vIIR) + rv_rd(mLSAME - 2));
        rv_wr(mRSAME, MUL(rin + MUL(rv_rd(dRSAME), vWALL) - rv_rd(mRSAME - 2), vIIR) + rv_rd(mRSAME - 2));
        rv_wr(mLDIFF, MUL(lin + MUL(rv_rd(dRDIFF), vWALL) - rv_rd(mLDIFF - 2), vIIR) + rv_rd(mLDIFF - 2));
        rv_wr(mRDIFF, MUL(rin + MUL(rv_rd(dLDIFF), vWALL) - rv_rd(mRDIFF - 2), vIIR) + rv_rd(mRDIFF - 2));
    }
    l = MUL(vC1, rv_rd(mLC1)) + MUL(vC2, rv_rd(mLC2)) + MUL(vC3, rv_rd(mLC3)) + MUL(vC4, rv_rd(mLC4));
    r = MUL(vC1, rv_rd(mRC1)) + MUL(vC2, rv_rd(mRC2)) + MUL(vC3, rv_rd(mRC3)) + MUL(vC4, rv_rd(mRC4));
    l = clamp16(l); r = clamp16(r);

    t = rv_rd(mLAPF1 - dAPF1); l = clamp16(l - MUL(vAPF1, t));
    if (R(0x1AA) & 0x80) rv_wr(mLAPF1, l);
    l = clamp16(MUL(l, vAPF1) + t);
    t = rv_rd(mRAPF1 - dAPF1); r = clamp16(r - MUL(vAPF1, t));
    if (R(0x1AA) & 0x80) rv_wr(mRAPF1, r);
    r = clamp16(MUL(r, vAPF1) + t);

    t = rv_rd(mLAPF2 - dAPF2); l = clamp16(l - MUL(vAPF2, t));
    if (R(0x1AA) & 0x80) rv_wr(mLAPF2, l);
    l = clamp16(MUL(l, vAPF2) + t);
    t = rv_rd(mRAPF2 - dAPF2); r = clamp16(r - MUL(vAPF2, t));
    if (R(0x1AA) & 0x80) rv_wr(mRAPF2, r);
    r = clamp16(MUL(r, vAPF2) + t);

    rv_out_l = MUL(l, RG(0x184));
    rv_out_r = MUL(r, RG(0x186));
    {
        uint32_t base = rv_base();
        rv_cur = (rv_cur + 2) & 0x7FFFE;
        if (rv_cur < base) rv_cur = base;
    }
}

/* ---------- mistura ---------- */
static void noise_tick(void)
{
    uint16_t cnt = R(0x1AA);
    int step = ((cnt >> 8) & 3) + 4, shift = (cnt >> 10) & 15;
    int parity = ((noise_level >> 15) ^ (noise_level >> 12) ^ (noise_level >> 11) ^ (noise_level >> 10) ^ 1) & 1;
    noise_timer -= step;
    if (noise_timer < 0) {
        noise_level = ((noise_level << 1) | parity) & 0xFFFF;
        noise_timer += 0x20000 >> shift;
        if (noise_timer < 0) noise_timer += 0x20000 >> shift;
    }
}

void spu_render(int16_t *out, int n)
{
    int k, i;
    uint16_t cnt;
    for (k = 0; k < n; k++) {
        int32_t sl = 0, sr = 0, el = 0, er = 0, prev_out = 0;
        uint32_t pmon = R(0x190) | ((uint32_t)R(0x192) << 16);
        uint32_t non = R(0x194) | ((uint32_t)R(0x196) << 16);
        uint32_t eon = R(0x198) | ((uint32_t)R(0x19A) << 16);
        cnt = R(0x1AA);
        noise_tick();
        for (i = 0; i < 24; i++) {
            Voice *v = &voices[i];
            int32_t step, s, vl, vr;
            if (v->phase == PH_OFF) { v->out = 0; prev_out = 0; continue; }
            step = R(i * 16 + 4);
            if ((pmon & (1u << i)) && i > 0) {
                step = (int32_t)(((int64_t)step * (prev_out + 0x8000)) >> 15);
                step &= 0xFFFF;
            }
            if (step > 0x3FFF) step = 0x4000;
            if (non & (1u << i)) s = (int16_t)noise_level;
            else {
                int g = (int)((v->counter >> 4) & 0xFF);
                s  = (gauss[0x0FF - g] * v->h[0]) >> 15;
                s += (gauss[0x1FF - g] * v->h[1]) >> 15;
                s += (gauss[0x100 + g] * v->h[2]) >> 15;
                s += (gauss[0x000 + g] * v->h[3]) >> 15;
            }
            adsr_tick(v, i);
            s = (s * v->env.level) >> 15;
            v->out = s;
            prev_out = s;
            vl = volume(R(i * 16 + 0), &v->vol[0]);
            vr = volume(R(i * 16 + 2), &v->vol[1]);
            sl += (s * vl) >> 15;
            sr += (s * vr) >> 15;
            if (eon & (1u << i)) { el += (s * vl) >> 15; er += (s * vr) >> 15; }
            v->counter += (uint32_t)step;
            while (v->counter >= 0x1000 && v->phase != PH_OFF) {
                v->counter -= 0x1000;
                next_sample(v, i);
            }
        }
        /* reverb a 22,05 kHz: entrada media de duas amostras, saida mantida */
        rv_in_l += clamp16(el); rv_in_r += clamp16(er);
        if (++rv_phase >= 2) {
            reverb_step(rv_in_l >> 1, rv_in_r >> 1);
            rv_phase = 0; rv_in_l = rv_in_r = 0;
        }
        sl = clamp16(sl) + rv_out_l;
        sr = clamp16(sr) + rv_out_r;
        sl = (clamp16(sl) * volume(R(0x180), &mvol[0])) >> 15;
        sr = (clamp16(sr) * volume(R(0x182), &mvol[1])) >> 15;
        if (!(cnt & 0x8000) || !(cnt & 0x4000)) sl = sr = 0;   /* SPU desligada ou mudo */
        out[2 * k] = (int16_t)clamp16(sl);
        out[2 * k + 1] = (int16_t)clamp16(sr);
    }
}
