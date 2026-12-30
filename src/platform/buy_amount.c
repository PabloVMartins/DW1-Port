/* How many to buy from the characters that sold or traded one item at a time.
 *
 * The shops of the game ask for the amount; these did not:
 *   - Sales written in the script of a map (the farm of Palmon and Vegiemon, the medicine of the clinics, the vending
 *     machine with Meat and mushrooms): the script pays the price and gives 1 item. When the player picks one of them,
 *     the amount is asked before the script goes on, and then the script pays and gives that many times.
 *   - Mojyamon's trades and the prizes for merit points (src/shop/script_menu.c of the decomp).
 * The box is the one of the shops, with the same buttons. A trade shows what is given and what is received instead of
 * a price. The machines that draw a prize at each purchase stay as they were.
 *
 * Only with the option "buy_amounts" of the launcher: without it, one item at a time as in the original.
 *
 * Hooks: patches/0067. Compiled with the decomp (see tools/build_game.sh). */
#include <string.h>
#include <dw/types.h>
#include <dw/ids.h>
#include <dw/input.h>
#include <dw/item.h>
#include <dw/script.h>
#include <dw/sound.h>
#include <dw/ui.h>

extern uint8_t *ACTIVE_SCRIPT;
extern uint8_t ITEM_MENU_SUB_TEXTBOX_LINE;
extern uint32_t POLLED_INPUT;
int32_t isKeyDown(uint32_t key);
int32_t isXPressedAfterDialogue(void);
void updateItemMenuSubTextboxLine(void);
uint8_t *intToStringSJIS(uint8_t *buf, int32_t value, uint8_t digits, int32_t flag);
void createTextbox(int32_t boxId, uint8_t flags, RECT *rect, RECT *origin, void *tick, void *render);
void renderItemSprite(ItemId itemId, int16_t x, int16_t y, int32_t depth);
void renderString(int32_t a0, int32_t a1, int32_t a2, int32_t a3, int32_t a4, int32_t a5, int32_t a6, int32_t a7, int32_t a8);
void renderHorizontalLine(uint8_t boxId, int16_t x, int16_t y, int16_t w);
void renderInsetWithoutBox(uint8_t boxId, int16_t x, int16_t y, int16_t w, int16_t h);

#define BOX 3            /* the box where the shops ask for the amount */
#define WAITING 0x7f     /* a routine that the script does not have: it waits until the amount is chosen */

/* sales in the scripts of the US disc: where the option of the player goes to */
static const struct { uint16_t script, offset; uint8_t item; int16_t price; } SALES[] = {
	{ 207, 0x10fe, 39, 500 },    /* Palmon: Giant Meat */
	{ 207, 0x191e, 41, 500 },    /* Vegiemon: Super Carrot */
	{ 207, 0x19b8, 42, 500 },    /*           Hawk Radish */
	{ 205, 0x0e3c, 13, 400 },    /* clinic of the shop that changes: Bandage */
	{ 205, 0x0f14, 14, 1200 },   /*                                  Medicine */
	{ 216, 0x0b7a, 13, 400 },    /* clinic: Bandage */
	{ 216, 0x0c50, 14, 1200 },   /*         Medicine */
	{ 9, 0x0144, 38, 300 },      /* vending machine: Meat */
	{ 9, 0x0198, 44, 600 },      /*                  Digimushroom */
};

int dw_mod_amounts = 1;                  /* the option; from the settings (dw_settings_apply) */
static int item, price, given;           /* given: the item of a trade (-1 = a sale, with a price) */
static int amount, max_amount;
static int sale = -1, sale_times = 1;    /* the sale of the script that is going on */
static void (*on_choice)(int amount);    /* 0 = cancelled */

/* how many more of an item the player can carry */
static int room_for(int id)
{
	int i, n = getItemCount((ItemId)id);
	if (n) return 99 - n;
	for (i = 0; i < INVENTORY.size; i++) if (INVENTORY.types.array[i] == ITEM_NONE) return 99;
	return 0;
}

static uint8_t *put_name(uint8_t *out, int id)
{
	strcpy((char *)out, ITEM_NAME(id));
	return out + strlen((char *)out);
}

