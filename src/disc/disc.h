#ifndef DW_DISC_H
#define DW_DISC_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Formatos de imagem suportados (detectados automaticamente). */
typedef enum {
    DISC_FMT_ISO2048 = 2048, /* .iso: so dados do usuario            */
    DISC_FMT_RAW2352 = 2352  /* .bin: setor bruto MODE2 (sync+header) */
} DiscFormat;

typedef struct Disc {
    FILE *fp;
    DiscFormat fmt;
    int data_off;           /* inicio dos dados do usuario no setor bruto (16 ou 24) */
    uint32_t total_sectors;
} Disc;

typedef struct DiscFile {
    char name[256];     /* nome sem ";1" */
    char path[1024];    /* caminho completo, ex: "/BIN/DOO2.BIN" */
    uint32_t lba;       /* primeiro setor */
    uint32_t size;      /* tamanho em bytes (campo do ISO9660) */
    int is_dir;
} DiscFile;

/* Callback de listagem; devolva != 0 para parar. */
typedef int (*DiscWalkFn)(const DiscFile *f, void *user);

int  disc_open(Disc *d, const char *path);          /* 0 = ok */
void disc_close(Disc *d);

/* Le o setor inteiro como esta no arquivo (2048 ou 2352 bytes).
   out deve ter (int)d->fmt bytes. 0 = ok. */
int  disc_read_raw_sector(Disc *d, uint32_t lba, uint8_t *out);

/* Le os dados do usuario de um setor. Devolve o numero de bytes
   (2048 para Form 1, 2324 para Form 2) ou -1 em erro. Em imagens
   de 2048 bytes sempre devolve 2048. */
int  disc_read_user_data(Disc *d, uint32_t lba, uint8_t *out /*2352*/);

/* Percorre toda a arvore de diretorios. */
int  disc_walk(Disc *d, DiscWalkFn fn, void *user);

/* Procura um arquivo pelo caminho (sem diferenciar maiusculas). */
int  disc_find(Disc *d, const char *path, DiscFile *out);

/* Extrai um arquivo para fp. raw != 0 grava os setores completos de
   2352 bytes (necessario para videos STR / XA). Devolve bytes gravados
   ou -1 em erro. */
long disc_extract(Disc *d, const DiscFile *f, FILE *fp, int raw);

#ifdef __cplusplus
}
#endif
#endif
