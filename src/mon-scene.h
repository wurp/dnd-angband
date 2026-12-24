/**
 * \file mon-scene.h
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
 */
#ifndef MONSTER_SCENE_H
#define MONSTER_SCENE_H

#include "monster.h"

struct scene;

void monster_join_scene(struct monster *mon, const struct scene *scene,
	struct loc home, enum scene_role role);
void monster_leave_scene(struct monster *mon);
bool monster_is_occupied(const struct monster *mon);
const char *monster_scene_pose(const struct monster *mon);
void monster_disturb_scene(struct monster *mon);
bool monster_play_scene(struct monster *mon);

#endif /* !MONSTER_SCENE_H */
