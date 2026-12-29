/* Status page of the Digimon menu with the values that the game keeps hidden: tiredness, care mistakes,
 * battles, hours of life left and hours until the next evolution, and a percentage next to each bar.
 *
 * The labels are written with a small font drawn here, in the way of the ones that the game has as
 * pictures. They are translated as any other text of the menus (tools/gen_menu_strings.py lists them).
 * The font goes to the text area, below the strings of the page; the pages that come after clear it.
 *
 * Compiled with the decomp (see tools/build_game.sh); called by patch 0054. */
#include <stdio.h>
#include <string.h>
#include <dw/types.h>
#include <dw/ids.h>
#include <dw/params.h>
#include <dw/entity.h>
#include <dw/partner.h>
#include <dw/evl.h>
#include <dw/ui.h>

extern int8_t MENU_STATE;
extern uint16_t PLAYTIME_FRAMES;
extern int32_t MOD_RENDER_PASS;
extern char STATS_VIEW_LINES[];
int32_t drawDigimonStatsStrings(void);
void renderSeparatorLines(void *lines, int8_t count, int32_t z);
void renderDigimonStatusConditions(int32_t condition);
void renderDigiviceEntity(Entity *entity, int32_t id);
void renderRectPolyFT4(int16_t x, int16_t y, uint8_t w, uint8_t h, uint8_t u, uint8_t v, int16_t tpage, int16_t clut, int32_t z, int8_t flag);
void renderInsetBox(int16_t x, int16_t y, int16_t w, int16_t h, int32_t z);
void renderBox(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t r, uint8_t g, uint8_t b, uint8_t flags, int32_t z);
void renderString(uint8_t color, int16_t x, int16_t y, int16_t w, int16_t h, uint8_t u, uint8_t v, long z, int32_t shadow);
void renderNumber(int32_t color, int16_t x, int16_t y, int32_t digits, int32_t value, int32_t z);
const char *dwMenuLookup(const char *s);
int dw_utf8_to_extra(const unsigned char *p, int *consumed);

enum { TEXT_X = 704, TEXT_Y = 256, FONT_V = 96, CELL_W = 8, CELL_H = 13, DROP_V = 136, PALETTE_V = 216, Z = 5 };
enum { MARK_ROWS = 3, LETTER_H = 7 };
enum { STRIP, LABEL, VALUE, DROP, PALETTES };

