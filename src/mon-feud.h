/**
 * \file mon-feud.h
 * \brief How monsters from factions at feud treat one another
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
#ifndef MONSTER_FEUD_H
#define MONSTER_FEUD_H

#include "monster.h"

bool monster_is_rival(const struct monster *mon, const struct monster *other);
bool monster_notices_rival(const struct monster *mon,
	const struct monster *other);
bool monster_puts_rival_first(const struct monster *mon,
	const struct monster *rival);
const struct monster *monster_current_rival(const struct monster *mon);
const struct monster *monster_flees_rival(const struct monster *mon);
bool monster_is_feuding(const struct monster *mon);
void monster_tire_of_chase(struct monster *mon);
void monster_join_feud(struct monster *mon, const struct monster *rival);

#endif /* !MONSTER_FEUD_H */
