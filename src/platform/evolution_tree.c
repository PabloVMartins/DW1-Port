/* Expanded evolutions (option "expanded", see evolution_tree.h).
 *
 * The disc has 49 Digimon with a full set of battle animations that the original game only uses as
 * opponents. 23 of them were chosen to be partners. Everything they need is here: level, raising data, requirements,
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
#include "new_digimon.h"
int32_t dwDigimonFigure(int32_t type);        /* new_digimon.c: `care` of a new species */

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
	{  80, 34,  3, 3, ROOKIE(1, X, 1, X, X, X, 26), {  900,  400,  80,  50,  45,  30 } }, /* Goburimon */
	{  84,  3,  3, 3, ROOKIE(X, X, X, 1, X, 1, 26), {  800,  500,  55,  75,  40,  45 } }, /* ToyAgumon */
	{  96, 31, 31, 3, ROOKIE(X, X, 1, X, 1, 1, 26), {  500,  900,  50,  40,  65,  60 } }, /* Tsukaimon */
	{ 109,  4,  4, 3, ROOKIE(1, 1, 1, 1, 1, 1,  4), {  600,  900,  40,  50,  50,  60 } }, /* Otamamon */
	{ 111, 19, 18, 3, ROOKIE(1, 1, X, 1, X, X, 26), {  700,  700,  45,  65,  45,  60 } }, /* Tentomon */

	/* Champion */
	/*                     hp   mp  off  def  spd  brn care  kg disc hap  bat tec */
	{  67, 19, 51, 4, REQ(  X, 100,   X,   X, 120,   X,   3, 15,   X,  X,  10, 25), { 1500, 1800, 140, 110, 230, 150 } }, /* Yanmamon */
	{  69,  5,  8, 4, REQ(  X,   X, 120,   X,   X, 100,   5, 25,   X,  X,  10, 28), { 1800, 1700, 210, 140, 130, 150 } }, /* Flarerizamon */
	{  76, 40, 47, 4, REQ(  X,   X, 110, 110,   X,   X,   5, 40,   X,  X,  20, 35), { 2200, 1300, 230, 210, 100, 100 } }, /* Tankmon */
	{  92, 40, 47, 4, REQ(  X,   X,   X, 120,   X, 100,   3, 35,  90,  X,   X, 28), { 2000, 1500, 170, 230, 110, 160 } }, /* Guardromon */
	{  94,  3, 23, 4, REQ(  X,   X,   X, 120,   X,   X,   5, 30,   X,  X,  10, 25), { 2000, 1500, 170, 220, 110, 130 } }, /* Icemon */
	{ 101,  5,  8, 4, REQ(  X,   X, 110,   X, 110,   X,  -3, 25,   X,  X,  20, 28), { 1800, 1600, 220, 130, 170, 120 } }, /* DarkRizamon */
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
/* Partners of the original game that change with the option on (level, requirements, gains): the last
 * three become Megas; Panjyamon, a Champion on the disc, is the Ultimate form of Leomon; Gigadramon had no requirements */
static const struct {
	uint8_t type, level;
	EvoRequirements req;
	int16_t gains[6];
} CHANGED[] = {
	{ 63, 5, REQ(400,   X, 450,   X, 400,   X,   3, 20,  95,  X,  40, 40), { 5000, 5000, 550, 450, 500, 500 } }, /* Panjyamon */
	{ 64, 5, REQ(400,   X, 500,   X, 400,   X,  -5, 55,   X,  X,  40, 35), { 6000, 5500, 650, 550, 550, 500 } }, /* Gigadramon */
	{ 59, 6, REQ(  X, 650,   X,   X, 600, 700,   3, 30,  95,  X,   X, 45), { 6500, 8000, 650, 600, 850, 850 } }, /* Phoenixmon */
	{ 60, 6, REQ(750,   X, 600, 700,   X,   X,   5, 55,   X,  X,  50, 45), { 8500, 6000, 750, 900, 650, 600 } }, /* HerculesKabuterimon */
	{ 65, 6, REQ(600,   X, 700,   X, 600,   X,  10, 40,   X,  X,  60, 45), { 7500, 7500, 900, 750, 800, 650 } }, /* MetalEtemon */
};
enum { N_CHANGED = sizeof CHANGED / sizeof CHANGED[0] };
static EvoRequirements disc_req[N_CHANGED];
static EvoStatsGains disc_gains[N_CHANGED];

enum { N_NEW = sizeof NEW / sizeof NEW[0], NEW_FIRST = 66, NEW_LAST = 115 };