/* ---- font: 7 lines a letter ---- */
static const struct { char c; const char *row[LETTER_H]; } LETTERS[] = {
	{ 'A', { ".##.", "#..#", "#..#", "####", "#..#", "#..#", "#..#" } },
	{ 'B', { "###.", "#..#", "#..#", "###.", "#..#", "#..#", "###." } },
	{ 'C', { ".##.", "#..#", "#...", "#...", "#...", "#..#", ".##." } },
	{ 'D', { "###.", "#..#", "#..#", "#..#", "#..#", "#..#", "###." } },
	{ 'E', { "####", "#...", "#...", "###.", "#...", "#...", "####" } },
	{ 'F', { "####", "#...", "#...", "###.", "#...", "#...", "#..." } },
	{ 'G', { ".##.", "#..#", "#...", "#.##", "#..#", "#..#", ".##." } },
	{ 'H', { "#..#", "#..#", "#..#", "####", "#..#", "#..#", "#..#" } },
	{ 'I', { "#", "#", "#", "#", "#", "#", "#" } },
	{ 'J', { "...#", "...#", "...#", "...#", "#..#", "#..#", ".##." } },
	{ 'K', { "#..#", "#..#", "#.#.", "##..", "#.#.", "#..#", "#..#" } },
	{ 'L', { "#...", "#...", "#...", "#...", "#...", "#...", "####" } },
	{ 'M', { "#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#" } },
	{ 'N', { "#..#", "##.#", "##.#", "#.##", "#.##", "#..#", "#..#" } },
	{ 'O', { ".##.", "#..#", "#..#", "#..#", "#..#", "#..#", ".##." } },
	{ 'P', { "###.", "#..#", "#..#", "###.", "#...", "#...", "#..." } },
	{ 'Q', { ".##.", "#..#", "#..#", "#..#", "#..#", "#.#.", ".#.#" } },
	{ 'R', { "###.", "#..#", "#..#", "###.", "#.#.", "#..#", "#..#" } },
	{ 'S', { ".###", "#...", "#...", ".##.", "...#", "...#", "###." } },
	{ 'T', { "#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.." } },
	{ 'U', { "#..#", "#..#", "#..#", "#..#", "#..#", "#..#", ".##." } },
	{ 'V', { "#...#", "#...#", "#...#", ".#.#.", ".#.#.", ".#.#.", "..#.." } },
	{ 'W', { "#...#", "#...#", "#...#", "#.#.#", "#.#.#", "##.##", "#...#" } },
	{ 'X', { "#..#", "#..#", ".##.", ".##.", ".##.", "#..#", "#..#" } },
	{ 'Y', { "#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.." } },
	{ 'Z', { "####", "...#", "..#.", ".##.", ".#..", "#...", "####" } },
	{ '0', { ".##.", "#..#", "#..#", "#..#", "#..#", "#..#", ".##." } },
	{ '1', { ".#.", "##.", ".#.", ".#.", ".#.", ".#.", "###" } },
	{ '2', { ".##.", "#..#", "...#", "..#.", ".#..", "#...", "####" } },
	{ '3', { "###.", "...#", "...#", ".##.", "...#", "...#", "###." } },
	{ '4', { "#..#", "#..#", "#..#", "####", "...#", "...#", "...#" } },
	{ '5', { "####", "#...", "###.", "...#", "...#", "...#", "###." } },
	{ '6', { ".##.", "#...", "#...", "###.", "#..#", "#..#", ".##." } },
	{ '7', { "####", "...#", "...#", "..#.", "..#.", ".#..", ".#.." } },
	{ '8', { ".##.", "#..#", "#..#", ".##.", "#..#", "#..#", ".##." } },
	{ '9', { ".##.", "#..#", "#..#", ".###", "...#", "...#", ".##." } },
	{ 'h', { "#...", "#...", "#...", "###.", "#..#", "#..#", "#..#" } },
	{ '%', { "##..#", "##..#", "...#.", "..#..", ".#...", "#..##", "#..##" } },
	{ '/', { "...#", "...#", "..#.", "..#.", ".#..", "#...", "#..." } },
	{ '-', { "...", "...", "...", "###", "...", "...", "..." } },
	{ '.', { ".", ".", ".", ".", ".", ".", "#" } },
	{ ' ', { "..", "..", "..", "..", "..", "..", ".." } },
};
enum { N_LETTERS = sizeof LETTERS / sizeof LETTERS[0] };
enum { ACUTE, GRAVE, CIRCUMFLEX, TILDE, DIAERESIS, CEDILLA };
static const char *const MARKS[6][2] = { { "..#.", ".#.." }, { ".#..", "..#." }, { ".##.", "#..#" }, { ".#.#", "#.#." }, { "#..#", "...." }, { "..#.", ".#.." } };
static const struct { const char *utf8; char base; uint8_t mark; } ACCENTED[] = {
	{ "\xC3\x81", 'A', ACUTE }, { "\xC3\x89", 'E', ACUTE }, { "\xC3\x8D", 'I', ACUTE }, { "\xC3\x93", 'O', ACUTE }, { "\xC3\x9A", 'U', ACUTE },
	{ "\xC3\x80", 'A', GRAVE }, { "\xC3\x88", 'E', GRAVE }, { "\xC3\x92", 'O', GRAVE },
	{ "\xC3\x82", 'A', CIRCUMFLEX }, { "\xC3\x8A", 'E', CIRCUMFLEX }, { "\xC3\x94", 'O', CIRCUMFLEX },
	{ "\xC3\x83", 'A', TILDE }, { "\xC3\x95", 'O', TILDE }, { "\xC3\x91", 'N', TILDE }, { "\xC3\x9C", 'U', DIAERESIS }, { "\xC3\x87", 'C', CEDILLA },
};
enum { N_ACCENTED = sizeof ACCENTED / sizeof ACCENTED[0], N_GLYPHS = N_LETTERS + N_ACCENTED };
static uint16_t codes[N_GLYPHS];
static uint8_t widths[N_GLYPHS];

