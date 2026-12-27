#define _GNU_SOURCE
/* Emulation of "null page" accesses.
   On the PS1 the addresses 0x00000000.. are valid RAM (a mirror), and the game's original code
   reads fields of NULL pointers in some places without crashing. On the PC that raises an exception.
   This handler decodes the x86 (32-bit) instruction that faulted, emulates the READ with
   a value from a zeroed fake page (writes are discarded) and carries on.
   Covers the forms gcc generates for field accesses: mov/movzx/movsx, arithmetic
   and logic operations with memory, cmp/test, push and simple writes. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "psx_platform.h"

#define NULL_LIMIT 0x10000u          /* faixa considerada "ponteiro nulo + deslocamento" */
static uint8_t fake_low[NULL_LIMIT + 16];
static unsigned long hits;

typedef struct { uint32_t *r[8]; uint32_t *eip, *eflags; } Regs;

static uint32_t rd_reg(Regs *x, int i, int sz)
{
    if (sz == 1) return i < 4 ? (*x->r[i] & 0xFF) : ((*x->r[i - 4] >> 8) & 0xFF);
    if (sz == 2) return *x->r[i] & 0xFFFF;
    return *x->r[i];
}
static void wr_reg(Regs *x, int i, int sz, uint32_t v)
{
    if (sz == 1) {
        if (i < 4) *x->r[i] = (*x->r[i] & ~0xFFu) | (v & 0xFF);
        else *x->r[i - 4] = (*x->r[i - 4] & ~0xFF00u) | ((v & 0xFF) << 8);
    } else if (sz == 2) *x->r[i] = (*x->r[i] & ~0xFFFFu) | (v & 0xFFFF);
    else *x->r[i] = v;
}

/* flags of an arithmetic/logic operation (op: 0 add,1 or,4 and,5 sub,6 xor,7 cmp, 8 test) */
static void set_flags(Regs *x, int op, uint32_t a, uint32_t b, int sz)
{
    uint32_t mask = sz == 1 ? 0xFFu : sz == 2 ? 0xFFFFu : 0xFFFFFFFFu, sign = (mask >> 1) + 1;
    uint32_t r, f = *x->eflags & ~0x8D5u, cf = 0, of = 0, p, i, bits = 0;
    a &= mask; b &= mask;
    switch (op) {
    case 0: r = (a + b) & mask; cf = r < a; of = (~(a ^ b) & (a ^ r) & sign) != 0; break;
    case 5: case 7: r = (a - b) & mask; cf = a < b; of = ((a ^ b) & (a ^ r) & sign) != 0; break;
    case 1: r = a | b; break;
    case 6: r = a ^ b; break;
    default: r = a & b; break;
    }
    p = r & 0xFF;
    for (i = 0; i < 8; i++) bits += (p >> i) & 1;
    if (cf) f |= 0x1;
    if (!(bits & 1)) f |= 0x4;
    if ((op == 0 || op == 5 || op == 7) && ((a ^ b ^ r) & 0x10)) f |= 0x10;
    if (r == 0) f |= 0x40;
    if (r & sign) f |= 0x80;
    if (of) f |= 0x800;
    *x->eflags = f;
}

/* reads the memory operand (the fault address) from the fake page */
/* on the PS1 address 0 is the start of RAM: reads and writes go to the RAM window */
static uint8_t *low_mem(void) { return dw_psx_ram ? dw_psx_ram : fake_low; }
static uint32_t mem_val(uint32_t addr, int sz)
{
    uint32_t v = 0;
    if (addr < NULL_LIMIT) memcpy(&v, low_mem() + addr, (size_t)sz);
    return v;
}
static void mem_set(uint32_t addr, uint32_t v, int sz)
{
    if (addr < NULL_LIMIT) memcpy(low_mem() + addr, &v, (size_t)sz);
}

