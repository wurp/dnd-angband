/* monster/scene
 *
 * Tests for setting scenes (gen-scene.c), and what the monsters in them do
 * (mon-scene.c)
 */

#include "angband.h"
#include "cave.h"
#include "game-world.h"
#include "gen-region.h"
#include "gen-scene.h"
#include "generate.h"
#include "init.h"
#include "mon-make.h"
#include "mon-move.h"
#include "mon-scene.h"
#include "mon-util.h"
#include "player-birth.h"
#include "player-timed.h"
#include "player-util.h"
#include "savefile.h"
#include "test-utils.h"
#include "trap.h"
#include "unit-test.h"
#include "z-rand.h"

/* A big room, and a sealed cell */
static const struct loc room_tl = { 3, 3 }, room_br = { 33, 13 };
static const struct loc cell = { 60, 8 };
static const struct loc home = { 18, 8 };

static void put_player(struct loc grid) {
	int i;

	if (square_isplayer(cave, player->grid)) {
		square_set_mon(cave, player->grid, 0);
	}
	player_place(cave, player, grid);
	make_noise(player, NULL, NULL);
	update_view(cave, player);
	for (i = 1; i < cave_monster_max(cave); i++) {
		if (cave_monster(cave, i)->race)
			update_mon(cave_monster(cave, i), cave, true);
	}
}

static void empty_level(void) {
	struct loc grid;
	int i;

	for (i = cave_monster_max(cave) - 1; i >= 1; i--) {
		if (cave_monster(cave, i)->race) delete_monster_idx(cave, i);
	}
	compact_monsters(cave, 0);
	for (grid.y = 1; grid.y < cave->height - 1; grid.y++) {
		for (grid.x = 1; grid.x < cave->width - 1; grid.x++) {
			bool open = loc_eq(grid, cell) ||
				(grid.x >= room_tl.x && grid.x <= room_br.x &&
				grid.y >= room_tl.y && grid.y <= room_br.y);
			struct object *obj;

			while ((obj = square_object(cave, grid)) != NULL)
				square_delete_object(cave, grid, obj, false, false);
			square_remove_all_traps(cave, grid);
			sqinfo_off(square(cave, grid)->info, SQUARE_VAULT);
			square_set_feat(cave, grid, open ? FEAT_FLOOR : FEAT_GRANITE);
		}
	}
	cave->depth = player->depth = 8;
	player->mhp = player->chp = 5000;
	player->timed[TMD_COVERTRACKS] = 0;
	player->state.skills[SKILL_STEALTH] = 0;
	put_player(cell);
}

/* Let every monster take a turn */
static void act(int turns) {
	while (turns--) {
		int i;

		for (i = 1; i < cave_monster_max(cave); i++)
			cave_monster(cave, i)->energy = z_info->move_energy;
		process_monsters(0);
		reset_monsters();
	}
}

static struct monster *add(struct loc grid, enum scene_role role) {
	struct monster *mon = t_add_monster(cave, grid, "cave orc");

	mon->m_timed[MON_TMD_SLEEP] = 0;
	mon->hp = mon->maxhp = 500;
	monster_join_scene(mon, lookup_scene("feast"), home, role);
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
	Rand_state_init(20261224);
	prepare_next_level(player);
	on_new_level();
	return 0;
}

int teardown_tests(void *state) {
	file_delete("Test-scene");
	wipe_mon_list(cave, player);
	cleanup_angband();
	return 0;
}

/* Each scene has a cast at every depth it is meant for, and is set properly */
static int test_stage(void *state) {
	struct dungeon_region *old_regions = regions;
	const struct scene *s;

	/* Regions can keep some monsters out */
	regions = NULL;
	for (s = scenes; s; s = s->next) {
		int depth;

		for (depth = s->min_depth; depth <= s->max_depth; depth++) {
			struct loc centre;
			const struct monster_base *base = NULL;
			int i, guests = 0, sentries = 0;

			empty_level();
			put_player(room_tl);
			require(scene_stage_near(cave, s, depth, player->grid,
				&centre));
			if (s->centre != FEAT_NONE)
				eq(square(cave, centre)->feat, s->centre);
			for (i = 1; i < cave_monster_max(cave); i++) {
				struct monster *mon = cave_monster(cave, i);

				if (!mon->race) continue;
				ptreq(mon->part.scene, s);
				if (!base) base = mon->race->base;
				ptreq(mon->race->base, base);
				if (mon->part.role == SCENE_SENTRY) sentries++;
				else guests++;
				eq(mon->m_timed[MON_TMD_SLEEP] > 0,
					mon->part.role == SCENE_SLEEPER);
				require(distance(mon->grid, centre) <= 4);
			}
			require(guests >= s->min_guests && guests <= s->max_guests);
			eq(sentries, s->sentries);
		}
	}
	regions = old_regions;
	ok;
}

/* Left alone, they stay at the scene */
static int test_undisturbed(void *state) {
	struct monster *mon[4];
	int i, moved = 0;

	empty_level();
	for (i = 0; i < 4; i++) {
		mon[i] = add(loc(home.x - 1 + i, home.y + 1),
			i ? SCENE_GUEST : SCENE_SENTRY);
	}
	for (i = 0; i < 100; i++) {
		struct loc old = mon[0]->grid;
		int j;

		act(1);
		if (!loc_eq(old, mon[0]->grid)) moved++;
		for (j = 0; j < 4; j++) {
			require(mon[j]->part.role != SCENE_NONE);
			require(distance(mon[j]->grid, home) <= 6);
		}
	}
	require(moved > 10);
	ok;
}

