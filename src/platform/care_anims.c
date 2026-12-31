/* Animations that the opponents of the disc lack to be partners.
 *
 * An opponent has the battle animations (0, 1, 2, 4, 19, 33 to 44 and its moves from 46 on), but not the
 * ones of the daily life: eating, sleeping, happy, sad, the toilet, training... Nothing is stored
 * in the port: they are made when the model is loaded, from the partners on the player's disc.
 *   - Same skeleton (most of them are other colors of a partner): the partner's own animation.
 *   - Another skeleton: the movement of a partner is transferred. `map` says which bone of the
 *     partner moves each bone. What is transferred is the rotation in space since the standing
 *     pose, so the two models may have different proportions and bone axes. The feet
 *     (or whatever is lowest) keep their distance to the ground. The face changes when the partner's
 *     does, with the eyes and mouths that the opponent has for its battle animations (FACES).
 *
 * The game finds an animation through a table of offsets from the table itself, so the new table and
 * the new animations can be anywhere in memory.
 *
 * Compiled with the decomp (see tools/build_game.sh). */
#include <stddef.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dw/types.h>
#include <dw/ids.h>
#include <dw/params.h>
#include <dw/entity.h>
#include <libgte.h>
#include <libgpu.h>
#include <dw/model.h>
#include "evolution_tree.h"
#include "new_digimon.h"

extern char *PTR_DIGIMON_FILE_NAMES[];
uint8_t *dw_cd_read_file(const char *path, uint32_t *size);   /* psx_cd.c */
int dw_borrowed_finisher(int type, int *donor_place);         /* evolution_tree.c */

int32_t dwModelScale(int32_t type, int32_t entity_type);

int dw_care_anims_error;

#define MAX_BONES 40
#define MAX_FRAMES 160
#define N_ANIMS 64
#define FIRST_MOVE 0x2e
#define STAY (-1)      /* keeps its pose, moved only by its parent */
#define OWN (-2)       /* goes on with its own standing animation (wings) */

#define BONES(a, b) (((2u << ((b) - 1)) - 1) & ~((1u << ((a) - 1)) - 1))   /* a to b */

typedef struct {
	uint8_t type, from;
	int8_t to[MAX_BONES];
	uint8_t flat;       /* the base never leaves the ground (tank treads) and the body only leans */
	uint32_t air;       /* bones that may go through the ground (a cape, long claws): they do not hold the body up */
	uint32_t soft;      /* limbs much longer than the partner's: they turn half as much */
	uint32_t lowered;   /* arms that it holds up when it stands and the partner does not: they start from its tired pose (1) */
} BoneMap;

/* bone of the partner for each bone, from bone 1 */
static const BoneMap MAPS[] = {
	/* Myotismon, from Andromon: the cape goes with the chest */
	{ 66, 40, { 1, 2, 3, 2, 2, 2, 2, 2, 2, 5, 6, 7, 7, 9, 10, 11, 11, 12, 14, 15, 16, 18, 19, 20 }, 0, BONES(4, 9), 0 },
	/* Yanmamon, SandYanmamon, from Kabuterimon: its wings never stop */
	{ 67, 19, { 1, 2, 3, 4, 3, 3, OWN, OWN, OWN, OWN, 5, 6, 7, 8, 9, 10, 11, 12, 14, 15, 22, 23, 25, 26, 21, 21, 21, 21, 21 }, 0, 0, 0 },
	/* Flarerizamon, DarkRizamon, from Greymon */
	{ 69, 5, { 1, 2, 3, 3, 4, 5, 7, 8, 9, 11, 12, 13, 14, 15, 16, 19, 20, 21, 23, 24, 25 }, 0, 0, 0 },
	/* WaruMonzaemon, from Monzaemon */
	{ 70, 14, { 1, 2, 4, 2, 2, 6, 6, 6, 8, 11, 13 }, 0, 0, 0 },
	/* Tankmon, from Andromon: only the upper half */
	{ 76, 40, { 1, STAY, STAY, 2, 3, 3, 5, 6, 9, 10, STAY, STAY, STAY, STAY, STAY, STAY }, 1, 0, 0 },
	/* Goburimon, Sharmamon, SnowGoburimon, from Ogremon: the club is over the head */
	{ 80, 34, { 1, 2, 2, 3, 4, 2, 5, 6, 7, 2, 8, 9, 10, 11, 11, 12, 13, 14, 11, 15, 16, 17 }, 0, BONES(9, 9) | BONES(13, 13), 0, BONES(6, 13) },
	/* Guardromon, from Andromon */
	{ 92, 40, { 1, 2, 2, 2, 2, 5, 6, 7, 9, 10, 11, 12, 14, 15, 16, 18, 19, 20 }, 0, 0, 0 },
	/* Otamamon, from Betamon */
	{ 109, 4, { 1, 3, 9, 10, 12, 13, 14, 15, 16, 17, 19, 20, 22, 23 }, 0, 0, 0 },
	/* Gekomon, from Agumon */
	{ 110, 3, { 1, 2, 2, 3, 4, 2, 6, 7, 8, 10, 11, 12, 13, 15, 16, 17, 17, 19, 20, 21, 21 }, 0, 0, 0 },
	/* Tentomon, from Kabuterimon */
	{ 111, 19, { 1, 2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3, 3, 5, 7, 8, 10, 11, 13, 14, 16, 22, 24, 25, 27 }, 0, BONES(15, 22), BONES(15, 22) },
	/* Machinedramon, from Greymon: the cannons go with the chest */
	{ 115, 5, { 1, 2, 2, 3, 3, 4, 5, 2, 2, 2, 2, 2, 2, 7, 8, 9, 11, 12, 13, 13, 13, 14, 15, 16, 17, 19, 20, 21, 23, 24, 25 }, 0, BONES(14, 21), 0 },
};

/* Faces. An animation changes the eyes by copying one of their versions, kept in the texture, over the ones in use. Each
 * species keeps them in another place, and the opponents only use theirs in the animations of the disc: here is where they are. */