/* returns 1 if it emulated the instruction */
int dw_nullpage_emulate(Regs *x, uint32_t fault_addr)
{
    const uint8_t *p = (const uint8_t *)(uintptr_t)*x->eip, *start = p;
    int opsz = 4, op, two = 0, modrm, mod, reg, rm, imm_sz = 0;
    uint32_t imm = 0, m;
    if (fault_addr >= NULL_LIMIT) return 0;
    while (*p == 0x66 || *p == 0x2E || *p == 0x3E || *p == 0x26 || *p == 0x36) { if (*p == 0x66) opsz = 2; p++; }
    op = *p++;
    if (op == 0x0F) { two = 1; op = *p++; }
    modrm = *p++;
    mod = modrm >> 6; reg = (modrm >> 3) & 7; rm = modrm & 7;
    if (mod == 3) return 0;
    if (rm == 4) { int sib = *p++; if (mod == 0 && (sib & 7) == 5) p += 4; }
    if (mod == 1) p += 1; else if (mod == 2) p += 4; else if (mod == 0 && rm == 5) p += 4;
    if (!two) {
        int bsz = (op & 1) ? opsz : 1;
        switch (op) {
        case 0x8B: case 0x8A:                     /* mov r, [m] */
            wr_reg(x, reg, bsz, mem_val(fault_addr, bsz)); break;
        case 0x03: case 0x0B: case 0x23: case 0x2B: case 0x33: case 0x3B:
        case 0x02: case 0x0A: case 0x22: case 0x2A: case 0x32: case 0x3A: { /* op r, [m] */
            int o = (op >> 3) & 7;
            uint32_t a = rd_reg(x, reg, bsz), b = mem_val(fault_addr, bsz), r;
            set_flags(x, o, a, b, bsz);
            r = o == 0 ? a + b : o == 1 ? (a | b) : o == 4 ? (a & b) : o == 5 ? a - b : o == 6 ? (a ^ b) : a;
            if (o != 7) wr_reg(x, reg, bsz, r);
            break; }
        case 0x39: case 0x38:                     /* cmp [m], r */
            set_flags(x, 7, mem_val(fault_addr, bsz), rd_reg(x, reg, bsz), bsz); break;
        case 0x85: case 0x84:                     /* test [m], r */
            set_flags(x, 8, mem_val(fault_addr, bsz), rd_reg(x, reg, bsz), bsz); break;
        case 0x80: case 0x81: case 0x83:          /* group 1 with immediate */
            imm_sz = op == 0x81 ? opsz : 1;
            imm = imm_sz == 1 ? (uint32_t)(int32_t)(int8_t)*p : imm_sz == 2 ? (uint32_t)(p[0] | (p[1] << 8)) : (uint32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24));
            p += imm_sz;
            m = mem_val(fault_addr, op == 0x80 ? 1 : opsz);
            if (reg == 7) set_flags(x, 7, m, imm, op == 0x80 ? 1 : opsz);
            else set_flags(x, reg == 0 ? 0 : reg == 1 ? 1 : reg == 4 ? 4 : reg == 5 ? 5 : reg == 6 ? 6 : 1, m, imm, op == 0x80 ? 1 : opsz);
            break;                                /* escrita descartada */
        case 0xF6: case 0xF7:                     /* test [m], imm (/0) */
            if (reg != 0) return 0;
            imm_sz = op == 0xF6 ? 1 : opsz;
            imm = imm_sz == 1 ? p[0] : imm_sz == 2 ? (uint32_t)(p[0] | (p[1] << 8)) : (uint32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24));
            p += imm_sz;
            set_flags(x, 8, mem_val(fault_addr, imm_sz), imm, imm_sz);
            break;
        case 0x6B: case 0x69:                     /* imul r, [m], imm */
            imm_sz = op == 0x6B ? 1 : opsz;
            imm = imm_sz == 1 ? (uint32_t)(int32_t)(int8_t)*p : imm_sz == 2 ? (uint32_t)(p[0] | (p[1] << 8)) : (uint32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24));
            p += imm_sz;
            wr_reg(x, reg, opsz, mem_val(fault_addr, opsz) * imm);
            break;
        case 0x89: case 0x88:                     /* mov [m], r */
            mem_set(fault_addr, rd_reg(x, reg, (op & 1) ? opsz : 1), (op & 1) ? opsz : 1); break;
        case 0xC7: mem_set(fault_addr, opsz == 2 ? (uint32_t)(p[0] | (p[1] << 8)) : (uint32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24)), opsz); p += opsz; break;
        case 0xC6: mem_set(fault_addr, p[0], 1); p += 1; break;
        case 0xFF:
            if (reg == 6) {                       /* push [m] */
                *x->r[4] -= 4;
                *(uint32_t *)(uintptr_t)*x->r[4] = mem_val(fault_addr, 4);
            } else if (reg > 1) return 0;         /* inc/dec [m]: descartado */
            break;
        default: return 0;
        }
    } else {
        switch (op) {
        case 0xAF: wr_reg(x, reg, opsz, rd_reg(x, reg, opsz) * mem_val(fault_addr, opsz)); break;   /* imul r, [m] */
        case 0xB6: wr_reg(x, reg, opsz, mem_val(fault_addr, 1)); break;
        case 0xB7: wr_reg(x, reg, opsz, mem_val(fault_addr, 2)); break;
        case 0xBE: wr_reg(x, reg, opsz, (uint32_t)(int32_t)(int8_t)mem_val(fault_addr, 1)); break;
        case 0xBF: wr_reg(x, reg, opsz, (uint32_t)(int32_t)(int16_t)mem_val(fault_addr, 2)); break;
        default: return 0;
        }
    }
    hits++;
    if (dw_debug && hits <= 40) fprintf(stderr, "[null] access to address 0x%X emulated at eip=%p\n", fault_addr, (void *)start);
    *x->eip = (uint32_t)(uintptr_t)p;
    return 1;
}

