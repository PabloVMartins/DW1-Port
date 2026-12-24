/* Expanded evolutions (option "expanded", see evolution_tree.h).
 *
 * The disc has 49 Digimon with a full set of battle animations that the original game only uses as
 * opponents. Everything they need to be partners is here: level, raising data, requirements,
 * stat gains and the evolution links. The numbers are the port's own; hunger, sleep, sounds and
 * the like come from the partner in `care`. The missing animations are in care_anims.c.
 *
 * Only links and levels depend on the option. A save whose partner is one of these Digimon also
 * opens with it off.
 *
 * Compiled with the decomp (see tools/build_game.sh). */
#include <string.h>
#include <stdlib.h>
#include <dw/types.h>
#include <dw/ids.h>
#include <dw/params.h>
#include <dw/entity.h>
#include <dw/partner.h>
#include <dw/evl.h>
#include "evolution_tree.h"

extern int8_t ITEM_TAKE_DISTANCE[];          /* by type - 1 */
extern uint8_t DIGIMON_VLALL_SOUND_ID[];
extern int8_t TRN_TRAINING_ANIM_IDS[][2], TRN2_TRAINING_ANIM_IDS[][2];
extern uint8_t STD_INTRO_DIGIMON_NAMES[][14], VS__INTRO_DIGIMON_NAMES[][14];
extern uint8_t STD_DIGIMON_SPRITE_CLUT[], STD_BRACKET_PROJECTILE_ICONS[];

int dw_expanded;

#define X (-1)
#define ROOKIE(hp, mp, of, de, sp, br, weight) { X, hp, mp, of, de, sp, br, 0, weight, X, X, 0, X, 0 }
/* care >= 0: at most that many mistakes; care < 0: at least that many */
#define CARE(c) ((c) < 0 ? -(c) : (c))
#define REQ(hp, mp, of, de, sp, br, care, weight, disc, happy, battles, techs) \
	{ X, hp, mp, of, de, sp, br, CARE(care), weight, disc, happy, battles, techs, (care) < 0 ? 0 : 0x10 }

typedef struct {
	uint8_t type, donor, care, level;
	EvoRequirements req;                 /* HP and MP divided by 10 */
	int16_t gains[6];                    /* hp, mp, offense, defense, speed, brains */
} NewPartner;

/* An In-Training Digimon weighs 10 and the Rookies of the original game ask for 10 to 20. The new
 * ones ask for more (21 to 31) or less (up to 9), and the highest stat chooses among them. */
