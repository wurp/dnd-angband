/**
 * \file gen-objective.c
 * \brief Kinds of optional objective, and putting them into levels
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
 * Objectives are defined by objective.txt.  This reads that, and sets objectives
 * up in finished levels, using scenes (see gen-scene.c) for the monsters.  What
 * happens after that is up to objective.c.
 */

#include "angband.h"
#include "cave.h"
#include "datafile.h"
#include "gen-objective.h"
#include "gen-scene.h"
#include "gen-site.h"
#include "generate.h"
#include "init.h"
#include "mon-make.h"
#include "mon-util.h"
#include "monster.h"
#include "objective.h"
#include "trap.h"

/** One level in this many has an objective, if any suit it */
#define OBJECTIVE_LEVEL_CHANCE	4

/** How far an objective has to be from where the player arrives */
#define OBJECTIVE_MIN_DISTANCE	25

/** The same, for an objective which is staged on request */
#define OBJECTIVE_STAGE_DISTANCE	10

/** How many objectives to consider for a level, in case one won't fit */
#define OBJECTIVE_TRIES			5

/** How far out of depth the leader of a band may be */
#define LEADER_BOOST			3

/** How much faster a leader is than others of the same race */
#define LEADER_SPEED			5

/** Longest a leader's hitpoints can get, as they are stored in 16 bits */
#define LEADER_MAX_HP			30000

/** How far out of depth a captive may be */
#define CAPTIVE_BOOST			2

/** Any value will do, as a captive never turns on the player */
#define CAPTIVE_CHARM			10000

/** How far from its centre the walls of a strongroom are */
#define STRONGROOM_WALL			(STRONGROOM_RADIUS + 1)

/** What is in a strongroom */
#define HOARD_GREAT				1
#define HOARD_GOOD				2
#define HOARD_GOLD				2

/** How far out of depth a hoard is */
#define HOARD_BOOST				5

/** Range of difficulty for the lock on a strongroom */
#define STRONGROOM_LOCK_MIN		2
#define STRONGROOM_LOCK_MAX		5

struct objective_type *objective_types;

/**
 * Where and how to set an objective
 */
struct objective_site {
	int depth;			/**< Level to choose monsters for */
	struct loc avoid;		/**< The grid to keep away from */
	int dist;			/**< How far to keep away from it */
	bool nearest;			/**< Get as near as that allows? */
};

/**
 * Return the type of objective with the given name, or NULL if there is none.
 */
const struct objective_type *lookup_objective_type(const char *name)
{
	const struct objective_type *type;

	for (type = objective_types; type; type = type->next) {
		if (streq(type->name, name)) return type;
	}
	return NULL;
}

/**
 * ------------------------------------------------------------------------
 * Who and what is there
 * ------------------------------------------------------------------------ */
/**
 * A scene, ready to be set
 */
struct objective_cast {
	const struct scene *scene;
	struct monster_race *race;
	int guests;
};

/**
 * Choose a scene for an objective, and who takes part in it.
 *
 * \return false if there is nothing suitable at that depth
 */
static bool objective_pick_cast(const struct objective_type *type, int depth,
		struct objective_cast *cast)
{
	const struct objective_name *n;
	int count = 0;

	for (n = type->scenes; n; n = n->next) {
		const struct scene *scene = lookup_scene(n->name);

		if (depth < scene->min_depth || depth > scene->max_depth) continue;
		if (one_in_(++count)) cast->scene = scene;
	}
	if (!count) return false;
	cast->race = scene_pick_race(cast->scene, NULL, depth);
	cast->guests = rand_range(cast->scene->min_guests,
		cast->scene->max_guests);
	return cast->race != NULL;
}

/**
 * Choose a race for a captive:  any of those which are neither too strong for
 * the depth nor far too weak, or else the last which isn't too strong
 */
static struct monster_race *pick_captive(const struct objective_type *type,
		int depth)
{
	struct monster_race *choice = NULL, *fallback = NULL;
	const struct objective_name *n;
	int count = 0;

	for (n = type->people; n; n = n->next) {
		struct monster_race *race = lookup_monster(n->name);

		if (race->level > depth + CAPTIVE_BOOST) continue;
		if (!fallback || race->level > fallback->level) fallback = race;
		if (race->level * 2 < depth) continue;
		if (one_in_(++count)) choice = race;
	}
	return choice ? choice : fallback;
}

/**
 * Choose a name for a leader
 */
