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
#include "generate.h"
#include "mon-predicate.h"
#include "mon-pursue.h"
#include "mon-sense.h"
#include "mon-util.h"
#include "z-queue.h"

/** Turns a monster of normal intelligence keeps hunting without a clue */
#define PURSUIT_PATIENCE	30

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
	if (monster_remembers_player(mon) && mem->located == located) {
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
	mem->goal = loc(0, 0);
	mem->steps = 0;
	mem->stage = PURSUIT_CHASE;

	/* Allow time to get there */
	mem->patience = MIN(255, 1 + 2 * distance(mon->grid, grid) +
		pursuit_patience(mon));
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
 * Update a monster's memory with what it perceives, or let the memory fade if
 * it perceives nothing.  Call once for each turn the monster takes.
 */
void monster_update_memory(struct monster *mon)
{
	enum monster_sense sense = monster_best_sense(mon);

	if (monster_sense_locates(sense)) {
		monster_remember_player(mon, monster_quarry_grid(mon), true);
	} else if (sense != SENSE_NONE) {
		monster_remember_player(mon, freshest_scent_grid(mon), false);
	} else if (monster_remembers_player(mon) &&
			--mon->memory.patience == 0) {
		monster_forget_player(mon);
	}
}

/**
 * ------------------------------------------------------------------------
 * Finding a way
 * ------------------------------------------------------------------------ */
/**
 * Check if a monster could make its way through a grid, ignoring any other
 * monsters there
 */
static bool monster_can_traverse(const struct monster *mon, struct loc grid)
{
	if (!square_in_bounds_fully(cave, grid)) return false;
	if (monster_hates_grid(mon, grid)) return false;
	if (square_ispassable(cave, grid)) return true;
	if (square_isperm(cave, grid)) return false;
	if (monster_passes_walls(mon)) return true;
	if (square_iscloseddoor(cave, grid) || square_issecretdoor(cave, grid)) {
		return rf_has(mon->race->flags, RF_OPEN_DOOR) ||
			rf_has(mon->race->flags, RF_BASH_DOOR);
	}
	return false;
}

/**
 * Find the first step of a shortest path for a monster to a grid.
 *
 * \param mon is the monster
 * \param goal is the grid to reach
 * \param step is set to the offset of the first step on success
 * \return true if there is a path of at least one step
 */
static bool monster_path_step(const struct monster *mon, struct loc goal,
		struct loc *step)
{
	struct queue *queue;
	bool *seen;
	bool found = false;

	if (loc_eq(mon->grid, goal) || !monster_can_traverse(mon, goal)) {
		return false;
	}

	/* Spread out from the goal until we meet the monster */
	queue = q_new(cave->height * cave->width);
	seen = mem_zalloc(cave->height * cave->width * sizeof(*seen));
	seen[grid_to_i(goal, cave->width)] = true;
	q_push_int(queue, grid_to_i(goal, cave->width));

	while (!found && q_len(queue) > 0) {
		struct loc next;
		int i;

		i_to_grid(q_pop_int(queue), cave->width, &next);
		for (i = 0; i < 8; i++) {
			struct loc grid = loc_sum(next, ddgrid_ddd[i]);
			int idx;

			if (loc_eq(grid, mon->grid)) {
				*step = loc_diff(next, mon->grid);
				found = true;
				break;
			}
			if (!monster_can_traverse(mon, grid)) continue;
			idx = grid_to_i(grid, cave->width);
			if (seen[idx]) continue;
			seen[idx] = true;
			q_push_int(queue, idx);
		}
	}

	mem_free(seen);
	q_free(queue);
	return found;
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
		struct loc grid = rand_loc(mem->grid, PURSUIT_SEARCH_RADIUS,
			PURSUIT_SEARCH_RADIUS);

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
