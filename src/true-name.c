/**
 * \file true-name.c
 * \brief The true names of unique monsters
 *
 * Whoever knows the true name of a unique can command it, but only once.  It
 * never forgives that.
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

#include "angband.h"
#include "init.h"
#include "mon-grudge.h"
#include "mon-scene.h"
#include "mon-timed.h"
#include "mon-util.h"
#include "mon-ally.h"
#include "player-timed.h"
#include "randname.h"
#include "true-name.h"

/**
 * Check what the player can do with a monster's true name
 */
enum true_name_state true_name_check(const struct monster *mon)
{
	return (enum true_name_state) monster_true_race(mon)->true_name;
}

/**
 * Learn a monster's true name
 */
void true_name_learn(struct monster *mon)
{
	char name[32];

	randname_make(RANDNAME_TOLKIEN, 5, 10, name, sizeof(name), name_sections);
	my_strcap(name);
	msg("You hear the true name of %s: %s.", mon->race->name,
		name);
	msg("Speak it, and you will be obeyed.  Once.");
	monster_true_race(mon)->true_name = TRUE_NAME_KNOWN;
}

/**
 * Speak a monster's true name, taking command of it for a number of turns
 */
void true_name_speak(struct monster *mon, int turns)
{
	monster_true_race(mon)->true_name = TRUE_NAME_SPENT;
	monster_wake(mon, false, 100);
	monster_leave_scene(mon);
	monster_start_quarrel(mon);
	monster_bear_lasting_grudge(mon);
	player_set_timed(player, TMD_COMMAND, turns, false, false);
	mon_inc_timed(mon, MON_TMD_COMMAND, turns, MON_TMD_FLG_NOTIFY);
}
