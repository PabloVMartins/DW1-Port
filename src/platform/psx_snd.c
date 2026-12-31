/* Sound: the ORIGINAL libsnd/libspu (MIPS code inside SLUS_010.32) run in the
   interpreter, on the same PS1 RAM as the port; the hardware (SPU, DMA 4, counters,
   events) is emulated here and in src/spu. The sequencer, voice allocation and
   software envelopes stay identical to the original game.
   The functions the game calls (SsInit, SsSeqPlay, SsUtKeyOnV...) are bridges to the
   address of the original function. At every VSync we call the routines libsnd registered
   (VSyncCallback / counter 2 InterruptCallback at 240 Hz) and generate the audio. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "psx_platform.h"
#include "config.h"
#include "../psx/mips.h"
#include "../spu/spu.h"

/* enderecos no SLUS_010.32 (EUA) */
enum {
    A_SpuSetReverb = 0x800C7F18, A_SpuSetReverbModeParam = 0x800C7FE8, A_SpuSetReverbDepth = 0x800C8998,
    A_SpuSetReverbVoice = 0x800C8A18, A_SpuClearReverbWorkArea = 0x800C8A48, A_SpuGetKeyStatus = 0x800C8DA8,
    A_SsSeqClose = 0x800CD2A8, A_SsEnd = 0x800CD2CC, A_SsInit = 0x800CD46C, A_SsSeqOpen = 0x800CD49C,
    A_SsSeqPlay = 0x800CD73C, A_SsQuit = 0x800CD774, A_SsSetMVol = 0x800CD8B4, A_SsStart = 0x800CDBD4,
    A_SsSeqStop = 0x800CDD74, A_SsSetTableSize = 0x800CDD9C, A_SsSetTickMode = 0x800CDFBC,
    A_SsSeqSetVol = 0x800CE19C, A_SsUtAllKeyOff = 0x800CE4B4, A_SsUtAutoVol = 0x800CE5F4,
    A_SsUtGetVBaddrInSB = 0x800CE9B4, A_SsUtKeyOnV = 0x800CEA04, A_SsUtKeyOffV = 0x800CED64,
    A_SsVabClose = 0x800D2B08, A_SsVabOpenHeadSticky = 0x800D2F58, A_SsVabTransBody = 0x800D2F88,
    A_SsVabTransCompleted = 0x800D3048,
    /* sistema (BIOS / libapi / libetc) */
    A_OpenEvent = 0x80090858, A_CloseEvent = 0x80090868, A_WaitEvent = 0x80090878, A_TestEvent = 0x80090888,
    A_EnableEvent = 0x80090898, A_DisableEvent = 0x800908A8, A_EnterCriticalSection = 0x80090938,
    A_ExitCriticalSection = 0x80090948, A_SetRCnt = 0x80090A28, A_ResetRCnt = 0x80090AFC,
    A_printf = 0x8009128C, A_ResetCallback = 0x8009234C, A_InterruptCallback = 0x8009237C,
    A_DMACallback = 0x800923AC, A_VSyncCallback = 0x800923DC, A_GetVideoMode = 0x80092828,
    GP_VALUE = 0x8013BB2C
};

static Mips cpu;
static int ready, broken, busy;
static uint32_t vsync_fn, irq_fn[11], rcnt_target[4];
static uint32_t dma_madr, dma_bcr, dma_chcr, dpcr = 0x07654321, dicr;
static uint32_t io_other[0x800];
static uint32_t tick_acc;
static FILE *wav;
static uint32_t wav_bytes;
void (*dw_audio_sink)(const int16_t *pcm, int frames);
int dw_audio_off;

/* ---------- hardware as seen by the MIPS code ---------- */
static uint32_t io_rd(uint32_t a, int n)
{
    if (a >= 0x1F801C00u && a < 0x1F802000u) {
        uint32_t v = spu_read(a);
        if (n == 4) v |= (uint32_t)spu_read(a + 2) << 16;
        return v;
    }
    switch (a & ~3u) {
    case 0x1F8010C0: return dma_madr;
    case 0x1F8010C4: return dma_bcr;
    case 0x1F8010C8: return dma_chcr;
    case 0x1F8010F0: return dpcr;
    case 0x1F8010F4: return dicr;
    }
    return io_other[(a >> 2) & 0x7FF];
}

