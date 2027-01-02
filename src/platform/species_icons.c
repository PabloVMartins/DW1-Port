/* 16x16 icon of any species, for the evolution chart and the tournament bracket.
 *
 * The icons are the ones of the tournament on the player's disc (STDDAT/STDTIM.BIN: two pages of 4 bits
 * per pixel, 8 species a row, 4 pictures each), for types 1 to 112. Picture 112 is Machinedramon, not
 * WaruSeadramon, and Meteormon has none: those two take the picture of the species with the same body
 * and get colors of their own here.
 *
 * A new species brings its icon in icon.tim (new_digimon.c); without it, it borrows one. The file has one
 * picture; the second one of the movement is made here (second_picture).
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
#include "../gpu/gpu.h"

extern uint8_t STD_DIGIMON_SPRITE_CLUT[];
uint8_t *dw_cd_read_file(const char *path, uint32_t *size);   /* psx_cd.c */

enum { DISC_PALETTES = 7, LAST_PICTURE = 112, NEW_PALETTES = 9 };
enum { NEW_PICTURE = 120, NEW_PALETTE_Y = 489 };   /* bracket: the first of 8 free places in the second page and in the palettes */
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

/* second pictures drawn for the port. The babies of the disc do more than crouch, and their icons are recognized by the
   sum (FNV-1a) of their 128 bytes: another icon in the folder of the species goes to crouch(). One hexadecimal digit is one pixel,
   the color of its palette; a dot is transparent */
static const struct { uint32_t sum; char rows[16][17]; } DRAWN[] = {
	/* Chicomon: as Punimon, flat and wider at the base */
	{ 0x699a8d90, {
		"................",
		"................",
		"................",
		"................",
		"...........34...",
		".........334....",
		"........342.....",
		".......345......",
		"...3344445......",
		"..3444444445....",
		"..4414444145....",
		"..6444444465....",
		"...25555552.....",
		"................",
		"................",
		"................",
	} },
	/* Chibimon: as Tokomon, the ears to the other side and the feet apart */
	{ 0xc0fa506a, {
		"................",
		"................",
		"..111....111....",
		"111441...141....",
		".12224111241....",
		"..1122222221....",
		"..14222222231...",
		"..12822288231...",
		"..18688868831...",
		"..18188818831.11",
		"..17881887531121",
		"...1888885311321",
		"..1111111112231.",
		".14221881422311.",
		".1111111111111..",
		"................",
	} },
	/* Zurumon: the second frame of the sprite of the icon */
	{ 0xcc54cb6c, {
		"................",
		"................",
		"................",
		"................",
		"................",
		"................",
		"................",
		"................",
		".....1122.......",
		"....144662......",
		"....1363662.....",
		"....11111122....",
		"................",
		"................",
		"................",
		"................",
	} },
	/* Pagumon: the second frame of the sprite of the icon */
	{ 0x096c57ea, {
		"................",
		"................",
		"................",
		"................",
		"................",
		"..111......111..",
		".12221...112221.",
		"1228811112222281",
		"1891942888882281",
		"1914422228911991",
		".11422222229911.",
		"..126222622281..",
		"..1272227222891.",
		"..1222122222891.",
		"...18181888891..",
		"....111111111...",
	} },
	/* Leafmon: the leaf and the head go down, and the eyes keep their light */
	{ 0x30f9a0c2, {
		"................",
		"................",
		"................",
		"................",
		"......777777....",
		"....778888877...",
		"...78..2....78..",
		".......2.2...8..",
		".....222222..8..",
		"....16116122.2..",
		"....1611612222..",
		"...2144111122...",
		"....34511123....",
		".....3333333....",
		"................",
		"................",
	} },
	/* Minomon: the head goes down, and the pacifier stays whole */
	{ 0xe050e2a2, {
		"................",
		".....11.57.11...",
		"....1217..1221..",
		"...1211112341...",
		"...1344441341...",
		"..1322223331....",
		".1c12221c1231...",
		".1a18121a12341..",
		".12b8891222341..",
		".148989122341...",
		"..119113444161..",
		"..121151134151..",
		"..11676711611...",
		"...156716551....",
		"....1656751.....",
		".....11711......",
	} },
};

/* second picture of an icon that has only one, as the ones of the disc move: the feet stay and the rest goes
   down one pixel. The row that disappears, in the lower half, is the one that looks most like its neighbors and
   takes the fewest details with it (an eye may be only one pixel high) */