/* Get how many turns it takes for a scene to notice the player, on average */
static int turns_to_notice(int stealth, int dist, enum scene_role role) {
	int trial, total = 0;

	for (trial = 0; trial < 100; trial++) {
		struct monster *mon;
		int t;

		empty_level();
		mon = add(home, role);
		player->state.skills[SKILL_STEALTH] = stealth;
		put_player(loc(home.x + dist, home.y));
		for (t = 0; t < 4000 && mon->part.role != SCENE_NONE; t++) {
			mon->part.role = role;
			mon->m_timed[MON_TMD_SLEEP] = 0;
			act(1);
		}
		total += t;
	}
	return total / 100;
}

static int test_notice(void *state) {
	int plain = turns_to_notice(2, 8, SCENE_GUEST);

	require(plain > 30);
	require(turns_to_notice(16, 8, SCENE_GUEST) > 2 * plain);
	require(turns_to_notice(2, 2, SCENE_GUEST) * 2 < plain);
	require(turns_to_notice(2, 8, SCENE_SENTRY) * 3 < plain);
	ok;
}

/* An attack gets a warning out, but not from the dead */
static int test_alarm(void *state) {
	struct monster *victim, *friend, *sleeper;
	int i, woken = 0;
	bool fear = false;

	for (i = 0; i < 50; i++) {
		empty_level();
		victim = add(home, SCENE_SENTRY);
		friend = add(loc(home.x + 1, home.y), SCENE_GUEST);
		sleeper = add(loc(home.x + 2, home.y), SCENE_SLEEPER);
		require(!mon_take_hit(victim, player, 10, &fear, ""));
		require(victim->part.alarmed);
		act(1);
		eq(victim->part.role, SCENE_NONE);
		eq(friend->part.role, SCENE_NONE);
		eq(sleeper->part.role, SCENE_NONE);
		if (!sleeper->m_timed[MON_TMD_SLEEP]) woken++;
	}
	require(woken > 15 && woken < 45);

	/* Out of sight of the others, a quick kill goes unnoticed */
	empty_level();
	put_player(loc(cell.x, cell.y + 5));
	victim = add(cell, SCENE_SENTRY);
	friend = add(home, SCENE_GUEST);
	require(mon_take_hit(victim, player, 5000, &fear, ""));
	require(!friend->part.alarmed);
	act(1);
	eq(friend->part.role, SCENE_GUEST);
	ok;
}

/* Those who sleep off the feast wake as ordinary monsters */
static int test_sleep_off(void *state) {
	struct monster *mon;

	empty_level();
	mon = add(home, SCENE_SLEEPER);
	require(mon->m_timed[MON_TMD_SLEEP] > 0);
	require(!monster_is_occupied(mon));
	mon->m_timed[MON_TMD_SLEEP] = 0;
	act(1);
	eq(mon->part.role, SCENE_NONE);
	ok;
}

static int test_save(void *state) {
	int idx, idle;

	empty_level();
	idx = add(home, SCENE_SENTRY)->midx;
	cave_monster(cave, idx)->part.seen = true;
	idle = add(loc(home.x + 3, home.y), SCENE_GUEST)->midx;
	monster_leave_scene(cave_monster(cave, idle));
	player->upkeep->generate_level = false;
	require(savefile_save("Test-scene"));

	/* Start afresh, as when choosing to play again */
	play_again = true;
	wipe_mon_list(cave, player);
	cleanup_angband();
	chunk_list_max = 0;
	init_angband();
	play_again = false;

	require(savefile_load("Test-scene", false));
	ptreq(cave_monster(cave, idx)->part.scene, lookup_scene("feast"));
	eq(cave_monster(cave, idx)->part.role, SCENE_SENTRY);
	require(loc_eq(cave_monster(cave, idx)->part.home, home));
	require(cave_monster(cave, idx)->part.seen);
	require(!cave_monster(cave, idx)->part.alarmed);
	eq(cave_monster(cave, idle)->part.role, SCENE_NONE);
	ok;
}

/* Scenes turn up while playing, on all sorts of levels, but not on all */
static int test_generation(void *state) {
	int i, found = 0;

	for (i = 0; i < 60; i++) {
		int j;

		player->depth = 1 + i / 2;
		player->upkeep->generate_level = true;
		prepare_next_level(player);
		on_new_level();
		for (j = 1; j < cave_monster_max(cave); j++) {
			struct monster *mon = cave_monster(cave, j);

			if (!mon->race || mon->part.role == SCENE_NONE) continue;
			require(mon->part.scene->min_depth <= player->depth);
			require(mon->part.scene->max_depth >= player->depth);
			found++;
			break;
		}
	}
	require(found >= 8 && found <= 35);
	ok;
}

const char *suite_name = "monster/scene";
struct test tests[] = {
	{ "stage", test_stage },
	{ "undisturbed", test_undisturbed },
	{ "notice", test_notice },
	{ "alarm", test_alarm },
	{ "sleep_off", test_sleep_off },
	{ "generation", test_generation },
	{ "save", test_save },
	{ NULL, NULL }
};
