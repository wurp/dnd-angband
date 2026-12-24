/**
 * \file gen-scene.c
 * \brief Scenes: monsters found going about their own lives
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
 * A scene is defined entirely by scene.txt.  This file reads that, and puts
 * scenes into levels.  What the monsters in a scene then do is up to
 * mon-scene.c.
 */

#include "angband.h"
#include "cave.h"
#include "datafile.h"
#include "gen-scene.h"
#include "generate.h"
#include "init.h"
#include "mon-group.h"
#include "mon-make.h"
#include "mon-scene.h"
#include "obj-tval.h"
#include "obj-util.h"

/** One level in this many has a scene, if any suit it */
#define SCENE_LEVEL_CHANCE	3

/** How far from the centre a scene spreads */
#define SCENE_RADIUS		4

/** How far firelight carries */
#define SCENE_LIGHT_RADIUS	2

/** How far a scene has to be from where the player arrives */
#define SCENE_MIN_DISTANCE	15

/** The same, for a scene which is staged on request */
#define SCENE_STAGE_DISTANCE	10

/** Grids needed for each monster, so that they can move about */
#define SCENE_GRIDS_EACH	2

/** Percentage of guests which are of the same race as the first */
#define SCENE_SAME_RACE		70

/** How many scenes to consider for a level, in case nobody can take part */
#define SCENE_TRIES		5

/** Most grids within SCENE_RADIUS */
#define SCENE_MAX_GRIDS		((2 * SCENE_RADIUS + 1) * (2 * SCENE_RADIUS + 1))

struct scene *scenes;

/**
 * Return the scene with the given name, or NULL if there is none.
 */
const struct scene *lookup_scene(const char *name)
{
	const struct scene *scene;

	for (scene = scenes; scene; scene = scene->next) {
		if (streq(scene->name, name)) return scene;
	}
	return NULL;
}

/**
 * ------------------------------------------------------------------------
 * Who takes part
 * ------------------------------------------------------------------------ */

/**
 * What scene_race_okay() should accept, since it can't be passed anything else
 */
static const struct scene *casting_scene;
static const struct monster_base *casting_base;

/**
 * Check if a race can take part in casting_scene; for get_mon_num_prep().
 */
static bool scene_race_okay(struct monster_race *race)
{
	const struct scene_monsters *m;

	if (casting_base && race->base != casting_base) return false;
	if (rf_has(race->flags, RF_UNIQUE)) return false;
	if (rf_has(race->flags, RF_NEVER_MOVE)) return false;
	if (rf_has(race->flags, RF_MULTIPLY)) return false;
	if (rf_has(race->flags, RF_INVISIBLE)) return false;
	if (rf_has(race->flags, RF_UNAWARE)) return false;

	for (m = casting_scene->monsters; m; m = m->next) {
		if (pit_profile_accepts(m->group, race)) return true;
	}
	return false;
}

/**
 * Choose a race to take part in a scene.
 *
 * \param scene is the scene
 * \param base is the base the race should have, or NULL for any
 * \param depth is the level to choose for
 * \return the race, or NULL if there is nothing suitable
 */
static struct monster_race *scene_pick_race(const struct scene *scene,
		const struct monster_base *base, int depth)
{
	struct monster_race *race;

	casting_scene = scene;
	casting_base = base;
	get_mon_num_prep(scene_race_okay);
	race = get_mon_num(depth, depth);
	get_mon_num_prep(NULL);
	return race;
}

/**
 * ------------------------------------------------------------------------
 * Where it takes place
 * ------------------------------------------------------------------------ */

/**
 * Check if a grid is free for a scene to use.
 */
static bool square_suits_scene(struct chunk *c, struct loc grid)
{
	return square_in_bounds_fully(c, grid) && square_isempty(c, grid)
		&& !square_isvault(c, grid) && !square_ismon_restrict(c, grid)
		&& !loc_eq(grid, player->grid);
}

/**
 * List the free grids around the centre of a scene, but not the centre itself,
 * with the nearest first and those at the same distance in random order.
 *
 * \param c is the chunk
 * \param centre is the centre of the scene
 * \param grids has room for SCENE_MAX_GRIDS
 * \return the number of grids
 */
