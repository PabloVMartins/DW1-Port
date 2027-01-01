/* Test/cheat panel, game side: reads and changes the partner, time, items and maps.
 * Compiled with the decomp (see tools/build_game.sh) and UTF-8 literals. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dw/types.h>
#include <dw/ids.h>
#include <dw/params.h>
#include <dw/entity.h>
#include <dw/item.h>
#include <dw/clock.h>
#include <dw/map.h>
#include <dw/script.h>
#include <dw/partner.h>
#include <dw/tamer.h>
#include <dw/combat.h>
#include <dw/world_object.h>
#include <dw/ui.h>
#include "test_panel.h"
#include "evolution_tree.h"
#include "recording.h"
#include "../gpu/gpu.h"

extern int8_t GAME_STATE;
extern int8_t PARTNER_STATE;
extern int16_t EVOLUTION_TARGET;
extern ScreenId TARGET_MAP;
extern uint8_t CURRENT_EXIT;
extern uint8_t PREVIOUS_EXIT;
extern char *MAP_NAME_PTR[];
extern char *MOVE_NAMES[];
extern Entity *ENTITY_TABLE[];
void unsetCameraFollowPlayer(void);
void tamerSetState(int32_t state);
int32_t hasMove(int32_t move);
void learnMove(int32_t move);
void readMapTFS(int32_t map);

int dwc_en;
int dwc_open;

#define S(pt, en) (dwc_en ? (en) : (pt))

static char status[160];
static int sel_digi = 3, sel_move, sel_map = 1, sel_exit, sel_item, sel_qty = 1, sel_trig = 1;

const char *dwc_status(void) { return status; }
static void say(const char *m) { snprintf(status, sizeof status, "%s", m); }

enum { G_DIGI, G_EVO, G_TELE, G_ITEM, G_N };
static const char *gnames[2][G_N] = {
	{ "Digimon", "Evolução e técnicas", "Teleporte e tempo", "Itens e dinheiro" },
	{ "Digimon", "Evolution and moves", "Teleport and time", "Items and money" } };

int dw_game_running;   /* patch 0035: a game was started or loaded (not the title, its demo or the naming scene) */
int dwc_ngroups(void) { return dw_game_running ? G_N : 0; }
const char *dwc_group_name(int g) { return gnames[dwc_en ? 1 : 0][g]; }

/* the game's own strings are padded/centered with spaces */
static void trim(char *dst, int n, const char *src)
{
	int a = 0, b = (int)strlen(src);
	while (src[a] == ' ') a++;
	while (b > a && (src[b - 1] == ' ' || (unsigned char)src[b - 1] < 32)) b--;
	if (b - a >= n) b = a + n - 1;
	memcpy(dst, src + a, (size_t)(b - a));
	dst[b - a] = 0;
}

static int map_ok(int id)
{
	/* two entries of the list have no file on the disc: loading them crashes */
	if (id >= 0 && id < NUM_SCREENS && (!strcmp(MAP_ENTRIES[id].filename, "YAKA01") || !strcmp(MAP_ENTRIES[id].filename, "YAKA21"))) return 0;
	return id >= 0 && id < NUM_SCREENS && MAP_ENTRIES[id].filename[0] >= 'A' &&
	       MAP_ENTRIES[id].loadingName >= 0 && MAP_ENTRIES[id].loadingName < 70;
}
/* only the forms that can be a partner: the others (NPCs, WereGarurumon) have no model or no animations */
static int digi_ok(int id) { return id > 0 && (id < NUM_PARTNER_DIGIMON || dw_new_partner_donor(id) || id >= NUM_DIGIMON_ORIG) && id < NUM_DIGIMON && DIGIMON_DATA[id].boneCount > 0 && DIGIMON_NAME(id) && DIGIMON_NAME(id)[0] > ' '; }
static int move_ok(int id) { return id >= 0 && id < 64 && id < NUM_MOVE_NAMES && MOVE_NAMES[id] && MOVE_NAMES[id][0] > ' '; }
static int item_ok(int id) { return id >= 0 && id < NUM_ITEMS && ITEM_PARA[id].name[0] > ' '; }

/* steps to the next valid entry */
static int cycle(int v, int dir, int n, int (*ok)(int))
{
	int k;
	for (k = 0; k < n; k++) {
		v += dir;
		if (v < 0) v = n - 1;
		if (v >= n) v = 0;
		if (ok(v)) return v;
	}
	return v;
}
static int ok_all(int v) { (void)v; return 1; }
static int clampi(int v, int a, int b) { return v < a ? a : (v > b ? b : v); }
static int step(int dir, int big, int s, int b) { return dir * (big ? b : s); }

/* ---- items of each group ---- */
enum {
	D_HP, D_MP, D_OFF, D_DEF, D_SPD, D_BRA, D_RESTORE, D_WEIGHT, D_HAPPY, D_DISC, D_TIRED,
	D_LIFE, D_MISTAKES, D_BATTLES, D_CURE, D_N
};
enum { E_NOW, E_SEL, E_EVOLVE, E_MSEL, E_LEARN, E_FORGET, E_LEARNALL, E_CHART, E_FINISHER, E_N };   /* new rows go to the end: recordings name them by number */
enum { T_NOW, T_MAP, T_EXIT, T_GO, T_HOUR, T_MIN, T_DAY, T_YEAR, T_TRIG, T_SET, T_CLEAR, T_N };
enum { I_MONEY, I_SEL, I_QTY, I_GIVE, I_N };

static int finisher_always;   /* the partner's finisher bar is always full */

/* the same condition the game has to fill the bar: without a finisher, the button would order a move that does not exist */
static int has_finisher(const DigimonEntity *e)
{
	extern int32_t entityGetTechFromAnim(Entity *entity, int32_t anim);
	int32_t move;
	if (!e || e->stats.base.moves[3] == 0xFF) return 0;
	move = entityGetTechFromAnim((Entity *)&e->entity, e->stats.base.moves[3]);
	return DW_IS_FINISHER(move);
}

static void fill_finisher(void)
{
	extern int32_t NO_AI_FLAG;   /* a finisher is being used: the bar fills again when it ends */
	FighterData *f;
	if (!finisher_always || !dw_game_running || (GAME_STATE != 1 && GAME_STATE != 4) || !COMBAT_DATA_PTR || NO_AI_FLAG) return;
	f = &COMBAT_DATA_PTR->fighter[0];
	if (has_finisher((DigimonEntity *)ENTITY_TABLE[1])) f->finisherProgress = f->finisherGoal;
}

int dwc_nitems(int g)
{
	switch (g) {
	case G_DIGI: return D_N;
	case G_EVO: return E_N;
	case G_TELE: return T_N;
	default: return I_N;
	}
}

static int is_partner_now(int type) { return PARTNER_ENTITY.digimonEntity.entity.type == type; }

