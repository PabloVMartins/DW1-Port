/* Testes unitarios da memoria emulada e do carregador. Sai com 0 se tudo passar. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/psx/psx_mem.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FALHA linha %d: %s\n", __LINE__, #c); fails++; } } while (0)

static void put32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

int main(void)
{
    PsxMachine m;
    uint8_t exe[0x800 + 16];
    PsxExeInfo info;
    uint8_t b = 0x5A;

    CHECK(psx_init(&m) == 0);

    /* espelhos KUSEG/KSEG0/KSEG1 apontam para a mesma RAM */
    CHECK(psx_ram_off(0x80010000u) == 0x10000u);
    CHECK(psx_ram_off(0xA0010000u) == 0x10000u);
    CHECK(psx_ram_off(0x00010000u) == 0x10000u);
    CHECK(psx_write(&m, 0x80010000u, &b, 1) == 0);
    CHECK(*(uint8_t *)psx_ptr(&m, 0xA0010000u, 1) == 0x5A);

    /* limites */
    CHECK(psx_addr_is_ram(0x801FFFFFu));
    CHECK(!psx_addr_is_ram(0x80200000u));          /* logo depois dos 2 MB */
    CHECK(!psx_addr_is_ram(0xBFC00000u));          /* BIOS */
    CHECK(!psx_addr_is_ram(0x1F800000u));          /* scratchpad/IO nao e RAM */
    CHECK(psx_ptr(&m, 0x801FFFFFu, 2) == NULL);    /* passa do fim */
    CHECK(psx_ptr(&m, 0x801FFFFFu, 1) != NULL);
    CHECK(psx_write(&m, 0x801FFFF0u, exe, 0x20) != 0);

    /* PS-X EXE valido */
    memset(exe, 0, sizeof(exe));
    memcpy(exe, "PS-X EXE", 8);
    put32(exe + 0x10, 0x80010010u);
    put32(exe + 0x18, 0x80010000u);
    put32(exe + 0x1C, 16);
    put32(exe + 0x30, 0x801FFFF0u);
    memcpy(exe + 0x800, "0123456789ABCDEF", 16);
    CHECK(psx_load_exe(&m, exe, sizeof(exe), &info) == 0);
    CHECK(info.pc == 0x80010010u && info.size == 16 && info.sp == 0x801FFFF0u);
    CHECK(memcmp(psx_ptr(&m, 0x80010000u, 16), "0123456789ABCDEF", 16) == 0);

    /* EXE invalidos */
    CHECK(psx_load_exe(&m, exe, 100, &info) != 0);               /* curto demais */
    exe[0] = 'X';
    CHECK(psx_load_exe(&m, exe, sizeof(exe), &info) != 0);       /* sem assinatura */
    exe[0] = 'P';
    put32(exe + 0x1C, 1000);
    CHECK(psx_load_exe(&m, exe, sizeof(exe), &info) != 0);       /* tamanho maior que o arquivo */
    put32(exe + 0x1C, 16);
    put32(exe + 0x18, 0x801FFFF8u);
    CHECK(psx_load_exe(&m, exe, sizeof(exe), &info) != 0);       /* nao cabe na RAM */

    /* tabela de overlays */
    CHECK(psx_overlay_find("btl") && psx_overlay_find("BTL")->load_addr == 0x80052AE0u);
    CHECK(psx_overlay_find("Trn2")->load_addr == 0x80088800u);
    CHECK(psx_overlay_find("SHOP")->load_addr == 0);
    CHECK(psx_overlay_find("NAOEXISTE") == NULL);
    CHECK(psx_overlay_find("BT") == NULL);

    psx_free(&m);
    printf(fails ? "HOUVE %d FALHAS\n" : "psx: todos os testes passaram\n", fails);
    return fails ? 1 : 0;
}
