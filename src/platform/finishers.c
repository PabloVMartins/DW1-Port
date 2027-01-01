/* Finishers of the port: every new species (180..211) has a move of its own (NUM_MOVES_ORIG + species - 180)
 * whose effect is drawn here instead of being read from the disc (ETCHI/EFEDAT.EFE).
 *
 * digimon.txt of the species:
 *     finisher = V-Headbutt          name
 *     finisher_effect = 1            one of EFFECTS below
 *     finisher_power = 180 1 1       power, range (1 touch, 2 short, 3 far), special (0..6)
 *     finisher_reach = 500           distance from which it starts: between the centers in range 1 (instead of when touching),
 *                                    between the bodies in the others (instead of 600)
 * and the number 200 in the list `moves` stands for this move.
 *
 * The clock is the frame of the attacker's animation until the hit, then the ticks since the hit. All the
 * shapes are made of triangles with light added over the picture, so no texture is needed; only effects 9 and 10, scenes
 * from another disc (finisher.bin), have their own. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <libgs.h>
#include <libgte.h>
#include <libgpu.h>
#include <libetc.h>
#include <dw/types.h>
#include <dw/ids.h>
#include <dw/entity.h>
#include <dw/params.h>
#include <dw/move.h>
#include "new_digimon.h"

extern Entity *ENTITY_TABLE[];
extern DigimonEntity *BATTLE_ATTACKING_DIGIMON, *BATTLE_TARGETED_DIGIMON;
extern GsOT *ACTIVE_ORDERING_TABLE;
extern int32_t MOD_RENDER_PASS, MOD_FPS_MODE;
extern char *DW_DISC_MOVE_NAMES[], *MOVE_NAMES[];
int32_t addAttackObject(int32_t victimId, int32_t active, SVECTOR *pos, int32_t effectId, int32_t subEffectIndex, int32_t casterId);
void addObject(int32_t id, int32_t instance, void *tick, void *render);
void removeObject(int32_t id, int32_t instance);
void calculateBoneMatrix(Entity *entity, int32_t boneId, MATRIX *out);
int32_t worldPosToScreenPos(SVECTOR *pos, DVECTOR *out);
void playSound(int32_t bank, uint32_t id);

#define OBJ_FINISHER 0x51F                   /* also in world_objects.c: it may use the widescreen margins */
#define SLOT 0x40                            /* effect slots 0..15 are the disc's */
#define AFTER 18                             /* ticks drawn after the hit */
#define WING_X 357.0f                        /* tip of the wing of AeroVeedramon, from its second bone */
#define WING_Y -77.0f
#define WING_Z 0.0f
#define PAW_X 6.0f                           /* middle of the left glove of Tailmon, from its bone */
#define PAW_Y 32.0f
#define PAW_Z 0.0f
#define BOW_X 0.0f                           /* middle of the small bow on the left arm of Angewomon, from its bone */
#define BOW_Y -20.0f
#define BOW_Z 0.0f

typedef struct { float x, y, z; } P3;
typedef struct { int r, g, b; } Col;
/* leap_frame: when it leaves the ground (melee) or when it leaves the mouth */
typedef struct { int hit_frame, bone, melee; int leap_frame, sound_start, sound_leap, sound_hit[2]; /* of the effects' sound bank, -1 none */ void (*draw)(float t, float after); } Effect;

static struct { char name[24]; uint8_t effect; int16_t reach; } own[NUM_DIGIMON_NEW];
static struct {
	Entity *src, *dst;
	int slot, anim, hit, after;              /* hit: 0 not yet, 1 done */
	const Effect *e;
	P3 target, dir;
} fx;

__attribute__((constructor)) static void names_init(void)
{
	int i;
	for (i = 0; i < NUM_MOVES_ORIG; i++) MOVE_NAMES[i] = DW_DISC_MOVE_NAMES[i];
	for (i = 0; i < NUM_DIGIMON_NEW; i++) MOVE_NAMES[NUM_MOVES_ORIG + i] = own[i].name;
}

/* ---- drawing ---- */
static P3 v3(float x, float y, float z) { P3 p = { x, y, z }; return p; }
static P3 add(P3 a, P3 b, float k) { return v3(a.x + b.x * k, a.y + b.y * k, a.z + b.z * k); }
static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static Col dim(Col c, float k) { k = clamp01(k); Col o = { (int)(c.r * k), (int)(c.g * k), (int)(c.b * k) }; return o; }

static int project(P3 p, DVECTOR *s)
{
	SVECTOR v;
	int z;
	v.vx = (short)p.x; v.vy = (short)p.y; v.vz = (short)p.z;
	z = worldPosToScreenPos(&v, s);
	return z >> 4;
}
/* light added over the picture; z = place in the drawing list. With `shade` it is taken away instead, just behind the light */
static int shade;
static void quad2(const DVECTOR *s, const Col *c, int z)
{
	POLY_G4 *p = (POLY_G4 *)GsGetWorkBase();
	DR_TPAGE *m;
	if (shade) z += 3;
	if (z < 2 || z > 4090) return;
	setPolyG4(p); setSemiTrans(p, 1);
	setXY4(p, s[0].vx, s[0].vy, s[1].vx, s[1].vy, s[2].vx, s[2].vy, s[3].vx, s[3].vy);
	setRGB0(p, c[0].r, c[0].g, c[0].b); setRGB1(p, c[1].r, c[1].g, c[1].b);
	setRGB2(p, c[2].r, c[2].g, c[2].b); setRGB3(p, c[3].r, c[3].g, c[3].b);
	addPrim(&ACTIVE_ORDERING_TABLE->org[z], p);
	m = (DR_TPAGE *)(p + 1);
	setDrawTPage(m, 1, 1, getTPage(0, shade ? 2 : 1, 0, 0));
	addPrim(&ACTIVE_ORDERING_TABLE->org[z], m);
	GsSetWorkBase((PACKET *)(m + 1));
}
static void quad3(P3 a, P3 b, P3 c, P3 d, Col ca, Col cb, Col cc, Col cd)
{
	DVECTOR s[4];
	Col k[4] = { ca, cb, cc, cd };
	int za = project(a, &s[0]), zb = project(b, &s[1]), zc = project(c, &s[2]), zd = project(d, &s[3]);
	if (za < 8 || zb < 8 || zc < 8 || zd < 8) return;   /* behind or against the camera */
	quad2(s, k, (za + zb + zc + zd) / 4 - 6);
}
/* pixels of one unit of the world at p */
static float unit_at(P3 p, DVECTOR *s, int *z)
{
	DVECTOR a;
	*z = project(p, s);
	project(add(p, v3(0, -200, 0), 1), &a);
	return hypotf((float)(a.vx - s->vx), (float)(a.vy - s->vy)) / 200.0f;
}
static const Col BLACK = { 0, 0, 0 }, GOLD = { 255, 190, 40 }, WHITE = { 255, 255, 230 }, BLUE = { 50, 120, 255 }, SKY = { 130, 210, 255 };

/* a line of light in the world, thicker at a; it dies out to the sides */
static void streak(P3 a, P3 b, float w, Col ca, Col cb)
{
	DVECTOR s0, s1, q[4];
	int z0, z1, side;
	float u = unit_at(a, &s0, &z0), dx, dy, l;
	Col k[4];
	z1 = project(b, &s1);
	if (z0 < 8 || z1 < 8) return;
	dx = (float)(s1.vx - s0.vx); dy = (float)(s1.vy - s0.vy); l = hypotf(dx, dy);
	if (l < 0.5f) return;
	w *= u; if (w < 1) w = 1;
	for (side = -1; side <= 1; side += 2) {
		q[0] = s0; q[1] = s1;
		q[2].vx = (short)(s0.vx - dy / l * w * side); q[2].vy = (short)(s0.vy + dx / l * w * side);
		q[3] = s1;
		k[0] = ca; k[1] = cb; k[2] = BLACK; k[3] = BLACK;
		quad2(q, k, (z0 + z1) / 2 - 6);
	}
}
/* round glow facing the camera */
static void glow(P3 p, float r, Col c)
{
	DVECTOR s, q[4];
	int z, i;
	float u = unit_at(p, &s, &z) * r;
	Col k[4] = { c, BLACK, BLACK, BLACK };
	if (z < 8) return;
	for (i = 0; i < 12; i += 2) {
		int j;
		q[0] = s;
		for (j = 0; j < 3; j++) {
			float a = (float)(i + j) * 6.2831853f / 12;
			int n = j == 0 ? 1 : j == 1 ? 3 : 2;     /* the quad is drawn as 0 1 2 and 1 2 3 */
			q[n].vx = (short)(s.vx + cosf(a) * u); q[n].vy = (short)(s.vy + sinf(a) * u);
		}
		quad2(q, k, z - 8);
	}
}
/* star with n points facing the camera */
static void star(P3 p, float r, float thin, int n, float turn, Col c)
{
	DVECTOR s, q[4];
	int z, i;
	float u = unit_at(p, &s, &z) * r;
	Col k[4] = { c, BLACK, BLACK, BLACK };
	if (z < 8) return;
	for (i = 0; i < n; i++) {
		float a = turn + (float)i * 6.2831853f / n, len = i & 1 ? u * 0.6f : u, h = 3.1415927f / n;
		q[0] = s;
		q[1].vx = (short)(s.vx + cosf(a - h) * u * thin); q[1].vy = (short)(s.vy + sinf(a - h) * u * thin);
		q[2].vx = (short)(s.vx + cosf(a + h) * u * thin); q[2].vy = (short)(s.vy + sinf(a + h) * u * thin);
		q[3].vx = (short)(s.vx + cosf(a) * len); q[3].vy = (short)(s.vy + sinf(a) * len);
		quad2(q, k, z - 10);
	}
}
/* ring in the plane of u and v, with light in the middle of the band */
static void ring(P3 p, P3 u, P3 v, float r, float w, Col c)
{
	int i, n = 20;
	for (i = 0; i < n; i++) {
		float a = (float)i * 6.2831853f / n, b = (float)(i + 1) * 6.2831853f / n;
		P3 d0 = add(v3(u.x * cosf(a), u.y * cosf(a), u.z * cosf(a)), v, sinf(a));
		P3 d1 = add(v3(u.x * cosf(b), u.y * cosf(b), u.z * cosf(b)), v, sinf(b));
		float in = r - w > 0 ? r - w : 0;
		quad3(add(p, d0, in), add(p, d1, in), add(p, d0, r), add(p, d1, r), BLACK, BLACK, c, c);
		quad3(add(p, d0, r), add(p, d1, r), add(p, d0, r + w * 0.35f), add(p, d1, r + w * 0.35f), c, c, BLACK, BLACK);
	}
}
/* letter V facing the camera, h = height in the world: a bright one inside a wider one */
static void letter_v(P3 p, float h, Col edge, Col core)
{
	/* one arm: outside top, inside top, the point, the inside corner */
	static const float V[2][4][2] = {
		{ { 0.66f, -0.58f }, { 0.24f, -0.58f }, { 0.0f, 0.62f }, { 0.0f, 0.04f } },
		{ { 0.55f, -0.50f }, { 0.33f, -0.50f }, { 0.0f, 0.46f }, { 0.0f, 0.17f } },
	};
	DVECTOR s, q[4];
	int z, j, pass, side;
	float u = unit_at(p, &s, &z) * h;
	if (z < 8) return;
	for (pass = 0; pass < 2; pass++) {
		Col c = pass ? core : edge;
		Col k[4] = { dim(c, 0.55f), dim(c, 0.35f), c, dim(c, 0.8f) };
		for (side = -1; side <= 1; side += 2) {
			for (j = 0; j < 4; j++) {
				q[j].vx = (short)(s.vx + V[pass][j][0] * u * side); q[j].vy = (short)(s.vy + V[pass][j][1] * u);
			}
			quad2(q, k, z - 12 - pass);
		}
	}
}
/* V lying down like the head of an arrow, with the point towards d; s = half of its length */
static void arrow_v(P3 p, P3 d, P3 side, float s, Col edge, Col core)
{
	/* one arm, along d and to the side: the point, the inside corner, the outside end, the inside end */
	static const float V[2][4][2] = {
		{ { 1.0f, 0.0f }, { 0.12f, 0.0f }, { -0.78f, 0.92f }, { -0.98f, 0.46f } },
		{ { 0.80f, 0.0f }, { 0.30f, 0.0f }, { -0.72f, 0.80f }, { -0.84f, 0.56f } },
	};
	int pass, k, j;
	for (pass = 0; pass < 2; pass++) for (k = -1; k <= 1; k += 2) {
		Col c = pass ? core : edge;
		P3 q[4];
		for (j = 0; j < 4; j++) q[j] = add(add(p, d, V[pass][j][0] * s), side, V[pass][j][1] * s * k);
		quad3(q[0], q[1], q[2], q[3], c, dim(c, 0.8f), dim(c, 0.6f), dim(c, 0.35f));
	}
}
/* the whole screen, margins of the widescreen included */
static void flash(Col c)
{
	int x0 = -160 - 60, y0 = -120;       /* the drawing is relative to the center, also in the maps that scroll */
	DVECTOR q[4] = { { (short)x0, (short)y0 }, { (short)(x0 + 440), (short)y0 }, { (short)x0, (short)(y0 + 240) }, { (short)(x0 + 440), (short)(y0 + 240) } };
	Col k[4] = { c, c, c, c };
	quad2(q, k, 12);
}
static float noise(int i, int k) { float v = sinf((float)i * 12.9898f + (float)k * 78.233f) * 43758.547f; return v - floorf(v); }

