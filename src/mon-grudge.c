/**
 * \file mon-grudge.c
 * \brief Uniques who retreat when wounded, and come back for the player
 *
 * A unique the player wounds badly breaks off the fight, gets out of sight and
 * tends its wounds, then comes back.  From then on it bears a grudge, which is
 * kept in its race and so outlasts the level: it no longer sleeps, it searches
 * for the player, and it may follow the player to other levels.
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
#include "generate.h"
#include "init.h"
#include "mon-desc.h"
#include "mon-grudge.h"
#include "mon-make.h"
#include "mon-msg.h"
#include "mon-predicate.h"
#include "mon-pursue.h"
#include "mon-sense.h"
#include "mon-util.h"
#include "player-util.h"

/** Percentages of full health at which to retreat, and to come back */
#define RETREAT_HEALTH		30
#define RALLY_HEALTH		70

/** Times a unique will retreat before resolving to fight to the end */
#define GRUDGE_MAX			3

/** One in this many new levels has an unwelcome visitor, if there is one */
#define STALK_CHANCE		3

/** How far out of its depth a unique will be to follow the player */
#define STALK_OUT_OF_DEPTH	5

/** One this many times shallower than the level won't dare to follow */
#define STALK_COWARDICE		2

/** Attempts to find somewhere out of the player's sight to put it */
#define STALK_TRIES			100

/**
 * Check if a monster's health is below a percentage of its maximum
 */
static bool health_below(const struct monster *mon, int hp, int percent)
{
	return (int32_t) hp * 100 < (int32_t) mon->maxhp * percent;
}

/**
 * Check if a monster is the sort to live to fight another day
 */
static bool monster_would_retreat(const struct monster *mon)
{
	if (!monster_is_unique(mon)) return false;
	if (rf_has(mon->race->flags, RF_NO_FEAR)) return false;
	if (rf_has(mon->race->flags, RF_NEVER_MOVE)) return false;
	if (player->upkeep->arena_level) return false;

	/* The more often it has run, the less likely it is to run again */
	return randint0(GRUDGE_MAX) >= monster_true_race(mon)->grudge;
}

/**
 * Let a monster decide whether to retreat, when the player has wounded it but
 * not killed it.
 *
 * \param mon is the monster
 * \param old_hp is the monster's hitpoints before it was wounded
 */
void monster_consider_retreat(struct monster *mon, int old_hp)
{
	/* Decide once, on becoming badly wounded, not at every blow */
	if (health_below(mon, old_hp, RETREAT_HEALTH)) return;
	if (!health_below(mon, mon->hp, RETREAT_HEALTH)) return;
	if (monster_is_retreating(mon) || !monster_would_retreat(mon)) return;

	mflag_on(mon->mflag, MFLAG_RETREATING);
	mflag_off(mon->mflag, MFLAG_RETURNING);
	monster_true_race(mon)->grudge++;

	/* If it's terrified as well, that is what the player will notice */
	if (monster_is_visible(mon) && !mon->m_timed[MON_TMD_FEAR]) {
		add_monster_message(mon, MON_MSG_RETREAT, true);
	}
}

/**
 * Check if a monster has got away and can see to its wounds
 */
bool monster_is_tending_wounds(const struct monster *mon)
{
	return monster_is_retreating(mon) &&
		!monster_sense_locates(monster_best_sense(mon));
}

/**
 * Let a monster come back once it has recovered, and make itself known when it
 * finds the player.  Call once for each turn the monster takes.
 */
void monster_update_resolve(struct monster *mon)
{
	if (monster_is_retreating(mon) &&
			!health_below(mon, mon->hp, RALLY_HEALTH)) {
		mflag_off(mon->mflag, MFLAG_RETREATING);
		mflag_on(mon->mflag, MFLAG_RETURNING);
		monster_resume_hunt(mon);
	}

	if (mflag_has(mon->mflag, MFLAG_RETURNING) && monster_is_obvious(mon) &&
			monster_can_see_player(mon) && !monster_is_decoyed(mon)) {
		char m_name[80];

		mflag_off(mon->mflag, MFLAG_RETURNING);
		monster_desc(m_name, sizeof(m_name), mon, MDESC_STANDARD);
		msg("%s remembers you, and has come for revenge!", m_name);
		disturb(player);
	}
}

/**
 * Have a monster bear a grudge so great that it will never run from the player
 */
void monster_bear_lasting_grudge(struct monster *mon)
{
	monster_true_race(mon)->grudge = GRUDGE_MAX;
	mflag_off(mon->mflag, MFLAG_RETREATING);
}

/**
 * Set up a newly created monster which has met the player before
 */
void monster_recall_grudge(struct monster *mon)
{
	if (!monster_bears_grudge(mon)) return;
	mon->m_timed[MON_TMD_SLEEP] = 0;
	mflag_on(mon->mflag, MFLAG_RETURNING);
}

/**
 * Pick a unique with a grudge who could turn up on a level
 */
static struct monster_race *grudge_pick_stalker(const struct chunk *c)
{
	struct monster_race *pick = NULL;
	int i, count = 0;

	for (i = 1; i < z_info->r_max; i++) {
		struct monster_race *race = &r_info[i];

		if (!race->name || !race->grudge) continue;
		if (race->cur_num >= race->max_num) continue;
		if (race->level > c->depth + STALK_OUT_OF_DEPTH) continue;
		if (race->level * STALK_COWARDICE < c->depth) continue;
		if (one_in_(++count)) pick = race;
	}

	return pick;
}

/**
 * Perhaps have a unique with a grudge follow the player to a new level
 */
void grudge_stalk_level(struct chunk *c, const struct player *p)
{
	struct monster_group_info info = { 0, 0 };
	struct monster_race *race;
	int tries;

	/* The town is a refuge */
	if (!c->depth) return;

	race = grudge_pick_stalker(c);
	if (!race || !one_in_(STALK_CHANCE)) return;

	for (tries = 0; tries < STALK_TRIES; tries++) {
		struct loc grid;

		if (!find_empty(c, &grid)) return;
		if (square_isvault(c, grid) || square_ismon_restrict(c, grid)) continue;
		if (distance(grid, p->grid) <= z_info->max_sight) continue;
		if (place_new_monster(c, grid, race, true, true, info, ORIGIN_DROP)) {
			return;
		}
	}
}
