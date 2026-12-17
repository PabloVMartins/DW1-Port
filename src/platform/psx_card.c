/* libmcrd (memory card da Sony) sobre um arquivo .mcd.
   Formato: imagem crua de 128 KB (16 blocos de 8 KB, bloco 0 = diretorio), o mesmo
   dos emuladores (DuckStation, ePSXe, Mednafen .mcr/.mcd), entao saves sao trocaveis.
   So a porta 1 (canal 0x00) tem cartao; a porta 2 aparece vazia.
   Todos os comandos terminam na hora; MemCardSync entrega o resultado. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

struct DIRENTRY {
    char name[20];
    long attr;
    long size;
    struct DIRENTRY *next;
    long head;
    char system[4];
};

enum { CARD_SIZE = 128 * 1024, BLOCK = 8192, FRAME = 128 };
enum { McErrNone = 0, McErrCardNotExist = 1, McErrCardInvalid = 2, McErrNewCard = 3,
       McErrNotFormat = 4, McErrFileNotExist = 5, McErrAlreadyExist = 6, McErrBlockFull = 7 };
enum { FnExist = 1, FnAccept = 2, FnReadFile = 3, FnWriteFile = 4 };

static uint8_t card[CARD_SIZE];
static int card_loaded;
static char card_path[1024] = "cartao1.mcd";
static long mc_cmd, mc_res;
static int mc_pending;

const char *dw_card_get_path(void) { return card_path; }

void dw_card_set_path(const char *p)
{
    snprintf(card_path, sizeof card_path, "%s", p);
}

static void frame_checksum(uint8_t *f)
{
    uint8_t x = 0;
    int i;
    for (i = 0; i < FRAME - 1; i++) x ^= f[i];
    f[FRAME - 1] = x;
}

static void format_card(void)
{
    int i;
    memset(card, 0, sizeof card);
    card[0] = 'M'; card[1] = 'C';
    frame_checksum(card);
    for (i = 1; i < 16; i++) {                     /* entradas de diretorio livres */
        uint8_t *f = card + i * FRAME;
        f[0] = 0xA0;
        f[8] = f[9] = 0xFF;
        frame_checksum(f);
    }
    for (i = 16; i < 36; i++) {                    /* lista de setores ruins: vazia */
        uint8_t *f = card + i * FRAME;
        memset(f, 0, FRAME);
        f[0] = f[1] = f[2] = f[3] = 0xFF;
        f[8] = f[9] = 0xFF;
        frame_checksum(f);
    }
    memcpy(card + 63 * FRAME, card, FRAME);        /* quadro de teste de escrita */
}

static void save_card(void)
{
    char tmp[1100];
    FILE *f;
    snprintf(tmp, sizeof tmp, "%s.tmp", card_path);
    f = fopen(tmp, "wb");
    if (!f) { fprintf(stderr, "[port] nao consegui gravar o memory card em %s\n", tmp); return; }
    if (fwrite(card, 1, CARD_SIZE, f) != CARD_SIZE) { fclose(f); remove(tmp); return; }
    fclose(f);
    remove(card_path);                              /* Windows: rename nao substitui */
    if (rename(tmp, card_path)) fprintf(stderr, "[port] nao consegui gravar o memory card em %s\n", card_path);
}

static void load_card(void)
{
    FILE *f;
    if (card_loaded) return;
    card_loaded = 1;
    f = fopen(card_path, "rb");
    if (f) {
        size_t n = fread(card, 1, CARD_SIZE, f);
        fclose(f);
        if (n == CARD_SIZE && card[0] == 'M' && card[1] == 'C') {
            fprintf(stderr, "[port] memory card: %s\n", card_path);
            return;
        }
        fprintf(stderr, "[port] %s nao e um memory card valido; usando um cartao novo (o arquivo so e substituido quando o jogo salvar)\n", card_path);
        format_card();
        return;
    }
    fprintf(stderr, "[port] memory card novo: %s\n", card_path);
    format_card();
    save_card();
}

static uint8_t *dir_entry(int blk) { return card + blk * FRAME; }  /* blk 1..15 */
static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static void wr32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }

/* primeiro bloco do arquivo com esse nome, ou 0 */
static int find_file(const char *name)
{
    int b;
    for (b = 1; b < 16; b++) {
        uint8_t *e = dir_entry(b);
        if ((e[0] & 0xF0) == 0x50 && (e[0] & 0x0F) == 1 && !strncmp((char *)e + 0x0A, name, 20)) return b;
    }
    return 0;
}

static int next_block(int b)
{
    uint8_t *e = dir_entry(b);
    int n = e[8] | e[9] << 8;
    return (n == 0xFFFF || n > 14) ? 0 : n + 1;
}

/* copia entre memoria e arquivo; ofs/bytes em bytes dentro do arquivo */
static int file_io(const char *name, uint8_t *mem, long ofs, long bytes, int write)
{
    int b = find_file(name);
    long size, pos = 0;
    if (!b) return McErrFileNotExist;
    size = (long)rd32(dir_entry(b) + 4);
    if (ofs < 0 || bytes < 0 || ofs + bytes > size) return McErrFileNotExist;
    while (b && bytes > 0) {
        if (ofs < pos + BLOCK) {
            long in = ofs > pos ? ofs - pos : 0;
            long n = BLOCK - in;
            if (n > bytes) n = bytes;
            if (write) memcpy(card + b * BLOCK + in, mem, n);
            else memcpy(mem, card + b * BLOCK + in, n);
            mem += n; bytes -= n; ofs += n;
        }
        pos += BLOCK;
        b = next_block(b);
    }
    if (write) save_card();
    return McErrNone;
}

