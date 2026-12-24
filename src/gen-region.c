/**
 * \file gen-region.c
 * \brief Regions: runs of dungeon levels that share a character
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
 * A region is defined entirely by region.txt.  This file reads that and
 * answers questions about it:  where each region lies, and what it favors.
 * It does not build levels or choose monsters and objects; the code which does
 * (generate.c, mon-make.c and obj-make.c) asks here for the region's leanings.
 *
 * Where a region lies varies between characters, but is fixed for any one
 * character.  It is worked out from the character's random seed as needed, so
 * nothing about regions is stored in the savefile.
 */

#include "angband.h"
#include "cave.h"
#include "datafile.h"
#include "game-world.h"
#include "gen-region.h"
#include "generate.h"
#include "init.h"
#include "obj-tval.h"

struct dungeon_region *regions;

/**
 * ------------------------------------------------------------------------
 * Where regions are
 * ------------------------------------------------------------------------ */

/**
 * Get a number which looks random but is always the same for a given region and
 * character.
 */
static uint32_t region_hash(const struct dungeon_region *region)
{
	uint32_t hash = 2166136261U ^ seed_flavor;
	const char *s;

	for (s = region->name; *s; s++) {
		hash = (hash ^ (unsigned char)*s) * 16777619U;
	}

	/* The low bits of the above are not well mixed */
	return hash ^ (hash >> 15);
}

/**
 * Return the shallowest level of a region, for the current character.
 */
int region_first_level(const struct dungeon_region *region)
{
	uint32_t choices = region->max_start - region->min_start + 1;

	return region->min_start + (int)(region_hash(region) % choices);
}

/**
 * Return the deepest level of a region, for the current character.
 */
int region_last_level(const struct dungeon_region *region)
{
	return region_first_level(region) + region->levels - 1;
}

/**
 * Return the region which a dungeon level belongs to, or NULL if it is just
 * ordinary dungeon.  Where regions overlap, the first in region.txt wins.
 */
const struct dungeon_region *region_at_depth(int depth)
{
	const struct dungeon_region *region;

	for (region = regions; region; region = region->next) {
		if (depth >= region_first_level(region)
				&& depth <= region_last_level(region)) {
			return region;
		}
	}

	return NULL;
}

/**
 * ------------------------------------------------------------------------
 * What regions favor
 *
 * All of these accept NULL for the region, meaning ordinary dungeon.
 * ------------------------------------------------------------------------ */

/**
 * Return how strongly a region favors a monster race.  The first matching
 * group in region.txt decides.
 */
int region_monster_weight(const struct dungeon_region *region,
		const struct monster_race *race)
{
	const struct region_monsters *m;

	if (!region) return REGION_WEIGHT_NORMAL;
	for (m = region->monsters; m; m = m->next) {
		if (pit_profile_accepts(m->group, race)) return m->weight;
	}
	return REGION_WEIGHT_NORMAL;
}

/**
 * Return how strongly a region favors a type of object.
 */
int region_object_weight(const struct dungeon_region *region, int tval)
{
	const struct region_objects *o;

	if (!region) return REGION_WEIGHT_NORMAL;
	for (o = region->objects; o; o = o->next) {
		if (o->tval == tval) return o->weight;
	}
	return REGION_WEIGHT_NORMAL;
}

/**
 * Return the largest value region_object_weight() can give for a region.
 */
int region_max_object_weight(const struct dungeon_region *region)
{
	const struct region_objects *o;
	int most = REGION_WEIGHT_NORMAL;

	if (!region) return most;
	for (o = region->objects; o; o = o->next) {
		most = MAX(most, o->weight);
	}
	return most;
}

/**
 * Choose which monsters should fill a pit, nest or similar area in a region.
 * \param region is the region
 * \param room_type is as for set_pit_type():  1 for pits, 2 for nests, or 0 for
 * anything
 * \return the choice, or NULL if the region has no preference
 */