static const char *pick_leader_name(const struct objective_type *type)
{
	const struct objective_name *n, *choice = NULL;
	int count = 0;

	for (n = type->people; n; n = n->next) {
		if (one_in_(++count)) choice = n;
	}
	return choice->name;
}

/**
 * ------------------------------------------------------------------------
 * Setting objectives
 *
 * Each of these returns false, and leaves the level as it was, if the objective
 * can't be set there.  Otherwise it sets *centre to where it is.
 * ------------------------------------------------------------------------ */
/**
 * Find room for a scene, and for one more
 */
static bool find_scene_site(struct chunk *c, const struct objective_site *site,
		const struct objective_cast *cast, struct loc *centre)
{
	return site_find(c, scene_grids_needed(cast->scene, cast->guests) + 1,
		site->avoid, site->dist, site->nearest, centre);
}

/**
 * Put a captive in the middle of a scene
 */
static bool place_rescue(struct chunk *c, const struct objective_type *type,
		const struct objective_site *site, struct loc *centre)
{
	struct monster_group_info info = { 0, 0 };
	struct monster_race *race = pick_captive(type, site->depth);
	struct loc grids[SITE_MAX_GRIDS];
	struct objective_cast cast;
	struct monster *mon;

	if (!race || !objective_pick_cast(type, site->depth, &cast)) return false;
	if (!find_scene_site(c, site, &cast, centre)) return false;

	(void) site_grids(c, *centre, grids);
	if (!place_new_monster(c, grids[0], race, false, false, info,
			ORIGIN_NONE)) {
		return false;
	}
	mon = square_monster(c, grids[0]);
	mon->m_timed[MON_TMD_CHARM] = CAPTIVE_CHARM;
	mflag_on(mon->mflag, MFLAG_OBJECTIVE);
	mflag_on(mon->mflag, MFLAG_BOUND);
	strnfmt(c->objective.name, sizeof(c->objective.name), "%s %s",
		is_a_vowel(race->name[0]) ? "an" : "a", race->name);

	scene_stage(c, cast.scene, cast.race, site->depth, cast.guests, *centre);
	return true;
}

/**
 * Find the strongest of the monsters in a scene
 */
static struct monster *strongest_in_scene(struct chunk *c, struct loc centre)
{
	struct monster *best = NULL;
	int i;

	for (i = 1; i < cave_monster_max(c); i++) {
		struct monster *mon = cave_monster(c, i);

		if (!mon->race || mon->part.role == SCENE_NONE) continue;
		if (!loc_eq(mon->part.home, centre)) continue;
		if (!best || mon->race->level > best->race->level) best = mon;
	}
	return best;
}

/**
 * Set a scene, and make one of those in it someone special
 */
static bool place_hunt(struct chunk *c, const struct objective_type *type,
		const struct objective_site *site, struct loc *centre)
{
	struct objective_cast cast;
	struct monster *mon;

	if (!objective_pick_cast(type, site->depth, &cast)) return false;
	if (!find_scene_site(c, site, &cast, centre)) return false;
	scene_stage(c, cast.scene, cast.race, site->depth + LEADER_BOOST,
		cast.guests, *centre);
	mon = strongest_in_scene(c, *centre);
	if (!mon) return false;

	mon->maxhp = MIN(LEADER_MAX_HP, 2 * (int) mon->maxhp);
	mon->hp = mon->maxhp;
	mon->mspeed += LEADER_SPEED;
	mflag_on(mon->mflag, MFLAG_OBJECTIVE);
	strnfmt(c->objective.name, sizeof(c->objective.name), "%s the %s",
		pick_leader_name(type), mon->race->name);
	return true;
}

/**
 * Check if there is room for a strongroom, with a way round it
 */
static bool strongroom_fits(struct chunk *c, struct loc centre, int needed)
{
	struct loc grid;

	for (grid.y = centre.y - needed; grid.y <= centre.y + needed; grid.y++) {
		for (grid.x = centre.x - needed; grid.x <= centre.x + needed;
				grid.x++) {
			bool inside = ABS(grid.y - centre.y) < needed &&
				ABS(grid.x - centre.x) < needed;

			if (inside ? !square_suits_site(c, grid) :
					!square_in_bounds_fully(c, grid) ||
					!square_ispassable(c, grid) ||
					square_isvault(c, grid)) {
				return false;
			}
		}
	}
	return true;
}