/* a drop of sweat, for the tiredness */
static const char *const DROP_ART[11] = {
	"....1....", "...131...", "...121...", "..13221..", "..13221..", ".1322221.", ".1322241.", ".1322241.", ".1222441.", "..12441..", "...111...",
};
/* color 1 of each: the letter; 2: its shadow */
#define RGB(r, g, b) (uint16_t)((r) >> 3 | (g) >> 3 << 5 | (b) >> 3 << 10 | 0x8000)
static uint16_t PALETTE[PALETTES][16] = {
	{ 0, RGB(0x38, 0x38, 0xe0), 0 },
	{ 0, RGB(0xff, 0xef, 0x73), RGB(8, 8, 8) },
	{ 0, RGB(0xd6, 0xd6, 0xd6), RGB(8, 8, 8) },
	{ 0, RGB(8, 24, 64), RGB(0x48, 0xa8, 0xff), RGB(0xe0, 0xf8, 0xff), RGB(0x18, 0x60, 0xd8) },
};

static void dot(uint8_t *cell, int x, int y, int color)
{
	uint8_t *p = &cell[y * CELL_W / 2 + x / 2];
	*p = x & 1 ? (*p & 0x0f) | color << 4 : (*p & 0xf0) | color;
}
static void art(uint8_t *cell, const char *row, int x, int y, int dx, int color)
{
	for (; *row; row++, x++) if (*row == '#') dot(cell, x + dx, y + dx, color);
}
static int letter(char c)
{
	int i;
	for (i = 0; i < N_LETTERS; i++) if (LETTERS[i].c == c) return i;
	return N_LETTERS - 1;
}

static void load_font(void)
{
	static uint8_t cells[N_GLYPHS][CELL_W / 2 * CELL_H], drop[12 / 2 * 11];
	RECT r;
	int i, k, s, used;
	memset(cells, 0, sizeof cells); memset(drop, 0, sizeof drop);
	for (i = 0; i < N_GLYPHS; i++) {
		int acc = i - N_LETTERS, base = acc < 0 ? i : letter(ACCENTED[acc].base), mark = acc < 0 ? -1 : ACCENTED[acc].mark, dx;
		codes[i] = (uint16_t)(acc < 0 ? (uint8_t)LETTERS[i].c : dw_utf8_to_extra((const unsigned char *)ACCENTED[acc].utf8, &used));
		widths[i] = (uint8_t)strlen(LETTERS[base].row[0]);
		dx = widths[i] == 1 ? 1 : 0;                /* the mark is wider than an I */
		if (mark >= 0 && dx) widths[i] = 3;
		for (s = 1; s >= 0; s--) {                  /* the shadow, then the letter */
			for (k = 0; k < LETTER_H; k++) art(cells[i], LETTERS[base].row[k], mark >= 0 ? dx : 0, MARK_ROWS + k, s, 1 + s);
			for (k = 0; k < 2 && mark >= 0; k++) art(cells[i], MARKS[mark][k], 0, mark == CEDILLA ? MARK_ROWS + LETTER_H + k : k, s && mark != CEDILLA, 1 + s);
		}
		setRECT(&r, TEXT_X + i % 32 * CELL_W / 4, TEXT_Y + FONT_V + i / 32 * CELL_H, CELL_W / 4, CELL_H);
		LoadImage(&r, (u_long *)cells[i]);
	}
	for (i = 0; i < 11; i++) for (k = 0; k < 9; k++) if (DROP_ART[i][k] != '.') drop[i * 6 + k / 2] |= (DROP_ART[i][k] - '0') << (k & 1) * 4;
	setRECT(&r, TEXT_X, TEXT_Y + DROP_V, 3, 11);
	LoadImage(&r, (u_long *)drop);
	for (i = 0; i < PALETTES; i++) {
		setRECT(&r, TEXT_X, TEXT_Y + PALETTE_V + i, 16, 1);
		LoadImage(&r, (u_long *)PALETTE[i]);
	}
	DrawSync(0);
}

