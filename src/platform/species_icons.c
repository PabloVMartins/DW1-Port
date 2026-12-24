/* Small icon of any species, for the evolution chart and the tournament bracket.
 *
 * The disc has the icons of types 1 to 112 (the tournament uses them: STDDAT/STDTIM.BIN, two pages of
 * 4 bits per pixel, 8 species a row, 4 pictures each). The others have none: their icon is a small
 * picture of the 3D model from the player's disc, made here at run time. It has 32x32 pixels and is drawn
 * at the size of the others: only the resolution of the PS1 asked for 16.
 *
 * Compiled with the decomp (see tools/build_game.sh). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dw/types.h>
#include <dw/ids.h>
#include <dw/params.h>
#include <dw/entity.h>
#include "evolution_tree.h"

extern uint8_t STD_DIGIMON_SPRITE_CLUT[];
uint8_t *dw_cd_read_file(const char *path, uint32_t *size);   /* psx_cd.c */

enum { DISC_PALETTES = 7, LAST_DISC_ICON = 112, G = 32, S = 4, N = G * S };
static const uint8_t NO_ICON[] = { 113, 115 };        /* one palette each, after the ones of the disc */

static uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static int rd16(const uint8_t *p) { int16_t v; memcpy(&v, p, 2); return v; }

static uint16_t palettes[DW_ICON_PALETTES][16];
static uint8_t page[2][256][128];
static uint8_t made[sizeof NO_ICON][G][16];

/* ---- picture of a model ---- */
typedef struct { float x, y, z, u, v; } Pt;
static float depth[N][N];
static uint8_t color[N][N][3], filled[N][N];
static const uint8_t *tex_pixels, *tex_colors;
static int tex_rows;

static void triangle(const Pt *a, const Pt *b, const Pt *c, int textured, int row, const uint8_t *rgb, float light)
{
	float area = (b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x);
	int x, y, i, x0, x1, y0, y1;
	if (fabsf(area) < 1e-6f) return;
	x0 = (int)floorf(fminf(a->x, fminf(b->x, c->x))); x1 = (int)ceilf(fmaxf(a->x, fmaxf(b->x, c->x)));
	y0 = (int)floorf(fminf(a->y, fminf(b->y, c->y))); y1 = (int)ceilf(fmaxf(a->y, fmaxf(b->y, c->y)));
	for (y = y0 < 0 ? 0 : y0; y <= y1 && y < N; y++) for (x = x0 < 0 ? 0 : x0; x <= x1 && x < N; x++) {
		float px = x + 0.5f, py = y + 0.5f, z, w[3];
		uint8_t o[3];
		w[0] = ((b->x - px) * (c->y - py) - (b->y - py) * (c->x - px)) / area;
		w[1] = ((c->x - px) * (a->y - py) - (c->y - py) * (a->x - px)) / area;
		w[2] = 1 - w[0] - w[1];
		if (w[0] < 0 || w[1] < 0 || w[2] < 0) continue;
		z = w[0] * a->z + w[1] * b->z + w[2] * c->z;
		if (filled[y][x] && z >= depth[y][x]) continue;
		if (textured) {
			int u = (int)(w[0] * a->u + w[1] * b->u + w[2] * c->u) & 255, v = (int)(w[0] * a->v + w[1] * b->v + w[2] * c->v) & 127;
			int k = tex_pixels[v * 128 + u / 2], t;
			k = u & 1 ? k >> 4 : k & 15;
			t = (uint16_t)rd16(tex_colors + 2 * (row * 16 + k));
			if (!t) continue;
			o[0] = (uint8_t)((t & 31) << 3); o[1] = (uint8_t)((t >> 5 & 31) << 3); o[2] = (uint8_t)((t >> 10 & 31) << 3);
		} else memcpy(o, rgb, 3);
		for (i = 0; i < 3; i++) color[y][x][i] = (uint8_t)(o[i] * light);
		depth[y][x] = z; filled[y][x] = 1;
	}
}

