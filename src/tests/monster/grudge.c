/* monster/grudge
 *
 * Tests for uniques who retreat and come back (mon-grudge.c)
 */

#include "cave.h"
#include "game-world.h"
#include "generate.h"
#include "init.h"
#include "mon-grudge.h"
#include "mon-make.h"
#include "mon-predicate.h"
#include "mon-pursue.h"
#include "mon-sense.h"
#include "mon-util.h"
#include "player-birth.h"
#include "player-timed.h"
#include "savefile.h"
#include "test-utils.h"
#include "unit-test.h"

#define UNIQUE "Bullroarer the Hobbit"

/* Two rooms joined by a long corridor */
static const struct loc west_tl = { 3, 3 }, west_br = { 13, 13 };
static const struct loc corridor_start = { 14, 8 }, corridor_end = { 49, 8 };
static const struct loc east_tl = { 50, 3 }, east_br = { 60, 13 };

static void reset_level(void) {
	int i;

	for (i = 1; i < z_info->r_max; i++) r_info[i].grudge = 0;
	t_clear_level();
	t_carve(west_tl, west_br);
	t_carve(corridor_start, corridor_end);
	t_carve(east_tl, east_br);
	player->mhp = player->chp = 30000;
	player->lev = 1;
	player->timed[TMD_COVERTRACKS] = 0;
	player->state.skills[SKILL_STEALTH] = 0;
	t_move_player(loc(5, 8));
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

/* Wound a monster, leaving it with a percentage of its health */
static void wound(struct monster *mon, int percent) {
	bool fear = false;

	mon_take_hit(mon, player, mon->hp - mon->maxhp * percent / 100, &fear, "");
	mon->m_timed[MON_TMD_FEAR] = 0;
}

static struct monster *add_tough(struct loc grid, const char *race) {
	struct monster *mon = t_add_awake_monster(grid, race);

	mon->hp = mon->maxhp = 1000;
	return mon;
}

static int test_who_retreats(void *state) {
	struct monster *mon;

	/* A unique retreats when badly wounded, not before */
	reset_level();
	mon = add_tough(loc(8, 8), UNIQUE);
	wound(mon, 50);
	require(!monster_is_retreating(mon));
	require(!monster_bears_grudge(mon));
	wound(mon, 20);
	require(monster_is_retreating(mon));
	eq(mon->race->grudge, 1);
	wound(mon, 15);
	eq(mon->race->grudge, 1);

	/* Eventually it has had enough of running */
	reset_level();
	mon = add_tough(loc(8, 8), UNIQUE);
	mon->race->grudge = 3;
	wound(mon, 20);
	require(!monster_is_retreating(mon));

	/* Nor do ordinary monsters or the fearless */
	reset_level();
	mon = add_tough(loc(8, 8), "cave orc");
	wound(mon, 20);
	require(!monster_is_retreating(mon));
	mon = add_tough(loc(8, 9), "Huan, Wolfhound of the Valar");
	wound(mon, 20);
	require(!monster_is_retreating(mon));
	ok;
}

static int test_retreat_and_return(void *state) {
	struct monster *mon;
	int turns;

	reset_level();
	mon = add_tough(loc(8, 8), UNIQUE);
	wound(mon, 20);

	/* Gets clean away */
	for (turns = 0; !monster_is_tending_wounds(mon); turns++) {
		t_monsters_act();
		require(turns < 100);
	}
	require(!square_isview(cave, mon->grid));

	/* Stays there to rest */
	for (turns = 0; turns < 20; turns++) t_monsters_act();
	require(monster_is_tending_wounds(mon));
	{
		struct loc grid = mon->grid;
		t_monsters_act();
		require(loc_eq(mon->grid, grid));
	}

	/* Comes back for the player once recovered */
	mon->hp = mon->maxhp * 3 / 4;
	t_monsters_act();
	require(!monster_is_retreating(mon));
	for (turns = 0; distance(mon->grid, player->grid) > 1; turns++) {
		t_monsters_act();
		require(turns < 100);
	}
	require(!mflag_has(mon->mflag, MFLAG_RETURNING));
	ok;
}

/* A returning enemy is awake and searches, but doesn't know where to look */
static int test_prowls(void *state) {
	struct monster *mon;
	struct loc track[2][60];
	int run, i, moved = 0;

	for (run = 0; run < 2; run++) {
		struct monster_group_info info = { 0, 0 };
		struct monster_race *race = lookup_monster(UNIQUE);
		bool placed;

		reset_level();
		t_carve(loc(63, 3), loc(63, 3));
		t_carve(loc(63, 18), loc(63, 18));
		t_move_player(run ? loc(63, 3) : loc(63, 18));
		race->grudge = 1;
		Rand_quick = true;
		Rand_value = 12345;
		placed = place_new_monster(cave, loc(8, 8), race, true, false, info,
			ORIGIN_DROP);
		require(placed);
		mon = square_monster(cave, loc(8, 8));
		eq(mon->m_timed[MON_TMD_SLEEP], 0);
		require(mflag_has(mon->mflag, MFLAG_RETURNING));
		mon->mspeed = 110;
		for (i = 0; i < 60; i++) {
			t_monsters_act();
			track[run][i] = mon->grid;
		}
		Rand_quick = false;
	}
	for (i = 0; i < 60; i++) {
		require(loc_eq(track[0][i], track[1][i]));
		if (i && !loc_eq(track[0][i], track[0][i - 1])) moved++;
	}
	require(moved > 20);
	ok;
}

static int test_stalks_player(void *state) {
	struct monster_race *race = lookup_monster(UNIQUE);
	int old_depth = cave->depth, i;

	reset_level();
	cave->depth = 5;
	for (i = 0; i < 50; i++) grudge_stalk_level(cave, player);
	eq(race->cur_num, 0);

	race->grudge = 1;
	for (i = 0; i < 50; i++) grudge_stalk_level(cave, player);
	eq(race->cur_num, 1);
	for (i = 1; i < cave_monster_max(cave); i++) {
		struct monster *mon = cave_monster(cave, i);
		if (mon->race != race) continue;
		require(distance(mon->grid, player->grid) > z_info->max_sight);
	}

	/* Not in town, nor far too deep, nor once dead */
	reset_level();
	race->grudge = 1;
	cave->depth = 0;
	for (i = 0; i < 50; i++) grudge_stalk_level(cave, player);
	cave->depth = 40;
	for (i = 0; i < 50; i++) grudge_stalk_level(cave, player);
	cave->depth = 5;
	race->max_num = 0;
	for (i = 0; i < 50; i++) grudge_stalk_level(cave, player);
	eq(race->cur_num, 0);
	race->max_num = 1;
	cave->depth = old_depth;
	ok;
}

static int test_saved(void *state) {
	reset_level();
	lookup_monster(UNIQUE)->grudge = 2;
	require(savefile_save("GrudgeTest"));
	lookup_monster(UNIQUE)->grudge = 0;

	/* Start afresh, as when loading a game */
	play_again = true;
	wipe_mon_list(cave, player);
	cleanup_angband();
	chunk_list_max = 0;
	init_angband();
	play_again = false;

	require(savefile_load("GrudgeTest", false));
	file_delete("GrudgeTest");
	eq(lookup_monster(UNIQUE)->grudge, 2);
	eq(lookup_monster("Grip, Farmer Maggot's Dog")->grudge, 0);
	ok;
}

const char *suite_name = "monster/grudge";
struct test tests[] = {
	{ "who retreats", test_who_retreats },
	{ "retreat and return", test_retreat_and_return },
	{ "prowls", test_prowls },
	{ "stalks player", test_stalks_player },
	{ "saved", test_saved },
	{ NULL, NULL }
};
