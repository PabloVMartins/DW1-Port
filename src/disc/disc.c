#ifndef _WIN32
#define _FILE_OFFSET_BITS 64
#define _POSIX_C_SOURCE 200809L
#endif

#include "disc.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define DW_FSEEK _fseeki64
#define DW_FTELL _ftelli64
#else
#define DW_FSEEK fseeko
#define DW_FTELL ftello
#endif

#define RAW_SECTOR 2352
#define USER_FORM1 2048
#define USER_FORM2 2324
#define PVD_LBA 16
#define MAX_DEPTH 32

static int read_at(Disc *d, int64_t off, void *buf, size_t n)
{
    if (DW_FSEEK(d->fp, off, SEEK_SET) != 0) return -1;
    return fread(buf, 1, n, d->fp) == n ? 0 : -1;
}

static int has_cd001(const uint8_t *p)
{
    return p[0] == 0x01 && memcmp(p + 1, "CD001", 5) == 0;
}

int disc_open(Disc *d, const char *path)
{
    uint8_t hdr[8];
    int64_t size;

    memset(d, 0, sizeof(*d));
    d->fp = fopen(path, "rb");
    if (!d->fp) return -1;

    if (DW_FSEEK(d->fp, 0, SEEK_END) != 0) goto fail;
    size = DW_FTELL(d->fp);
    if (size <= 0) goto fail;

    /* 1) plain ISO with 2048 bytes per sector */
    if (read_at(d, (int64_t)PVD_LBA * 2048, hdr, 6) == 0 && has_cd001(hdr)) {
        d->fmt = DISC_FMT_ISO2048;
        d->data_off = 0;
        d->total_sectors = (uint32_t)(size / 2048);
        return 0;
    }
    /* 2) BIN bruto MODE2 (PS1): 12 sync + 4 header + 8 subheader = 24 */
    if (read_at(d, (int64_t)PVD_LBA * RAW_SECTOR + 24, hdr, 6) == 0 && has_cd001(hdr)) {
        d->fmt = DISC_FMT_RAW2352;
        d->data_off = 24;
        d->total_sectors = (uint32_t)(size / RAW_SECTOR);
        return 0;
    }
    /* 3) BIN bruto MODE1: 12 sync + 4 header = 16 */
    if (read_at(d, (int64_t)PVD_LBA * RAW_SECTOR + 16, hdr, 6) == 0 && has_cd001(hdr)) {
        d->fmt = DISC_FMT_RAW2352;
        d->data_off = 16;
        d->total_sectors = (uint32_t)(size / RAW_SECTOR);
        return 0;
    }
fail:
    fclose(d->fp);
    d->fp = NULL;
    return -1;
}

void disc_close(Disc *d)
{
    if (d->fp) fclose(d->fp);
    d->fp = NULL;
}

int disc_read_raw_sector(Disc *d, uint32_t lba, uint8_t *out)
{
    if (lba >= d->total_sectors) return -1;
    return read_at(d, (int64_t)lba * (int)d->fmt, out, (size_t)d->fmt);
}

int disc_read_user_data(Disc *d, uint32_t lba, uint8_t *out)
{
    uint8_t tmp[RAW_SECTOR];
    int n = USER_FORM1;

    if (disc_read_raw_sector(d, lba, tmp) != 0) return -1;
    if (d->fmt == DISC_FMT_ISO2048) {
        memcpy(out, tmp, USER_FORM1);
        return USER_FORM1;
    }
    /* Only MODE2 has a subheader; submode bit 5 (byte 18) = Form 2 */
    if (d->data_off == 24 && (tmp[18] & 0x20)) n = USER_FORM2;
    memcpy(out, tmp + d->data_off, (size_t)n);
    return n;
}

/* ---------- ISO9660 ---------- */

static uint32_t rd32le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int read_extent(Disc *d, uint32_t lba, uint32_t size, uint8_t **out)
{
    uint32_t nsec = (size + USER_FORM1 - 1) / USER_FORM1;
    uint8_t *buf = (uint8_t *)malloc((size_t)nsec * USER_FORM1 + 1);
    uint8_t sec[RAW_SECTOR];
    uint32_t i;

    if (!buf) return -1;
    for (i = 0; i < nsec; i++) {
        if (disc_read_user_data(d, lba + i, sec) < 0) {
            free(buf);
            return -1;
        }
        memcpy(buf + (size_t)i * USER_FORM1, sec, USER_FORM1);
    }
    *out = buf;
    return (int)nsec;
}

