#ifndef DW_DISC_H
#define DW_DISC_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Supported image formats (detected automatically). */
typedef enum {
    DISC_FMT_ISO2048 = 2048, /* .iso: user data only                 */
    DISC_FMT_RAW2352 = 2352  /* .bin: setor bruto MODE2 (sync+header) */
} DiscFormat;

typedef struct Disc {
    FILE *fp;
    DiscFormat fmt;
    int data_off;           /* start of the user data in the raw sector (16 or 24) */
    uint32_t total_sectors;
} Disc;

typedef struct DiscFile {
    char name[256];     /* name without ";1" */
    char path[1024];    /* full path, e.g. "/BIN/DOO2.BIN" */
    uint32_t lba;       /* first sector */
    uint32_t size;      /* size in bytes (ISO9660 field) */
    int is_dir;
} DiscFile;

/* Listing callback; return != 0 to stop. */
typedef int (*DiscWalkFn)(const DiscFile *f, void *user);

int  disc_open(Disc *d, const char *path);          /* 0 = ok */
void disc_close(Disc *d);

/* Reads the whole sector as it is in the file (2048 or 2352 bytes).
   out deve ter (int)d->fmt bytes. 0 = ok. */
int  disc_read_raw_sector(Disc *d, uint32_t lba, uint8_t *out);

/* Reads the user data of a sector. Returns the number of bytes
   (2048 for Form 1, 2324 for Form 2) or -1 on error. For 2048-byte
   images it always returns 2048. */
int  disc_read_user_data(Disc *d, uint32_t lba, uint8_t *out /*2352*/);

/* Walks the whole directory tree. */
int  disc_walk(Disc *d, DiscWalkFn fn, void *user);

/* Looks up a file by path (case-insensitive). */
int  disc_find(Disc *d, const char *path, DiscFile *out);

/* Extracts a file to fp. raw != 0 writes the full 2352-byte
   sectors (needed for STR / XA videos). Returns the bytes written
   or -1 on error. */
long disc_extract(Disc *d, const DiscFile *f, FILE *fp, int raw);

#ifdef __cplusplus
}
#endif
#endif
