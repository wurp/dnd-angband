/* effects/names-vessels
 *
 * Tests for possessing monsters (magic-jar.c) and for the true names of
 * uniques (true-name.c)
 */

#include "cave.h"
#include "cmds.h"
#include "effects.h"
#include "game-world.h"
#include "generate.h"
#include "init.h"
#include "magic-jar.h"
#include "mon-make.h"
#include "mon-predicate.h"
#include "mon-sense.h"
#include "mon-timed.h"
#include "mon-util.h"
#include "player-attack.h"
#include "player-birth.h"
#include "player-calcs.h"
#include "player-timed.h"
#include "player-util.h"
#include "source.h"
#include "target.h"
#include "test-utils.h"
#include "true-name.h"
#include "unit-test.h"

static const struct loc room_tl = { 5, 5 }, room_br = { 35, 15 };
static const struct loc start = { 8, 10 }, there = { 20, 10 };

static void reset_level(void) {
	jar_abandon_host(player);
	t_clear_level();
	t_carve(room_tl, room_br);
	player->mhp = player->chp = 30000;
	player->lev = 50;
	player->timed[TMD_COMMAND] = 0;
	t_move_player(start);
}

static struct monster *add_target(struct loc grid, const char *race) {
	struct monster *mon = t_add_awake_monster(grid, race);

	mflag_on(mon->mflag, MFLAG_VISIBLE);
	target_set_monster(mon);
	return mon;
}

static void cast(int effect) {
	bool ident = false;

	effect_simple(effect, source_player(), "10", 0, 0, 0, 0, 0, &ident);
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

static int test_who_can_be_possessed(void *state) {
	reset_level();
	require(!monster_is_possessable(t_add_awake_monster(loc(20, 6),
		"Fang, Farmer Maggot's Dog")));
	require(!monster_is_possessable(t_add_awake_monster(loc(20, 7),
		"poltergeist")));
	require(!monster_is_possessable(t_add_awake_monster(loc(20, 8),
		"floating eye")));
	require(monster_is_possessable(t_add_awake_monster(loc(20, 9),
		"cave orc")));
	ok;
}

static int test_possess_and_return(void *state) {
	struct monster *mon;

	reset_level();
	mon = add_target(there, "wolf");
	mon->hp = 20;
	mon->maxhp = 25;
	jar_possess(player, mon);
	require(player_is_possessing(player));
	require(player_is_shapechanged(player));
	require(loc_eq(player->grid, there));
	eq(square(cave, start)->mon, 0);
	eq(player->state.speed, lookup_monster("wolf")->speed);
	eq(player->state.ac, lookup_monster("wolf")->ac);

	/* The wolf comes off worse, but survives */
	take_hit(player, 5, "a test");
	eq(player->chp, 30000);
	player_resume_normal_shape(player);
	require(!player_is_possessing(player));
	require(!player_is_shapechanged(player));
	require(loc_eq(player->grid, start));
	mon = square_monster(cave, there);
	notnull(mon);
	eq(mon->hp, 15);
	require(monster_quarrels(mon));
	ok;
}

static int test_host_dies(void *state) {
	reset_level();
	jar_possess(player, add_target(there, "cave orc"));
	take_hit(player, 10000, "a test");
	require(!player->is_dead);
	require(player_is_possessing(player));
	take_hit(player, 10000, "a test");
	jar_settle(player);
	require(!player_is_possessing(player));
	require(loc_eq(player->grid, start));
	eq(player->chp, 30000);
	null(square_monster(cave, there));
	ok;
}

static int test_disguise(void *state) {
	struct monster *orc;
	int i, hp;

	reset_level();
	jar_possess(player, add_target(there, "cave orc"));
	orc = t_add_awake_monster(loc(21, 10), "cave orc");
	orc->hp = orc->maxhp = 5000;
	update_view(cave, player);
	eq(monster_best_sense(orc), SENSE_NONE);
	hp = player->jar.hp;
	for (i = 0; i < 30; i++) t_monsters_act();
	eq(player->jar.hp, hp);

	/* It's no use after attacking someone, who fights the host if the player
	 * isn't too daunting */
	player->jar.hp = 5000;
	player->lev = 1;
	py_attack(player, orc->grid);
	require(!player_is_disguised(player));
	require(monster_best_sense(orc) != SENSE_NONE);
	for (i = 0; i < 100; i++) t_monsters_act();
	require(player->jar.hp < 5000);
	eq(player->chp, 30000);
	ok;
}

static int test_fights_as_host(void *state) {
	struct monster *orc;
	int i;

	reset_level();
	jar_possess(player, add_target(there, "wolf"));
	orc = t_add_awake_monster(loc(21, 10), "cave orc");
	orc->hp = orc->maxhp = 5000;
	for (i = 0; i < 50; i++) py_attack(player, orc->grid);
	require(orc->hp < 5000);
	ok;
}

static int test_new_level(void *state) {
	reset_level();
	jar_possess(player, add_target(there, "wolf"));
	player->max_depth = player->depth = 1;
	prepare_next_level(player);
	on_new_level();
	require(!player_is_possessing(player));
	require(!player_is_shapechanged(player));
	ok;
}

static int test_true_name(void *state) {
	struct monster *mon;

	reset_level();
	mon = add_target(there, "Grip, Farmer Maggot's Dog");
	eq(true_name_check(mon), TRUE_NAME_UNKNOWN);
	cast(EF_TRUE_NAME);
	eq(true_name_check(mon), TRUE_NAME_KNOWN);
	eq(player->timed[TMD_COMMAND], 0);

	true_name_speak(mon, 10);
	eq(true_name_check(mon), TRUE_NAME_SPENT);
	eq(player->timed[TMD_COMMAND], 10);
	ptreq(get_commanded_monster(), mon);
	require(monster_bears_grudge(mon));

	/* Never again */
	mon_clear_timed(mon, MON_TMD_COMMAND, 0);
	player->timed[TMD_COMMAND] = 0;
	cast(EF_TRUE_NAME);
	eq(player->timed[TMD_COMMAND], 0);
	eq(true_name_check(mon), TRUE_NAME_SPENT);
	ok;
}

static int test_no_true_name(void *state) {
	struct monster *mon;

	reset_level();
	mon = add_target(there, "wolf");
	cast(EF_TRUE_NAME);
	eq(true_name_check(mon), TRUE_NAME_UNKNOWN);
	ok;
}

const char *suite_name = "effects/names-vessels";
struct test tests[] = {
	{ "who can be possessed", test_who_can_be_possessed },
	{ "possess and return", test_possess_and_return },
	{ "host dies", test_host_dies },
	{ "disguise", test_disguise },
	{ "fights as host", test_fights_as_host },
	{ "new level", test_new_level },
	{ "true name", test_true_name },
	{ "no true name", test_no_true_name },
	{ NULL, NULL }
};