struct pit_profile *region_pit_type(const struct dungeon_region *region,
		int room_type)
{
	const struct region_monsters *m;
	struct pit_profile *choice = NULL;
	int total = 0;

	if (!region) return NULL;
	for (m = region->monsters; m; m = m->next) {
		if (m->weight <= REGION_WEIGHT_NORMAL) continue;
		if (room_type && m->group->room_type != room_type) continue;
		total += m->weight;
		if (randint0(total) < m->weight) choice = m->group;
	}
	return choice;
}

/**
 * Return whether a grid can be covered by a region's terrain.
 */
static bool square_can_strew(struct chunk *c, struct loc grid)
{
	return square_isempty(c, grid) && !square_isvault(c, grid);
}

/**
 * Strew a single patch of terrain by wandering from a random spot.
 */
static void strew_patch(struct chunk *c, const struct region_terrain *t)
{
	struct loc grid;
	int i;

	if (!cave_find(c, &grid, square_can_strew)) return;
	for (i = randint1(t->size); i > 0; i--) {
		struct loc next = loc_sum(grid, ddgrid_ddd[randint0(8)]);

		square_set_feat(c, grid, t->feat);
		if (square_in_bounds_fully(c, next)
				&& square_can_strew(c, next)) {
			grid = next;
		}
	}
}

/**
 * Strew a finished level with the terrain its region calls for.  This only
 * covers bare floor, so it never buries stairs, objects, monsters or the player.
 */
void region_strew_terrain(const struct dungeon_region *region,
		struct chunk *c)
{
	const struct region_terrain *t;
	int i;

	if (!region) return;
	for (t = region->terrain; t; t = t->next) {
		for (i = 0; i < t->patches; i++) strew_patch(c, t);
	}
}

/**
 * ------------------------------------------------------------------------
 * Parsing functions for region.txt
 *
 * While parsing, the parser's private data is the list of regions so far, with
 * the most recent first; finish_parse_region() puts them in file order.  The
 * lists within a region are kept in file order by adding to the end.
 * ------------------------------------------------------------------------ */
static enum parser_error parse_region_name(struct parser *p)
{
	struct dungeon_region *region = mem_zalloc(sizeof(*region));

