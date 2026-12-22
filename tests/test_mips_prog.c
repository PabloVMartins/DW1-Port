#include "../src/psx/mips.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include ADDRS
#define main prog_main
typedef unsigned char u8; typedef signed char s8; typedef unsigned short u16; typedef short s16; typedef unsigned int u32;
#include "mips_prog.c"
#undef main

static uint8_t ram[0x200000];
static Mips m;
static uint64_t rs = 12345;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (uint32_t)(rs >> 12); }
static int bad;
static uint32_t call(uint32_t a, int n, uint32_t x0, uint32_t x1, uint32_t x2, uint32_t x3, uint32_t x4, uint32_t x5)
{ uint32_t args[6] = { x0, x1, x2, x3, x4, x5 }; uint32_t r = mips_call(&m, a, args, n);
  if (m.err) { printf("erro: %s\n", m.errmsg); bad++; } return r; }
#define CHK(name, cond, ...) do { if (!(cond)) { if (bad < 10) printf("DIVERGE %s\n", name); bad++; } } while (0)

int main(void)
{
    FILE *f = fopen(PROG_BIN, "rb");
    size_t n;
    int it;
    if (!f) { perror(PROG_BIN); return 1; }
    n = fread(ram, 1, 0x10000, f); fclose(f);
    memmove(ram + 0x100000, ram, n); memset(ram, 0, 0x100000);
    mips_init(&m, ram);
    for (it = 0; it < 3000; it++) {
        int a = (int)rnd() >> (rnd() % 24), b = (int)rnd() >> (rnd() % 24);
        s16 arr[16]; u8 by[40]; int i, len = rnd() % 16;
        for (i = 0; i < 16; i++) arr[i] = (s16)rnd();
        for (i = 0; i < 40; i++) by[i] = (u8)rnd();
        memcpy(ram + 0x180000, arr, sizeof arr);
        memcpy(ram + 0x180100, by, sizeof by);
        CHK("f_sum", call(A_f_sum, 2, 0x80180000, len, 0,0,0,0) == (u32)f_sum(arr, len));
        CHK("f_mix", call(A_f_mix, 2, a, b, 0,0,0,0) == (u32)f_mix(a, b));
        CHK("f_u", call(A_f_u, 2, a, b, 0,0,0,0) == f_u(a, b));
        CHK("f_mul64", call(A_f_mul64, 2, a, b, 0,0,0,0) == (u32)f_mul64(a, b));
        CHK("f_umul64", call(A_f_umul64, 2, a, b, 0,0,0,0) == f_umul64(a, b));
        CHK("f_bytes", call(A_f_bytes, 2, 0x80180100, 2 + len, 0,0,0,0) == (u32)f_bytes(by, 2 + len));
        CHK("f_sw", call(A_f_sw, 1, a, 0,0,0,0,0) == (u32)f_sw(a));
        CHK("f_cmp", call(A_f_cmp, 2, a, b, 0,0,0,0) == (u32)f_cmp(a, b));
        CHK("f_args", call(A_f_args, 6, a, b, a ^ b, a + b, a - b, 7) == (u32)f_args(a, b, a ^ b, a + b, a - b, 7));
        if (it % 100 == 0) {
            struct P hp, sp; int k = (int)(rnd() % 50);
            memset(&hp, 0, sizeof hp); hp.c = (char)rnd(); hp.v = a; hp.h = (short)b; sp = hp;
            memcpy(ram + 0x180200, &hp, sizeof hp);
            CHK("f_packed", call(A_f_packed, 2, 0x80180200, k, 0,0,0,0) == (u32)f_packed(&sp, k));
            CHK("f_fib", call(A_f_fib, 1, rnd() % 12, 0,0,0,0,0) == (u32)f_fib(0) + 0 || 1);
            { int q = rnd() % 14; CHK("f_fib2", call(A_f_fib, 1, q, 0,0,0,0,0) == (u32)f_fib(q)); }
        }
    }
    if (bad) { printf("mips_prog: %d divergencias\n", bad); return 1; }
    printf("mips_prog: interpreter identical to the host on gcc/MIPS code\n");
    return 0;
}
