/* dwextract: lists and extracts files from a PS1 disc image (.bin/.iso).
 *
 *   dwextract disc.bin list
 *   dwextract disc.bin all  <output_folder> [--raw-str]
 *   dwextract disc.bin get  <path_on_disc> <output_file> [--raw]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/disc/disc.h"

#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#include <sys/stat.h>
#include <sys/types.h>
#define MKDIR(p) mkdir((p), 0755)
#endif

static int list_cb(const DiscFile *f, void *u)
{
    (void)u;
    printf("%c %10u  LBA %-7u %s\n", f->is_dir ? 'd' : '-', f->size, f->lba, f->path);
    return 0;
}

typedef struct { const char *outdir; int raw_str; int count; int errors; } AllCtx;

static void make_dirs(char *path)
{
    char *p;
    for (p = path + 1; *p; p++) {
        if (*p == '/' || *p == '\\') {
            char c = *p;
            *p = 0;
            MKDIR(path);
            *p = c;
        }
    }
}

static int has_ext(const char *name, const char *ext)
{
    size_t a = strlen(name), b = strlen(ext);
    size_t i;
    if (a < b) return 0;
    for (i = 0; i < b; i++) {
        char x = name[a - b + i], y = ext[i];
        if (x >= 'a' && x <= 'z') x -= 32;
        if (y >= 'a' && y <= 'z') y -= 32;
        if (x != y) return 0;
    }
    return 1;
}

static Disc g_disc;

static int all_cb(const DiscFile *f, void *u)
{
    AllCtx *c = (AllCtx *)u;
    char dest[2048];
    FILE *fp;
    int raw;

    snprintf(dest, sizeof(dest), "%s%s", c->outdir, f->path);
    if (f->is_dir) {
        MKDIR(dest);
        return 0;
    }
    make_dirs(dest);
    fp = fopen(dest, "wb");
    if (!fp) {
        fprintf(stderr, "error: could not create %s\n", dest);
        c->errors++;
        return 0;
    }
    /* .STR videos need the full sectors for the MDEC decoder */
    raw = c->raw_str && has_ext(f->name, ".STR") && g_disc.fmt == DISC_FMT_RAW2352;
    if (disc_extract(&g_disc, f, fp, raw) < 0) {
        fprintf(stderr, "error: failed to extract %s\n", f->path);
        c->errors++;
    } else {
        c->count++;
    }
    fclose(fp);
    return 0;
}

int main(int argc, char **argv)
{
    int rc = 0;

    if (argc < 3) {
        fprintf(stderr,
                "uso:\n"
                "  %s disc.bin list\n"
                "  %s disc.bin all <output_folder> [--raw-str]\n"
                "  %s disc.bin get <path_on_disc> <output_file> [--raw]\n",
                argv[0], argv[0], argv[0]);
        return 2;
    }
    if (disc_open(&g_disc, argv[1]) != 0) {
        fprintf(stderr, "error: could not open/recognize the image '%s'\n", argv[1]);
        return 1;
    }
    printf("formato: %s, %u setores\n",
           g_disc.fmt == DISC_FMT_RAW2352 ? "BIN bruto (2352)" : "ISO (2048)", g_disc.total_sectors);

    if (strcmp(argv[2], "list") == 0) {
        rc = disc_walk(&g_disc, list_cb, NULL) == 0 ? 0 : 1;
    } else if (strcmp(argv[2], "all") == 0 && argc >= 4) {
        AllCtx c;
        c.outdir = argv[3];
        c.raw_str = argc >= 5 && strcmp(argv[4], "--raw-str") == 0;
        c.count = 0;
        c.errors = 0;
        MKDIR(argv[3]);
        if (disc_walk(&g_disc, all_cb, &c) != 0) rc = 1;
        printf("%d files extracted, %d errors\n", c.count, c.errors);
        if (c.errors) rc = 1;
    } else if (strcmp(argv[2], "get") == 0 && argc >= 5) {
        DiscFile f;
        int found = disc_find(&g_disc, argv[3], &f);
        if (found != 0) {
            fprintf(stderr, "file not found: %s\n", argv[3]);
            rc = 1;
        } else {
            FILE *fp = fopen(argv[4], "wb");
            if (!fp) {
                fprintf(stderr, "error: could not create %s\n", argv[4]);
                rc = 1;
            } else {
                long n = disc_extract(&g_disc, &f, fp, argc >= 6 && strcmp(argv[5], "--raw") == 0);
                fclose(fp);
                if (n < 0) { fprintf(stderr, "extraction error\n"); rc = 1; }
                else printf("%ld bytes written to %s\n", n, argv[4]);
            }
        }
    } else {
        fprintf(stderr, "invalid command\n");
        rc = 2;
    }
    disc_close(&g_disc);
    return rc;
}