enum { OPEN, STERN, TIRED, CLOSED, HAPPY, N_EYES };
enum { SHUT, HALF, WIDE, N_MOUTHS };
typedef struct { uint8_t x, y; } Spot;              /* pixels of the 256x128 texture; x in multiples of 4 */
typedef struct {
	uint8_t type;
	uint8_t eye[4], eye2_x;             /* x, y, width, height of the eye in use; x of the other one, when they are apart */
	Spot eyes[N_EYES];
	uint8_t mouth[4];
	Spot mouths[N_MOUTHS];
	uint8_t no_blink;                   /* the closed eyes are a sign (SLEEP): only for sleeping or when tired */
	uint8_t treads;                     /* its treads turn when it walks */
	uint8_t drawn[4];                   /* eyelids drawn by the port (dwDrawEyelids): the rest of the eye, in another piece of the
	                                     * texture; its versions are 16 pixels below the ones of `eye` */
} Face;
#define NO_MOUTH { 0 }, { { 0 } }
#define ROCK(type) { type, { 0, 0, 32, 24 }, 0, { { 96, 0 }, { 96, 0 }, { 32, 0 }, { 64, 0 }, { 96, 0 } }, NO_MOUTH, 0, 0 }
#define RIZAMON(type) { type, { 204, 52, 24, 24 }, 0, { { 232, 72 }, { 232, 0 }, { 232, 24 }, { 232, 48 }, { 232, 72 } }, NO_MOUTH, 0, 0 }
#define BIG_EYES(type) { type, { 0, 0, 40, 40 }, 0, { { 160, 0 }, { 40, 0 }, { 80, 0 }, { 120, 0 }, { 160, 0 } }, NO_MOUTH, 0, 0 }
#define DRAWN { { 0, 96 }, { 0, 96 }, { 32, 96 }, { 64, 96 }, { 0, 96 } }       /* a part that no model uses */
static const Face FACES[] = {
	/* the partners that lend the movements: Agumon, Betamon, Greymon, Ogremon, Andromon (Kabuterimon and Monzaemon have one face) */
	{ 3, { 0, 32, 32, 24 }, 0, { { 128, 32 }, { 32, 32 }, { 64, 32 }, { 96, 32 }, { 128, 32 } }, NO_MOUTH, 0, 0 },
	BIG_EYES(4), BIG_EYES(5),
	{ 34, { 0, 104, 32, 14 }, 0, { { 128, 104 }, { 32, 104 }, { 64, 104 }, { 96, 104 }, { 128, 104 } }, NO_MOUTH, 0, 0 },
	{ 40, { 8, 8, 8, 16 }, 0, { { 56, 0 }, { 32, 0 }, { 40, 0 }, { 48, 0 }, { 56, 0 } }, { 72, 2, 32, 8 }, { { 112, 16 }, { 112, 0 }, { 112, 8 } }, 0, 0 },
	/* Gotsumon, Icemon, Meteormon */
	ROCK(68), ROCK(94), ROCK(113),
	/* Flarerizamon, DarkRizamon */
	RIZAMON(69), RIZAMON(101),
	/* Goburimon */
	{ 80, { 72, 80, 24, 24 }, 0, { { 168, 80 }, { 96, 80 }, { 120, 80 }, { 144, 80 }, { 168, 80 } }, NO_MOUTH, 0, 0 },
	/* Tankmon */
	{ 76, { 76, 80, 20, 20 }, 0, { { 156, 80 }, { 96, 80 }, { 116, 80 }, { 136, 80 }, { 156, 80 } }, NO_MOUTH, 0, 1 },
	/* Guardromon: lights on a display */
	{ 92, { 0, 0, 40, 8 }, 0, { { 160, 0 }, { 80, 0 }, { 120, 0 }, { 120, 0 }, { 40, 0 } }, NO_MOUTH, 1, 0 },
	/* Otamamon */
	{ 109, { 88, 48, 32, 24 }, 0, { { 224, 32 }, { 128, 32 }, { 160, 32 }, { 192, 32 }, { 224, 32 } }, { 0, 0, 64, 32 }, { { 192, 0 }, { 128, 0 }, { 64, 0 } }, 0, 0 },
	/* Gekomon: frowns even when it stands */
	{ 110, { 0, 0, 48, 24 }, 0, { { 48, 0 }, { 48, 0 }, { 96, 0 }, { 144, 0 }, { 192, 0 } }, NO_MOUTH, 0, 0 },
	/* Tentomon: only the mouth */
	{ 111, { 0 }, 0, { { 0 } }, { 0, 0, 48, 16 }, { { 96, 0 }, { 48, 0 }, { 48, 0 } }, 0, 0 },
	/* Myotismon */
	{ 66, { 8, 72, 24, 16 }, 40, { { 184, 112 }, { 112, 112 }, { 136, 112 }, { 160, 112 }, { 184, 112 } }, { 0, 96, 40, 24 }, { { 152, 88 }, { 112, 88 }, { 112, 88 } }, 0, 0 },
	/* Machinedramon: a light, on or off */
	{ 115, { 16, 8, 16, 8 }, 0, { { 48, 16 }, { 48, 16 }, { 48, 16 }, { 48, 0 }, { 48, 16 } }, NO_MOUTH, 0, 0 },
	/* ToyAgumon: the upper part of the eye is in the red brick, the lower one in the yellow */
	{ 84, { 132, 8, 24, 16 }, 0, DRAWN, NO_MOUTH, 0, 0, { 100, 0, 24, 12 } },
	/* WaruMonzaemon: the red slits, and their ends */
	{ 70, { 12, 16, 28, 12 }, 0, DRAWN, NO_MOUTH, 0, 0, { 64, 16, 8, 12 } },
};
static const Face *face_of(int type)
{
	int i;
	for (i = 0; i < (int)(sizeof FACES / sizeof FACES[0]); i++) if (FACES[i].type == type) return &FACES[i];
	return NULL;
}

/* Eyelids for the ones whose only eyes on the disc are open, with the colors around the eye. `tim`: the texture that was just
 * read, still to be sent to the video memory: a color per half byte from byte 544 on, 256 per line (patch 0072) */