static int walk_dir(Disc *d, uint32_t lba, uint32_t size, const char *parent,
                    DiscWalkFn fn, void *user, int depth)
{
    uint8_t *buf = NULL;
    uint32_t nsec, s, pos;
    int rc = 0;

    if (depth > MAX_DEPTH) return 0;
    {
        int r = read_extent(d, lba, size, &buf);
        if (r < 0) return -1;
        nsec = (uint32_t)r;
    }

    for (s = 0; s < nsec && !rc; s++) {
        const uint8_t *sec = buf + (size_t)s * USER_FORM1;
        pos = 0;
        while (pos < USER_FORM1) {
            const uint8_t *rec = sec + pos;
            uint8_t len = rec[0], nlen;
            DiscFile f;
            size_t i, k;

            if (len == 0) break;               /* rest of the sector is padding */
            if (pos + len > USER_FORM1 || len < 34) break;
            nlen = rec[32];
            if (33u + nlen > len) break;
            pos += len;

            if (nlen == 1 && (rec[33] == 0x00 || rec[33] == 0x01)) continue; /* . e .. */

            memset(&f, 0, sizeof(f));
            for (i = 0, k = 0; i < nlen && k < sizeof(f.name) - 1; i++) {
                if (rec[33 + i] == ';') break;   /* remove ";1" */
                f.name[k++] = (char)rec[33 + i];
            }
            f.name[k] = 0;
            f.lba = rd32le(rec + 2);
            f.size = rd32le(rec + 10);
            f.is_dir = (rec[25] & 0x02) != 0;
            snprintf(f.path, sizeof(f.path), "%s/%s", parent, f.name);

            if (fn(&f, user)) { rc = 1; break; }
            if (f.is_dir) {
                int r = walk_dir(d, f.lba, f.size, f.path, fn, user, depth + 1);
                if (r != 0) { rc = r; break; }
            }
        }
    }
    free(buf);
    return rc;
}

int disc_walk(Disc *d, DiscWalkFn fn, void *user)
{
    uint8_t pvd[RAW_SECTOR];

    if (disc_read_user_data(d, PVD_LBA, pvd) < 0) return -1;
    if (!has_cd001(pvd)) return -1;
    /* Root directory record: bytes 156..189 of the PVD */
    return walk_dir(d, rd32le(pvd + 156 + 2), rd32le(pvd + 156 + 10), "", fn, user, 0) < 0 ? -1 : 0;
}

/* ---------- busca ---------- */

typedef struct { const char *want; DiscFile *out; int found; } FindCtx;

static int ci_equal(const char *a, const char *b)
{
    for (; *a && *b; a++, b++)
        if (toupper((unsigned char)*a) != toupper((unsigned char)*b)) return 0;
    return *a == *b;
}

static int find_cb(const DiscFile *f, void *u)
{
    FindCtx *c = (FindCtx *)u;
    if (ci_equal(f->path, c->want)) {
        *c->out = *f;
        c->found = 1;
        return 1;
    }
    return 0;
}

int disc_find(Disc *d, const char *path, DiscFile *out)
{
    char norm[1024];
    FindCtx c;

    /* accepts with or without a leading '/' and with or without ";1" */
    snprintf(norm, sizeof(norm), "%s%s", path[0] == '/' ? "" : "/", path);
    {
        char *semi = strchr(norm, ';');
        if (semi) *semi = 0;
    }
    c.want = norm; c.out = out; c.found = 0;
    if (disc_walk(d, find_cb, &c) < 0) return -1;
    return c.found ? 0 : 1;
}

/* ---------- extracao ---------- */

long disc_extract(Disc *d, const DiscFile *f, FILE *fp, int raw)
{
    uint32_t nsec = (f->size + USER_FORM1 - 1) / USER_FORM1, i;
    uint32_t remaining = f->size;
    uint8_t sec[RAW_SECTOR];
    long written = 0;

    if (raw && d->fmt != DISC_FMT_RAW2352) return -1;

    for (i = 0; i < nsec; i++) {
        if (raw) {
            if (disc_read_raw_sector(d, f->lba + i, sec) != 0) return -1;
            if (fwrite(sec, 1, RAW_SECTOR, fp) != RAW_SECTOR) return -1;
            written += RAW_SECTOR;
        } else {
            int n = disc_read_user_data(d, f->lba + i, sec);
            size_t w;
            if (n < 0) return -1;
            w = (size_t)n;
            /* Form 1: the last sector only up to the real size. Form 2 (video/audio)
               always holds 2324 bytes per sector. */
            if (n == USER_FORM1 && remaining < (uint32_t)n) w = remaining;
            if (fwrite(sec, 1, w, fp) != w) return -1;
            written += (long)w;
        }
        remaining = remaining > USER_FORM1 ? remaining - USER_FORM1 : 0;
    }
    return written;
}