/**
 * Wall off a strongroom and lock it
 *
 * \param c is the chunk
 * \param centre is the centre of the strongroom
 * \param dir is the direction of its door from there
 */
static void build_strongroom(struct chunk *c, struct loc centre, struct loc dir)
{
	struct loc door = loc(centre.x + dir.x * STRONGROOM_WALL,
		centre.y + dir.y * STRONGROOM_WALL);
	struct loc grid;

	for (grid.y = centre.y - STRONGROOM_WALL;
			grid.y <= centre.y + STRONGROOM_WALL; grid.y++) {
		for (grid.x = centre.x - STRONGROOM_WALL;
				grid.x <= centre.x + STRONGROOM_WALL; grid.x++) {
			/* This keeps the player from teleporting in */
			sqinfo_on(square(c, grid)->info, SQUARE_VAULT);
			if (ABS(grid.y - centre.y) == STRONGROOM_WALL ||
					ABS(grid.x - centre.x) == STRONGROOM_WALL) {
				square_set_feat(c, grid, FEAT_GRANITE);
			}
		}
	}
	square_set_feat(c, door, FEAT_CLOSED);
	square_set_door_lock(c, door,
		rand_range(STRONGROOM_LOCK_MIN, STRONGROOM_LOCK_MAX));
}

/**
 * Fill a strongroom
 *
 * \return which of the grids have something in them, one bit for each in
 * ddgrid_ddd order
 */
static uint16_t place_hoard(struct chunk *c, struct loc centre, int depth)
{
	int order[9], i;
	uint16_t hoard = 0;

	for (i = 0; i < 9; i++) order[i] = i;
	shuffle(order, 9);
	for (i = 0; i < HOARD_GREAT + HOARD_GOOD + HOARD_GOLD; i++) {
		struct loc grid = loc_sum(centre, ddgrid_ddd[order[i]]);

		if (i < HOARD_GREAT + HOARD_GOOD) {
			place_object(c, grid, depth, true, i < HOARD_GREAT,
				ORIGIN_VAULT, 0);
		} else {
			place_gold(c, grid, depth, ORIGIN_VAULT);
		}
		if (square_object(c, grid)) hoard |= 1 << order[i];
	}
	return hoard;
}

/**
 * Build a strongroom, with guards outside the door
 */
static bool place_raid(struct chunk *c, const struct objective_type *type,
		const struct objective_site *site, struct loc *centre)
{
	struct objective_cast cast;
	struct loc dir = ddgrid_ddd[randint0(4)], post;

	if (!objective_pick_cast(type, site->depth, &cast)) return false;
	if (!site_find_where(c, strongroom_fits, STRONGROOM_WALL + 1, site->avoid,
			site->dist, site->nearest, centre)) {
		return false;
	}
	build_strongroom(c, *centre, dir);
	c->objective.grid = *centre;
	c->objective.hoard = place_hoard(c, *centre, site->depth + HOARD_BOOST);
	c->objective.guard = cast.race;

	post = loc(centre->x + dir.x * (STRONGROOM_WALL + 1),
		centre->y + dir.y * (STRONGROOM_WALL + 1));
	scene_stage(c, cast.scene, cast.race, site->depth, cast.guests, post);
	return true;
}

/**
 * How to set each kind of objective
 */
static const struct {
	const char *code;
	bool (*place)(struct chunk *c, const struct objective_type *type,
		const struct objective_site *site, struct loc *centre);
	bool has_people;
} objective_kinds[OBJECTIVE_MAX] = {
	[OBJECTIVE_NONE] = { "NONE", NULL, false },
	[OBJECTIVE_RESCUE] = { "RESCUE", place_rescue, true },
	[OBJECTIVE_HUNT] = { "HUNT", place_hunt, true },
	[OBJECTIVE_RAID] = { "RAID", place_raid, false }
};

/**
 * Set an objective on a level which doesn't have one
 */
static bool objective_place(struct chunk *c, const struct objective_type *type,
		const struct objective_site *site, struct loc *centre)
{
	if (!objective_kinds[type->kind].place(c, type, site, centre)) return false;
	c->objective.type = type;
	return true;
}

/**
 * Set an objective as near as it will go to a grid, but not right on top of it,
 * in place of any other.  This does not care whether it belongs on the level.
 *
 * \param c is the chunk
 * \param type is the type of objective
 * \param from is the grid
 * \param centre is set to the centre of the objective
 * \return true on success, or false if there was no room or were no monsters
 */
