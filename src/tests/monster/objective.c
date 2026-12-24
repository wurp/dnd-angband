/* monster/objective
 *
 * Tests for setting objectives (gen-objective.c), and how they go (objective.c)
 */

#include "angband.h"
#include "cave.h"
#include "cmds.h"
#include "game-world.h"
#include "gen-objective.h"
#include "gen-region.h"
#include "gen-scene.h"
#include "generate.h"
#include "init.h"
#include "mon-ally.h"
#include "mon-charm.h"
#include "mon-desc.h"
#include "mon-make.h"
#include "mon-move.h"
#include "mon-predicate.h"
#include "mon-pursue.h"
#include "mon-scene.h"
#include "mon-util.h"
#include "objective.h"
#include "player-birth.h"
#include "player-timed.h"
#include "player-util.h"
#include "savefile.h"
#include "test-utils.h"
#include "trap.h"
#include "unit-test.h"
#include "z-rand.h"

/* A big room, with a staircase in each of two corners */
static const struct loc room_tl = { 3, 3 }, room_br = { 60, 18 };
static const struct loc stairs = { 3, 3 }, far_stairs = { 60, 18 };
static const struct loc start = { 4, 4 };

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
	objective_check(player);
}

static void empty_level(void) {
	struct loc grid;
	int i;

	objective_clear(cave);
	for (i = cave_monster_max(cave) - 1; i >= 1; i--) {
		if (cave_monster(cave, i)->race) delete_monster_idx(cave, i);
	}
	compact_monsters(cave, 0);
	for (grid.y = 1; grid.y < cave->height - 1; grid.y++) {
		for (grid.x = 1; grid.x < cave->width - 1; grid.x++) {
			bool open = grid.x >= room_tl.x && grid.x <= room_br.x &&
				grid.y >= room_tl.y && grid.y <= room_br.y;
			struct object *obj;

			while ((obj = square_object(cave, grid)) != NULL)
				square_delete_object(cave, grid, obj, false, false);
			square_remove_all_traps(cave, grid);
			sqinfo_off(square(cave, grid)->info, SQUARE_VAULT);
			square_set_feat(cave, grid, open ? FEAT_FLOOR : FEAT_GRANITE);
		}
	}
	square_set_feat(cave, stairs, FEAT_LESS);
	square_set_feat(cave, far_stairs, FEAT_MORE);
	cave->depth = player->depth = 12;
	player->mhp = player->chp = 5000;
	put_player(start);
}

static struct loc stage(const char *name) {
	struct loc centre = { 0, 0 };

	empty_level();
	if (!objective_stage_near(cave, lookup_objective_type(name), start,
			&centre)) {
		centre = loc(0, 0);
	}
	return centre;
}

static struct monster *subject(void) {
	int i;

	for (i = 1; i < cave_monster_max(cave); i++) {
		struct monster *mon = cave_monster(cave, i);

		if (mon->race && monster_is_objective(mon)) return mon;
	}
	return NULL;
}

/* Remove everyone but the subject of the objective */
static void remove_others(void) {
	int i;

	for (i = cave_monster_max(cave) - 1; i >= 1; i--) {
		struct monster *mon = cave_monster(cave, i);

		if (mon->race && !monster_is_objective(mon))
			delete_monster_idx(cave, i);
	}
}

