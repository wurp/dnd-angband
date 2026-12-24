/**
 * \file gen-clash.c
 * \brief Clashes: monsters from factions at feud found fighting each other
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
 * This only puts rivals within sight of each other.  Like other monsters, they
 * do nothing until the player is near enough to matter, and then what they do is
 * up to mon-feud.c.
 */

#include "angband.h"
#include "cave.h"
#include "gen-clash.h"
#include "gen-site.h"
#include "generate.h"
#include "init.h"
#include "mon-faction.h"
#include "mon-group.h"
#include "mon-make.h"
#include "monster.h"

/** One level in this many has a clash, if any factions suit it */
#define CLASH_LEVEL_CHANCE	5

/** How far a clash has to be from where the player arrives */
#define CLASH_MIN_DISTANCE	15

/** The same, for a clash which is staged on request */
#define CLASH_STAGE_DISTANCE	8

/** Free grids a clash needs */
#define CLASH_GRIDS			30

/** Races this many levels apart don't meet as equals */
#define CLASH_MISMATCH		5

/** How many times to try for a pair of factions for a level */
#define CLASH_TRIES			10

/** Turns of fear, at least, for those who are being hunted */
#define CLASH_PREY_FEAR		20

/**
 * One of the two bands in a clash
 */
struct band {
	struct monster_race *race;
	int number;
	bool hunted;
};

/**
 * ------------------------------------------------------------------------
 * Who takes part
 * ------------------------------------------------------------------------ */
/**
 * What clash_race_okay() should accept, since it can't be passed anything else
 */
static const struct faction *casting_faction;

/**
 * Check if a race can fight for casting_faction; for get_mon_num_prep().
 */
static bool clash_race_okay(struct monster_race *race)
{
	return race_faction(race) == casting_faction && race_gathers(race) &&
		!rf_has(race->flags, RF_NEVER_BLOW);
}

/**
 * Choose a race to fight for a faction, or NULL if there are none at a depth
 */
static struct monster_race *clash_pick_race(const struct faction *side,
		int depth)
{
	struct monster_race *race;

	casting_faction = side;
	get_mon_num_prep(clash_race_okay);
	race = get_mon_num(depth, depth);
	get_mon_num_prep(NULL);
	return race;
}

/**
 * Choose a faction which is at feud with another, or any if that is NULL
 */
static const struct faction *clash_pick_faction(const struct faction *enemy)
{
	const struct faction *f, *choice = NULL;
	int count = 0;

	for (f = factions; f; f = f->next) {
		if (enemy && !factions_feud(f, enemy)) continue;
		if (one_in_(++count)) choice = f;
	}
	return choice;
}

/**
 * Choose the bands for a clash.
 *
 * \param side1 is the first faction
 * \param side2 is the second, which should be at feud with the first
 * \param kind is the sort of clash
 * \param depth is the level to choose monsters for
 * \param bands is set to the two bands
 * \return false if either faction has nobody suitable
 */
static bool clash_muster(const struct faction *side1,
		const struct faction *side2, enum clash_kind kind, int depth,
		struct band bands[2])
{
	bool hunt = kind == CLASH_HUNT;
	int i;

	bands[0].race = clash_pick_race(side1, depth);
	bands[1].race = clash_pick_race(side2, depth);
	if (!bands[0].race || !bands[1].race) return false;

	/* Left to themselves, the strong hunt the weak */
	if (kind == CLASH_ANY) {
		int edge = bands[0].race->level - bands[1].race->level;

		hunt = ABS(edge) >= CLASH_MISMATCH || one_in_(3);
		if (hunt && edge < 0) {
			struct monster_race *tmp = bands[0].race;

			bands[0].race = bands[1].race;
			bands[1].race = tmp;
		}
	}

	for (i = 0; i < 2; i++) {
		bands[i].hunted = hunt && i == 1;
		bands[i].number = bands[i].hunted ?
			rand_range(1, 2) : rand_range(3, 5);
	}
	return true;
}

/**
 * ------------------------------------------------------------------------
 * Putting them together
 * ------------------------------------------------------------------------ */
/**
 * Take the nearest grid to another out of a list
 */
