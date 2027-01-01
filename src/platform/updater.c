/* Updates of the port from its GitHub releases.
   The list of releases gives the newest version and the SHA-256 that GitHub computed for its
   .zip. The addresses are built here from the version number, never taken from the answer, and
   the .zip is only used when size and SHA-256 match. The installer inside it then runs in update
   mode (/UPDATE in installer/DigimonWorld.nsi): it waits for the launcher to close, replaces the
   files in the same folder and opens the launcher again. Saves and settings are not touched.
   Releases without a published SHA-256 are ignored.
   GitHub answers 60 requests an hour per address without a login. For development, the variable
   DW_GITHUB_TOKEN_FILE may name a text file with a token of the user's own account (5,000 an hour).
   It is only sent with the list, never follows a redirect and is never part of the program. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "updater.h"
#include "../third_party/quickjs/quickjs.h"
#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#include <direct.h>
#define make_dir(p) _mkdir(p)
#define remove_dir(p) _rmdir(p)
#else
#include <sys/stat.h>
#include <unistd.h>
#define make_dir(p) mkdir(p, 0755)
#define remove_dir(p) rmdir(p)
#endif

/* test builds point these to a local server (DW_DEFS in tools/build_game.sh) */
#ifndef DW_UPDATE_LIST
/* every release is a pre-release, so "releases/latest" finds nothing: the list is needed */
#define DW_UPDATE_LIST "https://api.github.com/repos/PabloVMartins/DW1-Port/releases?per_page=20"
#endif
#ifndef DW_UPDATE_FILES
#define DW_UPDATE_FILES "https://github.com/PabloVMartins/DW1-Port/releases/download"
#endif
#define ASSET "Install_Digimon_World_%s.zip"
#define SETUP "Install_Digimon_World.exe"
#define MAX_LIST (4u << 20)
#define MAX_ZIP (64u << 20)
#define MAX_EXE (128u << 20)

/* ---------- versions ---------- */
static int version_parts(const char *s, int v[3])
{
    int i;
    for (i = 0; i < 3; i++) {
        int k = 0;
        v[i] = 0;
        while (*s >= '0' && *s <= '9' && k < 6) { v[i] = v[i] * 10 + (*s++ - '0'); k++; }
        if (!k || *s != (i < 2 ? '.' : 0)) return 0;
        s++;
    }
    return 1;
}

int dw_version_compare(const char *a, const char *b)
{
    int x[3], y[3], i;
    if (!version_parts(a, x) || !version_parts(b, y)) return -99;
    for (i = 0; i < 3; i++) if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    return 0;
}

/* ---------- list of releases ---------- */
static int get_str(JSContext *c, JSValueConst o, const char *k, char *out, size_t n)
{
    JSValue v = JS_GetPropertyStr(c, o, k);
    const char *s = JS_IsString(v) ? JS_ToCString(c, v) : NULL;
    int ok = s && strlen(s) < n;
    out[0] = 0;
    if (ok) strcpy(out, s);
    if (s) JS_FreeCString(c, s);
    JS_FreeValue(c, v);
    return ok;
}

static int get_int(JSContext *c, JSValueConst o, const char *k)
{
    JSValue v = JS_GetPropertyStr(c, o, k);
    int32_t r = 0;
    if (JS_IsNumber(v)) JS_ToInt32(c, &r, v);
    JS_FreeValue(c, v);
    return r;
}

static int get_true(JSContext *c, JSValueConst o, const char *k)
{
    JSValue v = JS_GetPropertyStr(c, o, k);
    int r = JS_IsBool(v) && JS_ToBool(c, v) == 1;
    JS_FreeValue(c, v);
    return r;
}

static int hex64(const char *s) { return strlen(s) == 64 && strspn(s, "0123456789abcdef") == 64; }