static int count_monsters(void) {
	int i, count = 0;

	for (i = 1; i < cave_monster_max(cave); i++) {
		if (cave_monster(cave, i)->race) count++;
	}
	return count;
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

static int count_objects(struct loc centre, int radius) {
	struct loc grid;
	int count = 0;

	for (grid.y = centre.y - radius; grid.y <= centre.y + radius; grid.y++) {
		for (grid.x = centre.x - radius; grid.x <= centre.x + radius;
				grid.x++) {
			if (square_in_bounds(cave, grid) && square_object(cave, grid))
				count++;
		}
	}
	return count;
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
	file_delete("Test-objective");
	wipe_mon_list(cave, player);
	cleanup_angband();
	return 0;
}

/* Every type can be set at every depth it is meant for */
static int test_stage(void *state) {
	struct dungeon_region *old_regions = regions;
	const struct objective_type *t;

	/* Regions can keep some monsters out */
	regions = NULL;
	for (t = objective_types; t; t = t->next) {
		int depth;

		for (depth = t->min_depth; depth <= t->max_depth; depth++) {
			struct loc centre;

			empty_level();
			cave->depth = depth;
			require(objective_stage_near(cave, t, start, &centre));
			ptreq(cave->objective.type, t);
			require(count_monsters() >= 2);
			eq(subject() != NULL, t->kind != OBJECTIVE_RAID);
		}
	}
	regions = old_regions;
	ok;
}

/* Captives stay put until freed, and aren't harmed by their captors */
static int test_bound(void *state) {
	struct monster *mon;
	struct loc grid;
	int hp;

	require(!loc_is_zero(stage("rescue")));
	mon = subject();
	notnull(mon);
	require(monster_is_captive(mon));
	require(monster_is_bound(mon));
	eq(charm_load(cave), 0);
	grid = mon->grid;
	hp = mon->hp;
	act(50);
	ptreq(subject(), mon);
	require(loc_eq(mon->grid, grid));
	eq(mon->hp, hp);
	ok;
}

/* A freed captive follows, and is rewarding to bring to a staircase */
static int test_rescue(void *state) {
	struct monster *mon;
	int32_t exp;

	require(!loc_is_zero(stage("rescue")));
	mon = subject();
	remove_others();

	/* Standing on the stairs is no use alone */
	put_player(stairs);
	notnull(cave->objective.type);

	put_player(loc(mon->grid.x - 1, mon->grid.y));
	player->upkeep->energy_use = z_info->move_energy;
	move_player(6, false);
	require(!monster_is_bound(mon));
	require(monster_is_captive(mon));

	put_player(stairs);
	notnull(cave->objective.type);
	exp = player->exp;
	act(60);
	require(distance(mon->grid, stairs) <= 2);
	objective_check(player);
	null(cave->objective.type);
	null(subject());
	eq(count_monsters(), 0);
	require(player->exp > exp);
	eq(count_objects(stairs, 3), 1);
	ok;
}

/* Being hurt by the player doesn't lose a captive's trust, but death ends it */
static int test_captive_dies(void *state) {
	struct monster *mon;
	int32_t exp = player->exp;

	require(!loc_is_zero(stage("rescue")));
	mon = subject();
	objective_free_captive(mon);
	monster_start_quarrel(mon);
	require(monster_is_captive(mon));
	notnull(cave->objective.type);
	monster_death(mon, player, false);
	delete_monster_idx(cave, mon->midx);
	null(cave->objective.type);
	eq(player->exp, exp);
	ok;
}

/* The leader is known by name, and can't be charmed */
static int test_hunt(void *state) {
	struct monster *mon;
	struct loc grid;
	char name[80];
	int32_t exp;

	require(!loc_is_zero(stage("hunt")));
	mon = subject();
	notnull(mon);
	require(!monster_is_captive(mon));
	monster_desc(name, sizeof(name), mon, MDESC_SHOW | MDESC_IND_VIS);
	require(prefix(name, cave->objective.name));
	require(!monster_is_charmable(mon));
	remove_others();
	notnull(cave->objective.type);

	grid = mon->grid;
	exp = player->exp;
	monster_death(mon, player, false);
	delete_monster_idx(cave, mon->midx);
	null(cave->objective.type);
	require(player->exp > exp);
	require(count_objects(grid, 3) >= 1);
	ok;
}

/* Removing the leader some other way earns nothing */
static int test_hunt_lost(void *state) {
	int32_t exp = player->exp;

	require(!loc_is_zero(stage("hunt")));
	delete_monster_idx(cave, subject()->midx);
	null(cave->objective.type);
	eq(player->exp, exp);
	ok;
}

/* Taking the hoard raises the alarm, and help comes in time */
static int test_raid(void *state) {
	struct loc centre = stage("raid");
	int32_t exp;
	int i, walls = 0, doors = 0;

	require(!loc_is_zero(centre));
	eq(count_objects(centre, 1), 5);
	for (i = 0; i < 25; i++) {
		struct loc grid = loc(centre.x - 2 + i % 5, centre.y - 2 + i / 5);

		if (square_isgranite(cave, grid)) walls++;
		if (square_islockeddoor(cave, grid)) doors++;
	}
	eq(walls, 15);
	eq(doors, 1);
	remove_others();
	objective_process_turn(player);
	eq(cave->objective.help, 0);

	/* Look at all of it */
	exp = player->exp;
	for (i = 0; i < 9; i++) put_player(loc_sum(centre, ddgrid_ddd[i]));
	null(cave->objective.type);
	require(player->exp > exp);

	/* Leave some of it */
	centre = stage("raid");
	for (i = 0; !cave->objective.help; i++)
		put_player(loc_sum(centre, ddgrid_ddd[i]));
	notnull(cave->objective.type);
	require(cave->objective.help > 10);

	/* The guards come to see */
	for (i = 1; i < cave_monster_max(cave); i++) {
		if (!cave_monster(cave, i)->race) continue;
		eq(cave_monster(cave, i)->part.role, SCENE_NONE);
		require(monster_remembers_player(cave_monster(cave, i)));
	}
	remove_others();
	for (i = cave->objective.help; i > 1; i--) {
		objective_process_turn(player);
		eq(count_monsters(), 0);
	}
	objective_process_turn(player);
	eq(cave->objective.help, OBJECTIVE_HELP_CAME);
	require(count_monsters() >= 4);
	objective_process_turn(player);
	eq(cave->objective.help, OBJECTIVE_HELP_CAME);

	/* They know where to go */
	for (i = 1; i < cave_monster_max(cave); i++) {
		struct monster *mon = cave_monster(cave, i);

		if (!mon->race) continue;
		require(loc_eq(mon->memory.grid, centre));
		require(monster_has_lead(mon));
	}
	ok;
}

/* The guards can raise the alarm themselves */
static int test_guards(void *state) {
	struct monster *mon = NULL;
	int i;

	require(!loc_is_zero(stage("raid")));
	for (i = 1; i < cave_monster_max(cave) && !mon; i++) {
		if (cave_monster(cave, i)->race) mon = cave_monster(cave, i);
	}
	eq(cave->objective.help, 0);
	monster_disturb_scene(mon);
	act(1);
	require(cave->objective.help > 0);
	ok;
}

static int test_save(void *state) {
	static const char *names[] = { "rescue", "hunt", "raid" };
	size_t i;

	for (i = 0; i < N_ELEMENTS(names); i++) {
		struct objective before;
		struct loc grid = { 0, 0 };
		char guard[80] = "";

		require(!loc_is_zero(stage(names[i])));
		cave->objective.help = 7;
		before = cave->objective;
		if (before.guard) {
			my_strcpy(guard, before.guard->name, sizeof(guard));
		}
		if (subject()) grid = subject()->grid;
		require(savefile_save("Test-objective"));

		/* Start afresh, as when choosing to play again */
		play_again = true;
		wipe_mon_list(cave, player);
		cleanup_angband();
		chunk_list_max = 0;
		init_angband();
		play_again = false;

		require(savefile_load("Test-objective", false));
		ptreq(cave->objective.type, lookup_objective_type(names[i]));
		require(streq(cave->objective.name, before.name));
		require(loc_eq(cave->objective.grid, before.grid));
		eq(cave->objective.hoard, before.hoard);
		eq(cave->objective.help, 7);
		eq(cave->objective.guard != NULL, guard[0] != '\0');
		if (guard[0]) {
			require(streq(cave->objective.guard->name, guard));
		}
		if (!loc_is_zero(grid)) {
			notnull(subject());
			require(loc_eq(subject()->grid, grid));
			eq(monster_is_bound(subject()), i == 0);
		}
	}
	ok;
}

/* About the right number of levels have one, and leaving ends it */
static int test_levels(void *state) {
	int kinds[OBJECTIVE_MAX] = { 0 }, i;

	empty_level();
	for (i = 0; i < 300; i++) {
		player->chp = player->mhp = 5000;
		dungeon_change_level(player, 5 + i % 40);
		prepare_next_level(player);
		on_new_level();
		player->upkeep->generate_level = false;
		if (cave->objective.type) {
			kinds[cave->objective.type->kind]++;
			eq(subject() != NULL,
				cave->objective.type->kind != OBJECTIVE_RAID);
		} else {
			null(subject());
		}
	}
	printf("(%d rescues, %d hunts, %d raids) ", kinds[1], kinds[2], kinds[3]);
	require(kinds[1] >= 8);
	require(kinds[2] >= 8);
	require(kinds[3] >= 8);
	require(kinds[1] + kinds[2] + kinds[3] <= 120);
	ok;
}

const char *suite_name = "monster/objective";
struct test tests[] = {
	{ "stage", test_stage },
	{ "bound", test_bound },
	{ "rescue", test_rescue },
	{ "captive_dies", test_captive_dies },
	{ "hunt", test_hunt },
	{ "hunt_lost", test_hunt_lost },
	{ "raid", test_raid },
	{ "guards", test_guards },
	{ "save", test_save },
	{ "levels", test_levels },
	{ NULL, NULL }
};