static int in_field(void) { return GAME_STATE == 0 && tamerGetState() == 0 && PARTNER_STATE == 1; }

int dwc_item(int g, int i, char *l, int ln, char *v, int vn)
{
	BaseStats *b = &PARTNER_ENTITY.digimonEntity.stats.base;
	CurrentStats *c = &PARTNER_ENTITY.digimonEntity.stats.current;
	char nm[40];
	l[0] = v[0] = 0;
#define L(pt, en) snprintf(l, (size_t)ln, "%s", S(pt, en))
#define N(x) snprintf(v, (size_t)vn, "%d", (int)(x))
	if (g == G_DIGI) switch (i) {
	case D_HP: L("PV máximos", "Max HP"); N(b->hp); return 0;
	case D_MP: L("PM máximos", "Max MP"); N(b->mp); return 0;
	case D_OFF: L("Ataque", "Offense"); N(b->off); return 0;
	case D_DEF: L("Defesa", "Defense"); N(b->def); return 0;
	case D_SPD: L("Velocidade", "Speed"); N(b->speed); return 0;
	case D_BRA: L("Inteligência", "Brains"); N(b->brain); return 0;
	case D_RESTORE: L("Restaurar PV e PM", "Restore HP and MP"); snprintf(v, (size_t)vn, "%d / %d", c->currentHP, c->currentMP); return 1;
	case D_WEIGHT: L("Peso", "Weight"); N(PARTNER_PARA.weight); return 0;
	case D_HAPPY: L("Felicidade", "Happiness"); N(PARTNER_PARA.happiness); return 0;
	case D_DISC: L("Disciplina", "Discipline"); N(PARTNER_PARA.discipline); return 0;
	case D_TIRED: L("Cansaço", "Tiredness"); N(PARTNER_PARA.tiredness); return 0;
	case D_LIFE: L("Vida restante (horas)", "Remaining lifetime"); N(PARTNER_PARA.remainingLifetime); return 0;
	case D_MISTAKES: L("Erros de cuidado", "Care mistakes"); N(PARTNER_PARA.careMistakes); return 0;
	case D_BATTLES: L("Batalhas", "Battles"); N(PARTNER_PARA.battles); return 0;
	case D_CURE: L("Curar doença e cansaço", "Cure sickness and tiredness");
		snprintf(v, (size_t)vn, "0x%02X", PARTNER_PARA.condition); return 1;
	}
	if (g == G_EVO) switch (i) {
	case E_NOW: L("Parceiro atual", "Current partner");
		trim(nm, sizeof nm, DIGIMON_NAME(PARTNER_ENTITY.digimonEntity.entity.type));
		snprintf(v, (size_t)vn, "%03d  %s  (Lv %d)", (int)PARTNER_ENTITY.digimonEntity.entity.type, nm,
		         (int)DIGIMON_DATA[PARTNER_ENTITY.digimonEntity.entity.type].level); return 2;
	case E_SEL: L("Digimon alvo", "Target Digimon");
		trim(nm, sizeof nm, DIGIMON_NAME(sel_digi)); snprintf(v, (size_t)vn, "%03d  %s", sel_digi, nm); return 0;
	case E_EVOLVE: L("Evoluir agora", "Evolve now");
		snprintf(v, (size_t)vn, "%s", is_partner_now(sel_digi) ? S("já é o parceiro", "already the partner") : in_field() ? S("pronto", "ready") : S("só no campo", "field only")); return 1;
	case E_MSEL: L("Técnica", "Move");
		trim(nm, sizeof nm, MOVE_NAMES[sel_move]);
		snprintf(v, (size_t)vn, "%02d  %s  %s", sel_move, nm, hasMove(sel_move) ? "*" : ""); return 0;
	case E_LEARN: L("Aprender técnica", "Learn move"); return 1;
	case E_FORGET: L("Esquecer técnica", "Forget move"); return 1;
	case E_LEARNALL: L("Aprender todas", "Learn all moves"); return 1;
	case E_CHART: L("Quadro completo", "Full chart"); snprintf(v, (size_t)vn, "%s", dw_chart_full ? S("ligado", "on") : S("desligado", "off")); return 1;
	case E_FINISHER: L("Golpe final sempre pronto", "Finisher always ready");
		snprintf(v, (size_t)vn, "%s", finisher_always ? S("ligado", "on") : S("desligado", "off")); return 1;
	}
	if (g == G_TELE) switch (i) {
	case T_NOW: L("Mapa atual", "Current map");
		trim(nm, sizeof nm, MAP_NAME_PTR[MAP_ENTRIES[CURRENT_SCREEN].loadingName]);
		snprintf(v, (size_t)vn, "%03d  %s", (int)CURRENT_SCREEN, nm); return 2;
	case T_MAP: L("Destino", "Destination");
		trim(nm, sizeof nm, MAP_NAME_PTR[MAP_ENTRIES[sel_map].loadingName]);
		snprintf(v, (size_t)vn, "%03d  %s", sel_map, nm); return 0;
	case T_EXIT: L("Entrada no mapa", "Map entrance"); N(sel_exit); return 0;
	case T_GO: L("Teleportar", "Teleport");
		snprintf(v, (size_t)vn, "%s", in_field() ? S("pronto", "ready") : S("só no campo", "field only")); return 1;
	case T_HOUR: L("Hora", "Hour"); snprintf(v, (size_t)vn, "%02d", HOUR); return 0;
	case T_MIN: L("Minuto", "Minute"); snprintf(v, (size_t)vn, "%02d", MINUTE); return 0;
	case T_DAY: L("Dia (0-29)", "Day (0-29)"); N(DAY); return 0;
	case T_YEAR: L("Ano", "Year"); N(YEAR); return 0;
	case T_TRIG: L("Flag da história", "Story flag"); snprintf(v, (size_t)vn, "%d  [%s]", sel_trig, isTriggerSet((uint16_t)sel_trig) ? S("ativa", "on") : S("inativa", "off")); return 0;
	case T_SET: L("Ativar flag", "Set flag"); return 1;
	case T_CLEAR: L("Desativar flag", "Clear flag"); return 1;
	}
	if (g == G_ITEM) switch (i) {
	case I_MONEY: L("Dinheiro", "Money"); N(MONEY); return 0;
	case I_SEL: L("Item", "Item"); trim(nm, sizeof nm, ITEM_PARA[sel_item].name);
		snprintf(v, (size_t)vn, "%03d  %s  (x%d)", sel_item, nm, getItemCount((ItemId)sel_item)); return 0;
	case I_QTY: L("Quantidade", "Amount"); N(sel_qty); return 0;
	case I_GIVE: L("Dar item", "Give item"); return 1;
	}
	return 2;
}

