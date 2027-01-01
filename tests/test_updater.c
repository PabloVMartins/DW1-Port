/* Updater pieces: versions, list of releases, SHA-256 and .zip. See tests/test_updater.sh. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/platform/updater.h"

static int fails;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); fails++; } } while (0)
#define H "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
#define REL(v, extra, name, digest) "{\"tag_name\":\"v" v "\"," extra "\"body\":\"text \\\"0.9.99\\\"\",\"assets\":[{\"name\":\"" name "\",\"size\":1000,\"digest\":" digest "}]}"
#define GOOD(v) REL(v, "\"draft\":false,", "Install_Digimon_World_" v ".zip", "\"sha256:" H "\"")

static int parse(const char *j, const char *cur, DwUpdate *u) { return dw_update_parse(j, strlen(j), cur, u); }

static unsigned char *load(const char *p, size_t *n)
{
    FILE *f = fopen(p, "rb");
    unsigned char *b;
    if (!f) { printf("FAIL: cannot open %s\n", p); exit(1); }
    fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); rewind(f);
    b = malloc(*n + 1);
    if (fread(b, 1, *n, f) != *n) exit(1);
    fclose(f);
    return b;
}

/* what is in the file named by DW_GITHUB_TOKEN_FILE */
static int token(const char *text, char *out, size_t n)
{
    FILE *f = fopen("token.txt", "wb");
    int r;
    fputs(text, f); fclose(f);
    r = dw_update_token(out, n);
    remove("token.txt");
    return r;
}

int main(int argc, char **argv)
{
    DwUpdate u;
    char hex[65];
    CHECK(dw_version_compare("0.9.9", "0.9.10") < 0);
    CHECK(dw_version_compare("1.0.0", "0.9.99") > 0);
    CHECK(dw_version_compare("0.9.57", "0.9.57") == 0);
    CHECK(dw_version_compare("0.9.57-x", "0.9.57") == -99);
    CHECK(dw_version_compare("0.9", "0.9.57") == -99);
    /* the newest one wins, whatever the order */
    CHECK(parse("[" GOOD("0.9.57") "," GOOD("0.10.0") "," GOOD("0.9.58") "]", "0.9.57", &u) == 1 && !strcmp(u.version, "0.10.0") && u.size == 1000);
    CHECK(parse("[" GOOD("0.9.57") "]", "0.9.57", &u) == 0);
    CHECK(parse("[" GOOD("0.9.56") "]", "0.9.57", &u) == 0);
    /* drafts, other files, missing or strange SHA-256 and strange tags are not offered */
    CHECK(parse("[" REL("0.9.58", "\"draft\":true,", "Install_Digimon_World_0.9.58.zip", "\"sha256:" H "\"") "]", "0.9.57", &u) == 0);
    CHECK(parse("[" REL("0.9.58", "", "source.zip", "\"sha256:" H "\"") "]", "0.9.57", &u) == 0);
    CHECK(parse("[" REL("0.9.58", "", "Install_Digimon_World_0.9.58.zip", "null") "]", "0.9.57", &u) == 0);
    CHECK(parse("[" REL("0.9.58", "", "Install_Digimon_World_0.9.58.zip", "\"sha256:12\"") "]", "0.9.57", &u) == 0);
    CHECK(parse("[" GOOD("0.9.58/../../x") "]", "0.9.57", &u) == 0);
    /* answers that are not a list (rate limit, a captive portal page) */
    CHECK(parse("{\"message\":\"rate limit\"}", "0.9.57", &u) == -1);
    CHECK(parse("<html>", "0.9.57", &u) == -1);
    CHECK(parse("[null,3,{}]", "0.9.57", &u) == 0);
    dw_sha256_hex((const unsigned char *)"abc", 3, hex);
    CHECK(!strcmp(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    dw_sha256_hex((const unsigned char *)"", 0, hex);
    CHECK(!strcmp(hex, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    {
        static char var[] = "DW_GITHUB_TOKEN_FILE=token.txt";
        char t[32];
        CHECK(!dw_update_token(t, sizeof t));   /* no variable */
        putenv(var);
        CHECK(!dw_update_token(t, sizeof t));   /* no file */
        CHECK(token("\xEF\xBB\xBFgithub_pat_1aB\r\n", t, sizeof t) && !strcmp(t, "github_pat_1aB"));
        CHECK(!token("", t, sizeof t));
        CHECK(!token("abc\r\nX-Other: 1", t, sizeof t));   /* never another header */
        CHECK(!token("abc'; ls", t, sizeof t));
        CHECK(!token("0123456789012345678901234567890123456789", t, sizeof t));   /* does not fit */
    }
    if (argc > 3) {   /* <zip> <its .exe> <sha256 of the zip> */
        size_t zn, en, on = 0, i;
        unsigned char *z = load(argv[1], &zn), *e = load(argv[2], &en), *o = dw_unzip_exe(z, zn, &on), *cut;
        dw_sha256_hex(z, zn, hex);
        CHECK(!strcmp(hex, argv[3]));
        CHECK(o && on == en && !memcmp(o, e, en));
        free(o);
        srand(1);
        for (i = 0; i < 150; i++) {   /* damaged files must fail or give some output, never crash */
            size_t k = i < 50 ? (size_t)rand() % zn : zn;
            cut = malloc(k + 1);
            memcpy(cut, z, k);
            if (i >= 50) { int q; for (q = 0; q < 4; q++) cut[i < 100 ? (size_t)rand() % 400 : zn - 1 - (size_t)rand() % 150] ^= (unsigned char)(1 + rand() % 255); }
            o = dw_unzip_exe(cut, k, &on);
            if (i < 50) CHECK(!o);
            free(o); free(cut);
        }
        free(z); free(e);
    }
    printf(fails ? "%d FAILURES\n" : "updater: all tests passed\n", fails);
    return fails != 0;
}
