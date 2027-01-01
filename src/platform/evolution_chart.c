/* Chart of the player menu with the expanded evolutions: every species that can be a partner, in a
 * band of color for each level, and the page of a species with all its links. With the option off the
 * game shows its own chart.
 *
 * The bands are filled from the table of species, so a new species appears by itself. A band has as
 * many columns of 8 as it needs. In widescreen the box grows into the margins; what does not fit
 * scrolls sideways with the cursor (4:3).
 *
 * The icons go to the lower part of the text page of the menu, which the chart does not use and the
 * other pages clear for themselves.
 *
 * Compiled with the decomp (see tools/build_game.sh); called by patch 0037. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <dw/types.h>
#include <dw/ids.h>
#include <dw/params.h>
#include <dw/entity.h>
#include <dw/partner.h>
#include <dw/evl.h>
#include <dw/ui.h>
#include "evolution_tree.h"

extern int8_t MENU_STATE;
extern uint32_t CHANGED_INPUT;
extern int32_t PLAYTIME_FRAMES;
extern char *CARD_CHART_LABELS[5];
int32_t isKeyDown(int32_t mask);
void playSound(int32_t vab, uint32_t sound);
int32_t hasDigimonRaised(int32_t type);
int32_t isUIBoxAvailable(int32_t id);
void renderRectPolyFT4(int16_t x, int16_t y, uint8_t w, uint8_t h, uint8_t u, uint8_t v, int16_t tpage, int16_t clut, int32_t z, int8_t flag);
void renderBorderBox(int16_t x, int16_t y, int16_t w, int16_t h, int32_t c1, int32_t c2, uint8_t r, uint8_t g, uint8_t b, int32_t z);
void renderInsetBox(int16_t x, int16_t y, int16_t w, int16_t h, int32_t z);
void renderBox(int16_t x, int16_t y, int16_t w, int16_t h, uint8_t r, uint8_t g, uint8_t b, uint8_t flags, int32_t z);
void renderString(uint8_t color, int16_t x, int16_t y, int16_t w, int16_t h, uint8_t u, uint8_t v, long z, int32_t shadow);
void drawLine2P(int32_t color, int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t z, int32_t flag);
void drawString(char *str, int32_t x, int32_t y);
void clearTextSubArea(RECT *rect);
int dwStringWidth(const char *str);
int dw_ws_margin_px(void);
void dw_hud_begin(int side);
void dw_hud_end(void);
extern unsigned char *GsGetWorkBase(void);
int dw_pgxp_lookup_id(const void *addr, uint32_t val, float *x, float *y, float *z, uint32_t *id);

enum { ROWS = 8, CELL = 19, PAD = 3, GAP = 4, TOP = -82, LEVELS = 6, MAX_SPECIES = 256 };
enum { TEXT_X = 704, TEXT_Y = 256, ICONS_V = 72, FRAME2_V = 200, PALETTES_V = 220 };
enum { FOOTER_V = 12, TITLE_V = 24, NAME_V = 48, LEVEL_V = 60, ZC = 5, ZD = 4 };
enum { UP = 0x1000, RIGHT = 0x2000, DOWN = 0x4000, LEFT = 0x8000, L1 = 4, R1 = 8, CROSS = 0x40, TRIANGLE = 0x10 };

typedef struct { uint8_t r, g, b; int32_t light, dark; } BandColor;      /* lines are 0xBBGGRR */
static const BandColor COLORS[LEVELS] = {
	{ 0xa5, 0x5a, 0x73, 0xaaa0c8, 0x5a3c8c },   /* Fresh */
	{ 0x6e, 0x2d, 0x5a, 0xa078a5, 0x46144b },   /* In-Training */
	{ 0x0f, 0x50, 0x82, 0xc88250, 0x5f370a },   /* Rookie */
	{ 0x00, 0x87, 0x41, 0x6eaf5a, 0x285a00 },   /* Champion */
	{ 0xaf, 0x64, 0x2d, 0x6996d2, 0x1e4178 },   /* Ultimate */
	{ 0x9b, 0x23, 0x28, 0x6e6ed7, 0x14146e },   /* Mega */
};
static char LEVEL_NAMES[LEVELS][12] = { "Fresh", "In-Training", "Rookie", "Champion", "Ultimate", "Mega" };