void dwc_adjust(int g, int i, int dir, int big)
{
	BaseStats *b = &PARTNER_ENTITY.digimonEntity.stats.base;
	CurrentStats *c = &PARTNER_ENTITY.digimonEntity.stats.current;
	rec_panel('a', g, i, dir, big);
	if (g == G_DIGI) switch (i) {
	case D_HP: if (dir) b->hp = (int16_t)clampi(b->hp + step(dir, big, 10, 100), 1, 9999); return;
	case D_MP: if (dir) b->mp = (int16_t)clampi(b->mp + step(dir, big, 10, 100), 1, 9999); return;
	case D_OFF: if (dir) b->off = (int16_t)clampi(b->off + step(dir, big, 5, 50), 0, 999); return;
	case D_DEF: if (dir) b->def = (int16_t)clampi(b->def + step(dir, big, 5, 50), 0, 999); return;
	case D_SPD: if (dir) b->speed = (int16_t)clampi(b->speed + step(dir, big, 5, 50), 0, 999); return;
	case D_BRA: if (dir) b->brain = (int16_t)clampi(b->brain + step(dir, big, 5, 50), 0, 999); return;
	case D_RESTORE: c->currentHP = b->hp; c->currentMP = b->mp; say(S("PV e PM restaurados.", "HP and MP restored.")); return;
	case D_WEIGHT: if (dir) PARTNER_PARA.weight = (int16_t)clampi(PARTNER_PARA.weight + step(dir, big, 1, 10), 1, 99); return;
	case D_HAPPY: if (dir) PARTNER_PARA.happiness = (int16_t)clampi(PARTNER_PARA.happiness + step(dir, big, 5, 25), -100, 100); return;
	case D_DISC: if (dir) PARTNER_PARA.discipline = (int16_t)clampi(PARTNER_PARA.discipline + step(dir, big, 5, 25), 0, 100); return;
	case D_TIRED: if (dir) PARTNER_PARA.tiredness = (int16_t)clampi(PARTNER_PARA.tiredness + step(dir, big, 5, 25), 0, 100); return;
	case D_LIFE: if (dir) PARTNER_PARA.remainingLifetime = (int16_t)clampi(PARTNER_PARA.remainingLifetime + step(dir, big, 1, 10), 0, 999); return;
	case D_MISTAKES: if (dir) PARTNER_PARA.careMistakes = (int16_t)clampi(PARTNER_PARA.careMistakes + step(dir, big, 1, 10), 0, 99); return;
	case D_BATTLES: if (dir) PARTNER_PARA.battles = (int16_t)clampi(PARTNER_PARA.battles + step(dir, big, 1, 10), 0, 9999); return;
	case D_CURE:
		PARTNER_PARA.condition = 0;
		PARTNER_PARA.sicknessCounter = 0;
		PARTNER_PARA.sicknessTimer = 0;
		PARTNER_PARA.injuryTimer = 0;
		PARTNER_PARA.tiredness = 0;
		say(S("Doença, ferimento e cansaço curados.", "Sickness, injury and tiredness cured."));
		return;
	}
	if (g == G_EVO) switch (i) {
	case E_NOW: return;
	case E_SEL: if (dir) sel_digi = cycle(sel_digi, step(dir, big, 1, 10) < 0 ? -1 : 1, NUM_DIGIMON, digi_ok);
		if (dir && big) { int k; for (k = 1; k < 10; k++) sel_digi = cycle(sel_digi, dir, NUM_DIGIMON, digi_ok); }
		return;
	case E_EVOLVE:
		if (is_partner_now(sel_digi)) { say(S("O parceiro já é esse Digimon.", "The partner already is this Digimon.")); return; }
		if (!in_field()) { say(S("Evolução só no campo, sem menus nem cenas.", "Evolution works only in the field, outside menus and scenes.")); return; }
		EVOLUTION_TARGET = (int16_t)sel_digi;
		tamerSetState(6);
		partnerSetState(13);
		say(S("Evolução solicitada.", "Evolution requested."));
		return;
	case E_MSEL: if (dir) { int k; sel_move = cycle(sel_move, dir, 64, move_ok);
			if (big) for (k = 1; k < 10; k++) sel_move = cycle(sel_move, dir, 64, move_ok); }
		return;
	case E_LEARN: learnMove(sel_move); say(S("Técnica aprendida.", "Move learned.")); return;
	case E_FORGET: PARTNER_ENTITY.learnedMoves[sel_move / 32] &= ~(1u << (sel_move % 32)); say(S("Técnica esquecida.", "Move forgotten.")); return;
	case E_LEARNALL: { int k; for (k = 0; k < 64; k++) if (move_ok(k)) learnMove(k); }
		say(S("Todas as técnicas aprendidas.", "All moves learned.")); return;
	case E_CHART:   /* only what the chart shows: marking them as raised would also give the medal and a tamer level */
		dw_chart_full = !dw_chart_full;
		say(dw_chart_full ? S("O quadro mostra todos os Digimon. O save não muda.", "The chart shows every Digimon. The save does not change.")
		                  : S("O quadro mostra só os que você já criou.", "The chart shows only the ones you raised."));
		return;
	case E_FINISHER:
		finisher_always = !finisher_always;
		say(!finisher_always ? S("A barra do golpe final volta ao normal.", "The finisher bar works as usual again.")
		    : has_finisher(&PARTNER_ENTITY.digimonEntity) ? S("Nas batalhas, a barra do golpe final fica sempre cheia.", "In battles, the finisher bar is always full.")
		    : S("Ligado, mas o parceiro atual não tem golpe final.", "On, but the current partner has no finisher."));
		return;
	}
	if (g == G_TELE) switch (i) {
	case T_NOW: return;
	case T_MAP: if (dir) { int k; sel_map = cycle(sel_map, dir, NUM_SCREENS, map_ok);
			if (big) for (k = 1; k < 10; k++) sel_map = cycle(sel_map, dir, NUM_SCREENS, map_ok); }
		return;
	case T_EXIT: if (dir) sel_exit = clampi(sel_exit + dir, 0, 9); return;
	case T_GO:
		if (!in_field()) { say(S("Teleporte só no campo, sem menus nem cenas.", "Teleport works only in the field, outside menus and scenes.")); return; }
		TARGET_MAP = (ScreenId)sel_map;
		CURRENT_EXIT = (uint8_t)sel_exit;
		PREVIOUS_EXIT = (uint8_t)sel_exit;
		tamerSetState(5);
		unsetCameraFollowPlayer();
		stopGameTime();
		say(S("Teleportando...", "Teleporting..."));
		return;
	case T_HOUR: if (dir) HOUR = (int16_t)((HOUR + dir + 24) % 24); return;
	case T_MIN: if (dir) MINUTE = (int16_t)((MINUTE + step(dir, big, 1, 10) + 60) % 60); return;
	case T_DAY: if (dir) DAY = (int16_t)((DAY + step(dir, big, 1, 5) + 30) % 30); return;
	case T_YEAR: if (dir) YEAR = (uint8_t)clampi(YEAR + dir, 0, 255); return;
	case T_TRIG: if (dir) sel_trig = clampi(sel_trig + step(dir, big, 1, 10), 0, 1023); return;
	case T_SET: setTrigger((uint16_t)sel_trig); say(S("Flag ativada.", "Flag set.")); return;
	case T_CLEAR: unsetTrigger((uint16_t)sel_trig); say(S("Flag desativada.", "Flag cleared.")); return;
	}
	if (g == G_ITEM) switch (i) {
	case I_MONEY: if (dir) MONEY = clampi(MONEY + step(dir, big, 100, 10000), 0, 999999); return;
	case I_SEL: if (dir) { int k; sel_item = cycle(sel_item, dir, NUM_ITEMS, item_ok);
			if (big) for (k = 1; k < 10; k++) sel_item = cycle(sel_item, dir, NUM_ITEMS, item_ok); }
		return;
	case I_QTY: if (dir) sel_qty = clampi(sel_qty + step(dir, big, 1, 10), 1, 99); return;
	case I_GIVE:
		if (giveItem((ItemId)sel_item, (uint8_t)sel_qty)) say(S("Item entregue.", "Item given."));
		else say(S("Inventário cheio ou item inválido.", "Inventory full or invalid item."));
		return;
	}
}

