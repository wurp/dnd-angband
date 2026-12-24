/**
 * \file telekinesis.c
 * \brief Moving things from a distance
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
#include "cave.h"
#include "cmds.h"
#include "init.h"
#include "mon-desc.h"
#include "mon-predicate.h"
#include "mon-timed.h"
#include "mon-util.h"
#include "monster.h"
#include "obj-desc.h"
#include "obj-gear.h"
#include "obj-ignore.h"
#include "obj-pile.h"
#include "obj-tval.h"
#include "obj-util.h"
#include "player-calcs.h"
#include "project.h"
#include "target.h"
#include "telekinesis.h"

/** How many grids a monster is thrown */
#define SHOVE_DISTANCE	5

/**
 * ------------------------------------------------------------------------
 * Monsters
 * ------------------------------------------------------------------------ */
static bool monster_holds_ground(const struct monster *mon)
{
	if (monster_is_unique(mon)) return true;
	if (rf_has(mon->race->flags, RF_NEVER_MOVE)) return true;
	return mon->race->level > player->lev / 2 + randint1(player->lev);
}

static bool finds_monster(struct loc grid)
{
	struct monster *mon = square_monster(cave, grid);

	return mon && monster_is_obvious(mon);
}

static void describe_monster(struct loc grid, char *buf, size_t max)
{
	monster_desc(buf, max, square_monster(cave, grid), MDESC_TARG);
}

/**
 * Throw a monster away from the player
 */
static void move_monster(struct loc grid, int strength)
{
	struct monster *mon = square_monster(cave, grid);
	char m_name[80];

	monster_desc(m_name, sizeof(m_name), mon, MDESC_STANDARD);
	monster_wake(mon, false, 100);
	if (monster_holds_ground(mon)) {
		msg("%s holds its ground.", m_name);
	} else {
		msg("%s is flung away!", m_name);
		thrust_away(player->grid, grid, SHOVE_DISTANCE);
	}
}

/**
 * ------------------------------------------------------------------------
 * Objects
 * ------------------------------------------------------------------------ */
/**
 * Get the first object in a grid that the player would want
 */
static struct object *first_wanted_object(struct loc grid)
{
	struct object *obj;

	for (obj = square_object(cave, grid); obj; obj = obj->next) {
		if (obj->known && !ignore_item_ok(player, obj)) return obj;
	}
	return NULL;
}

static bool finds_object(struct loc grid)
{
	return first_wanted_object(grid) != NULL;
}

static void describe_object(struct loc grid, char *buf, size_t max)
{
	object_desc(buf, max, first_wanted_object(grid),
		ODESC_PREFIX | ODESC_FULL, player);
}

/**
 * Bring an object to the player's hand or, if that isn't possible, feet
 */
static void move_object(struct loc grid, int strength)
{
	struct object *obj = first_wanted_object(grid);
	char o_name[80];
	int num, room;
	bool dummy;

	if (obj->mimicking_m_idx) {
		become_aware(cave, cave_monster(cave, obj->mimicking_m_idx));
		return;
	}

	object_desc(o_name, sizeof(o_name), obj, ODESC_BASE, player);
	num = obj->number;
	if (object_weight_one(obj) > 0) {
		num = MIN(num, strength * 10 / object_weight_one(obj));
	}
	if (num == 0) {
		msg("The %s %s too heavy to lift.", o_name,
			VERB_AGREEMENT(obj->number, "is", "are"));
		return;
	}

	room = tval_is_money(obj) ? 0 : inven_carry_num(player, obj);
	if (room) num = MIN(num, room);
	obj = floor_object_for_use(player, obj, num, false, &dummy);

	msg("The %s %s to you.", o_name, VERB_AGREEMENT(num, "flies", "fly"));
	if (room) {
		inven_carry(player, obj, true, true);
	} else {
		drop_near(cave, &obj, 0, player->grid, false, true);
		do_autopickup(player);
	}
	square_note_spot(cave, grid);
	square_light_spot(cave, grid);
}

