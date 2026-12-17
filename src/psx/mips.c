#include "mips.h"
#include "../gte/gte.h"
#include <stdio.h>
#include <string.h>

static void fail(Mips *m, const char *what, uint32_t a)
{
    if (!m->err) {
        m->err = 1;
        snprintf(m->errmsg, sizeof m->errmsg, "%s em 0x%08X (pc=0x%08X)", what, a, m->pc);
    }
}

static uint8_t *mem(Mips *m, uint32_t a, int n)
{
    uint32_t p = a & 0x1FFFFFFFu, seg = a >> 29;
    if ((seg == 4 || seg == 5 || (seg == 0 && !m->host_ptrs)) && p + n <= 0x200000u) return m->ram + p;
    if ((seg == 0 || seg == 4) && p >= 0x1F800000u && p + n <= 0x1F800400u) return m->scratch + (p - 0x1F800000u);
    if (m->host_ptrs) {   /* port: o resto e memoria do proprio programa (pilha, globais, heap) */
        if (a >= 0x10000u && (uint64_t)a + n <= 0x100000000ull) return (uint8_t *)(uintptr_t)a;
    }
    fail(m, "acesso a memoria invalido", a);
    return NULL;
}

static int is_io(Mips *m, uint32_t a)
{
    uint32_t p = a & 0x1FFFFFFFu;
    return m->io_rd && p >= 0x1F801000u && p < 0x1F803000u;
}

static uint32_t rd(Mips *m, uint32_t a, int n)
{
    uint8_t *p;
    if (is_io(m, a)) return m->io_rd(a & 0x1FFFFFFFu, n);
    p = mem(m, a, n);
    uint32_t v = 0;
    if (!p) return 0;
    memcpy(&v, p, n);
    return v;
}
static void wr(Mips *m, uint32_t a, uint32_t v, int n)
{
    uint8_t *p;
    if (is_io(m, a)) { m->io_wr(a & 0x1FFFFFFFu, n == 4 ? v : (v & ((1u << (n * 8)) - 1)), n); return; }
    p = mem(m, a, n);
    if (p) memcpy(p, &v, n);
}
uint32_t mips_rd32(Mips *m, uint32_t a) { return rd(m, a, 4); }
void mips_wr32(Mips *m, uint32_t a, uint32_t v) { wr(m, a, v, 4); }

void mips_init(Mips *m, uint8_t *ram)
{
    memset(m, 0, sizeof *m);
    m->ram = ram;
    m->ld_reg = -1;
}