static const NewPartner NEW[] = {
	/* Rookie */
	{  68,  3, 17, 3, ROOKIE(1, X, X, 1, X, X, 26), {  700,  400,  45,  70,  35,  40 } }, /* Gotsumon */
	{  71,  3,  3, 3, ROOKIE(X, 1, X, X, 1, X, 26), {  700,  600,  60,  45,  50,  45 } }, /* SnowAgumon */
	{  74, 32, 32, 3, ROOKIE(1, X, 1, X, 1, X,  4), {  600,  800,  50,  45,  40,  55 } }, /* Dokunemon */
	{  80, 34,  3, 3, ROOKIE(1, X, 1, X, X, X, 26), {  900,  400,  80,  50,  45,  30 } }, /* Goburimon */
	{  82, 17, 17, 3, ROOKIE(X, X, 1, X, 1, X, 26), {  600,  600,  65,  40,  65,  40 } }, /* Psychemon */
	{  83,  4,  4, 3, ROOKIE(X, 1, X, 1, X, 1,  4), {  700,  800,  45,  55,  40,  60 } }, /* ModokiBetamon */
	{  84,  3,  3, 3, ROOKIE(X, X, X, 1, X, 1, 26), {  800,  500,  55,  75,  40,  45 } }, /* ToyAgumon */
	{  86, 46, 46, 3, ROOKIE(X, X, 1, X, 1, 1, 26), {  500,  900,  50,  40,  50,  65 } }, /* Aruraumon */
	{  93, 57, 57, 3, ROOKIE(1, 1, 1, 1, 1, 1,  4), {  600,  600,  55,  45,  65,  50 } }, /* Muchomon */
	{  96, 31, 31, 3, ROOKIE(X, X, 1, X, 1, 1, 26), {  500,  900,  50,  40,  65,  60 } }, /* Tsukaimon */
	{  97, 34,  3, 3, ROOKIE(1, X, 1, X, 1, X,  4), {  800,  700,  65,  45,  55,  45 } }, /* Sharmamon */
	{  98,  3,  3, 3, ROOKIE(X, 1, X, 1, X, 1,  4), {  800,  600,  50,  70,  40,  55 } }, /* ClearAgumon */
	{ 103, 34, 17, 3, ROOKIE(X, 1, X, X, X, 1, 26), {  800,  500,  70,  55,  50,  40 } }, /* SnowGoburimon */
	{ 109,  4,  4, 3, ROOKIE(1, 1, 1, 1, 1, 1,  4), {  600,  900,  40,  50,  50,  60 } }, /* Otamamon */
	{ 111, 19, 18, 3, ROOKIE(1, 1, X, 1, X, X, 26), {  700,  700,  45,  65,  45,  60 } }, /* Tentomon */

	/* Champion */
	/*                     hp   mp  off  def  spd  brn care  kg disc hap  bat tec */
	{  67, 19, 51, 4, REQ(  X, 100,   X,   X, 120,   X,   3, 15,   X,  X,  10, 25), { 1500, 1800, 140, 110, 230, 150 } }, /* Yanmamon */
	{  69,  5,  8, 4, REQ(  X,   X, 120,   X,   X, 100,   5, 25,   X,  X,  10, 28), { 1800, 1700, 210, 140, 130, 150 } }, /* Flarerizamon */
	{  72, 34, 34, 4, REQ(110,   X, 110,   X,   X,   X,  -3, 35,   X,  X,  15, 28), { 2300, 1100, 240, 170, 130, 100 } }, /* Hyogamon */
	{  73, 39, 39, 4, REQ(110, 110,   X,   X,   X,   X,  -8, 45,   X,  X,  X,  15), { 1500, 1500, 110, 150, 100, 100 } }, /* PlatinumSukamon */
	{  75, 33, 33, 4, REQ(  X,   X,   X,   X, 120, 100,   3, 25,  90,  X,  X,  28), { 1600, 1800, 150, 130, 220, 160 } }, /* ShimaUnimon */
	{  76, 40, 47, 4, REQ(  X,   X, 110, 110,   X,   X,   5, 40,   X,  X,  20, 35), { 2200, 1300, 230, 210, 100, 100 } }, /* Tankmon */
	{  77, 25, 25, 4, REQ(  X, 100, 100,   X,   X,   X,  -5, 15,   X,  X,  10, 20), { 1600, 1900, 180, 100, 130, 100 } }, /* RedVegimon */
	{  78, 52, 52, 4, REQ(120,   X,   X, 100,   X,   X,  -3, 30,   X, 50,   X, 25), { 2300, 1300, 170, 190, 130, 120 } }, /* JungleMojyamon */
	{  79, 38, 38, 4, REQ(  X,   X, 120, 100,   X,   X,   5, 40,   X,  X,  15, 28), { 2000, 1300, 220, 170, 110, 110 } }, /* NiseDrimogemon */
	{  81, 23, 23, 4, REQ(110,   X,   X, 120,   X,   X,   5, 35,   X, 50,   X, 25), { 2300, 1500, 150, 220, 100, 130 } }, /* MudFrigimon */
	{  85, 20, 20, 4, REQ(  X, 110,   X,   X, 110,   X,   1, 20,  90,  X,   X, 35), { 1600, 2100, 160, 140, 160, 240 } }, /* Piddomon */
	{  87, 11, 11, 4, REQ(  X, 100,   X,   X,   X, 100,  -8, 20,   X,  X,   X, 15), { 1500, 1700, 120, 110, 100, 130 } }, /* Geremon */
	{  89, 34, 34, 4, REQ(100,   X, 120,   X,   X,   X,  -5, 30,   X,  X,  20, 28), { 2300, 1200, 250, 150, 140, 100 } }, /* Fugamon */
	{  91, 35, 35, 4, REQ(  X,   X,   X, 120,   X, 110,   5, 40,   X,  X,  10, 28), { 2400, 1500, 140, 230, 100, 130 } }, /* MoriShellmon */
	{  92, 40, 47, 4, REQ(  X,   X,   X, 120,   X, 100,   3, 35,  90,  X,   X, 28), { 2000, 1500, 170, 230, 110, 160 } }, /* Guardromon */
	{  94,  3, 23, 4, REQ(  X,   X,   X, 120,   X,   X,   5, 30,   X,  X,  10, 25), { 2000, 1500, 170, 220, 110, 130 } }, /* Icemon */
	{  95, 50, 50, 4, REQ(  X,   X, 100,   X, 110,   X,  -3, 25,   X,  X,  15, 28), { 1700, 1600, 180, 130, 200, 130 } }, /* Akatorimon */
	{  99, 25, 25, 4, REQ(  X,   X,   X,   X,   X, 110,  -5, 10,   X,  X,   X, 20), { 1500, 2100, 130, 110, 120, 130 } }, /* Weedmon */
	{ 100,  6,  6, 4, REQ(  X, 110,   X,   X, 100, 110,  -3, 20,   X,  X,  20, 35), { 1700, 2000, 200, 140, 180, 220 } }, /* IceDevimon */
	{ 101,  5,  8, 4, REQ(  X,   X, 110,   X, 110,   X,  -3, 25,   X,  X,  20, 28), { 1800, 1600, 220, 130, 170, 120 } }, /* DarkRizamon */
	{ 102, 19, 51, 4, REQ(  X,   X, 100,   X, 120,   X,  -3, 15,   X,  X,  15, 25), { 1500, 1700, 180, 110, 230, 130 } }, /* SandYanmamon */
	{ 105, 22, 22, 4, REQ(  X,   X, 110,   X, 120,   X,  -5, 25,   X,  X,  20, 28), { 1700, 1600, 210, 130, 220, 120 } }, /* Gururumon */
	{ 106, 21, 21, 4, REQ(  X, 110,   X,   X, 120,   X,  -3, 20,   X,  X,  15, 28), { 1600, 1900, 180, 120, 230, 140 } }, /* Saberdramon */
	{ 107, 37, 37, 4, REQ(  X, 120,   X,   X,   X, 110,  -3, 10,   X,  X,   X, 28), { 1500, 2200, 140, 110, 150, 220 } }, /* Soulmon */
	{ 108, 23, 38, 4, REQ(  X,   X, 100, 120,   X,   X,  -3, 45,   X,  X,  15, 28), { 2300, 1100, 210, 230,  90, 100 } }, /* Rockmon */
	{ 110,  3,  4, 4, REQ(110, 110,   X,   X,   X,   X,   5, 25,   X, 50,   X, 28), { 1900, 2000, 140, 150, 130, 170 } }, /* Gekomon */

	/* Ultimate */
	{  66, 40, 40, 5, REQ(  X, 400,   X,   X, 350, 450, -10, 30,   X,  X,  40, 40), { 4000, 5500, 450, 400, 500, 600 } }, /* Myotismon */
	{  70, 14, 14, 5, REQ(450,   X, 450, 350,   X,   X, -10, 40,   X,  X,  50, 35), { 5000, 3500, 550, 500, 400, 400 } }, /* WaruMonzaemon */
	{  88, 47, 47, 5, REQ(450,   X, 400, 450,   X,   X,  10, 50,   X,  X,  30, 35), { 5500, 3500, 500, 600, 300, 400 } }, /* Vermilimon */
	{  90, 41, 41, 5, REQ(  X,   X, 400, 350, 400,   X,  10, 10,  95,  X,   X, 35), { 3500, 3500, 550, 450, 550, 450 } }, /* Tekkamon */
	{ 104,  9, 59, 5, REQ(  X, 450, 400,   X,   X, 400,   5, 25,   X,  X,  30, 40), { 4000, 5000, 550, 400, 450, 500 } }, /* BlueMeramon */
	{ 112, 61, 61, 5, REQ(400, 450,   X, 350,   X,   X, -10, 30,   X,  X,  35, 40), { 5000, 5000, 450, 500, 450, 450 } }, /* WaruSeadramon */
	{ 113,  3, 13, 5, REQ(400,   X, 400, 450,   X,   X,   5, 45,   X, 90,   X, 35), { 4500, 3500, 500, 600, 400, 400 } }, /* Meteormon */

	/* Mega */
	{ 115,  5, 12, 6, REQ(700, 600, 650, 650,   X, 450,  10, 65,  95,  X,  60, 45), { 8000, 7000, 850, 850, 600, 650 } }, /* Machinedramon */
};
/* Partners of the original game that are Megas with the option on. With it off they are as on the disc: Ultimates */
static const struct {
	uint8_t type;
	EvoRequirements req;
	int16_t gains[6];
} PROMOTED[] = {
	{ 59, REQ(  X, 650,   X,   X, 600, 700,   3, 30,  95,  X,   X, 45), { 6500, 8000, 650, 600, 850, 850 } }, /* Phoenixmon */
	{ 60, REQ(750,   X, 600, 700,   X,   X,   5, 55,   X,  X,  50, 45), { 8500, 6000, 750, 900, 650, 600 } }, /* HerculesKabuterimon */
	{ 65, REQ(600,   X, 700,   X, 600,   X,  10, 40,   X,  X,  60, 45), { 7500, 7500, 900, 750, 800, 650 } }, /* MetalEtemon */
};
enum { N_PROMOTED = sizeof PROMOTED / sizeof PROMOTED[0] };
static EvoRequirements disc_req[N_PROMOTED];
static EvoStatsGains disc_gains[N_PROMOTED];