/* Division by zero / overflow (INT_MIN / -1). The PS1 MIPS has no exception: the result
   is quotient = -1 (dividend >= 0) or 1 (negative), remainder = dividend; unsigned: quotient
   0xFFFFFFFF. The game's original code relies on this (e.g. healing particles).
   Emulates div/idiv (F6/F7 /6 /7) with the MIPS result and carries on. */
static unsigned long div_hits;
int dw_div_emulate(Regs *x)
{
    const uint8_t *p = (const uint8_t *)(uintptr_t)*x->eip, *start = p;
    int opsz = 4, op, modrm, mod, reg, rm, sgn;
    uint32_t a, b, q, r;
    while (*p == 0x66 || *p == 0x2E || *p == 0x3E || *p == 0x26 || *p == 0x36) { if (*p == 0x66) opsz = 2; p++; }
    op = *p++;
    if (op != 0xF6 && op != 0xF7) return 0;
    if (op == 0xF6) opsz = 1;
    modrm = *p++;
    mod = modrm >> 6; reg = (modrm >> 3) & 7; rm = modrm & 7;
    if (reg != 6 && reg != 7) return 0;
    sgn = reg == 7;
    if (mod == 3) b = rd_reg(x, rm, opsz);
    else {
        uint32_t ea = 0;
        if (rm == 4) {
            int sib = *p++, base = sib & 7, idx = (sib >> 3) & 7, sc = sib >> 6;
            if (idx != 4) ea += *x->r[idx] << sc;
            if (mod == 0 && base == 5) { ea += (uint32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24)); p += 4; }
            else ea += *x->r[base];
        } else if (mod == 0 && rm == 5) { ea = (uint32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24)); p += 4; }
        else ea = *x->r[rm];
        if (mod == 1) { ea += (uint32_t)(int32_t)(int8_t)*p; p += 1; }
        else if (mod == 2) { ea += (uint32_t)(p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24)); p += 4; }
        b = 0;
        memcpy(&b, (const void *)(uintptr_t)ea, (size_t)opsz);
    }
    if (opsz == 1) a = *x->r[0] & 0xFFFF;
    else a = rd_reg(x, 0, opsz);
    if (sgn) {
        int32_t sa = opsz == 4 ? (int32_t)a : opsz == 2 ? (int16_t)a : (int16_t)a;
        int32_t sb = opsz == 4 ? (int32_t)b : opsz == 2 ? (int16_t)b : (int8_t)b;
        if (sb == 0) { q = sa >= 0 ? 0xFFFFFFFFu : 1; r = (uint32_t)sa; }
        else if (sb == -1) { q = (uint32_t)(-(int64_t)sa); r = 0; }
        else { q = (uint32_t)(sa / sb); r = (uint32_t)(sa % sb); }
    } else {
        if (b == 0) { q = 0xFFFFFFFFu; r = a; }
        else { q = a / b; r = a % b; }
    }
    if (opsz == 1) *x->r[0] = (*x->r[0] & ~0xFFFFu) | (q & 0xFF) | ((r & 0xFF) << 8);
    else { wr_reg(x, 0, opsz, q); wr_reg(x, 2, opsz, r); }
    div_hits++;
    if (dw_debug && div_hits <= 20) fprintf(stderr, "[div] division by zero/overflow emulated (MIPS result) at eip=%p\n", (void *)start);
    *x->eip = (uint32_t)(uintptr_t)p;
    return 1;
}

