/**
 * \file effect-handler-item.c
 * \brief Handlers for the effects of the odder magic items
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
#include "effect-handler.h"
#include "game-input.h"
#include "init.h"
#include "obj-desc.h"
#include "obj-gear.h"
#include "obj-pile.h"
#include "obj-stash.h"
#include "obj-util.h"
#include "project.h"
#include "target.h"
#include "telekinesis.h"
#include "terrain-react.h"

/** How far water can be poured */
#define POUR_RANGE	6

/**
 * Move something from the pack or floor to the stash
 */
static bool stash_put_in(int capacity)
{
	struct object *obj;
	char o_name[80];
	int num;
	bool dummy;

	if (!get_item(&obj, "Put in which item? ", "You have nothing to put in.",
			0, stash_accepts, USE_INVEN | USE_QUIVER | USE_FLOOR)) {
		return false;
	}
	if (!stash_has_room(player, obj, capacity)) {
		msg("The bag is full.");
		return false;
	}
	num = (obj->number == 1) ? 1 : get_quantity(NULL, obj->number);
	if (num <= 0) return false;

	if (object_is_carried(player, obj)) {
		obj = gear_object_for_use(player, obj, num, false, &dummy);
	} else {
		obj = floor_object_for_use(player, obj, num, false, &dummy);
	}
	object_desc(o_name, sizeof(o_name), obj, ODESC_PREFIX | ODESC_FULL,
		player);
	stash_add(player, obj);
	msg("You put %s in the bag.", o_name);
	return true;
}

/**
 * Move some or all of a stack from the stash to the pack
 */
static bool stash_take_out(struct object *obj)
{
	int max = inven_carry_num(player, obj);
	int num;

	if (max == 0) {
		msg("You have no room for that.");
		return false;
	}
	num = (max == 1) ? 1 : get_quantity(NULL, max);
	if (num <= 0) return false;

	inven_carry(player, stash_remove(player, obj, num), true, true);
	return true;
}

/**
 * Put something in, or take something out of, the player's stash;
 * context->value is the number of stacks it can hold
 */
bool effect_handler_STASH(effect_handler_context_t *context)
{
	int capacity = effect_calculate_value(context, false);
	struct object *obj = NULL;

	context->ident = true;

	if (player->stash && !get_stowed(&obj, player->stash)) return false;
	return obj ? stash_take_out(obj) : stash_put_in(capacity);
}

/**
 * Move something from a distance; context->value is the most weight, in
 * pounds, that can be lifted
 */
bool effect_handler_TELEKINESIS(effect_handler_context_t *context)
{
	int strength = effect_calculate_value(context, false);
	struct point_set *grids = telekinesis_grids();
	struct loc grid;
	bool used = false;

	context->ident = true;

	if (!point_set_size(grids)) {
		msg("You see nothing that you could move.");
	} else if (get_grid(&grid, grids, "Move", telekinesis_describe)) {
		used = telekinesis(grid, strength);
	}
	point_set_dispose(grids);
	return used;
}

/**
 * Find where something poured by the player lands
 */
static struct loc pour_grid(int dir)
{
	struct loc path[512];
	struct loc target = loc_sum(player->grid,
		loc(ddx[dir] * POUR_RANGE, ddy[dir] * POUR_RANGE));
	struct loc land = player->grid;
	int i, n;

	if (dir == DIR_TARGET && target_okay()) target_get(&target);
	n = project_path(cave, path, POUR_RANGE, player->grid, target,
		PROJECT_STOP);
	for (i = 0; i < n && square_isprojectable(cave, path[i]); i++) {
		land = path[i];
	}
	return land;
}

/**
 * Pour out water; context->value is the number of grids it covers
 */
bool effect_handler_FLOOD(effect_handler_context_t *context)
{
	int num = effect_calculate_value(context, false);

	context->ident = true;

	if (cave->depth == 0) {
		msg("The townsfolk would not thank you for a flood.");
		return false;
	}
	if (!terrain_flood(pour_grid(context->dir), num)) {
		msg("The water drains away.");
	}
	return true;
}