static int scene_grids(struct chunk *c, struct loc centre, struct loc *grids)
{
	int count = 0, dist;

	for (dist = 1; dist <= SCENE_RADIUS; dist++) {
		int start = count;
		struct loc grid;

		for (grid.y = centre.y - dist; grid.y <= centre.y + dist; grid.y++) {
			for (grid.x = centre.x - dist; grid.x <= centre.x + dist;
					grid.x++) {
				int swap;

				if (distance(centre, grid) != dist) continue;
				if (!square_suits_scene(c, grid)) continue;
				if (!los(c, centre, grid)) continue;
				swap = rand_range(start, count);
				grids[count++] = grids[swap];
				grids[swap] = grid;
			}
		}
	}
	return count;
}

/**
 * Check if a scene can be centred on a grid.
 */
static bool scene_fits(struct chunk *c, struct loc centre, int needed)
{
	struct loc grids[SCENE_MAX_GRIDS];
	int i;

	/* Something solid in the middle must not block the way */
	if (!square_suits_scene(c, centre)) return false;
	for (i = 0; i < 8; i++) {
		if (!square_suits_scene(c, loc_sum(centre, ddgrid_ddd[i])))
			return false;
	}
	return scene_grids(c, centre, grids) >= needed;
}

/**
 * Find somewhere for a scene.
 *
 * \param c is the chunk
 * \param needed is how many free grids it needs around the centre
 * \param avoid is the grid to keep away from
 * \param dist is how far to keep away from it
 * \param nearest is whether to get as near to avoid as that allows; otherwise,
 * the choice is random
 * \param centre is set to the centre of the scene
 * \return true if there is somewhere
 */
static bool scene_find_site(struct chunk *c, int needed, struct loc avoid,
		int dist, bool nearest, struct loc *centre)
{
	struct loc grid;
	int count = 0, best = 0;

	for (grid.y = 1; grid.y < c->height - 1; grid.y++) {
		for (grid.x = 1; grid.x < c->width - 1; grid.x++) {
			int d = distance(grid, avoid);

			if (d < dist) continue;
			if (nearest && count && d >= best) continue;
			if (!scene_fits(c, grid, needed)) continue;
			count++;
			if (nearest || one_in_(count)) {
				best = d;
				*centre = grid;
			}
		}
	}
	return count > 0;
}

/**
 * ------------------------------------------------------------------------
 * Putting them together
 * ------------------------------------------------------------------------ */

/**
 * Put terrain in the middle of a scene, and light up what is around it if it
 * is bright.
 */
static void scene_place_centre(struct chunk *c, const struct scene *scene,
		struct loc centre)
{
	struct loc grid;

	if (scene->centre == FEAT_NONE) return;
	square_set_feat(c, centre, scene->centre);
	if (!square_isbright(c, centre)) return;

	for (grid.y = centre.y - SCENE_LIGHT_RADIUS;
			grid.y <= centre.y + SCENE_LIGHT_RADIUS; grid.y++) {
		for (grid.x = centre.x - SCENE_LIGHT_RADIUS;
				grid.x <= centre.x + SCENE_LIGHT_RADIUS; grid.x++) {
			if (!square_in_bounds(c, grid)) continue;
			if (distance(centre, grid) > SCENE_LIGHT_RADIUS) continue;
			if (!los(c, centre, grid)) continue;
			sqinfo_on(square(c, grid)->info, SQUARE_GLOW);
		}
	}
}

/**
 * Place one monster and give it a part to play.
 */
static bool scene_place_monster(struct chunk *c, const struct scene *scene,
		struct loc centre, struct loc grid, struct monster_race *race,
		enum scene_role role, struct monster_group_info info)
{
	if (!place_new_monster(c, grid, race, false, false, info, ORIGIN_DROP))
		return false;
	monster_join_scene(square_monster(c, grid), scene, centre, role);
	return true;
}

/**
 * Set a scene around a grid.
 *
 * \param c is the chunk
 * \param scene is the scene
 * \param race is the race for the first of the monsters, and most of the rest
 * \param depth is the level to choose monsters and objects for
 * \param guests is the number of guests
 * \param centre is the centre of the scene
 */
static void scene_stage(struct chunk *c, const struct scene *scene,
		struct monster_race *race, int depth, int guests,
		struct loc centre)
{
	struct loc grids[SCENE_MAX_GRIDS];
	struct monster_group_info info = { 0, MON_GROUP_LEADER };
	const struct scene_objects *o;
	int count = scene_grids(c, centre, grids);
	int next = 0, i;

	scene_place_centre(c, scene, centre);
	info.index = monster_group_index_new(c);

