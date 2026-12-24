/**
 * \file obj-stash.h
 * \brief Items kept in the space inside every bag of holding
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
#ifndef OBJECT_STASH_H
#define OBJECT_STASH_H

#include "player.h"

int stash_count(const struct player *p);
bool stash_accepts(const struct object *obj);
bool stash_has_room(const struct player *p, const struct object *obj,
	int capacity);
void stash_add(struct player *p, struct object *obj);
struct object *stash_remove(struct player *p, struct object *obj, int num);
void stash_free(struct player *p);

#endif /* !OBJECT_STASH_H */
