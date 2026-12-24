/**
 * \file mon-ally.c
 * \brief How monsters come to fight one another
 *
 * Charmed monsters follow the player.  They never start a fight: they only join
 * in against monsters which quarrel with the player, that is those which have
 * attacked the player or been attacked by the player.  Other monsters fight
 * back, and attack charmed monsters which stand in their way.
 *
 * Monsters may also mistake one of their own for the player.  Then those which
 * see it, unless they are smart, forget the player and go after it.
 *
 * Those are the player's doing.  Monsters may also have feuds of their own; see
 * mon-feud.c for those.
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
#include "magic-jar.h"
#include "mon-ally.h"
#include "mon-attack.h"
#include "mon-charm.h"
#include "mon-feud.h"
#include "mon-lore.h"
#include "mon-msg.h"
#include "mon-path.h"
#include "mon-predicate.h"
#include "mon-scene.h"
#include "mon-spell.h"
#include "mon-timed.h"
#include "mon-util.h"
#include "player-timed.h"
#include "project.h"

/** How far from the player charmed monsters will go to fight */
#define ALLY_LEASH			10

/** How close to the player charmed monsters try to stay */
#define ALLY_FOLLOW_DIST	2

/** One part in this many of the experience for a kill goes to the player */
#define ALLY_KILL_SHARE		2

/** One in this many attacks is described, when monsters have a feud */
#define FEUD_REPORT_CHANCE	8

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
	jar_drop_disguise(player);
}

/**
 * Check if a monster takes another for the player
 */
static bool monster_is_fooled_by(const struct monster *mon,
		const struct monster *other)
{
	return monster_is_mistaken(other) && !monster_is_charmed(mon) &&
		!rf_has(mon->race->flags, RF_SMART);
}

/**
 * Check if a monster will attack another which is in its way
 */
bool monster_is_enemy(const struct monster *mon, const struct monster *other)
{
	/* Captives aren't going anywhere */
	if (monster_is_bound(mon) || monster_is_bound(other)) return false;

	if (monster_is_charmed(mon)) {
		return !monster_is_charmed(other) && monster_quarrels(other);
	}
	return monster_is_charmed(other) || monster_is_fooled_by(mon, other) ||
		(monster_is_mistaken(mon) && other->target.midx == mon->midx) ||
		monster_is_rival(mon, other);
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
 * Check if a monster should go after another, thinking it's the player
 */
static bool fooled_wants_to_fight(const struct monster *mon,
		const struct monster *enemy)
{
	return monster_is_fooled_by(mon, enemy) && los(cave, mon->grid, enemy->grid);
}

/**
 * Check if a monster which isn't charmed should fight another
 */
static bool wild_wants_to_fight(const struct monster *mon,
		const struct monster *enemy)
{
	return victim_wants_to_fight(mon, enemy) ||
		fooled_wants_to_fight(mon, enemy) ||
		monster_notices_rival(mon, enemy);
}

/**
 * Find the nearest monster which a monster wants to fight, or NULL if none
 */
static struct monster *monster_choose_enemy(const struct monster *mon)
{
	bool (*wants_to_fight)(const struct monster *, const struct monster *) =
		monster_is_charmed(mon) ? ally_wants_to_fight : wild_wants_to_fight;
	struct monster *best = NULL;
	int i;

	if (mon->m_timed[MON_TMD_FEAR] || monster_is_retreating(mon)) return NULL;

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
 * Check if a monster has no interest in fighting the player for now
 */
bool monster_ignores_player(const struct monster *mon)
{
	const struct monster *enemy;

	if (monster_is_charmed(mon)) return true;
	enemy = monster_choose_enemy(mon);
	return enemy && (fooled_wants_to_fight(mon, enemy) ||
		(monster_notices_rival(mon, enemy) &&
		monster_puts_rival_first(mon, enemy)));
}

/**
 * Have the monsters which can see a monster take it for the player
 */
void monster_mistake_for_player(struct monster *mon, int turns)
{
	int i;

	mon_inc_timed(mon, MON_TMD_MISTAKEN, turns, MON_TMD_FLG_NOTIFY);

	/* Nobody goes on feasting with the player there */
	for (i = 1; i < cave_monster_max(cave); i++) {
		struct monster *other = cave_monster(cave, i);

		if (other->race && los(cave, other->grid, mon->grid)) {
			monster_leave_scene(other);
		}
	}
}

/**
 * ------------------------------------------------------------------------
 * Fighting
 * ------------------------------------------------------------------------ */
/**
 * Check if the player is to thank for one monster attacking another
 */
static bool player_caused_fight(const struct monster *mon,
		const struct monster *enemy)
{
	return monster_is_charmed(mon) || monster_is_mistaken(mon) ||
		monster_is_mistaken(enemy);
}

/**
 * Give the player a share of the experience if a monster's enemy has died
 */
static void player_claim_kill(const struct monster *enemy,
		const struct monster_race *race)
{
	/* Dead monsters are wiped */
	if (!enemy->race) player_gain_kill_exp(player, race, ALLY_KILL_SHARE);
}

/**
 * Decide whether to spare the player the details of a fight.  Those are for the
 * player's own fights; otherwise a few blows are enough to give an impression.
 */
static bool fight_is_background(const struct monster *mon,
		const struct monster *enemy)
{
	if (!monster_is_obvious(mon) && !monster_is_obvious(enemy)) return true;
	return !player_caused_fight(mon, enemy) && !one_in_(FEUD_REPORT_CHANCE);
}

/**
 * Have a monster attack another next to it
 */
void monster_strike_enemy(struct monster *mon, struct monster *enemy)
{
	const struct monster_race *race = monster_true_race(enemy);
	bool caused = player_caused_fight(mon, enemy);

	hush_monster_messages(fight_is_background(mon, enemy));
	monster_attack_monster(mon, enemy);
	hush_monster_messages(false);
	if (caused) player_claim_kill(enemy, race);
}

/**
 * Have a monster try to shoot or cast at its enemy.  It only uses
 * bolts, so as not to catch the player in a blast.
 */
static bool monster_shoot_enemy(struct monster *mon, struct monster *enemy)
{
	const struct monster_race *race = monster_true_race(enemy);
	bool caused = player_caused_fight(mon, enemy);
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

	hush_monster_messages(fight_is_background(mon, enemy));
	do_mon_spell(spell, mon, seen);
	hush_monster_messages(false);
	if (seen) {
		lore_learn_spell(get_lore(mon->race), player, mon->race, spell, true);
	}
	if (caused) player_claim_kill(enemy, race);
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
	struct monster *enemy;
	bool eager;

	monster_tire_of_chase(mon);
	enemy = monster_choose_enemy(mon);
	eager = monster_ignores_player(mon);
	if (enemy && eager && monster_is_rival(mon, enemy)) {
		monster_join_feud(mon, enemy);
	}

	/* This is also what spells are aimed at, so it must be valid */
	mon->target.midx = enemy && eager ? enemy->midx : 0;

	if (eager) {
		if (enemy && monster_shoot_enemy(mon, enemy)) return true;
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
 * Choose a step for a monster which ignores the player: towards its enemy, or
 * else, if it's charmed, following the player.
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