static const uint8_t LINKS[][2] = {
	/* In-Training */
	{ 2, 80 }, { 2, 84 },
	{ 16, 68 },
	{ 30, 96 }, { 30, 109 }, { 30, 111 },
	{ 44, 111 },
	/* new Rookies */
	{ 68, 92 }, { 68, 94 }, { 68, 108 }, { 68, 47 },
	{ 80, 69 }, { 80, 34 }, { 80, 76 }, { 80, 101 },
	{ 84, 76 }, { 84, 92 }, { 84, 5 }, { 84, 38 },
	{ 96, 107 }, { 96, 37 }, { 96, 6 },
	{ 109, 110 }, { 109, 49 }, { 109, 10 },
	{ 111, 67 }, { 111, 19 }, { 111, 51 },
	/* new Champions from the original Rookies */
	{ 3, 69 }, { 4, 110 }, { 18, 101 }, { 17, 94 }, { 31, 107 },
	{ 32, 67 },
	{ 57, 108 },
	/* new Champions */
	{ 67, 90 }, { 67, 55 }, { 69, 88 }, { 69, 104 },
	{ 76, 90 }, { 76, 27 },
	{ 92, 90 }, { 92, 40 }, { 94, 113 }, { 94, 27 },
	{ 101, 104 }, { 101, 26 },
	{ 107, 66 }, { 107, 56 },
	{ 108, 113 }, { 108, 13 }, { 110, 112 }, { 110, 61 },
	/* new Ultimates from the original Champions */
	{ 6, 66 }, { 37, 66 }, { 34, 70 }, { 52, 70 }, { 8, 88 }, { 47, 88 }, { 35, 88 }, { 36, 90 }, { 58, 90 },
	{ 9, 104 }, { 33, 104 }, { 7, 112 }, { 10, 112 }, { 38, 113 }, { 23, 113 },
	/* the original game reached these two only with an item */
	{ 48, 63 }, { 7, 64 }, { 76, 64 }, { 101, 64 },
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
int dw_new_partner_donor(int type)
{
	const NewPartner *p = find(type);
	const int8_t *map;
	return p ? p->donor : dw_new_species_body(type, &map);
}
/* WereGarurumon has a name, but no model */
int dw_is_partner_species(int type) { return type > 0 && type < NUM_DIGIMON && (type < NEW_FIRST || find(type) || (dw_expanded && dw_new_species(type))) && DIGIMON_DATA[type].boneCount > 0; }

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
	for (i = 0; i < N_CHANGED; i++) {
		int t = CHANGED[i].type;
		DIGIMON_DATA[t].level = dw_expanded ? CHANGED[i].level : disc_level[t];
		EVOLUTION_REQS[t] = dw_expanded ? CHANGED[i].req : disc_req[i];
		if (dw_expanded) set_gains(t, CHANGED[i].gains);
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
	if (find(type) || dw_new_species(type)) dw_portrait_place(type, &RAISE_DATA[type].viewX, &RAISE_DATA[type].viewY, &RAISE_DATA[type].viewZ);
	set_rows();
}

void dw_expanded_apply(int on)
{
	static int filled;
	int i;
	on = on != 0;
	if (filled && on == dw_expanded) return;
	if (!filled) {
		filled = 1;
		for (i = 0; i < NUM_DIGIMON; i++) disc_level[i] = DIGIMON_DATA[i].level;
		disc_radius = DIGIMON_DATA[115].radius; disc_height = DIGIMON_DATA[115].height; disc_type = DIGIMON_DATA[115].type;
		/* only the rows of the disc: the new species (new_digimon.c) have already written theirs */
		for (i = NUM_EVOLVING_DIGIMON - 1; i < NUM_DIGIMON_ORIG - 1; i++) memset(&EVOLUTION_PATHS[i], 0xff, sizeof EVOLUTION_PATHS[0]);
		for (i = NUM_EVOLVING_DIGIMON; i < NUM_DIGIMON_ORIG; i++) {
			memset(&EVOLUTION_REQS[i], 0xff, sizeof EVOLUTION_REQS[0]);
			EVOLUTION_REQS[i].flags = 0;
		}
		for (i = 112; i <= NEW_LAST; i++) {
			memcpy(STD_INTRO_DIGIMON_NAMES[i], VS__INTRO_DIGIMON_NAMES[i], 14);
			STD_DIGIMON_SPRITE_CLUT[i] = STD_DIGIMON_SPRITE_CLUT[111];
		}
		for (i = 0; i < N_CHANGED; i++) {
			disc_req[i] = EVOLUTION_REQS[CHANGED[i].type];
			disc_gains[i] = EVOLUTION_STATS_GAINS[CHANGED[i].type];
		}
		for (i = 0; i < N_NEW; i++) {
			const NewPartner *n = &NEW[i];
			int t = n->type;
			EVOLUTION_REQS[t] = n->req;
			set_gains(t, n->gains);
			RAISE_DATA[t] = RAISE_DATA[n->care];
			RAISE_DATA[t].defaultWeight = (uint8_t)(n->level == 3 ? 15 : n->req.weight);
			ITEM_TAKE_DISTANCE[t - 1] = ITEM_TAKE_DISTANCE[n->donor - 1];
			/* cries of the daily life: Myotismon moves as Andromon, but it is no machine (Devimon's); Icemon and
			 * Meteormon move as Agumon (Frigimon's) */
			DIGIMON_VLALL_SOUND_ID[t] = DIGIMON_VLALL_SOUND_ID[t == 66 ? 6 : t == 94 || t == 113 ? 23 : n->donor];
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
	if (dw_expanded)
		for (i = 1; i < NUM_DIGIMON && n < 31; i++) if (dw_new_species_link(type, i)) list[n++] = (DigimonId)i;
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
	if (type >= NUM_DIGIMON_ORIG && type < NUM_DIGIMON) return type - NUM_DIGIMON_ORIG < 30 ? 767 + type - NUM_DIGIMON_ORIG : -1;
	return find(type) ? 717 + type - NEW_FIRST : -1;
}

/* The cups list who can enter by species. A new partner enters where the Digimon that stands for it does; a Fresh or
 * In-Training one enters nowhere, as in the original. The species from the folders (180..) borrow `care` of their
 * level; the Ultimates often borrow only its numbers, so the original Digimon they evolve into comes first
 * (AtlurKabuterimon enters where HerculesKabuterimon does). CUPS has the cups
 * where that does not suit the species */
int32_t dwCupType(int32_t type, int32_t cup)
{
	static const uint8_t by_level[7] = { 0, 0, 0, 3, 5, 12, 12 };
	static const struct { uint8_t type, cup, stands; } CUPS[] = {   /* stands: a species of the list of that cup; 0 = does not enter */
		{ 182, 16,  0 },                     /* AeroVeedramon: not the Metallic Cup */
		{ 189, 19,  0 }, { 189, 20, 48 },    /* Salamon: the Animal Cup, not the Wing Cup */
		{ 190, 21,  0 },                     /* Tailmon: not the Human Cup */
		{ 191, 21, 20 },                     /* Angewomon: the Human Cup, as Angemon */
	};
	const NewPartner *n = find(type);
	int care, level, to;
	for (to = 0; to < (int)(sizeof CUPS / sizeof CUPS[0]); to++) if (CUPS[to].type == type && CUPS[to].cup == cup) return CUPS[to].stands;
	if (n) { care = n->care; level = n->level; }
	else if (dw_new_species(type)) {
		care = dwDigimonFigure(type); level = DIGIMON_DATA[type].level;
		if (level < 3) return 0;
		if (level >= 5)
			for (to = 3; to < NEW_FIRST; to++) if (to != 62 && dw_new_species_link(type, to)) return to;   /* 62 = WereGarurumon: in no cup */
	} else return type;
	return DIGIMON_DATA[care].level == level ? care : by_level[level];
}

/* The opponents of a cup come from a list of species of the disc, among the ones that live in the city. Nobody recruits the species
 * from the folders, so they are always there: in the cups they could enter, if at least a tenth of the list has their level (grade
 * D has only Rookies, grade A a single one). An empty list is everybody. Adds them to `pool`, returns how many it has */
int dw_cup_only;     /* for the scenarios: 1 = only the new species, or the number of one */
int32_t dwCupRivals(uint8_t *pool, int32_t count, int32_t cup)
{
	extern uint8_t *getCupDataJumpTable(uint8_t section, uint8_t id);
	extern uint8_t *getCupDataJumpTableEntry(uint8_t *scriptPtr, uint8_t id);
	const uint8_t *data = getCupDataJumpTable(10, (uint8_t)cup), *p;
	int t, n = count;
	if (!dw_expanded) return count;
	if (dw_cup_only) n = 0;
	for (t = NUM_DIGIMON_ORIG; t < NUM_DIGIMON; t++) {
		int stands, enters = 0, all = 0, same = 0;
		if (!dw_new_species(t) || (dw_cup_only > 1 && t != dw_cup_only) || (stands = dwCupType(t, cup)) <= 0) continue;
		for (p = getCupDataJumpTableEntry((uint8_t *)data, 3) + 2; *p < 0xfe; p++) enters |= *p == stands;
		for (p = getCupDataJumpTableEntry((uint8_t *)data, 4) + 2; *p < 0xfe; p++) { all++; same += DIGIMON_DATA[*p].level == DIGIMON_DATA[t].level; }
		if (enters && same * 10 >= all) pool[n++] = (uint8_t)t;
	}
	return n > 0 ? n : count;
}
