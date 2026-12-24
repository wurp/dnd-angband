/**
 * \file mon-tactics.h
 * \brief How monsters position themselves in a fight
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
#ifndef MONSTER_TACTICS_H
#define MONSTER_TACTICS_H

#include "monster.h"

/**
 * What a tactic has to say about a monster's move
 */
enum tactic_result {
	TACTIC_NONE,	/**< Nothing; move as usual */
	TACTIC_HOLD,	/**< Stay put */
	TACTIC_MOVE	/**< Take the given step */
};

enum tactic_result monster_choose_tactic(struct monster *mon,
	struct loc target, struct loc *step);

#endif /* !MONSTER_TACTICS_H */
