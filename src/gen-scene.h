/**
 * \file gen-scene.h
 * \brief Scenes: monsters found going about their own lives
 */

#ifndef INCLUDED_GEN_SCENE_H
#define INCLUDED_GEN_SCENE_H

#include "h-basic.h"
#include "z-type.h"

struct chunk;
struct file_parser;
struct monster_base;
struct monster_race;
struct pit_profile;

/**
 * Monsters which can take part in a scene
 */
struct scene_monsters {
	struct scene_monsters *next;
	struct pit_profile *group;	/**< Which monsters, from pit.txt */
};

/**
 * Objects scattered around a scene
 */
struct scene_objects {
	struct scene_objects *next;
	int tval;
	int number;
};

/**
 * Something for a guest to do
 */
struct scene_antic {
	struct scene_antic *next;
	char *text;
};

/**
 * A scene, as configured by scene.txt
 */
struct scene {
	struct scene *next;
	char *name;
	char *text;			/**< Shown on first seeing the scene */
	char *sound;			/**< Shown on first hearing it */
	char *pose;			/**< What guests look to be doing */
	char *alarm;			/**< How a monster warns the others */
	struct scene_antic *antics;
	int min_depth;
	int max_depth;
	int rarity;			/**< Zero to keep it for objectives */
	int min_guests;
	int max_guests;
	int sentries;
	bool asleep;			/**< Are the guests asleep? */
	int alertness;			/**< How readily the player is noticed */
	int drowsy;			/**< Turns for a guest to nod off, or 0 */
	int centre;			/**< Terrain in the middle, or FEAT_NONE */
	struct scene_monsters *monsters;
	struct scene_objects *objects;
};

extern struct scene *scenes;
extern struct file_parser scene_parser;

const struct scene *lookup_scene(const char *name);
struct monster_race *scene_pick_race(const struct scene *scene,
	const struct monster_base *base, int depth);
int scene_grids_needed(const struct scene *scene, int guests);
void scene_stage(struct chunk *c, const struct scene *scene,
	struct monster_race *race, int depth, int guests, struct loc centre);
bool scene_stage_near(struct chunk *c, const struct scene *scene, int depth,
	struct loc from, struct loc *centre);
void scene_populate_level(struct chunk *c, struct loc avoid);

#endif /* !INCLUDED_GEN_SCENE_H */
