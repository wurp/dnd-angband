/**
 * \file objective.c
 * \brief Optional objectives:  what there is to do on a level, and how it goes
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
 * Objectives are put into levels by gen-objective.c.  This follows what becomes
 * of them, and rewards the player for success.  An objective lasts only as long
 * as the player stays on the level.
 */

#include "angband.h"
#include "cave.h"
#include "gen-objective.h"
#include "generate.h"
#include "init.h"
#include "mon-desc.h"
#include "mon-group.h"
#include "mon-make.h"
#include "mon-predicate.h"
#include "mon-pursue.h"
#include "mon-scene.h"
#include "mon-util.h"
#include "monster.h"
#include "obj-make.h"
#include "objective.h"
#include "player-calcs.h"
#include "player-util.h"

/** Player turns at normal speed between the alarm and help arriving */
#define HELP_DELAY			50

/** How many come to help */
#define HELP_MIN			4
#define HELP_MAX			6

/** How near to the player help can arrive, and how far it spreads */
#define HELP_MIN_DISTANCE	10
#define HELP_SPREAD			4

/** How far from a strongroom its guards may have been */
#define GUARD_DISTANCE		5

/** How near a captive must be to leave by the player's staircase */
#define CAPTIVE_EXIT_DISTANCE	2

/** Experience for success is this times the square of the depth, over level */
#define SUCCESS_EXP			20

/** How far out of depth a reward is */
#define REWARD_BOOST		5

/**
 * ------------------------------------------------------------------------
 * Who it is about
 * ------------------------------------------------------------------------ */
/**
 * Get what the player has to do on a level
 */
static enum objective_kind objective_kind(const struct chunk *c)
{
	return c && c->objective.type ? c->objective.type->kind : OBJECTIVE_NONE;
}

/**
 * Check if a monster is the one an objective is about
 */
bool monster_is_objective(const struct monster *mon)
{
	return mflag_has(mon->mflag, MFLAG_OBJECTIVE);
}

/**
 * Check if a monster is a captive for the player to rescue, free yet or not
 */
bool monster_is_captive(const struct monster *mon)
{
	return monster_is_objective(mon) && monster_is_charmed(mon);
}

/**
 * Check if a monster is a captive who hasn't been freed
 */
bool monster_is_bound(const struct monster *mon)
{
	return mflag_has(mon->mflag, MFLAG_BOUND);
}

/**
 * Get the name of a monster which has one of its own although it isn't unique,
 * or NULL if it doesn't
 */
const char *monster_given_name(const struct monster *mon)
{
	if (!monster_is_objective(mon)) return NULL;
	return objective_kind(cave) == OBJECTIVE_HUNT ?
		cave->objective.name : NULL;
}

/**
 * Find the monster a level's objective is about, or NULL if there is none
 */
static struct monster *objective_monster(struct chunk *c)
{
	int i;

	for (i = 1; i < cave_monster_max(c); i++) {
		struct monster *mon = cave_monster(c, i);

		if (mon->race && monster_is_objective(mon)) return mon;
	}
	return NULL;
}

/**
 * ------------------------------------------------------------------------
 * Telling the player
 * ------------------------------------------------------------------------ */
/**
 * Show a message from objective.txt, with {name} replaced
 */
static void objective_msg(const struct objective *obj, const char *text)
{
	static const char tag[] = "{name}";
	const char *at = strstr(text, tag);
	char buf[1024];

	if (at) {
		strnfmt(buf, sizeof(buf), "%.*s%s%s", (int) (at - text), text,
			obj->name, at + strlen(tag));
	} else {
		my_strcpy(buf, text, sizeof(buf));
	}
	my_strcap(buf);
	msg("%s", buf);
}

/**
 * Tell the player about the objective on a level, if there is one
 */
void objective_announce(const struct chunk *c)
{
	if (!c->objective.type) return;
	objective_msg(&c->objective, c->objective.type->arrival);
}

/**
 * Get text for the status line, or NULL if there is no objective
 */