static P3 bone_pos(Entity *e, int bone)
{
	MATRIX m;
	calculateBoneMatrix(e, bone, &m);
	return v3((float)m.t[0], (float)m.t[1], (float)m.t[2]);
}

/* a point that turns with the bone */
static P3 bone_point(Entity *e, int bone, float x, float y, float z)
{
	MATRIX m;
	calculateBoneMatrix(e, bone, &m);
#define ROW(i) (float)m.t[i] + ((float)m.m[i][0] * x + (float)m.m[i][1] * y + (float)m.m[i][2] * z) / 4096.0f
	return v3(ROW(0), ROW(1), ROW(2));
#undef ROW
}

/* ---- 1: headbutt. Light gathers on the forehead, the body becomes a comet, a V of light at the hit ---- */
static void draw_headbutt(float t, float after)
{
	P3 d = fx.dir, side = v3(-d.z, 0, d.x), up = v3(0, -1, 0), head = add(bone_pos(fx.src, fx.e->bone), up, 45);
	int i, j;

	if (after < 0 && t < fx.e->leap_frame + 2) {              /* gathering */
		float k = clamp01(t / fx.e->leap_frame), out = clamp01((fx.e->leap_frame + 2 - t) / 3);
		for (i = 0; i < 20; i++) {
			float ph = t / 7.0f + noise(i, 1), f = ph - floorf(ph), r = 300 * (1 - f) + 15, a = noise(i, 2) * 6.2832f, b = noise(i, 3) * 2.4f - 0.7f;
			P3 dir = v3(cosf(a) * cosf(b), -sinf(b), sinf(a) * cosf(b));
			streak(add(head, dir, r), add(head, dir, r + 110 * (1 - f) + 25), 10, dim(i & 1 ? GOLD : SKY, (0.35f + 0.65f * f) * out), BLACK);
		}
		glow(head, 70 + 80 * k + 8 * sinf(t * 2.4f), dim(GOLD, (0.25f + 0.45f * k) * out));
		star(head, 90 + 170 * k, 0.13f, 8, t * 0.10f, dim(WHITE, k * out));
		ring(v3(fx.src->posData->location.vx, fx.src->posData->location.vy - 6, fx.src->posData->location.vz), d, side, 190 - 90 * k, 60, dim(BLUE, 0.6f * k * out));
	}
	if (t >= fx.e->leap_frame && after < 5) {                 /* comet */
		float k = clamp01((t - fx.e->leap_frame) / 4), out = after < 0 ? 1 : 1 - after / 5;
		int seg = 12, layer;
		for (layer = 0; layer < 2; layer++) {
			float R = layer ? 62 : 120, L = (layer ? 330 : 460) * k + 40;
			Col c = dim(layer ? GOLD : BLUE, (layer ? 0.55f : 0.6f) * k * out);
			P3 tip = add(head, d, layer ? 85 : 110);
			for (i = 0; i < seg; i++) {
				P3 r0[4], r1[4];
				for (j = 0; j < 4; j++) {
					static const float at[4] = { 0, 0.12f, 0.35f, 1 }, wide[4] = { 0, 0.72f, 1, 0.55f };
					float a0 = (float)i * 6.2832f / seg + t * 0.3f, a1 = (float)(i + 1) * 6.2832f / seg + t * 0.3f;
					P3 c0 = add(tip, d, -at[j] * L);
					r0[j] = add(add(c0, side, cosf(a0) * R * wide[j]), up, sinf(a0) * R * wide[j]);
					r1[j] = add(add(c0, side, cosf(a1) * R * wide[j]), up, sinf(a1) * R * wide[j]);
				}
				quad3(r0[0], r1[0], r0[1], r1[1], c, c, dim(c, 0.8f), dim(c, 0.8f));
				quad3(r0[1], r1[1], r0[2], r1[2], dim(c, 0.8f), dim(c, 0.8f), dim(c, 0.4f), dim(c, 0.4f));
				quad3(r0[2], r1[2], r0[3], r1[3], dim(c, 0.4f), dim(c, 0.4f), BLACK, BLACK);
			}
		}
		for (i = 0; i < 14; i++) {
			float a = noise(i, 4) * 6.2832f, r = 50 + 110 * noise(i, 5), ph = t / 4 + noise(i, 6), f = ph - floorf(ph);
			P3 p = add(add(add(head, side, cosf(a) * r), up, sinf(a) * r), d, 90 - 480 * f);
			streak(p, add(p, d, -130), 5, dim(i % 3 ? SKY : GOLD, (1 - f) * k * out), BLACK);
		}
		glow(add(head, d, 60), 90, dim(WHITE, 0.6f * k * out));
	}
	if (after >= 0) {                                         /* hit */
		P3 p = fx.target, ground = v3(p.x, (float)fx.dst->posData->location.vy - 6, p.z);
		float a = after, f;
		if (a < 3) flash(dim(WHITE, 0.3f * (1 - a / 3)));
		if (a < 7) { star(p, 200 + 50 * a, 0.13f, 12, 0.2f, dim(WHITE, 1 - a / 7)); glow(p, 150 + 30 * a, dim(GOLD, 0.9f * (1 - a / 7))); }
		f = 1 - (1 - clamp01(a / 12)) * (1 - clamp01(a / 12));
		if (a < 12) ring(ground, v3(1, 0, 0), v3(0, 0, 1), 60 + 480 * f, 130, dim(BLUE, 1 - a / 12));
		if (a < 9) ring(p, side, up, 40 + 260 * f, 70, dim(GOLD, 0.9f * (1 - a / 9)));
		for (i = 0; i < 22; i++) {
			float an = noise(i, 7) * 6.2832f, sp = 18 + 34 * noise(i, 8), rise = 10 + 34 * noise(i, 9), b = a - 1.6f;
			P3 q0 = add(add(p, v3(cosf(an), 0, sinf(an)), sp * a), up, rise * a - 2.2f * a * a);
			P3 q1 = b < 0 ? p : add(add(p, v3(cosf(an), 0, sinf(an)), sp * b), up, rise * b - 2.2f * b * b);
			if (a < 15) streak(q0, q1, 13, dim(i & 1 ? GOLD : WHITE, 1 - a / 15), BLACK);
		}
		if (a > 0.5f) {
			float g = clamp01(a / 3.5f), size = 70 + 250 * g * (1.25f - 0.25f * g) + 4 * a, o = 1 - clamp01((a - 9) / (AFTER - 9));
			letter_v(add(p, up, 70), size, dim(GOLD, o), dim(SKY, 0.85f * o));
		}
	}
}

/* ---- 2: a V of blue fire. Light gathers in the mouth, the V flies to the target and bursts ---- */
static void draw_v_blast(float t, float after)
{
	P3 d = fx.dir, side = v3(-d.z, 0, d.x), up = v3(0, -1, 0), mouth = bone_point(fx.src, fx.e->bone, 0, 5, -125);
	float fire = (float)fx.e->leap_frame, flight = (float)(fx.e->hit_frame - fx.e->leap_frame);
	int i;

	if (after < 0 && t >= 8 && t < fire + 2) {                /* gathering */
		float k = clamp01((t - 8) / (fire - 10)), out = clamp01((fire + 2 - t) / 3);
		for (i = 0; i < 24; i++) {
			float ph = t / 8.0f + noise(i, 1), f = ph - floorf(ph), r = 380 * (1 - f) + 20, a = noise(i, 2) * 6.2832f, b = noise(i, 3) * 2.6f - 1.0f;
			P3 dir = v3(cosf(a) * cosf(b), -sinf(b), sinf(a) * cosf(b));
			streak(add(mouth, dir, r), add(mouth, dir, r + 120 * (1 - f) + 25), 11, dim(i % 3 ? BLUE : SKY, (0.35f + 0.65f * f) * out), BLACK);
		}
		glow(mouth, 60 + 130 * k + 10 * sinf(t * 2.2f), dim(BLUE, (0.35f + 0.6f * k) * out));
		glow(mouth, 30 + 60 * k, dim(WHITE, (0.2f + 0.6f * k) * out));
		star(mouth, 80 + 200 * k, 0.11f, 6, t * 0.08f, dim(SKY, k * out));
		ring(v3(fx.src->posData->location.vx, fx.src->posData->location.vy - 6, fx.src->posData->location.vz), d, side, 300 - 140 * k, 80, dim(BLUE, 0.6f * k * out));
	}
	if (t >= fire && after < 0) {                             /* flight */
		P3 to = v3((float)fx.dst->posData->location.vx, (float)(fx.dst->posData->location.vy - DIGIMON_DATA[fx.dst->type].height / 2), (float)fx.dst->posData->location.vz);
		P3 way = v3(to.x - mouth.x, to.y - mouth.y, to.z - mouth.z);
		float k = clamp01((t - fire) / flight), len = sqrtf(way.x * way.x + way.y * way.y + way.z * way.z);
		P3 w = v3(way.x / (len + 1), way.y / (len + 1), way.z / (len + 1));
		if (t < fire + 2) flash(dim(SKY, 0.25f * (1 - (t - fire) / 2)));
		glow(mouth, 170 - 60 * k, dim(BLUE, 0.9f)); glow(mouth, 80, dim(WHITE, 0.8f));
		for (i = 6; i >= 0; i--) {                            /* the V and the ones that it leaves behind */
			float at = k - (float)i * 0.075f, f = 1 - (float)i / 7;
			if (at < 0) continue;
			{
				float s = 90 + 190 * at;
				P3 q = add(mouth, way, at);
				Col e = dim(BLUE, i ? 0.40f * f : 1), c = dim(i ? BLUE : WHITE, i ? 0.30f * f : 1);
				arrow_v(q, w, side, s, e, c);
				if (!i) arrow_v(add(q, up, 0.14f * s), w, side, s, dim(e, 0.6f), dim(c, 0.6f));   /* thickness */
			}
		}
		for (i = 0; i < 26; i++) {
			float a = noise(i, 4) * 6.2832f, r = 20 + 110 * noise(i, 5), at = len * k * noise(i, 6);
			P3 p = add(add(add(mouth, w, at), side, cosf(a) * r), up, sinf(a) * r);
			streak(p, add(p, w, -(90 + 160 * noise(i, 7))), 9, dim(i % 4 ? BLUE : SKY, 0.9f), BLACK);
		}
		glow(add(mouth, way, k), 150 + 90 * k, dim(BLUE, 0.8f));
	}
	if (after >= 0) {                                         /* hit */
		P3 p = fx.target, ground = v3(p.x, (float)fx.dst->posData->location.vy - 6, p.z);
		float a = after, f = 1 - (1 - clamp01(a / 13)) * (1 - clamp01(a / 13));
		if (a < 4) flash(dim(SKY, 0.4f * (1 - a / 4)));
		if (a < 8) { star(p, 260 + 60 * a, 0.12f, 10, 0.3f, dim(WHITE, 1 - a / 8)); glow(p, 220 + 40 * a, dim(BLUE, 1 - a / 8)); }
		if (a < 13) { ring(ground, v3(1, 0, 0), v3(0, 0, 1), 80 + 560 * f, 150, dim(BLUE, 1 - a / 13)); ring(ground, v3(1, 0, 0), v3(0, 0, 1), 40 + 330 * f, 90, dim(SKY, 0.8f * (1 - a / 13))); }
		for (i = 0; i < 30; i++) {                            /* flames that rise around the target */
			float an = noise(i, 8) * 6.2832f, r = 40 + 190 * noise(i, 9) * f, b = a - 4 * noise(i, 10), h = 60 + 260 * noise(i, 11), life = clamp01(1 - b / 13);
			P3 q = add(add(ground, v3(cosf(an), 0, sinf(an)), r), up, 26 * b);
			if (b > 0) streak(q, add(q, up, h * life), 26, dim(i % 3 ? BLUE : SKY, life), BLACK);
		}
		if (a > 0.3f) {
			float g = clamp01(a / 3), o = 1 - clamp01((a - 9) / (AFTER - 9));
			letter_v(add(p, up, 60), 200 + 220 * g + 5 * a, dim(BLUE, o), dim(WHITE, 0.9f * o));
		}
	}
}

/* ---- 3: blades of wind from the wings. In the air, light runs along the wings; each one throws a blade, the two join in
 * a wide V and cut the target, one stroke for each arm of the V ---- */