bool objective_stage_near(struct chunk *c, const struct objective_type *type,
		struct loc from, struct loc *centre)
{
	struct objective_site site = { 0, from, OBJECTIVE_STAGE_DISTANCE, true };

	site.depth = MIN(MAX(c->depth, type->min_depth), type->max_depth);
	objective_clear(c);
	return objective_place(c, type, &site, centre);
}

/**
 * Choose a type of objective which suits a level, or NULL if there are none.
 */
static const struct objective_type *objective_pick(int depth)
{
	const struct objective_type *type, *choice = NULL;
	int total = 0;

	for (type = objective_types; type; type = type->next) {
		int chance = 1000 / type->rarity;

		if (depth < type->min_depth || depth > type->max_depth) continue;
		total += chance;
		if (randint0(total) < chance) choice = type;
	}
	return choice;
}

/**
 * Perhaps add an objective to a finished level.
 *
 * \param c is the chunk
 * \param avoid is where the player is going to be
 * \return true if there is one
 */
bool objective_populate_level(struct chunk *c, struct loc avoid)
{
	struct objective_site site = { c->depth, avoid, OBJECTIVE_MIN_DISTANCE,
		false };
	int tries;

	if (!one_in_(OBJECTIVE_LEVEL_CHANCE)) return false;
	for (tries = 0; tries < OBJECTIVE_TRIES; tries++) {
		const struct objective_type *type = objective_pick(c->depth);
		struct loc centre;

		if (!type) return false;
		if (objective_place(c, type, &site, &centre)) return true;
	}
	return false;
}

/**
 * ------------------------------------------------------------------------
 * Parsing functions for objective.txt
 *
 * While parsing, the parser's private data is the list of types so far, with
 * the most recent first; finish_parse_objective() puts them in file order.
 * ------------------------------------------------------------------------ */
static enum parser_error parse_objective_name(struct parser *p)
{
	struct objective_type *type = mem_zalloc(sizeof(*type));

	type->next = parser_priv(p);
	type->name = string_make(parser_getstr(p, "name"));
	type->rarity = 1;
	parser_setpriv(p, type);
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_objective_kind(struct parser *p)
{
	struct objective_type *type = parser_priv(p);
	const char *code = parser_getsym(p, "kind");
	int i;

	if (!type) return PARSE_ERROR_MISSING_RECORD_HEADER;
	for (i = OBJECTIVE_NONE + 1; i < OBJECTIVE_MAX; i++) {
		if (!streq(code, objective_kinds[i].code)) continue;
		type->kind = (enum objective_kind) i;
		return PARSE_ERROR_NONE;
	}
	return PARSE_ERROR_INVALID_VALUE;
}

static enum parser_error parse_objective_depth(struct parser *p)
{
	struct objective_type *type = parser_priv(p);
	int min = parser_getint(p, "min");
	int max = parser_getint(p, "max");

	if (!type) return PARSE_ERROR_MISSING_RECORD_HEADER;
	if (min < 1 || max < min) return PARSE_ERROR_INVALID_VALUE;
	type->min_depth = min;
	type->max_depth = max;
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_objective_rarity(struct parser *p)
{
	struct objective_type *type = parser_priv(p);
	int rarity = parser_getint(p, "rarity");

	if (!type) return PARSE_ERROR_MISSING_RECORD_HEADER;
	if (rarity < 1 || rarity > 1000) return PARSE_ERROR_INVALID_VALUE;
	type->rarity = rarity;
	return PARSE_ERROR_NONE;
}

/**
 * Add to a list of names
 */
static void add_objective_name(struct objective_name **list, const char *name)
{
	struct objective_name *n = mem_zalloc(sizeof(*n));

	n->name = string_make(name);
	n->next = *list;
	*list = n;
}

static enum parser_error parse_objective_scene(struct parser *p)
{
	struct objective_type *type = parser_priv(p);
	const char *name = parser_getstr(p, "scene");

