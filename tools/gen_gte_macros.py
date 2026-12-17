#!/usr/bin/env python3
"""Traduz as macros GTE de inline_n.h (asm MIPS embutido) para C portavel.

Uso: gen_gte_macros.py <inline_n.h do decomp> <saida.h>

Cada macro vira um bloco do { } while (0) que chama o emulador de GTE
(dw_gte_mtc2 / mfc2 / ctc2 / cfc2 / cop2) e executa as instrucoes MIPS comuns
sobre variaveis locais. Se aparecer qualquer instrucao ou forma de operando
desconhecida, o script ABORTA, para nunca gerar uma macro com comportamento errado.
"""
import re
import sys


def die(msg):
    sys.exit("ERRO: " + msg)


def parse_macros(text):
    # junta linhas continuadas com '\'
    text = re.sub(r"\\\s*\n", " ", text)
    out = []
    for line in text.splitlines():
        m = re.match(r"\s*#define\s+(\w+)\(([^)]*)\)\s+(.*)$", line)
        if not m:
            continue
        name, args, body = m.group(1), m.group(2), m.group(3)
        if "__asm__" not in body:
            out.append((name, [a.strip() for a in args.split(",") if a.strip()], None, line.strip()))
            continue
        out.append((name, [a.strip() for a in args.split(",") if a.strip()], body, None))
    return out


def split_asm(body):
    m = re.match(r"__asm__\s+volatile\s*\((.*)\)\s*$", body.strip())
    if not m:
        die("forma de asm desconhecida: " + body[:80])
    inner = m.group(1)
    # string literals adjacentes no comeco
    pos = 0
    strs = []
    while True:
        sm = re.match(r'\s*"((?:[^"\\]|\\.)*)"', inner[pos:])
        if not sm:
            break
        strs.append(sm.group(1))
        pos += sm.end()
    rest = inner[pos:]
    sections = rest.split(":")
    # sections[0] vazio, [1]=saidas, [2]=entradas, [3]=clobbers
    outputs = sections[1].strip() if len(sections) > 1 else ""
    inputs = sections[2].strip() if len(sections) > 2 else ""
    if outputs:
        die("operandos de saida nao suportados: " + outputs)
    ops = []
    if inputs:
        for it in re.findall(r'"([rg])"\s*\(([^()]*(?:\([^()]*\))?[^()]*)\)', inputs):
            ops.append(it[1].strip())
    insns = [s.strip() for s in "".join(strs).split(";") if s.strip()]
    return insns, ops


TEMP = re.compile(r"^\$(\d+)$")
OPND = re.compile(r"^%(\d)$")
MEM = re.compile(r"^(-?\d+)\(\s*%(\d)\s*\)$")


def reg(x, temps):
    """registrador MIPS de uso geral -> expressao C (uint32_t)."""
    m = TEMP.match(x)
    if m:
        temps.add(int(m.group(1)))
        return "_t%s" % m.group(1)
    m = OPND.match(x)
    if m:
        return "((uint32_t)_o%s)" % m.group(1)
    die("registrador desconhecido: " + x)


def treg(x, temps):
    m = TEMP.match(x)
    if not m:
        die("destino deve ser registrador temporario: " + x)
    temps.add(int(m.group(1)))
    return "_t%s" % m.group(1)


def gte_num(x):
    m = TEMP.match(x)
    if not m:
        die("numero de registrador GTE invalido: " + x)
    return int(m.group(1))


def mem(x, used):
    m = MEM.match(x)
    if not m:
        die("operando de memoria desconhecido: " + x)
    used.add(int(m.group(2)))
    return "(_o%s + (%s))" % (m.group(2), m.group(1))