static void wing_edge(int right, P3 *root, P3 *mid, P3 *tip)
{
	*root = bone_point(fx.src, right ? 23 : 21, 0, 0, 0);
	*mid = bone_point(fx.src, right ? 24 : 22, 0, 0, 0);
	*tip = bone_point(fx.src, right ? 24 : 22, right ? WING_X : -WING_X, WING_Y, WING_Z);
}
/* curved blade in the plane of w and side: thick in the middle, sharp at the ends, swept back */
static void blade(P3 p, P3 w, P3 side, float half, float thick, float sweep, Col edge, Col core)
{
	int i, n = 14;
	for (i = 0; i < n; i++) {
		float a = (float)i / n * 2 - 1, b = (float)(i + 1) / n * 2 - 1, ta = thick * (1 - a * a), tb = thick * (1 - b * b);
		P3 pa = add(add(p, side, a * half), w, -sweep * fabsf(a)), pb = add(add(p, side, b * half), w, -sweep * fabsf(b));
		quad3(pa, pb, add(pa, w, -ta * 1.9f), add(pb, w, -tb * 1.9f), edge, edge, BLACK, BLACK);
		quad3(add(pa, w, ta * 0.35f), add(pb, w, tb * 0.35f), add(pa, w, -ta * 0.5f), add(pb, w, -tb * 0.5f), core, core, dim(edge, 0.6f), dim(edge, 0.6f));
	}
}
static void draw_wing_blade(float t, float after)
{
	static const Col AIR = { 60, 220, 190 }, PALE = { 210, 255, 245 };
	P3 d = fx.dir, side = v3(-d.z, 0, d.x), up = v3(0, -1, 0), chest = bone_pos(fx.src, fx.e->bone);
	P3 feet = v3(fx.src->posData->location.vx, fx.src->posData->location.vy - 6, fx.src->posData->location.vz);
	float fire = (float)fx.e->leap_frame, flight = (float)(fx.e->hit_frame - fx.e->leap_frame);
	int i, k;

	if (after < 0 && t >= 5 && t < 20) {                      /* the wind of the take-off, on the ground */
		float f = (t - 5) / 15;
		ring(feet, d, side, 90 + 420 * f, 120, dim(AIR, 0.7f * (1 - f)));
		ring(feet, d, side, 40 + 260 * f, 70, dim(PALE, 0.5f * (1 - f)));
	}
	if (after < 0 && t >= 12 && t < fire + 3) {               /* light on the wings */
		float g = clamp01((t - 12) / (fire - 14)), out = clamp01((fire + 3 - t) / 3);
		for (k = 0; k < 2; k++) {
			P3 r, m, e;
			float w = 14 + 34 * g + 5 * sinf(t * 2.1f + (float)k);
			wing_edge(k, &r, &m, &e);
			streak(m, r, w, dim(AIR, g * out), dim(AIR, 0.3f * g * out)); streak(m, e, w, dim(AIR, g * out), dim(PALE, g * out));
			streak(m, e, w * 0.4f, dim(PALE, g * out), dim(PALE, g * out));
			glow(e, 30 + 90 * g, dim(AIR, 0.8f * g * out)); star(e, 60 + 150 * g, 0.12f, 6, t * 0.12f, dim(PALE, g * out));
			for (i = 0; i < 9; i++) {                         /* air drawn to the wing */
				float ph = t / 7 + noise(i, 1 + k), f = ph - floorf(ph), a = noise(i, 3 + k) * 6.2832f, b = noise(i, 5 + k) * 2.6f - 1.3f, l = 260 * (1 - f) + 12;
				P3 q = add(m, v3(e.x - m.x, e.y - m.y, e.z - m.z), noise(i, 7)), v = v3(cosf(a) * cosf(b), -sinf(b), sinf(a) * cosf(b));
				streak(add(q, v, l), add(q, v, l + 100 * (1 - f) + 20), 8, dim(i & 1 ? AIR : PALE, (0.3f + 0.7f * f) * out), BLACK);
			}
		}
		for (i = 0; i < 3; i++) {                             /* whirl under the body */
			float ph = t / 9 + (float)i / 3, f = ph - floorf(ph);
			ring(add(feet, up, 20 + 210 * f), d, side, 210 - 80 * f, 40, dim(AIR, 0.45f * g * out * (1 - f)));
		}
	}
	if (t >= fire && after < 0) {                             /* flight */
		P3 to = v3((float)fx.dst->posData->location.vx, (float)(fx.dst->posData->location.vy - DIGIMON_DATA[fx.dst->type].height / 2), (float)fx.dst->posData->location.vz);
		P3 way = v3(to.x - chest.x, to.y - chest.y, to.z - chest.z);
		float q = clamp01((t - fire) / flight), len = sqrtf(way.x * way.x + way.y * way.y + way.z * way.z);
		P3 w = v3(way.x / (len + 1), way.y / (len + 1), way.z / (len + 1));
		if (t < fire + 2) flash(dim(PALE, 0.25f * (1 - (t - fire) / 2)));
		for (i = 5; i >= 0; i--) {                            /* the blades and the ones that they leave behind */
			float at = q - (float)i * 0.08f, f = 1 - (float)i / 6, apart = 1 - clamp01(at * 2.2f);
			if (at < 0) continue;
			if (apart > 0) for (k = -1; k <= 1; k += 2)      /* one from each wing until they join */
				blade(add(add(chest, way, at), side, 230 * apart * k), w, side, 190 + 120 * at, 60, 90, dim(AIR, i ? 0.4f * f : 1), dim(PALE, i ? 0.25f * f : 1));
			else blade(add(chest, way, at), w, side, 330 + 190 * at, 110, 330, dim(AIR, i ? 0.4f * f : 1), dim(PALE, i ? 0.25f * f : 1));
		}
		for (i = 0; i < 26; i++) {
			float r = 460 * (noise(i, 5) - 0.5f), h = 150 * (noise(i, 4) - 0.5f), at = len * q * (0.3f + 0.7f * noise(i, 6));
			P3 p = add(add(add(chest, w, at), side, r), up, h);
			streak(p, add(p, w, -(110 + 190 * noise(i, 7))), 7, dim(i % 3 ? AIR : PALE, 0.8f), BLACK);
		}
	}
	if (after >= 0) {                                         /* hit */
		P3 p = fx.target, ground = v3(p.x, (float)fx.dst->posData->location.vy - 6, p.z), low = add(p, up, -150);
		float a = after, f = 1 - (1 - clamp01(a / 13)) * (1 - clamp01(a / 13));
		if (a < 3) flash(dim(PALE, 0.4f * (1 - a / 3)));
		for (k = 0; k < 2; k++) {                             /* the two strokes of the V: one goes down, the other up */
			float b = a - 2.5f * (float)k, on = clamp01(b / 2.5f), o = 1 - clamp01((b - 7) / 7);
			P3 top = add(add(p, side, k ? 330.0f : -330.0f), up, 330), from = k ? low : top, end = k ? top : low, m;
			if (b <= 0) continue;
			end = add(from, v3(end.x - from.x, end.y - from.y, end.z - from.z), on);
			m = v3((from.x + end.x) / 2, (from.y + end.y) / 2, (from.z + end.z) / 2);
			streak(m, from, 70, dim(AIR, o), dim(AIR, 0.2f * o)); streak(m, end, 70, dim(AIR, o), dim(AIR, 0.2f * o));
			streak(m, from, 26, dim(PALE, o), dim(PALE, 0.5f * o)); streak(m, end, 26, dim(PALE, o), dim(PALE, 0.5f * o));
			if (b < 4) star(end, 220, 0.12f, 8, b * 0.2f, dim(PALE, 1 - b / 4));
		}
		if (a < 8) glow(p, 200 + 40 * a, dim(AIR, 0.8f * (1 - a / 8)));
		if (a < 13) ring(ground, v3(1, 0, 0), v3(0, 0, 1), 80 + 560 * f, 150, dim(AIR, 1 - a / 13));
		for (i = 0; i < 5; i++) {                             /* whirlwind around the target */
			float h = (float)i * 85 + 14 * a, o = clamp01(a / 3) * (1 - clamp01((a - 8) / 9));
			ring(add(ground, up, h), v3(1, 0, 0), v3(0, 0, 1), 90 + 34 * (float)i + 14 * sinf(a * 1.4f + (float)i), 34, dim(i & 1 ? PALE : AIR, 0.5f * o));
		}
		for (i = 0; i < 30; i++) {                            /* what the wind carries, turning as it goes up */
			float an = noise(i, 8) * 6.2832f + a * 0.55f, r = 60 + 230 * noise(i, 9) * f, b = a - 4 * noise(i, 10), o = clamp01(1 - b / 14);
			P3 q = add(add(ground, v3(cosf(an), 0, sinf(an)), r), up, 34 * b * (0.5f + noise(i, 11)));
			if (b > 0) streak(q, add(add(q, v3(-sinf(an), 0, cosf(an)), -95), up, -25), 11, dim(i % 3 ? AIR : PALE, o), BLACK);
		}
	}
}

/* ---- 4: a bird of shadow and fire. She rises from a pool of shadow with her wings burning, they throw a bird that flies
 * to the target, and a column of dark fire swallows it while black feathers fall ---- */
#define GARUDA_WING_X 272.0f                 /* tip of the wing of Garudamon, from its second bone */
#define GARUDA_WING_Y -36.0f
#define GARUDA_WING_Z -47.0f
static const Col NIGHT = { 230, 230, 230 }, BLOOD = { 190, 14, 0 }, EMBER = { 255, 96, 24 };    /* NIGHT: how much the shadow takes away */