const char *objective_status(const struct chunk *c)
{
	const struct objective *obj = &c->objective;

	if (!obj->type) return NULL;
	return obj->help > 0 ?
		format("%s %d", obj->type->status, obj->help) : obj->type->status;
}

/**
 * ------------------------------------------------------------------------
 * Success and failure
 * ------------------------------------------------------------------------ */
/**
 * Remove any objective from a level, along with a captive
 */
void objective_clear(struct chunk *c)
{
	struct monster *mon = objective_monster(c);

	memset(&c->objective, 0, sizeof(c->objective));
	player->upkeep->redraw |= PR_STATUS;
	if (!mon) return;
	if (monster_is_captive(mon)) {
		delete_monster_idx(c, mon->midx);
	} else {
		mflag_off(mon->mflag, MFLAG_OBJECTIVE);
	}
}

/**
 * End the current objective because the player has achieved it
 */
static void objective_succeed(struct player *p)
{
	int32_t depth = cave->depth;

	objective_msg(&cave->objective, cave->objective.type->success);
	disturb(p);
	objective_clear(cave);
	player_exp_gain(p, MAX(1, SUCCESS_EXP * depth * depth / p->lev));
}

/**
 * End the current objective because it has become impossible
 */
static void objective_fail(struct player *p)
{
	objective_msg(&cave->objective, cave->objective.type->failure);
	disturb(p);
	objective_clear(cave);
}

/**
 * React to a monster dying, before it is removed.  It doesn't matter who killed
 * it.
 */
void objective_note_death(struct monster *mon)
{
	struct loc grid = mon->grid;

	if (!monster_is_objective(mon)) return;
	if (objective_kind(cave) != OBJECTIVE_HUNT) return;

	objective_succeed(player);
	acquirement(grid, cave->depth + REWARD_BOOST, 1, false);
}

/**
 * React to the monster an objective was about having been removed from a level,
 * for whatever reason
 */
void objective_note_loss(struct chunk *c)
{
	if (c != cave || !c->objective.type) return;
	objective_fail(player);
}

/**
 * Give up on the objective, as the player is leaving the level
 */
void objective_leave_level(struct player *p)
{
	struct monster *mon = objective_monster(cave);

	if (mon && monster_is_captive(mon) && !monster_is_bound(mon)) {
		msg("You leave %s behind.", cave->objective.name);
	}
	objective_clear(cave);
}

/**
 * ------------------------------------------------------------------------
 * Rescues
 * ------------------------------------------------------------------------ */
/**
 * Untie a captive, who then follows the player
 */
void objective_free_captive(struct monster *mon)
{
	char m_name[80];

	monster_desc(m_name, sizeof(m_name), mon, MDESC_TARG);
	msg("You cut %s loose.  Now to find a staircase.", m_name);
	mflag_off(mon->mflag, MFLAG_BOUND);
	disturb(player);
}

/**
 * See if a captive can get away by a staircase
 */
static void check_rescue(struct player *p)
{
	const struct monster *mon;

	if (!square_isstairs(cave, p->grid)) return;
	mon = objective_monster(cave);
	if (!mon || monster_is_bound(mon)) return;
	if (distance(mon->grid, p->grid) > CAPTIVE_EXIT_DISTANCE) return;
	if (!los(cave, mon->grid, p->grid)) return;

	objective_succeed(p);
	acquirement(p->grid, cave->depth + REWARD_BOOST, 1, true);
}

/**
 * ------------------------------------------------------------------------
 * Raids
 * ------------------------------------------------------------------------ */
/**
 * Check if a scene is the guard on the current strongroom
 */
static bool scene_guards_strongroom(struct loc home)
{
	return distance(home, cave->objective.grid) <= GUARD_DISTANCE;
}

/**
 * Have the guards of a strongroom see what is going on there
 */
static void rouse_guards(void)
{
	int i;

	for (i = 1; i < cave_monster_max(cave); i++) {
		struct monster *mon = cave_monster(cave, i);

		if (!mon->race || mon->part.role == SCENE_NONE) continue;
		if (!scene_guards_strongroom(mon->part.home)) continue;
		monster_leave_scene(mon);
		monster_send_hunting(mon, cave->objective.grid);
	}
}

