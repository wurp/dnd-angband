/**
 * \file mon-pursue.h
 * \brief Monster memory of the player, and hunting by it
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
#ifndef MONSTER_PURSUE_H
#define MONSTER_PURSUE_H

#include "monster.h"

struct loc monster_quarry_grid(const struct monster *mon);
void monster_update_memory(struct monster *mon);
void monster_forget_player(struct monster *mon);
bool monster_remembers_player(const struct monster *mon);
bool monster_has_lead(const struct monster *mon);
void monster_resume_hunt(struct monster *mon);
void monster_send_hunting(struct monster *mon, struct loc grid);
bool monster_pursue_memory(struct monster *mon, struct loc *step);

#endif /* !MONSTER_PURSUE_H */