#ifdef _WIN32
#include <windows.h>
static LONG CALLBACK veh(PEXCEPTION_POINTERS e)
{
    Regs x;
    CONTEXT *c = e->ContextRecord;
    DWORD code = e->ExceptionRecord->ExceptionCode;
    if (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_INT_DIVIDE_BY_ZERO && code != EXCEPTION_INT_OVERFLOW)
        return EXCEPTION_CONTINUE_SEARCH;
    {   /* only the game code (the executable) depends on the PS1; drivers and DLLs have their own exceptions */
        extern char __ImageBase;
        static uintptr_t lo, hi, clo, chi;
        if (!hi) {
            IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(&__ImageBase + ((IMAGE_DOS_HEADER *)&__ImageBase)->e_lfanew);
            HMODULE crt = GetModuleHandleA("msvcrt.dll");   /* memcpy/strlen called by the game */
            lo = (uintptr_t)&__ImageBase; hi = lo + nt->OptionalHeader.SizeOfImage;
            if (crt) {
                IMAGE_NT_HEADERS *n2 = (IMAGE_NT_HEADERS *)((char *)crt + ((IMAGE_DOS_HEADER *)crt)->e_lfanew);
                clo = (uintptr_t)crt; chi = clo + n2->OptionalHeader.SizeOfImage;
            }
        }
        if ((c->Eip < lo || c->Eip >= hi) && (c->Eip < clo || c->Eip >= chi)) return EXCEPTION_CONTINUE_SEARCH;
    }
    x.r[0] = (uint32_t *)&c->Eax; x.r[1] = (uint32_t *)&c->Ecx; x.r[2] = (uint32_t *)&c->Edx; x.r[3] = (uint32_t *)&c->Ebx;
    x.r[4] = (uint32_t *)&c->Esp; x.r[5] = (uint32_t *)&c->Ebp; x.r[6] = (uint32_t *)&c->Esi; x.r[7] = (uint32_t *)&c->Edi;
    x.eip = (uint32_t *)&c->Eip; x.eflags = (uint32_t *)&c->EFlags;
    if (code != EXCEPTION_ACCESS_VIOLATION) {
        if (dw_div_emulate(&x)) return EXCEPTION_CONTINUE_EXECUTION;
        fprintf(stderr, "FATAL ERROR: invalid division at eip=0x%08X\n", (unsigned)c->Eip);
        return EXCEPTION_CONTINUE_SEARCH;
    }
    if (dw_nullpage_emulate(&x, (uint32_t)e->ExceptionRecord->ExceptionInformation[1])) return EXCEPTION_CONTINUE_EXECUTION;
    fprintf(stderr, "FATAL ERROR: invalid access to 0x%08X at eip=0x%08X\n",
            (unsigned)e->ExceptionRecord->ExceptionInformation[1], (unsigned)c->Eip);
    return EXCEPTION_CONTINUE_SEARCH;
}
static LONG WINAPI last_chance(PEXCEPTION_POINTERS e)
{
    /* unhandled crash: logs where it happened (module + offset) */
    HMODULE m = NULL;
    char nm[MAX_PATH] = "?";
    void *a = e->ExceptionRecord->ExceptionAddress;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)a, &m))
        GetModuleFileNameA(m, nm, sizeof nm);
    fprintf(stderr, "FATAL ERROR: exception 0x%08lX at %p (%s + 0x%lX), address 0x%08lX\n",
            (unsigned long)e->ExceptionRecord->ExceptionCode, a, nm, (unsigned long)((uintptr_t)a - (uintptr_t)m),
            (unsigned long)e->ExceptionRecord->ExceptionInformation[1]);
    fflush(stderr);
    return EXCEPTION_CONTINUE_SEARCH;
}
void dw_nullpage_install(void) { AddVectoredExceptionHandler(1, veh); SetUnhandledExceptionFilter(last_chance); }
#else
#include <signal.h>
#include <ucontext.h>
#include <stdlib.h>
static void on_segv(int sig, siginfo_t *si, void *uc_)
{
    ucontext_t *uc = uc_;
    greg_t *g = uc->uc_mcontext.gregs;
    Regs x;
    x.r[0] = (uint32_t *)&g[REG_EAX]; x.r[1] = (uint32_t *)&g[REG_ECX]; x.r[2] = (uint32_t *)&g[REG_EDX]; x.r[3] = (uint32_t *)&g[REG_EBX];
    x.r[4] = (uint32_t *)&g[REG_ESP]; x.r[5] = (uint32_t *)&g[REG_EBP]; x.r[6] = (uint32_t *)&g[REG_ESI]; x.r[7] = (uint32_t *)&g[REG_EDI];
    x.eip = (uint32_t *)&g[REG_EIP]; x.eflags = (uint32_t *)&g[REG_EFL];
    if (sig == SIGFPE) {
        if (dw_div_emulate(&x)) return;
        fprintf(stderr, "FATAL ERROR: invalid division at eip=0x%08X\n", (unsigned)g[REG_EIP]);
        signal(SIGFPE, SIG_DFL);
        return;
    }
    if (dw_nullpage_emulate(&x, (uint32_t)(uintptr_t)si->si_addr)) return;
    fprintf(stderr, "FATAL ERROR: invalid access to %p at eip=0x%08X\n", si->si_addr, (unsigned)g[REG_EIP]);
    signal(SIGSEGV, SIG_DFL);
}
void dw_nullpage_install(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_segv;
    sa.sa_flags = SA_SIGINFO | SA_NODEFER;
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGFPE, &sa, NULL);
}
#endif
