/* libcd (the subset the game uses) on top of the user's disc image.
   Reads are synchronous: CdRead already delivers the data and CdReadSync returns 0. */
#include <sys/types.h>
#include <libcd.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include "../disc/disc.h"
#include "psx_platform.h"
#include "new_digimon.h"

static Disc *g_disc;

/* ---- "sparse" mode (development only): dwextract listing + a folder with
   some extracted files. Sectors of missing files become zeros and are reported. */
typedef struct { char path[96]; uint32_t lba, size; int missing_warned; } SpFile;
static SpFile *sp; static int nsp; static char sp_dir[512];
int dw_cd_open_sparse(const char *listing, const char *dir)
{
    FILE *f = fopen(listing, "r");
    char line[512];
    if (!f) return -1;
    snprintf(sp_dir, sizeof sp_dir, "%s", dir);
    while (fgets(line, sizeof line, f)) {
        unsigned sz, lba; char path[256];
        if (sscanf(line, "- %u LBA %u %255s", &sz, &lba, path) == 3) {
            sp = realloc(sp, sizeof(SpFile) * (nsp + 1));
            snprintf(sp[nsp].path, sizeof sp[nsp].path, "%s", path[0] == '/' ? path + 1 : path);
            sp[nsp].lba = lba; sp[nsp].size = sz; sp[nsp].missing_warned = 0; nsp++;
        }
    }
    fclose(f);
    return nsp ? 0 : -1;
}
static SpFile *sp_find_path(const char *p)
{
    int i;
    for (i = 0; i < nsp; i++) if (!strcasecmp(sp[i].path, p)) return &sp[i];
    return NULL;
}
static void sp_read_sector(uint32_t lba, uint8_t *out)
{
    int i;
    memset(out, 0, 2048);
    for (i = 0; i < nsp; i++) {
        SpFile *e = &sp[i];
        uint32_t nsec = (e->size + 2047) / 2048;
        if (lba >= e->lba && lba < e->lba + nsec) {
            char full[700];
            FILE *f;
            snprintf(full, sizeof full, "%s/%s", sp_dir, e->path);
            f = fopen(full, "rb");
            if (!f) {
                if (!e->missing_warned) { fprintf(stderr, "[cd] ARQUIVO AUSENTE: %s\n", e->path); e->missing_warned = 1; }
                return;
            }
            fseek(f, (long)(lba - e->lba) * 2048, SEEK_SET);
            if (fread(out, 1, 2048, f) == 0) {}
            fclose(f);
            return;
        }
    }
}
static uint32_t cur_lba;
static int cur_mode;        /* last CdlSetmode */
int dw_cd_movies_possible = 1;
int dw_cd_enable_movies = 1;  /* 0: CdSearchFile does not find .STR (the game skips the video) */

void dw_cd_attach(Disc *d)
{
    g_disc = d;
    if (d->fmt != DISC_FMT_RAW2352) dw_cd_enable_movies = dw_cd_movies_possible = 0;   /* 2048-byte .iso: no raw sectors for the videos */
}

static int bcd(int v) { return ((v / 10) << 4) | (v % 10); }
static int unbcd(int v) { return (v >> 4) * 10 + (v & 15); }

int CdInit(void) { cur_lba = 0; cur_mode = 0; return 1; }

CdlLOC *CdIntToPos(int i, CdlLOC *p)
{
    i += 150;
    p->minute = (u_char)bcd(i / (75 * 60));
    p->second = (u_char)bcd((i / 75) % 60);
    p->sector = (u_char)bcd(i % 75);
    return p;
}

int CdPosToInt(CdlLOC *p)
{
    return (unbcd(p->minute) * 60 + unbcd(p->second)) * 75 + unbcd(p->sector) - 150;
}

/* game names: "\\DIR\\FILE.EXT;1" */
CdlFILE *CdSearchFile(CdlFILE *fp, char *name)
{
    char path[256];
    const char *base;
    size_t i, n = 0;
    DiscFile f;
    if ((!g_disc && !sp) || !name) return NULL;
    /* stops at ';' or at a non-printable byte: some names in the game fill the whole array
       with no terminator and on the PS1 were followed by a zero of another variable */
    for (i = 0; name[i] && n + 1 < sizeof path; i++) {
        unsigned char c = (unsigned char)name[i];
        if (c == ';' || c < 0x20 || c > 0x7E) break;
        if ((c == '\\' || c == '/') && (n == 0 || path[n - 1] == '/')) continue;
        path[n++] = c == '\\' ? '/' : (char)c;
    }
    path[n] = 0;
    if (!dw_cd_enable_movies || sp) {
        size_t l = strlen(path);
        if (l > 4 && (!strcmp(path + l - 4, ".STR") || !strcmp(path + l - 4, ".str"))) return NULL;
    }
    base = strrchr(path, '/');
    if ((f.lba = dw_new_digimon_find(base ? base + 1 : path, &f.size)) != 0) {
        /* new species, outside the disc */
    } else if (sp) {
        SpFile *e = sp_find_path(path[0] == '/' ? path + 1 : path);
        if (!e) { if (dw_debug) fprintf(stderr, "[cd] not found: %s\n", name); return NULL; }
        f.lba = e->lba; f.size = e->size;
    } else if (!g_disc || disc_find(g_disc, path[0] == '/' ? path + 1 : path, &f) != 0) {
        if (dw_debug) fprintf(stderr, "[cd] not found: %s\n", name);
        return NULL;
    }
    CdIntToPos((int)f.lba, &fp->pos);
    fp->size = f.size;
    base = strrchr(path, '/');
    base = base ? base + 1 : path;
    memset(fp->name, 0, sizeof fp->name);
    strncpy(fp->name, base, sizeof fp->name - 1);
    return fp;
}