enum { N_NEW = sizeof NEW / sizeof NEW[0], NEW_FIRST = 66, NEW_LAST = 115 };

static const uint8_t LINKS[][2] = {
	/* In-Training */
	{ 2, 71 }, { 2, 80 }, { 2, 84 }, { 2, 97 }, { 2, 98 },
	{ 16, 68 }, { 16, 82 }, { 16, 93 }, { 16, 103 },
	{ 30, 96 }, { 30, 109 }, { 30, 111 },
	{ 44, 74 }, { 44, 83 }, { 44, 86 }, { 44, 111 },
	/* new Rookies */
	{ 68, 92 }, { 68, 94 }, { 68, 108 }, { 68, 47 },
	{ 71, 72 }, { 71, 94 }, { 71, 105 }, { 71, 23 },
	{ 74, 67 }, { 74, 101 }, { 74, 107 }, { 74, 51 },
	{ 80, 69 }, { 80, 73 }, { 80, 89 }, { 80, 34 },
	{ 82, 75 }, { 82, 79 }, { 82, 105 }, { 82, 22 },
	{ 83, 91 }, { 83, 110 }, { 83, 10 }, { 83, 35 },
	{ 84, 76 }, { 84, 92 }, { 84, 5 }, { 84, 38 },
	{ 86, 77 }, { 86, 99 }, { 86, 25 }, { 86, 52 },
	{ 93, 95 }, { 93, 106 }, { 93, 21 }, { 93, 50 },
	{ 96, 85 }, { 96, 100 }, { 96, 107 }, { 96, 37 },
	{ 97, 69 }, { 97, 73 }, { 97, 78 }, { 97, 34 },
	{ 98, 76 }, { 98, 81 }, { 98, 8 }, { 98, 9 },
	{ 103, 72 }, { 103, 78 }, { 103, 89 }, { 103, 52 },
	{ 109, 87 }, { 109, 91 }, { 109, 110 }, { 109, 49 },
	{ 111, 67 }, { 111, 102 }, { 111, 19 }, { 111, 51 },
	/* new Champions from the original Rookies */
	{ 3, 69 }, { 3, 81 }, { 4, 91 }, { 4, 110 }, { 17, 79 }, { 17, 105 }, { 18, 75 }, { 18, 101 },
	{ 31, 85 }, { 31, 100 }, { 32, 67 }, { 32, 102 }, { 45, 95 }, { 45, 106 }, { 46, 77 }, { 46, 99 },
	{ 57, 72 }, { 57, 108 },
	/* new Champions */
	{ 67, 90 }, { 67, 55 }, { 69, 88 }, { 69, 104 }, { 72, 113 }, { 72, 40 }, { 73, 70 }, { 73, 42 },
	{ 75, 41 }, { 75, 40 }, { 76, 90 }, { 76, 27 }, { 77, 55 }, { 77, 88 }, { 78, 70 }, { 78, 13 },
	{ 79, 113 }, { 79, 27 }, { 81, 113 }, { 81, 13 }, { 85, 56 }, { 85, 40 }, { 87, 70 }, { 87, 42 },
	{ 89, 70 }, { 89, 40 }, { 91, 88 }, { 91, 61 }, { 92, 90 }, { 92, 40 }, { 94, 113 }, { 94, 27 },
	{ 95, 56 }, { 95, 55 }, { 99, 55 }, { 99, 56 }, { 100, 66 }, { 100, 26 }, { 101, 104 }, { 101, 26 },
	{ 102, 90 }, { 102, 54 }, { 105, 66 }, { 105, 26 }, { 106, 66 }, { 106, 55 }, { 107, 66 }, { 107, 56 },
	{ 108, 113 }, { 108, 13 }, { 110, 112 }, { 110, 61 },
	/* new Ultimates from the original Champions */
	{ 6, 66 }, { 37, 66 }, { 34, 70 }, { 52, 70 }, { 8, 88 }, { 47, 88 }, { 35, 88 }, { 36, 90 }, { 58, 90 },
	{ 9, 104 }, { 33, 104 }, { 7, 112 }, { 10, 112 }, { 38, 113 }, { 23, 113 },
	/* original Champions that led to a Digimon that is now a Mega */
	{ 19, 90 }, { 20, 56 }, { 21, 55 }, { 21, 56 }, { 50, 56 }, { 51, 27 },
	/* Mega */
	{ 55, 59 }, { 56, 59 }, { 41, 60 }, { 90, 60 }, { 27, 65 }, { 42, 65 },
	{ 12, 115 }, { 26, 115 }, { 27, 115 }, { 40, 115 }, { 54, 115 }, { 64, 115 }, { 90, 115 },
};
enum { N_LINKS = sizeof LINKS / sizeof LINKS[0] };

