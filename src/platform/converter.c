/* Builds the new species (New Digimon/<number>_<name>/) from the player's own discs.
   The work is done by the scripts in converter/, embedded in the executable and run by QuickJS:
   they read the models, animations and sounds, apply the changes of each recipe and check the
   result against the SHA-1 of the approved files. Nothing from the games comes with the port. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "converter.h"
#include "../third_party/quickjs/quickjs.h"
#ifdef _WIN32
#include <direct.h>
#define make_dir(p) _mkdir(p)
#define remove_dir(p) _rmdir(p)
#define seek64 _fseeki64
#define tell64 _ftelli64
#else
#include <unistd.h>
#define make_dir(p) mkdir(p, 0755)
#define remove_dir(p) rmdir(p)
#define seek64 fseeko
#define tell64 ftello
#endif
#if defined(__linux__) && defined(__i386__)
/* the static 32-bit libm of some distributions has no fmod (Linux build, for tests) */
long double fmodl(long double, long double);
double fmod(double a, double b) { return (double)fmodl(a, b); }
#endif
#define MARK "installed.txt"

static struct { FILE *f[DW_N_DISCS]; const char *folder; int rc; } job;

static JSValue js_read(JSContext *c, JSValueConst self, int n, JSValueConst *a)
{
    int32_t k; int64_t at, size;
    uint8_t *b;
    JSValue v;
    if (JS_ToInt32(c, &k, a[0]) || JS_ToInt64(c, &at, a[1]) || JS_ToInt64(c, &size, a[2])) return JS_EXCEPTION;
    if (k < 0 || k >= DW_N_DISCS || !job.f[k] || at < 0 || size < 0 || size > 64 << 20) return JS_ThrowRangeError(c, "bad read");
    if (!(b = malloc((size_t)size + 1))) return JS_ThrowOutOfMemory(c);
    if (seek64(job.f[k], at, SEEK_SET) || fread(b, 1, (size_t)size, job.f[k]) != (size_t)size) { free(b); return JS_ThrowInternalError(c, "could not read disc %d at %lld", (int)k, (long long)at); }
    v = JS_NewArrayBufferCopy(c, b, (size_t)size);
    free(b);
    return v;
}

static JSValue js_sha1(JSContext *c, JSValueConst self, int n, JSValueConst *a)
{
    size_t size;
    char hex[41];
    const uint8_t *p = JS_GetArrayBuffer(c, &size, a[0]);
    if (!p) return JS_EXCEPTION;
    dw_sha1_hex(p, size, hex);
    return JS_NewString(c, hex);
}

static JSValue js_save(JSContext *c, JSValueConst self, int n, JSValueConst *a)
{
    const char *dir = JS_ToCString(c, a[0]), *name = JS_ToCString(c, a[1]);
    size_t size = 0;
    const uint8_t *p = JS_GetArrayBuffer(c, &size, a[2]);
    char path[1400];
    FILE *f = NULL;
    int ok = 0;
    if (dir && name && p) {
        snprintf(path, sizeof path, "%s/%s", job.folder, dir);
        make_dir(path);
        snprintf(path, sizeof path, "%s/%s/%s", job.folder, dir, name);
        if ((f = fopen(path, "wb"))) { ok = fwrite(p, 1, size, f) == size; ok &= fclose(f) == 0; }
    }
    JS_FreeCString(c, dir); JS_FreeCString(c, name);
    if (ok) return JS_UNDEFINED;
    job.rc = 4;
    return JS_ThrowInternalError(c, "could not write in %s", job.folder);
}

/* removes a file made by an earlier version, and its folder once nothing else is in it */
static JSValue js_drop(JSContext *c, JSValueConst self, int n, JSValueConst *a)
{
    const char *dir = JS_ToCString(c, a[0]), *name = JS_ToCString(c, a[1]);
    char path[1400];
    if (dir && name) {
        snprintf(path, sizeof path, "%s/%s/%s", job.folder, dir, name);
        remove(path);
        snprintf(path, sizeof path, "%s/%s", job.folder, dir);
        remove_dir(path);
    }
    JS_FreeCString(c, dir); JS_FreeCString(c, name);
    return JS_UNDEFINED;
}

