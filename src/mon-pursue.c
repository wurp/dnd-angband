/**
 * \file mon-pursue.c
 * \brief Monster memory of the player, and hunting by it
 *
 * A monster which perceives the player (see mon-sense.c) remembers where, and
 * which way the player was going.  When it loses the player it works through
 * the stages of pursuit_plan[], using only that memory and never the true
 * position of the player.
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
#include "mon-path.h"
#include "mon-predicate.h"
#include "mon-pursue.h"
#include "mon-sense.h"
#include "mon-util.h"

/** Turns a monster of normal intelligence keeps hunting without a clue */
#define PURSUIT_PATIENCE	30

/** Turns a prowling monster persists before starting afresh; it could be stuck
 * at a door which it can't unlock */
#define PURSUIT_PROWL_PATIENCE	100

/** Furthest the player can move between sightings and leave a clear heading */
#define PURSUIT_MAX_STRIDE	4

/** Most steps to take along the player's heading */
#define PURSUIT_FOLLOW_STEPS	12

/** How far from the last known position to search */
#define PURSUIT_SEARCH_RADIUS	10

/** Grids to consider, and paths to look for, when choosing where to search */
#define PURSUIT_SEARCH_TRIES	40
#define PURSUIT_SEARCH_PATHS	4

/**
 * ------------------------------------------------------------------------
 * Memory
 * ------------------------------------------------------------------------ */
/**
 * Get the position of what the monster takes to be the player
 */
struct loc monster_quarry_grid(const struct monster *mon)
{
	return monster_is_decoyed(mon) ? cave_find_decoy(cave) : player->grid;
}

/**
 * Get the grid with the freshest scent next to a monster (or its own grid)
 */
static struct loc freshest_scent_grid(const struct monster *mon)
{
	struct loc best = mon->grid;
	int i;

	for (i = 0; i < 8; i++) {
		struct loc grid = loc_sum(mon->grid, ddgrid_ddd[i]);
		int scent;

		if (!square_in_bounds(cave, grid)) continue;
		scent = cave->scent.grids[grid.y][grid.x];
		if (scent && scent < cave->scent.grids[best.y][best.x]) {
			best = grid;
		}
	}

	return best;
}

/**
 * Get how many turns a monster will hunt for a player it can't perceive
 */
static int pursuit_patience(const struct monster *mon)
{
	if (monster_is_stupid(mon)) return 0;
	if (monster_is_smart(mon)) return PURSUIT_PATIENCE * 2;
	return PURSUIT_PATIENCE;
}

/**
 * Allow a monster time to get to where it remembers the player, and search
 */
static void monster_renew_patience(struct monster *mon)
{
	mon->memory.patience = MIN(255, 1 +
		2 * distance(mon->grid, mon->memory.grid) + pursuit_patience(mon));
}

/**
 * Record a perception of the player at the given grid
 */
static void monster_remember_player(struct monster *mon, struct loc grid,
		bool located)
{
	struct monster_memory *mem = &mon->memory;

	/*
	 * Work out a heading, provided that this and the last perception are
	 * of the same kind (the player, or the trail the player left).
	 */
	if (monster_has_lead(mon) && mem->located == located) {
		struct loc diff = loc_diff(grid, mem->grid);

		if (distance(grid, mem->grid) > PURSUIT_MAX_STRIDE) {
			/* The player has jumped, so could be going anywhere */
			mem->heading = loc(0, 0);
		} else if (!loc_is_zero(diff)) {
			mem->heading = loc(SGN(diff.x), SGN(diff.y));
		}
	}

	mem->grid = grid;
	mem->located = located;
	mem->prowling = false;
	mem->goal = loc(0, 0);
	mem->steps = 0;
	mem->stage = PURSUIT_CHASE;

	monster_renew_patience(mon);
}

/**
 * Set a monster roaming the level in search of the player, with no idea of
 * where the player might be
 */
static void monster_start_prowling(struct monster *mon)
{
	monster_forget_player(mon);
	mon->memory.grid = mon->grid;
	mon->memory.prowling = true;
	mon->memory.stage = PURSUIT_SEARCH;
	mon->memory.patience = PURSUIT_PROWL_PATIENCE;
}

/**
 * Make a monster forget all about the player's whereabouts
 */
void monster_forget_player(struct monster *mon)
{
	memset(&mon->memory, 0, sizeof(mon->memory));
}

/**
 * Check if a monster has some idea of where the player is or was
 */
bool monster_remembers_player(const struct monster *mon)
{
	return mon->memory.stage != PURSUIT_NONE;
}

/**
 * Check if a monster has a particular place in mind for the player, rather
 * than just looking around
 */
bool monster_has_lead(const struct monster *mon)
{
	return monster_remembers_player(mon) && !mon->memory.prowling;
}

/**
 * Take up the hunt again from where the player was last perceived
 */
void monster_resume_hunt(struct monster *mon)
{
	struct monster_memory *mem = &mon->memory;

	if (!monster_has_lead(mon)) return;
	mem->goal = loc(0, 0);
	mem->steps = 0;
	mem->stage = PURSUIT_CHASE;
	monster_renew_patience(mon);
}

/**
 * Send a monster to look for the player at a grid, as if it had been told that
 * the player was there
 */
void monster_send_hunting(struct monster *mon, struct loc grid)
{
	monster_wake(mon, false, 100);
	monster_forget_player(mon);
	monster_remember_player(mon, grid, true);
}

