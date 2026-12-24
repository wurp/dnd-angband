/**
 * \file ui-stash.c
 * \brief Choosing from the contents of a bag of holding
 *
 * This work is free software; you can redistribute it and/or modify it
 * under the terms of either:
 *
 * a) the GNU General Public License as published by the Free Software
 *    Foundation, version 2, or
 *
 * b) the "Angband licence":
 *    This software may be copied and distributed for educational, research,
 *    and not for profit purposes provided that this copyright and statement
 *    are included in all such copies.  Other copyrights may also apply.
 */
#include "angband.h"
#include "obj-desc.h"
#include "player.h"
#include "ui-menu.h"
#include "ui-output.h"
#include "ui-stash.h"

/** The first row is for adding to the contents; the rest are the contents */
#define ROW_ADD	0

/**
 * Get the item shown on a row of the menu, or NULL for the row for adding
 */
static struct object *stowed_on_row(struct object *stowed, int row)
{
	if (row == ROW_ADD) return NULL;
	while (--row > ROW_ADD) stowed = stowed->next;
	return stowed;
}

static void stowed_desc(char *buf, size_t max, struct object *stowed, int row)
{
	const struct object *obj = stowed_on_row(stowed, row);

	if (obj) {
		object_desc(buf, max, obj, ODESC_PREFIX | ODESC_FULL, player);
	} else {
		my_strcpy(buf, "Put something in", max);
	}
}

static void stowed_display(struct menu *menu, int oid, bool cursor, int row,
		int col, int width)
{
	const struct object *obj = stowed_on_row(menu_priv(menu), oid);
	uint8_t attr = obj ? obj->kind->base->attr : COLOUR_WHITE;
	char buf[80];

	stowed_desc(buf, sizeof(buf), menu_priv(menu), oid);
	c_put_str(cursor ? COLOUR_L_BLUE : attr, buf, row, col);
}

/**
 * Ask the player to choose something to take out, or to put something in
 *
 * \param choice is set to the item to take out, or NULL to put something in
 * \param stowed is the list of contents
 * \return false if the player chose to do neither
 */
bool textui_get_stowed(struct object **choice, struct object *stowed)
{
	menu_iter menu_f = { NULL, NULL, stowed_display, NULL, NULL };
	struct menu *m = menu_new(MN_SKIN_SCROLL, &menu_f);
	const char *header = "Take out which item?";
	region area = { 0, 1, 0, 0 };
	size_t width = strlen(header);
	const struct object *obj;
	int count = 1, i;
	ui_event event;

	for (obj = stowed; obj; obj = obj->next) count++;
	for (i = 0; i < count; i++) {
		char buf[80];

		stowed_desc(buf, sizeof(buf), stowed, i);
		width = MAX(width, strlen(buf) + 3);
	}

	menu_setpriv(m, count, stowed);
	m->header = header;
	m->selections = all_letters_nohjkl;
	m->flags = MN_CASELESS_TAGS;
	area.width = MIN((int) width + 1, Term->wid);
	area.col = (Term->wid - area.width) / 2;
	area.page_rows = MIN(count + 1, Term->hgt - 2);

	screen_save();
	region_erase_bordered(&area);
	menu_layout(m, &area);
	event = menu_select(m, 0, false);
	screen_load();

	i = m->cursor;
	menu_free(m);
	if (event.type != EVT_SELECT) return false;
	*choice = stowed_on_row(stowed, i);
	return true;
}
