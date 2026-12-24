/**
 * \file magic-jar.h
 * \brief Leaving your body in a jar to borrow another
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
#ifndef MAGIC_JAR_H
#define MAGIC_JAR_H

#include "monster.h"
#include "player.h"

bool monster_is_possessable(const struct monster *mon);
bool player_is_possessing(const struct player *p);
bool player_is_disguised(const struct player *p);
void jar_possess(struct player *p, struct monster *mon);
void jar_drop_disguise(struct player *p);
int jar_absorb_damage(struct player *p, int dam);
void jar_attack(struct player *p, struct monster *mon);
void jar_calc_state(const struct player *p, struct player_state *state);
void jar_return(struct player *p);
void jar_settle(struct player *p);
void jar_abandon_host(struct player *p);

#endif /* !MAGIC_JAR_H */