/**
 * Update a monster's memory with what it perceives, or let the memory fade if
 * it perceives nothing.  Call once for each turn the monster takes.
 *
 * A retreating monster doesn't forget who it is running from, and one with a
 * grudge never stops looking.
 */
void monster_update_memory(struct monster *mon)
{
	enum monster_sense sense = monster_best_sense(mon);

	if (monster_sense_locates(sense)) {
		monster_remember_player(mon, monster_quarry_grid(mon), true);
	} else if (sense != SENSE_NONE) {
		monster_remember_player(mon, freshest_scent_grid(mon), false);
	} else if (monster_is_retreating(mon)) {
		return;
	} else if (monster_remembers_player(mon)) {
		if (--mon->memory.patience == 0) monster_forget_player(mon);
	} else if (monster_bears_grudge(mon) && !monster_is_stupid(mon)) {
		monster_start_prowling(mon);
	}
}

/**
 * Check if a monster is as close to a grid as it can expect to get
 */
static bool monster_has_reached(const struct monster *mon, struct loc grid)
{
	if (loc_eq(mon->grid, grid)) return true;

	/* Don't jostle with someone who got there first */
	return square_monster(cave, grid) && distance(mon->grid, grid) <= 2;
}

/**
 * ------------------------------------------------------------------------
 * Stages of pursuit
 *
 * Each returns true and sets *step to the offset of the adjacent grid to move
 * to, or returns false if it has nothing (more) to offer.
 * ------------------------------------------------------------------------ */
/**
 * Go to where the player was last perceived
 */
static bool pursue_chase(struct monster *mon, struct loc *step)
{
	if (monster_has_reached(mon, mon->memory.grid)) return false;
	return monster_path_step(mon, mon->memory.grid, step);
}

/**
 * Carry on the way the player was going, following any bends
 */
static bool pursue_follow(struct monster *mon, struct loc *step)
{
	/* Straight ahead first, then bear away, but never double back */
	static const int turns[] = { 0, 1, 7, 2, 6 };
	struct monster_memory *mem = &mon->memory;
	int ahead = 0;
	size_t i;

	if (loc_is_zero(mem->heading)) return false;
	if (mem->steps >= PURSUIT_FOLLOW_STEPS) return false;

	while (!loc_eq(clockwise_grid[ahead], mem->heading)) ahead++;

	for (i = 0; i < N_ELEMENTS(turns); i++) {
		struct loc offset = clockwise_grid[(ahead + turns[i]) % 8];

		if (monster_can_traverse(mon, loc_sum(mon->grid, offset))) {
			mem->heading = offset;
			mem->steps++;
			*step = offset;
			return true;
		}
	}

	return false;
}

/**
 * Pick somewhere to look for the player: near where they were last perceived,
 * or anywhere at all if the monster is prowling
 */
static struct loc search_pick_grid(const struct monster_memory *mem)
{
	if (mem->prowling) {
		return loc(randint0(cave->width), randint0(cave->height));
	}
	return rand_loc(mem->grid, PURSUIT_SEARCH_RADIUS, PURSUIT_SEARCH_RADIUS);
}

/**
 * Look around the area where the player was last perceived
 */
static bool pursue_search(struct monster *mon, struct loc *step)
{
	struct monster_memory *mem = &mon->memory;
	int tries, paths = 0;

	/* Keep going to the current place to look, if there is one */
	if (!loc_is_zero(mem->goal) && !monster_has_reached(mon, mem->goal) &&
			monster_path_step(mon, mem->goal, step)) {
		return true;
	}

	/* Pick a new one */
	for (tries = 0; tries < PURSUIT_SEARCH_TRIES; tries++) {
		struct loc grid = search_pick_grid(mem);

		if (!square_in_bounds_fully(cave, grid)) continue;
		if (!square_ispassable(cave, grid)) continue;
		if (monster_has_reached(mon, grid)) continue;
		if (monster_path_step(mon, grid, step)) {
			mem->goal = grid;
			return true;
		}
		if (++paths == PURSUIT_SEARCH_PATHS) break;
	}

	return false;
}

/**
 * What to do at each stage; a monster moves to the next stage when the current
 * one has nothing to offer.  To add a new way of hunting (tracking by canines,
 * say), add a stage to enum pursuit_stage and its handler here; the handler can
 * return false for monsters it does not suit.
 */
static bool (*const pursuit_plan[PURSUIT_MAX])(struct monster *mon,
		struct loc *step) = {
	[PURSUIT_NONE] = NULL,
	[PURSUIT_CHASE] = pursue_chase,
	[PURSUIT_FOLLOW] = pursue_follow,
	[PURSUIT_SEARCH] = pursue_search
};

/**
 * Choose a step for a monster which is hunting the player from memory.
 *
 * \param mon is the monster
 * \param step is set to the offset of the adjacent grid to move to on success
 * \return true if the monster has somewhere to go
 */
bool monster_pursue_memory(struct monster *mon, struct loc *step)
{
	struct monster_memory *mem = &mon->memory;

	if (!monster_remembers_player(mon)) return false;
	if (rf_has(mon->race->flags, RF_NEVER_MOVE)) return false;

	while (!pursuit_plan[mem->stage](mon, step)) {
		/* The last stage goes on until patience runs out */
		if (mem->stage + 1 == PURSUIT_MAX) return false;
		mem->stage++;
	}

	return true;
}
