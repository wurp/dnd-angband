/**
 * \file mon-follow.h
 * \brief Charmed monsters going with the player from level to level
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
#ifndef MONSTER_FOLLOW_H
#define MONSTER_FOLLOW_H

struct player;

void followers_gather(struct player *p);
void followers_arrive(struct player *p);

#endif /* !MONSTER_FOLLOW_H */