	if (!type) return PARSE_ERROR_MISSING_RECORD_HEADER;
	if (!lookup_scene(name)) return PARSE_ERROR_INVALID_VALUE;
	add_objective_name(&type->scenes, name);
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_objective_person(struct parser *p)
{
	struct objective_type *type = parser_priv(p);
	const char *name = parser_getstr(p, "person");

	if (!type) return PARSE_ERROR_MISSING_RECORD_HEADER;
	if (type->kind == OBJECTIVE_RESCUE) {
		const struct monster_race *race = lookup_monster(name);

		if (!race || !streq(race->name, name))
			return PARSE_ERROR_INVALID_MONSTER;
	}
	add_objective_name(&type->people, name);
	return PARSE_ERROR_NONE;
}

/**
 * Handle a line which is only text, by adding to any there already.
 */
static enum parser_error add_objective_text(struct parser *p, char **text)
{
	*text = string_append(*text, parser_getstr(p, "text"));
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_objective_arrival(struct parser *p)
{
	struct objective_type *type = parser_priv(p);

	if (!type) return PARSE_ERROR_MISSING_RECORD_HEADER;
	return add_objective_text(p, &type->arrival);
}

static enum parser_error parse_objective_status(struct parser *p)
{
	struct objective_type *type = parser_priv(p);

	if (!type) return PARSE_ERROR_MISSING_RECORD_HEADER;
	return add_objective_text(p, &type->status);
}

static enum parser_error parse_objective_success(struct parser *p)
{
	struct objective_type *type = parser_priv(p);

	if (!type) return PARSE_ERROR_MISSING_RECORD_HEADER;
	return add_objective_text(p, &type->success);
}

static enum parser_error parse_objective_failure(struct parser *p)
{
	struct objective_type *type = parser_priv(p);

	if (!type) return PARSE_ERROR_MISSING_RECORD_HEADER;
	return add_objective_text(p, &type->failure);
}

static struct parser *init_parse_objective(void)
{
	struct parser *p = parser_new();

	parser_setpriv(p, NULL);
	parser_reg(p, "name str name", parse_objective_name);
	parser_reg(p, "kind sym kind", parse_objective_kind);
	parser_reg(p, "depth int min int max", parse_objective_depth);
	parser_reg(p, "rarity int rarity", parse_objective_rarity);
	parser_reg(p, "scene str scene", parse_objective_scene);
	parser_reg(p, "person str person", parse_objective_person);
	parser_reg(p, "arrival str text", parse_objective_arrival);
	parser_reg(p, "status str text", parse_objective_status);
	parser_reg(p, "success str text", parse_objective_success);
	parser_reg(p, "failure str text", parse_objective_failure);
	return p;
}

static errr run_parse_objective(struct parser *p)
{
	return parse_file_quit_not_found(p, "objective");
}

static errr finish_parse_objective(struct parser *p)
{
	struct objective_type *type = parser_priv(p);

	objective_types = NULL;
	while (type) {
		struct objective_type *next = type->next;

		if (!type->kind || !type->max_depth || !type->scenes ||
				!type->arrival || !type->status || !type->success ||
				!type->failure) {
			quit_fmt("Objective '%s' needs kind, depth, scene, arrival, "
				"status, success and failure lines", type->name);
		}
		if (objective_kinds[type->kind].has_people && !type->people) {
			quit_fmt("Objective '%s' needs a person line", type->name);
		}
		type->next = objective_types;
		objective_types = type;
		type = next;
	}
	parser_destroy(p);
	return 0;
}

static void free_objective_names(struct objective_name *n)
{
	while (n) {
		struct objective_name *next = n->next;

		string_free(n->name);
		mem_free(n);
		n = next;
	}
}

static void cleanup_objective(void)
{
	while (objective_types) {
		struct objective_type *next = objective_types->next;

		free_objective_names(objective_types->scenes);
		free_objective_names(objective_types->people);
		string_free(objective_types->name);
		string_free(objective_types->arrival);
		string_free(objective_types->status);
		string_free(objective_types->success);
		string_free(objective_types->failure);
		mem_free(objective_types);
		objective_types = next;
	}
}

struct file_parser objective_parser = {
	"objective",
	init_parse_objective,
	run_parse_objective,
	finish_parse_objective,
	cleanup_objective
};

static void init_objectives(void)
{
	event_signal_message(EVENT_INITSTATUS, 0,
		"Initializing arrays... (objectives)");
	if (run_parser(&objective_parser)) quit("Cannot initialize objectives");
}

static void cleanup_objectives(void)
{
	cleanup_parser(&objective_parser);
}

/**
 * This refers to scenes and monsters, so has to be loaded after those.
 */
struct init_module objective_module = {
	.name = "objective",
	.init = init_objectives,
	.cleanup = cleanup_objectives
};