static int next_glyph(const uint8_t **s)
{
	int code = *(*s)++, i;
	if (code >= 0x80 && **s) code = code << 8 | *(*s)++;
	for (i = 0; i < N_GLYPHS; i++) if (codes[i] == code) return i;
	return N_LETTERS - 1;
}
static int width_of(const char *t)
{
	const uint8_t *s = (const uint8_t *)t;
	int w = 0;
	while (*s) w += widths[next_glyph(&s)] + 1;
	return w ? w - 1 : 0;
}
/* y: top of the letters */
static void write_at(const char *t, int x, int y, int palette)
{
	const uint8_t *s = (const uint8_t *)t;
	while (*s) {
		int g = next_glyph(&s);
		renderRectPolyFT4((int16_t)x, (int16_t)(y - MARK_ROWS), (uint8_t)(widths[g] + 1), CELL_H, (uint8_t)(g % 32 * CELL_W), (uint8_t)(FONT_V + g / 32 * CELL_H),
		                  (int16_t)GetTPage(0, 0, TEXT_X, TEXT_Y), (int16_t)GetClut(TEXT_X, TEXT_Y + PALETTE_V + palette), Z, 0);
		x += widths[g] + 1;
	}
}

/* ---- parts of the page ---- */
static void inset(int x, int y, int w, int h) { renderInsetBox((int16_t)(x + 0xa0), (int16_t)(y + 0x78), (int16_t)w, (int16_t)h, Z); }
static void picture(int x, int y, int w, int h, int u, int v, int palette)
{
	renderRectPolyFT4((int16_t)x, (int16_t)y, (uint8_t)w, (uint8_t)h, (uint8_t)u, (uint8_t)v, 5, (int16_t)GetClut(0x60, 0x1e8 + palette), Z, 0);
}
/* blue letters on a light strip that ends at x (or has its center there) */
static void strip(const char *t, int x, int y, int centered)
{
	const uint8_t *s;
	int w, top = 0;
	t = dwMenuLookup(t);
	for (s = (const uint8_t *)t; *s;) if (next_glyph(&s) >= N_LETTERS) top = 2;      /* room for the accents */
	w = width_of(t) + 4;
	x -= centered ? w / 2 : w;
	write_at(t, x + 2, y + 2, STRIP);
	renderBox((int16_t)x, (int16_t)(y - top), (int16_t)w, (int16_t)(11 + top), 0x4a, 0xde, 0xff, 0, Z);
}
static void condition(const char *name, int y, int percent, int r, int g, int b)
{
	enum { X = -79, W = 26 };
	char t[8];
	int w = (percent < 0 ? -percent : percent) * W / 100;
	if (w > W) w = W;
	write_at(dwMenuLookup(name), -125, y + 2, LABEL);
	sprintf(t, "%d%%", percent);
	write_at(t, -29 - width_of(t), y + 2, VALUE);
	if (w > 0) {
		renderBox(X, (int16_t)(y + 3), (int16_t)w, 1, (uint8_t)(r + (255 - r) / 2), (uint8_t)(g + (255 - g) / 2), (uint8_t)(b + (255 - b) / 2), 0, Z);
		renderBox(X, (int16_t)(y + 2), (int16_t)w, 6, (uint8_t)r, (uint8_t)g, (uint8_t)b, 0, Z);
	}
	inset(X, y + 1, W, 8);
}
static void stat(const char *name, int k, int now, int max, int limit, int w)
{
	int y = 4 + k * 15, len = (max ? max : now) * (w - 4) / limit;
	picture(-17, y, k == 5 ? 10 : 11, 11, 0x93 + k * 11, 0xba, 0x0b);
	write_at(dwMenuLookup(name), -3, y + 2, LABEL);
	renderNumber(0, 35, (int16_t)(y - 3), 4, now, Z);
	if (max) renderNumber(0, 95, (int16_t)(y - 3), 4, max, Z);
	renderBox(36, (int16_t)(y + 8), (int16_t)(len > w - 4 ? w - 4 : len), 2, 0x32, 0xc8, 0xc8, 0, Z);
	inset(34, y + 6, w, 5);
}
static void hours_box(const char *name, const char *t, int y)
{
	enum { X = 92, W = 46 };
	strip(name, X + W / 2, y, 1);
	write_at(t, X + (W - width_of(t)) / 2 + 1, y + 17, VALUE);
	inset(X, y + 13, W, 14);
}