static void step(Mips *m)
{
    uint32_t pc = m->pc, ins, op, rs, rt, rd_, sh, fn, imm, t;
    int32_t simm;
    int wrote = -1;
    int pend = m->ld_reg;
    uint32_t pval = m->ld_val;
    uint8_t *ip = mem(m, pc, 4);
    if (!ip) return;
    memcpy(&ins, ip, 4);
    m->ld_reg = -1;
    m->pc = m->npc;
    m->npc += 4;
    op = ins >> 26; rs = (ins >> 21) & 31; rt = (ins >> 16) & 31; rd_ = (ins >> 11) & 31;
    sh = (ins >> 6) & 31; fn = ins & 63; imm = ins & 0xFFFF; simm = (int16_t)imm;
#define SET(reg, val) do { uint32_t _r = (reg); if (_r) { m->r[_r] = (val); wrote = (int)_r; } } while (0)
#define LOAD(reg, val) do { if ((reg)) { m->ld_reg = (int)(reg); m->ld_val = (val); } } while (0)
#define BR(cond) do { if (cond) m->npc = pc + 4 + ((uint32_t)simm << 2); } while (0)
    switch (op) {
    case 0:
        switch (fn) {
        case 0x00: SET(rd_, m->r[rt] << sh); break;
        case 0x02: SET(rd_, m->r[rt] >> sh); break;
        case 0x03: SET(rd_, (uint32_t)((int32_t)m->r[rt] >> sh)); break;
        case 0x04: SET(rd_, m->r[rt] << (m->r[rs] & 31)); break;
        case 0x06: SET(rd_, m->r[rt] >> (m->r[rs] & 31)); break;
        case 0x07: SET(rd_, (uint32_t)((int32_t)m->r[rt] >> (m->r[rs] & 31))); break;
        case 0x08: m->npc = m->r[rs]; break;
        case 0x09: t = m->r[rs]; SET(rd_, pc + 8); m->npc = t; break;
        case 0x0C: if (m->syscall_nop) { SET(2, 1); break; } fail(m, "syscall/break", pc); break;
        case 0x0D: fail(m, "syscall/break", pc); break;
        case 0x10: SET(rd_, m->hi); break;
        case 0x11: m->hi = m->r[rs]; break;
        case 0x12: SET(rd_, m->lo); break;
        case 0x13: m->lo = m->r[rs]; break;
        case 0x18: { int64_t p = (int64_t)(int32_t)m->r[rs] * (int32_t)m->r[rt]; m->lo = (uint32_t)p; m->hi = (uint32_t)(p >> 32); break; }
        case 0x19: { uint64_t p = (uint64_t)m->r[rs] * m->r[rt]; m->lo = (uint32_t)p; m->hi = (uint32_t)(p >> 32); break; }
        case 0x1A: { int32_t a = (int32_t)m->r[rs], b = (int32_t)m->r[rt];
                     if (b == 0) { m->lo = a < 0 ? 1 : 0xFFFFFFFFu; m->hi = (uint32_t)a; }
                     else if (a == (int32_t)0x80000000 && b == -1) { m->lo = 0x80000000u; m->hi = 0; }
                     else { m->lo = (uint32_t)(a / b); m->hi = (uint32_t)(a % b); } break; }
        case 0x1B: { uint32_t a = m->r[rs], b = m->r[rt];
                     if (b == 0) { m->lo = 0xFFFFFFFFu; m->hi = a; } else { m->lo = a / b; m->hi = a % b; } break; }
        case 0x20: case 0x21: SET(rd_, m->r[rs] + m->r[rt]); break;
        case 0x22: case 0x23: SET(rd_, m->r[rs] - m->r[rt]); break;
        case 0x24: SET(rd_, m->r[rs] & m->r[rt]); break;
        case 0x25: SET(rd_, m->r[rs] | m->r[rt]); break;
        case 0x26: SET(rd_, m->r[rs] ^ m->r[rt]); break;
        case 0x27: SET(rd_, ~(m->r[rs] | m->r[rt])); break;
        case 0x2A: SET(rd_, (int32_t)m->r[rs] < (int32_t)m->r[rt]); break;
        case 0x2B: SET(rd_, m->r[rs] < m->r[rt]); break;
        default: fail(m, "instrucao SPECIAL desconhecida", ins);
        }
        break;
    case 1: {
        int link = (rt & 0x1E) == 0x10, ge = rt & 1;
        int c = ge ? ((int32_t)m->r[rs] >= 0) : ((int32_t)m->r[rs] < 0);
        if (link) SET(31, pc + 8);
        BR(c);
        break; }
    case 2: m->npc = (pc & 0xF0000000u) | ((ins & 0x3FFFFFF) << 2); break;
    case 3: SET(31, pc + 8); m->npc = (pc & 0xF0000000u) | ((ins & 0x3FFFFFF) << 2); break;
    case 4: BR(m->r[rs] == m->r[rt]); break;
    case 5: BR(m->r[rs] != m->r[rt]); break;
    case 6: BR((int32_t)m->r[rs] <= 0); break;
    case 7: BR((int32_t)m->r[rs] > 0); break;
    case 8: case 9: SET(rt, m->r[rs] + (uint32_t)simm); break;
    case 10: SET(rt, (int32_t)m->r[rs] < simm); break;
    case 11: SET(rt, m->r[rs] < (uint32_t)simm); break;
    case 12: SET(rt, m->r[rs] & imm); break;
    case 13: SET(rt, m->r[rs] | imm); break;
    case 14: SET(rt, m->r[rs] ^ imm); break;
    case 15: SET(rt, imm << 16); break;
    case 16: /* COP0: ignorado */
        if (rs == 0) SET(rt, 0);
        break;
    case 18:
        if (ins & (1u << 25)) dw_gte_cop2(ins & 0x1FFFFFFu);
        else switch (rs) {
            case 0: LOAD(rt, dw_gte_mfc2(rd_)); break;
            case 2: LOAD(rt, dw_gte_cfc2(rd_)); break;
            case 4: dw_gte_mtc2(rd_, m->r[rt]); break;
            case 6: dw_gte_ctc2(rd_, m->r[rt]); break;
            default: fail(m, "COP2 desconhecido", ins);
        }
        break;
    case 32: LOAD(rt, (uint32_t)(int32_t)(int8_t)rd(m, m->r[rs] + simm, 1)); break;
    case 33: LOAD(rt, (uint32_t)(int32_t)(int16_t)rd(m, m->r[rs] + simm, 2)); break;
    case 34: { uint32_t a = m->r[rs] + simm, w = rd(m, a & ~3u, 4), cur = (pend == (int)rt) ? pval : m->r[rt];
               int s = (a & 3) * 8; LOAD(rt, (cur & (0x00FFFFFFu >> s)) | (w << (24 - s))); break; }
    case 35: LOAD(rt, rd(m, m->r[rs] + simm, 4)); break;
    case 36: LOAD(rt, rd(m, m->r[rs] + simm, 1)); break;
    case 37: LOAD(rt, rd(m, m->r[rs] + simm, 2)); break;
    case 38: { uint32_t a = m->r[rs] + simm, w = rd(m, a & ~3u, 4), cur = (pend == (int)rt) ? pval : m->r[rt];
               int s = (a & 3) * 8; LOAD(rt, (cur & (0xFFFFFF00u << (24 - s))) | (w >> s)); break; }
    case 40: wr(m, m->r[rs] + simm, m->r[rt], 1); break;
    case 41: wr(m, m->r[rs] + simm, m->r[rt], 2); break;
    case 42: { uint32_t a = m->r[rs] + simm, w = rd(m, a & ~3u, 4); int s = (a & 3) * 8;
               { uint32_t keep = (s == 24) ? 0 : (0xFFFFFFFFu << (s + 8)); uint32_t nw = (w & keep) | (m->r[rt] >> (24 - s)); wr(m, a & ~3u, nw, 4); } break; }
    case 43: wr(m, m->r[rs] + simm, m->r[rt], 4); break;
    case 46: { uint32_t a = m->r[rs] + simm, w = rd(m, a & ~3u, 4); int s = (a & 3) * 8;
               uint32_t keep = (s == 0) ? 0 : (0xFFFFFFFFu >> (32 - s)); wr(m, a & ~3u, (w & keep) | (m->r[rt] << s), 4); break; }
    case 50: dw_gte_mtc2(rt, rd(m, m->r[rs] + simm, 4)); break;
    case 58: wr(m, m->r[rs] + simm, dw_gte_mfc2(rt), 4); break;
    default: fail(m, "opcode desconhecido", ins);
    }
    /* aplica o load atrasado da instrucao anterior, salvo se esta escreveu o mesmo registrador */
    if (pend > 0 && wrote != pend) m->r[pend] = pval;
    m->r[0] = 0;
    m->steps++;
}

