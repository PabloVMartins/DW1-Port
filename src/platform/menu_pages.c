/* Pages of the player and Digimon menus in widescreen: the box is as wide as the one of the chart, and
 * what is inside spreads over it.
 *
 * The game draws each page around the center of the screen, for a box of 300 pixels. The page is drawn as
 * always; then what it left in the packet area moves sideways, by columns. A column is a part of the page
 * (LIST below) with how much of the extra width of a side it moves: -100 stays with the left edge of the
 * box, 100 with the right one. The ends of a line, and of a plain box, move with the column that each one
 * is in, so a separator reaches the edges; a picture or a letter goes whole.
 *
 * Compiled with the decomp (see tools/build_game.sh); called by patches 0055 and 0056. */
#include <dw/types.h>
#include <dw/ui.h>

extern int8_t MENU_STATE;
extern unsigned char *GsGetWorkBase(void);
int dwChartBoxWidth(void);
int dw_gp0_words(const uint32_t *w, int n);
int dw_pgxp_lookup_id(const void *addr, uint32_t val, float *x, float *y, float *z, uint32_t *id);
void dw_pgxp_move(const void *addr, uint32_t old, uint32_t val, float x, float y);
void dw_hud_begin(int side);
void dw_hud_end(void);
void dw_tween_cut(void);

/* from the first one that contains the point; pitch: a grid whose cells of this width keep their shape */
typedef struct { int16_t y0, y1, x0, x1, move, pitch; } Column;
enum { MIN = -999, MAX = 999, EDGE = 145, HALF = 150, TABS_Y = -0x59 };
#define LIST static const Column

LIST PLAYER[] = {
	{ MIN, -66, MIN, MAX, -70 },                    /* name */
	{ MIN, MAX, MIN, -42, -30 },                    /* line at the right of the tamer */
	{ MIN, MAX, -42, 32, -20 },
	{ MIN, MAX, 32, MAX, 45 },
	{ 0 } };
LIST MEDALS[] = {
	{ MIN, -68, MIN, MAX, 0 },                      /* title */
	{ -68, 17, 66, MAX, 65 },                       /* line at the left of the big medal */
	{ -68, 11, -128, 66, 0, 38 },
	{ 17, 36, MIN, 0, -55 }, { 17, 36, 0, MAX, 70 },/* name */
	{ 36, 79, MIN, MAX, -60 },
	{ 79, MAX, MIN, 40, 0 }, { 79, MAX, 40, MAX, 40 },
	{ 0 } };
LIST CARDS[] = {
	{ -68, 80, -132, MAX, 0, 24 },
	{ 80, MAX, 40, MAX, 40 },
	{ 0 } };
LIST STATUS[] = {
	{ MIN, -70, MIN, MAX, -85 },
	{ -70, -40, MIN, -30, -85 }, { -70, -40, -30, -11, -20 }, { -70, -40, -11, 45, 20 }, { -70, -40, 45, MAX, 65 },
	{ -40, -18, MIN, -83, -85 }, { -40, -18, -83, -19, -45 }, { -40, -18, -19, 51, 10 }, { -40, -18, 51, MAX, 65 },
	{ -18, 0, MIN, -80, -85 }, { -18, 0, -80, -30, -50 },
	{ 0, 20, MIN, -30, -75 },                       /* what the partner needs */
	{ 20, MAX, MIN, -80, -85 }, { 20, MAX, -80, -52, -55 }, { 20, MAX, -52, -30, -35 },
	{ -18, MAX, -30, 33, -18 },                     /* line in the middle, names of the parameters */
	{ -18, MAX, 33, MAX, 60 },
	{ 0 } };
#define MOVES_TOP \
	{ MIN, -22, MIN, -135, -100 }, { MIN, -22, -135, 5, -80 }, \
	{ MIN, -22, 5, 50, 55 }, { MIN, -22, 50, 56, 58 }, { MIN, -22, 56, 90, 70 }, { MIN, -22, 90, 115, 88 }, { MIN, -22, 115, MAX, 100 }
LIST MOVES[] = {
	MOVES_TOP,
	{ -22, 21, MIN, -135, -100 }, { -22, 21, -135, 5, -80 },
	{ -22, 21, 5, 50, 55 }, { -22, 21, 50, 90, 70 }, { -22, 21, 90, 115, 88 }, { -22, 21, 115, MAX, 100 },
	{ 21, MAX, MIN, MAX, -80 },
	{ 0 } };
