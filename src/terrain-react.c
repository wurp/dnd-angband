/**
 * \file terrain-react.c
 * \brief How terrain reacts to magic
 *
 * Copyright (c) 2026 The dnd-angband contributors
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
 *
 * There are three kinds of reaction:
 * - some terrain carries a projection beyond the grids it struck, as water
 *   does lightning; add to spread_media[] for more of these
 * - fire burns webs and doors
 * - poured water spreads over the floor, and cools lava
 * - a heavy enough blow brings down the roof of a tunnel
 *
 * project() decides when these happen; this file decides what they do.
 */

#include "angband.h"
#include "cave.h"
#include "game-world.h"
#include "mon-msg.h"
#include "mon-util.h"
#include "monster.h"
#include "obj-pile.h"
#include "player-calcs.h"
#include "player-timed.h"
#include "player-util.h"
#include "project.h"
#include "terrain-react.h"
#include "trap.h"

/** Damage at which fire is certain to burn a door down */
#define DOOR_BURN_DAM		60

/** Most likely, as a percentage, that a blow collapses one grid of tunnel */
#define COLLAPSE_MAX_CHANCE	40

/**
 * ------------------------------------------------------------------------
 * Spreading
 * ------------------------------------------------------------------------ */

/**
 * Something that carries a type of projection from grid to grid
 */
struct spread_medium {
	int typ;	/**< The projection (PROJ_) type carried */
	bool (*carries)(struct chunk *c, struct loc grid);
	int range;	/**< How many grids it is carried */
	const char *msg;
};

static const struct spread_medium spread_media[] = {
	{ PROJ_ELEC, square_iswatery, 4, "Lightning crackles through the water!" },
	{ PROJ_FIRE, square_iswebbed, 10, "Flames race through the webs!" },
	{ PROJ_PLASMA, square_iswebbed, 10, "Flames race through the webs!" },
};

static void spread_through(const struct spread_medium *medium,
		struct struck_grids *struck)
{
	int num_direct = struck->num;
	int edge = num_direct ? struck->distance[num_direct - 1] : 0;
	int source_dam[256];
	bool seen = false;
	int i, d;

	assert(struck->max <= (int) N_ELEMENTS(source_dam));
	for (i = 0; i < num_direct; i++) {
		source_dam[i] = struck->dam[i];
	}

	/* The list grows as we go, so this fans out one step at a time */
	for (i = 0; i < struck->num; i++) {
		int step = (i < num_direct) ? 1 : struck->distance[i] - edge + 1;

		if (step > medium->range) break;
		if (!medium->carries(cave, struck->grid[i])) continue;

		for (d = 0; d < 8; d++) {
			struct loc grid = loc_sum(struck->grid[i], ddgrid_ddd[d]);
			int n = struck->num;

			if (n >= struck->max) break;
			if (!square_in_bounds_fully(cave, grid)) continue;
			if (square_isproject(cave, grid)) continue;
			if (!medium->carries(cave, grid)) continue;

			sqinfo_on(square(cave, grid)->info, SQUARE_PROJECT);
			struck->grid[n] = grid;
			struck->distance[n] = edge + step;
			source_dam[n] = source_dam[i];
			struck->dam[n] = (source_dam[i] + step) / (step + 1);
			struck->num++;
			if (square_isview(cave, grid)) seen = true;
		}
	}

	if (seen && !player->timed[TMD_BLIND]) {
		msg("%s", medium->msg);
	}
}

/**
 * Add to the grids struck by a projection those that the terrain carries it to.
 *
 * Every grid already in the list must be marked with SQUARE_PROJECT, and those
 * added will be too.  The damage falls off with each step from the grid that
 * was struck directly.
 *
 * \param struck is the list of grids
 * \param typ is the projection (PROJ_) type
 */
void terrain_spread(struct struck_grids *struck, int typ)
{
	size_t i;

	for (i = 0; i < N_ELEMENTS(spread_media); i++) {
		if (spread_media[i].typ == typ) {
			spread_through(&spread_media[i], struck);
		}
	}
}

/**
 * ------------------------------------------------------------------------
 * Burning
 * ------------------------------------------------------------------------ */

/**
 * True if the square holds a door that is recognisable as one.
 */
static bool square_iswoodendoor(struct chunk *c, struct loc grid)
{
	return square_isdoor(c, grid) && !square_issecretdoor(c, grid);
}

/**
 * True if a type of projection sets fire to what is in the square.
 */
bool terrain_ignites(struct chunk *c, struct loc grid, int typ)
{
	if (typ != PROJ_FIRE && typ != PROJ_PLASMA) return false;
	return square_iswebbed(c, grid) || square_iswoodendoor(c, grid);
}

/**
 * Burn whatever will burn in a square.
 *
 * \return whether the player saw something burn
 */
bool terrain_burn(struct loc grid, int dam)
{
	bool visible = square_isview(cave, grid) && !player->timed[TMD_BLIND];

	if (square_iswebbed(cave, grid)) {
		struct trap_kind *web = lookup_trap("web");

		assert(web);
		square_remove_all_traps_of_type(cave, grid, web->tidx);
		return visible;
	}

	if (square_iswoodendoor(cave, grid) && dam >= randint1(DOOR_BURN_DAM)) {
		if (visible) {
			msg("The door burns to ashes!");
			square_forget(cave, grid);
		}
		square_destroy_door(cave, grid);
		if (cave->depth == 0) expose_to_sun(cave, grid, is_daytime());
		player->upkeep->update |= (PU_UPDATE_VIEW | PU_MONSTERS);
		return visible;
	}

	return false;
}

/**
 * ------------------------------------------------------------------------
 * Flooding
 * ------------------------------------------------------------------------ */

