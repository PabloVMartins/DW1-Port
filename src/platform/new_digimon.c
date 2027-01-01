/* New species: Digimon that do not exist on the disc.
 *
 * Each one is a folder "<game folder>/New Digimon/<number>_<name>" (180..211) with
 *   digimon.txt    parameters (key = value, see below)
 *   *.MMD          model and animations, in the game's own format
 *   *.TIM          texture (0x4800 bytes, as one entry of ALLTIM.TIM)
 *   *.VHB          optional: its own voice in battle, as one entry of VBALL.VHB (notes 53, 54 and 55)
 *   *_daily.VHB    optional: its voice outside battles, as one entry of VLALL.VHB (notes 48 sleep, 49 happy,
 *                  50 startled, 51 refusing, 52 effort)
 *   icon.tim       optional: icon of the chart and the tournament (16x16, 4 bits per pixel)
 *   egg.tim        optional, with the key `egg`: its own egg, 128x80, 4 bits per pixel, 2 palettes. With the first one, the shell
 *                  seen from the front (0..47) and from the back (48..95), and the column 0 transparent; with the second, the icon of the choice (32x32 at 96, 0)
 *   *skeleton.bin  pairs {object, parent}, one per bone
 * The tables of the game have NUM_DIGIMON_NEW spare rows; dw_new_digimon_load fills them once,
 * before the game starts. The model files are served as sectors past the end of the disc.
 * Nothing from the game goes in the repository: the folders stay with the player.
 *
 * Keys of digimon.txt ("#" starts a comment; numbers in decimal or 0x..; "-" = none):
 *   name       name shown in the game (up to 19 characters)
 *   body       original species (1..65) that lends the animation layout: sounds, training
 *              animations, eating distance, camera. Required
 *   care       original species (1..62) that lends the raising data: hunger, sleep, stat
 *              gains, evolution and 2D icon. Required
 *   voice      original species (1..65) that lends the voice, in battle and outside; without it, `body`
 *              (the ones with the set 0 of VLALL.VHB, as Koromon, only in battle: the daily one must come in a file)
 *   radius, height, type, level (1..6), special (up to 3), weight
 *   moves      up to 16 techniques; the first uses animation 46, the second 47...
 *   finisher.bin   (a file) the scene of the finisher_effect 9 or 10, made by converter/lib/scene.js
 *   finisher, finisher_effect, finisher_power, finisher_reach   its own finisher (finishers.c); 200 in `moves` stands for it
 *   gains      hp, mp, offense, defense, speed, brains gained when evolving into it
 *   mouth      bone, x, y, z: origin of the techniques that `body` has no entry for
 *   bubble     bone, x, y, z: where its balloons and signs (hungry, poisoned...) appear, in the axes of the bone
 *   loose      first and last bone of its loose parts (tail, ears): when the animation changes, they go from one pose to the
 *              other little by little
 *   glide      animations of one that flies (2, 3, 4 to follow the player; 35, 36 in battle): the whole body goes little by little
 *              into them and out of them, as she comes down to stand
 *   training   animation, frame: attack of the offense training and when it hits; without them, the ones of `body`
 *   hit        move, bone, x, y, z: origin of one technique; one line for each. Bone 0 = the Digimon itself, that
 *              faces -z. Without it, the ones that touch hit 2.5 times the radius ahead
 *   drop       item, chance
 *   map        for a model with its own skeleton: which bone of `body` moves each bone, from bone 1 (-1 = none,
 *              -2 = its own standing animation). The animations that the model lacks are then made from
 *              the ones of `body` when it is loaded (care_anims.c)
 *   egg        for a Fresh one: it gets an egg of its own in the choice after a death (up to 4 new eggs). Shape and
 *              icon of one of the 4 eggs of the disc (0..3), then 5 colors 0xRRGGBB: shell, and the four of the
 *              pattern, from light to dark
 *   birth      hp, mp, offense, defense, speed, brains when it hatches
 *   from, to   species that evolve into it and that it evolves into (expanded evolutions)
 *   req        requirements: from, hp, mp, offense, defense, speed, brains, care mistakes, weight,
 *              discipline, happiness, battles, techniques, flags (16 = at most that many mistakes);
 *              hp and mp are written divided by 10 (150 = 1500)
 *   banner     letters of its name in the tournament, in the game's own codes
 *              (the US version keeps the table but draws no names there)
 * What is left out comes from `care`.
 *
 * Compiled with the decomp (see tools/build_game.sh). */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <dw/types.h>
#include <dw/ids.h>
#include <dw/params.h>
#include <dw/entity.h>
#include <dw/model.h>
#include <dw/partner.h>
#include <dw/evl.h>
#include <dw/efe.h>
#include <dw/move.h>
#include <libgpu.h>
#include "evolution_tree.h"
#include "new_digimon.h"

extern char *PTR_DIGIMON_FILE_NAMES[];
extern int16_t ORIGINAL_DIGIMON_TYPES[];
extern int8_t ITEM_TAKE_DISTANCE[];          /* by type - 1 */
extern uint8_t DIGIMON_VLALL_SOUND_ID[], DIGIMON_VBALL_SOUND_ID[];
extern int8_t TRN_TRAINING_ANIM_IDS[][2], TRN2_TRAINING_ANIM_IDS[][2];
extern uint8_t STD_INTRO_DIGIMON_NAMES[][14], VS__INTRO_DIGIMON_NAMES[][14], STD_BRACKET_PROJECTILE_ICONS[];

#define MMD_MAX 0x80000                      /* 512 KB (0x18800 on the PS1); up to TIM_SECTOR sectors */
#define TIM_SIZE 0x4800
#define SECTOR_BASE 400000                   /* past any CD (at most ~333000), below 99:59:74 */
#define SECTOR_STRIDE 384
#define TIM_SECTOR 256
#define SCENE_MAX 0x100000                   /* finisher.bin */
#define VHB_SECTOR 288
#define VHB_SIZE (7 * 2048)                  /* one entry of VBALL.VHB */
#define DAILY_SECTOR 304
#define DAILY_SIZE (15 * 2048)               /* one entry of VLALL.VHB */
#define FIRST_MOVE_ANIM 0x2E
#define MAX_LOOSE 16
#define EGG_TIM_SIZE (96 + 128 / 2 * 80)     /* palettes at 20 and 52, pixels at 96 */

