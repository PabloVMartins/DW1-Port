#ifndef DW_UPDATER_H
#define DW_UPDATER_H
#include <stddef.h>
/* Updates of the port from its GitHub releases (see updater.c). Everything here blocks:
   the launcher calls it from a thread. */
typedef struct {
    char version[32];   /* "0.9.58" */
    char sha256[65];    /* of the published .zip */
    long size;
} DwUpdate;

enum { DW_UP_OK, DW_UP_NETWORK, DW_UP_DAMAGED, DW_UP_WRITE };

int dw_update_check(const char *current, DwUpdate *u);   /* 1 = newer version, 0 = up to date, -1 = could not check */
/* downloads and checks the installer; writes it to <folder>/Update and gives its path */
int dw_update_fetch(const DwUpdate *u, const char *folder, volatile int *pct, char *setup, size_t n);
int dw_update_run(const char *setup);                    /* opens the installer in update mode; the caller must exit. 0 = failed */
int dw_update_cleanup(const char *folder);               /* removes what the last update left; 0 = still in use */

/* pieces used by tests/test_updater.c */
int dw_update_parse(const char *json, size_t n, const char *current, DwUpdate *u);
int dw_update_token(char *out, size_t n);                 /* 1 = the user set a GitHub token */
int dw_version_compare(const char *a, const char *b);    /* <0, 0, >0; -99 = not a version */
unsigned char *dw_unzip_exe(const unsigned char *z, size_t n, size_t *out_n);
void dw_sha256_hex(const unsigned char *p, size_t n, char hex[65]);
#endif
