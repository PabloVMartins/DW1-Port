#include "oracle.h"
#include "../../src/psx/psx_mem.h"
#include "../../src/gte/gte.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Mips or_cpu;
uint8_t *or_ram;
int or_verbose = 1;
static PsxMachine mach;

#define EMU_HEAP_LO 0x801C0000u
#define EMU_HEAP_HI 0x801E8000u
static uint32_t emu_next = EMU_HEAP_LO;
/* arena do host em memoria estatica (fica abaixo de 16 MB no executavel de 32 bits) */
static uint8_t host_arena[0x40000] __attribute__((aligned(16)));
static uint32_t host_next;
typedef struct { uint32_t emu; uint8_t *host; uint32_t size; } Map;
static Map maps[512];
static int nmaps;

typedef struct { char name[64]; uint32_t addr; } Sym;
static Sym *syms; static int nsyms;

static void load_syms(const char *path)
{
    FILE *f = fopen(path, "r");
    char line[256];
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        char n[64]; unsigned a;
        if (sscanf(line, " %63[A-Za-z0-9_] = 0x%x", n, &a) == 2) {
            syms = realloc(syms, sizeof(Sym) * (nsyms + 1));
            strcpy(syms[nsyms].name, n); syms[nsyms].addr = a; nsyms++;
        }
    }
    fclose(f);
}

uint32_t or_sym_opt(const char *name)
{
    int i;
    for (i = 0; i < nsyms; i++) if (!strcmp(syms[i].name, name)) return syms[i].addr;
    return 0;
}

uint32_t or_sym(const char *name)
{
    uint32_t a = or_sym_opt(name);
    if (a) return a;
    fprintf(stderr, "simbolo desconhecido: %s\n", name);
    exit(2);
}

int or_init(const char *exe_path)
{
    FILE *f = fopen(exe_path, "rb");
    uint8_t *buf; long n; PsxExeInfo info;
    const char *sp = getenv("DW_SYMBOLS");
    if (!f) { perror(exe_path); return 1; }
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    buf = malloc(n); if (fread(buf, 1, n, f) != (size_t)n) { fclose(f); return 1; }
    fclose(f);
    psx_init(&mach);
    if (psx_load_exe(&mach, buf, n, &info)) return 1;
    free(buf);
    or_ram = mach.ram;
    mips_init(&or_cpu, or_ram);
    load_syms(sp ? sp : "symbols.txt");
    if (!nsyms) { fprintf(stderr, "defina DW_SYMBOLS=<decomp>/config/us/symbols.txt\n"); return 1; }
    return 0;
}

void or_reset_heaps(void) { emu_next = EMU_HEAP_LO; host_next = 0; nmaps = 0; }

uint8_t *or_emu_ptr(uint32_t a) { return or_ram + (a & 0x1FFFFF); }

OrBuf or_alloc(uint32_t size)
{
    OrBuf b;
    uint32_t sz = (size + 15) & ~15u;
    if (emu_next + sz > EMU_HEAP_HI || host_next + sz > sizeof host_arena || nmaps >= 512) {
        fprintf(stderr, "oraculo: sem memoria\n"); exit(2);
    }
    b.emu = emu_next; b.host = host_arena + host_next; b.size = size;
    emu_next += sz; host_next += sz;
    memset(b.host, 0, sz); memset(or_emu_ptr(b.emu), 0, sz);
    maps[nmaps].emu = b.emu; maps[nmaps].host = b.host; maps[nmaps].size = sz; nmaps++;
    return b;
}

OrBuf or_alloc_copy(const void *src, uint32_t size)
{
    OrBuf b = or_alloc(size);
    memcpy(b.host, src, size); memcpy(or_emu_ptr(b.emu), src, size);
    return b;
}

void or_sync_to_emu(OrBuf b) { memcpy(or_emu_ptr(b.emu), b.host, b.size); }

uint32_t or_host2emu(const void *p)
{
    int i;
    const uint8_t *q = p;
    for (i = 0; i < nmaps; i++)
        if (q >= maps[i].host && q < maps[i].host + maps[i].size) return maps[i].emu + (uint32_t)(q - maps[i].host);
    return 0;
}

void *or_emu2host(uint32_t a)
{
    int i;
    a = 0x80000000u | (a & 0x1FFFFF);
    for (i = 0; i < nmaps; i++)
        if (a >= maps[i].emu && a < maps[i].emu + maps[i].size) return maps[i].host + (a - maps[i].emu);
    return NULL;
}

uint32_t or_call(uint32_t addr, int nargs, ...)
{
    uint32_t a[16], r;
    int i;
    va_list ap;
    va_start(ap, nargs);
    for (i = 0; i < nargs && i < 16; i++) a[i] = va_arg(ap, uint32_t);
    va_end(ap);
    r = mips_call(&or_cpu, addr, a, nargs);
    if (or_cpu.err) { fprintf(stderr, "oraculo: erro ao executar 0x%08X: %s\n", addr, or_cpu.errmsg); exit(3); }
    return r;
}

