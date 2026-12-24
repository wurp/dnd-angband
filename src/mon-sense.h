/**
 * \file mon-sense.h
 * \brief What a monster can perceive of the player right now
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
#ifndef MONSTER_SENSE_H
#define MONSTER_SENSE_H

#include "monster.h"

/**
 * The ways a monster can perceive the player, from least to most informative
 */
enum monster_sense {
	SENSE_NONE = 0,	/**< No idea the player is there */
	SENSE_SMELL,	/**< On the player's trail, but not sure where it leads */
	SENSE_HEARING,	/**< Can hear where the player is */
	SENSE_LIFE,	/**< Can feel the player through solid rock */
	SENSE_SIGHT	/**< Can see the player */
};

int monster_hearing_range(const struct monster *mon);
bool monster_can_see_player(const struct monster *mon);
bool monster_can_hear(const struct monster *mon);
bool monster_can_smell(const struct monster *mon);
enum monster_sense monster_best_sense(const struct monster *mon);
bool monster_sense_locates(enum monster_sense sense);

#endif /* !MONSTER_SENSE_H */