static int px(const uint8_t *t, int x, int y) { return t[544 + y * 128 + x / 2] >> (x & 1) * 4 & 15; }
static void paint(uint8_t *t, int x, int y, int c)
{
	uint8_t *p = &t[544 + y * 128 + x / 2];
	*p = (uint8_t)((*p & ~(15 << (x & 1) * 4)) | c << (x & 1) * 4);
}
void dwDrawEyelids(int32_t type, uint8_t *t)
{
	const Face *a = face_of(type);
	int part, k, x, y;
	if (!a || !a->drawn[2]) return;
	for (part = 0; part < 2; part++) {
		const uint8_t *box = part ? a->drawn : a->eye;
		int left = box[0], top = box[1];
		for (k = 0; k < 3; k++) for (x = left; x < left + box[2]; x++) {      /* open, tired, closed */
			int bottom = -1;
			if (type == 84) for (y = top; y < top + box[3]; y++) if (px(t, x, y) != px(t, left - 1, y)) bottom = y;
			for (y = top; y < top + box[3]; y++) {
				int c = px(t, x, y);
				if (type == 84 && k && bottom >= 0) {
					int skin = px(t, left - 1, y);
					if (k == 2) c = part && y >= bottom - 1 && y <= bottom ? 11 : skin;                  /* only the lower edge of the eye */
					else if (!part && c != skin) c = y < 17 ? skin : y < 19 ? 11 : c;
				} else if (type == 70 && k && y > 16 && y < 25) {
					int end = part && x > 69;
					if (y < 20 || (k == 2 && (y > 20 || end))) c = px(t, x, y < 21 ? 16 : 25);            /* the fur above and below, with the seam */
					else if (y == 20 && !end && x > 13) c = 15;
				}
				paint(t, k * 32 + x - left, 96 + part * 16 + y - top, c);
			}
		}
	}
}

typedef float M3[3][3];
typedef struct { int16_t r[MAX_BONES][3], l[MAX_BONES][3]; } Pose;
typedef struct {
	uint8_t *file;
	uint32_t size;
	int type, bones, n_anims;
	const SkeletonBone *skel;
	uint8_t *table;
} Model;
typedef struct { int start, end, count; } Loop;
typedef struct { int frame; uint16_t sound; } Sound;
typedef struct { int frame; uint8_t from_y, from_x, h, w, to_y, to_x; } Swap;      /* as in the file: x and w divided by 4 */
#define MAX_SWAPS 400
typedef struct {
	int frames, n_loops, n_sounds, n_swaps;
	Loop loops[16];
	Sound sounds[16];
	Swap swaps[MAX_SWAPS];           /* in order of frame */
	Pose pose[MAX_FRAMES + 2];       /* by frame, from 1 */
} Take;

static uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static int rd16(const uint8_t *p) { int16_t v; memcpy(&v, p, 2); return v; }

static int problem(int type, int anim, const char *msg)
{
	fprintf(stderr, "[animations] %s, animation %d: %s\n", DIGIMON_DATA[type].name, anim, msg);
	dw_care_anims_error++;
	return 0;
}

static Model *model_of(int type)
{
	static Model *cache[NUM_DIGIMON];
	Model *m;
	char path[64];
	uint32_t first = 0, v;
	if (type <= 0 || type >= NUM_DIGIMON) return NULL;
	if (cache[type]) return cache[type]->file ? cache[type] : NULL;
	m = cache[type] = calloc(1, sizeof *m);
	if (!m) return NULL;
	snprintf(path, sizeof path, "CHDAT/MMD%d/%s.MMD", type / 30, PTR_DIGIMON_FILE_NAMES[type]);
	m->file = dw_new_species(type) ? dw_new_species_model(type, &m->size) : dw_cd_read_file(path, &m->size);
	if (!m->file) { fprintf(stderr, "[animations] %s is missing on the disc\n", path); dw_care_anims_error++; return NULL; }
	m->type = type;
	m->bones = DIGIMON_DATA[type].boneCount;
	m->skel = DIGIMON_SKELETONS[type];
	m->table = m->file + rd32(m->file + 4);
	do {
		v = rd32(m->table + 4 * m->n_anims++);
		if (v && (!first || v < first)) first = v;
	} while ((!first || 4u * m->n_anims < first) && m->n_anims < N_ANIMS);
	return m;
}
static uint8_t *anim_of(const Model *m, int k)
{
	uint32_t v = k < m->n_anims ? rd32(m->table + 4 * k) : 0;
	return v ? m->table + v : NULL;
}

/* plays an animation once and keeps the pose of every frame (same arithmetic as anim.c) */
static int record(const Model *m, int k, Take *t)
{
	const uint8_t *p = anim_of(m, k), *end = m->file + m->size, *loop_at = NULL;
	struct { int16_t d, sub, reload, count; int8_t sign; } mo[MAX_BONES][9];
	int b, i, f, scaled, loop_count = 0;
	Pose cur;
	memset(t, 0, offsetof(Take, pose));
	memset(mo, 0, sizeof mo);
	memset(&cur, 0, sizeof cur);
	if (!p) return 0;
	t->frames = rd16(p) & 0x7fff; scaled = rd16(p) & 0x8000; p += 2;
	if (t->frames < 1 || t->frames > MAX_FRAMES) return problem(m->type, k, "too long");
	for (b = 1; b < m->bones; b++) {
		if (scaled) p += 6;
		for (i = 0; i < 3; i++) { cur.r[b][i] = (int16_t)rd16(p + 2 * i); cur.l[b][i] = (int16_t)rd16(p + 6 + 2 * i); }
		p += 12;
	}
	for (f = 1; f <= t->frames; f++) {
		if (f > 1) for (b = 0; b < m->bones; b++) for (i = 3; i < 9; i++) {
			int v;
			if (!mo[b][i].d && !mo[b][i].sub) continue;
			v = mo[b][i].d;
			if (mo[b][i].sub && (mo[b][i].count -= mo[b][i].sub) <= 0) { mo[b][i].count += mo[b][i].reload; v += mo[b][i].sign; }
			if (i < 6) cur.r[b][i - 3] = (int16_t)(cur.r[b][i - 3] + v); else cur.l[b][i - 6] = (int16_t)(cur.l[b][i - 6] + v);
		}
		t->pose[f] = cur;
		for (;;) {
			int w;
			if (p + 2 > end) return problem(m->type, k, "cut off");
			w = (uint16_t)rd16(p);
			if ((w & 0xf000) == 0x1000) { loop_count = w & 0xff; p += 2; loop_at = p; continue; }
			if ((w & 0xfff) != f) break;
			p += 2;
			if ((w & 0xf000) == 0x0000) {
				while (rd16(p) < 0) {
					int in = rd16(p), div = rd16(p + 2);
					p += 4;
					b = in & 0x3f;
					if (!div || b >= m->bones) return problem(m->type, k, "not understood");
					for (i = 0; i < 9; i++) if (in & (0x4000 >> i)) {
						int v = rd16(p);
						p += 2;
						mo[b][i].d = (int16_t)(v / div); mo[b][i].sub = (int16_t)abs(v % div);
						if (mo[b][i].sub) { mo[b][i].sign = v < 0 ? -1 : 1; mo[b][i].reload = mo[b][i].count = (int16_t)div; }
					}
				}
			} else if ((w & 0xf000) == 0x2000) {
				if (loop_at && t->n_loops < 16) t->loops[t->n_loops++] = (Loop){ rd16(p), f, loop_count };
				p += 2;
			} else if ((w & 0xf000) == 0x3000) {
				if (t->n_swaps < MAX_SWAPS) t->swaps[t->n_swaps++] = (Swap){ f, p[0], p[1], p[2], p[3], p[4], p[5] };
				p += 6;
			}
			else if ((w & 0xf000) == 0x4000) {
				if (t->n_sounds < 16) t->sounds[t->n_sounds++] = (Sound){ f, (uint16_t)rd16(p) };
				p += 2;
			} else return problem(m->type, k, "not understood");
		}
	}
	return 1;
}