/* all faces of the model seen from the front, turned a little to the side as the icons of the disc */
static int draw_model(int type)
{
	static float rot[64][3][3], pos[64][3];
	static int16_t object[64];
	const uint8_t *file, *tmd, *objs;
	uint8_t *tim;
	uint32_t size, tim_size, nobj;
	float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f, scale = 1;
	const float ca = cosf(0.6f), sa = sinf(0.6f), ct = cosf(0.15f), st = sinf(0.15f);
	int bones = dw_standing_model(type, &file, &size, rot, pos, object), pass, b;
	if (!bones || !(tim = dw_cd_read_file("CHDAT/ALLTIM.TIM", &tim_size))) return 0;
	if ((uint32_t)(type + 1) * 0x4800 > tim_size) { free(tim); return 0; }
	tex_colors = tim + type * 0x4800 + 20;
	tex_rows = rd16(tex_colors - 2);
	tex_pixels = tex_colors + tex_rows * 32 + 12;
	memset(filled, 0, sizeof filled);
	tmd = file + rd32(file); objs = tmd + 12; nobj = rd32(tmd + 8);
	for (pass = 0; pass < 2; pass++) {        /* first the size, then the picture */
		for (b = 1; b < bones; b++) {
			const uint8_t *ob, *vs, *p;
			uint32_t n, nv;
			if (object[b] < 0 || (uint32_t)object[b] >= nobj) continue;
			ob = objs + object[b] * 28;
			vs = objs + rd32(ob); nv = rd32(ob + 4); p = objs + rd32(ob + 16);
			for (n = rd32(ob + 20); n && p + 4 < file + size; n--, p += 4 + p[1] * 4) {
				int mode = p[3], quad = mode & 8, tex = mode & 4, gour = mode & 16, lit = !(p[2] & 1), m = quad ? 4 : 3, k, i, q = 0;
				const uint8_t *d = p + 4;
				Pt v[4];
				float nx, ny, nz, len;
				if ((mode & 0xe0) != 0x20) continue;     /* only polygons */
				if (tex) q += m * 2;
				if (!lit) q += 2 * ((p[2] & 4) || gour ? m : 1);
				else if (!tex) q += 2 * (p[2] & 4 ? m : 1);
				for (k = 0; k < m; k++) {
					uint32_t id = (uint16_t)rd16(d + 2 * (lit ? (gour ? q + 1 + 2 * k : q + 1 + k) : q + k));
					float w[3], e[3];
					if (id >= nv) break;
					for (i = 0; i < 3; i++) w[i] = pos[b][i] + rot[b][i][0] * rd16(vs + 8 * id) + rot[b][i][1] * rd16(vs + 8 * id + 2) + rot[b][i][2] * rd16(vs + 8 * id + 4);
					e[0] = ca * w[0] + sa * w[2]; e[2] = -sa * w[0] + ca * w[2];
					e[1] = ct * w[1] - st * e[2]; e[2] = st * w[1] + ct * e[2];
					v[k].x = e[0]; v[k].y = e[1]; v[k].z = e[2];
					v[k].u = tex ? d[4 * k] + 0.5f : 0; v[k].v = tex ? d[4 * k + 1] + 0.5f : 0;
				}
				if (k < m) continue;
				if (!pass) {
					for (k = 0; k < m; k++) { x0 = fminf(x0, v[k].x); x1 = fmaxf(x1, v[k].x); y0 = fminf(y0, v[k].y); y1 = fmaxf(y1, v[k].y); }
					continue;
				}
				nx = (v[1].y - v[0].y) * (v[2].z - v[0].z) - (v[1].z - v[0].z) * (v[2].y - v[0].y);
				ny = (v[1].z - v[0].z) * (v[2].x - v[0].x) - (v[1].x - v[0].x) * (v[2].z - v[0].z);
				nz = (v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[1].y - v[0].y) * (v[2].x - v[0].x);
				len = sqrtf(nx * nx + ny * ny + nz * nz);
				if (len < 1e-3f) continue;
				for (k = 0; k < m; k++) {
					v[k].x = (v[k].x - (x0 + x1) / 2) * scale + N / 2;
					v[k].y = (v[k].y - y1) * scale + N - S;          /* the last row is for the outline */
				}
				k = tex ? ((uint16_t)rd16(d + 2) >> 6) - 488 : 0;
				if (k < 0 || k >= tex_rows) k = 0;
				len = 0.65f + 0.35f * fabsf(0.4f * nx - 0.7f * ny - 0.6f * nz) / len;
				triangle(&v[0], &v[1], &v[2], tex, k, d, len);
				if (quad) triangle(&v[1], &v[2], &v[3], tex, k, d, len);
			}
		}
		if (x1 <= x0 || y1 <= y0) break;
		scale = fminf((N - 2 * S) / (x1 - x0), (N - 2 * S) / (y1 - y0));
	}
	free(tim);
	return x1 > x0;
}