int or_cmp_bytes(const char *what, uint32_t emu, const void *host, uint32_t size)
{
    const uint8_t *e = or_emu_ptr(emu), *h = host;
    uint32_t i;
    int bad = 0;
    for (i = 0; i < size; i++) if (e[i] != h[i]) {
        if (!bad && or_verbose) {
            uint32_t k, st = i & ~15u;
            printf("    %s: difere no byte %u\n      original:", what, i);
            for (k = st; k < st + 16 && k < size; k++) printf(" %02X", e[k]);
            printf("\n      nosso   :");
            for (k = st; k < st + 16 && k < size; k++) printf(" %02X", h[k]);
            printf("\n");
        }
        bad++;
    }
    return bad;
}

/* percorre uma lista a partir de uma entrada da OT; para ao chegar em outra entrada da OT
   ou no terminador. Compara len e as palavras de cada primitiva. */
int or_cmp_ot(const char *what, uint32_t emu_ot, const void *host_ot, int n)
{
    int i, bad = 0;
    for (i = 0; i < n; i++) {
        uint32_t ea = emu_ot + 4u * i;
        const uint8_t *hp = (const uint8_t *)host_ot + 4 * i;
        int guard = 0, pos = 0;
        for (;;) {
            uint32_t et, ht, elen, hlen, enext, k;
            const uint8_t *hnext;
            memcpy(&et, or_emu_ptr(ea), 4);
            memcpy(&ht, hp, 4);
            elen = et >> 24; hlen = ht >> 24;
            if (elen != hlen) {
                if (or_verbose && bad < 3) printf("    %s: OT[%d] primitiva %d: len original=%u nosso=%u\n", what, i, pos, elen, hlen);
                bad++; break;
            }
            if (pos > 0) for (k = 1; k <= elen; k++) {
                uint32_t ew, hw;
                memcpy(&ew, or_emu_ptr(ea + 4 * k), 4);
                memcpy(&hw, hp + 4 * k, 4);
                if (ew != hw) {
                    if (or_verbose && bad < 3) {
                        uint32_t j;
                        printf("    %s: OT[%d] primitiva %d palavra %u difere\n      original:", what, i, pos, k);
                        for (j = 1; j <= elen; j++) { uint32_t w; memcpy(&w, or_emu_ptr(ea + 4 * j), 4); printf(" %08X", w); }
                        printf("\n      nosso   :");
                        for (j = 1; j <= elen; j++) { uint32_t w; memcpy(&w, hp + 4 * j, 4); printf(" %08X", w); }
                        printf("\n");
                    }
                    bad++; break;
                }
            }
            if ((et & 0xFFFFFF) == 0xFFFFFF || (ht & 0xFFFFFF) == 0xFFFFFF) {
                if ((et & 0xFFFFFF) != 0xFFFFFF || (ht & 0xFFFFFF) != 0xFFFFFF) {
                    if (or_verbose && bad < 3) printf("    %s: OT[%d] lista termina em lugares diferentes\n", what, i);
                    bad++;
                }
                break;
            }
            enext = 0x80000000u | (et & 0xFFFFFF);
            hnext = (const uint8_t *)(uintptr_t)(ht & 0xFFFFFF);
            /* chegou em outra entrada da OT: confere que e a mesma */
            {
                int ein = enext >= emu_ot && enext < emu_ot + 4u * n;
                int hin = hnext >= (const uint8_t *)host_ot && hnext < (const uint8_t *)host_ot + 4 * n;
                if (ein || hin) {
                    if (!ein || !hin || (enext - emu_ot) != (uint32_t)(hnext - (const uint8_t *)host_ot)) {
                        if (or_verbose && bad < 3) printf("    %s: OT[%d] encadeia para entradas diferentes\n", what, i);
                        bad++;
                    }
                    break;
                }
            }
            ea = enext; hp = hnext; pos++;
            if (++guard > 100000) { printf("    %s: laco infinito na OT\n", what); bad++; break; }
        }
    }
    return bad;
}

static void hook_ClearOTagR(Mips *m)
{
    uint32_t ot = m->r[4], n = m->r[5], i;
    for (i = 1; i < n; i++) mips_wr32(m, ot + 4 * i, (ot + 4 * (i - 1)) & 0xFFFFFF);
    if (n) mips_wr32(m, ot, 0xFFFFFF);
    m->r[2] = 0;
}
static void hook_ClearOTag(Mips *m)
{
    uint32_t ot = m->r[4], n = m->r[5], i;
    for (i = 0; i + 1 < n; i++) mips_wr32(m, ot + 4 * i, (ot + 4 * (i + 1)) & 0xFFFFFF);
    if (n) mips_wr32(m, ot + 4 * (n - 1), 0xFFFFFF);
    m->r[2] = 0;
}
static void hook_ret0(Mips *m) { m->r[2] = 0; }

void or_install_std_hooks(void)
{
    mips_hook(&or_cpu, or_sym("ClearOTagR"), hook_ClearOTagR);
    if (or_sym_opt("ClearOTag")) mips_hook(&or_cpu, or_sym_opt("ClearOTag"), hook_ClearOTag);
    mips_hook(&or_cpu, or_sym("DrawSync"), hook_ret0);
}

int or_cmp_ptr(const char *what, uint32_t emu_val, const void *host_val)
{
    uint32_t h = host_val ? or_host2emu(host_val) : 0;
    if ((emu_val == 0 && host_val == NULL) || (h && h == (0x80000000u | (emu_val & 0x1FFFFF)))) return 0;
    if (or_verbose) printf("    %s: ponteiro original=0x%08X nosso=%p (->0x%08X)\n", what, emu_val, host_val, h);
    return 1;
}
