#ifndef DW_SPU_H
#define DW_SPU_H
/* Software PlayStation SPU: 24 ADPCM voices, ADSR, volume sweep,
   noise, reverb and 512 KB of sound memory. 16-bit stereo output at 44100 Hz. */
#include <stdint.h>

void spu_reset(void);
/* registradores 0x1F801C00-0x1F801FFF (16 bits) */
uint16_t spu_read(uint32_t addr);
void spu_write(uint32_t addr, uint16_t v);
/* DMA transfer (channel 4): n 16-bit words from the transfer address */
void spu_dma_write(const uint16_t *src, uint32_t n);
void spu_dma_read(uint16_t *dst, uint32_t n);
/* gera n amostras estereo (intercaladas L,R) */
void spu_render(int16_t *out, int n);

#endif
