/**
 * \file magic-jar.c
 * \brief Leaving your body in a jar to borrow another
 *
 * While possessing a monster (the host) the player moves, fights and is hurt as
 * the host.  The player's own body is safe out of the way, and the player
 * returns to where it was on letting go of the host or when the host dies.
 * Until the player attacks something, other monsters see only the host.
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
#include "init.h"
#include "magic-jar.h"
#include "mon-attack.h"
#include "mon-ally.h"
#include "mon-charm.h"
#include "mon-desc.h"
#include "mon-group.h"
#include "mon-make.h"
#include "mon-predicate.h"
#include "mon-util.h"
#include "obj-pile.h"
#include "obj-util.h"
#include "player-attack.h"
#include "player-calcs.h"
#include "player-util.h"
#include "target.h"

/** How far from the ideal grid someone may end up on changing bodies */
#define RETURN_DISTANCE		10

/**
 * ------------------------------------------------------------------------
 * The state of the possession
 * ------------------------------------------------------------------------ */
/**
 * Check if a monster can be possessed at all
 */
bool monster_is_possessable(const struct monster *mon)
{
	return monster_is_charmable(mon) && !mon->original_race &&
		!monster_passes_walls(mon) &&
		!rf_has(mon->race->flags, RF_NEVER_MOVE) &&
		square_ispassable(cave, mon->grid);
}

/**
 * Check if the player is in a monster's body
 */
bool player_is_possessing(const struct player *p)
{
	return p && p->jar.host != NULL;
}

/**
 * Check if monsters take the player for one of their own
 */
bool player_is_disguised(const struct player *p)
{
	return player_is_possessing(p) && p->jar.disguised;
}

/**
 * Note that the player has done something no monster would
 */
void jar_drop_disguise(struct player *p)
{
	if (!player_is_disguised(p)) return;
	p->jar.disguised = false;
	msg("Everyone can see that you are not what you seem!");
}

/**
 * Have the host suffer damage instead of the player.  The host may die of it,
 * but as we may be in the middle of anything, that is left to jar_settle().
 *
 * \return the damage left for the player
 */
int jar_absorb_damage(struct player *p, int dam)
{
	if (!player_is_possessing(p)) return dam;
	p->jar.hp = MAX(0, p->jar.hp - dam);
	p->upkeep->redraw |= PR_STATUS;
	return 0;
}

/**
 * Give the player the host's armour and speed
 */
void jar_calc_state(const struct player *p, struct player_state *state)
{
	if (!player_is_possessing(p)) return;
	state->ac = p->jar.host->ac;
	state->to_a = 0;
	state->speed = p->jar.host->speed;
}

/**
 * ------------------------------------------------------------------------
 * Changing bodies
 * ------------------------------------------------------------------------ */
/**
 * Find the nearest place to a grid where someone can stand
 */
static bool find_standing_room(struct loc near, struct loc *grid)
{
	int dist;

	if (square_isempty(cave, near)) {
		*grid = near;
		return true;
	}
	for (dist = 1; dist <= RETURN_DISTANCE; dist++) {
		if (scatter_ext(cave, grid, 1, near, dist, false, square_isempty)) {
			return true;
		}
	}
	return false;
}

/**
 * Change the player's shape, with everything that depends on it
 */
static void change_shape(struct player *p, const char *name)
{
	p->shape = lookup_player_shape(name);
	p->upkeep->update |= PU_BONUS;
	p->upkeep->redraw |= (PR_TITLE | PR_MISC | PR_STATUS);
}

/**
 * Have a monster drop everything it carries
 */
static void monster_drop_belongings(struct monster *mon)
{
	struct object *obj;

	while ((obj = mon->held_obj) != NULL) {
		pile_excise(&mon->held_obj, obj);
		obj->held_m_idx = 0;
		drop_near(cave, &obj, 0, mon->grid, true, false);
	}
}