static void dma4(void)
{
    uint32_t words = (dma_bcr & 0xFFFF) * ((dma_bcr >> 16) ? (dma_bcr >> 16) : 1);
    /* an address of the PS1 memory, or of the program itself, which can be above the 16 MB of the PS1 */
    uint32_t madr = dma_madr & ~3u, low = madr & 0x1FFFFFFFu;
    uint8_t *p = low < 0x200000u ? dw_psx_ram + low : (uint8_t *)(uintptr_t)madr;
    if ((dma_bcr & 0xFFFF) == 0) words = 0x10000;
    if (dma_chcr & 1) spu_dma_write((const uint16_t *)p, words * 2);
    else spu_dma_read((uint16_t *)p, words * 2);
    dma_chcr &= ~0x01000000u;
}

static void io_wr(uint32_t a, uint32_t v, int n)
{
    if (a >= 0x1F801C00u && a < 0x1F802000u) {
        spu_write(a, (uint16_t)v);
        if (n == 4) spu_write(a + 2, (uint16_t)(v >> 16));
        return;
    }
    switch (a & ~3u) {
    case 0x1F8010C0: dma_madr = v; return;
    case 0x1F8010C4: dma_bcr = v; return;
    case 0x1F8010C8: dma_chcr = v; if (v & 0x01000000u) dma4(); return;
    case 0x1F8010F0: dpcr = v; return;
    case 0x1F8010F4: dicr = v & 0x00FFFFFFu; return;
    }
    io_other[(a >> 2) & 0x7FF] = v;
}

/* ---------- system functions (HLE) ---------- */
static void h_ret0(Mips *m) { m->r[2] = 0; }
static void h_ret1(Mips *m) { m->r[2] = 1; }
static void h_open_event(Mips *m) { static uint32_t id = 0xF1000000u; m->r[2] = ++id; }
static void h_vsync_cb(Mips *m) { m->r[2] = vsync_fn; vsync_fn = m->r[4]; }
static void h_intr_cb(Mips *m)
{
    uint32_t irq = m->r[4];
    m->r[2] = irq < 11 ? irq_fn[irq] : 0;
    if (irq < 11) irq_fn[irq] = m->r[5];
}
static void h_set_rcnt(Mips *m) { rcnt_target[m->r[4] & 3] = m->r[5] & 0xFFFF; m->r[2] = 1; }
static void h_printf(Mips *m)
{
    char buf[128];
    uint32_t a = m->r[4];
    int i;
    for (i = 0; i < 127; i++) {
        buf[i] = (char)(mips_rd32(m, (a + i) & ~3u) >> (((a + i) & 3) * 8));
        if (!buf[i]) break;
    }
    buf[i] = 0;
    if (dw_debug) fprintf(stderr, "[sound] libsnd: %s", buf);
}

static void init(void)
{
    const char *w;
    if (ready) return;
    ready = 1;
    spu_reset();
    mips_init(&cpu, dw_psx_ram);
    cpu.io_rd = io_rd;
    cpu.io_wr = io_wr;
    cpu.host_ptrs = 1;
    cpu.init_gp = GP_VALUE;
    cpu.init_sp = 0x801FFF00u;
    cpu.syscall_nop = 1;
    mips_hook(&cpu, A_OpenEvent, h_open_event);
    mips_hook(&cpu, A_CloseEvent, h_ret1);
    mips_hook(&cpu, A_WaitEvent, h_ret1);
    mips_hook(&cpu, A_TestEvent, h_ret1);          /* transfers finish immediately */
    mips_hook(&cpu, A_EnableEvent, h_ret1);
    mips_hook(&cpu, A_DisableEvent, h_ret1);
    mips_hook(&cpu, A_EnterCriticalSection, h_ret1);
    mips_hook(&cpu, A_ExitCriticalSection, h_ret0);
    mips_hook(&cpu, A_SetRCnt, h_set_rcnt);
    mips_hook(&cpu, A_ResetRCnt, h_ret1);
    mips_hook(&cpu, A_printf, h_printf);
    mips_hook(&cpu, A_ResetCallback, h_ret0);
    mips_hook(&cpu, A_InterruptCallback, h_intr_cb);
    mips_hook(&cpu, A_DMACallback, h_ret0);
    mips_hook(&cpu, A_VSyncCallback, h_vsync_cb);
    mips_hook(&cpu, A_GetVideoMode, h_ret0);       /* NTSC */
    { extern void dw_snd_close(void); atexit(dw_snd_close); }
    w = getenv("DW_WAV");
    if (w && (wav = fopen(w, "wb"))) { static const uint8_t z[44]; fwrite(z, 1, 44, wav); }
}