static JSValue js_progress(JSContext *c, JSValueConst self, int n, JSValueConst *a)
{
    double p = 0;
    JS_ToFloat64(c, &p, a[0]);
    dw_inst_pct = (int)(p * 100);
    return JS_UNDEFINED;
}

static JSValue js_done(JSContext *c, JSValueConst self, int n, JSValueConst *a) { job.rc = 0; return JS_UNDEFINED; }

static JSValue js_fail(JSContext *c, JSValueConst self, int n, JSValueConst *a)
{
    const char *s = JS_ToCString(c, a[0]);
    printf("[converter] %s\n", s ? s : "?");
    JS_FreeCString(c, s);
    return JS_UNDEFINED;
}

/* "./x.js" and "../lib/x.js" -> the name of the embedded file */
static char *normalize(JSContext *c, const char *base, const char *name, void *u)
{
    char *out = js_malloc(c, strlen(base) + strlen(name) + 2), *sl;
    if (!out) return NULL;
    strcpy(out, base);
    if ((sl = strrchr(out, '/'))) *sl = 0; else *out = 0;
    for (;;) {
        if (!strncmp(name, "./", 2)) name += 2;
        else if (!strncmp(name, "../", 3)) { name += 3; if ((sl = strrchr(out, '/'))) *sl = 0; else *out = 0; }
        else break;
    }
    if (*out) strcat(out, "/");
    return strcat(out, name);
}

static JSModuleDef *load_module(JSContext *c, const char *name, void *u)
{
    const ConverterModule *m;
    JSValue v;
    JSModuleDef *d;
    for (m = dw_conv_modules; m->name && strcmp(m->name, name); m++) {}
    if (!m->name) { JS_ThrowReferenceError(c, "no module %s", name); return NULL; }
    v = JS_Eval(c, m->text, m->size, name, JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY);
    if (JS_IsException(v)) return NULL;
    d = JS_VALUE_GET_PTR(v);
    JS_FreeValue(c, v);
    return d;
}

static int run_scripts(const double size[DW_N_DISCS])
{
    static const struct { const char *name; JSCFunction *f; int n; } fn[] = {
        { "rd", js_read, 3 }, { "sha1", js_sha1, 1 }, { "save", js_save, 3 }, { "drop", js_drop, 2 }, { "progress", js_progress, 1 }, { "done", js_done, 0 }, { "fail", js_fail, 1 },
    };
    const ConverterModule *m;
    JSRuntime *rt = JS_NewRuntime();
    JSContext *c = rt ? JS_NewContext(rt) : NULL, *cc;
    JSValue g, s, v;
    int i;
    if (!c) return 5;
    JS_SetMaxStackSize(rt, 700 << 10);
    JS_SetModuleLoaderFunc(rt, normalize, load_module, NULL);
    g = JS_GetGlobalObject(c);
    for (i = 0; i < (int)(sizeof fn / sizeof fn[0]); i++) JS_SetPropertyStr(c, g, fn[i].name, JS_NewCFunction(c, fn[i].f, fn[i].name, fn[i].n));
    s = JS_NewArray(c);
    for (i = 0; i < DW_N_DISCS; i++) JS_SetPropertyUint32(c, s, (uint32_t)i, JS_NewFloat64(c, size[i]));
    JS_SetPropertyStr(c, g, "sizes", s);
    JS_SetPropertyStr(c, g, "SPECIES", JS_NewString(c, dw_conv_species));
    JS_FreeValue(c, g);
    job.rc = 5;
    for (m = dw_conv_modules; strcmp(m->name, "main.js"); m++) {}
    v = JS_Eval(c, m->text, m->size, "main.js", JS_EVAL_TYPE_MODULE);
    while (!JS_IsException(v) && JS_ExecutePendingJob(rt, &cc) > 0) {}
    if (JS_HasException(c)) {
        JSValue e = JS_GetException(c);
        js_fail(c, JS_UNDEFINED, 1, &e);
        JS_FreeValue(c, e);
    }
    JS_FreeValue(c, v);
    JS_FreeContext(c);
    JS_FreeRuntime(rt);
    return job.rc;
}