/**
 * Leave the player's body where it is, and take over a monster's
 */
void jar_possess(struct player *p, struct monster *mon)
{
	struct loc grid = mon->grid;
	char m_name[80];

	monster_desc(m_name, sizeof(m_name), mon, MDESC_TARG);
	msg("Your soul leaves your body, and enters %s.", m_name);

	p->jar.host = mon->race;
	p->jar.hp = MAX(1, mon->hp);
	p->jar.maxhp = mon->maxhp;
	p->jar.grid = p->grid;
	p->jar.disguised = true;

	monster_drop_belongings(mon);
	delete_monster(cave, grid);
	monster_swap(p->grid, grid);
	target_set_monster(NULL);
	change_shape(p, "borrowed body");
	player_handle_post_move(p, true, false);
	handle_stuff(p);
}

/**
 * Put the host back into the world, with a mind of its own
 */
static void release_host(const struct player_jar *jar, struct loc near)
{
	struct monster_group_info info = { 0, 0 };
	struct monster *mon;
	struct loc grid;

	if (!find_standing_room(near, &grid)) return;
	if (!place_new_monster(cave, grid, jar->host, false, false, info,
			ORIGIN_NONE)) {
		return;
	}
	mon = square_monster(cave, grid);
	if (!mon) return;
	mon->maxhp = jar->maxhp;
	mon->hp = jar->hp;
	monster_start_quarrel(mon);
}

/**
 * Return the player to their own body
 */
void jar_return(struct player *p)
{
	struct player_jar jar = p->jar;
	struct loc from = p->grid, to;

	if (!player_is_possessing(p)) return;
	jar_abandon_host(p);

	if (loc_eq(from, jar.grid) || !find_standing_room(jar.grid, &to)) {
		to = from;
	}
	if (!loc_eq(from, to)) monster_swap(from, to);
	if (jar.hp > 0) release_host(&jar, from);
	target_set_monster(NULL);
	player_handle_post_move(p, true, false);
	handle_stuff(p);
}

/**
 * Return the player to their own body if the host has died
 */
void jar_settle(struct player *p)
{
	if (!player_is_possessing(p) || p->jar.hp > 0) return;
	msg("Your borrowed body dies, and you wake in your own.");
	disturb(p);
	jar_return(p);
}

/**
 * Make the player themself again right where they are, for when there's no body
 * to go back to
 */
void jar_abandon_host(struct player *p)
{
	if (!player_is_possessing(p)) return;
	memset(&p->jar, 0, sizeof(p->jar));
	change_shape(p, "normal");
}

/**
 * ------------------------------------------------------------------------
 * Fighting
 * ------------------------------------------------------------------------ */
/**
 * Attack a monster with each of the host's blows
 */
void jar_attack(struct player *p, struct monster *mon)
{
	const struct monster_race *host = p->jar.host;
	bool fear = false;
	char m_name[80];
	int i;

	monster_desc(m_name, sizeof(m_name), mon, MDESC_TARG);
	monster_wake(mon, false, 100);
	p->upkeep->energy_use = z_info->move_energy;

	if (rf_has(host->flags, RF_NEVER_BLOW) || !host->blow[0].method) {
		msg("This body does not know how to fight.");
		return;
	}

	for (i = 0; i < z_info->mon_blows_max && host->blow[i].method; i++) {
		int dam = randcalc(host->blow[i].dice, host->level, RANDOMISE);

		if (!test_hit(chance_of_monster_hit_base(host, host->blow[i].effect),
				mon->race->ac)) {
			msgt(MSG_MISS, "You miss %s.", m_name);
			continue;
		}
		msgt(MSG_HIT, "You hit %s.", m_name);
		if (mon_take_hit(mon, p, dam, &fear, NULL)) return;
	}
	if (fear && monster_is_visible(mon)) {
		add_monster_message(mon, MON_MSG_FLEE_IN_TERROR, true);
	}
}
