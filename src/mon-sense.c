/**
 * \file mon-sense.c
 * \brief What a monster can perceive of the player right now
 *
 * Nothing here has side effects or remembers anything; see mon-pursue.c for
 * what monsters do with what they have perceived.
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
#include "init.h"
#include "magic-jar.h"
#include "mon-predicate.h"
#include "mon-sense.h"
#include "player-timed.h"

/**
 * How far away a monster can hear the player, allowing for player stealth
 */
int monster_hearing_range(const struct monster *mon)
{
	return mon->race->hearing - player->state.skills[SKILL_STEALTH] / 3;
}

/**
 * Check if the monster can see the player
 */
bool monster_can_see_player(const struct monster *mon)
{
	if (player_is_disguised(player)) return false;
	if (!square_isview(cave, mon->grid)) return false;
	if (player->timed[TMD_COVERTRACKS] && (mon->cdis > z_info->max_sight / 4)) {
		return false;
	}
	return true;
}

/**
 * Check if the monster can hear anything
 */
bool monster_can_hear(const struct monster *mon)
{
	int noise = cave->noise.grids[mon->grid.y][mon->grid.x];

	return noise != 0 && monster_hearing_range(mon) > noise;
}

/**
 * Check if the monster can smell anything
 */
bool monster_can_smell(const struct monster *mon)
{
	int scent = cave->scent.grids[mon->grid.y][mon->grid.x];

	return scent != 0 && mon->race->smell > scent;
}

/**
 * Check if the monster can feel the player's presence through rock.  This is
 * limited to monsters which can travel through rock.
 */
static bool monster_can_feel_life(const struct monster *mon)
{
	return monster_passes_walls(mon) && mon->cdis <= mon->race->hearing;
}

/**
 * Get the most informative sense with which a monster perceives the player
 */
enum monster_sense monster_best_sense(const struct monster *mon)
{
	/* It may well sense someone, but not that it's the player */
	if (player_is_disguised(player)) return SENSE_NONE;

	if (monster_can_see_player(mon)) return SENSE_SIGHT;
	if (monster_can_feel_life(mon)) return SENSE_LIFE;
	if (monster_can_hear(mon)) return SENSE_HEARING;
	if (monster_can_smell(mon)) return SENSE_SMELL;
	return SENSE_NONE;
}

/**
 * Check if a sense tells a monster the actual position of the player
 */
bool monster_sense_locates(enum monster_sense sense)
{
	return sense > SENSE_SMELL;
}