int CdControl(u_char com, u_char *param, u_char *result)
{
    (void)result;
    switch (com) {
    case CdlSetloc: if (param) cur_lba = (uint32_t)CdPosToInt((CdlLOC *)param); break;
    case CdlPause: case CdlStop: { extern void dw_stream_stop(void); dw_stream_stop(); } break;
    case CdlSetmode: if (param) cur_mode = param[0]; break;
    case CdlSeekL: case 0x16 /* SeekP */: if (param) cur_lba = (uint32_t)CdPosToInt((CdlLOC *)param); break;
    default: break;
    }
    return 1;
}
int CdControlB(u_char com, u_char *param, u_char *result) { return CdControl(com, param, result); }

/* reads n sectors from cur_lba; in 2340 mode copies from the header onwards */
int CdRead(int sectors, u_long *buf, int mode)
{
    uint8_t raw[2352], *out = (uint8_t *)buf;
    int i, sz = (mode & CdlModeSize1) ? 2340 : 2048;
    if (!g_disc && !sp) return 0;
    uint32_t start_lba = cur_lba;
    for (i = 0; i < sectors; i++, cur_lba++) {
        if (dw_new_digimon_sector(cur_lba, raw)) {   /* new species, outside the disc */
            memcpy(out + (size_t)i * sz, raw, (size_t)sz < 2048 ? (size_t)sz : 2048);
        } else if (sp) {
            sp_read_sector(cur_lba, raw);
            memcpy(out + (size_t)i * sz, raw, 2048);
        } else if (sz == 2340 && g_disc->fmt == DISC_FMT_RAW2352) {
            if (disc_read_raw_sector(g_disc, cur_lba, raw)) memset(raw, 0, sizeof raw);
            memcpy(out + (size_t)i * sz, raw + 12, 2340);
        } else {
            if (disc_read_user_data(g_disc, cur_lba, raw) < 0) memset(raw, 0, 2048);
            memcpy(out + (size_t)i * sz, raw, (size_t)sz < 2048 ? (size_t)sz : 2048);
        }
    }
    if (dw_debug) {
        uint32_t crc = 2166136261u; size_t k, tot = (size_t)sectors * (size_t)sz;
        for (k = 0; k < tot; k++) crc = (crc ^ out[k]) * 16777619u;
        fprintf(stderr, "[cd] lba %u n=%d mode=%02X fnv=%08X\n", start_lba, sectors, mode & 0xFF, crc);
    }
    return 1;
}
int CdRead2(long mode)
{
    extern void dw_stream_start(uint32_t lba);
    cur_mode = (int)mode;
    if (mode & CdlModeStream) dw_stream_start(cur_lba);
    return 1;
}

/* a whole file ("DIR/NAME.EXT") without moving the head of the game; NULL if it does not exist */
uint8_t *dw_cd_read_file(const char *path, uint32_t *size)
{
    uint8_t raw[2352], *b;
    CdlFILE fp;
    char name[128];
    uint32_t lba, i;
    snprintf(name, sizeof name, "\\%s;1", path);
    if (!CdSearchFile(&fp, name) || !(b = malloc(((size_t)fp.size + 2047) & ~(size_t)2047))) return NULL;
    lba = (uint32_t)CdPosToInt(&fp.pos);
    for (i = 0; i * 2048 < fp.size; i++) {
        if (sp) sp_read_sector(lba + i, raw);
        else if (disc_read_user_data(g_disc, lba + i, raw) < 0) memset(raw, 0, 2048);
        memcpy(b + (size_t)i * 2048, raw, 2048);
    }
    *size = (uint32_t)fp.size;
    return b;
}

/* raw 2352-byte sector (videos/XA); 0 = ok */
int dw_cd_read_raw(uint32_t lba, uint8_t *out)
{
    if (!g_disc || g_disc->fmt != DISC_FMT_RAW2352) return -1;
    return disc_read_raw_sector(g_disc, lba, out) ? -1 : 0;
}
uint32_t dw_cd_get_lba(void) { return cur_lba; }
int CdReadSync(int mode, u_char *result) { (void)mode; if (result) result[0] = 0x02; return 0; }
int CdSync(int mode, u_char *result) { (void)mode; if (result) result[0] = 0x02; return 2; }
