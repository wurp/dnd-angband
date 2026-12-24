/**
 * \file gen-site.c
 * \brief Finding room on a finished level for a gathering of monsters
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
 * This serves scenes (gen-scene.c), clashes (gen-clash.c) and objectives
 * (gen-objective.c).
 */

#include "angband.h"
#include "cave.h"
#include "gen-site.h"
#include "monster.h"

/**
 * Check if monsters of a race might be found gathered somewhere.  That leaves
 * out those which are one of a kind, stay put, overrun the place, or can't be
 * seen for what they are.
 */
bool race_gathers(const struct monster_race *race)
{
	return !rf_has(race->flags, RF_UNIQUE) &&
		!rf_has(race->flags, RF_NEVER_MOVE) &&
		!rf_has(race->flags, RF_MULTIPLY) &&
		!rf_has(race->flags, RF_INVISIBLE) &&
		!rf_has(race->flags, RF_UNAWARE);
}

/**
 * Check if a grid is free for monsters to gather on.
 */
bool square_suits_site(struct chunk *c, struct loc grid)
{
	return square_in_bounds_fully(c, grid) && square_isempty(c, grid)
		&& !square_isvault(c, grid) && !square_ismon_restrict(c, grid)
		&& !loc_eq(grid, player->grid);
}

/**
 * List the free grids around the centre of a site, but not the centre itself,
 * with the nearest first and those at the same distance in random order.
 *
 * \param c is the chunk
 * \param centre is the centre of the site
 * \param grids has room for SITE_MAX_GRIDS
 * \return the number of grids
 */
int site_grids(struct chunk *c, struct loc centre, struct loc *grids)
{
	int count = 0, dist;

	for (dist = 1; dist <= SITE_RADIUS; dist++) {
		int start = count;
		struct loc grid;

		for (grid.y = centre.y - dist; grid.y <= centre.y + dist; grid.y++) {
			for (grid.x = centre.x - dist; grid.x <= centre.x + dist;
					grid.x++) {
				int swap;

				if (distance(centre, grid) != dist) continue;
				if (!square_suits_site(c, grid)) continue;
				if (!los(c, centre, grid)) continue;
				swap = rand_range(start, count);
				grids[count++] = grids[swap];
				grids[swap] = grid;
			}
		}
	}
	return count;
}

/**
 * Check if a site can be centred on a grid.
 */
static bool site_fits(struct chunk *c, struct loc centre, int needed)
{
	struct loc grids[SITE_MAX_GRIDS];
	int i;

	/* Something solid in the middle must not block the way */
	if (!square_suits_site(c, centre)) return false;
	for (i = 0; i < 8; i++) {
		if (!square_suits_site(c, loc_sum(centre, ddgrid_ddd[i])))
			return false;
	}
	return site_grids(c, centre, grids) >= needed;
}

/**
 * Find a site which passes some test.
 *
 * \param c is the chunk
 * \param fits is the test for whether a site can be centred on a grid
 * \param needed is passed on to that
 * \param avoid is the grid to keep away from
 * \param dist is how far to keep away from it
 * \param nearest is whether to get as near to avoid as that allows; otherwise,
 * the choice is random
 * \param centre is set to the centre of the site
 * \return true if there is somewhere
 */
bool site_find_where(struct chunk *c,
		bool (*fits)(struct chunk *c, struct loc centre, int needed),
		int needed, struct loc avoid, int dist, bool nearest,
		struct loc *centre)
{
	struct loc grid;
	int count = 0, best = 0;

	for (grid.y = 1; grid.y < c->height - 1; grid.y++) {
		for (grid.x = 1; grid.x < c->width - 1; grid.x++) {
			int d = distance(grid, avoid);

			if (d < dist) continue;
			if (nearest && count && d >= best) continue;
			if (!fits(c, grid, needed)) continue;
			count++;
			if (nearest || one_in_(count)) {
				best = d;
				*centre = grid;
			}
		}
	}
	return count > 0;
}

/**
 * Find a site with a number of free grids around the centre.  The rest is as
 * for site_find_where().
 */
bool site_find(struct chunk *c, int needed, struct loc avoid,
		int dist, bool nearest, struct loc *centre)
{
	return site_find_where(c, site_fits, needed, avoid, dist, nearest,
		centre);
}