/* flat disc, strong in the middle */
static void disc(P3 p, P3 u, P3 v, float r, Col c)
{
	int i;
	for (i = 0; i < 16; i++) {
		float a = i * 0.3926991f, b = a + 0.3926991f;
		P3 q = add(add(p, u, cosf(a) * r), v, sinf(a) * r);
		P3 s = add(add(p, u, cosf(b) * r), v, sinf(b) * r);
		quad3(p, q, s, s, c, BLACK, BLACK, BLACK);
	}
}
/* leaf of light from p along d, widest near its base */
static void leaf(P3 p, P3 d, P3 wide, float len, float w, Col c)
{
	P3 m = add(p, d, len * 0.32f);
	quad3(p, add(m, wide, w), add(m, wide, -w), add(p, d, len), c, dim(c, 0.45f), dim(c, 0.45f), BLACK);
	quad3(p, m, add(m, wide, w * 0.5f), add(p, d, len), c, c, dim(c, 0.5f), BLACK);
}
/* feather or flame: black outside, red inside, the core burning */
static void plume(P3 p, P3 d, P3 wide, float len, float w, float k)
{
	shade = 1;
	leaf(add(p, d, -0.10f * len), d, wide, len * 1.25f, w * 1.9f, dim(NIGHT, k));
	shade = 0;
	leaf(p, d, wide, len, w, dim(BLOOD, k));
	leaf(p, d, wide, len * 0.55f, w * 0.4f, dim(EMBER, 0.8f * k));
}
/* the bird: w = where it flies to, s = length of a wing, flap = -1..1 */
static void fire_bird(P3 p, P3 w, P3 side, P3 up, float s, float flap, float k)
{
	int i, j;
	P3 back = v3(-w.x, -w.y, -w.z), head = add(add(p, w, 0.62f * s), up, 0.06f * s);
	for (j = -1; j <= 1; j += 2) {
		P3 last = add(p, w, 0.15f * s);
		for (i = 0; i < 8; i++) {                             /* the arm of the wing is an arch, its feathers open like a fan */
			float a = i / 7.0f, out = 0.25f + 0.75f * a, l = 1 / sqrtf(out * out + (1 - 0.75f * a) * (1 - 0.75f * a));
			P3 q = add(add(add(p, side, j * (0.08f + 0.92f * a) * s), up, flap * 0.55f * s * a * a + 0.16f * s * sinf(a * 3.14f)), w, (0.15f + 0.30f * sinf(a * 2.6f)) * s);
			P3 f = add(v3(back.x * (1 - 0.75f * a) * l, back.y * (1 - 0.75f * a) * l, back.z * (1 - 0.75f * a) * l), side, j * out * l);
			P3 broad = v3(w.x * out * l + side.x * j * (1 - 0.75f * a) * l, w.y * out * l, w.z * out * l + side.z * j * (1 - 0.75f * a) * l);
			plume(q, f, broad, (0.55f + 0.20f * a) * s, 0.13f * s, k);
			streak(last, q, 0.07f * s, dim(EMBER, 0.7f * k), dim(EMBER, 0.7f * k));
			last = q;
		}
	}
	plume(head, back, side, 1.05f * s, 0.15f * s, k);         /* body, also seen from the side */
	plume(head, back, up, 1.05f * s, 0.13f * s, k);
	for (i = -1; i <= 1; i++) plume(add(p, back, 0.25f * s), add(back, side, 0.22f * i), side, 0.95f * s, 0.07f * s, k);
	leaf(head, w, side, 0.24f * s, 0.05f * s, dim(EMBER, k)); /* beak */
	glow(head, 0.16f * s, dim(EMBER, k));
}
static void draw_shadow_wing(float t, float after)
{
	P3 d = fx.dir, side = v3(-d.z, 0, d.x), up = v3(0, -1, 0), chest = bone_pos(fx.src, fx.e->bone);
	P3 feet = v3(fx.src->posData->location.vx, fx.src->posData->location.vy - 6, fx.src->posData->location.vz);
	float fire = fx.e->leap_frame, flight = fx.e->hit_frame - fx.e->leap_frame;
	int i, k;

	if (after < 0 && t >= 4) {                                /* pool of shadow that she rises from */
		float g = clamp01((t - 4) / 10), out = clamp01((fire + 6 - t) / 6);
		shade = 1;
		disc(feet, d, side, 130 + 240 * g, dim(NIGHT, g * out));
		shade = 0;
		ring(feet, d, side, 110 + 220 * g + 10 * sinf(t * 0.9f), 60, dim(BLOOD, 0.8f * g * out));
		for (i = 0; i < 16; i++) {                            /* sparks that leave it */
			float ph = t / 11 + noise(i, 1), f = ph - floorf(ph), a = noise(i, 2) * 6.2832f + 0.9f * f, r = 90 + 220 * noise(i, 3) * (1 - 0.5f * f);
			P3 q = add(add(add(feet, d, cosf(a) * r), side, sinf(a) * r), up, 430 * f);
			streak(q, add(q, up, 26 + 40 * (1 - f)), 7, dim(EMBER, (1 - f) * g * out), dim(BLOOD, (1 - f) * g * out));
		}
	}
	if (after < 0 && t >= 12 && t < fire + 4) {               /* the wings burn, more and more */
		float g = clamp01((t - 12) / (fire - 16)), out = clamp01((fire + 4 - t) / 4);
		for (k = 0; k < 2; k++) {
			P3 r = bone_point(fx.src, k ? 23 : 21, 0, 0, 0), m = bone_point(fx.src, k ? 24 : 22, 0, 0, 0);
			P3 e = bone_point(fx.src, k ? 24 : 22, k ? GARUDA_WING_X : -GARUDA_WING_X, GARUDA_WING_Y, GARUDA_WING_Z);
			float w = 10 + 22 * g;
			for (i = 0; i < 9; i++) {
				float a = i / 8.0f, h = a < 0.4f ? a / 0.4f : (a - 0.4f) / 0.6f, wave = 0.5f + 0.5f * sinf(t * 1.3f + i * 2.1f + k);
				P3 q = a < 0.4f ? add(r, v3(m.x - r.x, m.y - r.y, m.z - r.z), h) : add(m, v3(e.x - m.x, e.y - m.y, e.z - m.z), h);
				P3 f = v3(-0.45f * d.x, -0.85f + 0.25f * wave, -0.45f * d.z);
				plume(q, f, side, (50 + 150 * g) * (0.65f + 0.5f * wave) * (0.6f + 0.4f * a), 16 + 14 * g, g * out);
			}
			streak(m, r, w, dim(EMBER, 0.8f * g * out), dim(BLOOD, 0.4f * g * out));
			streak(m, e, w, dim(EMBER, 0.8f * g * out), dim(EMBER, g * out));
			glow(e, 30 + 60 * g, dim(BLOOD, g * out));
		}
	}
	if (t >= fire && after < 0) {                             /* the bird */
		P3 to = v3(fx.dst->posData->location.vx, fx.dst->posData->location.vy - DIGIMON_DATA[fx.dst->type].height / 2, fx.dst->posData->location.vz);
		P3 way = v3(to.x - chest.x, to.y - chest.y, to.z - chest.z);
		float q = clamp01((t - fire) / flight), len = sqrtf(way.x * way.x + way.y * way.y + way.z * way.z);
		P3 w = v3(way.x / (len + 1), way.y / (len + 1), way.z / (len + 1));
		for (i = 2; i >= 0; i--) {                            /* with two ghosts behind it */
			float at = q - 0.11f * i;
			if (at < 0) continue;
			fire_bird(add(chest, way, at), w, side, up, 230 + 150 * at, 1.0f * cosf((t - i) * 0.85f), i ? 0.40f - 0.12f * i : 1);
		}
		for (i = 0; i < 18; i++) {                            /* sparks in its wake */
			float at = len * q * (0.2f + 0.7f * noise(i, 6));
			P3 p = add(add(add(chest, w, at), side, 300 * (noise(i, 5) - 0.5f)), up, 130 * (noise(i, 4) - 0.5f));
			streak(p, add(p, w, -60 - 110 * noise(i, 7)), 7, dim(i % 3 ? BLOOD : EMBER, 0.9f), BLACK);
		}
	}
	if (after >= 0) {                                         /* the column of dark fire */
		P3 p = fx.target, ground = v3(p.x, fx.dst->posData->location.vy - 6, p.z), ex = v3(1, 0, 0), ez = v3(0, 0, 1);
		float a = after, grow = 1 - (1 - clamp01(a / 6)) * (1 - clamp01(a / 6)), out = 1 - clamp01((a - 9) / (AFTER - 9));
		if (a < 4) {                                          /* the light goes out for an instant */
			shade = 1;
			flash(dim(NIGHT, 0.35f * (1 - a / 4)));
			shade = 0;
		}
		shade = 1;
		disc(ground, ex, ez, 160 + 260 * grow, dim(NIGHT, out));
		shade = 0;
		if (a < 12) ring(ground, ex, ez, 60 + 480 * grow, 90, dim(BLOOD, 1 - a / 12));
		if (a < 6) glow(p, 170 + 35 * a, dim(EMBER, 0.8f * (1 - a / 6)));
		for (i = 0; i < 26; i++) {
			float an = i * 2.39996f + 0.10f * a, r = 170 * sqrtf((i + 0.5f) / 26) * (0.55f + 0.45f * grow), wave = 0.5f + 0.5f * sinf(a * 1.5f + i * 1.7f);
			float high = (680 - 1.7f * r) * grow * (0.70f + 0.30f * wave) * (0.75f + 0.5f * noise(i, 8));
			P3 q = add(add(ground, ex, cosf(an) * r), ez, sinf(an) * r);
			plume(q, v3(-0.10f * cosf(an), -1, -0.10f * sinf(an)), side, high * (0.4f + 0.6f * out), 34 + 16 * wave, out);
		}
		for (i = 0; i < 14; i++) {                            /* feathers thrown up, that fall swinging */
			float an = noise(i, 9) * 6.2832f, b = a - 1 - 2 * noise(i, 10), r = 60 + 26 * b * (0.5f + noise(i, 11)), sway = sinf(b * 0.6f + i);
			P3 q = add(add(add(ground, ex, cosf(an) * r), ez, sinf(an) * r), up, 160 + 46 * b - 2.6f * b * b + 90 * noise(i, 12));
			if (b > 0) plume(q, v3(cosf(an) * 0.8f, 0.6f * sway, sinf(an) * 0.8f), up, 85, 15, clamp01(b) * out);
		}
	}
}

/* ---- 5: lightning from the horn. Sparks run up to the fork of the horn, a bolt from the sky charges it, a beam of lightning
 * goes to the target and the sky strikes the ground around it ---- */
#define FORK_X 45.0f                         /* the two tips of the horn of AtlurKabuterimon, from the bone of the head */
#define FORK_Y -168.0f
#define FORK_Z -259.0f
static const Col VOLT = { 70, 90, 255 }, SPARK = { 170, 205, 255 }, VIOLET = { 150, 50, 255 };

/* broken line of lightning from a to b; `seed` changes its shape. The ends stay in place */
static void bolt(P3 a, P3 b, float wild, float w, int n, int seed, Col edge, Col core)
{
	P3 last = a;
	int i;
	for (i = 1; i <= n; i++) {
		float k = (float)i / n, r = i < n ? wild * (0.35f + 0.65f * sinf(k * 3.1416f)) : 0;
		P3 p = v3(a.x + (b.x - a.x) * k + r * (2 * noise(i, seed) - 1), a.y + (b.y - a.y) * k + r * (2 * noise(i, seed + 1) - 1), a.z + (b.z - a.z) * k + r * (2 * noise(i, seed + 2) - 1));
		streak(last, p, w, edge, edge);
		streak(last, p, w * 0.35f, core, core);
		last = p;
	}
}
static void draw_horn_buster(float t, float after)
{
	P3 d = fx.dir, side = v3(-d.z, 0, d.x), up = v3(0, -1, 0);
	P3 tip = bone_point(fx.src, fx.e->bone, 0, -112, -272);   /* between the two points of the fork */
	P3 feet = v3((float)fx.src->posData->location.vx, (float)fx.src->posData->location.vy - 6, (float)fx.src->posData->location.vz);
	float fire = (float)fx.e->leap_frame, flight = (float)(fx.e->hit_frame - fx.e->leap_frame);
	int i, k, now = 3 * (int)(after < 0 ? t : 60 + after);    /* a new shape in each tick */

	if (after < 0 && t >= 4) {                                /* the charge */
		float g = clamp01((t - 4) / (fire - 8)), out = clamp01((fire + 8 - t) / 8);
		for (k = -1; k <= 1; k += 2) {                        /* sparks between the points and along the horn */
			P3 p = bone_point(fx.src, fx.e->bone, k * FORK_X, FORK_Y, FORK_Z), root = bone_point(fx.src, fx.e->bone, 0, -20, -90);
			bolt(p, tip, 16 + 14 * g, 7 + 5 * g, 3, now + 11 + k, dim(VOLT, (0.4f + 0.6f * g) * out), dim(SPARK, (0.4f + 0.6f * g) * out));
			bolt(root, p, 26, 6 + 5 * g, 5, now + 17 + k, dim(VIOLET, g * out), dim(SPARK, 0.7f * g * out));
			glow(p, 24 + 30 * g, dim(VOLT, g * out));
		}
		if (t < fire) for (i = 0; i < 5; i++) {               /* from the ground up to the horn */
			float an = noise(i, 21 + now / 9) * 6.2832f, r = 200 + 120 * noise(i, 22 + now / 9);
			P3 q = add(add(feet, d, cosf(an) * r), side, sinf(an) * r);
			if (noise(i, now) < 0.45f + 0.4f * g) bolt(q, tip, 70, 6, 6, now + 31 + 5 * i, dim(VOLT, 0.35f + 0.4f * g), dim(SPARK, 0.35f + 0.4f * g));
			glow(q, 45, dim(VOLT, 0.5f * g));
		}
		if (t >= 23 && t < 31) {                              /* the bolt from the sky, while the horn is up */
			float o = 1 - clamp01((t - 26) / 5);
			if (t < 25) flash(dim(SPARK, 0.35f * (1 - (t - 23) / 2)));
			for (k = 0; k < 2; k++) bolt(add(add(tip, up, 900), side, k ? 160 : -90), tip, 90, k ? 14 : 26, 8, now + 61 + 7 * k, dim(k ? VIOLET : VOLT, o), dim(WHITE, o));
			star(tip, 260, 0.10f, 8, t * 0.3f, dim(SPARK, o));
		}
		glow(tip, 30 + 95 * g + 10 * sinf(t * 2.3f), dim(VOLT, (0.3f + 0.7f * g) * out));
		glow(tip, 14 + 44 * g, dim(WHITE, g * out));
		if (t < fire) ring(feet, d, side, 330 - 150 * g, 70, dim(VOLT, 0.55f * g));
	}
	if (t >= fire && after < 0) {                             /* the beam */
		P3 to = v3((float)fx.dst->posData->location.vx, (float)(fx.dst->posData->location.vy - DIGIMON_DATA[fx.dst->type].height / 2), (float)fx.dst->posData->location.vz);
		P3 way = v3(to.x - tip.x, to.y - tip.y, to.z - tip.z), front;
		float q = clamp01((t - fire + 1) / (flight * 0.7f)), len = sqrtf(way.x * way.x + way.y * way.y + way.z * way.z);
		P3 w = v3(way.x / (len + 1), way.y / (len + 1), way.z / (len + 1));
		P3 high = v3(-w.y * d.x, -(w.x * d.x + w.z * d.z), -w.y * d.z);
		if (t < fire + 2) flash(dim(SPARK, 0.35f * (1 - (t - fire) / 2)));
		front = add(tip, way, q);
		for (i = 0; i < 6; i++) {                             /* thick light under the bolts, in pieces to keep its depth */
			P3 a = add(tip, way, q * i / 6), b = add(tip, way, q * (i + 1) / 6);
			streak(a, b, 46 + 8 * sinf(t * 3 + i), dim(VOLT, 0.8f), dim(VOLT, 0.8f));
			streak(a, b, 17, dim(WHITE, 0.95f), dim(WHITE, 0.95f));
		}
		for (k = 0; k < 4; k++) bolt(tip, front, 62, k < 2 ? 13 : 8, 9, now + 101 + 9 * k, k & 1 ? VIOLET : VOLT, SPARK);
		for (i = 0; i < 4; i++) {                             /* rings that run along it */
			float at = fmodf(t * 0.13f + i * 0.25f, 1);
			if (at < q) ring(add(tip, way, at), side, high, 50 + 70 * at, 30, dim(i & 1 ? VIOLET : VOLT, 0.7f * (1 - 0.5f * at)));
		}
		glow(front, 150, dim(VOLT, 0.9f)); glow(front, 70, dim(WHITE, 0.9f));
		star(front, 210, 0.10f, 10, t * 0.5f, dim(SPARK, 0.9f));
	}
	if (after >= 0) {                                         /* hit */
		P3 p = fx.target, ground = v3(p.x, (float)fx.dst->posData->location.vy - 6, p.z), ex = v3(1, 0, 0), ez = v3(0, 0, 1);
		float a = after, f = 1 - (1 - clamp01(a / 12)) * (1 - clamp01(a / 12)), out = 1 - clamp01((a - 10) / (AFTER - 10));
		if (a < 4) flash(dim(SPARK, 0.45f * (1 - a / 4)));
		glow(p, 230 + 60 * f, dim(VOLT, 0.8f * out)); glow(p, 110 * (1 - 0.6f * f), dim(WHITE, out));
		if (a < 7) star(p, 330 + 40 * a, 0.10f, 12, 0.2f, dim(SPARK, 1 - a / 7));
		if (a < 13) { ring(ground, ex, ez, 70 + 560 * f, 140, dim(VOLT, 1 - a / 13)); ring(ground, ex, ez, 40 + 330 * f, 80, dim(VIOLET, 0.9f * (1 - a / 13))); }
		for (i = 0; i < 9; i++) {                             /* discharges that jump out of the target */
			float an = noise(i, now + 201) * 6.2832f, h = 2.4f * noise(i, now + 202) - 0.9f, r = (150 + 170 * noise(i, now + 203)) * (0.6f + 0.4f * f);
			P3 q = add(add(add(p, ex, cosf(an) * r), ez, sinf(an) * r), up, h * 150);
			bolt(p, q, 55, 9, 4, now + 211 + 5 * i, dim(i & 1 ? VIOLET : VOLT, out), dim(SPARK, out));
		}
		for (i = 0; i < 5; i++) {                             /* the sky strikes around it, one after the other */
			float b = a - 1 - 2.2f * i, o = 1 - clamp01((b - 1.5f) / 3.5f), an = 0.7f + i * 2.4f, r = i ? 230 : 0;
			P3 q = add(add(ground, ex, cosf(an) * r), ez, sinf(an) * r);
			if (b < 0 || o <= 0) continue;
			bolt(add(add(q, up, 900), ex, 120 * noise(i, 9) - 60), q, 85, i ? 18 : 30, 8, now + 301 + 5 * i, dim(i & 1 ? VIOLET : VOLT, o), dim(WHITE, o));
			glow(q, 130, dim(SPARK, o));
			ring(q, ex, ez, 30 + 45 * b, 40, dim(VOLT, 0.8f * o));
		}
	}
}

