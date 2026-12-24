/**
 * \file mon-follow.c
 * \brief Charmed monsters going with the player from level to level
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
#include "mon-follow.h"
#include "mon-make.h"
#include "mon-predicate.h"

/** Most monsters which can come along */
#define MAX_FOLLOWERS		8

/** How near the player they must be, and how far away they can arrive */
#define FOLLOW_DISTANCE		2
#define ARRIVE_DISTANCE		10

/** Those on their way; only in use while the level changes */
static struct monster followers[MAX_FOLLOWERS];
static int num_followers = 0;

/**
 * Check if a monster is ready to leave with the player
 */
static bool monster_can_follow(const struct monster *mon, const struct player *p)
{
	return monster_is_charmed(mon) &&
		!rf_has(mon->race->flags, RF_NEVER_MOVE) &&
		!mon->m_timed[MON_TMD_SLEEP] && !mon->m_timed[MON_TMD_HOLD] &&
		distance(mon->grid, p->grid) <= FOLLOW_DISTANCE &&
		los(cave, mon->grid, p->grid);
}

/**
 * Take the charmed monsters near the player off the current level.  They leave
 * anything they carry behind.
 */
void followers_gather(struct player *p)
{
	int i;

	num_followers = 0;

	/* Single combat is just that */
	if (p->upkeep->arena_level) return;
	if (cave->name && streq(cave->name, "arena")) return;

	for (i = 1; i < cave_monster_max(cave); i++) {
		struct monster *mon = cave_monster(cave, i);
		struct monster *follower;

		if (num_followers == MAX_FOLLOWERS) break;
		if (!mon->race || !monster_can_follow(mon, p)) continue;

		/* Keep what doesn't depend on the level */
		follower = &followers[num_followers++];
		memset(follower, 0, sizeof(*follower));
		follower->race = mon->race;
		follower->original_race = mon->original_race;
		follower->hp = mon->hp;
		follower->maxhp = mon->maxhp;
		follower->mspeed = mon->mspeed;
		follower->energy = mon->energy;
		follower->attr = mon->attr;
		memcpy(follower->m_timed, mon->m_timed, sizeof(mon->m_timed));

		delete_monster_idx(cave, i);
	}
}

/**
 * Check if a follower can arrive in a grid
 */
static bool square_suits_arrival(struct chunk *c, struct loc grid)
{
	return square_isempty(c, grid) && !square_isvault(c, grid);
}

/**
 * Find somewhere near the player for a follower to arrive, within sight if
 * possible
 *
 * \return true if there is somewhere, and set *grid to it
 */
static bool find_arrival_grid(const struct player *p, struct loc *grid)
{
	int in_sight, dist;

	for (in_sight = 1; in_sight >= 0; in_sight--) {
		for (dist = 1; dist <= ARRIVE_DISTANCE; dist++) {
			if (scatter_ext(cave, grid, 1, p->grid, dist, in_sight == 1,
					square_suits_arrival)) {
				return true;
			}
		}
	}

	return false;
}

/**
 * Put the monsters which came with the player on the new level
 */
void followers_arrive(struct player *p)
{
	int i;

	for (i = 0; i < num_followers; i++) {
		struct loc grid;

		/* Anyone there's no room for gets lost on the way */
		if (find_arrival_grid(p, &grid)) {
			(void) place_monster(cave, grid, &followers[i], 0);
		}
	}
	num_followers = 0;
}
