/**
 * \file mon-scene.c
 * \brief What monsters do when they are busy with their own lives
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
 * A monster in a scene (see gen-scene.c) has a role to play, and does that
 * rather than look for the player.  Once it notices the player, or is attacked,
 * it spends a turn raising the alarm.  That ends the scene, and everyone in it
 * goes back to acting as monsters usually do.  A monster which is killed before
 * it can raise the alarm doesn't.
 */

#include "angband.h"
#include "cave.h"
#include "gen-scene.h"
#include "mon-desc.h"
#include "mon-predicate.h"
#include "mon-scene.h"
#include "mon-sense.h"
#include "mon-util.h"
#include "player-calcs.h"
#include "player-util.h"

/** How far guests and sentries stray from the centre of a scene */
#define GUEST_RANGE		3
#define SENTRY_RANGE		6

/** Guests take a step one turn in this many, and sentries more often */
#define GUEST_STEP_CHANCE	4
#define SENTRY_STEP_CHANCE	2

/** Guests do something worth a message one turn in this many */
#define ANTIC_CHANCE		50

/** How much more alert sentries are than guests */
#define SENTRY_ALERTNESS	10

/** How far the sound of a scene carries, along passages */
#define SCENE_EARSHOT		30

/** Percentage chance of the alarm waking someone who is asleep */
#define ALARM_WAKE_CHANCE	60

/** Chance (one in this many) of noticing a companion being attacked */
#define WITNESS_CHANCE		3

/** How deeply monsters in a scene sleep, at least */
#define SCENE_MIN_SLEEP		50

/**
 * ------------------------------------------------------------------------
 * Taking part
 * ------------------------------------------------------------------------ */
/**
 * Put a monster soundly to sleep
 */
static void fall_asleep(struct monster *mon)
{
	int sleep = SCENE_MIN_SLEEP + mon->race->sleep;

	mon->m_timed[MON_TMD_SLEEP] = sleep + randint1(sleep * 3);
}

/**
 * Give a monster a role in a scene
 */
void monster_join_scene(struct monster *mon, const struct scene *scene,
		struct loc home, enum scene_role role)
{
	memset(&mon->part, 0, sizeof(mon->part));
	mon->part.scene = scene;
	mon->part.home = home;
	mon->part.role = role;
	if (role == SCENE_SLEEPER) fall_asleep(mon);
}

/**
 * Make a monster go back to acting as it usually would
 */
void monster_leave_scene(struct monster *mon)
{
	memset(&mon->part, 0, sizeof(mon->part));
}

/**
 * Check if a monster is awake, and busy with something other than the player
 */
bool monster_is_occupied(const struct monster *mon)
{
	return mon->part.role != SCENE_NONE && !mon->m_timed[MON_TMD_SLEEP];
}

/**
 * Describe what a monster is busy doing, or return NULL if it isn't busy
 */
const char *monster_scene_pose(const struct monster *mon)
{
	if (!monster_is_occupied(mon) || mon->part.alarmed) return NULL;
	return mon->part.role == SCENE_SENTRY ?
		"on watch" : mon->part.scene->pose;
}

/**
 * Check if two monsters are in the same scene
 */
static bool monsters_share_scene(const struct monster *mon1,
		const struct monster *mon2)
{
	return mon1->part.role != SCENE_NONE && mon2->part.role != SCENE_NONE
		&& mon1->part.scene == mon2->part.scene
		&& loc_eq(mon1->part.home, mon2->part.home);
}

/**
 * Get the next of the other monsters in a monster's scene
 *
 * \param mon is the monster
 * \param idx is where to look from; it should start at zero, and is updated
 * \return the next monster, or NULL if there are no more
 */
static struct monster *next_companion(const struct monster *mon, int *idx)
{
	while (++(*idx) < cave_monster_max(cave)) {
		struct monster *other = cave_monster(cave, *idx);

		if (other->race && other != mon &&
				monsters_share_scene(mon, other)) {
			return other;
		}
	}
	return NULL;
}

/**
 * ------------------------------------------------------------------------
 * Noticing the player
 * ------------------------------------------------------------------------ */
/**
 * Check if the player can see what a monster is doing
 */
static bool player_can_watch(const struct monster *mon)
{
	return monster_is_visible(mon) && monster_is_in_view(mon);
}

/**
 * Check if the player is within earshot of a monster
 */
static bool player_can_overhear(const struct monster *mon)
{
	int noise = cave->noise.grids[mon->grid.y][mon->grid.x];

	return noise > 0 && noise <= SCENE_EARSHOT;
}

/**
 * Check if a monster which is awake notices the player this turn.
 *
 * The chance falls with distance and with the player's stealth.  The din that
 * the monsters are making means that the player has to be seen, not heard.
 */
static bool scene_member_notices(const struct monster *mon)
{
	int chance = mon->part.scene->alertness;

	if (player_of_has(player, OF_AGGRAVATE)) return true;
	if (!monster_can_see_player(mon)) return false;

	if (mon->part.role == SCENE_SENTRY) chance *= SENTRY_ALERTNESS;
	chance *= MAX(1, 10 - player->state.skills[SKILL_STEALTH] / 2);
	return randint0(1000 * MAX(1, mon->cdis)) < chance;
}