LIST MOVES_CHANGE[] = {
	MOVES_TOP,
	{ -22, MAX, MIN, -78, -70 },                    /* title, help */
	{ -22, MAX, -78, -45, -30 },
	{ -22, MAX, -45, 99, 0, 18 },
	{ -22, MAX, 99, MAX, 80 },
	{ 0 } };
LIST MOVES_HELP[] = { { MIN, MAX, MIN, MAX, -60 }, { 0 } };

enum { P_PLAYER, P_CHART, P_MEDALS, P_CARDS, P_STATUS, P_MOVES };

static int extra, page = -1, nested;
static unsigned char *start, *part_from;
static struct { unsigned char *a, *b; int move; } parts[4];   /* drawn as a whole: a model, a panel over the page */
static int n_parts, part_move;

static int share(int move) { return (extra * move + (move < 0 ? -50 : 50)) / 100; }

static int moved(const Column *c, int x, int y)
{
	if (y < TABS_Y) return -extra;
	if (!c) return 0;
	if (x <= -EDGE) return -extra;
	if (x >= EDGE) return extra;
	for (; c->y0 || c->y1; c++)
		if (y >= c->y0 && y < c->y1 && x >= c->x0 && x < c->x1)
			return c->pitch ? share((c->x0 + (x - c->x0) / c->pitch * c->pitch + c->pitch / 2) * 100 / HALF) : share(c->move);
	return 0;
}

static int px(uint32_t v) { return (int32_t)(v << 21) >> 21; }
static int py(uint32_t v) { return px(v >> 16); }
static void shift(uint32_t *w, int d)
{
	uint32_t v = *w, n = (v & 0xffff0000u) | (uint16_t)(px(v) + d), id;
	float x, y, z;
	if (!d) return;
	if (dw_pgxp_lookup_id(w, v, &x, &y, &z, &id)) dw_pgxp_move(w, v, n, x + d, y);
	*w = n;
}

static void command(uint32_t *w, int words, const Column *c, const int *whole)
{
	uint32_t code = w[0] >> 24;
	int at[8], n = 0, i = 1, k, x, y, d;
	if (code >= 0x60 && code < 0x80) {
		x = px(w[1]); y = py(w[1]);
		d = whole ? *whole : moved(c, x, y);
		if (!whole && !(code & 0x1c)) {         /* plain box: each side with its column */
			int r = moved(c, x + (int16_t)w[2], y);
			w[2] = (w[2] & 0xffff0000u) | (uint16_t)((int16_t)w[2] + r - d);
		}
		shift(&w[1], d);
		return;
	}
	if (code < 0x20 || code >= 0x60 ) return;
	if (code < 0x40) {
		for (k = 0; k < (code & 8 ? 4 : 3); k++) {
			if (k && code & 0x10) i++;
			at[n++] = i++;
			if (code & 4) i++;
		}
	} else if (code & 8) {                          /* line of several points, with a mark at the end */
		for (; i < words - 1 && n < 8; i += code & 0x10 ? 2 : 1) at[n++] = i;
		if (!n) return;
	} else {
		at[n++] = i++;
		if (code & 0x10) i++;
		at[n++] = i;
	}
	x = px(w[at[0]]); y = py(w[at[0]]);
	for (k = 1; k < n; k++) {
		if (px(w[at[k]]) < x) x = px(w[at[k]]);
		if (py(w[at[k]]) < y) y = py(w[at[k]]);
	}
	for (k = 0; k < n; k++) shift(&w[at[k]], whole ? *whole : moved(c, code & 4 && code < 0x40 ? x : px(w[at[k]]), y));
}

static void spread(unsigned char *from, unsigned char *to, const Column *c)
{
	uint32_t *a = (uint32_t *)from, *b = (uint32_t *)to;
	while (a < b) {
		int len = (int)(a[0] >> 24), i, k;
		const int *whole = NULL;
		if (a + 1 + len > b) break;
		for (k = 0; k < n_parts; k++) if ((unsigned char *)a >= parts[k].a && (unsigned char *)a < parts[k].b) whole = &parts[k].move;
		for (i = 1; i <= len; i += k > 0 ? k : 1) {
			k = dw_gp0_words(a + i, len + 1 - i);
			command(a + i, k, c, whole);
		}
		a += 1 + len;
	}
}

/* ---- hooks (patch 0055) ---- */

/* the box, when it opens and in each frame (the widescreen option may change) */
void dwMenuBoxSize(RECT *r)
{
	int w = dwChartBoxWidth();
	r->x = (int16_t)(-w / 2); r->w = (int16_t)w;
}

