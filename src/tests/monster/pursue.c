/* monster/pursue
 *
 * Tests for what monsters perceive of the player (mon-sense.c), and how they
 * hunt when they perceive nothing (mon-pursue.c)
 */

#include "cave.h"
#include "game-world.h"
#include "generate.h"
#include "init.h"
#include "mon-make.h"
#include "mon-move.h"
#include "mon-pursue.h"
#include "mon-sense.h"
#include "mon-timed.h"
#include "mon-util.h"
#include "player-birth.h"
#include "player-timed.h"
#include "player-util.h"
#include "test-utils.h"
#include "unit-test.h"

/* A room with a bent corridor leaving it, and two sealed cells */
static const struct loc room_tl = { 3, 3 }, room_br = { 13, 9 };
static const struct loc corridor_start = { 14, 6 };
static const struct loc corridor_bend = { 22, 6 };
static const struct loc corridor_end = { 22, 14 };
static const struct loc cell_a = { 3, 18 }, cell_b = { 40, 3 };

static void reset_level(void) {
	t_clear_level();
	t_carve(room_tl, room_br);
	t_carve(corridor_start, corridor_bend);
	t_carve(corridor_bend, corridor_end);
	t_carve(cell_a, cell_a);
	t_carve(cell_b, cell_b);

	/* Tough enough to survive, but not to scare anything */
	player->mhp = player->chp = 5000;
	player->lev = 1;
	player->timed[TMD_COVERTRACKS] = 0;
	player->state.skills[SKILL_STEALTH] = 0;
	t_move_player(cell_a);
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

static int test_senses(void *state) {
	struct monster *orc, *ghost;

	reset_level();
	orc = t_add_awake_monster(loc(5, 6), "cave orc");
	ghost = t_add_awake_monster(loc(7, 6), "poltergeist");

	/* Sealed away, and further off than the ghost can feel */
	eq(monster_best_sense(orc), SENSE_NONE);
	eq(monster_best_sense(ghost), SENSE_NONE);

	/* Inside the rock near the ghost */
	t_move_player(loc(7, 12));
	eq(monster_best_sense(orc), SENSE_NONE);
	eq(monster_best_sense(ghost), SENSE_LIFE);
	t_move_player(cell_a);

	/* A trail doesn't give away the player's position */
	cave->scent.grids[6][5] = 3;
	eq(monster_best_sense(orc), SENSE_SMELL);
	require(!monster_sense_locates(monster_best_sense(orc)));

	/* Round the corner */
	t_move_player(loc(22, 9));
	eq(monster_best_sense(orc), SENSE_HEARING);
	player->state.skills[SKILL_STEALTH] = 90;
	eq(monster_best_sense(orc), SENSE_NONE);

	t_move_player(loc(10, 6));
	eq(monster_best_sense(orc), SENSE_SIGHT);
	require(monster_sense_locates(SENSE_SIGHT));
	ok;
}

static int test_chase(void *state) {
	struct monster *orc;
	struct loc last = loc(12, 4);
	int i;

	reset_level();
	orc = t_add_awake_monster(loc(4, 8), "cave orc");
	t_move_player(last);
	monster_update_memory(orc);
	require(loc_eq(orc->memory.grid, last));

	t_move_player(cell_b);
	for (i = 0; i < 8; i++) t_monsters_act();
	require(loc_eq(orc->grid, last));
	ok;
}

static int test_follow(void *state) {
	struct monster *orc;
	int i;

	/* The player is seen leaving down the corridor, which then bends */
	reset_level();
	player->state.skills[SKILL_STEALTH] = 90;
	orc = t_add_awake_monster(loc(10, 6), "cave orc");
	t_move_player(loc(15, 6));
	monster_update_memory(orc);
	t_move_player(loc(16, 6));
	monster_update_memory(orc);
	require(loc_eq(orc->memory.heading, loc(1, 0)));

	t_move_player(cell_b);
	for (i = 0; i < 6 + 6 + 4; i++) t_monsters_act();
	eq(orc->memory.stage, PURSUIT_FOLLOW);
	eq(orc->grid.x, corridor_bend.x);
	require(orc->grid.y > corridor_bend.y);
	ok;
}

static int test_jump_hides_heading(void *state) {
	struct monster *orc;

	reset_level();
	orc = t_add_awake_monster(loc(8, 6), "cave orc");
	t_move_player(loc(4, 4));
	monster_update_memory(orc);
	t_move_player(loc(5, 4));
	monster_update_memory(orc);
	require(!loc_is_zero(orc->memory.heading));
	t_move_player(loc(12, 8));
	monster_update_memory(orc);
	require(loc_is_zero(orc->memory.heading));
	ok;
}

static int test_search_then_give_up(void *state) {
	struct monster *orc;
	struct loc seen[256];
	int nseen = 0, turns = 0, i;

	reset_level();
	orc = t_add_awake_monster(loc(8, 6), "cave orc");
	t_move_player(loc(9, 6));
	monster_update_memory(orc);
	t_move_player(cell_b);

	while (monster_remembers_player(orc)) {
		t_monsters_act();
		for (i = 0; i < nseen && !loc_eq(seen[i], orc->grid); i++) ;
		if (i == nseen) seen[nseen++] = orc->grid;
		require(++turns < 256);
	}
	require(turns >= 20);
	require(nseen >= 8);

	/* Back to being passive */
	{
		struct loc grid = orc->grid;
		for (i = 0; i < 10; i++) t_monsters_act();
		require(loc_eq(orc->grid, grid));
	}
	ok;
}

static int test_sleeper_stays_put(void *state) {
	struct monster *orc;

	reset_level();
	orc = t_add_awake_monster(loc(8, 6), "cave orc");
	t_move_player(loc(9, 6));
	monster_update_memory(orc);
	t_move_player(cell_b);
	orc->m_timed[MON_TMD_SLEEP] = 500;
	t_monsters_act();
	eq(orc->m_timed[MON_TMD_SLEEP], 500);
	require(loc_eq(orc->grid, loc(8, 6)));
	ok;
}

/* Longer than it takes to give up, but not to stumble on the player */
#define HUNT_TURNS 45

/*
 * Lose the player, who goes to the given hiding place, and record what the
 * monster does.
 */
static void record_hunt(const char *race, bool afraid, struct loc hideout,
		struct loc *track, int turns) {
	struct monster *mon;
	int i;

	reset_level();

	/* Pillars to cower behind, and more places to go */
	square_set_feat(cave, loc(7, 5), FEAT_GRANITE);
	square_set_feat(cave, loc(7, 7), FEAT_GRANITE);
	t_carve(corridor_end, loc(30, corridor_end.y));
	t_carve(loc(30, 2), loc(32, 20));
	player->state.skills[SKILL_STEALTH] = 90;

	Rand_quick = true;
	Rand_value = 12345;
	mon = t_add_awake_monster(loc(5, 6), race);
	mon->maxhp = 1000;
	mon->hp = 900;
	t_move_player(loc(9, 6));
	monster_update_memory(mon);
	t_move_player(hideout);
	Rand_value = 54321;
	for (i = 0; i < turns; i++) {
		if (afraid) mon->m_timed[MON_TMD_FEAR] = 100;
		t_monsters_act();
		track[i] = mon->grid;
	}
	Rand_quick = false;
}

/* Where the player really is must make no difference to a monster out of range */
static int test_not_clairvoyant(void *state) {
	const char *races[] = { "cave orc", "wolf", "poltergeist" };
	const struct loc far_a = { 31, 2 }, far_b = { 31, 20 };
	struct loc track_a[HUNT_TURNS], track_b[HUNT_TURNS];
	size_t r;
	int afraid, i;

	for (r = 0; r < N_ELEMENTS(races); r++) {
		for (afraid = 0; afraid < 2; afraid++) {
			record_hunt(races[r], afraid, far_a, track_a, HUNT_TURNS);
			record_hunt(races[r], afraid, far_b, track_b, HUNT_TURNS);
			for (i = 0; i < HUNT_TURNS; i++) {
				require(loc_eq(track_a[i], track_b[i]));
			}
		}
	}
	ok;
}

const char *suite_name = "monster/pursue";
struct test tests[] = {
	{ "senses", test_senses },
	{ "chase", test_chase },
	{ "follow", test_follow },
	{ "jump hides heading", test_jump_hides_heading },
	{ "search then give up", test_search_then_give_up },
	{ "sleeper stays put", test_sleeper_stays_put },
	{ "not clairvoyant", test_not_clairvoyant },
	{ NULL, NULL }
};