/* the newest release that has the installer; json must end with a zero byte (at json[n]) */
int dw_update_parse(const char *json, size_t n, const char *current, DwUpdate *u)
{
    JSRuntime *rt = JS_NewRuntime();
    JSContext *c;
    JSValue list;
    int i, count, ret = -1;
    memset(u, 0, sizeof *u);
    if (!rt) return -1;
    JS_SetMaxStackSize(rt, 256 << 10);
    if (!(c = JS_NewContext(rt))) { JS_FreeRuntime(rt); return -1; }
    list = JS_ParseJSON(c, json, n, "releases");
    if (JS_IsArray(list)) {
        ret = 0;
        count = get_int(c, list, "length");
        for (i = 0; i < count; i++) {
            JSValue rel = JS_GetPropertyUint32(c, list, (uint32_t)i), assets;
            char tag[40], want[80], name[80], digest[80];
            int j, na;
            if (JS_IsObject(rel) && !get_true(c, rel, "draft") && get_str(c, rel, "tag_name", tag, sizeof tag) && tag[0] == 'v'
                && strlen(tag + 1) < sizeof u->version
                && dw_version_compare(tag + 1, u->version[0] ? u->version : current) > 0) {
                snprintf(want, sizeof want, ASSET, tag + 1);
                assets = JS_GetPropertyStr(c, rel, "assets");
                na = JS_IsArray(assets) ? get_int(c, assets, "length") : 0;
                for (j = 0; j < na; j++) {
                    JSValue a = JS_GetPropertyUint32(c, assets, (uint32_t)j);
                    int size = JS_IsObject(a) ? get_int(c, a, "size") : 0;
                    if (size > 0 && (unsigned)size <= MAX_ZIP && get_str(c, a, "name", name, sizeof name) && !strcmp(name, want)
                        && get_str(c, a, "digest", digest, sizeof digest) && !strncmp(digest, "sha256:", 7) && hex64(digest + 7)) {
                        strcpy(u->version, tag + 1);
                        strcpy(u->sha256, digest + 7);
                        u->size = size;
                        ret = 1;
                    }
                    JS_FreeValue(c, a);
                }
                JS_FreeValue(c, assets);
            }
            JS_FreeValue(c, rel);
        }
    }
    JS_FreeValue(c, list);
    JS_FreeContext(c);
    JS_FreeRuntime(rt);
    return ret;
}

