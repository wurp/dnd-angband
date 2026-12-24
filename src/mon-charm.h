/**
 * \file mon-charm.h
 * \brief Monsters under the player's charm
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
#ifndef MONSTER_CHARM_H
#define MONSTER_CHARM_H

#include "monster.h"

/**
 * What can come of trying to charm a monster
 */
enum charm_result {
	CHARM_UNAFFECTED,	/**< This sort of monster can't be charmed */
	CHARM_TOO_MANY,		/**< The player can't control any more */
	CHARM_RESISTED,
	CHARM_SUCCEEDED
};

int charm_capacity(const struct player *p);
int charm_load(struct chunk *c);
int charm_chance(const struct monster *mon, int power);
int charm_break_chance(const struct monster *mon, const struct player *p);
bool monster_is_charmable(const struct monster *mon);
enum charm_result monster_try_charm(struct monster *mon, int power);
void monster_break_charm(struct monster *mon);
void monster_strain_charm(struct monster *mon);

#endif /* !MONSTER_CHARM_H */
