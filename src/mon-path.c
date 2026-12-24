/**
 * \file mon-path.c
 * \brief Finding a way for monsters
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
#include "mon-path.h"
#include "mon-predicate.h"
#include "mon-util.h"
#include "z-queue.h"

/**
 * Check if a monster could make its way through a grid, ignoring any other
 * monsters there
 */
bool monster_can_traverse(const struct monster *mon, struct loc grid)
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
 * Find the first step of a shortest path for a monster to a grid, using only
 * grids which pass a test.
 *
 * \param mon is the monster
 * \param goal is the grid to reach
 * \param usable is the test; it must reject grids which are out of bounds
 * \param context is passed on to the test
 * \param max_steps is the longest path to accept, or 0 for no limit
 * \param step is set to the offset of the first step on success
 * \return true if there is a path of at least one step
 */
bool monster_path_step_through(const struct monster *mon, struct loc goal,
		path_grid_test usable, const void *context, int max_steps,
		struct loc *step)
{
	struct queue *queue;
	int *steps;
	bool found = false;

	if (loc_eq(mon->grid, goal) || !usable(mon, goal, context)) return false;

	/* Spread out from the goal until we meet the monster */
	queue = q_new(cave->height * cave->width);
	steps = mem_zalloc(cave->height * cave->width * sizeof(*steps));
	steps[grid_to_i(goal, cave->width)] = 1;
	q_push_int(queue, grid_to_i(goal, cave->width));

	while (!found && q_len(queue) > 0) {
		int here = q_pop_int(queue);
		struct loc next;
		int i;

		/* Everything still queued is at least this far away */
		if (max_steps && steps[here] > max_steps) break;

		i_to_grid(here, cave->width, &next);
		for (i = 0; i < 8; i++) {
			struct loc grid = loc_sum(next, ddgrid_ddd[i]);
			int idx;

			if (loc_eq(grid, mon->grid)) {
				*step = loc_diff(next, mon->grid);
				found = true;
				break;
			}
			if (!usable(mon, grid, context)) continue;
			idx = grid_to_i(grid, cave->width);
			if (steps[idx]) continue;
			steps[idx] = steps[here] + 1;
			q_push_int(queue, idx);
		}
	}

	mem_free(steps);
	q_free(queue);
	return found;
}

/**
 * Accept any grid the monster can get through
 */
static bool path_grid_any(const struct monster *mon, struct loc grid,
		const void *context)
{
	return monster_can_traverse(mon, grid);
}

/**
 * Find the first step of a shortest path for a monster to a grid.
 *
 * \param mon is the monster
 * \param goal is the grid to reach
 * \param step is set to the offset of the first step on success
 * \return true if there is a path of at least one step
 */
bool monster_path_step(const struct monster *mon, struct loc goal,
		struct loc *step)
{
	return monster_path_step_through(mon, goal, path_grid_any, NULL, 0, step);
}