/* ---------- SHA-256 ---------- */
static void sha_block(uint32_t h[8], const unsigned char *p)
{
    static const uint32_t K[64] = {
        0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
        0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
        0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
        0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
#define ROR(x, k) ((x) >> (k) | (x) << (32 - (k)))
    uint32_t w[64], s[8];
    int i;
    for (i = 0; i < 16; i++) w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
    for (; i < 64; i++) w[i] = w[i - 16] + w[i - 7] + (ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ w[i - 15] >> 3) + (ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ w[i - 2] >> 10);
    memcpy(s, h, 32);
    for (i = 0; i < 64; i++) {
        uint32_t a = s[7] + (ROR(s[4], 6) ^ ROR(s[4], 11) ^ ROR(s[4], 25)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + K[i] + w[i];
        uint32_t b = (ROR(s[0], 2) ^ ROR(s[0], 13) ^ ROR(s[0], 22)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
        memmove(s + 1, s, 28);
        s[4] += a; s[0] = a + b;
    }
    for (i = 0; i < 8; i++) h[i] += s[i];
}

void dw_sha256_hex(const unsigned char *p, size_t n, char hex[65])
{
    uint32_t h[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
    unsigned char t[128] = { 0 };
    size_t i, r = n % 64, tn = r < 56 ? 64 : 128;
    uint64_t bits = (uint64_t)n * 8;
    for (i = 0; i + 64 <= n; i += 64) sha_block(h, p + i);
    memcpy(t, p + i, r);
    t[r] = 0x80;
    for (i = 0; i < 8; i++) t[tn - 1 - i] = (unsigned char)(bits >> (8 * i));
    for (i = 0; i < tn; i += 64) sha_block(h, t + i);
    for (i = 0; i < 8; i++) sprintf(hex + i * 8, "%08x", (unsigned)h[i]);
}

/* ---------- .zip (deflate, RFC 1951) ---------- */
typedef struct { const unsigned char *in; size_t n, at; uint32_t bits; int nb, bad; unsigned char *out; size_t on, cap; } Inf;
typedef struct { unsigned short count[16], sym[288]; } Huff;

static int bits(Inf *s, int k)
{
    int v;
    while (s->nb < k) {
        if (s->at >= s->n) { s->bad = 1; return 0; }
        s->bits |= (uint32_t)s->in[s->at++] << s->nb; s->nb += 8;
    }
    v = (int)(s->bits & ((1u << k) - 1));
    s->bits >>= k; s->nb -= k;
    return v;
}

/* 0 = invalid (more codes than fit) */
static int huff(Huff *h, const unsigned char *len, int n)
{
    int i, left = 1;
    unsigned short at[16];
    memset(h, 0, sizeof *h);
    for (i = 0; i < n; i++) h->count[len[i]]++;
    h->count[0] = 0;
    for (i = 1; i < 16; i++) { left = left * 2 - h->count[i]; if (left < 0) return 0; }
    at[1] = 0;
    for (i = 1; i < 15; i++) at[i + 1] = (unsigned short)(at[i] + h->count[i]);
    for (i = 0; i < n; i++) if (len[i]) h->sym[at[len[i]]++] = (unsigned short)i;
    return 1;
}

static int symbol(Inf *s, const Huff *h)
{
    int code = 0, first = 0, index = 0, l;
    for (l = 1; l < 16; l++) {
        code |= bits(s, 1);
        if (s->bad) return -1;
        if (code - h->count[l] < first) return h->sym[index + code - first];
        index += h->count[l];
        first = (first + h->count[l]) << 1;
        code <<= 1;
    }
    s->bad = 1;
    return -1;
}

static int inflate_raw(Inf *s)
{
    static const unsigned short lb[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
    static const unsigned char le[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
    static const unsigned short db[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
    static const unsigned char de[30] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };
    static const unsigned char order[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
    int last;
    do {
        int type, i;
        last = bits(s, 1); type = bits(s, 2);
        if (s->bad || type == 3) return 0;
        if (type == 0) {
            size_t k;
            s->bits = 0; s->nb = 0;
            if (s->n - s->at < 4) return 0;
            k = s->in[s->at] | (size_t)s->in[s->at + 1] << 8;
            if ((k ^ 0xFFFF) != (s->in[s->at + 2] | (size_t)s->in[s->at + 3] << 8)) return 0;
            s->at += 4;
            if (k > s->n - s->at || k > s->cap - s->on) return 0;
            memcpy(s->out + s->on, s->in + s->at, k);
            s->at += k; s->on += k;
        } else {
            unsigned char len[320] = { 0 };
            Huff L, D;
            int nl = 288, nd = 30;
            if (type == 1) {
                for (i = 0; i < 288; i++) len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
                memset(len + 288, 5, 30);
            } else {
                unsigned char cl[19] = { 0 };
                int nc;
                nl = bits(s, 5) + 257; nd = bits(s, 5) + 1; nc = bits(s, 4) + 4;
                if (s->bad || nl > 286 || nd > 30) return 0;
                for (i = 0; i < nc; i++) cl[order[i]] = (unsigned char)bits(s, 3);
                if (!huff(&L, cl, 19)) return 0;
                for (i = 0; i < nl + nd;) {
                    int v = symbol(s, &L), rep, val = 0;
                    if (v < 0) return 0;
                    if (v < 16) { len[i++] = (unsigned char)v; continue; }
                    if (v == 16) { if (!i) return 0; val = len[i - 1]; rep = 3 + bits(s, 2); }
                    else rep = v == 17 ? 3 + bits(s, 3) : 11 + bits(s, 7);
                    if (s->bad || i + rep > nl + nd) return 0;
                    while (rep--) len[i++] = (unsigned char)val;
                }
            }
            if (!huff(&L, len, nl) || !huff(&D, len + nl, nd)) return 0;
            for (;;) {
                int v = symbol(s, &L), k;
                size_t d;
                if (v < 0) return 0;
                if (v == 256) break;
                if (v < 256) { if (s->on >= s->cap) return 0; s->out[s->on++] = (unsigned char)v; continue; }
                if ((v -= 257) >= 29) return 0;
                k = lb[v] + bits(s, le[v]);
                v = symbol(s, &D);
                if (v < 0 || v >= 30) return 0;
                d = (size_t)(db[v] + bits(s, de[v]));
                if (s->bad || d > s->on || (size_t)k > s->cap - s->on) return 0;
                while (k--) { s->out[s->on] = s->out[s->on - d]; s->on++; }
            }
        }
    } while (!last);
    return 1;
}

static uint32_t le(const unsigned char *p, int k) { uint32_t v = 0; while (k--) v = v << 8 | p[k]; return v; }

/* the only .exe of the .zip (the published ones have a single file) */
unsigned char *dw_unzip_exe(const unsigned char *z, size_t n, size_t *out_n)
{
    size_t e, at;
    int k, entries;
    if (n < 22) return NULL;
    for (e = n - 22; le(z + e, 4) != 0x06054b50; e--) if (!e || n - e > 66000) return NULL;
    entries = (int)le(z + e + 10, 2); at = le(z + e + 16, 4);
    for (k = 0; k < entries; k++) {
        const unsigned char *h = z + at;
        size_t cs, us, nl, lo, data;
        if (at > n || n - at < 46 || le(h, 4) != 0x02014b50) return NULL;
        cs = le(h + 20, 4); us = le(h + 24, 4); nl = le(h + 28, 2); lo = le(h + 42, 4);
        if (n - at - 46 < nl) return NULL;
        if (nl > 4 && (!memcmp(h + 46 + nl - 4, ".exe", 4) || !memcmp(h + 46 + nl - 4, ".EXE", 4))) {
            Inf s;
            int method = (int)le(h + 10, 2), ok;
            if (lo > n || n - lo < 30 || le(z + lo, 4) != 0x04034b50) return NULL;
            data = lo + 30 + le(z + lo + 26, 2) + le(z + lo + 28, 2);
            if (data > n || cs > n - data || us < 2 || us > MAX_EXE) return NULL;
            memset(&s, 0, sizeof s);
            s.in = z + data; s.n = cs; s.cap = us;
            if (!(s.out = malloc(us))) return NULL;
            if (method == 0) { ok = cs == us; if (ok) { memcpy(s.out, s.in, us); s.on = us; } }
            else ok = method == 8 && inflate_raw(&s);
            if (!ok || s.on != us || s.out[0] != 'M' || s.out[1] != 'Z') { free(s.out); return NULL; }
            *out_n = us;
            return s.out;
        }
        at += 46 + nl + le(h + 30, 2) + le(h + 32, 2);
    }
    return NULL;
}

/* ---------- download ---------- */
typedef struct { unsigned char *p; size_t n, cap; } Buf;

static int buf_add(Buf *b, const void *d, size_t k, size_t max)
{
    if (k > max - b->n) return 0;
    if (b->n + k + 1 > b->cap) {
        size_t cap = (b->n + k + 1) * 2;
        unsigned char *q = realloc(b->p, cap);
        if (!q) return 0;
        b->p = q; b->cap = cap;
    }
    memcpy(b->p + b->n, d, k);
    b->n += k; b->p[b->n] = 0;
    return 1;
}

static void progress(volatile int *pct, size_t got, long total) { if (pct && total > 0) *pct = (int)(got >= (size_t)total ? 100 : got * 100.0 / total); }

/* the token in the file named by DW_GITHUB_TOKEN_FILE; 0 = none, or not a token */
int dw_update_token(char *out, size_t n)
{
    const char *path = getenv("DW_GITHUB_TOKEN_FILE");
    FILE *f = path && *path ? fopen(path, "rb") : NULL;
    char t[300];
    const char *s = t;
    size_t k;
    out[0] = 0;
    if (!f) return 0;
    k = fread(t, 1, sizeof t - 1, f);
    fclose(f);
    t[k] = 0;
    if (!strncmp(s, "\xEF\xBB\xBF", 3)) s += 3;
    s += strspn(s, " \t\r\n");
    k = strspn(s, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_");
    if (!k || k >= n || s[k + strspn(s + k, " \t\r\n")]) return 0;
    memcpy(out, s, k);
    out[k] = 0;
    return 1;
}

#ifdef _WIN32
/* certificates are checked by Windows; a redirect from https to http is refused by default */
static int http_get(const char *url, const char *token, size_t max, long total, volatile int *pct, Buf *b)
{
    wchar_t wurl[512], host[256], path[512];
    URL_COMPONENTS uc;
    HINTERNET s = NULL, c = NULL, r = NULL;
    DWORD tls = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2, status = 0, sz = sizeof status, k;
    static char chunk[32768];
    int ok = 0;
    MultiByteToWideChar(CP_UTF8, 0, url, -1, wurl, 512);
    memset(&uc, 0, sizeof uc); uc.dwStructSize = sizeof uc;
    uc.lpszHostName = host; uc.dwHostNameLength = 256; uc.lpszUrlPath = path; uc.dwUrlPathLength = 512;
    if (!WinHttpCrackUrl(wurl, 0, 0, &uc)) return 0;
    s = WinHttpOpen(L"DW1-Port", 4 /* automatic proxy, Windows 8.1 and later */, NULL, NULL, 0);
    if (!s) s = WinHttpOpen(L"DW1-Port", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, NULL, NULL, 0);
    if (!s) goto end;
    WinHttpSetOption(s, WINHTTP_OPTION_SECURE_PROTOCOLS, &tls, sizeof tls);
    WinHttpSetTimeouts(s, 10000, 10000, 15000, 20000);
    c = WinHttpConnect(s, host, uc.nPort, 0);
    if (!c) goto end;
    r = WinHttpOpenRequest(c, L"GET", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
    if (r && token) {   /* the header would go along with a redirect */
        DWORD off = WINHTTP_DISABLE_REDIRECTS;
        wchar_t head[320];
        int i, k = swprintf(head, 320, L"Authorization: Bearer ");
        for (i = 0; token[i] && k < 319; i++) head[k++] = (wchar_t)token[i];
        head[k] = 0;
        if (!WinHttpSetOption(r, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof off)
            || !WinHttpAddRequestHeaders(r, head, (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD)) goto end;
    }
    if (!r || !WinHttpSendRequest(r, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(r, NULL)) goto end;
    if (!WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &sz, WINHTTP_NO_HEADER_INDEX) || status != 200) goto end;
    for (;;) {
        if (!WinHttpReadData(r, chunk, sizeof chunk, &k)) goto end;
        if (!k) break;
        if (!buf_add(b, chunk, k, max)) goto end;
        progress(pct, b->n, total);
    }
    ok = 1;
end:
    if (!ok) fprintf(stderr, "[update] %s: error %lu, status %lu\n", url, (unsigned long)GetLastError(), (unsigned long)status);
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
    return ok;
}
#else
/* Linux build (tests only): the curl program */
static int http_get(const char *url, const char *token, size_t max, long total, volatile int *pct, Buf *b)
{
    char cmd[1000], chunk[32768];
    FILE *f;
    size_t k;
    int ok = 1;
    if (token) snprintf(cmd, sizeof cmd, "curl -fsS --max-time 120 -H 'Authorization: Bearer %s' '%s'", token, url);
    else snprintf(cmd, sizeof cmd, "curl -fsSL --max-time 120 '%s'", url);
    if (!(f = popen(cmd, "r"))) return 0;
    while ((k = fread(chunk, 1, sizeof chunk, f)) > 0) { if (!buf_add(b, chunk, k, max)) { ok = 0; break; } progress(pct, b->n, total); }
    return pclose(f) == 0 && ok;
}
#endif

int dw_update_check(const char *current, DwUpdate *u)
{
    Buf b = { 0 };
    char token[256];
    int r = -1, ok = 0;
    if (dw_update_token(token, sizeof token)) {
        ok = http_get(DW_UPDATE_LIST, token, MAX_LIST, 0, NULL, &b);
        fprintf(stderr, "[update] GitHub token: %s\n", ok ? "used" : "failed, trying without it");
        if (!ok) b.n = 0;
    }
    if (!ok) ok = http_get(DW_UPDATE_LIST, NULL, MAX_LIST, 0, NULL, &b);
    if (ok && b.n) r = dw_update_parse((char *)b.p, b.n, current, u);
    free(b.p);
    fprintf(stderr, "[update] this version %s, newer: %s\n", current, r > 0 ? u->version : r == 0 ? "none" : "could not check");
    return r;
}

int dw_update_fetch(const DwUpdate *u, const char *folder, volatile int *pct, char *setup, size_t n)
{
    char url[400], hex[65];
    Buf b = { 0 };
    unsigned char *exe = NULL;
    size_t en = 0;
    FILE *f;
    int rc = DW_UP_NETWORK, ok;
    snprintf(url, sizeof url, DW_UPDATE_FILES "/v%s/" ASSET, u->version, u->version);
    if (http_get(url, NULL, MAX_ZIP, u->size, pct, &b)) {
        rc = DW_UP_DAMAGED;
        if (b.n == (size_t)u->size) {
            dw_sha256_hex(b.p, b.n, hex);
            if (!strcmp(hex, u->sha256)) exe = dw_unzip_exe(b.p, b.n, &en);
        }
    }
    free(b.p);
    if (exe) {
        snprintf(setup, n, "%s/Update", folder);
        make_dir(setup);
        snprintf(setup, n, "%s/Update/" SETUP, folder);
        rc = DW_UP_WRITE;
        if ((f = fopen(setup, "wb"))) {
            ok = fwrite(exe, 1, en, f) == en;
            if (fclose(f)) ok = 0;
            if (ok) rc = DW_UP_OK; else remove(setup);
        }
        free(exe);
    }
    fprintf(stderr, "[update] download of %s: %d\n", u->version, rc);
    return rc;
}

int dw_update_cleanup(const char *folder)
{
    char p[1200];
    FILE *f;
    snprintf(p, sizeof p, "%s/Update/" SETUP, folder);
    remove(p);
    if ((f = fopen(p, "rb"))) { fclose(f); return 0; }
    snprintf(p, sizeof p, "%s/Update", folder);
    remove_dir(p);   /* only when empty */
    return 1;
}

int dw_update_run(const char *setup)
{
#ifdef _WIN32
    char exe[1100], full[1200], cmd[2600], *sl;
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD n = GetModuleFileNameA(NULL, exe, sizeof exe);
    if (!n || n >= sizeof exe || !(sl = strrchr(exe, '\\'))) return 0;
    *sl = 0;
    n = GetFullPathNameA(setup, sizeof full, full, NULL);
    if (!n || n >= sizeof full) return 0;
    /* /D must be the last option and has no quotes, even with spaces (rule of NSIS) */
    snprintf(cmd, sizeof cmd, "\"%s\" /S /UPDATE /D=%s", full, exe);
    memset(&si, 0, sizeof si); si.cb = sizeof si;
    if (!CreateProcessA(full, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) { fprintf(stderr, "[update] could not open the installer: error %lu\n", (unsigned long)GetLastError()); return 0; }
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return 1;
#else
    (void)setup;
    return 0;
#endif
}
