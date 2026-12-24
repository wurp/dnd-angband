/**
 * \file telekinesis.h
 * \brief Moving things from a distance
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
#ifndef TELEKINESIS_H
#define TELEKINESIS_H

#include "z-type.h"

struct point_set *telekinesis_grids(void);
void telekinesis_describe(struct loc grid, char *buf, size_t max);
bool telekinesis(struct loc grid, int strength);

#endif /* !TELEKINESIS_H */
