/* test-utils.c
 *
 * Utility functions for tests
 *
 * Created by: myshkin
 *             26 Apr 2011
 */

#include "h-basic.h"
#include "cave.h"
#include "game-world.h"
#include "config.h"
#include "init.h"
#include "mon-make.h"
#include "mon-move.h"
#include "mon-util.h"
#include "player-util.h"
#include "test-utils.h"
#include "unit-test.h"
#include "z-util.h"

#if defined(SOUND_SDL) || defined(SOUND_SDL2)
#include "sound.h"
#include "snd-sdl.h"

errr init_sound_sdl(struct sound_hooks *hooks, int argc, char **argv)
{
	return (0);
}

#endif

#if !defined(WIN32_CONSOLE_MODE) && defined(WINDOWS) && defined(SOUND) && !defined(SOUND_SDL) && !defined(SOUND_SDL2)
#include "sound.h"
#include "snd-win.h"

errr init_sound_win(struct sound_hooks *hooks, int argc, char **argv)
{
	return 0;
}
#endif

/*
 * Call this to initialise Angband's file paths before calling init_angband()
 * or similar.
 */
void set_file_paths(void) {
	char configpath[512], libpath[512], datapath[512];

	/*
	 * Allow TEST_DEFAULT_PATH to set all the paths for init_file_paths()
	 * if it is set and the user has not requested that the default paths
	 * be used.  TEST_DEFAULT_PATH would typically point to the top level
	 * of a source distribution + PATH_SEP + lib.  Could use a relative
	 * path, in which case it should be set so that it works from the
	 * working directory when a test case is run.
	 */
	my_strcpy(configpath, DEFAULT_CONFIG_PATH, sizeof(configpath));
	my_strcpy(libpath, DEFAULT_LIB_PATH, sizeof(libpath));
	my_strcpy(datapath, DEFAULT_DATA_PATH, sizeof(datapath));
#ifdef TEST_DEFAULT_PATH
	if (!forcepath) {
		my_strcpy(configpath, TEST_DEFAULT_PATH, sizeof(configpath));
		my_strcpy(libpath, TEST_DEFAULT_PATH, sizeof(libpath));
		my_strcpy(datapath, TEST_DEFAULT_PATH, sizeof(datapath));
	}
#endif /* TEST_DEFAULT_PATH */

	configpath[511] = libpath[511] = datapath[511] = '\0';

	if (!suffix(configpath, PATH_SEP))
		my_strcat(configpath, PATH_SEP, sizeof(configpath));
	if (!suffix(libpath, PATH_SEP))
		my_strcat(libpath, PATH_SEP, sizeof(libpath));
	if (!suffix(datapath, PATH_SEP))
		my_strcat(datapath, PATH_SEP, sizeof(datapath));

	init_file_paths(configpath, libpath, datapath);
}

/*
 * Call this function to simulate init_stuff() and populate the *_info arrays
 */
void read_edit_files(void) {
	set_file_paths();
	init_game_constants();
	init_arrays();
}

struct chunk *t_build_arena(int height, int width) {
	if (!height)
		height = z_info->dungeon_hgt;
	if (!width)
		width = z_info->dungeon_wid;
	struct chunk *c = cave_new(height, width);

	for (int y = 0; y < height; y++)
		for (int x = 0; x < width; x++)
			square_set_feat(c, loc(x, y), FEAT_FLOOR);

	for (int y = 0; y < height; y++) {
		square_set_feat(c, loc(0, y), FEAT_PERM);
		square_set_feat(c, loc(width - 1, y), FEAT_PERM);
	}

	for (int x = 0; x < width; x++) {
		square_set_feat(c, loc(x, 0), FEAT_PERM);
		square_set_feat(c, loc(x, height - 1), FEAT_PERM);
	}

	return c;
}

struct monster *t_add_monster(struct chunk *c, struct loc g, const char *race) {
	struct monster_race *r = lookup_monster(race);
	struct monster_group_info info = { 0, 0 };
	place_new_monster(c, g, r, false, false, info, ORIGIN_DROP);
	struct monster *m = square_monster(c, g);
	assert(m);
	return m;
}

void t_clear_level(void) {
	int i, y, x;

	for (i = cave_monster_max(cave) - 1; i >= 1; i--) {
		if (cave_monster(cave, i)->race) delete_monster_idx(cave, i);
	}
	compact_monsters(cave, 0);
	for (y = 1; y < cave->height - 1; y++) {
		for (x = 1; x < cave->width - 1; x++) {
			square_set_feat(cave, loc(x, y), FEAT_GRANITE);
		}
	}
}

void t_carve(struct loc from, struct loc to) {
	struct loc grid;

	for (grid.y = from.y; grid.y <= to.y; grid.y++) {
		for (grid.x = from.x; grid.x <= to.x; grid.x++) {
			square_set_feat(cave, grid, FEAT_FLOOR);
		}
	}
}

void t_move_player(struct loc grid) {
	int i, y, x;

	if (square_isplayer(cave, player->grid)) {
		square_set_mon(cave, player->grid, 0);
	}
	player_place(cave, player, grid);
	for (y = 0; y < cave->height; y++) {
		for (x = 0; x < cave->width; x++) {
			cave->scent.grids[y][x] = 0;
		}
	}
	make_noise(player, NULL, NULL);
	update_view(cave, player);
	for (i = 1; i < cave_monster_max(cave); i++) {
		struct monster *mon = cave_monster(cave, i);
		if (mon->race) update_mon(mon, cave, true);
	}
}

struct monster *t_add_awake_monster(struct loc grid, const char *race) {
	struct monster *mon = t_add_monster(cave, grid, race);

	mon->m_timed[MON_TMD_SLEEP] = 0;
	mon->mspeed = 110;
	return mon;
}

void t_monsters_act(void) {
	int i;

	for (i = 1; i < cave_monster_max(cave); i++) {
		cave_monster(cave, i)->energy = z_info->move_energy;
	}
	process_monsters(0);
	reset_monsters();
}