	/* Guests cluster around the centre */
	for (i = 0; i < guests && next < count; i++) {
		struct monster_race *guest = race;

		if (i > 0 && randint0(100) >= SCENE_SAME_RACE) {
			guest = scene_pick_race(scene, race->base, depth);
			if (!guest) guest = race;
		}
		if (scene_place_monster(c, scene, centre, grids[next++], guest,
				scene->asleep ? SCENE_SLEEPER : SCENE_GUEST,
				info)) {
			info.role = MON_GROUP_MEMBER;
		}
	}

	/* Sentries keep to the edge */
	for (i = 0; i < scene->sentries && next < count; i++) {
		if (scene_place_monster(c, scene, centre, grids[--count], race,
				SCENE_SENTRY, info)) {
			info.role = MON_GROUP_MEMBER;
		}
	}

	/* Things lie in between */
	for (o = scene->objects; o; o = o->next) {
		for (i = 0; i < o->number && next < count; i++) {
			place_object(c, grids[next++], depth, false, false,
				ORIGIN_FLOOR, o->tval);
		}
	}
}

/**
 * Get how many free grids a scene needs.
 */
static int scene_grids_needed(const struct scene *scene, int guests)
{
	return SCENE_GRIDS_EACH * (guests + scene->sentries);
}

/**
 * Set a given scene as near as it will go to a grid, but not right on top of
 * it.  This does not care whether the scene belongs on the level.
 *
 * \param c is the chunk
 * \param scene is the scene
 * \param depth is the level to choose monsters and objects for
 * \param from is the grid
 * \param centre is set to the centre of the scene
 * \return true on success, or false if there was no room or were no monsters
 */
bool scene_stage_near(struct chunk *c, const struct scene *scene, int depth,
		struct loc from, struct loc *centre)
{
	int guests = rand_range(scene->min_guests, scene->max_guests);
	struct monster_race *race = scene_pick_race(scene, NULL, depth);

	if (!race) return false;
	if (!scene_find_site(c, scene_grids_needed(scene, guests), from,
			SCENE_STAGE_DISTANCE, true, centre)) {
		return false;
	}
	scene_stage(c, scene, race, depth, guests, *centre);
	return true;
}

/**
 * Choose a scene which suits a level, or NULL if there are none.
 */
static const struct scene *scene_pick(int depth)
{
	const struct scene *scene, *choice = NULL;
	int total = 0;

	for (scene = scenes; scene; scene = scene->next) {
		int chance = 1000 / scene->rarity;

		if (depth < scene->min_depth || depth > scene->max_depth) continue;
		total += chance;
		if (randint0(total) < chance) choice = scene;
	}
	return choice;
}

/**
 * Perhaps add a scene to a finished level.
 *
 * \param c is the chunk
 * \param avoid is where the player is going to be
 */
void scene_populate_level(struct chunk *c, struct loc avoid)
{
	const struct scene *scene = NULL;
	struct monster_race *race = NULL;
	struct loc centre;
	int guests, tries;

	if (!one_in_(SCENE_LEVEL_CHANCE)) return;
	for (tries = 0; tries < SCENE_TRIES && !race; tries++) {
		scene = scene_pick(c->depth);
		if (!scene) return;
		race = scene_pick_race(scene, NULL, c->depth);
	}
	if (!race) return;
	guests = rand_range(scene->min_guests, scene->max_guests);
	if (!scene_find_site(c, scene_grids_needed(scene, guests), avoid,
			SCENE_MIN_DISTANCE, false, &centre)) {
		return;
	}
	scene_stage(c, scene, race, c->depth, guests, centre);
}

/**
 * ------------------------------------------------------------------------
 * Parsing functions for scene.txt
 *
 * While parsing, the parser's private data is the list of scenes so far, with
 * the most recent first; finish_parse_scene() puts them in file order.
 * ------------------------------------------------------------------------ */
static enum parser_error parse_scene_name(struct parser *p)
{
	struct scene *scene = mem_zalloc(sizeof(*scene));