static int snd_log = -1;
static uint32_t call(uint32_t addr, const uint32_t *a, int n)
{
    uint32_t r;
    if (snd_log < 0) snd_log = getenv("DW_SNDLOG") != NULL;
    if (dw_audio_off) return 0;
    init();
    if (broken || busy) return 0;
    busy = 1;
    r = mips_call(&cpu, addr, a, n);
    busy = 0;
    if (snd_log) {
        int i;
        fprintf(stderr, "[sound] %08X(", addr);
        for (i = 0; i < n; i++) fprintf(stderr, "%s%X", i ? "," : "", a[i]);
        fprintf(stderr, ") = %X\n", r);
    }
    if (cpu.err) {
        fprintf(stderr, "[sound] error in the original sound code (%s); sound off\n", cpu.errmsg);
        broken = 1;
        return 0;
    }
    return r;
}
#define S(x) ((uint32_t)(int32_t)(x))
#define P(x) ((uint32_t)(uintptr_t)(x))
#define CALL0(f) call(f, NULL, 0)
#define CALLN(f, ...) do { const uint32_t _a[] = { __VA_ARGS__ }; ret_ = call(f, _a, (int)(sizeof _a / sizeof _a[0])); } while (0)

/* ---------- bridges called by the game ---------- */
static uint32_t ret_;
void SsInit(void) { CALL0(A_SsInit); }
void SsStart(void) { CALL0(A_SsStart); }
void SsEnd(void) { CALL0(A_SsEnd); }
void SsQuit(void) { CALL0(A_SsQuit); }
void SsSetTableSize(char *t, short s, short n) { CALLN(A_SsSetTableSize, P(t), S(s), S(n)); }
void SsSetTickMode(long m) { CALLN(A_SsSetTickMode, S(m)); }
void SsSetMVol(short l, short r) { CALLN(A_SsSetMVol, S(l), S(r)); }
short SsVabOpenHeadSticky(unsigned char *a, short id, unsigned long sb) { CALLN(A_SsVabOpenHeadSticky, P(a), S(id), (uint32_t)sb); return (short)ret_; }
short SsVabTransBody(unsigned char *a, short id) { CALLN(A_SsVabTransBody, P(a), S(id)); return (short)ret_; }
short SsVabTransCompleted(short f) { CALLN(A_SsVabTransCompleted, S(f)); return dw_audio_off || broken ? 1 : (short)ret_; }
void SsVabClose(short id) { CALLN(A_SsVabClose, S(id)); }
short SsSeqOpen(unsigned long *a, short vab) { CALLN(A_SsSeqOpen, P(a), S(vab)); return (short)ret_; }
void SsSeqClose(short s) { CALLN(A_SsSeqClose, S(s)); }
void SsSeqPlay(short s, char m, short n) { CALLN(A_SsSeqPlay, S(s), S(m), S(n)); }
void SsSeqStop(short s) { CALLN(A_SsSeqStop, S(s)); }
void SsSeqSetVol(short s, short l, short r) { CALLN(A_SsSeqSetVol, S(s), S(l), S(r)); }
void SsUtAllKeyOff(short m) { CALLN(A_SsUtAllKeyOff, S(m)); }
short SsUtAutoVol(short a, short b, short c, short d) { CALLN(A_SsUtAutoVol, S(a), S(b), S(c), S(d)); return (short)ret_; }
unsigned long SsUtGetVBaddrInSB(short id) { CALLN(A_SsUtGetVBaddrInSB, S(id)); return ret_; }
short SsUtKeyOffV(short v) { CALLN(A_SsUtKeyOffV, S(v)); return (short)ret_; }
short SsUtKeyOnV(short voice, short vab, short prog, short tone, short note, short fine, short voll, short volr)
{ CALLN(A_SsUtKeyOnV, S(voice), S(vab), S(prog), S(tone), S(note), S(fine), S(voll), S(volr)); return (short)ret_; }
long SpuClearReverbWorkArea(long m) { CALLN(A_SpuClearReverbWorkArea, S(m)); return (long)ret_; }
long SpuGetKeyStatus(unsigned long v) { CALLN(A_SpuGetKeyStatus, (uint32_t)v); return (long)ret_; }
long SpuSetReverb(long o) { CALLN(A_SpuSetReverb, S(o)); return (long)ret_; }
long SpuSetReverbDepth(void *a) { CALLN(A_SpuSetReverbDepth, P(a)); return (long)ret_; }
long SpuSetReverbModeParam(void *a) { CALLN(A_SpuSetReverbModeParam, P(a)); return (long)ret_; }
unsigned long SpuSetReverbVoice(long o, unsigned long v) { CALLN(A_SpuSetReverbVoice, S(o), (uint32_t)v); return ret_; }