/* ---- 6: a howl. Light gathers in the collar, then rings of sound leave the mouth one after the other, grow on their way and
 * close around the target ---- */
static void draw_howl(float t, float after)
{
	static const Col ROSE = { 255, 120, 190 };
	P3 d = fx.dir, side = v3(-d.z, 0, d.x), up = v3(0, -1, 0);
	float fire = (float)fx.e->leap_frame, end = (float)fx.e->hit_frame;
	int i;

	if (after < 0) {
		P3 mouth = bone_point(fx.src, fx.e->bone, 0, 14, -78), neck = bone_point(fx.src, fx.e->bone, 0, 2, 9);
		P3 to = v3((float)fx.dst->posData->location.vx, (float)(fx.dst->posData->location.vy - DIGIMON_DATA[fx.dst->type].height / 2), (float)fx.dst->posData->location.vz);
		P3 way = v3(to.x - mouth.x, to.y - mouth.y, to.z - mouth.z), w, high;
		float len = sqrtf(way.x * way.x + way.y * way.y + way.z * way.z) + 1;
		w = v3(way.x / len, way.y / len, way.z / len);
		high = v3(-w.y * d.x, -(w.x * d.x + w.z * d.z), -w.y * d.z);
		if (t >= 5 && t < fire + 3) {                         /* the breath */
			float k = clamp01((t - 5) / (fire - 7)), out = clamp01((fire + 3 - t) / 3);
			for (i = 0; i < 18; i++) {
				float ph = t / 8.0f + noise(i, 1), f = ph - floorf(ph), r = 260 * (1 - f) + 20, a = noise(i, 2) * 6.2832f, b = noise(i, 3) * 2.4f - 0.7f;
				P3 dir = v3(cosf(a) * cosf(b), -sinf(b), sinf(a) * cosf(b));
				streak(add(neck, dir, r), add(neck, dir, r + 90 * (1 - f) + 20), 9, dim(i % 3 ? GOLD : ROSE, (0.3f + 0.6f * f) * out), BLACK);
			}
			glow(neck, 60 + 70 * k, dim(GOLD, (0.2f + 0.4f * k) * out));
		}
		if (t >= fire) {
			float near = clamp01((end - t) / 3 + 0.4f);
			glow(mouth, 55 + 14 * sinf(t * 2.6f), dim(WHITE, 0.7f * near));
			for (i = 0; i < 9; i++) {                         /* each ring takes 9 frames to arrive; the last ones leave to be there at the hit */
				float f = (t - fire - i * 2.0f) / 9.0f, o, r;
				P3 p;
				if (f <= 0 || f >= 1) continue;
				p = add(mouth, way, f); o = clamp01(f * 5) * clamp01((1 - f) * 4 + 0.3f); r = 26 + 130 * f;
				ring(p, side, high, r, 30 + 26 * f, dim(i % 3 == 2 ? ROSE : i & 1 ? GOLD : SKY, 0.95f * o));
				ring(p, side, high, r * 0.62f, 16 + 12 * f, dim(WHITE, 0.55f * o));
			}
		}
	} else {                                                  /* hit */
		P3 p = fx.target, ground = v3(p.x, (float)fx.dst->posData->location.vy - 6, p.z), ex = v3(1, 0, 0), ez = v3(0, 0, 1);
		float a = after, f = 1 - (1 - clamp01(a / 12)) * (1 - clamp01(a / 12)), out = 1 - clamp01((a - 9) / (AFTER - 9));
		if (a < 3) flash(dim(WHITE, 0.3f * (1 - a / 3)));
		for (i = 0; i < 4; i++) {                             /* the sound goes on shaking around it */
			float b = a - 2.5f * i, g = clamp01(b / 6);
			if (b < 0 || b >= 6) continue;
			ring(p, side, up, 230 - 180 * g, 60, dim(i % 3 == 2 ? ROSE : i & 1 ? GOLD : SKY, sinf(3.1416f * g)));
		}
		if (a < 13) ring(ground, ex, ez, 60 + 460 * f, 130, dim(GOLD, 0.9f * (1 - a / 13)));
		if (a < 7) star(p, 220 + 45 * a, 0.12f, 12, 0.2f, dim(WHITE, 1 - a / 7));
		glow(p, 170 + 60 * f, dim(GOLD, 0.6f * out));
		for (i = 0; i < 14; i++) {                            /* sparks that float up */
			float an = noise(i, 7) * 6.2832f, r = 70 + 130 * noise(i, 8), rise = (6 + 12 * noise(i, 9)) * a;
			star(add(add(add(p, ex, cosf(an) * r), ez, sinf(an) * r), up, rise - 60), 34 + 16 * sinf(a + i), 0.2f, 4, 0, dim(i % 3 ? WHITE : ROSE, out));
		}
	}
}

/* ---- 7: a punch of a cat. Light goes into the drawn paw, the paw flies leaving the marks of three claws, and at the hit the print of a
 * cat's paw opens on the target, with small ones around it ---- */
static const Col ROSE_PAD = { 255, 96, 165 }, LILAC = { 150, 80, 235 };
/* an oval that faces the camera; x, y, rx, ry in units of the world around p, `lobes`: how much of three round lobes it has */
static void oval(P3 p, float x, float y, float rx, float ry, float turn, float lobes, Col in, Col out)
{
	DVECTOR s, q[4];
	Col k[4];
	int z, i, j, n = rx > 40 ? 14 : 8;
	float u = unit_at(p, &s, &z), c = cosf(turn), d = sinf(turn);
	if (z < 8) return;
	for (i = 0; i < n; i++) {
		q[0].vx = (short)((float)s.vx + (x * c - y * d) * u); q[0].vy = (short)((float)s.vy + (x * d + y * c) * u);
		for (j = 0; j < 2; j++) {
			float a = (float)(i + j) * 6.2832f / (float)n, r = 1 - lobes + lobes * cosf(3 * (a + 1.5708f)), ex = x + cosf(a) * rx * r, ey = y + sinf(a) * ry * r;
			q[1 + j].vx = (short)((float)s.vx + (ex * c - ey * d) * u); q[1 + j].vy = (short)((float)s.vy + (ex * d + ey * c) * u);
		}
		q[3] = q[2];
		k[0] = in; k[1] = k[2] = k[3] = out;
		quad2(q, k, z - 6);
	}
}
/* the print: a big pad and four toes; h = its height, k = how strong */
static void paw_print(P3 p, float h, float turn, Col edge, float k)
{
	static const float toe[4][2] = { { -0.40f, -0.10f }, { -0.15f, -0.36f }, { 0.15f, -0.36f }, { 0.40f, -0.10f } };
	int i, layer;
	if (k <= 0) return;
	if (h > 200) {                            /* a shadow behind the big one, or it would be lost over a bright ground */
		Col dark = dim(NIGHT, 0.75f * k);
		shade = 1;
		oval(p, 0, 0.22f * h, 0.40f * h, 0.34f * h, turn, 0.10f, dark, dark);
		for (i = 0; i < 4; i++) oval(p, toe[i][0] * h, toe[i][1] * h, 0.145f * h, 0.195f * h, turn, 0, dark, dark);
		shade = 0;
	}
	for (layer = 0; layer < 3; layer++) {     /* the light around it, its color and the bright middle */
		float g = layer == 0 ? 1.45f : layer == 1 ? 1 : 0.72f;
		Col in = dim(layer == 2 ? WHITE : edge, k * (layer == 0 ? 0.5f : layer == 1 ? 0.75f : 0.5f)), out = layer == 0 ? BLACK : layer == 1 ? in : dim(edge, 0.25f * k);
		oval(p, 0, 0.22f * h, 0.36f * h * g, 0.30f * h * g, turn, 0.10f, in, out);
		for (i = 0; i < 4; i++) oval(p, toe[i][0] * h, toe[i][1] * h, 0.115f * h * g, 0.165f * h * g, turn, 0, in, out);
	}
}
static void draw_neko_punch(float t, float after)
{
	P3 d = fx.dir, side = v3(-d.z, 0, d.x), up = v3(0, -1, 0), paw = bone_point(fx.src, fx.e->bone, PAW_X, PAW_Y, PAW_Z);
	float leap_at = (float)fx.e->leap_frame;
	int i, j;

	if (after < 0 && t < leap_at + 2) {                       /* the light goes into the paw */
		float k = clamp01(t / leap_at), out = clamp01((leap_at + 2 - t) / 3);
		P3 ground = v3((float)fx.src->posData->location.vx, (float)fx.src->posData->location.vy - 6, (float)fx.src->posData->location.vz);
		for (i = 0; i < 16; i++) {
			float ph = t / 7.0f + noise(i, 1), f = ph - floorf(ph), r = 230 * (1 - f) + 12, a = noise(i, 2) * 6.2832f + t * 0.12f, b = noise(i, 3) * 2.4f - 0.7f;
			P3 dir = v3(cosf(a) * cosf(b), -sinf(b), sinf(a) * cosf(b));
			streak(add(paw, dir, r), add(paw, dir, r + 70 * (1 - f) + 18), 8, dim(i % 3 == 0 ? GOLD : i % 3 == 1 ? ROSE_PAD : LILAC, (0.35f + 0.65f * f) * out), BLACK);
		}
		for (i = 0; i < 3; i++) {                             /* small prints turn around it and go in */
			float a = t * 0.28f + (float)i * 2.0944f, r = 150 * (1 - k * k) + 20;
			paw_print(add(add(paw, side, cosf(a) * r), up, sinf(a) * r), 46 - 14 * k, 0, ROSE_PAD, 0.9f * out * clamp01(t / 4));
		}
		glow(paw, 45 + 60 * k + 7 * sinf(t * 2.4f), dim(ROSE_PAD, (0.3f + 0.6f * k) * out));
		star(paw, 60 + 120 * k, 0.12f, 6, t * 0.12f, dim(WHITE, k * k * out));
		ring(ground, d, side, 170 - 80 * k, 50, dim(LILAC, 0.7f * k * out));
	}
	if (t >= leap_at && after < 5) {                          /* the paw flies: three claws tear the air behind it */
		float k = clamp01((t - leap_at) / 4), out = after < 0 ? 1 : 1 - after / 5;
		for (j = -1; j <= 1; j++) {
			P3 a = add(add(add(paw, side, 15.0f * (float)j), up, 26.0f * (float)j), d, 58);
			streak(a, add(a, d, -(330 - 40 * (float)(j * j)) * k - 30), 17, dim(ROSE_PAD, 0.9f * k * out), BLACK);
			streak(a, add(a, d, -(230 - 30 * (float)(j * j)) * k - 20), 7, dim(WHITE, k * out), BLACK);
		}
		for (i = 0; i < 12; i++) {
			float a = noise(i, 4) * 6.2832f, r = 30 + 80 * noise(i, 5), ph = t / 4 + noise(i, 6), f = ph - floorf(ph);
			P3 p = add(add(add(paw, side, cosf(a) * r), up, sinf(a) * r), d, 60 - 380 * f);
			streak(p, add(p, d, -90), 5, dim(i % 3 ? LILAC : GOLD, (1 - f) * k * out), BLACK);
		}
		glow(add(paw, d, 25), 80, dim(ROSE_PAD, 0.7f * k * out));
		glow(add(paw, d, 45), 42, dim(WHITE, 0.8f * k * out));
	}
	if (after >= 0) {                                         /* hit */
		P3 p = fx.target, ground = v3(p.x, (float)fx.dst->posData->location.vy - 6, p.z);
		float a = after, f = 1 - (1 - clamp01(a / 12)) * (1 - clamp01(a / 12)), o = 1 - clamp01((a - 11) / (AFTER - 11));
		if (a < 3) flash(dim(WHITE, 0.3f * (1 - a / 3)));
		if (a < 6) star(p, 190 + 50 * a, 0.12f, 10, 0.3f, dim(WHITE, 1 - a / 6));
		if (a < 12) ring(ground, v3(1, 0, 0), v3(0, 0, 1), 60 + 420 * f, 120, dim(LILAC, 1 - a / 12));
		for (i = 0; i < 7; i++) {                             /* the small prints, one after the other around the big one */
			float b = a - 2 - 1.3f * (float)i, an = 0.6f + (float)i * 2.4f, r = 190 + 60 * noise(i, 7), g = clamp01(b / 2);
			if (b < 0) continue;
			paw_print(add(add(p, side, cosf(an) * r), up, 40 + sinf(an) * r * 0.75f), 80 * (1.35f - 0.35f * g), 0.5f * (noise(i, 8) - 0.5f), i % 3 == 0 ? GOLD : i % 3 == 1 ? ROSE_PAD : LILAC, g * (1 - clamp01((b - 4) / 4)));
		}
		for (i = 0; i < 16; i++) {
			float an = noise(i, 7) * 6.2832f, sp = 16 + 30 * noise(i, 8), rise = 10 + 30 * noise(i, 9), b = a - 1.6f;
			P3 q0 = add(add(p, v3(cosf(an), 0, sinf(an)), sp * a), up, rise * a - 2.2f * a * a);
			P3 q1 = b < 0 ? p : add(add(p, v3(cosf(an), 0, sinf(an)), sp * b), up, rise * b - 2.2f * b * b);
			if (a < 14) streak(q0, q1, 11, dim(i & 1 ? ROSE_PAD : GOLD, 1 - a / 14), BLACK);
		}
		{                                                     /* it lands bigger than it stays, as a stamp */
			float g = clamp01(a / 3), size = 370 * (g < 1 ? 0.45f + 0.75f * g : 1.2f - 0.2f * clamp01((a - 3) / 2)) + 3 * a;
			paw_print(add(p, up, 60), size, -0.12f, ROSE_PAD, o);
		}
	}
}

