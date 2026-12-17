#ifndef DW_SPU_H
#define DW_SPU_H
/* SPU do PlayStation em software: 24 vozes ADPCM, ADSR, varredura de volume,
   ruido, reverb e 512 KB de memoria de som. Saida estereo de 16 bits a 44100 Hz. */
#include <stdint.h>

void spu_reset(void);
/* registradores 0x1F801C00-0x1F801FFF (16 bits) */
uint16_t spu_read(uint32_t addr);
void spu_write(uint32_t addr, uint16_t v);
/* transferencia por DMA (canal 4): n palavras de 16 bits a partir do endereco de transferencia */
void spu_dma_write(const uint16_t *src, uint32_t n);
void spu_dma_read(uint16_t *dst, uint32_t n);
/* gera n amostras estereo (intercaladas L,R) */
void spu_render(int16_t *out, int n);

#endif