static struct loc take_nearest_grid(struct loc *grids, int *count,
		struct loc from)
{
	struct loc grid;
	int i, best = 0;

	assert(*count > 0);
	for (i = 1; i < *count; i++) {
		if (distance(grids[i], from) < distance(grids[best], from)) best = i;
	}
	grid = grids[best];
	grids[best] = grids[--(*count)];
	return grid;
}

/**
 * Place a band, awake.
 *
 * \param c is the chunk
 * \param band is the band
 * \param from is the grid to gather around
 * \param grids is the list of free grids; those used are taken out
 * \param count is the number of those
 */
static void clash_place_band(struct chunk *c, const struct band *band,
		struct loc from, struct loc *grids, int *count)
{
	struct monster_group_info info = { 0, MON_GROUP_LEADER };
	int i;

	info.index = monster_group_index_new(c);
	for (i = 0; i < band->number && *count > 0; i++) {
		struct loc grid = take_nearest_grid(grids, count, from);

		if (!place_new_monster(c, grid, band->race, false, false, info,
				ORIGIN_DROP)) {
			continue;
		}
		info.role = MON_GROUP_MEMBER;
		if (band->hunted && !rf_has(band->race->flags, RF_NO_FEAR)) {
			square_monster(c, grid)->m_timed[MON_TMD_FEAR] =
				CLASH_PREY_FEAR + randint1(CLASH_PREY_FEAR);
		}
	}
}

/**
 * Place both bands, on opposite sides of a site
 */
static void clash_place(struct chunk *c, const struct band bands[2],
		struct loc centre)
{
	struct loc grids[SITE_MAX_GRIDS];
	int count = site_grids(c, centre, grids);
	struct loc dir = ddgrid_ddd[randint0(8)];
	struct loc offset = loc(dir.x * SITE_RADIUS, dir.y * SITE_RADIUS);

	clash_place_band(c, &bands[0], loc_sum(centre, offset), grids, &count);
	clash_place_band(c, &bands[1], loc_diff(centre, offset), grids, &count);
}

/**
 * Set a clash as near as it will go to a grid, but not right on top of it.  On
 * a level too shallow for those involved, this uses the shallowest of them.
 *
 * \param c is the chunk
 * \param side1 is the first faction, or NULL for any
 * \param side2 is the second, or NULL for any which is at feud with the first
 * \param kind is the sort of clash
 * \param from is the grid
 * \param centre is set to the centre of the clash
 * \return true on success, or false if there was no room or were no monsters
 */
bool clash_stage_near(struct chunk *c, const struct faction *side1,
		const struct faction *side2, enum clash_kind kind,
		struct loc from, struct loc *centre)
{
	struct band bands[2];
	int depth;

	if (!side1) side1 = clash_pick_faction(side2);
	if (!side2) side2 = clash_pick_faction(side1);
	if (!side1 || !side2) return false;

	for (depth = MAX(1, c->depth); depth < z_info->max_depth; depth++) {
		if (!clash_muster(side1, side2, kind, depth, bands)) continue;
		if (!site_find(c, CLASH_GRIDS, from, CLASH_STAGE_DISTANCE, true,
				centre)) {
			return false;
		}
		clash_place(c, bands, *centre);
		return true;
	}
	return false;
}

/**
 * Perhaps add a clash to a finished level.
 *
 * \param c is the chunk
 * \param avoid is where the player is going to be
 */
void clash_populate_level(struct chunk *c, struct loc avoid)
{
	struct band bands[2];
	struct loc centre;
	int tries;

	if (!one_in_(CLASH_LEVEL_CHANCE)) return;
	for (tries = 0; tries < CLASH_TRIES; tries++) {
		const struct faction *side1 = clash_pick_faction(NULL);
		const struct faction *side2;

		if (!side1) return;
		side2 = clash_pick_faction(side1);
		if (!side2) continue;
		if (!clash_muster(side1, side2, CLASH_ANY, c->depth, bands)) {
			continue;
		}
		if (site_find(c, CLASH_GRIDS, avoid, CLASH_MIN_DISTANCE, false,
				&centre)) {
			clash_place(c, bands, centre);
		}
		return;
	}
}