typedef struct { int16_t type, x, y, col; } Cell;                       /* x from the start of the chart */
static Cell cells[MAX_SPECIES];
static struct { int16_t x, w; } bands[LEVELS];
static int n_cells, n_cols, content_w, cursor, scroll, want_y, shown = -1, frame2_of;
static struct { uint8_t u, v, palette; } icons[MAX_SPECIES];

int dw_chart_full;
int32_t dwChartRaised(int32_t type) { return dw_chart_full || hasDigimonRaised(type); }        /* also for the original chart */
static int raised(int type) { return dwChartRaised(type) || type == PARTNER_ENTITY.digimonEntity.entity.type; }

/* each band in the order of the species' numbers, column by column */
static void layout(void)
{
	int level, x = 0, t, n, k;
	n_cells = n_cols = 0;
	for (level = 1; level <= LEVELS; level++) {
		int first = n_cells, cols, step;
		for (t = 1; t < NUM_DIGIMON && t < MAX_SPECIES && n_cells < 128; t++)
			if (dw_is_partner_species(t) && DIGIMON_DATA[t].level == level) { cells[n_cells].type = (int16_t)t; n_cells++; }
		n = n_cells - first;
		cols = n ? (n + ROWS - 1) / ROWS : 1;
		step = n * 2 <= ROWS ? 2 : 1;                   /* few: with space between them */
		for (k = 0; k < n; k++) {
			Cell *c = &cells[first + k];
			c->col = (int16_t)(n_cols + k / ROWS);
			c->x = (int16_t)(x + PAD + k / ROWS * CELL);
			c->y = (int16_t)(TOP + PAD + k % ROWS * step * CELL);
		}
		n_cols += cols;
		bands[level - 1].x = (int16_t)x;
		bands[level - 1].w = (int16_t)(cols * CELL + 2 * PAD - 1);
		x += bands[level - 1].w + GAP;
	}
	content_w = x - GAP;
}

static int box_width(void)
{
	int m = dw_ws_margin_px(), max = m > 0 ? 320 + 2 * m - 12 : 300;
	return content_w + 20 < (m > 0 ? 352 : 300) ? (m > 0 ? 352 : 300) : content_w + 20 < max ? content_w + 20 : max;
}
static int view_w(void) { return box_width() - 20; }

/* ---- icons ---- */
static void upload(int type, int frame, int u, int v)
{
	static uint8_t pixels[16][8];
	RECT r;
	icons[type].palette = (uint8_t)dw_species_icon(type, frame, pixels);
	setRECT(&r, TEXT_X + u / 4, TEXT_Y + v, 4, 16);
	LoadImage(&r, (u_long *)pixels);
	DrawSync(0);
}
static void load_icons(void)
{
	RECT r;
	int k;
	for (k = 0; k < DW_ICON_PALETTES; k++) {
		setRECT(&r, TEXT_X + k / 32 * 16, TEXT_Y + PALETTES_V + k % 32, 16, 1);
		LoadImage(&r, (u_long *)dw_icon_palette(k));
	}
	for (k = 0; k < n_cells; k++) {
		int t = cells[k].type;
		icons[t].u = (uint8_t)(k % 16 * 16); icons[t].v = (uint8_t)(ICONS_V + k / 16 * 16);
		upload(t, 0, icons[t].u, icons[t].v);
	}
	frame2_of = 0;
}
static void icon(int type, int x, int y, int z, int frame)
{
	int second = frame && type == frame2_of;
	renderRectPolyFT4((int16_t)x, (int16_t)y, 16, 16, second ? 0 : icons[type].u, second ? FRAME2_V : icons[type].v,
	                  (int16_t)GetTPage(0, 0, TEXT_X, TEXT_Y), (int16_t)GetClut(TEXT_X + icons[type].palette / 32 * 16, TEXT_Y + PALETTES_V + icons[type].palette % 32), z, 0);
}
static void cell_box(int x, int y, int z) { renderBorderBox((int16_t)(x - 1 + 0xa0), (int16_t)(y - 1 + 0x78), 0x12, 0x12, 0xbebebe, 0x3c3c3c, 0x87, 0x87, 0x87, z); }