/* codes 0x18, 0x19 and 0x1a jump to pixels 96, 156 and 180 of the line */
static void write_texts(void)
{
	uint8_t *line = TEXTBOX_LINES_PTR + (ITEM_MENU_SUB_TEXTBOX_LINE << 6), *out;
	int i;
	if (given < 0) {
		int total = price * amount;
		out = put_name(line, item);
		*out++ = 0x18; *out++ = 0;
		out = intToStringSJIS(out, price, 5, 0);
		*out++ = 0x19; *out++ = 0;
		out = intToStringSJIS(out, amount, 2, 0);
		*out++ = 0x1a; *out++ = 0;
		out = intToStringSJIS(out, total > 999999 ? 999999 : total, 6, 0);
		*out++ = 0; *out = 0;
	} else for (i = 0; i < 2; i++) {
		out = put_name(line + i * 64, i ? item : given);
		*out++ = 0x19; *out++ = 0;
		*out++ = 0x81; *out++ = i ? 0x7b : 0x7c;   /* + and - */
		out = intToStringSJIS(out, amount, 2, 1);
		*out++ = i ? 0 : 0xd; *out = 0;
	}
	TEXTBOX_DATA.box[BOX].pageReady = 1;
	TEXTBOX_DATA.box[BOX].writeCount++;
}

static void render(void)
{
	int x = UI_BOX_DATA[BOX].finalPos.x, y = UI_BOX_DATA[BOX].finalPos.y, row = TEXTBOX_DATA.box[BOX].vramRow * 12, i;
	if (given < 0) {   /* the same places as in the shops (renderItemMenuAmountBox) */
		renderHorizontalLine(BOX, 4, 0x17, 0x7a);
		renderHorizontalLine(BOX, 0xc, 0x3c, 0x6a);
		renderInsetWithoutBox(BOX, 0x55, 0x2a, 0x1a, 0xe);
		renderItemSprite((ItemId)item, x + 8, y + 5, 3);
		renderString(0, x + 0x1a, y + 7, 96, 12, 0, row, 3, 1);
		renderString(0, x + 0x4a, y + 0x1b, 60, 12, 96, row, 3, 1);
		renderString(0, x + 0x59, y + 0x2b, 24, 12, 156, row, 3, 1);
		renderString(0, x + 0x40, y + 0x41, 72, 12, 180, row, 3, 1);
	} else for (i = 0; i < 2; i++) {
		if (i) renderHorizontalLine(BOX, 4, 0x15, 0xa0);
		renderItemSprite((ItemId)(i ? item : given), x + 8, y + 3 + i * 0x13, 3);
		renderString(0, x + 0x1a, y + 5 + i * 0x13, 96, 12, 0, row + i * 12, 3, 1);
		renderString(0, x + 0x7e, y + 5 + i * 0x13, 36, 12, 156, row + i * 12, 3, 1);
	}
}

static void finish(int n)
{
	triggerBoxCloseFlag(BOX);
	on_choice(n);
}

/* the buttons of the shops: up and down (10 at a time with the other button held), Square = as many as possible */
static void tick(void)
{
	int step = POLLED_INPUT & ALT_BUTTON ? 10 : 1;
	if (UI_BOX_DATA[BOX].state != 1 || !isXPressedAfterDialogue()) return;
	if (amount < max_amount && isKeyDown(0x1000)) {
		if (amount + step <= max_amount) amount += step;
		playSound(0, 2);
	} else if (amount > 1 && isKeyDown(0x4000)) {
		if (amount - step >= 1) amount -= step;
		playSound(0, 2);
	} else if (isKeyDown(0x80)) {
		amount = max_amount;
		playSound(0, 3);
	} else if (isKeyDown(CANCEL_BUTTON)) {
		playSound(0, 4);
		finish(0);
		return;
	} else if (isKeyDown(CONFIRM_BUTTON)) {
		playSound(0, 3);
		finish(amount);
		return;
	} else return;
	write_texts();
}