/* ---------- sounds of the port (scenes of the finishers): samples of their own, mixed after the SPU ---------- */
static struct { const int16_t *pcm; int n, volume; uint32_t step; uint64_t at; } own_voice[24];
/* 0..127 as in the console; the same voice again cuts what it was playing. The samples must stay in memory */
void dw_pcm_play(int voice, const int16_t *pcm, int n, int rate, int volume)
{
    if (voice < 0 || voice >= 24) return;
    own_voice[voice].pcm = pcm; own_voice[voice].n = n; own_voice[voice].at = 0;
    own_voice[voice].volume = volume < 0 ? 0 : volume > 127 ? 127 : volume;
    own_voice[voice].step = (uint32_t)((uint64_t)(rate < 1 ? 1 : rate) * 65536 / 44100);
}
static void own_mix(int16_t *out, int frames)
{
    int v, i, k;
    for (v = 0; v < 24; v++) {
        if (!own_voice[v].pcm) continue;
        for (i = 0; i < frames; i++) {
            uint32_t p = (uint32_t)(own_voice[v].at >> 16), f = (uint32_t)(own_voice[v].at & 0xffff);
            int a, x;
            if ((int)p + 1 >= own_voice[v].n) { own_voice[v].pcm = NULL; break; }
            a = own_voice[v].pcm[p];
            x = (a + (int)(((int64_t)(own_voice[v].pcm[p + 1] - a) * f) >> 16)) * own_voice[v].volume / 400;
            for (k = 0; k < 2; k++) { int y = out[i * 2 + k] + x; out[i * 2 + k] = (int16_t)(y < -32768 ? -32768 : y > 32767 ? 32767 : y); }
            own_voice[v].at += own_voice[v].step;
        }
    }
}

/* ---------- every VSync: libsnd callbacks + audio ---------- */
static void emit(int16_t *pcm, int frames)
{
    extern void dw_xa_mix(int16_t *pcm, int frames);
    dw_xa_mix(pcm, frames);
    own_mix(pcm, frames);
    if (dw_cfg.volume < 100) {          /* master volume from DigimonWorld.ini */
        int i;
        for (i = 0; i < frames * 2; i++) pcm[i] = (int16_t)(pcm[i] * dw_cfg.volume / 100);
    }
    if (dw_audio_sink) dw_audio_sink(pcm, frames);
    if (wav) { fwrite(pcm, 4, (size_t)frames, wav); wav_bytes += (uint32_t)frames * 4; }
}

void dw_snd_vsync(void)
{
    static int16_t pcm[2 * 800];
    static uint32_t sample_acc;
    uint32_t nticks = 0, total, done = 0, i;
    if (!ready || broken || busy || dw_audio_off) return;
    if (vsync_fn) { busy = 1; mips_call(&cpu, vsync_fn, NULL, 0); busy = 0; }
    /* counter 2 (irq 6): system clock / 8 */
    if (irq_fn[6] && rcnt_target[2]) {
        tick_acc += 4233600u / 60u;
        nticks = tick_acc / rcnt_target[2];
        tick_acc %= rcnt_target[2];
        if (nticks > 16) nticks = 16;
    }
    sample_acc += 44100;
    total = sample_acc / 60;
    sample_acc %= 60;
    for (i = 0; i <= nticks; i++) {
        uint32_t upto = nticks ? total * i / nticks : total, n = upto - done;
        if (i > 0) {
            busy = 1; mips_call(&cpu, irq_fn[6], NULL, 0); busy = 0;
            if (cpu.err) { fprintf(stderr, "[sound] error in the original sequencer (%s); sound off\n", cpu.errmsg); broken = 1; return; }
        }
        if (n) { spu_render(pcm, (int)n); emit(pcm, (int)n); done += n; }
    }
    if (done < total) { spu_render(pcm, (int)(total - done)); emit(pcm, (int)(total - done)); }
}

void dw_snd_close(void)
{
    if (wav) {
        uint8_t h[44];
        uint32_t v;
        memcpy(h, "RIFF", 4); v = 36 + wav_bytes; memcpy(h + 4, &v, 4); memcpy(h + 8, "WAVEfmt ", 8);
        v = 16; memcpy(h + 16, &v, 4); h[20] = 1; h[21] = 0; h[22] = 2; h[23] = 0;
        v = 44100; memcpy(h + 24, &v, 4); v = 44100 * 4; memcpy(h + 28, &v, 4); h[32] = 4; h[33] = 0; h[34] = 16; h[35] = 0;
        memcpy(h + 36, "data", 4); memcpy(h + 40, &wav_bytes, 4);
        fseek(wav, 0, SEEK_SET); fwrite(h, 1, 44, wav); fclose(wav); wav = NULL;
    }
}