/* ---- rotations ---- */
static void mul(M3 a, M3 b, M3 o)
{
	int i, j;
	M3 t;
	for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) t[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j];
	memcpy(o, t, sizeof t);
}
static void mul_t(M3 a, M3 b, M3 o)      /* a * transpose(b) */
{
	int i, j;
	M3 t;
	for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) t[i][j] = a[i][0] * b[j][0] + a[i][1] * b[j][1] + a[i][2] * b[j][2];
	memcpy(o, t, sizeof t);
}
static void t_mul(M3 a, M3 b, M3 o)      /* transpose(a) * b */
{
	int i, j;
	M3 t;
	for (i = 0; i < 3; i++) for (j = 0; j < 3; j++) t[i][j] = a[0][i] * b[0][j] + a[1][i] * b[1][j] + a[2][i] * b[2][j];
	memcpy(o, t, sizeof t);
}
#define UNIT (3.14159265f / 2048.0f)
static void rot(const int16_t *r, M3 m)  /* as RotMatrix: X, then Y, then Z */
{
	float sx = sinf(r[0] * UNIT), cx = cosf(r[0] * UNIT), sy = sinf(r[1] * UNIT), cy = cosf(r[1] * UNIT);
	float sz = sinf(r[2] * UNIT), cz = cosf(r[2] * UNIT);
	m[0][0] = cz * cy;                m[0][1] = -sz * cy;               m[0][2] = sy;
	m[1][0] = sz * cx + cz * sy * sx; m[1][1] = cz * cx - sz * sy * sx; m[1][2] = -cy * sx;
	m[2][0] = sz * sx - cz * sy * cx; m[2][1] = cz * sx + sz * sy * cx; m[2][2] = cy * cx;
}
static int nearest(float a, int prev)       /* the turn of an angle closest to the previous value */
{
	int v = (int)lrintf(a / UNIT);
	return prev + ((((v - prev) + 2048) & 4095) - 2048);
}
static void angles(M3 m, const int16_t *prev, int16_t *o)
{
	float y = asinf(m[0][2] > 1 ? 1 : m[0][2] < -1 ? -1 : m[0][2]), a[2][3];
	int k, i, v[2][3], cost[2];
	if (fabsf(m[0][2]) > 0.9999f) {      /* X and Z turn about the same axis: Z stays */
		float z = prev[2] * UNIT, s = m[0][2] > 0 ? 1.0f : -1.0f;
		a[0][0] = atan2f(m[2][1], m[1][1]) - s * z; a[0][1] = y; a[0][2] = z;
		memcpy(a[1], a[0], sizeof a[0]);
	} else {
		a[0][0] = atan2f(-m[1][2], m[2][2]); a[0][1] = y; a[0][2] = atan2f(-m[0][1], m[0][0]);
		a[1][0] = a[0][0] + 3.14159265f; a[1][1] = 3.14159265f - y; a[1][2] = a[0][2] + 3.14159265f;
	}
	for (k = 0; k < 2; k++) for (cost[k] = 0, i = 0; i < 3; i++) { v[k][i] = nearest(a[k][i], prev[i]); cost[k] += abs(v[k][i] - prev[i]); }
	k = cost[1] < cost[0];
	for (i = 0; i < 3; i++) o[i] = (int16_t)v[k][i];
}

/* ---- the model in a pose ---- */
typedef struct { M3 g[MAX_BONES]; float p[MAX_BONES][3]; } World;
static int parent_of(const Model *m, int b) { int p = m->skel[b].parentIndex; return p < 0 ? 0 : p; }
static void place(const Model *m, const Pose *q, int b, World *w)
{
	int p = parent_of(m, b), i;
	M3 l;
	rot(q->r[b], l);
	mul(w->g[p], l, w->g[b]);
	for (i = 0; i < 3; i++)
		w->p[b][i] = w->p[p][i] + w->g[p][i][0] * q->l[b][0] + w->g[p][i][1] * q->l[b][1] + w->g[p][i][2] * q->l[b][2];
}
static void origin(World *w) { memset(w, 0, sizeof *w); w->g[0][0][0] = w->g[0][1][1] = w->g[0][2][2] = 1; }
static void whole(const Model *m, const Pose *q, World *w) { int b; origin(w); for (b = 1; b < m->bones; b++) place(m, q, b, w); }

/* height of the lowest vertex (Y grows downwards) */
static float lowest(const Model *m, const World *w, uint32_t air)
{
	const uint8_t *tmd = m->file + rd32(m->file), *obj = tmd + 12, *v;
	uint32_t n = rd32(tmd + 8), i, k;
	float max = -1e9f;
	int b;
	for (b = 1; b < m->bones; b++) {
		if (b <= 32 && (air >> (b - 1) & 1)) continue;
		if (m->skel[b].objIndex < 0 || (uint32_t)m->skel[b].objIndex >= n) continue;
		i = (uint32_t)m->skel[b].objIndex * 28;
		v = obj + rd32(obj + i);
		k = rd32(obj + i + 4);
		if (v + 8 * k > m->file + m->size) continue;
		for (; k; k--, v += 8) {
			float y = w->p[b][1] + w->g[b][1][0] * rd16(v) + w->g[b][1][1] * rd16(v + 2) + w->g[b][1][2] * rd16(v + 4);
			if (y > max) max = y;
		}
	}
	return max;
}