/* ---- text ---- */
static void text(char *s, int v)
{
	RECT r;
	setRECT(&r, 0, v, 256, 12);
	clearTextSubArea(&r);
	drawString(s, 0, v);
}
static char *name_of(int type) { return raised(type) ? DIGIMON_NAME(type) : "?????"; }
static void show_name(void)
{
	int type = cells[cursor].type;
	if (shown == type) return;
	shown = type;
	text(name_of(type), NAME_V);
	text(LEVEL_NAMES[DIGIMON_DATA[type].level - 1], LEVEL_V);
	upload(type, 1, 0, FRAME2_V);
	frame2_of = type;
}
static void centered(char *s, int y, int v, int z)
{
	int w = dwStringWidth(s) + 2;
	renderString(0, (int16_t)(-w / 2), (int16_t)y, (int16_t)w, 12, 0, (uint8_t)v, z, 0);
}

/* ---- cursor ---- */
static void follow(void)
{
	int v = view_w(), x = cells[cursor].x, k, max = content_w - v;
	if (max <= 0) { scroll = 0; return; }
	for (k = 0; k < LEVELS; k++) if (x >= bands[k].x && x < bands[k].x + bands[k].w) break;
	if (x - PAD - 1 < scroll) scroll = x - PAD - 1 < bands[k].x + CELL ? bands[k].x : x - 2;
	if (x + CELL + PAD > scroll + v) scroll = x + CELL + PAD - v;
	if (scroll > max) scroll = max;
	if (scroll < 0) scroll = 0;
}
static int nearest_in(int col)
{
	int k, best = -1;
	for (k = 0; k < n_cells; k++)
		if (cells[k].col == col && (best < 0 || abs(cells[k].y - want_y) < abs(cells[best].y - want_y))) best = k;
	return best;
}
static void move(void)
{
	int old = cursor, c = cells[cursor].col, dir = 0, k, level = DIGIMON_DATA[cells[cursor].type].level;
	if (CHANGED_INPUT & LEFT) dir = -1;
	if (CHANGED_INPUT & RIGHT) dir = 1;
	if (dir) {
		for (c += dir; c >= 0 && c < n_cols; c += dir) if ((k = nearest_in(c)) >= 0) { cursor = k; break; }
	} else if (CHANGED_INPUT & (UP | DOWN)) {
		k = cursor + (CHANGED_INPUT & UP ? -1 : 1);
		if (k >= 0 && k < n_cells && cells[k].col == c) cursor = k;
		want_y = cells[cursor].y;
	} else if (CHANGED_INPUT & (L1 | R1)) {     /* first column of the band before or after */
		dir = CHANGED_INPUT & L1 ? -1 : 1;
		for (level += dir; level >= 1 && level <= LEVELS; level += dir) {
			for (k = 0; k < n_cells && DIGIMON_DATA[cells[k].type].level != level; k++) ;
			if (k < n_cells) { cursor = nearest_in(cells[k].col); break; }
		}
	}
	if (cursor != old) playSound(0, 2);
	follow();
}

/* ---- page of a species ---- */
static int links_from[NUM_DIGIMON], links_to[32], n_from, n_to;

static void find_links(int type)
{
	int t, k;
	DigimonId *to = dwEvolutionTargets(type);
	for (n_to = 0; n_to < 32 && to[n_to] > 0; n_to++) links_to[n_to] = to[n_to];
	n_from = 0;
	for (k = 0; k < n_cells; k++) {
		t = cells[k].type;
		for (to = dwEvolutionTargets(t); *to > 0 && *to != type; to++) ;
		if (*to > 0) links_from[n_from++] = t;
	}
}

/* place k of n beside the center: up to 8 in one curve, more in two */
static void place_link(int k, int n, int *x, int *y)
{
	int outer = n > 8 ? (n + 1) / 2 : n, inner = n - outer, in, i, m;
	float step, dy;
	in = n > 8 && (k & 1);
	i = n > 8 ? k / 2 : k; m = in ? inner : outer;
	step = 152.0f / (outer > 6 ? outer : 6);
	dy = (i - (m - 1) / 2.0f) * step;
	if (in && inner == outer) dy += step / 2;
	*y = (int)lrintf(dy);
	*x = (int)lrintf((in ? 58 : 92) + 26 * sqrtf(1 - dy * dy / (84.0f * 84.0f)));
}

static const int32_t TO_COLORS[6][2] = {                     /* line, edge: the ones of the original page */
	{ 0x02e8fb, 0x009aec }, { 0x00b600, 0x006400 }, { 0xb8ae00, 0x8e6f00 },
	{ 0xc83c00, 0x8c1e00 }, { 0xa000be, 0x6e006e }, { 0x1e00be, 0x1e1e82 },
};
enum { CENTER_Y = -10 };

