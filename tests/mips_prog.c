/* Programa de teste compilado para MIPS I (e tambem para o host) para validar o interpretador. */
typedef unsigned char u8; typedef signed char s8; typedef unsigned short u16; typedef short s16;
typedef unsigned int u32;

int f_sum(const s16 *p, int n) { int i, s = 0; for (i = 0; i < n; i++) s += p[i] * (i + 1); return s; }
int f_mix(int a, int b) { int d = b | 1; return ((a * b) >> 3) ^ (a / d) + a % d; }
u32 f_u(u32 a, u32 b) { u32 d = b | 1; return a / d + a % d + (a < b) + (a >> 3) + (a << 5); }
int f_mul64(int a, int b) { long long v = (long long)a * b >> 7; return (int)v ^ (int)(v >> 32); }
u32 f_umul64(u32 a, u32 b) { unsigned long long v = (unsigned long long)a * b; return (u32)(v >> 20) + (u32)v; }
int f_bytes(const u8 *p, int n)
{
    int i, s = 0;
    for (i = 0; i < n; i++) s = s * 31 + p[i] + (s8)p[i] + *(const s16 *)(p + (i & ~1));
    return s;
}
int f_fib(int n) { return n < 2 ? n : f_fib(n - 1) + f_fib(n - 2); }
int f_sw(int x)
{
    switch (x & 7) { case 0: return 11; case 1: return x * 3; case 2: return x - 9; case 3: return x ^ 0x55;
                     case 4: return -x; case 5: return x << 2; case 6: return 1000; default: return x >> 1; }
}
struct __attribute__((packed)) P { char c; int v; short h; };
int f_packed(struct P *p, int k) { p->v += k; p->h = (short)(p->h * k); return p->v + p->h + p->c; }
int f_cmp(int a, int b) { return (a < b) + 2 * (a <= b) + 4 * ((u32)a < (u32)b) + 8 * (a == b) + 16 * (a > b); }
int f_args(int a, int b, int c, int d, int e, int f) { return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f; }
