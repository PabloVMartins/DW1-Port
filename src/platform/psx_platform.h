/* Platform services shared by the port's libraries. */
#ifndef DW_PSX_PLATFORM_H
#define DW_PSX_PLATFORM_H
#include <stdint.h>
#include "../disc/disc.h"
extern int dw_debug;
void dw_cd_attach(Disc *d);
int dw_cd_open_sparse(const char *listing, const char *dir);
extern int dw_cd_enable_movies;
/* controller: current button state in PadRead format (active = 1) */
uint32_t dw_pad_state(void);
uint32_t dw_pad_sample(void);   /* once per frame */
int dw_psx_ram_init(void);
extern uint8_t *dw_psx_ram;
void dw_sys_init(void);
#endif
