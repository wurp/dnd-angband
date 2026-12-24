/**
 * \file gen-region.h
 * \brief Regions: runs of dungeon levels that share a character
 */

#ifndef INCLUDED_GEN_REGION_H
#define INCLUDED_GEN_REGION_H

#include "h-basic.h"

struct chunk;
struct file_parser;
struct monster_race;
struct pit_profile;

/**
 * How much more (or less) often something turns up in a region than elsewhere:
 * this is multiplied into its usual chance, so 1 leaves it unchanged
 */
#define REGION_WEIGHT_NORMAL 1

/**
 * A kind of monster which is favored or shunned by a region
 */
struct region_monsters {
	struct region_monsters *next;
	struct pit_profile *group;	/**< Which monsters, from pit.txt */
	int weight;
};

/**
 * A kind of object which is favored or shunned by a region
 */
struct region_objects {
	struct region_objects *next;
	int tval;
	int weight;
};

/**
 * Terrain strewn over the floors of a region
 */
struct region_terrain {
	struct region_terrain *next;
	int feat;
	int patches;			/**< Number of patches per level */
	int size;			/**< Most grids in a patch */
};

/**
 * A region, as configured by region.txt
 */
struct dungeon_region {
	struct dungeon_region *next;
	char *name;
	char *text;			/**< Shown on entering the region */
	char *profile;			/**< Level layout, from
						dungeon_profile.txt */
	int min_start;			/**< Shallowest possible first level */
	int max_start;			/**< Deepest possible first level */
	int levels;			/**< Number of levels it covers */
	struct region_monsters *monsters;
	struct region_objects *objects;
	struct region_terrain *terrain;
};

extern struct dungeon_region *regions;
extern struct file_parser region_parser;

int region_first_level(const struct dungeon_region *region);
int region_last_level(const struct dungeon_region *region);
const struct dungeon_region *region_at_depth(int depth);

int region_monster_weight(const struct dungeon_region *region,
	const struct monster_race *race);
int region_object_weight(const struct dungeon_region *region, int tval);
int region_max_object_weight(const struct dungeon_region *region);
struct pit_profile *region_pit_type(const struct dungeon_region *region,
	int room_type);
void region_strew_terrain(const struct dungeon_region *region,
	struct chunk *c);

#endif /* !INCLUDED_GEN_REGION_H */