/**
 * ------------------------------------------------------------------------
 * Doors
 * ------------------------------------------------------------------------ */
static bool finds_door(struct loc grid)
{
	return square_iscloseddoor(cave, grid) ||
		(square_isopendoor(cave, grid) && !square_isoccupied(cave, grid));
}

static void describe_door(struct loc grid, char *buf, size_t max)
{
	my_strcpy(buf, square_iscloseddoor(cave, grid) ?
		"the closed door" : "the open door", max);
}

/**
 * Open or close a door; a lock is no obstacle
 */
static void move_door(struct loc grid, int strength)
{
	if (square_iscloseddoor(cave, grid)) {
		square_open_door(cave, grid);
		msgt(MSG_OPENDOOR, "The door swings open.");
	} else {
		square_close_door(cave, grid);
		msgt(MSG_SHUTDOOR, "The door slams shut.");
	}

	square_memorize(cave, grid);
	square_light_spot(cave, grid);
	player->upkeep->update |= (PU_UPDATE_VIEW | PU_MONSTERS);
}

/**
 * ------------------------------------------------------------------------
 * The power itself
 * ------------------------------------------------------------------------ */
/**
 * A sort of thing that can be moved.  Only call the last two functions if the
 * first is true of the grid.
 */
struct movable {
	bool (*finds)(struct loc grid);
	void (*describe)(struct loc grid, char *buf, size_t max);
	void (*move)(struct loc grid, int strength);
};

/**
 * What can be moved, in order of preference
 */
static const struct movable movables[] = {
	{ finds_monster, describe_monster, move_monster },
	{ finds_object, describe_object, move_object },
	{ finds_door, describe_door, move_door },
};

/**
 * True if nothing solid is between the player and a grid.  Unlike
 * projectable(), this allows the grid itself to be solid, as a door is.
 */
static bool can_reach(struct loc grid)
{
	struct loc path[512];
	int n = project_path(cave, path, z_info->max_range, player->grid, grid,
		PROJECT_NONE);

	return n && loc_eq(path[n - 1], grid);
}

/**
 * Find what, if anything, the player could move in a grid
 */
static const struct movable *movable_at(struct loc grid)
{
	size_t i;

	if (!square_isseen(cave, grid) && !finds_monster(grid)) return NULL;
	if (!can_reach(grid)) return NULL;

	for (i = 0; i < N_ELEMENTS(movables); i++) {
		if (movables[i].finds(grid)) return &movables[i];
	}
	return NULL;
}

/**
 * Get the grids with something the player could move, nearest first.  The
 * caller should dispose of the result.
 */
struct point_set *telekinesis_grids(void)
{
	struct point_set *grids = point_set_new(16);
	struct loc grid;

	for (grid.y = 1; grid.y < cave->height - 1; grid.y++) {
		for (grid.x = 1; grid.x < cave->width - 1; grid.x++) {
			if (movable_at(grid)) add_to_point_set(grids, grid);
		}
	}
	sort(grids->pts, point_set_size(grids), sizeof(*grids->pts),
		cmp_distance);
	return grids;
}

/**
 * Describe what would be moved in a grid
 */
void telekinesis_describe(struct loc grid, char *buf, size_t max)
{
	const struct movable *movable = movable_at(grid);

	if (movable) {
		movable->describe(grid, buf, max);
	} else {
		my_strcpy(buf, "nothing", max);
	}
}

/**
 * Move whatever is in a grid by force of will.
 *
 * \param grid is where to reach for
 * \param strength is the most, in pounds, that can be pulled to the player
 * \return whether there was something to move
 */
bool telekinesis(struct loc grid, int strength)
{
	const struct movable *movable = movable_at(grid);

	if (movable) movable->move(grid, strength);
	return movable != NULL;
}