/* ---- typed numeric values ---- */
int dwc_num_range(int g, int i, int *val, int *mn, int *mx)
{
	BaseStats *b = &PARTNER_ENTITY.digimonEntity.stats.base;
	int v = 0, lo = 0, hi = 0;
	if (g == G_DIGI) switch (i) {
	case D_HP: v = b->hp; lo = 1; hi = 9999; break;
	case D_MP: v = b->mp; lo = 1; hi = 9999; break;
	case D_OFF: v = b->off; hi = 999; break;
	case D_DEF: v = b->def; hi = 999; break;
	case D_SPD: v = b->speed; hi = 999; break;
	case D_BRA: v = b->brain; hi = 999; break;
	case D_WEIGHT: v = PARTNER_PARA.weight; lo = 1; hi = 99; break;
	case D_HAPPY: v = PARTNER_PARA.happiness; lo = -100; hi = 100; break;
	case D_DISC: v = PARTNER_PARA.discipline; hi = 100; break;
	case D_TIRED: v = PARTNER_PARA.tiredness; hi = 100; break;
	case D_LIFE: v = PARTNER_PARA.remainingLifetime; hi = 999; break;
	case D_MISTAKES: v = PARTNER_PARA.careMistakes; hi = 99; break;
	case D_BATTLES: v = PARTNER_PARA.battles; hi = 9999; break;
	default: return 0;
	} else if (g == G_TELE) switch (i) {
	case T_EXIT: v = sel_exit; hi = 9; break;
	case T_HOUR: v = HOUR; hi = 23; break;
	case T_MIN: v = MINUTE; hi = 59; break;
	case T_DAY: v = DAY; hi = 29; break;
	case T_YEAR: v = YEAR; hi = 255; break;
	case T_TRIG: v = sel_trig; hi = 1023; break;
	default: return 0;
	} else if (g == G_ITEM) switch (i) {
	case I_MONEY: v = MONEY; hi = 999999; break;
	case I_QTY: v = sel_qty; lo = 1; hi = 99; break;
	default: return 0;
	} else return 0;
	*val = v; *mn = lo; *mx = hi;
	return 1;
}
void dwc_num_set(int g, int i, int v)
{
	BaseStats *b = &PARTNER_ENTITY.digimonEntity.stats.base;
	int cur, lo, hi;
	if (!dwc_num_range(g, i, &cur, &lo, &hi)) return;
	v = clampi(v, lo, hi);
	rec_panel('n', g, i, v, 0);
	if (g == G_DIGI) switch (i) {
	case D_HP: b->hp = (int16_t)v; break;
	case D_MP: b->mp = (int16_t)v; break;
	case D_OFF: b->off = (int16_t)v; break;
	case D_DEF: b->def = (int16_t)v; break;
	case D_SPD: b->speed = (int16_t)v; break;
	case D_BRA: b->brain = (int16_t)v; break;
	case D_WEIGHT: PARTNER_PARA.weight = (int16_t)v; break;
	case D_HAPPY: PARTNER_PARA.happiness = (int16_t)v; break;
	case D_DISC: PARTNER_PARA.discipline = (int16_t)v; break;
	case D_TIRED: PARTNER_PARA.tiredness = (int16_t)v; break;
	case D_LIFE: PARTNER_PARA.remainingLifetime = (int16_t)v; break;
	case D_MISTAKES: PARTNER_PARA.careMistakes = (int16_t)v; break;
	case D_BATTLES: PARTNER_PARA.battles = (int16_t)v; break;
	} else if (g == G_TELE) switch (i) {
	case T_EXIT: sel_exit = v; break;
	case T_HOUR: HOUR = (int16_t)v; break;
	case T_MIN: MINUTE = (int16_t)v; break;
	case T_DAY: DAY = (int16_t)v; break;
	case T_YEAR: YEAR = (uint8_t)v; break;
	case T_TRIG: sel_trig = v; break;
	} else if (g == G_ITEM) switch (i) {
	case I_MONEY: MONEY = v; break;
	case I_QTY: sel_qty = v; break;
	}
}

/* ---- searchable picker support ---- */
int dwc_choice_count(int g, int i)
{
	if (g == G_EVO && i == E_SEL) return NUM_DIGIMON;
	if (g == G_EVO && i == E_MSEL) return 64;
	if (g == G_TELE && i == T_MAP) return NUM_SCREENS;
	if (g == G_ITEM && i == I_SEL) return NUM_ITEMS;
	return 0;
}
void dwc_choice_name(int g, int i, int idx, char *out, int n)
{
	char nm[40];
	out[0] = 0;
	if (g == G_EVO && i == E_SEL && digi_ok(idx)) { trim(nm, sizeof nm, DIGIMON_NAME(idx)); snprintf(out, (size_t)n, "%03d  %s", idx, nm); }
	else if (g == G_EVO && i == E_MSEL && move_ok(idx)) { trim(nm, sizeof nm, MOVE_NAMES[idx]); snprintf(out, (size_t)n, "%02d  %s", idx, nm); }
	else if (g == G_TELE && i == T_MAP && map_ok(idx)) { trim(nm, sizeof nm, MAP_NAME_PTR[MAP_ENTRIES[idx].loadingName]); snprintf(out, (size_t)n, "%03d  %s", idx, nm); }
	else if (g == G_ITEM && i == I_SEL && item_ok(idx)) { trim(nm, sizeof nm, ITEM_PARA[idx].name); snprintf(out, (size_t)n, "%03d  %s", idx, nm); }
}
int dwc_choice_get(int g, int i)
{
	if (g == G_EVO && i == E_SEL) return sel_digi;
	if (g == G_EVO && i == E_MSEL) return sel_move;
	if (g == G_TELE && i == T_MAP) return sel_map;
	if (g == G_ITEM && i == I_SEL) return sel_item;
	return 0;
}
void dwc_choice_set(int g, int i, int idx)
{
	rec_panel('c', g, i, idx, 0);
	if (g == G_EVO && i == E_SEL) sel_digi = idx;
	else if (g == G_EVO && i == E_MSEL) sel_move = idx;
	else if (g == G_TELE && i == T_MAP) sel_map = idx;
	else if (g == G_ITEM && i == I_SEL) sel_item = idx;
}