static const NewPartner *find(int type)
{
	int i;
	if (type < NEW_FIRST || type > NEW_LAST) return NULL;
	for (i = 0; i < N_NEW; i++) if (NEW[i].type == type) return &NEW[i];
	return NULL;
}
int dw_new_partner_donor(int type) { const NewPartner *p = find(type); return p ? p->donor : 0; }
/* WereGarurumon has a name, but no model */
int dw_is_partner_species(int type) { return type > 0 && type < NUM_DIGIMON && (type < NEW_FIRST || find(type)) && DIGIMON_DATA[type].boneCount > 0; }

/* The finisher: the disc gives it only to a few of them, the others learn their donor's.
 * It takes the place after the last move, so its animation (46 + place) comes from care_anims.c. */
static int finisher_place(int type)
{
	const uint8_t *m = DIGIMON_DATA[type].moves;
	int i;
	for (i = 0; i < 16; i++) if (m[i] >= 0x3a && m[i] < 0x71) return i;
	return -1;
}
static uint8_t borrowed[NEW_LAST + 1];       /* 1 + place of a borrowed finisher */

int dw_borrowed_finisher(int type, int *donor_place)
{
	if (type < 0 || type > NEW_LAST || !borrowed[type]) return -1;
	*donor_place = finisher_place(find(type)->donor);
	return borrowed[type] - 1;
}
static void borrow_finisher(const NewPartner *n)
{
	uint8_t *m = DIGIMON_DATA[n->type].moves;
	int i, d = finisher_place(n->donor);
	if (d < 0 || finisher_place(n->type) >= 0) return;
	for (i = 0; i < 16 && m[i] != 0xff; i++) ;
	if (i == 16) return;
	m[i] = DIGIMON_DATA[n->donor].moves[d];
	borrowed[n->type] = (uint8_t)(i + 1);
}

