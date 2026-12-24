/**
 * \file mon-ally.h
 * \brief How charmed monsters behave, and how others treat them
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
#ifndef MONSTER_ALLY_H
#define MONSTER_ALLY_H

#include "monster.h"

void monster_start_quarrel(struct monster *mon);
void monster_mistake_for_player(struct monster *mon, int turns);
bool monster_ignores_player(const struct monster *mon);
bool monster_is_enemy(const struct monster *mon, const struct monster *other);
void monster_strike_enemy(struct monster *mon, struct monster *enemy);
bool monster_fight_enemy(struct monster *mon);
bool monster_ally_step(struct monster *mon, struct loc *step);

#endif /* !MONSTER_ALLY_H */
