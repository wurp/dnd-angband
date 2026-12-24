/* monster/tactics
 *
 * Tests for how monsters position themselves in a fight (mon-tactics.c)
 */

#include "cave.h"
#include "game-world.h"
#include "generate.h"
#include "init.h"
#include "mon-group.h"
#include "mon-make.h"
#include "mon-predicate.h"
#include "mon-util.h"
#include "player-birth.h"
#include "player-timed.h"
#include "project.h"
#include "test-utils.h"
#include "unit-test.h"

/* A big room, with a dead-end corridor leaving it to the west */
static const struct loc room_tl = { 20, 3 }, room_br = { 40, 17 };
static const struct loc centre = { 30, 10 };
static const struct loc corridor_start = { 10, 10 }, corridor_end = { 19, 10 };

static void reset_level(struct loc player_grid) {
	t_clear_level();
	t_carve(room_tl, room_br);
	t_carve(corridor_start, corridor_end);
	player->mhp = player->chp = 30000;
	player->lev = 1;
	player->timed[TMD_COVERTRACKS] = 0;
	player->timed[TMD_TAUNT] = 0;
	player->state.skills[SKILL_STEALTH] = 0;
	t_move_player(player_grid);
}

int setup_tests(void **state) {
	set_file_paths();
	init_angband();
#ifdef UNIX
	create_needed_dirs();
#endif
	if (!player_make_simple(NULL, NULL, "Tester")) {
		cleanup_angband();
		return 1;
	}
	prepare_next_level(player);
	on_new_level();
	return 0;
}

int teardown_tests(void *state) {
	wipe_mon_list(cave, player);
	cleanup_angband();
	return 0;
}

/* Line up a pack, all in one group, going west from the given grid */
static void add_pack(const char *race, struct loc grid, int count,
		struct monster **pack) {
	int i;

	pack[0] = t_add_awake_monster(grid, race);
	for (i = 1; i < count; i++) {
		struct monster_group_info info = {
			pack[0]->group_info[PRIMARY_GROUP].index, MON_GROUP_MEMBER
		};
		bool placed;

		grid.x--;
		placed = place_new_monster(cave, grid, lookup_monster(race), false,
			false, info, ORIGIN_DROP);
		assert(placed);
		pack[i] = square_monster(cave, grid);
		pack[i]->mspeed = 110;
		pack[i]->hp = pack[i]->maxhp = 1000;
	}
}

static int count_adjacent(struct monster **pack, int count) {
	int i, adjacent = 0;

	for (i = 0; i < count; i++) {
		if (distance(pack[i]->grid, player->grid) == 1) adjacent++;
	}
	return adjacent;
}

/* Get the widest gap, in eighths of a turn, between those next to the player */
static int widest_gap(struct monster **pack, int count) {
	bool taken[8] = { false };
	int side, i, gap = 0, widest = 0;

	for (i = 0; i < count; i++) {
		struct loc offset = loc_diff(pack[i]->grid, player->grid);

		for (side = 0; side < 8; side++) {
			if (loc_eq(clockwise_grid[side], offset)) taken[side] = true;
		}
	}
	for (i = 0; i < 16; i++) {
		gap++;
		if (taken[i % 8]) {
			widest = MAX(widest, gap);
			gap = 0;
		}
	}
	return widest;
}

static int test_pack_surrounds(void *state) {
	const char *races[] = { "cave orc", "wolf" };
	size_t r;

	for (r = 0; r < N_ELEMENTS(races); r++) {
		struct monster *pack[4];
		int i;

		reset_level(centre);
		add_pack(races[r], loc(25, 10), 4, pack);

		/* Wolves are erratic, so may take a while to all be in place */
		for (i = 0; count_adjacent(pack, 4) < 4 ||
				widest_gap(pack, 4) > 4; i++) {
			t_monsters_act();
			require(i < 100);
		}
	}
	ok;
}

/* A crowd fills every side, and those left over don't mind */
static int test_crowd(void *state) {
	struct monster *pack[5], *more[5];
	int i;

	reset_level(centre);
	add_pack("cave orc", loc(25, 10), 5, pack);
	add_pack("cave orc", loc(25, 12), 5, more);
	for (i = 0; count_adjacent(pack, 5) + count_adjacent(more, 5) < 8; i++) {
		t_monsters_act();
		require(i < 100);
	}
	ok;
}

/* Keeping to a corridor still means facing one at a time */
static int test_corridor_is_safe(void *state) {
	struct monster *pack[4];
	int i;

	reset_level(corridor_start);
	add_pack("cave orc", loc(16, 10), 4, pack);
	for (i = 0; i < 25; i++) {
		t_monsters_act();
		require(count_adjacent(pack, 4) <= 1);
	}
	eq(count_adjacent(pack, 4), 1);
	ok;
}

static int test_archer_keeps_distance(void *state) {
	struct monster *archer;
	int i;

	/* Comes close enough, and no closer */
	reset_level(centre);
	archer = t_add_awake_monster(loc(21, 10), "kobold archer");
	for (i = 0; i < 30; i++) {
		t_monsters_act();
		require(distance(archer->grid, centre) >= 4);
	}
	require(distance(archer->grid, centre) <= 6);
	require(projectable(cave, archer->grid, centre, PROJECT_SHORT));

	/* Backs off when approached */
	t_move_player(loc(archer->grid.x + 2, archer->grid.y));
	for (i = 0; i < 15; i++) t_monsters_act();
	require(distance(archer->grid, player->grid) >= 4 ||
		archer->grid.x == room_tl.x);
	ok;
}

static int test_cornered_archer_fights(void *state) {
	struct monster *archer;
	int i, hp;

	reset_level(loc(corridor_start.x + 1, corridor_start.y));
	archer = t_add_awake_monster(corridor_start, "kobold archer");
	archer->race->freq_innate = 26;
	for (i = 0; i < 10; i++) t_monsters_act();
	require(loc_eq(archer->grid, corridor_start));
	hp = player->chp;
	for (i = 0; i < 50; i++) t_monsters_act();
	require(player->chp < hp);
	archer->race->freq_innate = 50;
	ok;
}

static int test_archer_comes_looking(void *state) {
	struct monster *archer;
	int i;

	/* Out of the line of fire, so it has to come round the corner */
	reset_level(loc(21, 16));
	archer = t_add_awake_monster(loc(13, 10), "kobold archer");
	for (i = 0; i < 20; i++) t_monsters_act();
	require(projectable(cave, archer->grid, player->grid, PROJECT_SHORT));
	ok;
}

static int test_archer_shoots_past_friends(void *state) {
	struct monster *archer, *friend;

	reset_level(centre);
	friend = t_add_awake_monster(loc(27, 10), "large kobold");
	archer = t_add_awake_monster(loc(25, 10), "kobold archer");
	friend->m_timed[MON_TMD_HOLD] = 100;
	archer->race->freq_innate = 26;
	require(!projectable(cave, archer->grid, centre, PROJECT_STOP));
	t_monsters_act();
	t_monsters_act();
	archer->race->freq_innate = 50;
	require(projectable(cave, archer->grid, centre, PROJECT_STOP));
	ok;
}

const char *suite_name = "monster/tactics";
struct test tests[] = {
	{ "pack surrounds", test_pack_surrounds },
	{ "crowd", test_crowd },
	{ "corridor is safe", test_corridor_is_safe },
	{ "archer keeps distance", test_archer_keeps_distance },
	{ "cornered archer fights", test_cornered_archer_fights },
	{ "archer comes looking", test_archer_comes_looking },
	{ "archer shoots past friends", test_archer_shoots_past_friends },
	{ NULL, NULL }
};