static uint8_t disc_level[NUM_DIGIMON];
static int16_t disc_radius, disc_height;     /* Machinedramon */
static uint8_t disc_type;
static int cur_partner;

/* size of a partner, for the evolution scene: DIGIMON_DATA has the size of the boss until Machinedramon is the partner */
int32_t dwPartnerRadius(int32_t type) { return type == 115 ? disc_radius * 5 / 8 : DIGIMON_DATA[type].radius; }
int32_t dwPartnerHeight(int32_t type) { return type == 115 ? disc_height * 3 / 4 : DIGIMON_DATA[type].height; }

static void set_gains(int type, const int16_t *v)
{
	EvoStatsGains *g = &EVOLUTION_STATS_GAINS[type];
	g->hp = v[0]; g->mp = v[1]; g->offense = v[2]; g->defense = v[3]; g->speed = v[4]; g->brains = v[5];
	g->targetDigimon = (int16_t)type;
}

/* levels, borrowed finishers: with the option on, or for the Digimon that is the partner now */
static void set_rows(void)
{
	int i;
	for (i = 0; i < N_NEW; i++) {
		int t = NEW[i].type, on = dw_expanded || t == cur_partner;
		DIGIMON_DATA[t].level = on ? NEW[i].level : disc_level[t];
		if (on) borrow_finisher(&NEW[i]);
		else if (borrowed[t]) { DIGIMON_DATA[t].moves[borrowed[t] - 1] = 0xff; borrowed[t] = 0; }
	}
	for (i = 0; i < N_PROMOTED; i++) {
		int t = PROMOTED[i].type;
		DIGIMON_DATA[t].level = dw_expanded ? 6 : disc_level[t];
		EVOLUTION_REQS[t] = dw_expanded ? PROMOTED[i].req : disc_req[i];
		if (dw_expanded) set_gains(t, PROMOTED[i].gains);
		else EVOLUTION_STATS_GAINS[t] = disc_gains[i];
	}
	/* the boss is too large for the paths of the maps: as the partner it is smaller */
	DIGIMON_DATA[115].radius = (int16_t)(cur_partner == 115 ? dwPartnerRadius(115) : disc_radius);
	DIGIMON_DATA[115].height = (int16_t)(cur_partner == 115 ? dwPartnerHeight(115) : disc_height);
	DIGIMON_DATA[115].type = cur_partner == 115 ? 3 : disc_type;   /* the boss has no type: Virus */
}
int32_t dwModelScale(int32_t type, int32_t entity_type)
{
	if (type == 0x71) return 0x1800;     /* Meteormon, as in the original */
	return type == 115 && entity_type == 3 ? 0xC00 : 0x1000;
}
void dw_partner_changed(int type)
{
	if (type == cur_partner) return;
	cur_partner = type;
	set_rows();
}

