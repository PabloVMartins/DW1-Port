#include "psx_mem.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

int psx_addr_is_ram(uint32_t vaddr)
{
    /* KUSEG (0x00..), KSEG0 (0x80..), KSEG1 (0xA0..): fisico = vaddr & 0x1FFFFFFF */
    uint32_t seg = vaddr >> 29;
    if (seg != 0 && seg != 4 && seg != 5) return 0;
    return (vaddr & 0x1FFFFFFFu) < PSX_RAM_SIZE;
}

int psx_init(PsxMachine *m)
{
    m->ram = (uint8_t *)calloc(1, PSX_RAM_SIZE);
    return m->ram ? 0 : -1;
}

void psx_free(PsxMachine *m)
{
    free(m->ram);
    m->ram = NULL;
}

void *psx_ptr(PsxMachine *m, uint32_t vaddr, size_t n)
{
    if (!psx_addr_is_ram(vaddr)) return NULL;
    if ((size_t)psx_ram_off(vaddr) + n > PSX_RAM_SIZE) return NULL;
    return m->ram + psx_ram_off(vaddr);
}

int psx_write(PsxMachine *m, uint32_t vaddr, const void *src, size_t n)
{
    void *dst = psx_ptr(m, vaddr, n);
    if (!dst) return -1;
    memcpy(dst, src, n);
    return 0;
}

int psx_load_exe(PsxMachine *m, const uint8_t *buf, size_t len, PsxExeInfo *info)
{
    PsxExeInfo i;

    if (len < 0x800 || memcmp(buf, "PS-X EXE", 8) != 0) return -1;
    i.pc = rd32(buf + 0x10);
    i.gp = rd32(buf + 0x14);
    i.load_addr = rd32(buf + 0x18);
    i.size = rd32(buf + 0x1C);
    i.sp = rd32(buf + 0x30);

    /* the header size is what really exists in the file */
    if ((size_t)i.size > len - 0x800) return -1;
    if (psx_write(m, i.load_addr, buf + 0x800, i.size) != 0) return -1;
    if (info) *info = i;
    return 0;
}

/* Addresses: config/us/overlay.ld of the jype0/dw_decomp decomp.
   SHOP_REL.BIN does not appear in overlay.ld; address still to be found. */
static const PsxOverlayDef OVERLAYS[] = {
    {"BTL",  "/BTL_REL.BIN",  0x80052AE0u},
    {"DGET", "/DGET_REL.BIN", 0x80080800u},
    {"DOO2", "/DOO2_REL.BIN", 0x80070000u},
    {"DOOA", "/DOOA_REL.BIN", 0x80080000u},
    {"EAB",  "/EAB_REL.BIN",  0x80060000u},
    {"ENDI", "/ENDI_REL.BIN", 0x80060000u},
    {"EVL",  "/EVL_REL.BIN",  0x80060000u},
    {"FISH", "/FISH_REL.BIN", 0x80070000u},
    {"KAR",  "/KAR_REL.BIN",  0x80053800u},
    {"MOV",  "/MOV_REL.BIN",  0x80010000u},
    {"MURD", "/MURD_REL.BIN", 0x8007C000u},
    {"SHOP", "/SHOP_REL.BIN", 0},
    {"STD",  "/STD_REL.BIN",  0x80052AE0u},
    {"TRN",  "/TRN_REL.BIN",  0x80088800u},
    {"TRN2", "/TRN2_REL.BIN", 0x80088800u},
    {"VS",   "/VS_REL.BIN",   0x80052AE0u},
};

const PsxOverlayDef *psx_overlay_table(size_t *count)
{
    *count = sizeof(OVERLAYS) / sizeof(OVERLAYS[0]);
    return OVERLAYS;
}

const PsxOverlayDef *psx_overlay_find(const char *name)
{
    size_t i, n;
    const PsxOverlayDef *t = psx_overlay_table(&n);
    for (i = 0; i < n; i++) {
        const char *a = t[i].name, *b = name;
        while (*a && *b && toupper((unsigned char)*a) == toupper((unsigned char)*b)) { a++; b++; }
        if (!*a && !*b) return &t[i];
    }
    return NULL;
}

uint8_t *psx_read_disc_file(Disc *d, const char *path, size_t *out_size)
{
    DiscFile f;
    FILE *tmp;
    uint8_t *buf;
    long n;

    if (disc_find(d, path, &f) != 0) return NULL;
    tmp = tmpfile();
    if (!tmp) return NULL;
    n = disc_extract(d, &f, tmp, 0);
    if (n < 0) { fclose(tmp); return NULL; }
    buf = (uint8_t *)malloc((size_t)n + 1);
    if (!buf) { fclose(tmp); return NULL; }
    rewind(tmp);
    if (fread(buf, 1, (size_t)n, tmp) != (size_t)n) { free(buf); fclose(tmp); return NULL; }
    fclose(tmp);
    buf[n] = 0;
    *out_size = (size_t)n;
    return buf;
}

long psx_load_overlay(PsxMachine *m, Disc *d, const PsxOverlayDef *ov)
{
    size_t size;
    uint8_t *buf;
    int rc;

    if (!ov || ov->load_addr == 0) return -1;
    buf = psx_read_disc_file(d, ov->disc_path, &size);
    if (!buf) return -1;
    rc = psx_write(m, ov->load_addr, buf, size);
    free(buf);
    return rc == 0 ? (long)size : -1;
}
