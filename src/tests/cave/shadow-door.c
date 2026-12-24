/* cave/shadow-door
 *
 * Tests for linking doors (borrowed-door.c), and for changing places with a
 * monster which others then mistake for the player (mon-ally.c)
 */

#include "borrowed-door.h"
#include "cave.h"
#include "cmds.h"
#include "effects.h"
#include "game-world.h"
#include "generate.h"
#include "init.h"
#include "mon-ally.h"
#include "mon-make.h"
#include "mon-predicate.h"
#include "mon-timed.h"
#include "mon-util.h"
#include "player-birth.h"
#include "player-calcs.h"
#include "source.h"
#include "target.h"
#include "test-utils.h"
#include "trap.h"
#include "unit-test.h"

/* Two rooms with nothing but rock between them, each with a door */
static const struct loc left_tl = { 5, 5 }, left_br = { 15, 15 };
static const struct loc right_tl = { 40, 5 }, right_br = { 50, 15 };
static const struct loc left_door = { 16, 10 }, right_door = { 39, 10 };
static const struct loc third_door = { 10, 4 };

static void reset_level(void) {
	t_clear_level();
	t_carve(left_tl, left_br);
	t_carve(right_tl, right_br);
	square_set_feat(cave, left_door, FEAT_OPEN);
	square_set_feat(cave, right_door, FEAT_CLOSED);
	square_set_feat(cave, third_door, FEAT_CLOSED);
	player->mhp = player->chp = 30000;
	player->lev = 30;
	t_move_player(loc(15, 10));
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

static int test_borrow(void *state) {
	reset_level();
	eq(door_borrow(cave, loc(10, 10)), BORROW_NO_DOOR);
	eq(door_borrow(cave, left_door), BORROW_FIRST);
	eq(door_borrow(cave, left_door), BORROW_ALREADY);
	require(loc_eq(door_pass_through(cave, left_door), left_door));
	eq(door_borrow(cave, right_door), BORROW_LINKED);

	/* A third starts again */
	eq(door_borrow(cave, third_door), BORROW_FIRST);
	require(!square_trap_flag(cave, left_door, TRF_DOOR));
	require(!square_trap_flag(cave, right_door, TRF_DOOR));
	ok;
}

static int test_lasts_as_long_as_door(void *state) {
	reset_level();
	t_move_player(loc(41, 10));
	square_memorize(cave, right_door);
	door_borrow(cave, right_door);
	square_set_door_lock(cave, right_door, 5);
	square_open_door(cave, right_door);
	require(square_trap_flag(cave, right_door, TRF_DOOR));
	square_close_door(cave, right_door);
	require(square_trap_flag(cave, right_door, TRF_DOOR));
	require(square_trap_flag(player->cave, right_door, TRF_DOOR));
	square_smash_door(cave, right_door);
	require(!square_trap_flag(cave, right_door, TRF_DOOR));
	ok;
}

static int test_player_passes(void *state) {
	struct monster *mon;

	reset_level();
	door_borrow(cave, left_door);
	door_borrow(cave, right_door);
	move_player(6, true);
	require(loc_eq(player->grid, right_door));
	require(square_isopendoor(cave, right_door));

	/* And back */
	move_player(6, true);
	move_player(4, true);
	require(loc_eq(player->grid, left_door));

	/* It's just a door if there's somebody on the other side */
	move_player(4, true);
	mon = t_add_awake_monster(right_door, "wolf");
	notnull(mon);
	move_player(6, true);
	require(loc_eq(player->grid, left_door));
	ok;
}

static int test_monster_passes(void *state) {
	struct monster *mon;
	int i;

	reset_level();
	door_borrow(cave, left_door);
	door_borrow(cave, right_door);
	t_carve(loc(17, 10), loc(18, 10));
	t_move_player(loc(18, 10));
	mon = t_add_awake_monster(loc(14, 10), "cave orc");
	for (i = 0; i < 10 && mon->grid.x < 30; i++) t_monsters_act();
	require(mon->grid.x >= 39);
	ok;
}

static int test_borrow_effect(void *state) {
	bool ident = false;

	reset_level();
	t_move_player(loc(12, 10));
	square_memorize(cave, left_door);
	update_view(cave, player);

	/* Nothing to the left */
	target_set_location(10, 6);
	effect_simple(EF_BORROW_DOOR, source_player(), "0", 0, 0, 0, 0,
		0, &ident);
	require(!square_trap_flag(cave, left_door, TRF_DOOR));
	target_set_location(10, 14);
	effect_simple(EF_BORROW_DOOR, source_player(), "0", 0, 0, 0, 0,
		0, &ident);
	require(square_trap_flag(cave, left_door, TRF_DOOR));
	ok;
}

static struct monster *add_tough(struct loc grid, const char *race) {
	struct monster *mon = t_add_awake_monster(grid, race);

	mon->hp = mon->maxhp = 5000;
	return mon;
}

static int test_swap(void *state) {
	struct monster *mon, *other, *third;
	struct loc start = loc(6, 10), end = loc(12, 10);
	bool ident = false;
	int i;

	reset_level();
	t_move_player(start);
	mon = add_tough(end, "cave orc");
	other = add_tough(loc(13, 11), "cave orc");
	third = add_tough(loc(7, 14), "wolf");
	mflag_on(mon->mflag, MFLAG_VISIBLE);
	require(target_set_monster(mon));

	effect_simple(EF_SWAP_SHADOWS, source_player(), "20", 0, 0, 0, 0,
		0, &ident);
	require(loc_eq(player->grid, end));
	require(loc_eq(mon->grid, start));
	require(monster_is_mistaken(mon));
	require(monster_quarrels(mon));
	require(monster_ignores_player(other));
	require(!monster_ignores_player(mon));

	/* The others leave the player alone, and go for the monster */
	mon->m_timed[MON_TMD_HOLD] = 50;
	for (i = 0; i < 15; i++) {
		mon->m_timed[MON_TMD_MISTAKEN] = 20;
		mon->m_timed[MON_TMD_HOLD] = 50;
		t_monsters_act();
	}
	eq(player->chp, 30000);
	require(mon->hp < 5000);
	eq(distance(other->grid, mon->grid), 1);

	/* It fights back */
	for (i = 0; i < 15; i++) {
		mon->m_timed[MON_TMD_HOLD] = 0;
		mon->m_timed[MON_TMD_MISTAKEN] = 20;
		t_monsters_act();
	}
	require(other->hp < 5000 || third->hp < 5000);

	/* Then they come to their senses */
	mon_clear_timed(mon, MON_TMD_MISTAKEN, MON_TMD_FLG_NOMESSAGE);
	require(!monster_ignores_player(other));
	other->m_timed[MON_TMD_FEAR] = other->m_timed[MON_TMD_HOLD] = 0;
	other->m_timed[MON_TMD_STUN] = 0;
	t_monsters_act();
	eq(other->target.midx, 0);
	ok;
}

static int test_swap_needs_target(void *state) {
	bool ident = false;

	reset_level();
	target_set_monster(NULL);
	effect_simple(EF_SWAP_SHADOWS, source_player(), "5", 0, 0, 0, 0,
		0, &ident);
	require(loc_eq(player->grid, loc(15, 10)));
	ok;
}

const char *suite_name = "cave/shadow-door";
struct test tests[] = {
	{ "borrow", test_borrow },
	{ "lasts as long as door", test_lasts_as_long_as_door },
	{ "player passes", test_player_passes },
	{ "monster passes", test_monster_passes },
	{ "borrow effect", test_borrow_effect },
	{ "swap", test_swap },
	{ "swap needs target", test_swap_needs_target },
	{ NULL, NULL }
};
