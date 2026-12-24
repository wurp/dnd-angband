/**
 * \file true-name.h
 * \brief The true names of unique monsters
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
#ifndef TRUE_NAME_H
#define TRUE_NAME_H

#include "monster.h"

/**
 * What the player can do with a unique's true name
 */
enum true_name_state {
	TRUE_NAME_UNKNOWN = 0,	/**< The player has yet to learn it */
	TRUE_NAME_KNOWN,		/**< The player can use it */
	TRUE_NAME_SPENT			/**< The player has used it */
};

enum true_name_state true_name_check(const struct monster *mon);
void true_name_learn(struct monster *mon);
void true_name_speak(struct monster *mon, int turns);

#endif /* !TRUE_NAME_H */