/* the same turn, but only `part` of its angle and at most `max` */
static void less(M3 m, float part, float max)
{
	float c = (m[0][0] + m[1][1] + m[2][2] - 1) / 2, a = acosf(c > 1 ? 1 : c < -1 ? -1 : c), s = 2 * sinf(a), n, v[3], t;
	if (a < 0.01f || s < 0.01f) return;
	v[0] = (m[2][1] - m[1][2]) / s; v[1] = (m[0][2] - m[2][0]) / s; v[2] = (m[1][0] - m[0][1]) / s;
	n = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
	v[0] /= n; v[1] /= n; v[2] /= n;
	a *= part;
	if (a > max) a = max;
	c = cosf(a); s = sinf(a); t = 1 - c;
	m[0][0] = t * v[0] * v[0] + c;        m[0][1] = t * v[0] * v[1] - s * v[2]; m[0][2] = t * v[0] * v[2] + s * v[1];
	m[1][0] = t * v[0] * v[1] + s * v[2]; m[1][1] = t * v[1] * v[1] + c;        m[1][2] = t * v[1] * v[2] - s * v[0];
	m[2][0] = t * v[0] * v[2] - s * v[1]; m[2][1] = t * v[1] * v[2] + s * v[0]; m[2][2] = t * v[2] * v[2] + c;
}

/* ---- transfer ---- */
/* it falls asleep and stays on the ground (9), and gets up from there (21) */
static int lying(int anim, int at_the_end) { return anim == (at_the_end ? 9 : 21); }
static void transfer(int k_anim, const Model *m, const Model *d, const BoneMap *bm, const Take *own, const Pose *ref, const Take *stand, const Take *in, Take *out)
{
	static World wd, wd0, wt, wt0;
	const int8_t *map = bm->to;
	const Pose *rest = ref, *rest_d = &stand->pose[1];
	float ratio, low_t, low_d;
	int first[MAX_BONES], b, f, i, k, own_len = own->frames > 1 ? own->frames - 1 : 1;
	whole(m, rest, &wt0); whole(d, rest_d, &wd0);
	low_t = lowest(m, &wt0, bm->air); low_d = lowest(d, &wd0, 0);
	ratio = (low_t - wt0.p[1][1]) / (low_d - wd0.p[1][1]);
	if (!(ratio > 0.2f && ratio < 4.0f)) ratio = 1;
	memset(first, 0, sizeof first);
	for (b = 1; b < m->bones; b++) if (map[b - 1] > 0 && !first[map[b - 1]]) first[map[b - 1]] = b;
	memcpy(out, in, offsetof(Take, pose));
	for (f = 1; f <= in->frames; f++) {
		const Pose *q = &in->pose[f], *prev = f > 1 ? &out->pose[f - 1] : rest;
		Pose *o = &out->pose[f];
		float shift;
		whole(d, q, &wd);
		origin(&wt);
		*o = *rest;
		for (i = 0; i < 3; i++) { o->r[0][i] = q->r[0][i]; o->l[0][i] = (int16_t)lrintf(q->l[0][i] * ratio); }
		for (b = 1; b < m->bones; b++) {
			int from = map[b - 1], p = parent_of(m, b);
			if (from == OWN) {
				const Pose *w = &own->pose[1 + (f - 1) % own_len];
				memcpy(o->r[b], w->r[b], 6); memcpy(o->l[b], w->l[b], 6);
			} else if (from > 0 && !(b == 1 && bm->flat)) {
				M3 turn, g;
				mul_t(wd.g[from], wd0.g[from], turn);
				if (b <= 32 && (bm->soft >> (b - 1) & 1)) less(turn, 0.5f, 3);
				else if (bm->flat && from <= 3) less(turn, 1, 0.6f);
				mul(turn, wt0.g[b], g);
				t_mul(wt.g[p], g, g);
				angles(g, prev->r[b], o->r[b]);
				if (first[from] == b) {
					int pd = parent_of(d, from);
					float v[3], s[3];
					for (i = 0; i < 3; i++) v[i] = (float)(q->l[from][i] - rest_d->l[from][i]) * ratio;
					if (v[0] || v[1] || v[2]) {
						for (i = 0; i < 3; i++) s[i] = wd.g[pd][i][0] * v[0] + wd.g[pd][i][1] * v[1] + wd.g[pd][i][2] * v[2];
						for (i = 0; i < 3; i++) o->l[b][i] = (int16_t)(rest->l[b][i] + lrintf(wt.g[p][0][i] * s[0] + wt.g[p][1][i] * s[1] + wt.g[p][2][i] * s[2]));
					}
				}
			}
			place(m, o, b, &wt);
		}
		if (!bm->flat) {
			shift = low_t + (lowest(d, &wd, 0) - low_d) * ratio - lowest(m, &wt, bm->air);
			o->l[1][1] = (int16_t)(o->l[1][1] + lrintf(shift));
		}
	}
	/* the arms come down from where they are when it stands, and go back; not inside a loop */
	if (bm->lowered) {
		enum { TIME = 5 };
		int from = out->frames, to = 1;
		for (k = 0; k < out->n_loops; k++) { if (out->loops[k].start < from) from = out->loops[k].start; if (out->loops[k].end > to) to = out->loops[k].end; }
		for (f = 1; f <= out->frames; f++) {
			float part = 1;
			if (f <= TIME && f < from && !lying(k_anim, 0)) part = (float)(f - 1) / TIME;
			else if (f > out->frames - TIME && f > to && !lying(k_anim, 1)) part = (float)(out->frames - f) / TIME;
			if (part < 1) for (b = 1; b < m->bones; b++) if (b <= 32 && (bm->lowered >> (b - 1) & 1)) for (i = 0; i < 3; i++) {
				int16_t *a = &out->pose[f].r[b][i], up = own->pose[1].r[b][i];
				*a = (int16_t)(up + lrintf(part * ((((*a - up) + 2048) & 4095) - 2048)));
			}
		}
	}
	/* an endless loop must end exactly where it starts, or the pose would drift away */
	for (k = 0; k < out->n_loops; k++) if (out->loops[k].end <= out->frames && out->loops[k].start >= 1) {
		const Pose *s = &out->pose[out->loops[k].start];
		Pose *e = &out->pose[out->loops[k].end], keep = *e;
		*e = *s;
		memcpy(e->r[0], keep.r[0], 6); memcpy(e->l[0], keep.l[0], 6);   /* bone 0 is the Digimon in the map */
	}
}