/* ---- scenario actions ---- */
extern int32_t IS_SCRIPT_PAUSED;
extern uint16_t CURRENT_SCRIPT_ID;
extern int8_t TALKED_TO_ENTITY;

extern int dw_cup_only;            /* evolution_tree.c */
int dw_bracket_rivals(void);       /* species_icons.c */
static void run_tournament(int32_t i)
{
	extern void startTournament(void);
	removeObject(0x7FF, i);
	startTournament();
}
static int mash;   /* presses Cross again and again outside battles (in a battle it would repeat the same order) */
/* Select opens the F1 panel, except where the game uses it: in battle it shows the enemies' life bars.
   With the battle paused it is free again. */
int dwc_select_free(void)
{
	extern uint8_t PAUSE_STATE;
	return GAME_STATE == 0 || PAUSE_STATE != 0;
}

int dwc_mash(long frame) { return mash && GAME_STATE != 1 && frame % 24 < 6; }

int dwc_command(const char *name, int a, int b)
{
	/* changes of values: any time */
	if (!strcmp(name, "flag")) {
		if (a < 0 || a > 1023) return -1;
		if (b) setTrigger((uint16_t)a); else unsetTrigger((uint16_t)a);
		return 1;
	}
	if (!strcmp(name, "money")) { MONEY = clampi(a, 0, 999999); return 1; }
	if (!strcmp(name, "merit")) { MERIT = (int16_t)clampi(a, 0, 9999); return 1; }
	if (!strcmp(name, "item") && item_ok(a) && b == 0) { removeItem((ItemId)a, 99); return 1; }
	if (!strcmp(name, "item")) return item_ok(a) && giveItem((ItemId)a, (uint8_t)clampi(b, 1, 99)) ? 1 : -1;
	if (!strcmp(name, "playtime")) {   /* the frames of the played time, that move the icons of the chart */
		if (a < 0 || a > 1199) return -1;
		PLAYTIME_FRAMES = a;
		return 1;
	}
	if (!strcmp(name, "check_half_turn")) {   /* turns of exactly 180 degrees must end, in both directions */
		extern int32_t rotateEntity(SVECTOR *, int16_t *, int16_t *, int16_t *, int16_t);
		int k, n;
		for (k = 0; k < 2; k++) {
			SVECTOR r;
			int16_t target = k ? 0 : 2048, half = 2048;
			memset(&r, 0, sizeof r);
			r.vy = k ? 2048 : 0;
			for (n = 0; n < 100 && !rotateEntity(&r, &target, &half, &half, 100); n++) ;
			if (n == 100) return -1;
		}
		return 1;
	}
	if (!strcmp(name, "only_move")) {   /* every attack of the partner's species (b = 1: of the map's characters) becomes move a */
		int k, n;
		if (a < 0 || a >= NUM_MOVES) return -1;
		for (n = b ? 2 : 1; n < (b ? 10 : 2); n++) {
			DigimonEntity *e = (DigimonEntity *)ENTITY_TABLE[n];
			uint8_t *m;
			if (!e) continue;
			m = DIGIMON_DATA[e->entity.type].moves;
			for (k = 0; k < 16; k++) if (m[k] != 0xFF) m[k] = (uint8_t)a;
			if (b) e->stats.base.moves[3] = e->stats.base.moves[0];   /* the slot of the finisher */
		}
		return 1;
	}
	if (!strcmp(name, "weak")) {   /* the characters of the map have 1 HP: short battles */
		int k;
		if (!in_field() || !IS_SCRIPT_PAUSED) return 0;
		for (k = 2; k < 10; k++) if (ENTITY_TABLE[k]) ((DigimonEntity *)ENTITY_TABLE[k])->stats.current.currentHP = 1;
		return 1;
	}
	if (!strcmp(name, "roll")) { extern int dw_roll; dw_roll = a; return 1; }   /* every number a script draws is a (-1 = chance again) */
	if (!strcmp(name, "mash")) { mash = a != 0; return 1; }
	if (!strcmp(name, "finishers")) {   /* in a battle: the enemies' finisher bars become full (1 = the partner's) */
		int k;
		if ((GAME_STATE != 1 && GAME_STATE != 4) || !COMBAT_DATA_PTR) return 0;
		for (k = a ? 0 : 1; k < (a ? 1 : 4); k++) COMBAT_DATA_PTR->fighter[k].finisherProgress = COMBAT_DATA_PTR->fighter[k].finisherGoal;
		return 1;
	}
	if (!strcmp(name, "flatten")) {   /* in a battle: fighter a (0 = the partner) becomes a 2D picture for a while */
		FighterData *f;
		if ((GAME_STATE != 1 && GAME_STATE != 4) || !COMBAT_DATA_PTR || a < 0 || a > 3) return 0;
		f = &COMBAT_DATA_PTR->fighter[a];
		if (f->flatTimer != 0 || (f->flags & (FIGHTER_FLAG_KNOCKED_BACK | FIGHTER_FLAG_DEAD))) return 0;
		f->flatTimer = 0x41;
		return 1;
	}
	if (!strcmp(name, "use_finisher")) {   /* in a battle: the partner uses its finisher on enemy 1 */
		extern void BTL_setupQueuedMove(DigimonEntity *digimon, FighterData *fighter, int16_t id, int16_t slot);
		extern void STD_setupQueuedMove(DigimonEntity *digimon, FighterData *fighter, int16_t id, uint8_t slot);
		FighterData *f;
		if ((GAME_STATE != 1 && GAME_STATE != 4) || !COMBAT_DATA_PTR) return 0;
		f = &COMBAT_DATA_PTR->fighter[0];
		if (f->flags & (FIGHTER_FLAG_ATTACKING | FIGHTER_FLAG_ON_CHARGEUP | FIGHTER_FLAG_ON_COOLDOWN | FIGHTER_FLAG_KNOCKED_BACK | FIGHTER_FLAG_STUNNED | FIGHTER_FLAG_FLATTENED)) return 0;
		COMBAT_DATA_PTR->player.currentCommand[0] = 11;
		f->targetId = 1;
		f->speedBuffer = 100;   /* without waiting for the speed bar */
		if (GAME_STATE == 4) STD_setupQueuedMove((DigimonEntity *)ENTITY_TABLE[1], f, 0, 3);
		else BTL_setupQueuedMove((DigimonEntity *)ENTITY_TABLE[1], f, 0, 3);
		f->finisherProgress = 0;
		return 1;
	}
	/* scenes: only while the player walks freely */
	if (!strcmp(name, "teleport")) {
		if (!map_ok(a) || b < 0 || b > 9) return -1;
		if (!in_field() || !IS_SCRIPT_PAUSED) return 0;
		sel_map = a; sel_exit = b;
		dwc_adjust(G_TELE, T_GO, 0, 0);
		return 1;
	}
	if (!strcmp(name, "evolve")) {
		if (!digi_ok(a)) return -1;
		if (!in_field() || !IS_SCRIPT_PAUSED) return 0;
		sel_digi = a;
		dwc_adjust(G_EVO, E_EVOLVE, 0, 0);
		return 1;
	}
	if (!strcmp(name, "animation")) {   /* the partner stands where the player is and only plays animation a (b = angle) */
		VECTOR *q = &ENTITY_TABLE[0]->posData->location;
		if (PARTNER_STATE != 12) {
			if (!in_field() || !IS_SCRIPT_PAUSED) return 0;
			setEntityPosition(1, (int)q->vx, (int)q->vy, (int)q->vz);
			setEntityPosition(0, (int)q->vx + 700, (int)q->vy, (int)q->vz);
			PARTNER_STATE = 12;
		}
		setEntityRotation(1, 0, b, 0);
		PARTNER_ENTITY.digimonEntity.entity.anim.animFlag |= 2;
		startAnimation(ENTITY_TABLE[1], (uint8_t)a);
		return 1;
	}
	if (!strcmp(name, "become")) {   /* the partner becomes Digimon a at once, without the scene (it starts a new life) */
		int old = PARTNER_ENTITY.digimonEntity.entity.type;
		VECTOR *p = &PARTNER_ENTITY.digimonEntity.entity.posData->location;
		int x = (int)p->vx, y = (int)p->vy, z = (int)p->vz;
		if (!digi_ok(a)) return -1;
		if (PARTNER_STATE == 12) PARTNER_STATE = 1;   /* it was only playing an animation */
		if (!in_field() || !IS_SCRIPT_PAUSED) return 0;
		removeEntity(old, 1);
		ENTITY_TABLE[1] = NULL;
		thunkUnloadModel(old, 3);
		initializePartner(a, x, y, z, 0, 0, 0);
		readMapTFS(CURRENT_SCREEN);   /* its sounds went through the buffer of the map's colors */
		return 1;
	}
	if (!strcmp(name, "hungry")) {   /* the partner asks for food; its energy (what the meals fill) is a */
		PARTNER_PARA.condition |= 4;
		PARTNER_PARA.foodLevel = 0;
		PARTNER_PARA.starvationTimer = 180;
		PARTNER_PARA.energyLevel = (int16_t)a;
		return 1;
	}
	if (!strcmp(name, "partner_age")) {   /* hours since the last evolution (the natural evolution comes by itself) */
		PARTNER_PARA.evoTimer = (int16_t)a;
		return 1;
	}
	if (!strcmp(name, "death") || !strcmp(name, "battle_death")) {   /* only the scene: it does not take a life */
		if (!in_field() || !IS_SCRIPT_PAUSED) return 0;
		tamerSetState(name[0] == 'd' ? 17 : 19);
		return 1;
	}
	if (!strcmp(name, "talk")) {   /* character a (0-7) of the map; wild Digimon start their battle */
		if (a < 0 || a > 7) return -1;
		if (!in_field() || !IS_SCRIPT_PAUSED) return 0;
		if (!ENTITY_TABLE[a + 2]) return b ? 1 : 0;   /* b = 1: nobody there, go on */
		if (b && ((DigimonEntity *)ENTITY_TABLE[a + 2])->stats.current.currentHP <= 0) return 1;   /* beaten in this run */
		TALKED_TO_ENTITY = (int8_t)(a + 2);
		fprintf(stderr, "[replay] talking to character %d at x=%d z=%d\n", a, (int)ENTITY_TABLE[a + 2]->posData->location.vx,
		        (int)ENTITY_TABLE[a + 2]->posData->location.vz);
		callScriptSection(CURRENT_SCRIPT_ID, NPC_ENTITIES[a].scriptId, 1);
		return 1;
	}
	if (!strcmp(name, "finish")) return in_field() && IS_SCRIPT_PAUSED ? 2 : 0;
	if (!strcmp(name, "tournament")) {   /* plays cup a from start to end; run it in the arena (map 208) */
		if (!in_field() || !IS_SCRIPT_PAUSED) return 0;
		writePStat(3, (uint8_t)a);
		dw_cup_only = b;
		addObject(0x7FF, 0, run_tournament, NULL);   /* it takes many frames: it must run inside the game loop */
		return 1;
	}
	if (!strcmp(name, "rivals")) {   /* in a tournament: at least a of the opponents are new species, each with its own icon */
		int n = GAME_STATE == 5 ? dw_bracket_rivals() : 0;
		fprintf(stderr, "[replay] new species among the opponents: %d\n", n);
		return n >= a ? 1 : -1;
	}
	if (!strcmp(name, "cup") || !strcmp(name, "no_cup")) {   /* the partner can (or cannot) enter cup a: reads the lists of the arena's script */
		extern uint8_t *getCupDataJumpTable(uint8_t section, uint8_t id);
		extern uint8_t *getCupDataJumpTableEntry(uint8_t *scriptPtr, uint8_t id);
		extern int32_t dwCupType(int32_t type, int32_t cup);
		extern uint8_t *getScript(uint16_t mapId);
		extern uint16_t ACTIVE_MAP_SCRIPT;
		uint16_t script = ACTIVE_MAP_SCRIPT;
		const uint8_t *p;
		int type, found = 0;
		if (a < 0 || a > 22) return -1;
		if (!in_field() || !IS_SCRIPT_PAUSED) return 0;
		getScript(102);
		type = dwCupType(PARTNER_ENTITY.digimonEntity.entity.type, a);
		for (p = getCupDataJumpTableEntry(getCupDataJumpTable(10, (uint8_t)a), 3) + 2; *p < 0xfe; p++) if (*p == type) found = 1;
		getScript(script);
		return found == (name[0] == 'c') ? 1 : -1;
	}
	if (!strcmp(name, "calendar")) {   /* with the calendar of the cups open: each day has its number and each cup is in the cell of its day (the text page is at 704, 256) */
		extern uint8_t *DGET_BUFFER;
		int row, col, x, y;
		if (UI_BOX_DATA[2].state != 1 || !DGET_BUFFER) return 0;
		for (row = -1; row < 6; row++) for (col = 0; col < 5; col++) {   /* 4 pixels in each word; days: row 9, 16 pixels; cups: rows 10 to 15, 12 pixels */
			int w = row < 0 ? 4 : 3, ink = 0, cup = row < 0 || DGET_BUFFER[col * 6 + row] != 0xFF;
			for (y = 0; y < 12; y++) for (x = 0; x < w; x++) if (dw_gpu.vram[256 + (10 + row) * 12 + y][704 + col * w + x]) ink = 1;
			if (ink != cup) { fprintf(stderr, "[replay] calendar: line %d, day %d: %s\n", row, col, ink ? "a cup of another day" : "its text is missing"); return -1; }
		}
		return 1;
	}
	if (!strcmp(name, "has_merit")) return MERIT == a ? 1 : -1;
	if (!strcmp(name, "has_item")) return item_ok(a) && getItemCount((ItemId)a) == b ? 1 : -1;   /* fails if the player does not have b of item a */
	if (!strcmp(name, "pstat")) return a < 0 || a > 255 || readPStat(a) != b ? -1 : 1;   /* fails if the value a of the scripts is not b */
	if (!strcmp(name, "place_item")) {   /* item a appears on tile b (100 * column + row), as when the map's script draws it */
		extern void spawnItem(ItemId itemId, int16_t tileX, int16_t tileY);
		if (!item_ok(a) || b < 0 || b > 9999) return -1;
		if (!in_field() || !IS_SCRIPT_PAUSED) return 0;
		spawnItem((ItemId)a, (int16_t)(b / 100), (int16_t)(b % 100));
		return 1;
	}
	if (!strcmp(name, "bathroom")) {   /* the partner uses the bathroom of this map, as when the player steps on its tile */
		if (!in_field() || !IS_SCRIPT_PAUSED) return 0;
		if (MAP_ENTRIES[CURRENT_SCREEN].toiletId == 0) return -1;
		PARTNER_PARA.condition |= 8;
		callScriptSection(0, 0x4e2, 0);
		return 1;
	}
	if (!strcmp(name, "section")) {   /* section a of the map's script */
		if (!in_field() || !IS_SCRIPT_PAUSED) return 0;
		callScriptSection(CURRENT_SCRIPT_ID, a, 0);
		return 1;
	}
	return -1;
}