/**
 * Rouse the guards, and start the countdown to help arriving
 */
static void sound_alarm(void)
{
	if (cave->objective.help) return;
	cave->objective.help = HELP_DELAY;
	rouse_guards();
	msg("A gong booms out!  Help for the guards must be on its way.");
	disturb(player);
	player->upkeep->redraw |= PR_STATUS;
}

/**
 * React to the monsters in a scene having been warned of the player
 *
 * \param home is the centre of the scene
 */
void objective_note_alarm(struct loc home)
{
	if (objective_kind(cave) != OBJECTIVE_RAID) return;
	if (!scene_guards_strongroom(home)) return;
	sound_alarm();
}

/**
 * See how much of a hoard is left.  The player need not take what is no use, so
 * long as they have been to look.
 */
static void check_raid(struct player *p)
{
	struct objective *obj = &cave->objective;
	uint16_t left = obj->hoard;
	int i;

	for (i = 0; i < 9; i++) {
		struct loc grid = loc_sum(obj->grid, ddgrid_ddd[i]);

		if (loc_eq(grid, p->grid) || !square_object(cave, grid)) {
			left &= ~(1 << i);
		}
	}
	if (left == obj->hoard) return;

	obj->hoard = left;
	sound_alarm();
	if (!left) objective_succeed(p);
}

/**
 * Choose the staircase for help to arrive by:  the nearest to the player which
 * isn't too near
 */
static bool find_help_entrance(const struct player *p, struct loc *entrance)
{
	struct loc grid;
	int best = 0;

	for (grid.y = 1; grid.y < cave->height - 1; grid.y++) {
		for (grid.x = 1; grid.x < cave->width - 1; grid.x++) {
			int d = distance(grid, p->grid);

			if (!square_isstairs(cave, grid)) continue;
			if (d < HELP_MIN_DISTANCE || (best && d >= best)) continue;
			best = d;
			*entrance = grid;
		}
	}
	return best > 0;
}

/**
 * Bring help for the guards of a strongroom, who go straight there
 */
static void send_help(struct player *p)
{
	const struct objective *obj = &cave->objective;
	struct monster_group_info info = { 0, MON_GROUP_LEADER };
	struct loc entrance, grids[HELP_MAX];
	int i, count;

	if (!obj->guard || !find_help_entrance(p, &entrance)) return;
	count = scatter_ext(cave, grids, rand_range(HELP_MIN, HELP_MAX), entrance,
		HELP_SPREAD, true, square_isempty);
	if (count <= 0) return;

	info.index = monster_group_index_new(cave);
	for (i = 0; i < count; i++) {
		if (!place_new_monster(cave, grids[i], obj->guard, false, false,
				info, ORIGIN_DROP)) {
			continue;
		}
		info.role = MON_GROUP_MEMBER;
		monster_send_hunting(square_monster(cave, grids[i]), obj->grid);
	}
	msg("You hear the tramp of many feet.  Help has come for the guards!");
	disturb(p);
}

/**
 * ------------------------------------------------------------------------
 * Keeping track
 * ------------------------------------------------------------------------ */
/**
 * See if the player has achieved anything.  Call when the player has moved, or
 * things may otherwise have changed.
 */
void objective_check(struct player *p)
{
	switch (objective_kind(cave)) {
		case OBJECTIVE_RESCUE: check_rescue(p); break;
		case OBJECTIVE_RAID: check_raid(p); break;
		default: break;
	}
}

/**
 * Keep up with the current objective.  Call once per player turn at normal
 * speed.
 */
void objective_process_turn(struct player *p)
{
	struct objective *obj = &cave->objective;

	objective_check(p);
	if (!obj->type || obj->help <= 0) return;

	p->upkeep->redraw |= PR_STATUS;
	if (--obj->help == 0) {
		obj->help = OBJECTIVE_HELP_CAME;
		send_help(p);
	}
}
