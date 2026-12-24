/**
 * \file borrowed-door.h
 * \brief Doors which lead to one another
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
#ifndef BORROWED_DOOR_H
#define BORROWED_DOOR_H

#include "cave.h"

/**
 * What came of trying to borrow a door
 */
enum borrow_result {
	BORROW_NO_DOOR,		/**< There's no door there */
	BORROW_ALREADY,		/**< It's borrowed already */
	BORROW_FIRST,		/**< It's borrowed, but leads nowhere yet */
	BORROW_LINKED		/**< It now leads to another */
};

enum borrow_result door_borrow(struct chunk *c, struct loc grid);
struct loc door_pass_through(struct chunk *c, struct loc grid);

#endif /* !BORROWED_DOOR_H */