/* ---- 8: a bow of light grows from the small bow of her left arm, the right hand draws the string and the arrow with it. The arrow
 * goes through the enemy: rings open along its way, a column of light rises and feathers of light come down ---- */
static const Col ROSE_LIGHT = { 255, 90, 170 }, AMETHYST = { 140, 90, 255 }, PEARL = { 235, 245, 255 };
/* thick from end to end, unlike a streak */
static void beam(P3 a, P3 b, float w, Col ca, Col cb) { streak(a, b, w, ca, cb); streak(b, a, w, cb, ca); }
/* a feather of light: the quill from p to q and the soft edge on both sides of it */
static void feather(P3 p, P3 q, float w, Col edge, float k)
{
	P3 m = add(p, v3(q.x - p.x, q.y - p.y, q.z - p.z), 0.35f);
	streak(m, p, w * 0.8f, dim(edge, k), dim(edge, 0.4f * k)); streak(m, q, w, dim(edge, k), BLACK); streak(p, q, w * 0.25f, dim(PEARL, k), BLACK);
}
/* the bow, seen from the side: d = where it points, open = how much of it is there, `nock` = where the hand has the string */
static void light_bow(P3 grip, P3 d, P3 up, float r, float open, P3 nock, float bend, float k)
{
	int side, i, n = 8;
	for (side = -1; side <= 1; side += 2) {
		P3 last = add(grip, d, 34), tip = last;
		for (i = 1; i <= n; i++) {
			float x = open * (float)i / (float)n, w = 20 * (1 - 0.75f * x);
			P3 at = add(add(grip, up, (float)side * r * (x - 0.10f * bend * x * x)), d, 34 + 42 * sinf(3.1416f * x) - (70 + 60 * bend) * x * x + 46 * x * x * x * x * x * x);
			quad3(add(last, d, -w), add(at, d, -w), last, at, BLACK, BLACK, dim(ROSE_LIGHT, k), dim(ROSE_LIGHT, k));
			quad3(last, at, add(last, d, w), add(at, d, w), dim(PEARL, k), dim(PEARL, k), BLACK, BLACK);
			beam(last, at, w * 0.55f, dim(ROSE_LIGHT, 0.7f * k), dim(ROSE_LIGHT, 0.7f * k));
			beam(last, at, w * 0.22f, dim(PEARL, 0.9f * k), dim(PEARL, 0.9f * k));
			if (i == 3 || i == 5 || i == 7)                    /* its feathers, towards the tip and forward */
				feather(at, add(add(at, up, (float)side * (62 - 4 * (float)i)), d, 66 - 5 * (float)i), 13, AMETHYST, 0.8f * k * clamp01(2 * open - 1));
			last = at; tip = at;
		}
		glow(tip, 26, dim(PEARL, 0.7f * k * open));
		if (open > 0.95f) beam(tip, nock, 4, dim(PEARL, 0.75f * k), dim(PEARL, 0.75f * k));
	}
}
static void light_arrow(P3 tail, P3 head, float w, float k)
{
	P3 d = v3(head.x - tail.x, head.y - tail.y, head.z - tail.z);
	beam(tail, head, w, dim(ROSE_LIGHT, k), dim(ROSE_LIGHT, k));
	beam(tail, head, w * 0.4f, dim(WHITE, k), dim(WHITE, k));
	streak(add(head, d, -0.12f), add(head, d, 0.16f), w * 2.2f, dim(PEARL, k), BLACK);
	glow(head, w * 4, dim(PEARL, 0.7f * k));
}
static void draw_light_bow(float t, float after)
{
	P3 d = fx.dir, side = v3(-d.z, 0, d.x), up = v3(0, -1, 0);
	P3 grip = bone_point(fx.src, fx.e->bone, BOW_X, BOW_Y, BOW_Z), hand = bone_point(fx.src, 12, 1, 22, -5);
	P3 feet = v3((float)fx.src->posData->location.vx, (float)fx.src->posData->location.vy - 6, (float)fx.src->posData->location.vz);
	float fire = (float)fx.e->leap_frame, flight = (float)(fx.e->hit_frame - fx.e->leap_frame), pull = clamp01((t - 19) / 13);
	int i;

	if (after < 0 && t >= 8 && t < fire) {                    /* the bow opens, and the arrow is drawn */
		float open = clamp01((t - 8) / 9), k = clamp01((t - 8) / 5), full = clamp01((t - 28) / 6);
		P3 tip = add(grip, d, 95);
		light_bow(grip, d, up, 215, open, t < 16 ? add(grip, d, -40) : hand, pull, k);
		if (t >= 16) light_arrow(hand, tip, 9 + 4 * pull, clamp01((t - 16) / 4));
		for (i = 0; i < 14; i++) {                            /* light that goes into the point */
			float ph = t / 9.0f + noise(i, 1), f = ph - floorf(ph), a = noise(i, 2) * 6.2832f + 1.5f * f, r = 190 * (1 - f) + 8;
			P3 q = add(add(add(tip, side, cosf(a) * r), up, sinf(a) * r), d, 80 * (1 - f));
			if (t >= 14) streak(q, add(q, v3(tip.x - q.x, tip.y - q.y, tip.z - q.z), 0.3f), 7, dim(i & 1 ? AMETHYST : ROSE_LIGHT, sinf(3.1416f * f) * (0.4f + 0.6f * pull)), BLACK);
		}
		ring(add(tip, d, 40), side, up, 95 - 25 * full, 26, dim(AMETHYST, 0.75f * pull));
		ring(add(tip, d, 90), side, up, 60 - 15 * full, 18, dim(ROSE_LIGHT, 0.8f * full));
		star(tip, 60 + 90 * full + 10 * sinf(t * 2.1f), 0.09f, 8, t * 0.05f, dim(PEARL, 0.3f + 0.6f * full));
		ring(feet, d, side, 150 + 40 * pull, 60, dim(AMETHYST, 0.6f * k));
	}
	if (t >= fire && t < fire + 9) {                          /* the bow stays for a moment, with the string trembling */
		float k = 1 - (t - fire) / 9;
		light_bow(grip, d, up, 215, 1, add(grip, d, -40 + 26 * k * sinf(t * 2.6f)), 0, k);
	}
	if (after < 0 && t >= fire) {
		P3 from = add(grip, d, 60), to = v3((float)fx.dst->posData->location.vx, (float)(fx.dst->posData->location.vy - DIGIMON_DATA[fx.dst->type].height / 2), (float)fx.dst->posData->location.vz);
		P3 way = v3(to.x - from.x, to.y - from.y, to.z - from.z), n, u, at;
		float q = clamp01((t - fire + 1) / flight), l = sqrtf(way.x * way.x + way.y * way.y + way.z * way.z);
		n = l > 1 ? v3(way.x / l, way.y / l, way.z / l) : d; u = v3(side.y * n.z - side.z * n.y, side.z * n.x - side.x * n.z, side.x * n.y - side.y * n.x);
		at = add(from, way, q);
		if (t < fire + 2) flash(dim(PEARL, 0.25f * (1 - (t - fire) / 2)));
		streak(add(at, n, -60), add(from, way, q > 0.55f ? q - 0.55f : 0), 30, dim(ROSE_LIGHT, 0.7f), BLACK);
		light_arrow(add(at, n, -210), at, 16, 1);
		for (i = 0; i < 20; i++) {                            /* two ribbons around its way */
			float f0 = q - 0.028f * (float)(i / 2), f1 = f0 - 0.028f, a0 = 16 * f0 + 3.1416f * (float)(i & 1), a1 = 16 * f1 + 3.1416f * (float)(i & 1), r = 46, k = 1 - (float)(i / 2) / 10;
			if (f1 < 0) continue;
			beam(add(add(add(from, way, f0), side, cosf(a0) * r), u, sinf(a0) * r), add(add(add(from, way, f1), side, cosf(a1) * r), u, sinf(a1) * r), 8, dim(i & 1 ? AMETHYST : GOLD, 0.8f * k), dim(i & 1 ? AMETHYST : GOLD, 0.7f * k));
		}
		for (i = 1; i <= 3; i++) {                            /* and the rings that it leaves in the air */
			float b = (q - 0.25f * (float)i + 0.12f) * 4;
			if (b > 0 && b < 2) ring(add(from, way, 0.25f * (float)i - 0.12f), side, u, 40 + 70 * b, 28, dim(AMETHYST, 0.8f * (1 - b / 2)));
		}
	}
	if (after >= 0) {                                         /* it goes through */
		P3 p = fx.target, ground = v3(p.x, (float)fx.dst->posData->location.vy - 6, p.z);
		float a = after, f = 1 - (1 - clamp01(a / 10)) * (1 - clamp01(a / 10)), out = 1 - clamp01((a - 10) / (AFTER - 10));
		if (a < 3) flash(dim(PEARL, 0.4f * (1 - a / 3)));
		if (a < 6) {
			light_arrow(add(p, d, 90 * a - 120), add(p, d, 90 * a + 120), 16, 1 - a / 6);
			star(p, 260 + 40 * a, 0.10f, 12, 0.2f, dim(WHITE, 1 - a / 6));
		}
		for (i = 0; i < 3; i++) {
			float b = a - 1.5f * (float)i;
			if (b >= 0 && b < 9) ring(add(p, d, 70 * (float)i - 40), side, up, 50 + (34 - 6 * (float)i) * b, 60, dim(i == 1 ? GOLD : i ? AMETHYST : ROSE_LIGHT, 1 - b / 9));
		}
		if (a < 14) ring(ground, v3(1, 0, 0), v3(0, 0, 1), 60 + 400 * f, 110, dim(ROSE_LIGHT, 1 - a / 14));
		for (i = -2; i <= 2; i++) {                           /* the column */
			float w = clamp01((a - 1) / 3) * out, h = 700 * clamp01((a - 1) / 5);
			P3 g = add(ground, side, 34.0f * (float)i);
			if (w > 0) streak(g, add(g, up, h * (1 - 0.13f * (float)(i * i))), 60 - 9 * (float)(i * i), dim(i ? (i & 1 ? AMETHYST : ROSE_LIGHT) : PEARL, 0.55f * w), BLACK);
		}
		glow(p, 170 + 60 * f, dim(ROSE_LIGHT, 0.7f * out));
		for (i = 0; i < 16; i++) {                            /* feathers: thrown up, they come down swaying */
			float b = a - 1 - 2 * noise(i, 6), an = noise(i, 7) * 6.2832f, r = 60 + 210 * noise(i, 8) * clamp01(b / 6), y = 150 + 230 * noise(i, 9), sway = sinf(b * 0.55f + 6 * noise(i, 5));
			P3 q;
			if (b < 0) continue;
			q = add(add(p, v3(cosf(an), 0, sinf(an)), r + 22 * sway), up, y * sinf(1.5708f * clamp01(b / 5)) - 11 * (b > 5 ? b - 5 : 0));
			feather(q, add(add(q, side, 42 * sway), up, -58), 17, i % 3 == 0 ? GOLD : i % 3 == 1 ? ROSE_LIGHT : PEARL, clamp01(b / 2) * out);
		}
	}
}

/* ---- 9 and 10: a scene from the disc of Digital Card Battle. converter/lib/scene.js runs the scripts of the attack and writes what they show in
 * each frame, 60 per second, to finisher.bin of the species; here it is only played: the pictures, the pieces of the models, the
 * rings, the lines and the sounds. Side 0 is around the attacker, side 1 around the target; both look at each other, along -z ---- */
#define SCENE_SCALE 0.86f                    /* of the models of that disc, as in the recipes */
#define ITEM 28
#define PIECE_MAX 1000                       /* triangles */
#define PAGE_X 576                           /* two of the texture pages of the effects of the disc, which do not run during a finisher; */
#define PAGE_Y 256                           /* what is in them goes back at the end */
static struct Scene {
	uint8_t *data, *image[16], *piece[32], *sprite, *ring, *sound[16], *heard, **frame;
	int frames, start, hit, images, pieces, sprites, rings, sounds, cues, stiff;
} scenes[NUM_DIGIMON_NEW];
static struct { struct Scene *s; int next; uint16_t kept[128 * 256]; } show;
void dw_pcm_play(int voice, const int16_t *pcm, int n, int rate, int volume);   /* psx_snd.c */

static int h16(const uint8_t *p) { return (int16_t)(p[0] | p[1] << 8); }
static uint32_t h32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