/* p: page of the player menu, or 4 + page of the Digimon menu */
void dwMenuPageBegin(int32_t p)
{
	RECT *r = &UI_BOX_DATA[1].finalPos;
	int w = r->w;
	dwMenuBoxSize(r);
	if (p != page || r->w != w) dw_tween_cut();     /* another page: nothing slides from the one before */
	page = p;
	extra = (r->w - 300) / 2;
	n_parts = 0;
	nested = 1;
	dw_hud_begin(4);
	start = GsGetWorkBase();
}

void dwMenuPageEnd(void)
{
	const Column *c = NULL;
	nested = 0;
	switch (page) {
	case P_PLAYER: c = PLAYER; break;
	case P_MEDALS: c = MEDALS; break;
	case P_CARDS: c = CARDS; break;
	case P_STATUS: c = STATUS; break;
	case P_MOVES: c = MENU_STATE >= 7 ? MOVES_HELP : MENU_STATE == 6 ? MOVES_CHANGE : MOVES; break;
	}
	if (extra > 0) spread(start, GsGetWorkBase(), c);
	dw_hud_end();
}

/* what is drawn from here to the end of the part goes as a whole */
void dwMenuPartBegin(int32_t move) { part_from = GsGetWorkBase(); part_move = move; }
void dwMenuPartEnd(void)
{
	if (!nested || n_parts == 4) return;
	parts[n_parts].a = part_from; parts[n_parts].b = GsGetWorkBase(); parts[n_parts++].move = share(part_move);
}
/* models: 0 = the tamer, 1 = the partner, 2 = the medal */
void dwMenuModelBegin(int32_t which) { dwMenuPartBegin(which == 0 ? -60 : which == 1 ? -58 : 82); }

/* the inventory: extra width of each of its two columns; a width of the original is 304 */
void dwInventoryBox(RECT *r)
{
	int w = dwChartBoxWidth();
	if (w > 304) { r->x = (int16_t)(-w / 2); r->w = (int16_t)w; }
}
int32_t dwInventoryExtra(void) { return UI_BOX_DATA[0].finalPos.w > 304 ? (UI_BOX_DATA[0].finalPos.w - 304) / 2 : 0; }

/* ---- help of the techniques (patch 0056) ----
 * The first two lines have a picture that the English text leaves a place for. A translated line is
 * drawn whole, with its picture after the end. line: 0 or 1; x: where the original has the picture. */
extern char *TECH_VIEW_LABELS[];
const char *dwMenuLookup(const char *s);
int dwStringWidth(const char *str);

int32_t dwHelpTranslated(int32_t line) { return dwMenuLookup(TECH_VIEW_LABELS[1 + line]) != TECH_VIEW_LABELS[1 + line]; }
int32_t dwHelpWidth(int32_t line) { return dwStringWidth(dwMenuLookup(TECH_VIEW_LABELS[1 + line])) + 2; }
int32_t dwHelpPicture(int32_t line, int32_t x)
{
	enum { TEXT = -114, GAP = 6, LAST = 132 };
	int end;
	if (!dwHelpTranslated(line)) return x;
	end = TEXT + dwHelpWidth(line) + GAP;
	return end < LAST ? end : LAST;
}

/* ---- options of an item (patch 0074) ----
 * The original draws 36 pixels of each label ("Move" is the longest). What the widest translated one needs
 * more goes to the text, the selector and the box. */
enum { LABEL = 36, LABEL_COLUMN = 60, LABEL_LONG = 72 };

static int option_width(const char *label)
{
	int w = dwStringWidth(dwMenuLookup(label)) + 1;
	return w < LABEL ? LABEL : w > LABEL_LONG ? LABEL_LONG : w;
}

int32_t dwItemOptionExtra(const char *labels, int32_t size)
{
	int i, most = LABEL;
	for (i = 0; i < 4; i++) if (option_width(labels + i * size) > most) most = option_width(labels + i * size);
	return most - LABEL;
}

/* Where label i is in the text area; returns its width. The column of the original, at the right of the names of
 * the items, has only 60 pixels: up to two longer labels go to the free end of the line of "Are you sure?". */
int32_t dwItemOptionPlace(const char *labels, int32_t size, int32_t i, int32_t *u, int32_t *v)
{
	int k, before = 0, w = option_width(labels + i * size);
	for (k = 0; k < i; k++) before += option_width(labels + k * size) > LABEL_COLUMN;
	if (w > LABEL_COLUMN && before < 2) {
		*u = 0x6c + before * LABEL_LONG; *v = 0xc0;
		return w;
	}
	*u = 0xc0; *v = i * 12;
	return w < LABEL_COLUMN ? w : LABEL_COLUMN;
}
