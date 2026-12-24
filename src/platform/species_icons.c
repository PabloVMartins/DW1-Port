/* 16x16 icon of any species, for the evolution chart and the tournament bracket.
 *
 * The icons are the ones of the tournament on the player's disc (STDDAT/STDTIM.BIN: two pages of 4 bits
 * per pixel, 8 species a row, 4 pictures each), for types 1 to 112. Picture 112 is Machinedramon, not
 * WaruSeadramon, and Meteormon has none: those two take the picture of the species with the same body
 * and get colors of their own here.
 *
 * A new species brings its icon in icon.tim (new_digimon.c); without it, it borrows one.
 *
 * Compiled with the decomp (see tools/build_game.sh). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dw/types.h>
#include <dw/ids.h>
#include <dw/params.h>
#include <dw/entity.h>
#include <dw/partner.h>
#include "evolution_tree.h"
#include "new_digimon.h"

extern uint8_t STD_DIGIMON_SPRITE_CLUT[];
uint8_t *dw_cd_read_file(const char *path, uint32_t *size);   /* psx_cd.c */

enum { DISC_PALETTES = 7, LAST_PICTURE = 112, NEW_PALETTES = 9 };
enum { NEW_PICTURE = 120, NEW_PALETTE_Y = 489 };   /* bracket: free place in the second page and in the palettes */
#define C(r, g, b) (uint16_t)(0x8000 | (r) >> 3 | ((g) >> 3) << 5 | ((b) >> 3) << 10)
#define OUTLINE C(32, 16, 8)

/* species whose picture is another one's; palette 0: the colors of that picture */
static const struct { uint8_t type, picture, palette; uint16_t colors[16]; } OTHER[] = {
	/* WaruSeadramon, from MegaSeadramon: black mask and body, cream horn, tan mane, yellow eye */
	{ 112, 61, DISC_PALETTES, { 0, C(152, 152, 160), C(48, 48, 56), C(96, 96, 104), C(176, 152, 88), C(104, 88, 48), C(152, 48, 56), C(200, 184, 152),
	                            C(96, 96, 104), C(88, 24, 32), C(232, 216, 152), C(88, 88, 88), C(48, 48, 56), C(232, 200, 40), OUTLINE, OUTLINE } },
	/* Meteormon, from Gotsumon: brown stone */
	{ 113, 68, DISC_PALETTES + 1, { 0, C(232, 200, 40), C(72, 60, 44), C(128, 112, 88), C(128, 112, 88), C(72, 60, 44), C(128, 112, 88), C(200, 184, 152),
	                                C(128, 112, 88), C(72, 60, 44), C(200, 184, 152), C(136, 112, 80), C(80, 64, 40), C(48, 36, 24), OUTLINE, OUTLINE } },
	{ 115, 112, 0, { 0 } },
};
enum { N_OTHER = sizeof OTHER / sizeof OTHER[0] };

static uint16_t palettes[DW_ICON_PALETTES][16];
static uint8_t page[2][256][128];

static uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }

static void load(void)
{
	static int done;
	uint32_t size;
	uint8_t *f;
	const uint8_t *p;
	int k;
	if (done) return;
	done = 1;
	f = dw_cd_read_file("STDDAT/STDTIM.BIN", &size);
	if (f && size >= 2 * 0x8220) {
		for (k = 0; k < 2; k++) {
			p = f + k * 0x8220;
			if (rd32(p) != 0x10 || rd32(p + 4) != 8) { fprintf(stderr, "[icons] STDTIM.BIN is not as expected\n"); break; }
			if (!k) memcpy(palettes, p + 20, sizeof palettes[0] * DISC_PALETTES);
			memcpy(page[k], p + 20 + 512 + 12, sizeof page[k]);
		}
	} else fprintf(stderr, "[icons] STDDAT/STDTIM.BIN is missing on the disc\n");
	free(f);
	for (k = 0; k < N_OTHER; k++) if (OTHER[k].palette) memcpy(palettes[OTHER[k].palette], OTHER[k].colors, sizeof palettes[0]);
}

const uint16_t *dw_icon_palette(int palette)
{
	const uint16_t *own = palette >= NEW_PALETTES ? dw_new_species_icon(NUM_DIGIMON_ORIG + palette - NEW_PALETTES, NULL) : NULL;
	load();
	return own ? own : palettes[palette];
}

int dw_species_icon(int type, int frame, uint8_t out[16][8])
{
	int k, y, palette = 0;
	const uint8_t *pixels;
	load();
	if (dw_new_species_icon(type, &pixels)) {
		memcpy(out, pixels, 16 * 8);
		return NEW_PALETTES + type - NUM_DIGIMON_ORIG;
	}
	memset(out, 0, 16 * 8);
	type = dwDigimonFigure(type);
	for (k = 0; k < N_OTHER; k++) if (OTHER[k].type == type) { type = OTHER[k].picture; palette = OTHER[k].palette; break; }
	if (type < 1 || type > LAST_PICTURE) return 0;
	for (y = 0; y < 16; y++)
		memcpy(out[y], &page[(type - 1) / 64][(type - 1) % 64 / 8 * 32 + (frame >> 1 & 1) * 16 + y][(type - 1) % 8 * 16 + (frame & 1) * 8], 8);
	return palette ? palette : type < 112 ? STD_DIGIMON_SPRITE_CLUT[type] : 0;
}

/* ---- bracket of the tournament (patch 0037) ---- */
void dwBracketIcons(void)
{
	RECT r;
	load();
	int k, type = PARTNER_ENTITY.digimonEntity.entity.type;
	const uint8_t *pixels;
	const uint16_t *colors = dw_new_species_icon(type, &pixels);
	setRECT(&r, 288, 480 + DISC_PALETTES, 16, NEW_PALETTES - DISC_PALETTES);
	LoadImage(&r, (u_long *)palettes[DISC_PALETTES]);
	if (colors) {
		setRECT(&r, 288, NEW_PALETTE_Y, 16, 1);
		LoadImage(&r, (u_long *)colors);
		for (k = 0; k < 4; k++) {               /* the four pictures of the bracket */
			setRECT(&r, 0x3C0 + ((NEW_PICTURE - 1) % 8 * 32 + (k & 1) * 16) / 4, (NEW_PICTURE - 1) % 64 / 8 * 32 + (k >> 1) * 16, 4, 16);
			LoadImage(&r, (u_long *)pixels);
		}
	}
	DrawSync(0);
}
int32_t dwBracketPicture(int32_t type)
{
	int k;
	if (dw_new_species_icon(type, NULL)) return NEW_PICTURE;
	type = dwDigimonFigure(type);
	for (k = 0; k < N_OTHER; k++) if (OTHER[k].type == type) return OTHER[k].picture;
	return type;
}
void dwBracketIcon(POLY_FT4 *p, int32_t type)
{
	int k;
	if (dw_new_species_icon(type, NULL)) { p->clut = GetClut(288, NEW_PALETTE_Y); return; }
	if (type == 64) p->tpage = GetTPage(0, 1, 0x380, 0);        /* the last of the first page, not the first of the second */
	for (k = 0; k < N_OTHER; k++) if (OTHER[k].type == type && OTHER[k].palette) p->clut = GetClut(288, 480 + OTHER[k].palette);
}