typedef struct {
	int used, care, body, has_icon;
	uint16_t icon_colors[16];
	uint8_t icon[128];
	uint8_t *mmd, *tim, *vhb, *daily;
	uint32_t mmd_size;
	char daily_file[8];                      /* N180D */
	char file[8];                            /* name the game asks for: N180 */
	SkeletonBone bones[64];
	int has_mouth, has_map;
	int8_t map[64];
	uint8_t from[16], to[16];                /* end in 0 */
	EfeTechBoneOffset mouth;
	int has_bubble;
	SVECTOR bubble;                          /* pad = bone */
	int loose, loose_end;                    /* bones; 0 = none */
	uint8_t glide[128];                      /* by animation */
	struct { int move; EfeTechBoneOffset at; } hits[16];
	int n_hits;
	int has_egg, egg_shape;
	uint16_t egg_colors[5];
	uint8_t *egg_tim;                        /* NULL = an egg of the disc with other colors */
	int16_t birth[6];
} NewDigimon;
#define OWN_FINISHER 200                     /* in the list `moves` */
static NewDigimon *slots;                    /* outside .bss (16 MB limit of static data) */
static FILE *err_log;
static char err_path[1100];
static int n_loaded;

static void problem(const char *folder, const char *msg)
{
	fprintf(stderr, "[new digimon] %s: %s\n", folder, msg);
	if (!err_log) err_log = fopen(err_path, "w");
	if (err_log) fprintf(err_log, "%s: %s\n", folder, msg);
}