	region->next = parser_priv(p);
	region->name = string_make(parser_getstr(p, "name"));
	parser_setpriv(p, region);
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_region_text(struct parser *p)
{
	struct dungeon_region *region = parser_priv(p);

	if (!region) return PARSE_ERROR_MISSING_RECORD_HEADER;
	region->text = string_append(region->text, parser_getstr(p, "text"));
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_region_depth(struct parser *p)
{
	struct dungeon_region *region = parser_priv(p);
	int min = parser_getint(p, "min");
	int max = parser_getint(p, "max");
	int levels = parser_getint(p, "levels");

	if (!region) return PARSE_ERROR_MISSING_RECORD_HEADER;
	if (min < 1 || max < min || levels < 1) return PARSE_ERROR_INVALID_VALUE;
	region->min_start = min;
	region->max_start = max;
	region->levels = levels;
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_region_profile(struct parser *p)
{
	struct dungeon_region *region = parser_priv(p);
	const char *name = parser_getstr(p, "name");

	if (!region) return PARSE_ERROR_MISSING_RECORD_HEADER;
	if (get_level_profile_index_from_name(name) < 0) {
		return PARSE_ERROR_NO_BUILDER_FOUND;
	}
	string_free(region->profile);
	region->profile = string_make(name);
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_region_monsters(struct parser *p)
{
	struct dungeon_region *region = parser_priv(p);
	struct pit_profile *group = lookup_pit_profile(parser_getsym(p, "group"));
	int weight = parser_getint(p, "weight");
	struct region_monsters *m, **last;

	if (!region) return PARSE_ERROR_MISSING_RECORD_HEADER;
	if (!group) return PARSE_ERROR_INVALID_MONSTER_BASE;
	if (weight < 0) return PARSE_ERROR_INVALID_VALUE;

	m = mem_zalloc(sizeof(*m));
	m->group = group;
	m->weight = weight;
	for (last = &region->monsters; *last; last = &(*last)->next);
	*last = m;
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_region_objects(struct parser *p)
{
	struct dungeon_region *region = parser_priv(p);
	int tval = tval_find_idx(parser_getsym(p, "tval"));
	int weight = parser_getint(p, "weight");
	struct region_objects *o, **last;

	if (!region) return PARSE_ERROR_MISSING_RECORD_HEADER;
	if (tval < 0) return PARSE_ERROR_UNRECOGNISED_TVAL;
	if (weight < 0) return PARSE_ERROR_INVALID_VALUE;

	o = mem_zalloc(sizeof(*o));
	o->tval = tval;
	o->weight = weight;
	for (last = &region->objects; *last; last = &(*last)->next);
	*last = o;
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_region_terrain(struct parser *p)
{
	struct dungeon_region *region = parser_priv(p);
	int feat = lookup_feat_code(parser_getsym(p, "feat"));
	int patches = parser_getint(p, "patches");
	int size = parser_getint(p, "size");
	struct region_terrain *t, **last;

	if (!region) return PARSE_ERROR_MISSING_RECORD_HEADER;
	/* Anything impassable could cut off part of the level */
	if (feat < 0 || !feat_is_passable(feat)) return PARSE_ERROR_INVALID_VALUE;
	if (patches < 0 || size < 1) return PARSE_ERROR_INVALID_VALUE;

	t = mem_zalloc(sizeof(*t));
	t->feat = feat;
	t->patches = patches;
	t->size = size;
	for (last = &region->terrain; *last; last = &(*last)->next);
	*last = t;
	return PARSE_ERROR_NONE;
}

static struct parser *init_parse_region(void)
{
	struct parser *p = parser_new();

	parser_setpriv(p, NULL);
	parser_reg(p, "name str name", parse_region_name);
	parser_reg(p, "text str text", parse_region_text);
	parser_reg(p, "depth int min int max int levels", parse_region_depth);
	parser_reg(p, "profile str name", parse_region_profile);
	parser_reg(p, "monsters sym group int weight", parse_region_monsters);
	parser_reg(p, "objects sym tval int weight", parse_region_objects);
	parser_reg(p, "terrain sym feat int patches int size",
		parse_region_terrain);
	return p;
}

static errr run_parse_region(struct parser *p)
{
	return parse_file_quit_not_found(p, "region");
}

static errr finish_parse_region(struct parser *p)
{
	struct dungeon_region *region = parser_priv(p);

	regions = NULL;
	while (region) {
		struct dungeon_region *next = region->next;

		if (!region->levels || !region->profile) {
			quit_fmt("Region '%s' needs both depth and profile lines",
				region->name);
		}
		region->next = regions;
		regions = region;
		region = next;
	}
	parser_destroy(p);
	return 0;
}

static void cleanup_region(void)
{
	while (regions) {
		struct dungeon_region *next = regions->next;

		while (regions->monsters) {
			struct region_monsters *m = regions->monsters;

			regions->monsters = m->next;
			mem_free(m);
		}
		while (regions->objects) {
			struct region_objects *o = regions->objects;

			regions->objects = o->next;
			mem_free(o);
		}
		while (regions->terrain) {
			struct region_terrain *t = regions->terrain;

			regions->terrain = t->next;
			mem_free(t);
		}
		string_free(regions->name);
		string_free(regions->text);
		string_free(regions->profile);
		mem_free(regions);
		regions = next;
	}
}

struct file_parser region_parser = {
	"region",
	init_parse_region,
	run_parse_region,
	finish_parse_region,
	cleanup_region
};

static void init_regions(void)
{
	event_signal_message(EVENT_INITSTATUS, 0,
		"Initializing arrays... (regions)");
	if (run_parser(&region_parser)) quit("Cannot initialize regions");
}

static void cleanup_regions(void)
{
	cleanup_parser(&region_parser);
}

/**
 * This refers to level profiles, terrain and groups of monsters, so has to be
 * loaded after all of those.
 */
struct init_module region_module = {
	.name = "region",
	.init = init_regions,
	.cleanup = cleanup_regions
};
