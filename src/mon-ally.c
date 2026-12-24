/**
 * \file mon-ally.c
 * \brief How charmed monsters behave, and how others treat them
 *
 * Charmed monsters follow the player.  They never start a fight: they only join
 * in against monsters which quarrel with the player, that is those which have
 * attacked the player or been attacked by the player.  Other monsters fight
 * back, and attack charmed monsters which stand in their way.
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
#include "mon-ally.h"
#include "mon-attack.h"
#include "mon-charm.h"
#include "mon-lore.h"
#include "mon-path.h"
#include "mon-predicate.h"
#include "mon-spell.h"
#include "mon-util.h"
#include "player-timed.h"
#include "project.h"

/** How far from the player charmed monsters will go to fight */
#define ALLY_LEASH			10

/** How close to the player charmed monsters try to stay */
#define ALLY_FOLLOW_DIST	2

/** One part in this many of the experience for a kill goes to the player */
#define ALLY_KILL_SHARE		2

/**
 * ------------------------------------------------------------------------
 * Quarrels
 * ------------------------------------------------------------------------ */
/**
 * Note that the player has attacked a monster, or been attacked by it
 */
void monster_start_quarrel(struct monster *mon)
{
	monster_break_charm(mon);
	mflag_on(mon->mflag, MFLAG_QUARREL);
}

/**
 * Check if a monster will attack another which is in its way
 */
bool monster_is_enemy(const struct monster *mon, const struct monster *other)
{
	if (monster_is_charmed(mon)) {
		return !monster_is_charmed(other) && monster_quarrels(other);
	}
	return monster_is_charmed(other);
}

/**
 * ------------------------------------------------------------------------
 * Choosing who to fight
 * ------------------------------------------------------------------------ */
/**
 * Check if a charmed monster should go and fight someone
 */
static bool ally_wants_to_fight(const struct monster *mon,
		const struct monster *enemy)
{
	if (!monster_is_enemy(mon, enemy)) return false;

	/* Let sleeping dogs lie */
	if (enemy->m_timed[MON_TMD_SLEEP]) return false;

	/* Stay near the player */
	if (distance(player->grid, enemy->grid) > ALLY_LEASH) return false;

	return los(cave, mon->grid, enemy->grid) ||
		los(cave, player->grid, enemy->grid);
}

/**
 * Check if a monster should turn on a charmed monster which is attacking it
 */
static bool victim_wants_to_fight(const struct monster *mon,
		const struct monster *enemy)
{
	return monster_is_enemy(mon, enemy) &&
		enemy->target.midx == mon->midx &&
		distance(mon->grid, enemy->grid) <= 1;
}

/**
 * Find the nearest monster which a monster wants to fight, or NULL if none
 */
static struct monster *monster_choose_enemy(const struct monster *mon)
{
	bool (*wants_to_fight)(const struct monster *, const struct monster *) =
		monster_is_charmed(mon) ? ally_wants_to_fight : victim_wants_to_fight;
	struct monster *best = NULL;
	int i;

	if (mon->m_timed[MON_TMD_FEAR]) return NULL;

	for (i = 1; i < cave_monster_max(cave); i++) {
		struct monster *enemy = cave_monster(cave, i);

		if (!enemy->race || enemy == mon) continue;
		if (!wants_to_fight(mon, enemy)) continue;
		if (!best || distance(mon->grid, enemy->grid) <
				distance(mon->grid, best->grid)) {
			best = enemy;
		}
	}

	return best;
}

/**
 * ------------------------------------------------------------------------
 * Fighting
 * ------------------------------------------------------------------------ */
/**
 * Give the player a share of the experience if an ally's enemy has died
 */
static void ally_claim_kill(const struct monster *enemy,
		const struct monster_race *race)
{
	/* Dead monsters are wiped */
	if (!enemy->race) player_gain_kill_exp(player, race, ALLY_KILL_SHARE);
}

/**
 * Have a monster attack another next to it
 */
void monster_strike_enemy(struct monster *mon, struct monster *enemy)
{
	const struct monster_race *race = monster_true_race(enemy);

	monster_attack_monster(mon, enemy);
	if (monster_is_charmed(mon)) ally_claim_kill(enemy, race);
}

/**
 * Have a charmed monster try to shoot or cast at its enemy.  It only uses
 * bolts, so as not to catch the player in a blast.
 */
static bool ally_shoot(struct monster *mon, struct monster *enemy)
{
	const struct monster_race *race = monster_true_race(enemy);
	int dist = distance(mon->grid, enemy->grid);
	bool seen = !player->timed[TMD_BLIND] && monster_is_visible(mon);
	bool innate = false;
	bitflag spells[RSF_SIZE];
	int spell;

	if (randint0(100) >= mon->race->freq_spell) {
		if (randint0(100) >= mon->race->freq_innate) return false;
		innate = true;
	}
	if (!projectable(cave, mon->grid, enemy->grid, PROJECT_STOP)) return false;

	create_mon_spell_mask(spells, RST_BOLT, RST_NONE);
	rsf_inter(spells, mon->race->spell_flags);
	if (dist > 2) rsf_off(spells, RSF_WHIP);
	if (dist > 3) rsf_off(spells, RSF_SPIT);
	if (rsf_is_empty(spells)) return false;

	spell = choose_attack_spell(spells, innate, !innate);
	if (!spell) return false;

	do_mon_spell(spell, mon, seen);
	if (seen) {
		lore_learn_spell(get_lore(mon->race), player, mon->race, spell, true);
	}
	ally_claim_kill(enemy, race);
	return true;
}

/**
 * Have a monster fight another monster, if it has reason to and is in a
 * position to do so.
 *
 * \return true if this used the monster's turn
 */
bool monster_fight_enemy(struct monster *mon)
{
	struct monster *enemy = monster_choose_enemy(mon);

	if (monster_is_charmed(mon)) {
		/* This is also what spells are aimed at, so it must be valid */
		mon->target.midx = enemy ? enemy->midx : 0;
		if (enemy && ally_shoot(mon, enemy)) return true;
	} else if (enemy && mon->cdis <= 1 && one_in_(2)) {
		/* The player is within reach, and just as annoying */
		return false;
	}

	if (!enemy || distance(mon->grid, enemy->grid) > 1) return false;
	if (rf_has(mon->race->flags, RF_NEVER_BLOW)) return false;

	monster_strike_enemy(mon, enemy);
	return true;
}

/**
 * ------------------------------------------------------------------------
 * Moving
 * ------------------------------------------------------------------------ */
/**
 * Choose a step for a charmed monster: towards its enemy, or else towards the
 * player.
 *
 * \param mon is the monster, which has already had the chance to attack
 * \param step is set to the offset of the adjacent grid to move to on success
 * \return true if the monster has somewhere to go
 */
bool monster_ally_step(struct monster *mon, struct loc *step)
{
	const struct monster *enemy = monster_choose_enemy(mon);

	if (rf_has(mon->race->flags, RF_NEVER_MOVE)) return false;
	if (enemy) {
		return distance(mon->grid, enemy->grid) > 1 &&
			monster_path_step(mon, enemy->grid, step);
	}
	if (distance(mon->grid, player->grid) <= ALLY_FOLLOW_DIST &&
			los(cave, mon->grid, player->grid)) {
		return false;
	}
	return monster_path_step(mon, player->grid, step);
}