void dwc_state(char *out, int n)
{
	extern uint32_t dw_rand_state(void);
	const CurrentStats *c = &PARTNER_ENTITY.digimonEntity.stats.current;
	const Entity *t = ENTITY_TABLE[0];
	int x = 0, z = 0, k;
	uint32_t items = 2166136261u;   /* summary of the whole inventory */
	for (k = 0; k < NUM_ITEMS; k++) items = (items ^ (uint32_t)getItemCount((ItemId)k)) * 16777619u;
	if (t && t->posData) { x = (int)t->posData->location.vx; z = (int)t->posData->location.vz; }
	snprintf(out, (size_t)n, "map=%d x=%d z=%d time=%d/%d/%02d:%02d game=%d tamer=%d partner=%d digimon=%d hp=%d mp=%d money=%d rng=%08X items=%08X",
	         (int)CURRENT_SCREEN, x, z, (int)YEAR, (int)DAY, (int)HOUR, (int)MINUTE, (int)GAME_STATE, (int)tamerGetState(),
	         (int)PARTNER_STATE, (int)PARTNER_ENTITY.digimonEntity.entity.type, (int)c->currentHP, (int)c->currentMP, (int)MONEY,
	         (unsigned)dw_rand_state(), (unsigned)items);
}

/* Size of a loaded voice (at 12 of its header), which tells one from another; 0 = it has no sounds. The last set of VLALL.VHB is
 * empty, with the size of the first one. The 16 tones of the first program come after 32 + 128 * 16 bytes, 32 bytes each. */