/* takes finisher.bin (which it keeps); 0 = it is damaged */
int dw_finisher_scene(int type, uint8_t *d, uint32_t size)
{
	struct Scene *s = &scenes[type - NUM_DIGIMON_ORIG];
	uint32_t o = 24, n;
	int i;
#define TAKE(bytes) do { n = (uint32_t)(bytes); if (n > size - o) goto bad; o += n; } while (0)
	memset(s, 0, sizeof *s);
	if (size < 24 || (size & 3) || memcmp(d, "DWF1", 4)) return 0;
	s->frames = h16(d + 4); s->start = h16(d + 6); s->hit = h16(d + 8); s->images = h16(d + 10); s->pieces = h16(d + 12);
	s->sprites = h16(d + 14); s->rings = h16(d + 16); s->sounds = h16(d + 18); s->cues = h16(d + 20); s->stiff = h16(d + 22);
	if (s->frames < 1 || s->frames > 2000 || s->images < 0 || s->images > 16 || s->pieces < 0 || s->pieces > 32 || s->sprites < 0 || s->rings < 0 || s->sounds < 0 || s->sounds > 16 || s->cues < 0) goto bad;
	for (i = 0; i < s->images; i++) {
		s->image[i] = d + o; TAKE(8);
		if (h16(s->image[i]) < 0 || h16(s->image[i] + 2) < 0 || h16(s->image[i] + 4) < 1 || h16(s->image[i] + 6) < 1 ||
		    h16(s->image[i]) + h16(s->image[i] + 4) > 128 || h16(s->image[i] + 2) + h16(s->image[i] + 6) > 256) goto bad;
		TAKE((h16(s->image[i] + 4) * h16(s->image[i] + 6) * 2 + 3) & ~3);
	}
	for (i = 0; i < s->pieces; i++) { s->piece[i] = d + o; TAKE(4); if (h32(s->piece[i]) > PIECE_MAX) goto bad; TAKE(h32(s->piece[i]) * 36); }
	s->sprite = d + o; TAKE(s->sprites * 20);
	s->ring = d + o; TAKE((s->rings * 26 + 3) & ~3);
	for (i = 0; i < s->sounds; i++) { s->sound[i] = d + o; TAKE(12); if (h32(s->sound[i]) > 400000) goto bad; TAKE((h32(s->sound[i]) * 2 + 3) & ~3); }
	s->heard = d + o; TAKE(s->cues * 8);
	for (i = 0; i < s->cues; i++) if (h16(s->heard + i * 8 + 4) < 0 || h16(s->heard + i * 8 + 4) >= s->sounds) goto bad;
	if (!(s->frame = calloc((size_t)s->frames, sizeof *s->frame))) goto bad;
	for (i = 0; i < s->frames; i++) {
		uint32_t k, count;
		s->frame[i] = d + o; TAKE(4);
		if ((count = h32(s->frame[i])) > 2000) goto bad;
		TAKE(count * ITEM);
		for (k = 0; k < count; k++) {
			const uint8_t *q = s->frame[i] + 4 + k * ITEM;
			int kind = q[0] & 15;
			if (kind > 4 || (kind == 0 && q[1] >= s->sprites) || (kind == 1 && q[1] >= s->rings) || (kind >= 3 && q[1] >= s->pieces)) goto bad;
		}
	}
	s->data = d;
	return 1;
#undef TAKE
bad:
	free(s->frame);
	memset(s, 0, sizeof *s);
	return 0;
}

static void scene_pictures(int back)
{
	RECT r;
	int i;
	setRECT(&r, PAGE_X, PAGE_Y, 128, 256);
	if (back) { LoadImage(&r, (u_long *)show.kept); return; }
	StoreImage(&r, (u_long *)show.kept);
	for (i = 0; i < show.s->images; i++) {
		const uint8_t *g = show.s->image[i];
		setRECT(&r, PAGE_X + h16(g), PAGE_Y + h16(g + 2), h16(g + 4), h16(g + 6));
		LoadImage(&r, (u_long *)(g + 8));
	}
}
static void scene_start(int k) { show.s = scenes[k].data ? &scenes[k] : NULL; show.next = 0; if (show.s) scene_pictures(0); }
static void scene_end(void) { if (show.s) scene_pictures(1); show.s = NULL; }
static int scene_after(void) { return show.s ? (show.s->frames - show.s->hit + 2) / 3 : AFTER; }
/* frame of the scene; three for each tick */
static int scene_at(float t, float after) { return (int)lroundf(after < 0 ? show.s->start + 3 * (t - 1) : show.s->hit + 3 * after); }
static void scene_sounds(float t, float after)
{
	const struct Scene *s = show.s;
	int now = scene_at(t, after);
	for (; show.next < s->cues && h16(s->heard + show.next * 8) <= now; show.next++) {
		const uint8_t *c = s->heard + show.next * 8, *p = s->sound[h16(c + 4)];
		dw_pcm_play(h16(c + 2), (const int16_t *)(p + 12), (int)h32(p), (int)h32(p + 4), (int)h32(p + 8));
	}
}

/* a picture or a triangle with a texture. blend: -1 solid, 0..3 as in the console */
static void textured(const DVECTOR *v, const uint8_t (*uv)[2], const Col *c, int n, int page, int row, int blend, int z)
{
	int tp = getTPage(0, blend < 0 ? 0 : blend, PAGE_X + page * 64, PAGE_Y), clut = getClut(PAGE_X + 112, PAGE_Y + row);
	if (z < 2 || z > 4090) return;
	if (n == 3) {
		POLY_GT3 *p = (POLY_GT3 *)GsGetWorkBase();
		setPolyGT3(p); setSemiTrans(p, blend >= 0);
		setXY3(p, v[0].vx, v[0].vy, v[1].vx, v[1].vy, v[2].vx, v[2].vy);
		setUV3(p, uv[0][0], uv[0][1], uv[1][0], uv[1][1], uv[2][0], uv[2][1]);
		setRGB0(p, c[0].r, c[0].g, c[0].b); setRGB1(p, c[1].r, c[1].g, c[1].b); setRGB2(p, c[2].r, c[2].g, c[2].b);
		p->tpage = tp; p->clut = clut;
		addPrim(&ACTIVE_ORDERING_TABLE->org[z], p);
		GsSetWorkBase((PACKET *)(p + 1));
	} else {
		POLY_GT4 *p = (POLY_GT4 *)GsGetWorkBase();
		setPolyGT4(p); setSemiTrans(p, blend >= 0);
		setXY4(p, v[0].vx, v[0].vy, v[1].vx, v[1].vy, v[2].vx, v[2].vy, v[3].vx, v[3].vy);
		setUV4(p, uv[0][0], uv[0][1], uv[1][0], uv[1][1], uv[2][0], uv[2][1], uv[3][0], uv[3][1]);
		setRGB0(p, c[0].r, c[0].g, c[0].b); setRGB1(p, c[1].r, c[1].g, c[1].b); setRGB2(p, c[2].r, c[2].g, c[2].b); setRGB3(p, c[3].r, c[3].g, c[3].b);
		p->tpage = tp; p->clut = clut;
		addPrim(&ACTIVE_ORDERING_TABLE->org[z], p);
		GsSetWorkBase((PACKET *)(p + 1));
	}
}
typedef struct { P3 o, d; float k; } Side;
static P3 placed(const Side *s, float x, float y, float z)
{
	x *= s->k; y *= s->k; z *= -s->k;
	return v3(s->o.x - s->d.z * x + s->d.x * z, s->o.y + y, s->o.z + s->d.x * x + s->d.z * z);
}
static P3 turned(const float *m, float x, float y, float z)
{
	return v3(m[0] * x + m[1] * y + m[2] * z, m[3] * x + m[4] * y + m[5] * z, m[6] * x + m[7] * y + m[8] * z);
}
/* X, then Y, then Z, 4096 to a turn */
static void rotation(float *m, int x, int y, int z)
{
	const float q = 6.2831853f / 4096;
	float a = cosf(x * q), b = sinf(x * q), c = cosf(y * q), d = sinf(y * q), e = cosf(z * q), f = sinf(z * q);
	m[0] = c * e; m[1] = -c * f; m[2] = d; m[3] = a * f + b * d * e; m[4] = a * e - b * d * f; m[5] = -b * c;
	m[6] = b * f - a * d * e; m[7] = b * e + a * d * f; m[8] = a * c;
}
/* a fish swims: its body bends from side to side, more and more up to the tail (+z), which goes from -200 to 200 */
static P3 bent(const uint8_t *t, int what, int frame, float speed)
{
	float x = h16(t), z = h16(t + 4), s = clamp01((z + 160) / 360), a = frame * speed + what * 1.7f;
	if (show.s->stiff) return v3(x, h16(t + 2), z);
	return v3(x + 75 * s * s * sinf(a - 2.2f * s) - 10 * (1 - s) * sinf(a), h16(t + 2), z);
}
static void piece(int what, const P3 *corner, int b)               /* `corner`: of all its triangles, in the world */
{
	const uint8_t *t = show.s->piece[what] + 4;
	int n = (int)h32(show.s->piece[what]), j;
	for (; n--; t += 36, corner += 3) {
		DVECTOR p[3];
		Col c[3];
		uint8_t uv[3][2];
		int z = 0, near = 0;
		for (j = 0; j < 3; j++) {
			int e = project(corner[j], &p[j]);
			if (e < 8) near = 1;
			z += e;
			uv[j][0] = t[18 + j * 2]; uv[j][1] = t[19 + j * 2];
			c[j].r = t[26 + j * 3] * b / 256; c[j].g = t[27 + j * 3] * b / 256; c[j].b = t[28 + j * 3] * b / 256;
		}
		/* only the side that faces the camera */
		if (near || (p[1].vx - p[0].vx) * (p[2].vy - p[0].vy) - (p[1].vy - p[0].vy) * (p[2].vx - p[0].vx) >= 0) continue;
		textured(p, uv, c, 3, t[24], t[25], t[35] ? t[35] - 1 : -1, z / 3);
	}
}
static P3 corners[PIECE_MAX * 3];
/* out of the water and straight into the target, in an arc (a stiff one without it). v: place, size, where it hits (from the middle of the target), how much of
 * the way is done, where it was looking at, and for what it draws behind it how long this is and where it begins */
