/**
 * \file mon-grudge.h
 * \brief Uniques who retreat when wounded, and come back for the player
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
#ifndef MONSTER_GRUDGE_H
#define MONSTER_GRUDGE_H

#include "monster.h"
#include "player.h"

void monster_consider_retreat(struct monster *mon, int old_hp);
bool monster_is_tending_wounds(const struct monster *mon);
void monster_update_resolve(struct monster *mon);
void monster_bear_lasting_grudge(struct monster *mon);
void monster_recall_grudge(struct monster *mon);
void grudge_stalk_level(struct chunk *c, const struct player *p);

#endif /* !MONSTER_GRUDGE_H */