void dw_expanded_apply(int on)
{
	static int filled;
	int i, k;
	on = on != 0;
	if (filled && on == dw_expanded) return;
	if (!filled) {
		filled = 1;
		for (i = 0; i < NUM_DIGIMON; i++) disc_level[i] = DIGIMON_DATA[i].level;
		disc_radius = DIGIMON_DATA[115].radius; disc_height = DIGIMON_DATA[115].height; disc_type = DIGIMON_DATA[115].type;
		for (i = NUM_EVOLVING_DIGIMON - 1; i < NUM_DIGIMON; i++) memset(&EVOLUTION_PATHS[i], 0xff, sizeof EVOLUTION_PATHS[0]);
		for (i = NUM_EVOLVING_DIGIMON; i < NUM_DIGIMON; i++) {
			memset(&EVOLUTION_REQS[i], 0xff, sizeof EVOLUTION_REQS[0]);
			EVOLUTION_REQS[i].flags = 0;
		}
		for (i = 112; i <= NEW_LAST; i++) {
			memcpy(STD_INTRO_DIGIMON_NAMES[i], VS__INTRO_DIGIMON_NAMES[i], 14);
			STD_DIGIMON_SPRITE_CLUT[i] = STD_DIGIMON_SPRITE_CLUT[111];
		}
		for (i = 0; i < N_PROMOTED; i++) {
			disc_req[i] = EVOLUTION_REQS[PROMOTED[i].type];
			disc_gains[i] = EVOLUTION_STATS_GAINS[PROMOTED[i].type];
		}
		for (i = 0; i < N_NEW; i++) {
			const NewPartner *n = &NEW[i];
			int t = n->type, best = 3, h = t == 115 ? disc_height * 3 / 4 : DIGIMON_DATA[t].height;
			EVOLUTION_REQS[t] = n->req;
			set_gains(t, n->gains);
			RAISE_DATA[t] = RAISE_DATA[n->care];
			RAISE_DATA[t].defaultWeight = (uint8_t)(n->level == 3 ? 15 : n->req.weight);
			/* place in the status screen: as the partner of the closest height */
			for (k = 3; k <= 62; k++)
				if (DIGIMON_DATA[k].level >= 3 && abs(DIGIMON_DATA[k].height - h) < abs(DIGIMON_DATA[best].height - h)) best = k;
			RAISE_DATA[t].viewX = RAISE_DATA[best].viewX;
			RAISE_DATA[t].viewY = RAISE_DATA[best].viewY;
			RAISE_DATA[t].viewZ = RAISE_DATA[best].viewZ;
			ITEM_TAKE_DISTANCE[t - 1] = ITEM_TAKE_DISTANCE[n->donor - 1];
			DIGIMON_VLALL_SOUND_ID[t] = DIGIMON_VLALL_SOUND_ID[n->donor];
			TRN_TRAINING_ANIM_IDS[t][0] = TRN2_TRAINING_ANIM_IDS[t][0] = 0x2e;
			TRN_TRAINING_ANIM_IDS[t][1] = TRN2_TRAINING_ANIM_IDS[t][1] = 0xa;
			if (t >= 112) STD_BRACKET_PROJECTILE_ICONS[t] = STD_BRACKET_PROJECTILE_ICONS[n->donor];
		}
	}
	dw_expanded = on;
	set_rows();
}

