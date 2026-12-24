/**
 * \file mon-feud.c
 * \brief How monsters from factions at feud treat one another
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
 *
 * Monsters which are at feud (see mon-faction.c) fight on sight, unless the
 * player is a more pressing concern.  This file says who they fight and when;
 * the fighting itself is shared with charmed monsters, in mon-ally.c.
 *
 * While a monster is after a rival, that is its target (mon->target.midx).
 */

#include "angband.h"
#include "cave.h"
#include "mon-desc.h"
#include "mon-faction.h"
#include "mon-feud.h"
#include "mon-predicate.h"
#include "mon-scene.h"
#include "mon-sense.h"
#include "player-util.h"

/** How far away monsters take an interest in rivals they can see */
#define FEUD_SIGHT			10

/** How far away monsters go on chasing rivals, seen or not */
#define FEUD_CHASE			20

/** Turns monsters spend chasing rivals they have lost sight of, on average */
#define FEUD_PATIENCE		20

/** Percentage of health below which uniques are left alone, since only the
 * player can finish them off */
#define FEUD_UNIQUE_HEALTH	30

/** How far the sound of a fight carries, along passages */
#define FEUD_EARSHOT		30

/**
 * ------------------------------------------------------------------------
 * Who fights whom
 * ------------------------------------------------------------------------ */
/**
 * Check if two monsters came together, by way of their own or a summoner's
 * group
 */
static bool monsters_share_group(const struct monster *mon1,
		const struct monster *mon2)
{
	int i, j;

	for (i = 0; i < GROUP_MAX; i++) {
		int index = mon1->group_info[i].index;

		if (!index) continue;
		for (j = 0; j < GROUP_MAX; j++) {
			if (mon2->group_info[j].index == index) return true;
		}
	}
	return false;
}

/**
 * Check if a monster is a unique which has had enough
 */
static bool monster_is_beaten(const struct monster *mon)
{
	return monster_is_unique(mon) &&
		mon->hp * 100 < mon->maxhp * FEUD_UNIQUE_HEALTH;
}

/**
 * Check if a monster has reason to attack another because of a feud.
 *
 * Monsters which came together keep the peace, as do the guards of a vault.
 * Sleepers are left alone, or else there would be little left for the player.
 */
bool monster_is_rival(const struct monster *mon, const struct monster *other)
{
	if (!factions_feud(race_faction(monster_true_race(mon)),
			race_faction(monster_true_race(other)))) {
		return false;
	}
	if (monster_is_charmed(mon) || monster_is_charmed(other)) return false;
	if (other->m_timed[MON_TMD_SLEEP]) return false;
	if (monster_is_camouflaged(other)) return false;
	if (monster_is_beaten(other)) return false;
	if (monsters_share_group(mon, other)) return false;
	return !square_isvault(cave, mon->grid) &&
		!square_isvault(cave, other->grid);
}

/**
 * Get the rival a monster is after, or NULL if there is none
 */
const struct monster *monster_current_rival(const struct monster *mon)
{
	int midx = mon->target.midx;
	const struct monster *other;

	if (midx <= 0 || midx >= cave_monster_max(cave)) return NULL;
	other = cave_monster(cave, midx);
	return other->race && monster_is_rival(mon, other) ? other : NULL;
}

/**
 * Check if a monster is aware of a rival, and near enough to care
 */
bool monster_notices_rival(const struct monster *mon,
		const struct monster *other)
{
	int dist = distance(mon->grid, other->grid);

	if (dist > FEUD_CHASE || !monster_is_rival(mon, other)) return false;
	if (mon->target.midx == other->midx) return true;
	if (rf_has(other->race->flags, RF_INVISIBLE) && dist > 1) return false;
	return dist <= FEUD_SIGHT && los(cave, mon->grid, other->grid);
}

/**
 * Check if a monster would sooner go after a rival than the player.  That goes
 * by who is nearer, but the player counts for more after picking a fight.
 */
bool monster_puts_rival_first(const struct monster *mon,
		const struct monster *rival)
{
	int dist = mon->cdis;

	if (!monster_can_see_player(mon)) return true;
	if (monster_quarrels(mon)) dist /= 2;
	return distance(mon->grid, rival->grid) < dist;
}

/**
 * Get the nearest rival which a frightened monster should run from, or NULL if
 * it isn't frightened or the player is more of a worry
 */
const struct monster *monster_flees_rival(const struct monster *mon)
{
	const struct monster *nearest = NULL;
	int i;

	if (!mon->m_timed[MON_TMD_FEAR]) return NULL;
	if (!race_faction(monster_true_race(mon))) return NULL;

	for (i = 1; i < cave_monster_max(cave); i++) {
		const struct monster *other = cave_monster(cave, i);

		if (!other->race || other == mon) continue;
		if (nearest && distance(mon->grid, other->grid) >=
				distance(mon->grid, nearest->grid)) {
			continue;
		}
		if (monster_notices_rival(mon, other) ||
				(other->target.midx == mon->midx &&
				monster_notices_rival(other, mon))) {
			nearest = other;
		}
	}
	return nearest && monster_puts_rival_first(mon, nearest) ? nearest : NULL;
}

/**
 * Check if a monster is after a rival, or running from one
 */
bool monster_is_feuding(const struct monster *mon)
{
	return monster_current_rival(mon) || monster_flees_rival(mon);
}

/**
 * ------------------------------------------------------------------------
 * Taking part
 * ------------------------------------------------------------------------ */
/**
 * Have a monster which has lost sight of its rival give up sooner or later
 */
void monster_tire_of_chase(struct monster *mon)
{
	const struct monster *rival = monster_current_rival(mon);

	if (rival && !los(cave, mon->grid, rival->grid) &&
			one_in_(FEUD_PATIENCE)) {
		mon->target.midx = 0;
	}
}

/**
 * Check if a monster, or any which came with it, has been in a fight with
 * rivals already
 */
static bool monster_group_has_feuded(const struct monster *mon)
{
	int i;

	for (i = 1; i < cave_monster_max(cave); i++) {
		const struct monster *other = cave_monster(cave, i);

		if (other->race && mflag_has(other->mflag, MFLAG_FEUDED) &&
				(other == mon || monsters_share_group(mon, other))) {
			return true;
		}
	}
	return false;
}

/**
 * Tell the player that a fight has begun, if they see or hear it
 */
static void announce_fight(const struct monster *mon,
		const struct monster *rival)
{
	int noise = cave->noise.grids[mon->grid.y][mon->grid.x];

	if (monster_is_obvious(mon) && monster_is_in_view(mon) &&
			monster_is_obvious(rival)) {
		char m_name[80], r_name[80];

		monster_desc(m_name, sizeof(m_name), mon, MDESC_STANDARD);
		monster_desc(r_name, sizeof(r_name), rival, MDESC_TARG);
		msg("%s goes for %s!", m_name, r_name);
	} else if (noise > 0 && noise <= FEUD_EARSHOT) {
		msg("You hear the sounds of a fight.");
	} else {
		return;
	}
	disturb(player);
}

/**
 * Set a monster on a rival
 */
void monster_join_feud(struct monster *mon, const struct monster *rival)
{
	if (mon->target.midx == rival->midx) return;

	/* The feast can wait */
	monster_leave_scene(mon);

	if (!monster_group_has_feuded(mon) && !monster_group_has_feuded(rival)) {
		announce_fight(mon, rival);
	}
	mflag_on(mon->mflag, MFLAG_FEUDED);
	mon->target.midx = rival->midx;
}