def translate(insn, temps, used):
    mn, _, rest = insn.partition(" ")
    args = [a.strip() for a in re.split(r",(?![^()]*\))", rest)] if rest.strip() else []
    # "0( %0 )" contem espaco; normaliza removendo espacos internos
    args = [re.sub(r"\s+", "", a) if "(" in a else a for a in args]

    if mn == "nop":
        return ""
    if mn == "lwc2":
        if gte_num(args[0]) in (0, 2, 4):   # VXY: guarda o endereco de origem (identidade do vertice)
            return "dw_gte_ldv(%d, %s);" % (gte_num(args[0]), mem(args[1], used))
        return "dw_gte_mtc2(%d, DW_LD32(%s));" % (gte_num(args[0]), mem(args[1], used))
    if mn == "swc2":
        if gte_num(args[0]) in (12, 13, 14):   # SXY: guarda tambem a posicao com fracao
            return "dw_pgxp_st(%s, %d);" % (mem(args[1], used), gte_num(args[0]))
        return "DW_ST32(%s, dw_gte_mfc2(%d));" % (mem(args[1], used), gte_num(args[0]))
    if mn == "mtc2":
        return "dw_gte_mtc2(%d, %s);" % (gte_num(args[1]), reg(args[0], temps))
    if mn == "mfc2":
        return "%s = dw_gte_mfc2(%d);" % (treg(args[0], temps), gte_num(args[1]))
    if mn == "ctc2":
        return "dw_gte_ctc2(%d, %s);" % (gte_num(args[1]), reg(args[0], temps))
    if mn == "cfc2":
        return "%s = dw_gte_cfc2(%d);" % (treg(args[0], temps), gte_num(args[1]))
    if mn == "cop2":
        if OPND.match(args[0]):
            return "dw_gte_cop2(%s);" % reg(args[0], temps)
        if not re.match(r"^0x[0-9A-Fa-f]+$", args[0]):
            die("comando cop2 invalido: " + args[0])
        return "dw_gte_cop2(%s);" % args[0]
    loads = {"lw": "DW_LD32(%s)", "lh": "(uint32_t)(int32_t)(int16_t)DW_LD16(%s)",
             "lhu": "(uint32_t)DW_LD16(%s)", "lb": "(uint32_t)(int32_t)(int8_t)DW_LD8(%s)",
             "lbu": "(uint32_t)DW_LD8(%s)"}
    if mn in loads:
        return "%s = %s;" % (treg(args[0], temps), loads[mn] % mem(args[1], used))
    stores = {"sw": "DW_ST32(%s, %s);", "sh": "DW_ST16(%s, (uint16_t)%s);", "sb": "DW_ST8(%s, (uint8_t)%s);"}
    if mn in stores:
        return stores[mn] % (mem(args[1], used), reg(args[0], temps))
    if mn in ("sll", "srl", "sra"):
        sh = int(args[2])
        d, s = treg(args[0], temps), reg(args[1], temps)
        if mn == "sll":
            return "%s = %s << %d;" % (d, s, sh)
        if mn == "srl":
            return "%s = %s >> %d;" % (d, s, sh)
        return "%s = (uint32_t)((int32_t)%s >> %d);" % (d, s, sh)
    if mn in ("addu", "subu", "or", "and"):
        op = {"addu": "+", "subu": "-", "or": "|", "and": "&"}[mn]
        return "%s = %s %s %s;" % (treg(args[0], temps), reg(args[1], temps), op, reg(args[2], temps))
    if mn == "addi":
        return "%s = %s + (uint32_t)(int32_t)(%s);" % (treg(args[0], temps), reg(args[1], temps), args[2])
    die("instrucao desconhecida: " + insn)


def main():
    if len(sys.argv) != 3:
        die("uso: gen_gte_macros.py inline_n.h saida.h")
    text = open(sys.argv[1], encoding="utf-8").read()
    macros = parse_macros(text)
    out = []
    out.append("/* GERADO por tools/gen_gte_macros.py a partir de include/gcc/inline_n.h\n"
               " * do decomp. NAO EDITE A MAO. %d macros. */\n" % len(macros))
    out.append("#ifndef DW_GTE_MACROS_H\n#define DW_GTE_MACROS_H\n")
    out.append('#include "gte.h"\n')
    count = 0
    for name, args, body, verbatim in macros:
        if body is None:
            out.append(verbatim + "\n")
            count += 1
            continue
        insns, ops = split_asm(body)
        if len(ops) != len(args) and not (len(args) == 0 and not ops):
            # a macro pode nao usar todos os argumentos como operandos; exige igualdade p/ ser seguro
            die("%s: %d argumentos mas %d operandos" % (name, len(args), len(ops)))
        temps, used = set(), set()
        stmts = [s for s in (translate(i, temps, used) for i in insns) if s]
        lines = ["#define %s(%s) \\" % (name, ", ".join(args)), "    do { \\"]
        for k, e in enumerate(ops):
            lines.append("        uintptr_t _o%d = (uintptr_t)(%s); \\" % (k, e))
        for t in sorted(temps):
            lines.append("        uint32_t _t%d = 0; \\" % t)
        for k in range(len(ops)):
            lines.append("        (void)_o%d; \\" % k)
        for t in sorted(temps):
            lines.append("        (void)_t%d; \\" % t)
        for s in stmts:
            lines.append("        %s \\" % s)
        lines.append("    } while (0)\n")
        out.append("\n".join(lines))
        count += 1
    out.append("#endif /* DW_GTE_MACROS_H */\n")
    open(sys.argv[2], "w", encoding="utf-8").write("\n".join(out))
    print("%d macros traduzidas" % count)


if __name__ == "__main__":
    main()