static long post(long cmd, long res) { mc_cmd = cmd; mc_res = res; mc_pending = 1; return 1; }

void MemCardInit(long f) { (void)f; }
void MemCardEnd(void) {}
void MemCardStart(void) { load_card(); }
void MemCardStop(void) {}

long MemCardExist(long chan)
{
    load_card();
    return post(FnExist, chan == 0 ? McErrNone : McErrCardNotExist);
}

long MemCardAccept(long chan)
{
    load_card();
    return post(FnAccept, chan == 0 ? McErrNone : McErrCardNotExist);
}

long MemCardReadFile(long chan, char *name, long *adrs, long ofs, long bytes)
{
    load_card();
    if (chan != 0) return post(FnReadFile, McErrCardNotExist);
    return post(FnReadFile, file_io(name, (uint8_t *)adrs, ofs, bytes, 0));
}

long MemCardWriteFile(long chan, char *name, long *adrs, long ofs, long bytes)
{
    load_card();
    if (chan != 0) return post(FnWriteFile, McErrCardNotExist);
    return post(FnWriteFile, file_io(name, (uint8_t *)adrs, ofs, bytes, 1));
}

long MemCardCreateFile(long chan, char *name, long blocks)
{
    int free_b[15], nf = 0, b, i;
    load_card();
    if (chan != 0) return McErrCardNotExist;
    if (find_file(name)) return McErrAlreadyExist;
    if (blocks < 1 || blocks > 15) return McErrBlockFull;
    for (b = 1; b < 16; b++) if ((dir_entry(b)[0] & 0xF0) == 0xA0) free_b[nf++] = b;
    if (nf < blocks) return McErrBlockFull;
    for (i = 0; i < blocks; i++) {
        uint8_t *e = dir_entry(free_b[i]);
        memset(e, 0, FRAME);
        e[0] = (uint8_t)(i == 0 ? 0x51 : (i == blocks - 1 ? 0x53 : 0x52));
        if (i == 0) wr32(e + 4, (uint32_t)(blocks * BLOCK));
        if (i == blocks - 1) { e[8] = e[9] = 0xFF; }
        else { e[8] = (uint8_t)(free_b[i + 1] - 1); e[9] = 0; }
        if (i == 0) strncpy((char *)e + 0x0A, name, 20);
        frame_checksum(e);
        memset(card + free_b[i] * BLOCK, 0, BLOCK);
    }
    save_card();
    return McErrNone;
}

long MemCardDeleteFile(long chan, char *name)
{
    int b;
    load_card();
    if (chan != 0) return McErrCardNotExist;
    b = find_file(name);
    if (!b) return McErrFileNotExist;
    while (b) {
        uint8_t *e = dir_entry(b);
        int nb = next_block(b);
        e[0] = (uint8_t)(0xA0 | (e[0] & 0x0F));
        frame_checksum(e);
        b = nb;
    }
    save_card();
    return McErrNone;
}

long MemCardFormat(long chan)
{
    load_card();
    if (chan != 0) return McErrCardNotExist;
    format_card();
    save_card();
    return McErrNone;
}

long MemCardUnformat(long chan) { (void)chan; return McErrNone; }

/* '?' casa qualquer caractere; '*' casa o resto */
static int match(const char *pat, const char *s)
{
    int i;
    for (i = 0; i < 20; i++) {
        if (pat[i] == '*') return 1;
        if (pat[i] == 0) return s[i] == 0;
        if (pat[i] != '?' && pat[i] != s[i]) return 0;
        if (s[i] == 0) return 0;
    }
    return 1;
}

long MemCardGetDirentry(long chan, char *name, struct DIRENTRY *dir, long *files, long ofs, long max)
{
    int b, seen = 0, n = 0;
    load_card();
    if (files) *files = 0;
    if (chan != 0) return McErrCardNotExist;
    for (b = 1; b < 16; b++) {
        uint8_t *e = dir_entry(b);
        char nm[21];
        if (!((e[0] & 0xF0) == 0x50 && (e[0] & 0x0F) == 1)) continue;
        memcpy(nm, e + 0x0A, 20); nm[20] = 0;
        if (!match(name, nm)) continue;
        if (seen++ < ofs) continue;
        if (n >= max) break;
        memset(&dir[n], 0, sizeof dir[n]);
        memcpy(dir[n].name, nm, 20);
        dir[n].attr = 0x51;
        dir[n].size = (long)rd32(e + 4);
        dir[n].head = b;
        n++;
    }
    if (files) *files = n;
    return McErrNone;
}

long MemCardSync(long mode, unsigned long *cmds, unsigned long *rslt)
{
    (void)mode;
    if (!mc_pending) return -1;
    mc_pending = 0;
    if (cmds) *cmds = (unsigned long)mc_cmd;
    if (rslt) *rslt = (unsigned long)mc_res;
    return 1;
}