static uint8_t *read_all(const char *path, uint32_t max, uint32_t *size)
{
	FILE *f = fopen(path, "rb");
	uint8_t *b;
	long n;
	if (!f) return NULL;
	fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
	if (n <= 0 || (uint32_t)n > max || !(b = calloc(1, ((size_t)n + 2047) & ~(size_t)2047))) { fclose(f); return NULL; }
	if (fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
	fclose(f);
	*size = (uint32_t)n;
	return b;
}
static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static int ends(const char *s, const char *e)
{
	size_t a = strlen(s), b = strlen(e);
	return a >= b && !strcasecmp(s + a - b, e);
}
/* a sound bank: header (0xC20 bytes: one program) and samples, inside the file and its place in the sound memory */
static uint8_t *read_voice(const char *path, uint32_t max, uint32_t samples)
{
	uint32_t sz, vb;
	uint8_t *b = read_all(path, max, &sz), *out = NULL;
	if (!b) return NULL;
	vb = rd32(b + 4);
	if (sz > 0x1000 && rd32(b) == 12 && rd32(b + 12) == 0x56414270 && vb <= 12 + 0x1000 && vb < sz && sz - vb <= samples && (out = calloc(1, max)) != NULL)
		memcpy(out, b, sz);
	free(b);
	return out;
}
/* reads up to n numbers (decimal or 0x..); "-" = none = `none` */
static int numbers(const char *s, int *out, int n, int none)
{
	int k = 0;
	while (*s && k < n) {
		char *e;
		while (*s == ' ' || *s == ',' || *s == '\t') s++;
		if (!*s) break;
		if (*s == '-' && (s[1] < '0' || s[1] > '9')) { out[k++] = none; s++; continue; }
		out[k] = (int)strtol(s, &e, 0);
		if (e == s) break;
		k++; s = e;
	}
	return k;
}

/* a row of every table, copied from the base species: body = who lent the skeleton and the
 * animations; care = who lent the raising data */
static void copy_rows(int t, int body, int care)
{
	int vx = RAISE_DATA[body].viewX, vy = RAISE_DATA[body].viewY, vz = RAISE_DATA[body].viewZ;
	DIGIMON_DATA[t] = DIGIMON_DATA[care];
	RAISE_DATA[t] = RAISE_DATA[care];
	RAISE_DATA[t].viewX = vx; RAISE_DATA[t].viewY = vy; RAISE_DATA[t].viewZ = vz;
	EVOLUTION_REQS[t] = EVOLUTION_REQS[care];
	EVOLUTION_STATS_GAINS[t] = EVOLUTION_STATS_GAINS[care];
	EVOLUTION_STATS_GAINS[t].targetDigimon = (int16_t)t;
	EVOLUTION_PATHS[t - 1] = EVOLUTION_PATHS[care - 1];
	ITEM_TAKE_DISTANCE[t - 1] = ITEM_TAKE_DISTANCE[body - 1];
	DIGIMON_VLALL_SOUND_ID[t] = DIGIMON_VLALL_SOUND_ID[body];
	DIGIMON_VBALL_SOUND_ID[t] = DIGIMON_VBALL_SOUND_ID[body];
	ORIGINAL_DIGIMON_TYPES[t] = (int16_t)(ORIGINAL_DIGIMON_TYPES[body] < 0 ? body : ORIGINAL_DIGIMON_TYPES[body]);
	memcpy(TRN_TRAINING_ANIM_IDS[t], TRN_TRAINING_ANIM_IDS[body], 2);
	memcpy(TRN2_TRAINING_ANIM_IDS[t], TRN2_TRAINING_ANIM_IDS[body], 2);
	memcpy(STD_INTRO_DIGIMON_NAMES[t], STD_INTRO_DIGIMON_NAMES[care], 14);
	memcpy(VS__INTRO_DIGIMON_NAMES[t], VS__INTRO_DIGIMON_NAMES[care], 14);
	STD_BRACKET_PROJECTILE_ICONS[t] = STD_BRACKET_PROJECTILE_ICONS[care];   /* what its icon throws in the bracket */
	DIGIMON_SKELETONS[t] = DIGIMON_SKELETONS[body];
	PTR_DIGIMON_FILE_NAMES[t] = PTR_DIGIMON_FILE_NAMES[body];
}

static int anim_exists(const NewDigimon *d, int anim)
{
	uint32_t a = rd32(d->mmd + 4), n, off;
	n = rd32(d->mmd + a) / 4;
	if ((uint32_t)anim >= n || a + (uint32_t)anim * 4 + 4 > d->mmd_size) return 0;
	off = rd32(d->mmd + a + anim * 4);
	return off != 0 && a + off < d->mmd_size;
}

static void load_one(const char *root, const char *folder, int t)
{
	NewDigimon *d = &slots[t - NUM_DIGIMON_ORIG];
	DigimonPara *p = &DIGIMON_DATA[t];
	char path[1400], line[1024], msg[200], mmd[300] = "", tim[300] = "", skel[300] = "", vhb[300] = "", daily[300] = "";
	uint8_t *sk;
	uint32_t sz, tmd, nobj;
	struct dirent *e;
	DIR *dir;
	FILE *f;
	int i, bones, body = 0, care = 0, v[64], n;

	snprintf(path, sizeof path, "%s/%s", root, folder);
	if (!(dir = opendir(path))) return;
	while ((e = readdir(dir)) != NULL) {
		if (strlen(e->d_name) >= sizeof mmd) continue;
		if (ends(e->d_name, ".MMD")) strcpy(mmd, e->d_name);
		else if (ends(e->d_name, ".TIM") && strcasecmp(e->d_name, "icon.tim") && strcasecmp(e->d_name, "egg.tim")) strcpy(tim, e->d_name);
		else if (ends(e->d_name, "_daily.VHB")) strcpy(daily, e->d_name);
		else if (ends(e->d_name, ".VHB")) strcpy(vhb, e->d_name);
		else if (ends(e->d_name, "skeleton.bin")) strcpy(skel, e->d_name);
	}
	closedir(dir);
	if (d->used) { problem(folder, "number already used by another folder; skipped"); return; }
	if (!mmd[0] || !tim[0] || !skel[0]) { problem(folder, "missing the .MMD, the .TIM or the _skeleton.bin"); return; }

	/* first pass: only what the rows are copied from */
	snprintf(path, sizeof path, "%s/%s/digimon.txt", root, folder);
	if (!(f = fopen(path, "r"))) { problem(folder, "missing digimon.txt"); return; }
	while (fgets(line, sizeof line, f)) {
		if (sscanf(line, " body = %d", &n) == 1) body = n;
		if (sscanf(line, " care = %d", &n) == 1) care = n;
	}
	if (body < 1 || body >= NUM_PARTNER_DIGIMON || care < 1 || care >= NUM_EVOLVING_DIGIMON) {
		fclose(f); problem(folder, "digimon.txt: body (1 to 65) and care (1 to 62) are required"); return;
	}

	snprintf(path, sizeof path, "%s/%s/%s", root, folder, mmd);
	d->mmd = read_all(path, MMD_MAX, &d->mmd_size);
	snprintf(path, sizeof path, "%s/%s/%s", root, folder, tim);
	d->tim = read_all(path, TIM_SIZE, &sz);
	if (!d->mmd || !d->tim || sz != TIM_SIZE || rd32(d->tim) != 0x10) {
		snprintf(msg, sizeof msg, "the .MMD must have at most %d bytes and the .TIM exactly %d", MMD_MAX, TIM_SIZE);
		fclose(f); problem(folder, msg); goto bad;
	}
	snprintf(path, sizeof path, "%s/%s/%s", root, folder, skel);
	sk = read_all(path, 128, &sz);
	bones = sk ? (int)sz / 2 : 0;
	tmd = rd32(d->mmd);
	if (!sk || bones < 1 || (d->mmd_size & 3) || (tmd & 3) || tmd > d->mmd_size - 12 ||
	    (rd32(d->mmd + 4) & 3) || rd32(d->mmd + 4) > d->mmd_size - 4 || rd32(d->mmd + tmd) != 0x41) {
		free(sk); fclose(f); problem(folder, "invalid model or skeleton"); goto bad;
	}
	nobj = rd32(d->mmd + tmd + 8);
	for (i = 0; i < bones; i++) {
		d->bones[i].objIndex = (int8_t)sk[i * 2];
		d->bones[i].parentIndex = (int8_t)sk[i * 2 + 1];
		if ((sk[i * 2] != 255 && sk[i * 2] >= nobj) || (sk[i * 2 + 1] != 255 && sk[i * 2 + 1] >= i)) {
			free(sk); fclose(f); problem(folder, "the skeleton points to a part that does not exist"); goto bad;
		}
	}
	free(sk);

	if (vhb[0]) {
		snprintf(path, sizeof path, "%s/%s/%s", root, folder, vhb);
		if (!(d->vhb = read_voice(path, VHB_SIZE, 0x2800))) problem(folder, "the .VHB is not a battle voice (at most 14336 bytes, 10240 of samples)");
	}
	if (daily[0]) {
		snprintf(path, sizeof path, "%s/%s/%s", root, folder, daily);
		if (!(d->daily = read_voice(path, DAILY_SIZE, 0x7800))) problem(folder, "the _daily.VHB is not a daily voice (at most 30720 bytes)");
		snprintf(d->daily_file, sizeof d->daily_file, "N%dD", t);
	}
	snprintf(path, sizeof path, "%s/%s/finisher.bin", root, folder);
	if ((sk = read_all(path, SCENE_MAX, &sz)) != NULL && !dw_finisher_scene(t, sk, sz)) { problem(folder, "the finisher.bin is damaged"); free(sk); }
	snprintf(path, sizeof path, "%s/%s/egg.tim", root, folder);
	if ((d->egg_tim = read_all(path, EGG_TIM_SIZE, &sz)) != NULL && (sz != EGG_TIM_SIZE || d->egg_tim[4] != 8 || d->egg_tim[92] != 32 || d->egg_tim[94] != 80)) {
		problem(folder, "egg.tim must be 128x80 with 2 palettes of 16 colors");
		free(d->egg_tim); d->egg_tim = NULL;
	}
	snprintf(path, sizeof path, "%s/%s/icon.tim", root, folder);
	if ((sk = read_all(path, 0x1000, &sz)) != NULL) {
		if (sz >= 192 && rd32(sk) == 0x10 && rd32(sk + 4) == 8 && rd32(sk + 8) == 44 && rd32(sk + 60) == (4 | 16 << 16)) {
			memcpy(d->icon_colors, sk + 20, 32); memcpy(d->icon, sk + 64, 128);
			d->has_icon = 1;
		} else problem(folder, "icon.tim must be 16x16 with 16 colors");
		free(sk);
	}
	copy_rows(t, body, care);
	d->care = care; d->body = body;
	memcpy(d->birth, (int16_t[6]){ 90, 110, 10, 11, 9, 10 }, sizeof d->birth);   /* Botamon */
	memset(&EVOLUTION_REQS[t], 0xff, sizeof EVOLUTION_REQS[0]);
	EVOLUTION_REQS[t].flags = 0;
	memset(&EVOLUTION_PATHS[t - 1], 0xff, sizeof EVOLUTION_PATHS[0]);
	snprintf(d->file, sizeof d->file, "N%d", t);
	PTR_DIGIMON_FILE_NAMES[t] = d->file;
	DIGIMON_SKELETONS[t] = d->bones;
	p->boneCount = bones;

	/* second pass: what is its own */
	rewind(f);
	while (fgets(line, sizeof line, f)) {
		char *k = line, *val, *q;
		line[strcspn(line, "#\r\n")] = 0;
		if (!(val = strchr(line, '='))) continue;
		*val++ = 0;
		while (*k == ' ' || *k == '\t') k++;
		for (q = k + strlen(k); q > k && (q[-1] == ' ' || q[-1] == '\t'); ) *--q = 0;
		while (*val == ' ' || *val == '\t') val++;
		for (q = val + strlen(val); q > val && (q[-1] == ' ' || q[-1] == '\t'); ) *--q = 0;
		if (!strcmp(k, "name")) {
			memset(p->name, 0, sizeof p->name);
			strncpy(p->name, val, sizeof p->name - 1);
			continue;
		}
		n = numbers(val, v, 64, !strcmp(k, "req") ? -1 : 0xff);
		if (dw_finisher_key(t, k, val, v, n)) continue;
		if (n < 1) continue;
		if (!strcmp(k, "voice") && v[0] > 0 && v[0] < NUM_PARTNER_DIGIMON) {
			DIGIMON_VLALL_SOUND_ID[t] = DIGIMON_VLALL_SOUND_ID[v[0]];
			DIGIMON_VBALL_SOUND_ID[t] = DIGIMON_VBALL_SOUND_ID[v[0]];
		} else if (!strcmp(k, "radius")) p->radius = (int16_t)v[0];
		else if (!strcmp(k, "height")) p->height = (int16_t)(v[0] > 0 ? v[0] : 1);
		else if (!strcmp(k, "type")) p->type = (uint8_t)v[0];
		else if (!strcmp(k, "level")) p->level = (uint8_t)(v[0] < 1 ? 1 : v[0] > 6 ? 6 : v[0]);
		else if (!strcmp(k, "special")) for (i = 0; i < 3; i++) p->special[i] = (uint8_t)(i < n && v[i] < 7 ? v[i] : 0xff);
		else if (!strcmp(k, "drop")) { p->dropItem = (uint8_t)v[0]; if (n > 1) p->dropChance = (uint8_t)v[1]; }
		else if (!strcmp(k, "moves")) for (i = 0; i < 16; i++) p->moves[i] = (uint8_t)(i < n && (v[i] < 0x71 || v[i] == OWN_FINISHER) ? v[i] : 0xff);
		else if (!strcmp(k, "map") && n == bones - 1) {
			d->has_map = 1;
			for (i = 0; i < n; i++) d->map[i] = (int8_t)v[i];
		} else if (!strcmp(k, "from") || !strcmp(k, "to")) {
			uint8_t *l = k[0] == 'f' ? d->from : d->to;
			for (i = 0; i < n && i < 15; i++) l[i] = (uint8_t)v[i];
		} else if (!strcmp(k, "req") && n == 14) {
			EvoRequirements *q = &EVOLUTION_REQS[t];
			int16_t *r = (int16_t *)q;
			for (i = 0; i < 13; i++) r[i] = (int16_t)v[i];
			q->flags = (uint8_t)v[13];
		}
		else if (!strcmp(k, "egg") && n == 6 && v[0] >= 0 && v[0] < 4) {
			d->has_egg = 1; d->egg_shape = v[0];
			for (i = 0; i < 5; i++) d->egg_colors[i] = (uint16_t)((v[i + 1] >> 19 & 31) | (v[i + 1] >> 11 & 31) << 5 | (v[i + 1] >> 3 & 31) << 10);
		} else if (!strcmp(k, "birth") && n == 6) for (i = 0; i < 6; i++) d->birth[i] = (int16_t)v[i];
		else if (!strcmp(k, "weight")) RAISE_DATA[t].defaultWeight = (uint8_t)v[0];
		else if (!strcmp(k, "gains") && n == 6) {
			EvoStatsGains *g = &EVOLUTION_STATS_GAINS[t];
			g->hp = (int16_t)v[0]; g->mp = (int16_t)v[1]; g->offense = (int16_t)v[2];
			g->defense = (int16_t)v[3]; g->speed = (int16_t)v[4]; g->brains = (int16_t)v[5];
		} else if (!strcmp(k, "mouth") && n == 4 && v[0] >= 0 && v[0] < bones) {
			d->has_mouth = 1;
			d->mouth.type = (int16_t)t;
			memcpy(&d->mouth.offset, (int16_t[4]){ (int16_t)v[0], (int16_t)v[1], (int16_t)v[2], (int16_t)v[3] }, 8);
		} else if (!strcmp(k, "bubble") && n == 4 && v[0] >= 0 && v[0] < bones) {
			d->has_bubble = 1;
			d->bubble.pad = (int16_t)v[0]; d->bubble.vx = (int16_t)v[1]; d->bubble.vy = (int16_t)v[2]; d->bubble.vz = (int16_t)v[3];
		} else if (!strcmp(k, "loose") && n == 2 && v[0] > 0 && v[1] >= v[0] && v[1] < bones && v[1] - v[0] < MAX_LOOSE) {
			d->loose = v[0]; d->loose_end = v[1];
		} else if (!strcmp(k, "glide")) { for (i = 0; i < n; i++) if (v[i] >= 0 && v[i] < 128) d->glide[v[i]] = 1;
		} else if (!strcmp(k, "training") && n == 2 && v[0] < 0x71 && anim_exists(d, v[0])) {
			TRN_TRAINING_ANIM_IDS[t][0] = TRN2_TRAINING_ANIM_IDS[t][0] = (int8_t)v[0];
			TRN_TRAINING_ANIM_IDS[t][1] = TRN2_TRAINING_ANIM_IDS[t][1] = (int8_t)v[1];
		} else if (!strcmp(k, "hit") && n == 5 && d->n_hits < 16 && v[1] >= 0 && v[1] < bones) {
			d->hits[d->n_hits].move = v[0];
			d->hits[d->n_hits].at.type = (int16_t)t;
			memcpy(&d->hits[d->n_hits++].at.offset, (int16_t[4]){ (int16_t)v[1], (int16_t)v[2], (int16_t)v[3], (int16_t)v[4] }, 8);
		} else if (!strcmp(k, "banner")) {
			memset(STD_INTRO_DIGIMON_NAMES[t], 0, 14);
			for (i = 0; i < n && i < 13; i++) STD_INTRO_DIGIMON_NAMES[t][i] = (uint8_t)v[i];
			memcpy(VS__INTRO_DIGIMON_NAMES[t], STD_INTRO_DIGIMON_NAMES[t], 14);
		}
	}
	fclose(f);
	for (i = 0; i < 16; i++) if (p->moves[i] == OWN_FINISHER) p->moves[i] = (uint8_t)dw_own_finisher(t);
	for (i = 0; i < 16; i++) {
		if (p->moves[i] != 0xff && !anim_exists(d, FIRST_MOVE_ANIM + i)) {
			snprintf(msg, sizeof msg, "move %d removed: the model has no animation %d", i + 1, FIRST_MOVE_ANIM + i);
			problem(folder, msg);
			p->moves[i] = 0xff;
		}
	}
	d->used = 1;
	n_loaded++;
	fprintf(stderr, "[new digimon] %d %s: %d bones, %u bytes\n", t, p->name, bones, d->mmd_size);
	return;
bad:
	free(d->mmd); free(d->tim);
	d->mmd = d->tim = NULL;
}

int dw_new_digimon_load(const char *root)
{
	struct dirent *e;
	DIR *dir;
	int t;

	if (slots || !(slots = calloc(NUM_DIGIMON_NEW, sizeof *slots))) return 0;
	/* empty slots behave as Agumon, so a save whose species was removed still opens;
	 * with a blank name the test panel does not list them */
	for (t = NUM_DIGIMON_ORIG; t < NUM_DIGIMON; t++) {
		copy_rows(t, 3, 3);
		DIGIMON_DATA[t].name[0] = 0;
		slots[t - NUM_DIGIMON_ORIG].care = 3;
	}
	if (!(dir = opendir(root))) return 0;
	snprintf(err_path, sizeof err_path, "%s/problems.txt", root);
	remove(err_path);
	while ((e = readdir(dir)) != NULL) {
		char *end;
		long n = strtol(e->d_name, &end, 10);
		if (end == e->d_name || *end != '_') continue;
		if (n < NUM_DIGIMON_ORIG || n >= NUM_DIGIMON) {
			char m[80];
			snprintf(m, sizeof m, "the number must be from %d to %d", NUM_DIGIMON_ORIG, NUM_DIGIMON - 1);
			problem(e->d_name, m);
			continue;
		}
		load_one(root, e->d_name, (int)n);
	}
	closedir(dir);
	if (err_log) { fclose(err_log); err_log = NULL; }
	return n_loaded;
}

/* ---- for the port's own parts ---- */
static const NewDigimon *get(int t) { return slots && t >= NUM_DIGIMON_ORIG && t < NUM_DIGIMON && slots[t - NUM_DIGIMON_ORIG].used ? &slots[t - NUM_DIGIMON_ORIG] : NULL; }
const uint16_t *dw_new_species_icon(int t, const uint8_t **pixels)
{
	const NewDigimon *d = get(t);
	if (!d || !d->has_icon) return NULL;
	if (pixels) *pixels = d->icon;
	return d->icon_colors;
}
char *dwOwnVoice(int32_t t) { const NewDigimon *d = get(t); return d && d->vhb ? (char *)d->file : NULL; }
char *dwOwnDailyVoice(int32_t t) { const NewDigimon *d = get(t); return d && d->daily ? (char *)d->daily_file : NULL; }
int dw_new_species(int t) { return get(t) != NULL; }
int dw_new_species_body(int t, const int8_t **map)
{
	const NewDigimon *d = get(t);
	if (!d || !d->has_map) return 0;
	*map = d->map;
	return d->body;
}
uint8_t *dw_new_species_model(int t, uint32_t *size) { const NewDigimon *d = get(t); if (!d) return NULL; *size = d->mmd_size; return d->mmd; }
int dw_new_species_link(int from, int to)
{
	const NewDigimon *a = get(from), *b = get(to);
	return (a && strchr((const char *)a->to, to)) || (b && strchr((const char *)b->from, from));
}

/* ---- hooks called by the game ---- */
static uint8_t *big_buffer(uint8_t **b)
{
	if (!*b && !(*b = calloc(1, MMD_MAX))) { fprintf(stderr, "[new digimon] out of memory\n"); exit(1); }
	return *b;
}
uint8_t *dwPartnerModelBuffer(void) { static uint8_t *b; return big_buffer(&b); }
uint8_t *dwStageModelBuffer(void) { static uint8_t *b; return big_buffer(&b); }

/* where the balloons and the signs of poison, confusion... appear; the table of the disc follows the bones of each species */
SVECTOR *dwBubblePlace(int32_t type, SVECTOR *disc) { const NewDigimon *d = get(type); return d && d->has_bubble ? (SVECTOR *)&d->bubble : disc; }

/* ---- loose parts (patch 0051) ----
 * An animation begins with the pose of all the bones, and then only adds to it. The rotations of the loose bones begin with
 * what is missing to the pose they had, and lose it in about half a second: the time of the animation does not change. */
#define LOOSE_KEPT 0.82f                     /* of the difference, in each tick */
static struct { Entity *e; int type; int16_t was[MAX_LOOSE][3]; float off[MAX_LOOSE][3]; } loose[ENTITY_MAX];
static int loose_slot(Entity *e, const NewDigimon **d)
{
	int i;
	if (!(*d = get(e->type)) || !(*d)->loose) return -1;
	for (i = 0; i < ENTITY_MAX && ENTITY_TABLE[i] != e; i++) ;
	return i < ENTITY_MAX ? i : -1;
}
/* ---- the whole body, into and out of the animations of `glide` ----
 * Between the pose it had and the one of the new animation, for a few ticks. The fields of the bones hold the pose that is drawn;
 * `off` is how far it is from the one of the animation, which goes on adding its steps to them. */
#define GLIDE_TICKS 9
static struct { Entity *e; int type, anim, left; struct { float q[4]; int loc[3], drawn[3], off[6]; } b[64]; } glide[ENTITY_MAX];
static int glide_slot(Entity *e)
{
	int i;
	const NewDigimon *d = get(e->type);
	if (!d || !memchr(d->glide, 1, sizeof d->glide)) return -1;
	for (i = 0; i < ENTITY_MAX && ENTITY_TABLE[i] != e; i++) ;
	return i < ENTITY_MAX ? i : -1;
}
static int turn(int from, int to) { return (int)((uint32_t)(to - from) << 20) >> 20; }   /* the shortest way */
/* the game turns a bone by x * y * z */
static void quat(const int *r, float *q)
{
	float x = (float)r[0] * 0.000766990394f, y = (float)r[1] * 0.000766990394f, z = (float)r[2] * 0.000766990394f;
	float a = sinf(x), b = cosf(x), c = sinf(y), d = cosf(y), e = sinf(z), f = cosf(z);
	q[0] = b * d * f - a * c * e; q[1] = a * d * f + b * c * e; q[2] = b * c * f - a * d * e; q[3] = b * d * e + a * c * f;
}
/* angles of a turn, the ones closest to `near` */
static void angles_of(const float *q, const int *near, int *out)
{
	float w = q[0], x = q[1], y = q[2], z = q[3], s = 2 * (x * z + w * y), u = 651.898647f;
	int a[2][3], k, j, cost[2] = { 0, 0 };
	s = s > 1 ? 1 : s < -1 ? -1 : s;
	a[0][0] = (int)lroundf(u * atan2f(2 * (w * x - y * z), 1 - 2 * (x * x + y * y)));
	a[0][1] = (int)lroundf(u * asinf(s));
	a[0][2] = (int)lroundf(u * atan2f(2 * (w * z - x * y), 1 - 2 * (y * y + z * z)));
	a[1][0] = a[0][0] + 2048; a[1][1] = 2048 - a[0][1]; a[1][2] = a[0][2] + 2048;
	for (k = 0; k < 2; k++) for (j = 0; j < 3; j++) { a[k][j] = near[j] + turn(near[j], a[k][j]); cost[k] += abs(a[k][j] - near[j]); }
	memcpy(out, a[cost[1] < cost[0]], sizeof a[0]);
}
static void glide_draw(Entity *e, int i)
{
	int b, j, n = DIGIMON_DATA[e->type].boneCount;
	float t = 1 - (float)glide[i].left / GLIDE_TICKS, k = t * t * (3 - 2 * t);
	for (b = 1; b < n && b < 64; b++) {
		PositionData *p = &e->posData[b];
		int own[6] = { p->rotation.vx, p->rotation.vy, p->rotation.vz, (int)p->location.vx, (int)p->location.vy, (int)p->location.vz }, show[6];
		float q[4], *was = glide[i].b[b].q, dot = 0, len = 0;
		for (j = 0; j < 6; j++) show[j] = own[j] -= glide[i].b[b].off[j];
		if (glide[i].left > 0) {
			quat(own, q);
			for (j = 0; j < 4; j++) dot += q[j] * was[j];
			for (j = 0; j < 4; j++) { q[j] = (dot < 0 ? -was[j] : was[j]) * (1 - k) + q[j] * k; len += q[j] * q[j]; }
			len = sqrtf(len);
			for (j = 0; j < 4; j++) q[j] /= len;
			angles_of(q, glide[i].b[b].drawn, show);
			for (j = 0; j < 3; j++) show[j + 3] = (int)lroundf((float)glide[i].b[b].loc[j] * (1 - k) + (float)own[j + 3] * k);
		}
		for (j = 0; j < 6; j++) glide[i].b[b].off[j] = show[j] - own[j];
		memcpy(glide[i].b[b].drawn, show, sizeof glide[i].b[b].drawn);
		p->rotation.vx = (int16_t)show[0]; p->rotation.vy = (int16_t)show[1]; p->rotation.vz = (int16_t)show[2];
		p->location.vx = show[3]; p->location.vy = show[4]; p->location.vz = show[5];
		setupModelMatrix(p);
	}
}
static void glide_keep(Entity *e)
{
	int i = glide_slot(e), b, j, n = DIGIMON_DATA[e->type].boneCount;
	if (i < 0) return;
	for (b = 1; b < n && b < 64; b++) {
		const PositionData *p = &e->posData[b];
		int r[3] = { p->rotation.vx, p->rotation.vy, p->rotation.vz };
		quat(r, glide[i].b[b].q);
		for (j = 0; j < 3; j++) glide[i].b[b].drawn[j] = r[j];
		glide[i].b[b].loc[0] = (int)p->location.vx; glide[i].b[b].loc[1] = (int)p->location.vy; glide[i].b[b].loc[2] = (int)p->location.vz;
	}
}
/* The status page poses the partner and puts it back in every picture, and so begins two animations each time: there the bones go
 * straight to the pose. Changing little by little never came to an end, and the loose parts trembled. */
static int posing;        /* 1 = the pose of the page comes next, 2 = it is done */
static void glide_start(Entity *e)
{
	int i = glide_slot(e), b, to = e->anim.animId;
	const NewDigimon *d = get(e->type);
	if (i < 0) return;
	for (b = 0; b < 64; b++) memset(glide[i].b[b].off, 0, sizeof glide[i].b[b].off);
	glide[i].left = !posing && glide[i].e == e && glide[i].type == e->type && to != glide[i].anim && to < 128 && (d->glide[to] || d->glide[glide[i].anim & 127]) ? GLIDE_TICKS - 1 : 0;
	glide[i].e = e; glide[i].type = e->type; glide[i].anim = to;
	if (glide[i].left) glide_draw(e, i);
}
int dw_menu_shake;        /* how far a bone of that pose is from the picture before (4096 = a whole turn), for the scenarios */
void dwMenuPose(int32_t on) { posing = on; }
static void watch_menu_pose(Entity *e)
{
	static int16_t was[64][3];
	static Entity *last;
	static int type;
	int b, j, n = DIGIMON_DATA[e->type].boneCount, same = last == e && type == (int)e->type;
	dw_menu_shake = 0;
	for (b = 1; b < n && b < 64; b++) {
		const int16_t *r = &e->posData[b].rotation.vx;
		for (j = 0; j < 3; j++) {
			int d = abs(turn(was[b][j], r[j]));
			if (same && d > dw_menu_shake) dw_menu_shake = d;
			was[b][j] = r[j];
		}
	}
	last = e; type = (int)e->type;
}
static void glide_tick(Entity *e)
{
	int i = glide_slot(e);
	if (i < 0 || glide[i].e != e || glide[i].type != e->type || !glide[i].left) return;
	glide[i].left--;
	glide_draw(e, i);
}

void dwLooseBonesKeep(void *entity)
{
	const NewDigimon *d;
	Entity *e = entity;
	int i = loose_slot(e, &d), b;
	glide_keep(e);
	if (i >= 0) for (b = d->loose; b <= d->loose_end; b++) memcpy(loose[i].was[b - d->loose], &e->posData[b].rotation, 6);
}
void dwLooseBonesStart(void *entity)
{
	const NewDigimon *d;
	Entity *e = entity;
	int i = loose_slot(e, &d), b, j, same;
	glide_start(e);
	if (i < 0) return;
	same = !posing && loose[i].e == e && loose[i].type == e->type;   /* else what was there is not a pose of this model */
	loose[i].e = e; loose[i].type = e->type;
	for (b = d->loose; b <= d->loose_end; b++) {
		int16_t *r = &e->posData[b].rotation.vx;
		for (j = 0; j < 3; j++) {
			int off = same ? (int)((uint32_t)(loose[i].was[b - d->loose][j] - r[j]) << 20) >> 20 : 0;   /* the shortest way */
			loose[i].off[b - d->loose][j] = (float)off;
			r[j] = (int16_t)(r[j] + off);
		}
		setupModelMatrix(&e->posData[b]);
	}
}
void dwLooseBonesTick(void *entity)
{
	const NewDigimon *d;
	Entity *e = entity;
	int i = loose_slot(e, &d), b, j;
	if (posing == 1) { posing = 2; watch_menu_pose(e); }
	glide_tick(e);
	if (i < 0 || loose[i].e != e || loose[i].type != e->type) return;
	for (b = d->loose; b <= d->loose_end; b++) {
		int16_t *r = &e->posData[b].rotation.vx;
		for (j = 0; j < 3; j++) {
			float *off = &loose[i].off[b - d->loose][j], left = *off * LOOSE_KEPT;
			r[j] = (int16_t)(r[j] + (int)left - (int)*off);
			*off = left;
		}
		setupModelMatrix(&e->posData[b]);
	}
}

int32_t dwDigimonFigure(int32_t type)
{
	return type >= NUM_DIGIMON_ORIG && type < NUM_DIGIMON && slots ? slots[type - NUM_DIGIMON_ORIG].care : type;
}

/* Where an attack comes out (and, for the ones that touch, where it hits: far ahead, over the target).
 * The disc has a list of species for each attack; a new one brings its own (`hit`, `mouth`). */
int16_t *dwNewTechOrigin(int32_t type)
{
	extern EfeSlot *EFE_DATA_ITERATOR;
	static EfeTechBoneOffset touch;
	const NewDigimon *d = get(type);
	int move = EFE_DATA_ITERATOR->effectId - 0x100, k;
	if (!d) return NULL;
	for (k = 0; k < d->n_hits; k++) if (d->hits[k].move == move) return (int16_t *)&d->hits[k].at;
	if (move >= 0 && move < NUM_MOVES_ORIG && MOVE_DATA[move].range == 1) {
		int16_t ahead[4] = { 0, 0, (int16_t)(-DIGIMON_DATA[type].height / 2), (int16_t)(-DIGIMON_DATA[type].radius * 5 / 2) };
		touch.type = (int16_t)type;
		memcpy(&touch.offset, ahead, 8);
		return (int16_t *)&touch;
	}
	return d->has_mouth ? (int16_t *)&d->mouth : NULL;
}

/* ---- eggs (patch 0047) ----
 * TAMA.TIM keeps the palettes at x = 128: the 4 models in rows 488 to 491, their icons in 492 to 495 and the cursor in
 * 496; rows 497 to 503 are empty. A new egg is one of the 4 with other colors, or brings its texture (egg.tim).
 * The pixels are at 576, 256: the shells in the columns 0 to 95, the icons and the cursor up to 135 in the rows below them;
 * from 136 on, the rows 40 to 71 are empty, with room for the icons of 3 new eggs. */
#define EGG_X 128
#define MAX_NEW_EGGS 4
static const NewDigimon *new_egg(int slot, int *type)
{
	int t;
	if (!dw_expanded || slot < 4) return NULL;
	for (t = NUM_DIGIMON_ORIG, slot -= 4; t < NUM_DIGIMON; t++) {
		const NewDigimon *d = get(t);
		if (d && d->has_egg && slot-- == 0) { if (type) *type = t; return d; }
	}
	return NULL;
}
int32_t dwEggCount(void)
{
	int n = 4;
	while (n < 4 + MAX_NEW_EGGS && new_egg(n, NULL)) n++;
	return n;
}
int32_t dwEggShape(int32_t slot) { const NewDigimon *d = new_egg(slot, NULL); return d ? d->egg_shape : slot & 3; }
int32_t dwEggBaby(int32_t slot, int32_t disc) { int t = disc; new_egg(slot, &t); return t; }
const int16_t *dwBirthStats(int32_t type) { const NewDigimon *d = get(type); return d ? d->birth : NULL; }

static void egg_part(const NewDigimon *d, int from, int w, int h, int x, int y)   /* pixels; multiples of 4 */
{
	uint8_t part[96 / 2 * 80];
	RECT r;
	int i;
	for (i = 0; i < h; i++) memcpy(part + i * w / 2, d->egg_tim + 96 + i * 64 + from / 2, (size_t)w / 2);
	setRECT(&r, 576 + x / 4, 256 + y, w / 4, h);
	LoadImage(&r, (u_long *)part);
	DrawSync(0);
}
static void egg_palette(const NewDigimon *d, int which, int row)
{
	uint16_t c[16];
	RECT r;
	memcpy(c, d->egg_tim + 20 + which * 32, 32);
	setRECT(&r, EGG_X, row, 16, 1);
	LoadImage(&r, (u_long *)c);
	DrawSync(0);
}
/* place of its own icon among the free ones; -1 = the icon of the disc */
static int egg_icon(int slot)
{
	const NewDigimon *d = new_egg(slot, NULL);
	int i, n = 0;
	if (!d || !d->egg_tim) return -1;
	for (i = 4; i < slot; i++) n += new_egg(i, NULL)->egg_tim != NULL;
	return n < 3 ? n : -1;
}
void dwEggIconPlace(int32_t slot, uint8_t *u, uint8_t *v)
{
	int n = egg_icon(slot);
	*v = n < 0 ? 0 : 40;
	if (n >= 0) *u = (uint8_t)(136 + 32 * n);
}
/* The pieces of the disc take their colors from patches of a small texture: here each face takes the ones of the
 * drawing in front of it, seen from the camera of the scene (between -x and -z). The egg is 184 wide and 193 high, with its
 * base at 0. The faces inside the shell are on a transparent patch (from 80, 48 on), and stay so: the column 0 of egg.tim */
static void egg_faces(int shape)
{
	extern u_long DOO2_D_80071EE4[];
	int part, k, i;
	for (part = 0; part < 6; part++) {
		int32_t *o = (int32_t *)((uint8_t *)DOO2_D_80071EE4 + 12) + 7 * (shape * 6 + part);
		const SVECTOR *vert = (const SVECTOR *)o[0];
		uint8_t *p = (uint8_t *)o[4];
		for (k = 0; k < o[5]; k++, p += 4 + p[1] * 4) {
			int n = p[3] & 8 ? 4 : 3, z = 0, inside = 1;
			const uint16_t *id = (const uint16_t *)(p + 4 + 4 * n);   /* normal, vertex */
			for (i = 0; i < n; i++) { z += vert[id[2 * i + 1]].vx + vert[id[2 * i + 1]].vz; inside &= p[4 + 4 * i] >= 80 && p[5 + 4 * i] >= 48; }
			for (i = 0; i < n; i++) {
				const SVECTOR *q = &vert[id[2 * i + 1]];
				p[4 + 4 * i] = (uint8_t)(inside ? 0 : (z < 0 ? 24 : 72) + (q->vx - q->vz) * 23 / 130);
				p[5 + 4 * i] = (uint8_t)(79 + q->vy * 78 / 193);
			}
		}
	}
}

static void egg_colors(const NewDigimon *d, int from, int to, int icon)
{
	uint16_t c[16];
	RECT r;
	int i, k;
	setRECT(&r, EGG_X, from, 16, 1);
	StoreImage(&r, (u_long *)c);
	DrawSync(0);
	for (i = 0; i < 5; i++) c[1 + i] = d->egg_colors[i];
	/* the icons shade the shell with grays: the same shades of the new shell */
	for (i = 6; icon && i < 14; i++) {
		int gray = c[i] & 31, s = d->egg_colors[0];
		for (c[i] = 0, k = 0; k < 15; k += 5) c[i] |= (uint16_t)((s >> k & 31) * gray / 31 << k);
	}
	r.y = (short)to;
	LoadImage(&r, (u_long *)c);
	DrawSync(0);
}
void dwEggIconColors(void)
{
	const NewDigimon *d;
	int i;
	for (i = 4; i < dwEggCount(); i++) {
		if ((d = new_egg(i, NULL)) == NULL) continue;
		if (egg_icon(i) >= 0) { egg_palette(d, 1, 493 + i); egg_part(d, 96, 32, 32, 136 + 32 * egg_icon(i), 40); }
		else egg_colors(d, 492 + d->egg_shape, 493 + i, 1);
	}
}
/* the model names the palette of its shape: only the chosen egg is drawn, and the next death scene loads the texture again */
void dwEggModelColors(int32_t slot)
{
	const NewDigimon *d = new_egg(slot, NULL);
	if (d && d->egg_tim) {
		egg_palette(d, 0, 488 + d->egg_shape);
		egg_part(d, 0, 96, 80, 0, 0);
		egg_faces(d->egg_shape);
	} else if (d) egg_colors(d, 488 + d->egg_shape, 488 + d->egg_shape, 0);
}

/* `file` comes with ALLTIM.TIM, where each original species has 9 sectors */
int32_t dwDigimonTexture(int32_t type, char *file)
{
	if (type < NUM_DIGIMON_ORIG || !slots) return type * 9;
	if (!slots[type - NUM_DIGIMON_ORIG].used) return 3 * 9;
	sprintf(file, "%s.TIM", slots[type - NUM_DIGIMON_ORIG].file);
	return 0;
}

int32_t dwLookupNewFile(char *name, uint32_t *size)
{
	int t;
	if (!slots || name[0] != 'N' || name[1] < '0' || name[1] > '9') return 0;
	t = atoi(name + 1) - NUM_DIGIMON_ORIG;
	if (t < 0 || t >= NUM_DIGIMON_NEW || !slots[t].used) return 0;
	if (ends(name, ".MMD")) { *size = slots[t].mmd_size; return SECTOR_BASE + t * SECTOR_STRIDE; }
	if (ends(name, ".TIM")) { *size = TIM_SIZE; return SECTOR_BASE + t * SECTOR_STRIDE + TIM_SECTOR; }
	if (ends(name, "D.VHB")) {
		if (!slots[t].daily) return 0;
		*size = DAILY_SIZE;
		return SECTOR_BASE + t * SECTOR_STRIDE + DAILY_SECTOR;
	}
	if (ends(name, ".VHB") && slots[t].vhb) { *size = VHB_SIZE; return SECTOR_BASE + t * SECTOR_STRIDE + VHB_SECTOR; }
	return 0;
}

int dw_new_digimon_sector(uint32_t lba, uint8_t *out)
{
	uint32_t s, off, size;
	const uint8_t *src;
	NewDigimon *d;
	if (lba < SECTOR_BASE || lba >= SECTOR_BASE + NUM_DIGIMON_NEW * SECTOR_STRIDE || !slots) return 0;
	d = &slots[(lba - SECTOR_BASE) / SECTOR_STRIDE];
	s = (lba - SECTOR_BASE) % SECTOR_STRIDE;
	memset(out, 0, 2048);
	if (!d->used) return 1;
	src = s >= DAILY_SECTOR ? d->daily : s >= VHB_SECTOR ? d->vhb : s >= TIM_SECTOR ? d->tim : d->mmd;
	size = s >= DAILY_SECTOR ? DAILY_SIZE : s >= VHB_SECTOR ? VHB_SIZE : s >= TIM_SECTOR ? TIM_SIZE : d->mmd_size;
	off = (s >= DAILY_SECTOR ? s - DAILY_SECTOR : s >= VHB_SECTOR ? s - VHB_SECTOR : s >= TIM_SECTOR ? s - TIM_SECTOR : s) * 2048;
	if (src && off < size) memcpy(out, src + off, size - off < 2048 ? size - off : 2048);
	return 1;
}

uint32_t dw_new_digimon_find(const char *name, uint32_t *size) { return (uint32_t)dwLookupNewFile((char *)name, size); }

/* Evolution scene. The original loads the voice of the new species before the old one cries, so the old one
 * cried with the voice of the other. Here it is loaded when the cry is over, long before the new one appears
 * (frame 0x11C). A buffer of its own: the scene keeps its data in the general one. */
void loadVHBFile(int32_t vabId, char *name, uint8_t *buffer, int32_t offset, int32_t sectors);
void dwEvolutionVoice(int32_t type, int32_t frame, int32_t busy)
{
	static uint8_t battle[7 * 2048], daily[15 * 2048];
	static int32_t loaded;
	int32_t id = 15;
	if (frame < 0xA8) { loaded = 0; return; }        /* the cry starts at 0x6A */
	if (loaded || (busy && frame < 0x11B)) return;   /* not while the model is being read */
	loaded = 1;
	if (dwOwnVoice(type)) loadVHBFile(4, dwOwnVoice(type), battle, 0, 7);
	else loadVHBFile(4, "VBALL", battle, DIGIMON_VBALL_SOUND_ID[type] * 7, 7);
	if (dwOwnDailyVoice(type)) { loadVHBFile(3, dwOwnDailyVoice(type), daily, 0, 15); return; }
	if (type < NUM_PARTNER_DIGIMON || DIGIMON_VLALL_SOUND_ID[type]) id = DIGIMON_VLALL_SOUND_ID[type];
	loadVHBFile(3, "VLALL", daily, id * 15, 15);
}