	scene->next = parser_priv(p);
	scene->name = string_make(parser_getstr(p, "name"));
	scene->rarity = 1;
	scene->centre = FEAT_NONE;
	parser_setpriv(p, scene);
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_scene_depth(struct parser *p)
{
	struct scene *scene = parser_priv(p);
	int min = parser_getint(p, "min");
	int max = parser_getint(p, "max");

	if (!scene) return PARSE_ERROR_MISSING_RECORD_HEADER;
	if (min < 1 || max < min) return PARSE_ERROR_INVALID_VALUE;
	scene->min_depth = min;
	scene->max_depth = max;
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_scene_rarity(struct parser *p)
{
	struct scene *scene = parser_priv(p);
	int rarity = parser_getint(p, "rarity");

	if (!scene) return PARSE_ERROR_MISSING_RECORD_HEADER;
	if (rarity < 1 || rarity > 1000) return PARSE_ERROR_INVALID_VALUE;
	scene->rarity = rarity;
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_scene_monsters(struct parser *p)
{
	struct scene *scene = parser_priv(p);
	struct pit_profile *group = lookup_pit_profile(parser_getstr(p, "group"));
	struct scene_monsters *m;

	if (!scene) return PARSE_ERROR_MISSING_RECORD_HEADER;
	if (!group) return PARSE_ERROR_INVALID_MONSTER_BASE;
	m = mem_zalloc(sizeof(*m));
	m->group = group;
	m->next = scene->monsters;
	scene->monsters = m;
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_scene_guests(struct parser *p)
{
	struct scene *scene = parser_priv(p);
	int min = parser_getint(p, "min");
	int max = parser_getint(p, "max");

	if (!scene) return PARSE_ERROR_MISSING_RECORD_HEADER;
	if (min < 1 || max < min) return PARSE_ERROR_INVALID_VALUE;
	scene->min_guests = min;
	scene->max_guests = max;
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_scene_sentries(struct parser *p)
{
	struct scene *scene = parser_priv(p);
	int number = parser_getint(p, "number");

	if (!scene) return PARSE_ERROR_MISSING_RECORD_HEADER;
	if (number < 0) return PARSE_ERROR_INVALID_VALUE;
	scene->sentries = number;
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_scene_asleep(struct parser *p)
{
	struct scene *scene = parser_priv(p);
	int asleep = parser_getint(p, "asleep");

	if (!scene) return PARSE_ERROR_MISSING_RECORD_HEADER;
	if (asleep != 0 && asleep != 1) return PARSE_ERROR_INVALID_VALUE;
	scene->asleep = asleep == 1;
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_scene_alertness(struct parser *p)
{
	struct scene *scene = parser_priv(p);
	int alertness = parser_getint(p, "alertness");

	if (!scene) return PARSE_ERROR_MISSING_RECORD_HEADER;
	if (alertness < 0) return PARSE_ERROR_INVALID_VALUE;
	scene->alertness = alertness;
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_scene_drowsy(struct parser *p)
{
	struct scene *scene = parser_priv(p);
	int turns = parser_getint(p, "turns");

	if (!scene) return PARSE_ERROR_MISSING_RECORD_HEADER;
	if (turns < 0) return PARSE_ERROR_INVALID_VALUE;
	scene->drowsy = turns;
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_scene_centre(struct parser *p)
{
	struct scene *scene = parser_priv(p);
	int feat = lookup_feat_code(parser_getsym(p, "feat"));

	if (!scene) return PARSE_ERROR_MISSING_RECORD_HEADER;
	if (feat < 0) return PARSE_ERROR_INVALID_VALUE;
	scene->centre = feat;
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_scene_objects(struct parser *p)
{
	struct scene *scene = parser_priv(p);
	int tval = tval_find_idx(parser_getsym(p, "tval"));
	int number = parser_getint(p, "number");
	struct scene_objects *o;

	if (!scene) return PARSE_ERROR_MISSING_RECORD_HEADER;
	if (tval < 0) return PARSE_ERROR_UNRECOGNISED_TVAL;
	if (number < 1) return PARSE_ERROR_INVALID_VALUE;
	o = mem_zalloc(sizeof(*o));
	o->tval = tval;
	o->number = number;
	o->next = scene->objects;
	scene->objects = o;
	return PARSE_ERROR_NONE;
}

/**
 * Handle a line which is only text, by adding to any there already.
 */
static enum parser_error add_scene_text(struct parser *p, char **text)
{
	*text = string_append(*text, parser_getstr(p, "text"));
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_scene_text(struct parser *p)
{
	struct scene *scene = parser_priv(p);

	if (!scene) return PARSE_ERROR_MISSING_RECORD_HEADER;
	return add_scene_text(p, &scene->text);
}

static enum parser_error parse_scene_sound(struct parser *p)
{
	struct scene *scene = parser_priv(p);

	if (!scene) return PARSE_ERROR_MISSING_RECORD_HEADER;
	return add_scene_text(p, &scene->sound);
}

static enum parser_error parse_scene_pose(struct parser *p)
{
	struct scene *scene = parser_priv(p);

	if (!scene) return PARSE_ERROR_MISSING_RECORD_HEADER;
	return add_scene_text(p, &scene->pose);
}

static enum parser_error parse_scene_alarm(struct parser *p)
{
	struct scene *scene = parser_priv(p);

	if (!scene) return PARSE_ERROR_MISSING_RECORD_HEADER;
	return add_scene_text(p, &scene->alarm);
}

static enum parser_error parse_scene_antic(struct parser *p)
{
	struct scene *scene = parser_priv(p);
	struct scene_antic *antic;

	if (!scene) return PARSE_ERROR_MISSING_RECORD_HEADER;
	antic = mem_zalloc(sizeof(*antic));
	antic->text = string_make(parser_getstr(p, "text"));
	antic->next = scene->antics;
	scene->antics = antic;
	return PARSE_ERROR_NONE;
}

static struct parser *init_parse_scene(void)
{
	struct parser *p = parser_new();

	parser_setpriv(p, NULL);
	parser_reg(p, "name str name", parse_scene_name);
	parser_reg(p, "depth int min int max", parse_scene_depth);
	parser_reg(p, "rarity int rarity", parse_scene_rarity);
	parser_reg(p, "monsters str group", parse_scene_monsters);
	parser_reg(p, "guests int min int max", parse_scene_guests);
	parser_reg(p, "sentries int number", parse_scene_sentries);
	parser_reg(p, "asleep int asleep", parse_scene_asleep);
	parser_reg(p, "alertness int alertness", parse_scene_alertness);
	parser_reg(p, "drowsy int turns", parse_scene_drowsy);
	parser_reg(p, "centre sym feat", parse_scene_centre);
	parser_reg(p, "objects sym tval int number", parse_scene_objects);
	parser_reg(p, "text str text", parse_scene_text);
	parser_reg(p, "sound str text", parse_scene_sound);
	parser_reg(p, "pose str text", parse_scene_pose);
	parser_reg(p, "antic str text", parse_scene_antic);
	parser_reg(p, "alarm str text", parse_scene_alarm);
	return p;
}

static errr run_parse_scene(struct parser *p)
{
	return parse_file_quit_not_found(p, "scene");
}

static errr finish_parse_scene(struct parser *p)
{
	struct scene *scene = parser_priv(p);

	scenes = NULL;
	while (scene) {
		struct scene *next = scene->next;

		if (!scene->max_depth || !scene->max_guests || !scene->monsters
				|| !scene->text || !scene->sound || !scene->pose
				|| !scene->alarm) {
			quit_fmt("Scene '%s' needs depth, guests, monsters, text, "
				"sound, pose and alarm lines", scene->name);
		}
		scene->next = scenes;
		scenes = scene;
		scene = next;
	}
	parser_destroy(p);
	return 0;
}

static void cleanup_scene(void)
{
	while (scenes) {
		struct scene *next = scenes->next;

		while (scenes->monsters) {
			struct scene_monsters *m = scenes->monsters;

			scenes->monsters = m->next;
			mem_free(m);
		}
		while (scenes->objects) {
			struct scene_objects *o = scenes->objects;

			scenes->objects = o->next;
			mem_free(o);
		}
		while (scenes->antics) {
			struct scene_antic *antic = scenes->antics;

			scenes->antics = antic->next;
			string_free(antic->text);
			mem_free(antic);
		}
		string_free(scenes->name);
		string_free(scenes->text);
		string_free(scenes->sound);
		string_free(scenes->pose);
		string_free(scenes->alarm);
		mem_free(scenes);
		scenes = next;
	}
}

struct file_parser scene_parser = {
	"scene",
	init_parse_scene,
	run_parse_scene,
	finish_parse_scene,
	cleanup_scene
};

static void init_scenes(void)
{
	event_signal_message(EVENT_INITSTATUS, 0,
		"Initializing arrays... (scenes)");
	if (run_parser(&scene_parser)) quit("Cannot initialize scenes");
}

static void cleanup_scenes(void)
{
	cleanup_parser(&scene_parser);
}

/**
 * This refers to terrain and groups of monsters, so has to be loaded after
 * those.
 */
struct init_module scene_module = {
	.name = "scene",
	.init = init_scenes,
	.cleanup = cleanup_scenes
};