/* hours that a species lives before it evolves (tickPartner in partner_impl.c); 0 = it has no evolution */
static int evolution_hours(int type)
{
	static const uint8_t HOURS[7] = { 0, 6, 24, 72, 144, 96, 0 };
	int level = DIGIMON_DATA[type].level;
	return level >= 1 && level <= 6 && dwEvolutionTargets(type)[0] > 0 ? HOURS[level] : 0;
}

static void profile(int type)
{
	int i, k, w = strlen(DIGIMON_NAME(type)) * 10, cycle = RAISE_DATA[type].sleepCycle;
	picture(-140, -81, 53, 11, 0, 0xcb, 8);
	picture(-140, -12, 53, 11, 0, 0xd6, 8);
	picture(-18, -12, 53, 11, 0, 0xe1, 8);
	picture(52, -62, 25, 8, 0x00, 0xb8, 9);
	picture(9, -62, 25, 8, 0x19, 0xb8, 9);
	picture(85, -62, 25, 8, 0x32, 0xb8, 9);
	strip("NAME", -113, -66, 0);
	strip("DIGI", -113, -50, 0);
	strip("AGE", -113, -34, 0);
	strip("WEIGHT", -49, -34, 0);
	strip("MISTAKES", 25, -34, 0);
	strip("BATTLES", 98, -34, 0);
	renderString(0, -109, -66, 72, 12, 0, 0x3c, Z, 0);
	renderString(0, -108, -50, (int16_t)(w > 120 ? 120 : w), 12, 0, 0x48, Z, 0);
	renderNumber(0, -109, -34, 2, PARTNER_PARA.age, Z);
	renderNumber(0, -43, -34, 2, PARTNER_PARA.weight, Z);
	renderNumber(0, 30, -34, 2, PARTNER_PARA.careMistakes > 99 ? 99 : PARTNER_PARA.careMistakes, Z);
	renderNumber(0, 102, -34, 4, PARTNER_PARA.battles > 9999 ? 9999 : PARTNER_PARA.battles, Z);
	for (i = k = 0; i < 3; i++) {
		int special = DIGIMON_DATA[type].special[i];
		if (special == 0xff) continue;
		renderRectPolyFT4((int16_t)(9 + k), -51, 12, 12, (uint8_t)((PLAYTIME_FRAMES % 10 < 5 ? 0 : 12) + special * 24 + 0x24), 0x80, 5,
		                  special >= 2 && special <= 4 ? 0x7a46 : special == 5 ? 0x7a86 : 0x7a06, Z, 0);
		k += 12;
	}
	if (DIGIMON_DATA[type].type) renderRectPolyFT4(59, -51, 12, 12, (uint8_t)((DIGIMON_DATA[type].type - 1) * 12), 0x80, 5, 0x7a06, Z, 0);
	if (cycle == 5) renderString(0, 85, -51, 48, 12, 0xcc, 0x30, Z, 0);
	else if (cycle < 5) renderString(0, 85, -51, 48, 12, (uint8_t)(cycle * 48), 0x18, Z, 0);
	inset(-110, -68, 98, 14);
	inset(-110, -52, 244, 14);
	inset(-110, -36, 26, 14);
	inset(-46, -36, 26, 14);
	inset(28, -36, 22, 14);
	inset(101, -36, 33, 14);
}