static void leaping(int what, const int *v, const Side *side, int frame, int light)
{
	const uint8_t *t = show.s->piece[what] + 4;
	const DigimonPara *size = &DIGIMON_DATA[fx.dst->type];
	P3 d = side[0].d, a = placed(&side[0], v[0], v[1], v[2]), to = side[1].o, go, x, y, z, at;
	float u = v[6] / 4096.0f, k = v[3] / 4096.0f * side[0].k, turn = clamp01(u * 5), l, high, gone;
	int n = (int)h32(show.s->piece[what]) * 3, i;
	to = v3(to.x - d.z * v[4] - d.x * size->radius * 0.5f, to.y - size->height / 2 + v[5], to.z + d.x * v[4] - d.z * size->radius * 0.5f);
	go = v3(to.x - a.x, to.y - a.y, to.z - a.z);
	high = show.s->stiff ? 0 : 0.3f * hypotf(go.x, go.z);
	at = v3(a.x + go.x * u, a.y + go.y * u - 4 * high * u * (1 - u), a.z + go.z * u);
	go.y -= 4 * high * (1 - 2 * u);
	l = sqrtf(go.x * go.x + go.y * go.y + go.z * go.z);
	if (l < 1) return;
	gone = l * u;                                                  /* nothing is drawn behind the place it left from */
	x = v3(-d.z * v[7] - d.x * v[9], v[8], d.x * v[7] - d.z * v[9]);
	go = v3(x.x / 4096 * (1 - turn) + go.x / l * turn, x.y / 4096 * (1 - turn) + go.y / l * turn, x.z / 4096 * (1 - turn) + go.z / l * turn);
	l = sqrtf(go.x * go.x + go.y * go.y + go.z * go.z);
	z = v3(-go.x / l, -go.y / l, -go.z / l);                       /* the head is at -z */
	if ((l = hypotf(z.x, z.z)) < 0.01f) return;
	x = v3(z.z / l, 0, -z.x / l);
	y = v3(z.y * x.z - z.z * x.y, z.z * x.x - z.x * x.z, z.x * x.y - z.y * x.x);
	for (i = 0; i < n; i++) {
		P3 p = bent(t + i / 3 * 36 + i % 3 * 6, what, frame, 0.55f);
		if (v[10]) p.z = p.z * v[10] / 4096.0f + v[11];
		p.x *= k; p.y *= k; p.z *= k;
		if (v[10] && p.z > gone) p.z = gone;
		corners[i] = v3(at.x + x.x * p.x + y.x * p.y + z.x * p.z, at.y + x.y * p.x + y.y * p.y + z.y * p.z, at.z + x.z * p.x + y.z * p.y + z.z * p.z);
	}
	piece(what, corners, light);
}
static void scene_item(const uint8_t *q, const Side *side, int frame)
{
	const struct Scene *s = show.s;
	const Side *w = &side[q[0] >> 4 & 1];
	int kind = q[0] & 15, face = q[0] >> 5 & 1, b = h16(q + 2), v[12], i, j;
	float m[9];
	for (i = 0; i < 12; i++) v[i] = h16(q + 4 + i * 2);
	if (kind == 3) { leaping(q[1], v, side, frame, b); return; }
	if (kind == 2) {
		Col c = { v[6], v[7], v[8] };
		streak(placed(w, v[0], v[1], v[2]), placed(w, v[3], v[4], v[5]), 3, dim(c, b / 256.0f), dim(c, b / 256.0f));
		return;
	}
	if (kind == 4) {
		const uint8_t *t = s->piece[q[1]] + 4;
		int n = (int)h32(s->piece[q[1]]) * 3;
		for (i = 0; i < 9; i++) m[i] = v[3 + i] / 4096.0f;
		for (i = 0; i < n; i++) {
			P3 a = bent(t + i / 3 * 36 + i % 3 * 6, q[1], frame, 0.22f);
			a = turned(m, a.x, a.y, a.z);
			corners[i] = placed(w, v[0] + a.x, v[1] + a.y + (s->stiff ? 0 : 5 * sinf(frame * 0.09f + q[1] * 2.1f)), v[2] + a.z);
		}
		piece(q[1], corners, b);
		return;
	}
	{
		P3 at = placed(w, v[0], v[1], v[2]);
		DVECTOR o, p[4];
		int z;
		float tall = 1, u = unit_at(at, &o, &z) * w->k * v[6] / 4096.0f, cs = cosf(v[5] * 6.2831853f / 4096), sn = sinf(v[5] * 6.2831853f / 4096);
		if (z < 8) return;
		rotation(m, v[3], v[4], v[5]);
		for (i = 0; i < 9; i++) m[i] *= v[6] / 4096.0f;
		if (s->stiff) tall = v[6] ? (float)v[7] / v[6] : 1;
		if (kind == 0) {
			const uint8_t *g = s->sprite + q[1] * 20;
			int half[2] = { h16(g + 8) * 2, h16(g + 10) * 2 }, light = h16(g + 14) * b / 256;
			Col c[4] = { { light, light, light }, { light, light, light }, { light, light, light }, { light, light, light } };
			uint8_t uv[4][2];
			for (i = 0; i < 4; i++) {
				float x = i & 1 ? half[0] : -half[0], y = (i & 2 ? half[1] : -half[1]) * tall;
				uv[i][0] = (uint8_t)h16(g + (i & 1) * 2); uv[i][1] = (uint8_t)h16(g + 4 + (i >> 1) * 2);
				if (face) { p[i].vx = (short)lroundf(o.vx + (x * cs - y * sn) * u); p[i].vy = (short)lroundf(o.vy + (x * sn + y * cs) * u); }
				else { P3 a = turned(m, x, y, 0); if (project(placed(w, v[0] + a.x, v[1] + a.y, v[2] + a.z), &p[i]) < 8) return; }
			}
			textured(p, uv, c, 4, h16(g + 18), h16(g + 16), h16(g + 12), z - 6);
		} else {
			const uint8_t *g = s->ring + q[1] * 26;
			int n = h16(g);
			Col c[3];
			for (i = 0; i < 3; i++) { Col k = { h16(g + 8 + i * 6), h16(g + 10 + i * 6), h16(g + 12 + i * 6) }; c[i] = dim(k, b / 256.0f); }
			for (i = 0; i < n; i++) for (j = 0; j < 2; j++) {
				float a0 = i * 6.2831853f / n, a1 = (i + 1) * 6.2831853f / n, r0 = h16(g + 2 + j * 2), r1 = h16(g + 4 + j * 2);
				float xy[4][2] = { { sinf(a0) * r0, cosf(a0) * r0 }, { sinf(a1) * r0, cosf(a1) * r0 }, { sinf(a0) * r1, cosf(a0) * r1 }, { sinf(a1) * r1, cosf(a1) * r1 } };
				Col k[4] = { c[j], c[j], c[j + 1], c[j + 1] };
				int e, zs = 0;
				for (e = 0; e < 4; e++) xy[e][1] *= tall;
				if (face && tall != 1) for (e = 0; e < 4; e++) { float x = xy[e][0], y = xy[e][1]; xy[e][0] = x * cs - y * sn; xy[e][1] = x * sn + y * cs; }
				for (e = 0; e < 4; e++) {
					if (face) { p[e].vx = (short)lroundf(o.vx + xy[e][0] * u); p[e].vy = (short)lroundf(o.vy + xy[e][1] * u); zs += z; }
					else { P3 a = turned(m, xy[e][0], xy[e][1], 0); int l = project(placed(w, v[0] + a.x, v[1] + a.y - 4, v[2] + a.z), &p[e]); if (l < 8) break; zs += l; }
				}
				if (e == 4) quad2(p, k, zs / 4 + (face ? -8 : 20));   /* the ones on the ground go behind what stands on them */
			}
		}
	}
}
static void draw_scene(float t, float after)
{
	const struct Scene *s = show.s;
	int f, n;
	Side side[2];
	const uint8_t *q;
	if (!s || (f = scene_at(t, after)) < 0 || f >= s->frames) return;
	side[0].o = v3((float)fx.src->posData->location.vx, (float)fx.src->posData->location.vy, (float)fx.src->posData->location.vz);
	side[0].d = fx.dir; side[0].k = SCENE_SCALE;
	side[1].o = after < 0 ? v3((float)fx.dst->posData->location.vx, (float)fx.dst->posData->location.vy, (float)fx.dst->posData->location.vz)
		: v3(fx.target.x, fx.target.y + DIGIMON_DATA[fx.dst->type].height / 2, fx.target.z);
	side[1].d = v3(-fx.dir.x, 0, -fx.dir.z); side[1].k = SCENE_SCALE;
	q = s->frame[f];
	for (n = (int)h32(q), q += 4; n--; q += ITEM) scene_item(q, side, f);
}

static const Effect EFFECTS[] = {
	{ 0, 0, 0, 0, -1, -1, { -1, -1 }, NULL },
	{ 21, 3, 1, 14, 1, 2, { 29, 7 }, draw_headbutt },
	{ 44, 5, 0, 37, 1, 2, { 29, 7 }, draw_v_blast },
	{ 48, 2, 0, 39, 1, 2, { 29, 7 }, draw_wing_blade },
	{ 48, 2, 0, 39, 1, 2, { 29, 7 }, draw_shadow_wing },
	{ 48, 3, 0, 39, 1, 2, { 29, 7 }, draw_horn_buster },
	{ 46, 3, 0, 22, 1, 2, { 29, 7 }, draw_howl },
	{ 39, 5, 1, 32, 1, 2, { 29, 7 }, draw_neko_punch },
	{ 49, 8, 0, 40, 1, 2, { 29, 7 }, draw_light_bow },
	{ 80, 3, 0, 24, -1, -1, { -1, -1 }, draw_scene },
	{ 59, 1, 0, 50, -1, -1, { -1, -1 }, draw_scene },
};
#define NUM_EFFECTS ((int)(sizeof EFFECTS / sizeof EFFECTS[0]))

/* ---- life of the effect ---- */
static int entity_index(Entity *e)
{
	int i;
	for (i = 1; i < 10; i++) if (e && ENTITY_TABLE[i] == e) return i;
	return 0;
}
static void finish(void) { scene_end(); removeObject(OBJ_FINISHER, 0); fx.src = NULL; }

/* from the leap to the hit the attacker flies up to the target, whatever the distance it started from */
static void leap(Entity *e, Entity *to, int left)
{
	float dx = (float)(to->posData->location.vx - e->posData->location.vx), dz = (float)(to->posData->location.vz - e->posData->location.vz);
	float l = hypotf(dx, dz), go = l - 0.75f * (float)(DIGIMON_DATA[e->type].radius + DIGIMON_DATA[to->type].radius);
	if (go <= 0 || left < 1) return;
	go /= (float)left;
	e->posData->location.vx += (int)lroundf(dx / l * go); e->posData->location.vz += (int)lroundf(dz / l * go);
	e->anim.locX = e->posData->location.vx << 15; e->anim.locZ = e->posData->location.vz << 15;
}
static void tick(int32_t id)
{
	int s = entity_index(fx.src), v = entity_index(fx.dst);
	(void)id;
	if (!s || !v) { finish(); return; }
	if (fx.hit) {
		if (++fx.after >= scene_after()) finish();
		else if (show.s) scene_sounds(0, (float)fx.after);
		return;
	}
	if (fx.src->anim.animId != fx.anim) { finish(); return; }    /* interrupted before the hit */
	if (show.s) scene_sounds((float)fx.src->anim.animFrame, -1);
	if (fx.src->anim.animFrame == 2 && fx.e->sound_start >= 0) playSound(8, fx.e->sound_start);
	if (fx.src->anim.animFrame == fx.e->leap_frame && fx.e->sound_leap >= 0) playSound(8, fx.e->sound_leap);
	if (fx.e->melee && fx.src->anim.animFrame > fx.e->leap_frame) leap(fx.src, fx.dst, fx.e->hit_frame - fx.src->anim.animFrame + 1);
	if (fx.src->anim.animFrame >= fx.e->hit_frame) {
		DigimonEntity *d = (DigimonEntity *)fx.dst;
		SVECTOR p;
		int i;
		fx.target = v3((float)fx.dst->posData->location.vx, (float)(fx.dst->posData->location.vy - DIGIMON_DATA[fx.dst->type].height / 2), (float)fx.dst->posData->location.vz);
		p.vx = (short)fx.target.x; p.vy = (short)fx.target.y; p.vz = (short)fx.target.z;
		for (i = 0; i < 2; i++) if (fx.e->sound_hit[i] >= 0) playSound(8, fx.e->sound_hit[i]);
		if (d->stats.current.isHit == 0) {
			d->stats.current.isHit = 1;
			addAttackObject(v, 1, &p, fx.slot, 0, s);
		}
		fx.hit = 1; fx.after = 0;
	}
}
static void render(int32_t id)
{
	/* at 60 fps the characters are drawn at 1/3, 2/3 and 3/3 of the tick; tween.c does it by itself */
	extern int dw_tween_on;
	float back = MOD_FPS_MODE == 2 && !dw_tween_on ? (2 - MOD_RENDER_PASS) / 3.0f : 0;
	(void)id;
	if (!fx.src || !entity_index(fx.src) || !entity_index(fx.dst)) return;
	fx.e->draw((float)fx.src->anim.animFrame - back, fx.hit ? (fx.after - back > 0 ? fx.after - back : 0) : -1);
}

int32_t dwOwnFinisherSlot(int32_t id)
{
	id -= 0x100 + NUM_MOVES_ORIG;
	return id >= 0 && id < NUM_DIGIMON_NEW && own[id].effect ? SLOT + id : 0;
}
/* `touching` = the two radii added */
int32_t dwMeleeReach(int32_t move, int32_t touching)
{
	int k = move - NUM_MOVES_ORIG;
	return k >= 0 && k < NUM_DIGIMON_NEW && MOVE_DATA[move].range == 1 && own[k].reach > touching ? own[k].reach : touching;
}
int32_t dwStartOwnFinisher(int32_t slot)
{
	int k = slot - SLOT;
	float dx, dz, l;
	if (k < 0 || k >= NUM_DIGIMON_NEW || !own[k].effect) return 0;
	if (fx.src) finish();
	fx.src = &BATTLE_ATTACKING_DIGIMON->entity;
	fx.dst = &BATTLE_TARGETED_DIGIMON->entity;
	if (!entity_index(fx.src) || !entity_index(fx.dst)) { fx.src = NULL; return 1; }
	fx.slot = slot; fx.e = &EFFECTS[own[k].effect]; fx.anim = fx.src->anim.animId; fx.hit = fx.after = 0;
	dx = (float)(fx.dst->posData->location.vx - fx.src->posData->location.vx);
	dz = (float)(fx.dst->posData->location.vz - fx.src->posData->location.vz);
	l = hypotf(dx, dz);
	fx.dir = l > 1 ? v3(dx / l, 0, dz / l) : v3(0, 0, -1);
	scene_start(k);
	addObject(OBJ_FINISHER, 0, (void *)tick, (void *)render);
	fprintf(stderr, "[finisher] %s, from %d\n", own[k].name, (int)l);
	return 1;
}

/* the game keeps the attacker around this distance, squared; 0 = until they touch */
static void reach(int k)
{
	Move *m = &MOVE_DATA[NUM_MOVES_ORIG + k];
	m->distance = m->range == 1 ? 0 : own[k].reach ? own[k].reach * own[k].reach : 360000;
}
/* a line of digimon.txt; 1 = it was for this file */
int dw_finisher_key(int type, const char *key, const char *text, const int *v, int n)
{
	int k = type - NUM_DIGIMON_ORIG;
	Move *m = &MOVE_DATA[NUM_MOVES_ORIG + k];
	if (!strcmp(key, "finisher")) { strncpy(own[k].name, text, sizeof own[k].name - 1); return 1; }
	if (!strcmp(key, "finisher_effect")) { own[k].effect = (uint8_t)(n > 0 && v[0] > 0 && v[0] < NUM_EFFECTS ? v[0] : 0); return 1; }
	if (!strcmp(key, "finisher_reach")) { own[k].reach = (int16_t)(n > 0 && v[0] > 0 && v[0] <= 2000 ? v[0] : 0); reach(k); return 1; }
	if (!strcmp(key, "finisher_power") && n >= 3) {
		m->power = (int16_t)(v[0] < 0 ? 0 : v[0] > 999 ? 999 : v[0]);
		m->range = (uint8_t)(v[1] < 1 || v[1] > 3 ? 1 : v[1]);
		m->special = (uint8_t)(v[2] < 0 || v[2] > 6 ? 0 : v[2]);
		reach(k);
		m->mpCost = 40; m->iframes = 1; m->accuracy = 100;
		return 1;
	}
	return 0;
}
/* the move that 200 stands for in `moves`; 0xff = the file does not describe it */
int dw_own_finisher(int type)
{
	int k = type - NUM_DIGIMON_ORIG;
	return own[k].effect && own[k].name[0] && MOVE_DATA[NUM_MOVES_ORIG + k].mpCost ? NUM_MOVES_ORIG + k : 0xff;
}