/* ---- the face ---- */
static void swap(Take *t, int f, const uint8_t *box, Spot from)
{
	int i;
	if (!box[2] || f < 1 || f > t->frames || t->n_swaps == MAX_SWAPS) return;
	for (i = t->n_swaps++; i > 0 && t->swaps[i - 1].frame > f; i--) t->swaps[i] = t->swaps[i - 1];
	t->swaps[i] = (Swap){ f, from.y, (uint8_t)(from.x / 4), box[3], (uint8_t)(box[2] / 4), box[1], (uint8_t)(box[0] / 4) };
}
static int version_of(const Swap *s, const uint8_t *box, const Spot *of, int n)
{
	int i;
	if (!box[2] || s->to_x * 4 != box[0] || s->to_y != box[1]) return -1;
	for (i = 0; i < n; i++) if (s->from_x * 4 == of[i].x && s->from_y == of[i].y) return i;
	return -1;
}
static void show_eyes(Take *t, int f, const Face *a, int v)
{
	uint8_t other[4];
	Spot low = a->eyes[v];
	swap(t, f, a->eye, a->eyes[v]);
	memcpy(other, a->eye, 4); other[0] = a->eye2_x;
	if (a->eye2_x) swap(t, f, other, a->eyes[v]);
	low.y += 16;
	swap(t, f, a->drawn, low);
}
/* for a body whose donor has one face */
static void plan_eyes(Take *t, int k, const Face *a)
{
	int n = t->frames;
	show_eyes(t, 1, a, k == 1 || k == 3 || k == 9 || (k >= 14 && k <= 19) || k == 34 ? TIRED : k == 21 || k == 44 ? CLOSED : OPEN);
	if (k == 9 || k == 43) show_eyes(t, n / 2, a, CLOSED);
	if (k == 21 || k == 44) { show_eyes(t, n / 3, a, TIRED); show_eyes(t, n * 2 / 3, a, OPEN); }
	if (k == 11) { show_eyes(t, n / 3, a, CLOSED); show_eyes(t, n * 2 / 3, a, OPEN); }
	if (k == 40 || k == 41) { show_eyes(t, 4, a, CLOSED); show_eyes(t, n * 3 / 4, a, OPEN); }
}
/* the donor's changes of eyes and mouth, with the versions of this body. A donor whose jaw is a bone does not change
 * the mouth: it opens before the bite and with the voice */
static void put_face(const Model *m, const Model *d, int k, const Take *in, Take *out)
{
	static const Spot TREADS[2][2] = { { { 180, 100 }, { 164, 44 } }, { { 200, 100 }, { 184, 44 } } };
	static const uint8_t LEFT[4] = { 160, 100, 20, 28 }, RIGHT[4] = { 144, 44, 20, 36 };
	const Face *a = face_of(m->type), *b = face_of(d->type);
	int i, j, v, weary = k == 3 || k == 9 || (k >= 14 && k <= 18) || k == 21, glad = k == 5 || k == 8 || k == 11;
	out->n_swaps = 0;
	if (!a) return;
	if (b) for (i = 0; i < in->n_swaps; i++) {
		const Swap *s = &in->swaps[i];
		if ((v = version_of(s, b->eye, b->eyes, N_EYES)) >= 0) {
			if (a->no_blink && !weary && (v == TIRED || v == CLOSED)) v = OPEN;
			if (glad && v == OPEN) v = HAPPY;
			show_eyes(out, s->frame, a, v);
		}
		if ((v = version_of(s, b->mouth, b->mouths, N_MOUTHS)) >= 0) swap(out, s->frame, a->mouth, a->mouths[v]);
	}
	if (a->drawn[2] && !b) plan_eyes(out, k, a);
	if (a->mouth[2] && !(b && b->mouth[2])) {
		swap(out, 1, a->mouth, a->mouths[SHUT]);
		for (i = 0; i < in->n_sounds; i++) {
			int f = in->sounds[i].frame, bank = in->sounds[i].sound >> 8;
			if (k == 8) {
				swap(out, f - 6 < 2 ? 2 : f - 6, a->mouth, a->mouths[HALF]);
				swap(out, f - 4 < 3 ? 3 : f - 4, a->mouth, a->mouths[WIDE]);
				for (j = 0; j < 4; j++) { swap(out, f + 6 * j, a->mouth, a->mouths[SHUT]); if (j < 3) swap(out, f + 6 * j + 3, a->mouth, a->mouths[HALF]); }
			} else if (bank == 3 || bank == 4) {
				swap(out, f, a->mouth, a->mouths[WIDE]); swap(out, f + 6, a->mouth, a->mouths[HALF]); swap(out, f + 9, a->mouth, a->mouths[SHUT]);
			}
		}
	}
	if (a->treads && (k == 3 || k == 27)) for (i = 1; i <= out->frames; i++) { swap(out, i, LEFT, TREADS[i & 1][0]); swap(out, i, RIGHT, TREADS[i & 1][1]); }
}

/* writes a take in the game's format: one key per frame */
static uint8_t *encode(const Model *m, const Take *t, int k)
{
	size_t cap = 64 + (size_t)m->bones * 12 + (size_t)t->frames * ((size_t)m->bones * 16 + 32) + (size_t)t->n_swaps * 8, n = 0;
	int16_t *o = malloc(cap);
	uint8_t moving[MAX_BONES];
	int b, f, i;
	if (!o) { problem(m->type, k, "out of memory"); return NULL; }
	memset(moving, 1, sizeof moving);
#define W(v) (o[n++] = (int16_t)(v))
	W(t->frames);
	for (b = 1; b < m->bones; b++) { for (i = 0; i < 3; i++) W(t->pose[1].r[b][i]); for (i = 0; i < 3; i++) W(t->pose[1].l[b][i]); }
	for (f = 1; f <= t->frames; f++) {
		for (i = 0; i < t->n_loops; i++) if (t->loops[i].end == f) { W(0x2000 | f); W(t->loops[i].start); memset(moving, 1, sizeof moving); }
		for (i = 0; i < t->n_loops; i++) if (t->loops[i].start == f) { W(0x1000 | t->loops[i].count); memset(moving, 1, sizeof moving); }
		for (i = 0; i < t->n_sounds; i++) if (t->sounds[i].frame == f) { W(0x4000 | f); W(t->sounds[i].sound); }
		W(f);
		for (b = 0; b < m->bones; b++) {
			int dr[3] = { 0, 0, 0 }, dl[3] = { 0, 0, 0 }, any = 0;
			if (f < t->frames) for (i = 0; i < 3; i++) {
				dr[i] = (int16_t)(t->pose[f + 1].r[b][i] - t->pose[f].r[b][i]);
				dr[i] = ((dr[i] + 2048) & 4095) - 2048;
				dl[i] = (int16_t)(t->pose[f + 1].l[b][i] - t->pose[f].l[b][i]);
				any |= dr[i] | dl[i];
			}
			if (!any && !moving[b]) continue;
			moving[b] = any != 0;
			W(0x8000 | 0x0fc0 | b); W(1);
			for (i = 0; i < 3; i++) W(dr[i]);
			for (i = 0; i < 3; i++) W(dl[i]);
		}
		/* after the keys: at the start of a frame the game takes any instruction with this bit for the start of a loop */
		for (i = 0; i < t->n_swaps; i++) if (t->swaps[i].frame == f) {
			const Swap *s = &t->swaps[i];
			W(0x3000 | f); W(s->from_x << 8 | s->from_y); W(s->w << 8 | s->h); W(s->to_x << 8 | s->to_y);
		}
	}
	W(0);
	return (uint8_t *)o;
}