/**
 * React to a monster in a scene being attacked, or otherwise having its
 * attention drawn to the player.  It will raise the alarm when it gets a turn,
 * and companions who see what happened may do so too.
 */
void monster_disturb_scene(struct monster *mon)
{
	struct monster *other;
	int idx = 0;

	if (mon->part.role == SCENE_NONE) return;
	mon->part.alarmed = true;
	while ((other = next_companion(mon, &idx)) != NULL) {
		if (!other->m_timed[MON_TMD_SLEEP] && one_in_(WITNESS_CHANCE)
				&& los(cave, other->grid, mon->grid)) {
			other->part.alarmed = true;
		}
	}
}

/**
 * Have a monster warn its companions, which ends the scene
 */
static void raise_alarm(struct monster *mon)
{
	const struct scene *scene = mon->part.scene;
	struct loc home = mon->part.home;
	struct monster *other;
	int idx = 0, warned = 0;


	while ((other = next_companion(mon, &idx)) != NULL) {
		warned++;
		monster_leave_scene(other);
		if (other->m_timed[MON_TMD_SLEEP] &&
				randint0(100) < ALARM_WAKE_CHANCE) {
			monster_wake(other, true, 100);
		}
	}
	monster_leave_scene(mon);

	if (player_can_watch(mon)) {
		char m_name[80];

		monster_desc(m_name, sizeof(m_name), mon, MDESC_STANDARD);
		msg("%s %s", m_name, warned ? scene->alarm : "notices you!");
		disturb(player);
	} else if (warned && player_can_overhear(mon)) {
		msg("You hear a cry of alarm!");
		disturb(player);
	}
	objective_note_alarm(home);
}

/**
 * ------------------------------------------------------------------------
 * Playing a part
 * ------------------------------------------------------------------------ */
/**
 * Tell the player about a scene on first hearing or seeing it
 */
static void announce_scene(struct monster *mon)
{
	struct monster *other;
	int idx = 0;

	if (mon->part.seen) return;
	if (player_can_watch(mon)) {
		msg("%s", mon->part.scene->text);
		mon->part.seen = true;
	} else if (!mon->part.heard && player_can_overhear(mon)) {
		msg("%s", mon->part.scene->sound);
	} else {
		return;
	}
	mon->part.heard = true;
	disturb(player);

	while ((other = next_companion(mon, &idx)) != NULL) {
		other->part.heard = mon->part.heard;
		other->part.seen = mon->part.seen;
	}
}

/**
 * Take a step at random, without straying too far from the scene
 */
static void mill_about(struct monster *mon, int range)
{
	struct loc grid = loc_sum(mon->grid, ddgrid_ddd[randint0(8)]);

	if (!square_isempty(cave, grid)) return;
	if (square_iswarded(cave, grid) || square_isdecoyed(cave, grid)) return;
	if (monster_hates_grid(mon, grid)) return;
	if (distance(grid, mon->part.home) > range) return;

	monster_swap(mon->grid, grid);
	if (player_can_watch(mon) && OPT(player, disturb_near)) disturb(player);
}

/**
 * Do something for the player to watch
 */
static void perform_antic(const struct monster *mon)
{
	const struct scene_antic *antic, *choice = NULL;
	char m_name[80];
	int count = 0;

	if (!player_can_watch(mon)) return;
	for (antic = mon->part.scene->antics; antic; antic = antic->next) {
		if (one_in_(++count)) choice = antic;
	}
	if (!choice) return;
	monster_desc(m_name, sizeof(m_name), mon, MDESC_STANDARD);
	msg("%s %s", m_name, choice->text);
}

/**
 * Take a turn as a guest
 */
static void play_guest(struct monster *mon)
{
	int drowsy = mon->part.scene->drowsy;

	if (drowsy && one_in_(drowsy)) {
		if (player_can_watch(mon)) {
			char m_name[80];

			monster_desc(m_name, sizeof(m_name), mon, MDESC_STANDARD);
			msg("%s nods off.", m_name);
		}
		mon->part.role = SCENE_SLEEPER;
		fall_asleep(mon);
	} else if (one_in_(ANTIC_CHANCE)) {
		perform_antic(mon);
	} else if (one_in_(GUEST_STEP_CHANCE)) {
		mill_about(mon, GUEST_RANGE);
	}
}

/**
 * Take a turn as a sentry
 */
static void play_sentry(struct monster *mon)
{
	if (one_in_(SENTRY_STEP_CHANCE)) mill_about(mon, SENTRY_RANGE);
}

/**
 * Handle the turn of a monster which may be in a scene.
 *
 * \param mon is the monster, which must be awake
 * \return true if that used up its turn
 */
bool monster_play_scene(struct monster *mon)
{
	if (mon->part.role == SCENE_NONE) return false;

	/* Anything in a panic has forgotten what it was doing */
	if (mon->m_timed[MON_TMD_FEAR] || mon->m_timed[MON_TMD_CONF]) {
		monster_leave_scene(mon);
		return false;
	}

	announce_scene(mon);

	if (mon->part.alarmed || scene_member_notices(mon)) {
		raise_alarm(mon);
		return true;
	}

	switch (mon->part.role) {
		case SCENE_GUEST: play_guest(mon); return true;
		case SCENE_SENTRY: play_sentry(mon); return true;
		default: break;
	}

	/* Someone who has slept it off has nothing left to do */
	monster_leave_scene(mon);
	return false;
}