static void line(int32_t c, int32_t edge, int x0, int y0, int x1, int y1)
{
	drawLine2P(edge, x0, y0 - 1, x1, y1 - 1, ZD, 0);
	drawLine2P(c, x0, y0, x1, y1, ZD, 0);
	drawLine2P(edge, x0, y0 + 1, x1, y1 + 1, ZD, 0);
}
/* what is added first is drawn on top: lines, icons, boxes, panel */
static void draw_side(const int *types, int n, int side)
{
	int k, x, y;
	for (k = 0; k < n; k++) {
		int32_t c = side < 0 ? 0x0794e3 : TO_COLORS[k % 6][0], e = side < 0 ? 0x0065db : TO_COLORS[k % 6][1];
		int from_y = CENTER_Y + (n > 1 ? (2 * k - (n - 1)) * 7 / (n - 1) : 0), end;
		place_link(k, n, &x, &y);
		y += CENTER_Y;
		end = n > 8 ? 52 : x - 16;
		line(c, e, side * 10, from_y, side * 26, from_y);
		line(c, e, side * 26, from_y, side * end, y);
		line(c, e, side * end, y, side * (x - 8), y);
	}
	for (k = 0; k < n; k++) {
		place_link(k, n, &x, &y);
		y += CENTER_Y;
		if (raised(types[k])) icon(types[k], side * x - 8, y - 8, ZD, 0);
		cell_box(side * x - 8, y - 8, ZD);
	}
	x = n > 8 ? 52 : 82;
	renderInsetBox((int16_t)((side < 0 ? -134 : x) + 0xa0), (int16_t)(CENTER_Y - 74 + 0x78), (int16_t)(134 - x), 148, ZD);
}

static void render_page(void)
{
	int type = cells[cursor].type;
	dw_hud_begin(4);
	draw_side(links_from, n_from, -1);
	draw_side(links_to, n_to, 1);
	icon(type, -8, CENTER_Y - 8, ZD, PLAYTIME_FRAMES % 20 < 10);
	cell_box(-8, CENTER_Y - 8, ZD);
	renderString(3, -0x14, -0x4f, 0x24, 12, 0, TITLE_V, ZD, 0);
	centered(LEVEL_NAMES[DIGIMON_DATA[type].level - 1], 0x40, LEVEL_V, ZD);
	centered(name_of(type), 0x50, NAME_V, ZD);
	renderInsetBox(0xa0 - 30, 0x78 - 0x46, 60, 4, ZD);
	renderInsetBox(0xa0 - 24, CENTER_Y - 24 + 0x78, 48, 48, ZD);
	renderInsetBox(0xa0 - 46, 0x78 + 0x4a, 92, 4, ZD);
	renderInsetBox(0xa0 - 62, 0x78 + 0x5a, 124, 4, ZD);
	dw_hud_end();
}

/* ---- hooks of the player menu (patch 0037) ---- */
int32_t dwChartOn(void) { return dw_expanded; }

/* a box that does not fit in the screen of the PS1 goes into the margins (the options of an item open
 * over the left column of the wide inventory) */
int32_t dwBoxWide(int32_t box)
{
	RECT *r = &UI_BOX_DATA[box].finalPos;
	return r->x < -160 || r->x + r->w > 160;
}

/* width of the box of the chart, and of the other pages of the menus with it (src/platform/menu_pages.c) */
int dwChartBoxWidth(void)
{
	int w = 300;
	if (dw_ws_margin_px() <= 0) return w;
	if (dw_expanded) {
		if (!n_cells) layout();
		w = box_width();
	}
	return w > 352 ? w : 352;
}
/* start of the small rectangle that opens into the page */
static void cell_rect(RECT *r) { setRECT(r, -view_w() / 2 + cells[cursor].x - scroll + 3, cells[cursor].y + 3, 10, 10); }

void dwChartTick(void)
{
	RECT from, to;
	if (!n_cells) return;
	if (MENU_STATE == 2) {
		move();
		show_name();
		if (isKeyDown(CROSS)) {
			if (!raised(cells[cursor].type)) playSound(0, 4);
			else if (isUIBoxAvailable(2) == 1) {
				find_links(cells[cursor].type);
				cell_rect(&from);
				setRECT(&to, -box_width() / 2, -0x59, box_width(), 0xbe);
				createAnimatedUIBox(2, 1, 0, &to, &from, NULL, (RenderFunction)render_page);
				playSound(0, 3);
				MENU_STATE = 3;
			}
		}
	} else if (MENU_STATE == 3 && isKeyDown(TRIANGLE)) {
		cell_rect(&from);
		removeAnimatedUIBox(2, &from);
		playSound(0, 3);
		MENU_STATE = 2;
	}
}

