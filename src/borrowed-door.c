/**
 * \file borrowed-door.c
 * \brief Doors which lead to one another
 *
 * Whoever steps into the doorway of one borrowed door comes out in the doorway
 * of the other.  A borrowed door is marked by a rune, which stays for as long
 * as there is a door there.  There are at most two on a level.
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
#include "borrowed-door.h"
#include "trap.h"

/**
 * Check if a grid has a door which can be opened and closed
 */
static bool square_has_working_door(struct chunk *c, struct loc grid)
{
	return square_isopendoor(c, grid) || square_iscloseddoor(c, grid);
}

/**
 * Find a borrowed door other than the one given
 *
 * \return whether there is one, in which case found is set to its grid
 */
static bool find_other_door(struct chunk *c, struct loc grid, struct loc *found)
{
	struct loc g;

	for (g.y = 0; g.y < c->height; g.y++) {
		for (g.x = 0; g.x < c->width; g.x++) {
			if (loc_eq(g, grid)) continue;
			if (square_trap_flag(c, g, TRF_DOOR)) {
				*found = g;
				return true;
			}
		}
	}
	return false;
}

/**
 * Remove every borrowed door's rune, leaving ordinary doors
 */
static void return_doors(struct chunk *c, int rune)
{
	struct loc grid;

	for (grid.y = 0; grid.y < c->height; grid.y++) {
		for (grid.x = 0; grid.x < c->width; grid.x++) {
			if (!square_trap_flag(c, grid, TRF_DOOR)) continue;
			square_remove_all_traps_of_type(c, grid, rune);
		}
	}
}

/**
 * Borrow a door.  It leads to the last door to be borrowed, unless that one
 * already leads somewhere: then both are returned, and this starts a new pair.
 */
enum borrow_result door_borrow(struct chunk *c, struct loc grid)
{
	struct trap_kind *rune = lookup_trap("borrowed door");
	struct loc first, second;
	bool linked = false;

	assert(rune);
	if (!square_has_working_door(c, grid)) return BORROW_NO_DOOR;
	if (square_trap_flag(c, grid, TRF_DOOR)) return BORROW_ALREADY;

	if (find_other_door(c, grid, &first)) {
		if (find_other_door(c, first, &second)) {
			return_doors(c, rune->tidx);
		} else {
			linked = true;
		}
	}
	place_trap(c, grid, rune->tidx, 0);
	return linked ? BORROW_LINKED : BORROW_FIRST;
}

/**
 * Work out where someone stepping into a grid ends up.  If it's a borrowed
 * doorway, and nobody is standing in the other, that's the other doorway, whose
 * door opens for them.
 */
struct loc door_pass_through(struct chunk *c, struct loc grid)
{
	struct loc other;

	if (!square_trap_flag(c, grid, TRF_DOOR)) return grid;
	if (!square_isopendoor(c, grid)) return grid;
	if (!find_other_door(c, grid, &other)) return grid;
	if (square(c, other)->mon) return grid;

	if (square_iscloseddoor(c, other)) square_open_door(c, other);
	return other;
}