/* 14 colors and a dark outline */
static void make_icon(int type, uint8_t out[G][16], uint16_t *pal)
{
	static float cell[G * G][3];
	static uint16_t index[G][G];
	static uint8_t solid[G][G];
	float mid[14][3], sum[14][3];
	int count[14], x, y, i, k, n = 0, round;
	memset(out, 0, G * 16);
	memset(solid, 0, sizeof solid);
	if (!draw_model(type)) return;
	for (y = 0; y < G; y++) for (x = 0; x < G; x++) {
		float t[3] = { 0, 0, 0 };
		int c = 0, sx, sy;
		for (sy = 0; sy < S; sy++) for (sx = 0; sx < S; sx++) if (filled[y * S + sy][x * S + sx]) {
			c++;
			for (i = 0; i < 3; i++) t[i] += color[y * S + sy][x * S + sx][i];
		}
		if (c * 5 < S * S * 2) continue;
		solid[y][x] = 1;
		for (i = 0; i < 3; i++) {        /* more contrast: the average washes the colors out */
			float v = t[i] / c * 1.35f - 20;
			cell[n][i] = v < 0 ? 0 : v > 248 ? 248 : v;
		}
		index[y][x] = (uint16_t)n++;
	}
	if (!n) return;
	/* colors: the farthest from the ones already chosen, then a few rounds of averages */
	memcpy(mid[0], cell[0], sizeof mid[0]);
#define DIST(a, b) (((a)[0] - (b)[0]) * ((a)[0] - (b)[0]) + ((a)[1] - (b)[1]) * ((a)[1] - (b)[1]) + ((a)[2] - (b)[2]) * ((a)[2] - (b)[2]))
	for (k = 1; k < 14; k++) {
		float far = -1;
		int best = 0;
		for (i = 0; i < n; i++) {
			float d = 1e12f;
			for (x = 0; x < k; x++) d = fminf(d, DIST(cell[i], mid[x]));
			if (d > far) { far = d; best = i; }
		}
		memcpy(mid[k], cell[best], sizeof mid[k]);
	}
	for (round = 0; round < 9; round++) {
		memset(sum, 0, sizeof sum); memset(count, 0, sizeof count);
		for (y = 0; y < G; y++) for (x = 0; x < G; x++) if (solid[y][x]) {
			const float *c = cell[index[y][x]];
			int best = 0;
			for (k = 1; k < 14; k++) if (DIST(c, mid[k]) < DIST(c, mid[best])) best = k;
			count[best]++;
			for (i = 0; i < 3; i++) sum[best][i] += c[i];
			if (round == 8) out[y][x / 2] |= (uint8_t)((best + 2) << (x & 1 ? 4 : 0));
		}
		if (round < 8) for (k = 0; k < 14; k++) if (count[k]) for (i = 0; i < 3; i++) mid[k][i] = sum[k][i] / count[k];
	}
	pal[0] = 0; pal[1] = 0x8000 | 2 | 1 << 5 | 1 << 10;
	for (k = 0; k < 14; k++) pal[k + 2] = (uint16_t)(0x8000 | (int)mid[k][0] >> 3 | ((int)mid[k][1] >> 3) << 5 | ((int)mid[k][2] >> 3) << 10);
	for (y = 0; y < G; y++) for (x = 0; x < G; x++)
		if (!solid[y][x] && ((x && solid[y][x - 1]) || (x < G - 1 && solid[y][x + 1]) || (y && solid[y - 1][x]) || (y < G - 1 && solid[y + 1][x])))
			out[y][x / 2] |= (uint8_t)(1 << (x & 1 ? 4 : 0));
}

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
	for (k = 0; k < (int)sizeof NO_ICON; k++) make_icon(NO_ICON[k], made[k], palettes[DISC_PALETTES + k]);
}

const uint16_t *dw_icon_palette(int palette) { load(); return palettes[palette]; }

int dw_species_icon(int type, int frame, uint8_t out[32][16], int *palette)
{
	int k, y;
	load();
	memset(out, 0, 32 * 16);
	*palette = 0;
	for (k = 0; k < (int)sizeof NO_ICON; k++) if (NO_ICON[k] == type) { memcpy(out, made[k], sizeof made[k]); *palette = DISC_PALETTES + k; return 32; }
	if (type < 1 || type > LAST_DISC_ICON) return 16;
	*palette = type < 112 ? STD_DIGIMON_SPRITE_CLUT[type] : 0;
	for (y = 0; y < 16; y++)
		memcpy(out[y], &page[(type - 1) / 64][(type - 1) % 64 / 8 * 32 + (frame >> 1 & 1) * 16 + y][(type - 1) % 8 * 16 + (frame & 1) * 8], 8);
	return 16;
}

/* ---- bracket of the tournament (patch 0037) ---- */
/* Its page has no pictures for the icons made here: they go to the empty row below. */
void dwBracketIcons(void)
{
	RECT r;
	int k;
	load();
	for (k = 0; k < (int)sizeof NO_ICON; k++) {
		setRECT(&r, 960 + 8 * k, 224, 8, 32); LoadImage(&r, (u_long *)made[k]);
		setRECT(&r, 304, 480 + DISC_PALETTES + k, 16, 1); LoadImage(&r, (u_long *)palettes[DISC_PALETTES + k]);
		DrawSync(0);
	}
}
void dwBracketIcon(POLY_FT4 *p, int32_t type)
{
	int k;
	if (type == 64) p->tpage = GetTPage(0, 1, 0x380, 0);        /* the last of the first page, not the first of the second */
	for (k = 0; k < (int)sizeof NO_ICON; k++) if (NO_ICON[k] == type) {
		setUV4(p, 32 * k, 224, 32 * k + 32, 224, 32 * k, 255, 32 * k + 32, 255);
		p->clut = GetClut(304, 480 + DISC_PALETTES + k);
	}
}