/* for the scenarios: everything in the chart is drawn at whole pixels, so a position with a fraction was left by
 * something else drawn before at the same address, and would make an icon shake */
int dw_chart_shake;
static void count_shake(const uint32_t *from, const uint32_t *to)
{
	float x, y, z;
	uint32_t id;
	for (; from < to; from++) dw_chart_shake += dw_pgxp_lookup_id(from, *from, &x, &y, &z, &id);
}

static void open_chart(void)
{
	RECT r;
	int k;
	dw_chart_shake = 0;
	layout();
	setRECT(&r, 0, 12, 256, 216);
	clearTextSubArea(&r);
	drawString(CARD_CHART_LABELS[1], 0, FOOTER_V);
	drawString(CARD_CHART_LABELS[2], 0, TITLE_V);
	load_icons();
	for (cursor = k = 0; k < n_cells; k++) if (cells[k].type == PARTNER_ENTITY.digimonEntity.entity.type) cursor = k;
	want_y = cells[cursor].y;
	shown = -1;
	follow();
}

void dwChartRender(void)
{
	extern int32_t MOD_RENDER_PASS;
	int v = view_w(), left = -v / 2, right = (box_width() - 300) / 2 + 14, k;
	uint32_t *start;
	if (MENU_STATE == 0) {
		if (MOD_RENDER_PASS) return;
		open_chart();
		MENU_STATE = 1;
	}
	follow();                                        /* the widescreen option may have changed */
	dw_hud_begin(4);
	start = (uint32_t *)GsGetWorkBase();
	if (MENU_STATE >= 2) {
		renderRectPolyFT4((int16_t)(left + cells[cursor].x - scroll - 4), (int16_t)(cells[cursor].y - 1), 24, 20, 0, 0xe8, 0x18, 0x7dc7, ZC, 0);
		if (shown == cells[cursor].type) renderString(0, (int16_t)left, 0x54, 150, 12, 0, NAME_V, ZC, 0);
	}
	for (k = 0; k < n_cells; k++) {
		int x = cells[k].x - scroll;
		if (x < 1 || x + 17 > v) continue;
		if (raised(cells[k].type)) icon(cells[k].type, left + x, cells[k].y, ZC, k == cursor && MENU_STATE >= 2 && PLAYTIME_FRAMES % 10 < 5);
		cell_box(left + x, cells[k].y, ZC);
	}
	for (k = 0; k < LEVELS; k++) {
		int x0 = bands[k].x - scroll, x1 = x0 + bands[k].w;
		const BandColor *c = &COLORS[k];
		if (x0 < 0) x0 = 0;
		if (x1 > v) x1 = v;
		if (x1 > x0) renderBorderBox((int16_t)(left + x0 + 0xa0), TOP + 0x78, (int16_t)(x1 - x0), ROWS * CELL + 2 * PAD - 1, c->light, c->dark, c->r, c->g, c->b, ZC);
	}
	if (content_w > v) {                             /* where in the chart the view is */
		renderBox((int16_t)(left + scroll * v / content_w), 0x4e, (int16_t)(v * v / content_w), 2, 0x9b, 0xd2, 0xe6, 0, ZC);
		renderBox((int16_t)left, 0x4e, (int16_t)v, 2, 0x14, 0x1e, 0x28, 0, ZC);
	}
	renderString(0xf, (int16_t)(right - 0x1a), 0x54, 12, 12, 0, FOOTER_V, ZC, 1);
	renderString(0, (int16_t)(right - 0xe), 0x54, 0x3c, 12, 12, FOOTER_V, ZC, 1);
	renderString(7, (int16_t)(right + 0x3a), 0x54, 12, 12, 0x48, FOOTER_V, ZC, 1);
	renderString(0, (int16_t)(right + 0x46), 0x54, 0x3c, 12, 0x54, FOOTER_V, ZC, 1);
	count_shake(start, (uint32_t *)GsGetWorkBase());
	dw_hud_end();
}