/* ---- hooks called by the game (patch 0036) ---- */

/* what a partner can evolve into: the list of the original game, then the new links; ends in -1 */
DigimonId *dwEvolutionTargets(int32_t type)
{
	static DigimonId list[32];
	int i, n = 0;
	if (type > 0 && type < NUM_EVOLVING_DIGIMON)
		for (i = 0; i < 6; i++) {
			int to = EVOLUTION_PATHS[type - 1].to[i];
			/* with the option on, a Champion does not skip to a Digimon that became a Mega */
			if (to > 0 && !(dw_expanded && DIGIMON_DATA[to].level == 6 && DIGIMON_DATA[type].level < 5)) list[n++] = to;
		}
	if (dw_expanded)
		for (i = 0; i < N_LINKS && n < 31; i++) if (LINKS[i][0] == type) list[n++] = LINKS[i][1];
	list[n] = -1;
	return list;
}

/* flag "has been raised": 512 + type up to 62, as in the original. The flags after 574 are used by the
 * story, so the new partners have the free ones from 717 (717 to 766). The original game has none for
 * 63 to 65: they use 765 (nobody is 114) and the last two free ones */
int32_t dwRaisedTrigger(int32_t type)
{
	static const int16_t no_flag[3] = { 765, 797, 798 };
	if (type >= NUM_EVOLVING_DIGIMON && type < NEW_FIRST) return no_flag[type - NUM_EVOLVING_DIGIMON];
	if (type >= 0 && type < NUM_EVOLVING_DIGIMON) return TRIGGER_RAISED_BASE + type;
	return find(type) ? 717 + type - NEW_FIRST : -1;
}

/* The cups list who can enter by species. A new partner enters where the Digimon that stands for it does */
int32_t dwCupType(int32_t type)
{
	static const uint8_t by_level[7] = { 0, 0, 0, 3, 5, 12, 12 };
	const NewPartner *n = find(type);
	if (!n) return type;
	return DIGIMON_DATA[n->care].level == n->level ? n->care : by_level[n->level];
}
