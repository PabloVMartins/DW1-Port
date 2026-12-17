/* Partes do "sistema" do PS1 usadas pelo jogo: heap (InitHeap3/malloc3/free3), rand da
   BIOS, scratchpad, simbolos de ligacao (_end, *_START dos overlays) e pequenas funcoes
   de libc com assinaturas antigas da Sony. */
#include <sys/types.h>
#include <libgpu.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "psx_platform.h"

int dw_debug;
unsigned long dw_scratchpad[256];

/* ---------- heap ---------- */
/* arena estatica (fica abaixo de 16 MB no executavel de 32 bits; o jogo guarda
   primitivas da GPU em memoria alocada daqui) */
#define DW_HEAP_SIZE (2u << 20)   /* o PS1 inteiro tinha 2 MB */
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
    fprintf(stderr, "[heap] malloc3(%u) falhou (em uso %u)\n", (unsigned)n, heap_inuse);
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
    fprintf(stderr, "[heap] free3 de ponteiro desconhecido %p\n", p);
}

/* ---------- libc antiga ---------- */
static uint32_t rand_seed = 0x24040001u;   /* BIOS A(2Fh) */
int rand(void) { rand_seed = rand_seed * 0x41C64E6Du + 0x3039u; return (int)((rand_seed >> 16) & 0x7FFF); }
void srand(unsigned int s) { rand_seed = s; }

int32_t dw_strlen(char *s) { return (int32_t)strlen(s); }
void dw_memcpy(uint8_t *dst, uint8_t *src, uint32_t size) { memmove(dst, src, size); }

/* ---------- libgpu: SetDrawOffset (0x80095030) ---------- */
void SetDrawOffset(DR_OFFSET *p, u_short *ofs)
{
    ((uint8_t *)p)[3] = 2;
    p->code[0] = 0xE5000000u | (((u_long)(int16_t)ofs[1] & 0x7FFu) << 11) | ((u_long)(int16_t)ofs[0] & 0x7FFu);
    p->code[1] = 0;
}

/* ---------- inicio dos overlays ----------
   Os simbolos btl_START, std_START... sao definidos no link (--defsym) com os enderecos
   reais de carga no PS1, dentro da janela de RAM em 0x80000000. Assim a leitura do
   arquivo *_REL.BIN acontece como no console; o codigo dos overlays em si ja esta
   ligado no executavel. (Pendente: restaurar os dados iniciais do overlay a cada carga.) */