static int voice_size(const uint8_t *h)
{
	int i;
	for (i = 0; i < 16; i++) if (h[2080 + i * 32 + 2] && (h[2080 + i * 32 + 22] | h[2080 + i * 32 + 23])) return *(const int32_t *)(h + 12);
	return 0;
}

static int was_x[4], was_z[4];   /* where the partner was in the last frames */
#define HIP 45
static int hip[HIP];             /* and the height of its hip over the ground */
static int smooth(void)          /* it did not go up or down more than 25 in a tick */
{
	int i;
	for (i = 1; i < HIP; i++) if (abs(hip[i] - hip[i - 1]) > 25) return 0;
	return 1;
}

/* characters of the map that stand in the margins of the wide picture, out of the 4:3 one */
static int in_margin(void)
{
	extern int dw_ws_margin_px(void);
	extern int32_t entityIsOffScreen(Entity *entity, int32_t width, int32_t height);
	int i, n = 0, m = dw_ws_margin_px();
	for (i = 2; i < 10; i++) {
		Entity *e = ENTITY_TABLE[i];
		if (e && e->posData && e->isOnMap && e->anim.animId == 0 && entityIsOffScreen(e, 320, 240) && !entityIsOffScreen(e, 320 + 2 * m, 240)) n++;
	}
	return n;
}

/* characters of the map that appeared already inside the picture, margins included, in the last 60 frames */
static int popped[10];
static void watch_popped(void)
{
	extern int dw_ws_margin_px(void);
	extern int32_t entityIsOffScreen(Entity *entity, int32_t width, int32_t height);
	static int was_on[10];
	int i, m = dw_ws_margin_px();
	for (i = 2; i < 10; i++) {
		Entity *e = ENTITY_TABLE[i];
		int on = e && e->posData && e->isOnMap;
		if (popped[i]) popped[i]--;
		if (on && !was_on[i] && !entityIsOffScreen(e, 320 + 2 * m, 240)) popped[i] = 60;
		was_on[i] = on;
	}
}
static int popped_in(void)
{
	int i, n = 0;
	for (i = 2; i < 10; i++) n += popped[i] != 0;
	return n;
}

/* characters of the map that the game does not draw although their body is in the picture: in a jump the position may stay on the
   ground far below, and only the body goes up */
static int hidden(void)
{
	extern int dw_ws_margin_px(void);
	extern int32_t entityIsOffScreen(Entity *entity, int32_t width, int32_t height);
	int i, n = 0, w = 320 + 2 * dw_ws_margin_px();
	for (i = 2; i < 10; i++) {
		Entity *e = ENTITY_TABLE[i];
		int32_t y, up;
		if (!e || !e->posData || !e->isOnMap || (up = e->posData[1].location.vy) > -500 || !entityIsOffScreen(e, w, 240)) continue;
		y = e->posData->location.vy;
		e->posData->location.vy += up;
		n += !entityIsOffScreen(e, w, 240);
		e->posData->location.vy = y;
	}
	return n;
}