int dw_species_ready(const char *folder)
{
    char p[1400], id[64] = "";
    FILE *f;
    int i;
    snprintf(p, sizeof p, "%s/" MARK, folder);
    if (!(f = fopen(p, "r"))) return 0;
    if (fscanf(f, "%63s", id) != 1) id[0] = 0;
    fclose(f);
    if (strcmp(id, dw_conv_id)) return 0;       /* from another version of the port */
    for (i = 0; dw_conv_files[i]; i++) {
        snprintf(p, sizeof p, "%s/%s", folder, dw_conv_files[i]);
        if (!(f = fopen(p, "rb"))) return 0;
        fclose(f);
    }
    return 1;
}

int dw_species_install(const char *const image[DW_N_DISCS], const char *folder)
{
    double size[DW_N_DISCS] = { 0 };
    char p[1400];
    FILE *f;
    int i, rc = 0;
    dw_inst_pct = 0;
    memset(&job, 0, sizeof job);
    job.folder = folder;
    for (i = 0; i < DW_N_DISCS && !rc; i++) {
        if (!dw_conv_needs[i]) continue;
        if ((rc = dw_disc_check(i, image[i] ? image[i] : ""))) { printf("[converter] %s: %s\n", dw_discs[i].title, rc == 3 ? "not the right disc" : "could not open the image"); break; }
        dw_disc_resolve(image[i], p, sizeof p);
        if (!(job.f[i] = fopen(p, "rb"))) { rc = 2; break; }
        seek64(job.f[i], 0, SEEK_END);
        size[i] = (double)tell64(job.f[i]);
    }
    if (!rc) {
        make_dir(folder);
        snprintf(p, sizeof p, "%s/" MARK, folder);
        remove(p);
        rc = run_scripts(size);
        if (!rc && (!(f = fopen(p, "w")) || fprintf(f, "%s\n", dw_conv_id) < 0 || fclose(f))) rc = 4;
    }
    for (i = 0; i < DW_N_DISCS; i++) if (job.f[i]) fclose(job.f[i]);
    if (!rc) dw_inst_pct = 100;
    printf("[converter] %s (%d)\n", rc ? "failed" : "done", rc);
    return rc;
}

/* --install-species <Digimon World> <Rumble Arena> <Digital Card Battle> <Digimon World 2> <New Digimon folder> */
int dw_species_install_cli(int argc, char **argv)
{
    if (argc < 7) { printf("usage: --install-species <Digimon World> <Rumble Arena> <Digital Card Battle> <Digimon World 2> <folder>\n"); return 1; }
    return dw_species_install((const char *const *)(argv + 2), argv[6]);
}

/* ---- memory card of each mode ---- */
static char cards[2][1024];
void dw_card_set_path(const char *p);

static int copy_file(const char *from, const char *to)
{
    char b[8192], tmp[1100];
    size_t n;
    int ok = 1;
    FILE *i = fopen(from, "rb"), *o;
    if (!i) return 0;
    snprintf(tmp, sizeof tmp, "%s.tmp", to);
    if (!(o = fopen(tmp, "wb"))) { fclose(i); return 0; }
    while ((n = fread(b, 1, sizeof b, i)) > 0) ok &= fwrite(b, 1, n, o) == n;
    fclose(i);
    ok &= fclose(o) == 0;
    if (!ok || rename(tmp, to)) { remove(tmp); return 0; }
    return 1;
}

static int exists(const char *p) { FILE *f = fopen(p, "rb"); if (f) fclose(f); return f != NULL; }

void dw_card_modes(const char *original)
{
    const char *dot = strrchr(original, '.');
    snprintf(cards[0], sizeof cards[0], "%s", original);
    snprintf(cards[1], sizeof cards[1], "%.*s_expanded.mcd", (int)(dot ? dot - original : (long)strlen(original)), original);
    dw_card_set_path(cards[0]);
}

const char *dw_card_of_mode(int expanded) { return expanded && (exists(cards[1]) || !exists(cards[0])) ? cards[1] : cards[0]; }

void dw_card_use_mode(int expanded)
{
    if (expanded && !exists(cards[1]) && exists(cards[0])) {
        if (copy_file(cards[0], cards[1])) printf("[port] memory card of the expanded mode: starts as a copy of the original one\n");
        else printf("[port] could not copy the memory card to %s\n", cards[1]);
    }
    dw_card_set_path(cards[expanded != 0]);
}