/* ---- table of a model ---- */
static const BoneMap *map_of(const Model *m, const Model *d)
{
	static const BoneMap same = { 0, 0, { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31 }, 0, 0, 0 };
	static BoneMap own;
	const int8_t *map;
	int i, b;
	if (dw_new_species_body(m->type, &map)) { memset(&own, 0, sizeof own); memcpy(own.to, map, MAX_BONES); return &own; }
	for (i = 0; i < (int)(sizeof MAPS / sizeof MAPS[0]); i++)
		if (MAPS[i].from == d->type && DIGIMON_SKELETONS[MAPS[i].type] == m->skel) return &MAPS[i];
	/* the same tree of bones */
	if (m->bones != d->bones) return NULL;
	for (b = 1; b < m->bones; b++) if (m->skel[b].parentIndex != d->skel[b].parentIndex) return NULL;
	return &same;
}

/* same skeleton and the same standing pose: a partner in other colors */
static int same_body(const Model *m, const Model *d)
{
	const uint8_t *a = anim_of(m, 0), *b = anim_of(d, 0);
	return m->skel == d->skel && a && b && !memcmp(a, b, 2 + (size_t)(m->bones - 1) * 12);
}

typedef struct { uint8_t *made[N_ANIMS]; uint32_t table[2][N_ANIMS]; uint8_t done; } Extra;

/* An animation of another body comes with the steps of that body (the metal feet of Andromon): its own steps instead */
static int step_sound(const Model *m)
{
	static const uint8_t WALKS[] = { 2, 35, 4, 36 };
	static Take t;
	int k;
	for (k = 0; k < (int)sizeof WALKS; k++)
		if (anim_of(m, WALKS[k]) && record(m, WALKS[k], &t) && t.n_sounds && t.sounds[0].sound >> 8 == 1) return t.sounds[0].sound;
	return 0;
}
static void own_steps(const Model *m, const Model *d, Take *t)
{
	int i, own = step_sound(m), other = step_sound(d);
	if (own && other) for (i = 0; i < t->n_sounds; i++) if (t->sounds[i].sound == other) t->sounds[i].sound = (uint16_t)own;
}

/* The cries of the daily life come from a set shared by several partners (bank 3). Gekomon's would be the
 * ones of Agumon: when happy it uses its own cry, from its battle sounds (bank 4) */
enum { HAPPY_CRY = 0x332, OWN_CRY = 0x435 };
static void own_voice(int type, Take *t)
{
	int i;
	if (type != 110) return;
	for (i = 0; i < t->n_sounds; i++) if (t->sounds[i].sound == HAPPY_CRY) t->sounds[i].sound = OWN_CRY;
}

static Extra *extra_of(int type)
{
	static Extra *cache[NUM_DIGIMON];
	static Take own, stand, in, out;
	static Pose ref;
	Extra *x = cache[type];
	Model *m, *d;
	const BoneMap *map = NULL;
	int k, donor = dw_new_partner_donor(type), body, place_d = 0, place;
	if (!donor) return NULL;
	if (!x && !(x = cache[type] = calloc(1, sizeof *x))) return NULL;
	if (!(m = model_of(type)) || !(d = model_of(donor)) || m->bones > MAX_BONES) return x;
	place = dw_borrowed_finisher(type, &place_d);
	if (x->done && (place < 0 || x->made[FIRST_MOVE + place])) return x;
	body = same_body(m, d) && type != 84;      /* ToyAgumon: Agumon's eyes would be copied over its hands */
	if (!body) {
		map = map_of(m, d);
		if (!map || !record(m, 0, &own) || !record(d, 0, &stand)) { problem(type, 0, "no map of bones"); return x; }
		ref = own.pose[1];
		if (map->lowered && record(m, 1, &in))
			for (k = 1; k < m->bones; k++) if (k <= 32 && (map->lowered >> (k - 1) & 1)) memcpy(ref.r[k], in.pose[1].r[k], sizeof ref.r[k]);
	}
	for (k = 0; k < N_ANIMS; k++) {
		int from = k;
		if (k >= FIRST_MOVE) { if (k - FIRST_MOVE != place) continue; from = FIRST_MOVE + place_d; }
		if (anim_of(m, k) || x->made[k] || !anim_of(d, from)) continue;
		if (body) x->made[k] = anim_of(d, from);
		else if (record(d, from, &in)) { own_voice(type, &in); own_steps(m, d, &in); transfer(k, m, d, map, &own, &ref, &stand, &in, &out); put_face(m, d, k, &in, &out); x->made[k] = encode(m, &out, k); }
	}
	/* the animations of the disc never touch the eyes that the port draws: with the changes of the donor, which has the same ones */
	if (face_of(type) && face_of(type)->drawn[2]) for (k = 0; k < N_ANIMS; k++)
		if (anim_of(m, k) && !x->made[k] && record(m, k, &out)) {
			in.n_swaps = 0;
			if (anim_of(d, k)) record(d, k, &in);
			put_face(m, d, k, &in, &out);
			x->made[k] = encode(m, &out, k);
		}
	x->done = 1;
	return x;
}

