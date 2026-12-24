/* test-utils.h 
 *
 * Function prototypes for test-utils
 *
 * Created by: myshkin
 *             26 Apr 2011
 */

#ifndef TEST_UTILS_H
#define TEST_UTILS_H

#include "z-type.h"

void set_file_paths(void);
void read_edit_files(void);

/* Build an arena - an empty level with a permanent wall around the perimeter.
 * You can pass 0 for height or width, in which case the defaults from z_info
 * will be used. */
struct chunk *t_build_arena(int height, int width);

/* Generate a monster of the named race, place it at the given location, and
 * return it. This function cannot return NULL. */
struct monster *t_add_monster(struct chunk *c, struct loc g, const char *race);

/* The rest work on the current level, once the game is initialised. */

/* Remove all monsters, and fill the level with granite. */
void t_clear_level(void);

/* Turn a rectangle into floor. */
void t_carve(struct loc from, struct loc to);

/* Put the player somewhere, with no trail between there and the last place. */
void t_move_player(struct loc grid);

/* Like t_add_monster(), but awake and moving at normal speed. */
struct monster *t_add_awake_monster(struct loc grid, const char *race);

/* Let every monster take exactly one turn. */
void t_monsters_act(void);

#endif /* TEST_UTIL_H */
