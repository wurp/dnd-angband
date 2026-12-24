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

static void carve(struct loc from, struct loc to) {
	struct loc grid;

	for (grid.y = from.y; grid.y <= to.y; grid.y++) {
		for (grid.x = from.x; grid.x <= to.x; grid.x++) {
			square_set_feat(cave, grid, FEAT_FLOOR);
		}
	}
}

/* Put the player somewhere, with no trail between there and the last place */
static void move_player(struct loc grid) {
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

static struct monster *add_monster(struct loc grid, const char *race) {
	struct monster *mon = t_add_monster(cave, grid, race);

	mon->m_timed[MON_TMD_SLEEP] = 0;
	mon->mspeed = 110;
	return mon;
}

/* Let every monster take exactly one turn */
static void monsters_act(void) {
	int i;

	for (i = 1; i < cave_monster_max(cave); i++) {
		cave_monster(cave, i)->energy = z_info->move_energy;
	}
	process_monsters(0);
	reset_monsters();
}

static void reset_level(void) {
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
	carve(room_tl, room_br);
	carve(corridor_start, corridor_bend);
	carve(corridor_bend, corridor_end);
	carve(cell_a, cell_a);
	carve(cell_b, cell_b);

	/* Tough enough to survive, but not to scare anything */
	player->mhp = player->chp = 5000;
	player->lev = 1;
	player->timed[TMD_COVERTRACKS] = 0;
	player->state.skills[SKILL_STEALTH] = 0;
	move_player(cell_a);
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
	orc = add_monster(loc(5, 6), "cave orc");
	ghost = add_monster(loc(7, 6), "poltergeist");

	/* Sealed away, and further off than the ghost can feel */
	eq(monster_best_sense(orc), SENSE_NONE);
	eq(monster_best_sense(ghost), SENSE_NONE);

	/* Inside the rock near the ghost */
	move_player(loc(7, 12));
	eq(monster_best_sense(orc), SENSE_NONE);
	eq(monster_best_sense(ghost), SENSE_LIFE);
	move_player(cell_a);

	/* A trail doesn't give away the player's position */
	cave->scent.grids[6][5] = 3;
	eq(monster_best_sense(orc), SENSE_SMELL);
	require(!monster_sense_locates(monster_best_sense(orc)));

	/* Round the corner */
	move_player(loc(22, 9));
	eq(monster_best_sense(orc), SENSE_HEARING);
	player->state.skills[SKILL_STEALTH] = 90;
	eq(monster_best_sense(orc), SENSE_NONE);

	move_player(loc(10, 6));
	eq(monster_best_sense(orc), SENSE_SIGHT);
	require(monster_sense_locates(SENSE_SIGHT));
	ok;
}

static int test_chase(void *state) {
	struct monster *orc;
	struct loc last = loc(12, 4);
	int i;

	reset_level();
	orc = add_monster(loc(4, 8), "cave orc");
	move_player(last);
	monster_update_memory(orc);
	require(loc_eq(orc->memory.grid, last));

	move_player(cell_b);
	for (i = 0; i < 8; i++) monsters_act();
	require(loc_eq(orc->grid, last));
	ok;
}

static int test_follow(void *state) {
	struct monster *orc;
	int i;

	/* The player is seen leaving down the corridor, which then bends */
	reset_level();
	player->state.skills[SKILL_STEALTH] = 90;
	orc = add_monster(loc(10, 6), "cave orc");
	move_player(loc(15, 6));
	monster_update_memory(orc);
	move_player(loc(16, 6));
	monster_update_memory(orc);
	require(loc_eq(orc->memory.heading, loc(1, 0)));

	move_player(cell_b);
	for (i = 0; i < 6 + 6 + 4; i++) monsters_act();
	eq(orc->memory.stage, PURSUIT_FOLLOW);
	eq(orc->grid.x, corridor_bend.x);
	require(orc->grid.y > corridor_bend.y);
	ok;
}

static int test_jump_hides_heading(void *state) {
	struct monster *orc;

	reset_level();
	orc = add_monster(loc(8, 6), "cave orc");
	move_player(loc(4, 4));
	monster_update_memory(orc);
	move_player(loc(5, 4));
	monster_update_memory(orc);
	require(!loc_is_zero(orc->memory.heading));
	move_player(loc(12, 8));
	monster_update_memory(orc);
	require(loc_is_zero(orc->memory.heading));
	ok;
}

static int test_search_then_give_up(void *state) {
	struct monster *orc;
	struct loc seen[256];
	int nseen = 0, turns = 0, i;

	reset_level();
	orc = add_monster(loc(8, 6), "cave orc");
	move_player(loc(9, 6));
	monster_update_memory(orc);
	move_player(cell_b);

	while (monster_remembers_player(orc)) {
		monsters_act();
		for (i = 0; i < nseen && !loc_eq(seen[i], orc->grid); i++) ;
		if (i == nseen) seen[nseen++] = orc->grid;
		require(++turns < 256);
	}
	require(turns >= 20);
	require(nseen >= 8);

	/* Back to being passive */
	{
		struct loc grid = orc->grid;
		for (i = 0; i < 10; i++) monsters_act();
		require(loc_eq(orc->grid, grid));
	}
	ok;
}

static int test_sleeper_stays_put(void *state) {
	struct monster *orc;

	reset_level();
	orc = add_monster(loc(8, 6), "cave orc");
	move_player(loc(9, 6));
	monster_update_memory(orc);
	move_player(cell_b);
	orc->m_timed[MON_TMD_SLEEP] = 500;
	monsters_act();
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
	carve(corridor_end, loc(30, corridor_end.y));
	carve(loc(30, 2), loc(32, 20));
	player->state.skills[SKILL_STEALTH] = 90;

	Rand_quick = true;
	Rand_value = 12345;
	mon = add_monster(loc(5, 6), race);
	mon->maxhp = 1000;
	mon->hp = 900;
	move_player(loc(9, 6));
	monster_update_memory(mon);
	move_player(hideout);
	Rand_value = 54321;
	for (i = 0; i < turns; i++) {
		if (afraid) mon->m_timed[MON_TMD_FEAR] = 100;
		monsters_act();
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