static void ask(int owner, void (*done)(int))
{
	RECT rect, origin;
	uint8_t flags = 0x41;
	if (setupBoxOrigin(owner, &origin)) flags |= 0x80;
	amount = 1;
	on_choice = done;
	if (given < 0) setRECT(&rect, -0x41, -0x2a, 0x82, 0x53);
	else setRECT(&rect, -0x54, -1, 0xa8, 0x29);
	updateItemMenuSubTextboxLine();   /* the page of the dialogue that is not on the screen */
	createTextbox(BOX, flags, &rect, &origin, tick, render);
	registerTextbox(BOX, ITEM_MENU_SUB_TEXTBOX_LINE, given < 0 ? 1 : 2, 0, 0);
	write_texts();
}

/* the menu behind waits while this is true */
int32_t dwAmountOpen(void)
{
	return (TEXTBOX_DATA.box[BOX].flags & 0xf) != 0 || UI_BOX_DATA[BOX].state != 0;   /* about to open, or on the screen */
}

/* how many the player chose the last time */
int32_t dwAmountChosen(void)
{
	return amount;
}

/* ---- sales in the scripts ---- */

static void sale_chosen(int n)
{
	setInputRepeatMask(0);
	if (n) {
		sale_times = n;
		unsetTrigger(0);   /* "there is no room", left by another item: the clinic looks at it before giving */
	} else {
		sale = -1;
		SCRIPT_POINTER = DIALOGUE_SELECTION.pointer - 2;   /* shows the options again */
	}
	ACTIVE_INSTRUCTION = 0;
}

/* the player picked an option of a dialogue and the script is about to go on from there */
void dwOptionPicked(void)
{
	int i, offset = (int)(SCRIPT_POINTER - ACTIVE_SCRIPT);
	sale = -1;
	sale_times = 1;
	if (!dw_mod_amounts) return;
	for (i = 0; i < (int)(sizeof SALES / sizeof SALES[0]); i++)
		if (SALES[i].script == ACTIVE_MAP_SCRIPT && SALES[i].offset == offset) break;
	if (i == (int)(sizeof SALES / sizeof SALES[0])) return;
	item = SALES[i].item;
	price = SALES[i].price;
	given = -1;
	max_amount = room_for(item);
	if (max_amount > MONEY / price) max_amount = MONEY / price;
	if (max_amount < 1) return;   /* the script says why not */
	sale = i;
	SCRIPT_PARAM_1 = WAITING;
	SCRIPT_TEXTBOX_MODE = 0;
	ACTIVE_INSTRUCTION = SCRIPT_OP_CALL_ROUTINE;
	setInputRepeatMask(0x5000);
	ask(0xfd, sale_chosen);
}

/* the script gives an item or takes Bits: the ones of the sale are multiplied */
uint8_t dwSaleItems(uint8_t id, uint8_t n)
{
	return sale >= 0 && SALES[sale].script == ACTIVE_MAP_SCRIPT && SALES[sale].item == id && n == 1 ? sale_times : n;
}

int32_t dwSaleBits(int32_t bits)
{
	return sale >= 0 && SALES[sale].script == ACTIVE_MAP_SCRIPT && SALES[sale].price == bits ? bits * sale_times : bits;
}

/* ---- trades and merit points ---- */

/* asks how many times to trade `give` for `get`; 0 = not even one is possible (dwAmountChosen() is 1) */
int32_t dwAskTrade(int32_t give, int32_t get, int32_t owner, void (*done)(int))
{
	item = get;
	given = give;
	amount = 1;
	if (!dw_mod_amounts) return 0;
	max_amount = room_for(get);
	if (max_amount > getItemCount((ItemId)give)) max_amount = getItemCount((ItemId)give);
	if (max_amount < 1) return 0;
	ask(owner, done);
	return 1;
}

/* asks how many of a prize to take for merit points; 0 = not even one is possible */
int32_t dwAskMerit(int32_t id, int32_t points, void (*done)(int))
{
	item = id;
	price = points;
	given = -1;
	amount = 1;
	if (!dw_mod_amounts) { done(1); return 1; }
	max_amount = room_for(id);
	if (max_amount > MERIT / points) max_amount = MERIT / points;
	if (max_amount < 1) return 0;
	ask(0xfd, done);
	return 1;
}
