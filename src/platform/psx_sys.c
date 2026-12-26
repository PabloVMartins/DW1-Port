/* Parts of the PS1 "system" used by the game: heap (InitHeap3/malloc3/free3), BIOS
   rand, scratchpad, link symbols (_end, the overlays' *_START) and small libc
   functions with old Sony signatures. */
#include <sys/types.h>
#include <libgpu.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "psx_platform.h"

int dw_debug;
unsigned long dw_scratchpad[256];

/* ---------- heap ---------- */
/* static arena (stays below 16 MB in the 32-bit executable; the game keeps
   GPU primitives in memory allocated from here) */
#define DW_HEAP_SIZE (4u << 20)   /* the whole PS1 had 2 MB; the scenery Digimon need more models at once */
static uint8_t heap_arena[DW_HEAP_SIZE] __attribute__((aligned(16)));
unsigned long _end, _stack_addr, _stack_size;

void dw_sys_init(void)
{
    _end = (unsigned long)(uintptr_t)heap_arena;
    _stack_size = 0;
    _stack_addr = (unsigned long)(uintptr_t)(heap_arena + DW_HEAP_SIZE - 16);
}

typedef struct Blk { uint32_t size; uint32_t used; struct Blk *next; uint32_t pad; } Blk;
static Blk *heap_first;
static uint32_t heap_peak, heap_inuse;

void InitHeap3(unsigned long *head, unsigned long size)
{
    heap_first = (Blk *)head;
    heap_first->size = (uint32_t)(size & ~15u) - sizeof(Blk);
    heap_first->used = 0;
    heap_first->next = NULL;
    heap_inuse = heap_peak = 0;
}

void *malloc3(size_t n)
{
    Blk *b;
    uint32_t need = (uint32_t)((n + 15) & ~15u);
    for (b = heap_first; b; b = b->next) {
        if (b->used || b->size < need) continue;
        if (b->size >= need + sizeof(Blk) + 16) {
            Blk *r = (Blk *)((uint8_t *)(b + 1) + need);
            r->size = b->size - need - sizeof(Blk);
            r->used = 0; r->next = b->next;
            b->size = need; b->next = r;
        }
        b->used = 1;
        heap_inuse += b->size;
        if (heap_inuse > heap_peak) heap_peak = heap_inuse;
        return b + 1;
    }
    fprintf(stderr, "[heap] malloc3(%u) failed (in use %u)\n", (unsigned)n, heap_inuse);
    return NULL;
}

void free3(void *p)
{
    Blk *b, *prev = NULL;
    if (!p) return;
    for (b = heap_first; b; prev = b, b = b->next) {
        if (b + 1 != p) continue;
        b->used = 0;
        heap_inuse -= b->size;
        if (b->next && !b->next->used) { b->size += b->next->size + sizeof(Blk); b->next = b->next->next; }
        if (prev && !prev->used) { prev->size += b->size + sizeof(Blk); prev->next = b->next; }
        return;
    }
    fprintf(stderr, "[heap] free3 of an unknown pointer %p\n", p);
}

/* ---------- old libc ---------- */
static uint32_t rand_seed = 0x24040001u;   /* BIOS A(2Fh) */
int rand(void) { rand_seed = rand_seed * 0x41C64E6Du + 0x3039u; return (int)((rand_seed >> 16) & 0x7FFF); }
void srand(unsigned int s) { rand_seed = s; }
uint32_t dw_rand_state(void) { return rand_seed; }

int32_t dw_strlen(char *s) { return (int32_t)strlen(s); }
void dw_memcpy(uint8_t *dst, uint8_t *src, uint32_t size) { memmove(dst, src, size); }

/* ---------- libgpu: SetDrawOffset (0x80095030) ---------- */
void SetDrawOffset(DR_OFFSET *p, u_short *ofs)
{
    ((uint8_t *)p)[3] = 2;
    p->code[0] = 0xE5000000u | (((u_long)(int16_t)ofs[1] & 0x7FFu) << 11) | ((u_long)(int16_t)ofs[0] & 0x7FFu);
    p->code[1] = 0;
}

/* ---------- overlay starts ----------
   The symbols btl_START, std_START... are defined at link time (--defsym) with the
   real PS1 load addresses, inside the RAM window at 0x80000000. This way reading the
   *_REL.BIN file happens as on the console; the overlay code itself is already
   linked into the executable. (Pending: restore the overlay's initial data on each load.) */