/* a dialogue box is drawn */
static int dialogue(void)
{
	extern int32_t dwDialogueHidden;
	return UI_BOX_DATA[0].state != 0 && !dwDialogueHidden;
}

/* how far the bones of the partner are from where they were one turn of the animation ago (4096 = a whole turn): the game only adds
   up the movements, so a loop that does not end in the pose it began with twists the body a little more every time */
static int drift_now;
static void watch_drift(void)
{
	static int16_t before[64][3];
	static int anim = -1, type = -1, last, seen;
	Entity *e = ENTITY_TABLE[1];
	int i, k, n, frame;
	if (!e || !e->posData || !e->isOnMap) { anim = -1; drift_now = 0; return; }
	frame = e->anim.animFrame;
	n = DIGIMON_DATA[e->type].boneCount;
	if (n > 64) n = 64;
	if (e->anim.animId != anim || (int)e->type != type) { anim = e->anim.animId; type = (int)e->type; seen = 0; last = frame; drift_now = 0; return; }
	if (frame < last) {   /* back at the start of the loop */
		drift_now = 0;
		for (i = 1; i < n; i++) {
			int16_t *r = &e->posData[i].rotation.vx;
			for (k = 0; k < 3; k++) { int d = abs(((r[k] - before[i][k] + 2048) & 4095) - 2048); if (seen && d > drift_now) drift_now = d; before[i][k] = r[k]; }
		}
		seen = 1;
	}
	last = frame;
}

/* items on the ground on a tile where nobody can walk */
static int blocked_items(void)
{
	extern uint8_t MAP_COLLISION_DATA[];
	extern DroppedItem DROPPED_ITEMS[11];
	int i, n = 0;
	for (i = 0; i < 11; i++)
		if (DROPPED_ITEMS[i].worldItem.type != ITEM_NONE && (MAP_COLLISION_DATA[DROPPED_ITEMS[i].tileX + DROPPED_ITEMS[i].tileY * 100] & 0x80)) n++;
	return n;
}

/* Mamemon, MetalMamemon and Piximon (as characters of the map) that are here */
static int rare_here(void)
{
	int i, n = 0;
	for (i = 2; i < 10; i++) {
		Entity *e = ENTITY_TABLE[i];
		if (e && (e->type == 0x89 || e->type == 0x95 || e->type == 0xAD)) n++;
	}
	return n;
}

/* and those whose name is not the one of their species */
static int wrong_names(void)
{
	int i, n = 0;
	for (i = 2; i < 10; i++) {
		Entity *e = ENTITY_TABLE[i];
		int s = !e ? 0 : e->type == 0x89 ? 13 : e->type == 0x95 ? 27 : e->type == 0xAD ? 55 : 0;
		if (s && strcmp(DIGIMON_NAME(e->type), DIGIMON_NAME(s))) n++;
	}
	return n;
}

/* what only the expectations of the scenarios can ask for: the recordings keep the text above */
void dwc_care_state(char *out, int n)
{
	extern int32_t dwSpriteNpcCount(void);
	extern int dw_menu_shake, dw_chart_shake;
	extern uint8_t VHB_HEADER_VLALL[], VHB_HEADER_VBALL_0[];
	const Entity *t = ENTITY_TABLE[0], *q = ENTITY_TABLE[1];
	int dw_face_now(const Entity *e, int mouth, int *sum);
	int dx = 9999, dz = 9999, eyes = -1, mouth = -1, texture = 0;
	if (q) { eyes = dw_face_now(q, 0, &texture); mouth = dw_face_now(q, 1, NULL); }
	if (t && t->posData && q && q->posData) {
		dx = (int)(t->posData->location.vx - q->posData->location.vx);
		dz = (int)(t->posData->location.vz - q->posData->location.vz);
	}
	snprintf(out, (size_t)n, " scenery=%d discipline=%d happiness=%d animation=%d figure=%d voice=%d voice_daily=%d near=%d still=%d smooth=%d in_margin=%d popped_in=%d hidden=%d dialogue=%d blocked_items=%d drift=%d menu_shake=%d chart_shake=%d rare=%d wrong_names=%d eyes=%d mouth=%d texture=%d", (int)dwSpriteNpcCount(), (int)PARTNER_PARA.discipline, (int)PARTNER_PARA.happiness,
	         (int)PARTNER_ENTITY.digimonEntity.entity.anim.animId, (int)PARTNER_ENTITY.digimonEntity.entity.flatSprite, voice_size(VHB_HEADER_VBALL_0), voice_size(VHB_HEADER_VLALL),
	         abs(dx) < 800 && abs(dz) < 800 && dx * dx + dz * dz < 800 * 800,
	         was_x[3] == was_x[0] && was_z[3] == was_z[0], smooth(), in_margin(), popped_in(), hidden(), dialogue(), blocked_items(), drift_now, dw_menu_shake, dw_chart_shake, rare_here(), wrong_names(), eyes, mouth, texture);
}

/* test hook: DW_TEST_PANEL_TEST="frame:group:item:dir[:big];..." runs actions at given frames */
void dwc_frame(long frame)
{
	static const char *spec;
	static int init;
	fill_finisher();
	watch_popped();
	watch_drift();
	if (ENTITY_TABLE[1] && ENTITY_TABLE[1]->posData) {
		memmove(hip, hip + 1, sizeof hip - sizeof hip[0]);
		hip[HIP - 1] = (int)ENTITY_TABLE[1]->posData[1].location.vy;
		memmove(was_x, was_x + 1, 3 * sizeof was_x[0]);
		memmove(was_z, was_z + 1, 3 * sizeof was_z[0]);
		was_x[3] = (int)ENTITY_TABLE[1]->posData->location.vx;
		was_z[3] = (int)ENTITY_TABLE[1]->posData->location.vz;
	}
	if (!init) { init = 1; spec = getenv("DW_TEST_PANEL_TEST"); }
	if (!spec) return;
	{
		const char *p = spec;
		while (*p) {
			long f = strtol(p, (char **)&p, 10);
			int g, i, d, big = 0;
			if (*p != ':') break;
			g = (int)strtol(p + 1, (char **)&p, 10); i = (int)strtol(p + 1, (char **)&p, 10);
			d = (int)strtol(p + 1, (char **)&p, 10);
			if (*p == ':') big = (int)strtol(p + 1, (char **)&p, 10);
			if (f == frame && d == 9) {
				char l[64], v[96];
				dwc_item(g, i, l, sizeof l, v, sizeof v);
				fprintf(stderr, "[cheat] %ld: %s = %s (g%d t%d p%d)\n", frame, l, v, (int)GAME_STATE, (int)tamerGetState(), (int)PARTNER_STATE);
			} else if (f == frame) { dwc_adjust(g, i, d, big); fprintf(stderr, "[cheat] %ld: %s\n", frame, status); }
			while (*p == ';' || *p == ' ') p++;
		}
	}
}