void mips_hook(Mips *m, uint32_t addr, MipsHook fn)
{
    int i;
    for (i = 0; i < m->nhooks; i++) if (m->hook_addr[i] == addr) { m->hook_fn[i] = fn; return; }
    if (m->nhooks < 64) { m->hook_addr[m->nhooks] = addr; m->hook_fn[m->nhooks] = fn; m->nhooks++; }
}

static int run_hook(Mips *m)
{
    int i;
    for (i = 0; i < m->nhooks; i++)
        if (m->hook_addr[i] == m->pc) {
            m->hook_fn[i](m);
            m->pc = m->r[31]; m->npc = m->pc + 4;
            return 1;
        }
    return 0;
}

uint32_t mips_call(Mips *m, uint32_t addr, const uint32_t *args, int nargs)
{
    int i;
    uint32_t sp = m->init_sp ? m->init_sp : 0x801F0000u;
    for (i = 0; i < 32; i++) m->r[i] = 0;
    m->err = 0; m->steps = 0; m->ld_reg = -1;
    m->r[29] = sp;
    m->r[28] = m->init_gp;
    m->r[31] = MIPS_SENTINEL;
    for (i = 0; i < nargs && i < 4; i++) m->r[4 + i] = args[i];
    for (i = 4; i < nargs; i++) mips_wr32(m, sp + 16 + 4 * (i - 4), args[i]);
    m->pc = addr; m->npc = addr + 4;
    while (!m->err && m->pc != MIPS_SENTINEL) {
        if (m->steps > 20000000) { fail(m, "limite de passos", m->pc); break; }
        if (m->nhooks && run_hook(m)) continue;
        step(m);
    }
    return m->r[2];
}