void dwStatusRender(void)
{
	const PartnerPara *p = &PARTNER_PARA;
	int type = ENTITY_TABLE[1]->type, hours, i;
	char t[24];
	if (MENU_STATE == 0) {
		if (drawDigimonStatsStrings() == 1 && MOD_RENDER_PASS == 0) {
			load_font();
			MENU_STATE = 1;
		}
		return;
	}
	if (MENU_STATE != 1) return;
	renderSeparatorLines(STATS_VIEW_LINES, 6, Z);
	profile(type);
	for (i = 0; i < 3; i++) {
		if (i < PARTNER_ENTITY.lives) renderRectPolyFT4((int16_t)(i * 14 - 71), -12, 12, 11, 0xe8, 0x8c, 5, 0x7b86, Z, 0);
		renderRectPolyFT4((int16_t)(i * 14 - 71), -12, 12, 11, 0xf4, 0x8c, 5, 0x7b86, Z, 0);
	}
	renderDigimonStatusConditions(p->condition);
	renderRectPolyFT4(-137, 34, 9, 11, 0, DROP_V, (int16_t)GetTPage(0, 0, TEXT_X, TEXT_Y), (int16_t)GetClut(TEXT_X, TEXT_Y + PALETTE_V + DROP), Z, 0);
	picture(-138, 49, 11, 11, p->happiness >= 0 ? 0 : 0x0b, 0xf4, 10);
	picture(-138, 64, 11, 11, p->discipline >= 50 ? 0x16 : 0x21, 0xf4, 10);
	picture(-138, 79, 9, 11, 0x2c, 0xf4, 10);
	picture(-137, 79, 9, 11, 0xf0, 0xa5, 10);
	condition("TIREDNESS", 34, p->tiredness, 0x5a, 0xd2, 0x6e);
	condition("HAPPINESS", 49, p->happiness, p->happiness < 0 ? 0xd2 : 0xf0, p->happiness < 0 ? 0x3c : 0x82, p->happiness < 0 ? 0x32 : 0xc8);
	condition("DISCIPLINE", 64, p->discipline, 0x46, 0x82, 0xf0);
	condition("VIRUS", 79, p->virusBar * 100 / 16, 0xc8, 0xc8, 0x3c);
	stat("HP", 0, PARTNER_ENTITY.digimonEntity.stats.current.currentHP, PARTNER_ENTITY.digimonEntity.stats.base.hp, 9999, 104);
	stat("MP", 1, PARTNER_ENTITY.digimonEntity.stats.current.currentMP, PARTNER_ENTITY.digimonEntity.stats.base.mp, 9999, 104);
	stat("OFFENSE", 2, PARTNER_ENTITY.digimonEntity.stats.base.off, 0, 999, 54);
	stat("DEFENSE", 3, PARTNER_ENTITY.digimonEntity.stats.base.def, 0, 999, 54);
	stat("SPEED", 4, PARTNER_ENTITY.digimonEntity.stats.base.speed, 0, 999, 54);
	stat("BRAINS", 5, PARTNER_ENTITY.digimonEntity.stats.base.brain, 0, 999, 54);
	sprintf(t, "%dh", p->remainingLifetime);
	hours_box("LIFETIME", t, 33);
	hours = evolution_hours(type);
	if (hours) sprintf(t, "%d/%dh", p->evoTimer, hours);
	else strcpy(t, "---");
	hours_box("EVOLUTION", t, 67);
	renderDigiviceEntity(ENTITY_TABLE[1], 1);
}