/* tests: which version of the eyes (or of the mouth) the partner shows now; -1 = it has only one. Without `mouth`, the sum of
 * its whole texture goes to `sum` */
int dw_face_now(const Entity *e, int mouth, int *sum)
{
	static uint16_t vram[128 * 64];
	const Face *a = face_of(e->type);
	const uint8_t *box = a ? mouth ? a->mouth : a->eye : NULL;
	const Spot *of = a ? mouth ? a->mouths : a->eyes : NULL;
	RECT r = { (int16_t)e->anim.textureX, (int16_t)e->anim.textureY, 64, 128 };
	int i, y;
	StoreImage(&r, (u_long *)vram);
	if (sum) for (*sum = 0, i = 0; i < 128 * 64; i++) *sum = (*sum * 31 + vram[i]) & 0xffff;
	if (!a || !box[2]) return -1;
	for (i = 0; i < (mouth ? N_MOUTHS : N_EYES); i++) {
		for (y = 0; y < box[3] && !memcmp(vram + (box[1] + y) * 64 + box[0] / 4, vram + (of[i].y + y) * 64 + of[i].x / 4, box[2] / 2); y++) ;
		if (y == box[3]) return i;
	}
	return -1;
}

/* the table of animations of a model that was just loaded (patch 0036) */
long *dwAnimTable(int32_t type, int32_t entity_type, long *table)
{
	Extra *x;
	Model *m;
	uint32_t *t;
	int k;
	if (entity_type == 3) dw_partner_changed(type);
	if (!dw_expanded && entity_type != 3) return table;
	if (type < 0 || type >= NUM_DIGIMON || !(x = extra_of(type)) || !(m = model_of(type))) return table;
	t = x->table[entity_type == 3];
	for (k = 0; k < N_ANIMS; k++) {
		uint32_t v = k < m->n_anims ? (uint32_t)table[k] : 0;
		t[k] = x->made[k] ? (uint32_t)(uintptr_t)x->made[k] - (uint32_t)(uintptr_t)t
		                  : v ? (uint32_t)(uintptr_t)table + v - (uint32_t)(uintptr_t)t : 0;
	}
	return (long *)t;
}

/* Place of a partner in the status screen (game_menu.c, renderDigiviceEntity: camera at 1300, 0, -3280 that looks at the
 * origin, projection 512): the standing body fills the panel beside the bars as the original partners do */
int dw_portrait_place(int type, int16_t *px, int16_t *py, int16_t *pz)
{
	enum { LEFT = -120, RIGHT = -30, MIDDLE = -64, UP = -8, DOWN = 74 };
	static Take t;
	static World w;
	const Model *m = model_of(type);
	const float len = sqrtf(1300.0f * 1300.0f + 3280.0f * 3280.0f), fx = -1300 / len, fz = 3280 / len;
	const float scale = dwModelScale(type, 3) / 4096.0f;
	float cx = 0, cy = 0, cz = 2000;     /* place seen from the camera */
	int pass, b;
	if (!m || m->bones > MAX_BONES || !record(m, 0, &t)) return 0;
	whole(m, &t.pose[1], &w);
	for (pass = 0; pass < 12; pass++) {
		float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f, size;
		const uint8_t *tmd = m->file + rd32(m->file), *obj = tmd + 12, *v;
		for (b = 1; b < m->bones; b++) {
			uint32_t n, i = (uint32_t)m->skel[b].objIndex;
			if (m->skel[b].objIndex < 0 || i >= rd32(tmd + 8)) continue;
			v = obj + rd32(obj + i * 28);
			n = rd32(obj + i * 28 + 4);
			if (v + 8 * n > m->file + m->size) continue;
			for (; n; n--, v += 8) {
				float q[3], x, z;
				int k;
				for (k = 0; k < 3; k++) q[k] = scale * (w.p[b][k] + w.g[b][k][0] * rd16(v) + w.g[b][k][1] * rd16(v + 2) + w.g[b][k][2] * rd16(v + 4));
				z = cz + fx * q[0] + fz * q[2];
				if (z < 300) z = 300;
				x = 512 * (cx + fz * q[0] - fx * q[2]) / z;
				q[1] = 512 * (cy + q[1]) / z;
				x0 = fminf(x0, x); x1 = fmaxf(x1, x); y0 = fminf(y0, q[1]); y1 = fmaxf(y1, q[1]);
			}
		}
		if (x1 <= x0 || y1 <= y0) return 0;
		size = fmaxf((x1 - x0) / (RIGHT - LEFT), (y1 - y0) / (DOWN - UP));
		cz *= size;
		cx = cx * size + (fminf(MIDDLE, RIGHT - (x1 - x0) / size / 2) - (x0 + x1) / 2) * cz / 512;   /* narrow bodies go to the middle */
		cy = cy * size + (DOWN - y1) * cz / 512;
	}
	*px = (int16_t)(1300 + fz * cx + fx * cz);
	*py = (int16_t)cy;
	*pz = (int16_t)(-3280 - fx * cx + fz * cz);
	return 1;
}

int16_t *dwNewTechOrigin(int32_t type);       /* new_digimon.c */
int32_t getOriginalType(int32_t type);
int32_t dwTechSpecies(int32_t type) { const int8_t *map; return dw_new_species_body(type, &map) ? -2 : getOriginalType(type); }

/* Where an attack comes out of the body: each effect lists the species that use it. For a borrowed finisher it is the
 * place in the donor's body, on the bone that corresponds to it. `list`: { type, bone, x, y, z }, ends in type < 0 */
int16_t *dwTechOrigin(int16_t *list, int32_t type)
{
	static int16_t entry[5];
	int donor = dw_new_partner_donor(type), b;
	Model *m, *d;
	const BoneMap *map;
	int16_t *own = dwNewTechOrigin(type);
	if (own) return own;
	if (!donor) return NULL;
	while (list[0] >= 0 && list[0] != donor) list += 5;
	if (list[0] < 0 || !(m = model_of(type)) || !(d = model_of(donor))) return NULL;
	memcpy(entry, list, sizeof entry);
	if (!same_body(m, d) && entry[1] > 0 && (map = map_of(m, d)) != NULL) {
		for (b = 1; b < m->bones && map->to[b - 1] != entry[1]; b++) ;
		entry[1] = (int16_t)(b < m->bones ? b : 2);
	}
	return entry;
}