/** Most grids that flowing water can pass through */
#define FLOOD_MAX_GRIDS		400

/**
 * True if water would cover the square, or cool what is there.
 */
static bool square_isfloodable(struct chunk *c, struct loc grid)
{
	if (square_isfiery(c, grid)) return true;
	return square_isbarefloor(c, grid) && !square_trap(c, grid);
}

static void flood_square(struct loc grid)
{
	bool fiery = square_isfiery(cave, grid);

	if (fiery && square_isview(cave, grid) && !player->timed[TMD_BLIND]) {
		msg("The lava hisses and turns to stone.");
	}
	square_set_feat(cave, grid, fiery ? FEAT_FLOOR : FEAT_WATER);
}

/**
 * Pour water on a square, to spread over the floor from there.  It flows
 * freely through what is already water.
 *
 * \param centre is where to pour it
 * \param num is how many squares to cover
 * \return whether any were covered
 */
bool terrain_flood(struct loc centre, int num)
{
	struct loc reached[FLOOD_MAX_GRIDS];
	int num_reached = 1, covered = 0;
	int i, d;

	/* The list grows as we go, so this fans out one step at a time */
	reached[0] = centre;
	for (i = 0; i < num_reached && covered < num; i++) {
		if (square_isfloodable(cave, reached[i])) {
			flood_square(reached[i]);
			covered++;
		} else if (i && !square_iswatery(cave, reached[i])) {
			continue;
		}

		for (d = 0; d < 8 && num_reached < FLOOD_MAX_GRIDS; d++) {
			struct loc grid = loc_sum(reached[i], ddgrid_ddd[d]);
			int j;

			if (!square_in_bounds_fully(cave, grid)) continue;
			for (j = 0; j < num_reached; j++) {
				if (loc_eq(reached[j], grid)) break;
			}
			if (j == num_reached) reached[num_reached++] = grid;
		}
	}

	if (covered) player->upkeep->update |= (PU_UPDATE_VIEW | PU_MONSTERS);
	return covered > 0;
}

/**
 * ------------------------------------------------------------------------
 * Collapsing
 * ------------------------------------------------------------------------ */

/**
 * True if the square is the floor of a tunnel: outside any room, with rock on
 * both sides.
 */
bool square_istunnel(struct chunk *c, struct loc grid)
{
	if (!square_in_bounds_fully(c, grid)) return false;
	if (!square_isfloor(c, grid)) return false;
	if (square_isroom(c, grid) || square_isvault(c, grid)) return false;
	return (square_isstrongwall(c, next_grid(grid, DIR_N))
			&& square_isstrongwall(c, next_grid(grid, DIR_S)))
		|| (square_isstrongwall(c, next_grid(grid, DIR_E))
			&& square_isstrongwall(c, next_grid(grid, DIR_W)));
}

/**
 * Drop rocks on a monster.  The player gets the credit for their own work.
 */
static void crush_monster(struct source origin, struct monster *mon, int dam)
{
	bool fear = false;

	/* Most monsters cannot co-exist with rock */
	if (flags_test(mon->race->flags, RF_SIZE, RF_KILL_WALL, RF_PASS_WALL,
			FLAG_END)) return;

	if (origin.what != SRC_PLAYER) {
		mon_take_nonplayer_hit(dam, mon, MON_MSG_NONE, MON_MSG_DIE);
	} else if (!mon_take_hit(mon, player, dam, &fear, " is crushed.")) {
		message_pain(mon, dam);
		if (fear && monster_is_visible(mon)) {
			add_monster_message(mon, MON_MSG_FLEE_IN_TERROR, true);
		}
	}
}

static void crush_player(int dam)
{
	char dam_text[32] = "";

	dam = player_apply_damage_reduction(player, dam);
	if (dam > 0 && OPT(player, show_damage)) {
		strnfmt(dam_text, sizeof(dam_text), " (%d)", dam);
	}
	msg("You are bashed by falling rock!%s", dam_text);
	take_hit(player, dam, "a collapsing tunnel");
}

/**
 * Perhaps bring down the roof of a tunnel onto one square.
 *
 * The harder the blow, the likelier this is.  Rubble never entombs a creature:
 * where there is one, it can still climb out.  The source of the blow has the
 * sense not to bring the roof down on itself.
 *
 * \return whether the player saw it
 */
bool terrain_collapse(struct source origin, struct loc grid, int dam)
{
	bool occupied = square_isoccupied(cave, grid);
	struct monster *mon = square_monster(cave, grid);
	bool visible = square_isview(cave, grid) && !player->timed[TMD_BLIND];

	if (cave->depth == 0 || player->upkeep->arena_level) return false;
	if (!square_istunnel(cave, grid)) return false;
	if (loc_eq(grid, origin_get_loc(origin))) return false;
	if (square_iswarded(cave, grid) || square_isdecoyed(cave, grid))
		return false;
	if (mon && monster_is_camouflaged(mon)) return false;
	if (randint0(100) >= MIN(dam / 2, COLLAPSE_MAX_CHANCE)) return false;

	if (visible) msg("The tunnel collapses!");

	square_unmark(cave, grid);
	square_set_feat(cave, grid,
		(occupied || one_in_(2)) ? FEAT_PASS_RUBBLE : FEAT_RUBBLE);
	if (square_object(cave, grid)) push_object(grid);
	player->upkeep->update |= (PU_UPDATE_VIEW | PU_MONSTERS);

	if (mon) {
		crush_monster(origin, mon, damroll(4, 8));
	} else if (square_isplayer(cave, grid)) {
		crush_player(damroll(4, 8));
	}
	return visible;
}
