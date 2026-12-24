/* monster/charm
 *
 * Tests for charming monsters (mon-charm.c), how they behave (mon-ally.c) and
 * how they follow the player between levels (mon-follow.c); also for the
 * player's stone skin
 */

#include "cave.h"
#include "effects.h"
#include "game-world.h"
#include "generate.h"
#include "init.h"
#include "mon-ally.h"
#include "mon-attack.h"
#include "mon-charm.h"
#include "mon-make.h"
#include "mon-predicate.h"
#include "mon-timed.h"
#include "mon-util.h"
#include "player-birth.h"
#include "player-timed.h"
#include "player-util.h"
#include "project.h"
#include "source.h"
#include "test-utils.h"
#include "unit-test.h"

static const struct loc room_tl = { 20, 3 }, room_br = { 40, 17 };
static const struct loc centre = { 30, 10 };

static void reset_level(void) {
	t_clear_level();
	t_carve(room_tl, room_br);
	player->mhp = player->chp = 30000;
	player->lev = 30;
	player->timed[TMD_STONEWARD] = 0;
	t_move_player(centre);
}

static struct monster *add_charmed(struct loc grid, const char *race) {
	struct monster *mon = t_add_awake_monster(grid, race);
	int tries = 1000;

	while (monster_try_charm(mon, 50) == CHARM_RESISTED && tries) tries--;
	assert(monster_is_charmed(mon));
	mon->hp = mon->maxhp = 1000;
	return mon;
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

static int test_who_can_be_charmed(void *state) {
	const char *immune[] = { "Fang, Farmer Maggot's Dog", "poltergeist" };
	struct monster *mon;

	reset_level();
	mon = t_add_awake_monster(loc(25, 10), immune[0]);
	eq(monster_try_charm(mon, 50), CHARM_UNAFFECTED);
	mon = t_add_awake_monster(loc(25, 12), immune[1]);
	eq(monster_try_charm(mon, 50), CHARM_UNAFFECTED);

	/* Only people can be affected by the weaker charm */
	mon = t_add_awake_monster(loc(25, 14), "wolf");
	require(!rf_has(mon->race->flags, RF_PERSON));
	mon = t_add_awake_monster(loc(25, 15), "cave orc");
	require(rf_has(mon->race->flags, RF_PERSON));

	/* There's a limit to how many */
	reset_level();
	player->lev = 6;
	add_charmed(loc(25, 10), "cave orc");
	mon = t_add_awake_monster(loc(25, 12), "cave orc");
	eq(monster_try_charm(mon, 50), CHARM_TOO_MANY);
	ok;
}

static int test_follows_peacefully(void *state) {
	struct monster *ally, *other;
	int i, hp;

	reset_level();
	ally = add_charmed(loc(22, 5), "cave orc");
	other = t_add_awake_monster(loc(38, 15), "wolf");
	other->m_timed[MON_TMD_HOLD] = 50;
	hp = other->hp = other->maxhp = 500;
	for (i = 0; i < 30; i++) {
		ally->m_timed[MON_TMD_CHARM] = 5000;
		other->m_timed[MON_TMD_HOLD] = 50;
		t_monsters_act();
	}
	require(distance(ally->grid, player->grid) <= 2);
	eq(player->chp, 30000);
	eq(other->hp, hp);

	/* It leaves the wolf alone even when next to it */
	t_move_player(loc(37, 14));
	for (i = 0; i < 30; i++) {
		ally->m_timed[MON_TMD_CHARM] = 5000;
		other->m_timed[MON_TMD_HOLD] = 50;
		t_monsters_act();
	}
	eq(other->hp, hp);
	ok;
}

static int test_leaves_scene(void *state) {
	struct monster *ally;
	int i;

	reset_level();
	ally = t_add_awake_monster(loc(22, 5), "cave orc");
	ally->part.role = SCENE_GUEST;
	for (i = 0; i < 1000 && !monster_is_charmed(ally); i++) {
		(void) monster_try_charm(ally, 50);
	}
	require(monster_is_charmed(ally));
	eq(ally->part.role, SCENE_NONE);
	for (i = 0; i < 30; i++) {
		ally->m_timed[MON_TMD_CHARM] = 5000;
		t_monsters_act();
	}
	require(distance(ally->grid, player->grid) <= 2);
	ok;
}

static int test_joins_fight(void *state) {
	struct monster *ally, *enemy, *bystander;
	int i;

	reset_level();
	ally = add_charmed(loc(29, 9), "cave orc");
	enemy = t_add_awake_monster(loc(35, 10), "wolf");
	bystander = t_add_awake_monster(loc(35, 14), "wolf");
	enemy->hp = enemy->maxhp = bystander->hp = bystander->maxhp = 1000;
	monster_start_quarrel(enemy);
	for (i = 0; i < 40; i++) {
		ally->m_timed[MON_TMD_CHARM] = 5000;
		enemy->m_timed[MON_TMD_HOLD] = 50;
		bystander->m_timed[MON_TMD_HOLD] = 50;
		t_monsters_act();
	}
	require(enemy->hp < 990);
	eq(bystander->hp, 1000);

	/* The enemy fights back */
	enemy->m_timed[MON_TMD_HOLD] = 0;
	ally->hp = 1000;
	for (i = 0; i < 40; i++) {
		ally->m_timed[MON_TMD_CHARM] = 5000;
		bystander->m_timed[MON_TMD_HOLD] = 50;
		t_monsters_act();
	}
	require(ally->hp < 1000);
	ok;
}

static int test_kill_gives_exp(void *state) {
	struct monster *ally, *enemy;
	int32_t exp;
	int i;

	reset_level();
	player->lev = 10;
	ally = add_charmed(loc(29, 9), "cave orc");
	enemy = t_add_awake_monster(loc(28, 9), "wolf");
	monster_start_quarrel(enemy);
	exp = player->exp;
	for (i = 0; i < 200 && enemy->race; i++) {
		ally->m_timed[MON_TMD_CHARM] = 5000;
		enemy->m_timed[MON_TMD_HOLD] = 50;
		enemy->hp = 0;
		t_monsters_act();
	}
	null(enemy->race);
	require(player->exp > exp);
	ok;
}

static int test_breaking_free(void *state) {
	struct monster *ally;
	int turns = 0;
	bool fear = false;

	/* An attack breaks the charm at once */
	reset_level();
	ally = add_charmed(loc(29, 9), "cave orc");
	mon_take_hit(ally, player, 1, &fear, "");
	require(!monster_is_charmed(ally));
	require(monster_quarrels(ally));

	/* Otherwise it takes a while */
	reset_level();
	ally = add_charmed(loc(29, 9), "cave orc");
	while (monster_is_charmed(ally)) {
		monster_strain_charm(ally);
		turns++;
	}
	require(turns >= 99);
	require(turns <= 10000);
	ok;
}

static int test_bolts_spare_allies(void *state) {
	struct monster *ally, *enemy;
	struct loc grid = loc(35, 10);
	int flg = PROJECT_STOP | PROJECT_KILL | PROJECT_THRU;

	reset_level();
	ally = add_charmed(loc(32, 10), "cave orc");
	enemy = t_add_awake_monster(grid, "wolf");
	enemy->hp = enemy->maxhp = 1000;
	project(source_player(), 0, grid, 50, PROJ_MISSILE, flg, 0, 0, NULL);
	require(monster_is_charmed(ally));
	require(enemy->hp < 1000);

	/* Explosions are another matter */
	project(source_player(), 3, grid, 50, PROJ_MISSILE, flg, 0, 0, NULL);
	require(!monster_is_charmed(ally));
	ok;
}

static int test_follows_to_new_level(void *state) {
	int i, orcs = 0;
	struct monster_race *race = lookup_monster("cave orc");

	reset_level();
	add_charmed(loc(31, 10), "cave orc");
	add_charmed(loc(38, 16), "cave orc");
	player->max_depth = player->depth = 1;
	prepare_next_level(player);
	on_new_level();
	for (i = 1; i < cave_monster_max(cave); i++) {
		struct monster *mon = cave_monster(cave, i);

		if (mon->race == race && monster_is_charmed(mon)) {
			orcs++;
			eq(mon->maxhp, 1000);
			require(distance(mon->grid, player->grid) <= 10);
		}
	}
	eq(orcs, 1);
	ok;
}

static int test_stone_skin(void *state) {
	struct monster *mon;
	int i;

	reset_level();
	mon = t_add_awake_monster(loc(31, 10), "cave orc");
	player->state.ac = player->state.to_a = 0;
	player_inc_timed(player, TMD_STONEWARD, 3, false, false, false);
	/* It can't be topped up */
	player_inc_timed(player, TMD_STONEWARD, 3, false, false, false);
	eq(player->timed[TMD_STONEWARD], 3);
	for (i = 0; i < 100 && player->timed[TMD_STONEWARD]; i++) {
		eq(player->chp, 30000);
		if (player->timed[TMD_STONEWARD] == 1) break;
		make_attack_normal(mon, player);
	}
	for (i = 0; i < 100; i++) make_attack_normal(mon, player);
	eq(player->timed[TMD_STONEWARD], 0);
	require(player->chp < 30000);
	ok;
}

const char *suite_name = "monster/charm";
struct test tests[] = {
	{ "who can be charmed", test_who_can_be_charmed },
	{ "follows peacefully", test_follows_peacefully },
	{ "leaves scene", test_leaves_scene },
	{ "joins fight", test_joins_fight },
	{ "kill gives exp", test_kill_gives_exp },
	{ "breaking free", test_breaking_free },
	{ "bolts spare allies", test_bolts_spare_allies },
	{ "follows to new level", test_follows_to_new_level },
	{ "stone skin", test_stone_skin },
	{ NULL, NULL }
};
