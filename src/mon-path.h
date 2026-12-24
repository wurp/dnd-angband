/**
 * \file mon-path.h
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
#ifndef MONSTER_PATH_H
#define MONSTER_PATH_H

#include "monster.h"

/**
 * Decide whether a path for a monster may use a grid
 */
typedef bool (*path_grid_test)(const struct monster *mon, struct loc grid,
	const void *context);

bool monster_can_traverse(const struct monster *mon, struct loc grid);
bool monster_path_step_through(const struct monster *mon, struct loc goal,
	path_grid_test usable, const void *context, int max_steps,
	struct loc *step);
bool monster_path_step(const struct monster *mon, struct loc goal,
	struct loc *step);

#endif /* !MONSTER_PATH_H */
