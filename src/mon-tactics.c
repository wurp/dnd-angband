/**
 * \file mon-tactics.c
 * \brief How monsters position themselves in a fight
 *
 * Tactics apply to monsters which can see the player and aren't running away.
 * Each one in tactics[] either decides what the monster does or passes.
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
#include "mon-group.h"
#include "mon-path.h"
#include "mon-predicate.h"
#include "mon-tactics.h"
#include "mon-util.h"
#include "player-timed.h"
#include "project.h"

/** How much further than their preferred range archers will stop to shoot */
#define STANDOFF_SLACK		2

/** Fewest monsters which will work together to surround the player */
#define FLANK_MIN_GROUP		3

/** Directions from which the player can be attacked */
#define FLANK_SIDES			8

/** Longest detour, beyond the direct distance, to get round the player */
#define FLANK_DETOUR		6

/**
 * ------------------------------------------------------------------------
 * Archers
 * ------------------------------------------------------------------------ */
/**
 * Check if an archer in a grid would have a clear shot, with no-one in the way
 */
static bool standoff_clear_shot(struct loc grid, struct loc target)
{
	return projectable(cave, grid, target, PROJECT_STOP);
}

/**
 * Find a step to a grid with a clear shot
 *
 * \param mon is the archer
 * \param target is the grid to shoot at
 * \param min is the least distance to be from the target
 * \param max is the greatest distance to be from the target
 * \param step is set to the offset of the furthest suitable grid on success
 * \return true if there is a suitable grid
 */
static bool standoff_find_step(const struct monster *mon, struct loc target,
		int min, int max, struct loc *step)
{
	bool found = false;
	int i;

	for (i = 0; i < 8; i++) {
		struct loc grid = loc_sum(mon->grid, ddgrid_ddd[i]);
		int dist = distance(grid, target);

		if (dist < min || dist > max) continue;
		if (!square_in_bounds_fully(cave, grid)) continue;
		if (!square_isempty(cave, grid)) continue;
		if (monster_hates_grid(mon, grid)) continue;
		if (!standoff_clear_shot(grid, target)) continue;

		/* Only something further away will do from now on */
		min = dist + 1;
		*step = ddgrid_ddd[i];
		found = true;
	}

	return found;
}

/**
 * Archers stop at a comfortable range, and back away from anyone who closes in.
 * Those who are caught may stand and fight, so they can be run down.
 */
static enum tactic_result tactic_standoff(struct monster *mon,
		struct loc target, struct loc *step)
{
	int dist = distance(mon->grid, target);
	int furthest = mon->best_range + STANDOFF_SLACK;

	if (!monster_loves_archery(mon)) return TACTIC_NONE;
	if (rf_has(mon->race->flags, RF_NEVER_MOVE)) return TACTIC_NONE;
	if (mon->group_info[PRIMARY_GROUP].role == MON_GROUP_BODYGUARD) {
		return TACTIC_NONE;
	}
	if (player->timed[TMD_TAUNT]) return TACTIC_NONE;
	if (dist > furthest) return TACTIC_NONE;
	if (!projectable(cave, mon->grid, target, PROJECT_SHORT)) {
		return TACTIC_NONE;
	}

	if (dist >= mon->best_range) {
		/* Move aside if there's a friend in the way */
		if (!standoff_clear_shot(mon->grid, target) &&
				standoff_find_step(mon, target, mon->best_range, furthest,
				step)) {
			return TACTIC_MOVE;
		}
		return TACTIC_HOLD;
	}

	if (dist <= 1 && one_in_(2)) return TACTIC_NONE;
	if (standoff_find_step(mon, target, dist + 1, furthest, step)) {
		return TACTIC_MOVE;
	}

	/* Cornered */
	return (dist <= 1) ? TACTIC_NONE : TACTIC_HOLD;
}

/**
 * ------------------------------------------------------------------------
 * Packs
 *
 * The members of a pack who can see the player each take a side to attack
 * from.  The nearest chooses first, and each of the others prefers a side well
 * away from those already taken.
 * ------------------------------------------------------------------------ */
/**
 * Check if a monster works with others to surround the player
 */
static bool monster_hunts_in_pack(const struct monster *mon)
{
	if (rf_has(mon->race->flags, RF_NEVER_MOVE)) return false;
	if (rf_has(mon->race->flags, RF_GROUP_AI)) return true;
	if (monster_is_stupid(mon)) return false;

	/* Those who would rather shoot or cast don't rush in */
	if (mon->best_range > 1) return false;

	return monster_primary_group_size(cave, mon) >= FLANK_MIN_GROUP;
}

/**
 * Check if a monster can stand in a grid when surrounding the target
 */
static bool flank_grid_open(const struct monster *mon, struct loc grid,
		struct loc target)
{
	return monster_can_traverse(mon, grid) &&
		square(cave, grid)->mon == 0 &&
		!square_iswarded(cave, grid) &&
		los(cave, target, grid);
}

/**
 * A way round the target
 */
struct flank_route {
	struct loc target;	/**< Who to get round */
	struct loc goal;	/**< The grid next to them to reach */
};

/**
 * Check if a monster can use a grid on its way round the target.  It has to
 * stay in sight, so as not to lose track of the target, but out of reach until
 * it gets to its goal.
 */
static bool flank_grid_usable(const struct monster *mon, struct loc grid,
		const void *context)
{
	const struct flank_route *route = context;

	if (!flank_grid_open(mon, grid, route->target)) return false;
	return loc_eq(grid, route->goal) || distance(grid, route->target) > 1;
}

