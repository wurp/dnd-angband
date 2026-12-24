/**
 * \file mon-charm.c
 * \brief Falling under the player's charm, and breaking free of it
 *
 * A charm lasts until the monster breaks it.  It gets a chance to do so every
 * so often, whatever is going on at the time, and does so at once if the player
 * attacks it.  What charmed monsters do is decided in mon-ally.c.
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
#include "cave.h"
#include "mon-charm.h"
#include "mon-group.h"
#include "mon-predicate.h"
#include "mon-pursue.h"
#include "mon-scene.h"
#include "mon-timed.h"
#include "mon-util.h"
#include "player-util.h"
#include "target.h"

/** Longest a charm can last, in monster turns */
#define CHARM_DURATION		10000

/** Turns between a monster's chances to break free */
#define CHARM_STRAIN_TURNS	100

/** Percentage chances to charm, and to break free, at equal levels */
#define CHARM_BASE_CHANCE	60
#define CHARM_BREAK_BASE	15

/** How much harder it is to charm someone the player is fighting */
#define CHARM_QUARREL_PENALTY	15

/**
 * Get how much of the player's capacity a monster takes up
 */
static int charm_weight(const struct monster *mon)
{
	return MAX(mon->race->level, 1);
}

/**
 * Get the total level of monsters the player can keep charmed at once
 */
int charm_capacity(const struct player *p)
{
	return p->lev * 3 / 2;
}

/**
 * Get the total level of the monsters which are charmed
 */
int charm_load(struct chunk *c)
{
	int i, load = 0;

	for (i = 1; i < cave_monster_max(c); i++) {
		const struct monster *mon = cave_monster(c, i);

		if (!mon->race || monster_is_captive(mon)) continue;
		if (monster_is_charmed(mon)) load += charm_weight(mon);
	}

	return load;
}

/**
 * Check if a monster has the sort of mind which can be charmed
 */
bool monster_is_charmable(const struct monster *mon)
{
	return !monster_is_unique(mon) && !monster_is_objective(mon) &&
		monster_is_living(mon) &&
		!monster_is_stupid(mon) && !monster_is_camouflaged(mon) &&
		!rf_has(mon->race->flags, RF_EMPTY_MIND);
}

/**
 * Get the percentage chance to charm a monster which can be charmed
 *
 * \param mon is the monster
 * \param power is the level at which the charm is cast
 */
int charm_chance(const struct monster *mon, int power)
{
	int chance = CHARM_BASE_CHANCE + 2 * (power - mon->race->level);

	if (monster_quarrels(mon)) chance -= CHARM_QUARREL_PENALTY;
	return MAX(5, MIN(95, chance));
}

/**
 * Get the percentage chance for a charmed monster to break free, each time it
 * gets the opportunity
 */
int charm_break_chance(const struct monster *mon, const struct player *p)
{
	int chance = CHARM_BREAK_BASE + mon->race->level - p->lev;

	chance = MAX(3, MIN(50, chance));

	/* Being badly hurt makes them think again */
	return (mon->hp < mon->maxhp / 2) ? 2 * chance : chance;
}

/**
 * Try to charm a monster.
 *
 * \param mon is the monster
 * \param power is the level at which the charm is cast
 */
enum charm_result monster_try_charm(struct monster *mon, int power)
{
	if (monster_is_charmed(mon) || !monster_is_charmable(mon) ||
			player->upkeep->arena_level) {
		return CHARM_UNAFFECTED;
	}
	if (charm_load(cave) + charm_weight(mon) > charm_capacity(player)) {
		return CHARM_TOO_MANY;
	}
	if (randint0(100) >= charm_chance(mon, power)) return CHARM_RESISTED;

	/* They leave their old friends and quarrels behind */
	monster_leave_scene(mon);
	monster_remove_from_groups(cave, mon);
	memset(mon->group_info, 0, sizeof(mon->group_info));
	monster_group_start(cave, mon, PRIMARY_GROUP);
	monster_forget_player(mon);
	mflag_off(mon->mflag, MFLAG_QUARREL);
	mflag_off(mon->mflag, MFLAG_RETREATING);
	mflag_off(mon->mflag, MFLAG_RETURNING);
	monster_wake(mon, false, 100);
	mon_clear_timed(mon, MON_TMD_FEAR, MON_TMD_FLG_NOMESSAGE);
	mon_clear_timed(mon, MON_TMD_HOLD, MON_TMD_FLG_NOMESSAGE);
	mon_inc_timed(mon, MON_TMD_CHARM, CHARM_DURATION, MON_TMD_FLG_NOTIFY);

	/* Don't shoot them by mistake */
	if (target_get_monster() == mon) target_set_monster(NULL);

	square_light_spot(cave, mon->grid);
	return CHARM_SUCCEEDED;
}

/**
 * Free a monster from the player's charm.  A captive the player is rescuing
 * follows for better reasons than that, and forgives accidents.
 */
void monster_break_charm(struct monster *mon)
{
	if (monster_is_captive(mon)) return;
	if (!mon_clear_timed(mon, MON_TMD_CHARM, MON_TMD_FLG_NOTIFY)) return;

	/* It knows who did this */
	mflag_on(mon->mflag, MFLAG_AWARE);
	square_light_spot(cave, mon->grid);
	disturb(player);
}

/**
 * Wear away at the charm on a monster.  Call once for each turn it could take.
 */
void monster_strain_charm(struct monster *mon)
{
	bool chance_due = (mon->m_timed[MON_TMD_CHARM] % CHARM_STRAIN_TURNS) == 1;

	if (monster_is_captive(mon)) return;
	if (mon->m_timed[MON_TMD_CHARM] <= 1 || (chance_due &&
			randint0(100) < charm_break_chance(mon, player))) {
		monster_break_charm(mon);
	} else {
		mon_dec_timed(mon, MON_TMD_CHARM, 1, 0);
	}
}