static int px(const uint8_t *a, int x, int y) { return a[y * 8 + x / 2] >> (x & 1) * 4 & 15; }
static void crouch(const uint8_t *in, uint8_t *out)
{
	int x, y, top = 0, bottom = 15, row = 0, best = 1 << 30;
	memcpy(out, in, 16 * 8);
	while (top < 16 && !rd32(in + top * 8) && !rd32(in + top * 8 + 4)) top++;
	while (bottom > top && !rd32(in + bottom * 8) && !rd32(in + bottom * 8 + 4)) bottom--;
	if (bottom - top < 3) return;
	for (y = (top + bottom + 1) / 2; y < bottom; y++) {
		int cost = 0;
		for (x = 0; x < 16; x++) {
			int up = px(in, x, y) != px(in, x, y - 1), down = px(in, x, y) != px(in, x, y + 1);
			cost += up + down + (up && down ? 4 : 0);
		}
		if (cost < best) { best = cost; row = y; }
	}
	memcpy(out + (top + 1) * 8, in + top * 8, (row - top) * 8);
	memset(out + top * 8, 0, 8);
}
static void second_picture(const uint8_t *in, uint8_t *out)
{
	uint32_t sum = 0x811c9dc5;
	int k, x, y, c;
	for (k = 0; k < 16 * 8; k++) sum = (sum ^ in[k]) * 0x01000193;
	for (k = 0; k < (int)(sizeof DRAWN / sizeof DRAWN[0]); k++) if (DRAWN[k].sum == sum) {
		memset(out, 0, 16 * 8);
		for (y = 0; y < 16; y++) for (x = 0; x < 16; x++)
			if ((c = DRAWN[k].rows[y][x]) != '.') out[y * 8 + x / 2] |= (c <= '9' ? c - '0' : c - 'a' + 10) << (x & 1) * 4;
		return;
	}
	crouch(in, out);
}

int dw_species_icon(int type, int frame, uint8_t out[16][8])
{
	int k, y, palette = 0;
	const uint8_t *pixels;
	load();
	if (dw_new_species_icon(type, &pixels)) {
		if (frame & 1) second_picture(pixels, out[0]); else memcpy(out, pixels, 16 * 8);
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

/* ---- bracket of the tournament (patch 0037) ----
 * Each new species in it, the partner or an opponent, has a place of its own: picture 120 + k of the second page and row 489 + k
 * of the palettes. Up to eight, as many as take part */
static uint8_t placed[8];
static int n_placed;
static int bracket_place(int type)
{
	int k;
	for (k = 0; k < n_placed; k++) if (placed[k] == type) return k;
	return -1;
}
static void bracket_part(int k, int part, RECT *r)      /* one of the four pictures of a place */
{
	int n = NEW_PICTURE - 1 + k;
	setRECT(r, 0x3C0 + (n % 8 * 32 + (part & 1) * 16) / 4, n % 64 / 8 * 32 + (part >> 1) * 16, 4, 16);
}
void dwBracketIcons(const uint8_t *opponents)
{
	RECT r;
	int i, k;
	static uint8_t second[8][16 * 8];
	load();
	setRECT(&r, 288, 480 + DISC_PALETTES, 16, NEW_PALETTES - DISC_PALETTES);
	LoadImage(&r, (u_long *)palettes[DISC_PALETTES]);
	n_placed = 0;
	for (i = -1; i < 7; i++) {
		int type = i < 0 ? (int)PARTNER_ENTITY.digimonEntity.entity.type : opponents[i];
		const uint8_t *pixels;
		const uint16_t *colors = dw_new_species_icon(type, &pixels);
		if (!colors || bracket_place(type) >= 0) continue;
		k = n_placed++;
		placed[k] = (uint8_t)type;
		setRECT(&r, 288, NEW_PALETTE_Y + k, 16, 1);
		LoadImage(&r, (u_long *)colors);
		second_picture(pixels, second[k]);
		for (int part = 0; part < 4; part++) {
			bracket_part(k, part, &r);
			LoadImage(&r, (u_long *)(part & 1 ? second[k] : pixels));
		}
	}
	DrawSync(0);
}
/* for the scenarios: new species among the opponents of the bracket; -1 = the pictures or the colors of one are damaged */
int dw_bracket_rivals(void)
{
	extern uint8_t PARTICIPANT_TYPES[8];
	int i, part, y, n = 0;
	for (i = 0; i < 8; i++) {
		const uint8_t *pixels;
		const uint16_t *colors = dw_new_species_icon(PARTICIPANT_TYPES[i], &pixels);
		int k = bracket_place(PARTICIPANT_TYPES[i]);
		RECT r;
		if (!colors) continue;
		if (k < 0 || memcmp(&dw_gpu.vram[NEW_PALETTE_Y + k][288], colors, 32)) return -1;
		for (part = 0; part < 4; part += 2) {
			bracket_part(k, part, &r);
			for (y = 0; y < 16; y++) if (memcmp(&dw_gpu.vram[r.y + y][r.x], pixels + y * 8, 8)) return -1;
		}
		n += PARTICIPANT_TYPES[i] != PARTNER_ENTITY.digimonEntity.entity.type;
	}
	return n;
}
int32_t dwBracketPicture(int32_t type)
{
	int k = bracket_place(type);
	if (k >= 0) return NEW_PICTURE + k;
	type = dwDigimonFigure(type);
	for (k = 0; k < N_OTHER; k++) if (OTHER[k].type == type) return OTHER[k].picture;
	return type;
}
void dwBracketIcon(POLY_FT4 *p, int32_t type)
{
	int k = bracket_place(type);
	if (k >= 0) { p->clut = GetClut(288, NEW_PALETTE_Y + k); return; }
	if (type == 64) p->tpage = GetTPage(0, 1, 0x380, 0);        /* the last of the first page, not the first of the second */
	for (k = 0; k < N_OTHER; k++) if (OTHER[k].type == type && OTHER[k].palette) p->clut = GetClut(288, 480 + OTHER[k].palette);
}