/**
 * Get the ally's distance from the target if it has a better claim to choose
 * a side than the monster does, or 0 if not
 */
static int flank_claim(const struct monster *mon, const struct monster *ally,
		struct loc target)
{
	int mine = distance(mon->grid, target);
	int theirs = distance(ally->grid, target);

	if (ally == mon || theirs == 0 || theirs > mine) return 0;
	if (theirs == mine && ally->midx > mon->midx) return 0;
	if (ally->m_timed[MON_TMD_SLEEP] || ally->m_timed[MON_TMD_FEAR]) return 0;
	if (monster_is_retreating(ally)) return 0;
	return los(cave, ally->grid, target) ? theirs : 0;
}

/**
 * List the allies who choose their sides before the monster does, nearest to
 * the target first.
 *
 * \return the number of allies listed, at most FLANK_SIDES
 */
static int flank_allies_ahead(const struct monster *mon, struct loc target,
		const struct monster *ahead[FLANK_SIDES])
{
	int index = mon->group_info[PRIMARY_GROUP].index;
	struct mon_group_list_entry *entry =
		monster_group_by_index(cave, index)->member_list;
	int count = 0;

	for (; entry; entry = entry->next) {
		const struct monster *ally = cave_monster(cave, entry->midx);
		int i;

		if (!flank_claim(mon, ally, target)) continue;

		/* Insert it in order, dropping the furthest if there are too many */
		i = (count < FLANK_SIDES) ? count++ : FLANK_SIDES;
		while (i > 0 && flank_claim(ahead[i - 1], ally, target)) {
			if (i < FLANK_SIDES) ahead[i] = ahead[i - 1];
			i--;
		}
		if (i < FLANK_SIDES) ahead[i] = ally;
	}

	return count;
}

/**
 * Choose the best side of the target which is still open to a monster.
 *
 * \param from is where the monster is
 * \param target is the grid to surround
 * \param open is which sides can be chosen
 * \param taken is which sides have been chosen by others
 * \return the side, as an index to clockwise_grid[], or -1 if there is none
 */
static int flank_choose_side(struct loc from, struct loc target,
		const bool open[FLANK_SIDES], const bool taken[FLANK_SIDES])
{
	int side, best = -1, best_score = 0;

	for (side = 0; side < FLANK_SIDES; side++) {
		int i, gap = 0, score;

		if (!open[side] || taken[side]) continue;

		/* Get the distance round the target to the nearest side taken */
		for (i = 1; i <= FLANK_SIDES / 2 && !gap; i++) {
			if (taken[(side + i) % FLANK_SIDES] ||
					taken[(side + FLANK_SIDES - i) % FLANK_SIDES]) {
				gap = i;
			}
		}

		score = 2 * gap -
			distance(from, loc_sum(target, clockwise_grid[side]));
		if (best < 0 || score > best_score) {
			best = side;
			best_score = score;
		}
	}

	return best;
}

/**
 * Packs surround the player, rather than queueing up on one side
 */
static enum tactic_result tactic_flank(struct monster *mon, struct loc target,
		struct loc *step)
{
	const struct monster *ahead[FLANK_SIDES];
	bool open[FLANK_SIDES], taken[FLANK_SIDES] = { false };
	int dist = distance(mon->grid, target);
	int i, side, count;

	/* Those already in place attack */
	if (dist <= 1 || !monster_hunts_in_pack(mon)) return TACTIC_NONE;

	for (side = 0; side < FLANK_SIDES; side++) {
		open[side] = flank_grid_open(mon,
			loc_sum(target, clockwise_grid[side]), target);
	}

	/* Let those ahead choose; they may already be there */
	count = flank_allies_ahead(mon, target, ahead);
	for (i = 0; i < count; i++) {
		struct loc offset = loc_diff(ahead[i]->grid, target);

		for (side = 0; side < FLANK_SIDES; side++) {
			if (loc_eq(clockwise_grid[side], offset)) break;
		}
		if (side == FLANK_SIDES) {
			side = flank_choose_side(ahead[i]->grid, target, open, taken);
		}
		if (side >= 0) taken[side] = true;
	}

	/* Take the best side which can be reached */
	while ((side = flank_choose_side(mon->grid, target, open, taken)) >= 0) {
		struct flank_route route = {
			target, loc_sum(target, clockwise_grid[side])
		};

		if (monster_path_step_through(mon, route.goal, flank_grid_usable,
				&route, dist + FLANK_DETOUR, step)) {
			return TACTIC_MOVE;
		}
		open[side] = false;
	}

	return TACTIC_NONE;
}

/**
 * ------------------------------------------------------------------------
 * Choosing a tactic
 * ------------------------------------------------------------------------ */
/**
 * The tactics, in the order they are considered.  To add a new one, add its
 * handler here; the handler returns TACTIC_NONE for monsters it does not suit.
 */
static enum tactic_result (*const tactics[])(struct monster *mon,
		struct loc target, struct loc *step) = {
	tactic_standoff,
	tactic_flank
};

/**
 * Choose how a monster which can see its target should position itself.
 *
 * \param mon is the monster, with its combat ranges up to date
 * \param target is the position of the player or decoy, which the monster must
 * be able to see
 * \param step is set to the offset of the adjacent grid to move to if the
 * result is TACTIC_MOVE
 */
enum tactic_result monster_choose_tactic(struct monster *mon,
		struct loc target, struct loc *step)
{
	size_t i;

	for (i = 0; i < N_ELEMENTS(tactics); i++) {
		enum tactic_result result = tactics[i](mon, target, step);

		if (result != TACTIC_NONE) return result;
	}

	return TACTIC_NONE;
}
