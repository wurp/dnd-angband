/* effects/terrain
 *
 * Tests for how terrain reacts to magic (terrain-react.c and its use in
 * project.c)
 */

#include "cave.h"
#include "effects.h"
#include "game-world.h"
#include "generate.h"
#include "init.h"
#include "mon-make.h"
#include "mon-util.h"
#include "player-birth.h"
#include "player-calcs.h"
#include "player-util.h"
#include "project.h"
#include "source.h"
#include "target.h"
#include "terrain-react.h"
#include "test-utils.h"
#include "trap.h"
#include "unit-test.h"

#define FIGHT (PROJECT_THRU | PROJECT_STOP | PROJECT_KILL)
#define MON_HP 5000

/* A lit room, and a tunnel leaving its east side along the middle row */
static const struct loc room_tl = { 3, 3 }, room_br = { 23, 13 };
static const struct loc tunnel_start = { 24, 8 }, tunnel_end = { 44, 8 };

static void fill(struct loc from, struct loc to, int feat) {
	struct loc grid;

	for (grid.y = from.y; grid.y <= to.y; grid.y++) {
		for (grid.x = from.x; grid.x <= to.x; grid.x++) {
			square_set_feat(cave, grid, feat);
		}
	}
}

static void web(struct loc from, struct loc to) {
	struct loc grid;

	for (grid.y = from.y; grid.y <= to.y; grid.y++) {
		for (grid.x = from.x; grid.x <= to.x; grid.x++) {
			square_add_web(cave, grid);
		}
	}
}

static int count(struct loc from, struct loc to,
		bool (*pred)(struct chunk *c, struct loc grid)) {
	struct loc grid;
	int n = 0;

	for (grid.y = from.y; grid.y <= to.y; grid.y++) {
		for (grid.x = from.x; grid.x <= to.x; grid.x++) {
			if (pred(cave, grid)) n++;
		}
	}
	return n;
}

static void reset_level(struct loc pgrid) {
	struct loc grid;
	int i;

	for (i = cave_monster_max(cave) - 1; i >= 1; i--) {
		if (cave_monster(cave, i)->race) delete_monster_idx(cave, i);
	}
	compact_monsters(cave, 0);
	for (grid.y = 1; grid.y < cave->height - 1; grid.y++) {
		for (grid.x = 1; grid.x < cave->width - 1; grid.x++) {
			struct object *obj;

			while ((obj = square_object(cave, grid)) != NULL) {
				square_delete_object(cave, grid, obj, false, false);
			}
			square_remove_all_traps(cave, grid);
			sqinfo_off(square(cave, grid)->info, SQUARE_ROOM);
			sqinfo_off(square(cave, grid)->info, SQUARE_VAULT);
			sqinfo_on(square(cave, grid)->info, SQUARE_GLOW);
			square_set_feat(cave, grid, FEAT_GRANITE);
		}
	}
	fill(room_tl, room_br, FEAT_FLOOR);
	fill(tunnel_start, tunnel_end, FEAT_FLOOR);
	for (grid.y = room_tl.y - 1; grid.y <= room_br.y + 1; grid.y++) {
		for (grid.x = room_tl.x - 1; grid.x <= room_br.x + 1; grid.x++) {
			sqinfo_on(square(cave, grid)->info, SQUARE_ROOM);
		}
	}

	cave->depth = player->depth = 5;
	player->mhp = player->chp = 5000;
	if (square_isplayer(cave, player->grid)) {
		square_set_mon(cave, player->grid, 0);
	}
	player_place(cave, player, pgrid);
	update_view(cave, player);
}

static struct monster *add_monster(struct loc grid) {
	struct monster *mon = t_add_monster(cave, grid, "cave orc");

	mon->hp = mon->maxhp = MON_HP;
	return mon;
}

static int damage_to(const struct monster *mon) {
	return MON_HP - mon->hp;
}

static void bolt(struct source origin, struct loc target, int dam, int typ,
		int extra_flg) {
	project(origin, 0, target, dam, typ, FIGHT | extra_flg, 0, 0, NULL);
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

static int test_water(void *state) {
	struct loc grid = loc(10, 8);

	reset_level(loc(5, 8));
	square_set_feat(cave, grid, FEAT_WATER);
	require(square_iswatery(cave, grid));
	require(square_ispassable(cave, grid));
	require(square_isprojectable(cave, grid));
	require(square_isempty(cave, grid));
	require(square_isobjectholding(cave, grid));
	require(square_isnoscent(cave, grid));
	require(!square_isbarefloor(cave, grid));
	require(!square_istrappable(cave, grid));
	require(!square_iswebbable(cave, grid));
	require(!square_isdamaging(cave, grid));
	ok;
}

static int test_water_conducts(void *state) {
	struct monster *target, *near_mon, *far_mon, *dry;

	reset_level(loc(5, 8));
	fill(loc(9, 7), loc(20, 9), FEAT_WATER);
	target = add_monster(loc(10, 8));
	near_mon = add_monster(loc(12, 8));
	far_mon = add_monster(loc(18, 8));
	dry = add_monster(loc(10, 10));
	bolt(source_player(), target->grid, 300, PROJ_ELEC, 0);
	require(damage_to(target) > 0);
	require(damage_to(near_mon) > 0);
	require(damage_to(near_mon) < damage_to(target));
	eq(damage_to(far_mon), 0);
	eq(damage_to(dry), 0);
	eq(player->chp, 5000);

	/* Nothing is left marked */
	eq(count(room_tl, room_br, square_isproject), 0);

	/* Other things don't spread */
	near_mon->hp = MON_HP;
	bolt(source_player(), target->grid, 300, PROJ_ACID, 0);
	eq(damage_to(near_mon), 0);
	ok;
}

static int test_water_needs_wet_target(void *state) {
	struct monster *target, *wet;

	reset_level(loc(5, 8));
	fill(loc(11, 7), loc(20, 9), FEAT_WATER);
	target = add_monster(loc(10, 8));
	wet = add_monster(loc(12, 8));
	bolt(source_player(), target->grid, 300, PROJ_ELEC, 0);
	require(damage_to(target) > 0);
	eq(damage_to(wet), 0);
	ok;
}

static int test_water_shocks_caster(void *state) {
	struct monster *target;

	/* The player gets off lightly from their own spell */
	reset_level(loc(8, 8));
	fill(loc(7, 7), loc(12, 9), FEAT_WATER);
	target = add_monster(loc(10, 8));
	bolt(source_player(), target->grid, 300, PROJ_ELEC, 0);
	require(player->chp < 5000);
	require(player->chp > 5000 - 50);
	ok;
}

static int test_monster_lightning(void *state) {
	struct monster *caster, *ally;

	/* Hits others in the water, but only hits the player once */
	reset_level(loc(8, 8));
	fill(loc(7, 7), loc(14, 9), FEAT_WATER);
	caster = add_monster(loc(14, 8));
	ally = add_monster(loc(8, 9));
	project(source_monster(caster->midx), 0, player->grid, 300, PROJ_ELEC,
		PROJECT_STOP | PROJECT_PLAY, 0, 0, NULL);
	require(player->chp < 5000);
	require(player->chp >= 5000 - 400);
	require(damage_to(ally) > 0);
	eq(damage_to(caster), 0);
	ok;
}

static int test_big_lake(void *state) {
	struct monster *target;

	/* More water than one projection can cover */
	reset_level(loc(5, 8));
	fill(room_tl, room_br, FEAT_WATER);
	target = add_monster(loc(12, 8));
	project(source_player(), 9, target->grid, 300, PROJ_ELEC,
		FIGHT | PROJECT_GRID | PROJECT_ITEM, 0, 0, NULL);
	require(damage_to(target) > 0);
	eq(count(room_tl, room_br, square_isproject), 0);
	ok;
}

static int test_webs_burn(void *state) {
	struct monster *target, *caught, *clear;

	reset_level(loc(5, 8));
	web(loc(10, 7), loc(16, 9));
	web(loc(20, 7), loc(22, 9));
	target = add_monster(loc(10, 8));
	caught = add_monster(loc(13, 8));
	clear = add_monster(loc(21, 8));

	/* Nothing else burns them */
	bolt(source_player(), target->grid, 100, PROJ_COLD, 0);
	eq(count(room_tl, room_br, square_iswebbed), 30);
	bolt(source_player(), target->grid, 100, PROJ_FIRE, 0);
	require(damage_to(caught) > 0);
	eq(damage_to(clear), 0);

	/* Separate webs survive */
	eq(count(loc(10, 7), loc(16, 9), square_iswebbed), 0);
	eq(count(loc(20, 7), loc(22, 9), square_iswebbed), 9);
	ok;
}

static int test_doors_burn(void *state) {
	struct loc door = tunnel_start;
	int i;

	/* A bolt burns a door, but not a wall */
	reset_level(loc(20, 8));
	square_add_door(cave, door, true);
	square_set_door_lock(cave, door, 5);
	bolt(source_player(), door, 100, PROJ_COLD, 0);
	require(square_iscloseddoor(cave, door));
	bolt(source_player(), door, 100, PROJ_FIRE, 0);
	require(square_isfloor(cave, door));
	require(!square_islockeddoor(cave, door));
	bolt(source_player(), loc(20, 2), 100, PROJ_FIRE, 0);
	require(square_isgranite(cave, loc(20, 2)));

	/* So does a ball that goes off beside it */
	square_add_door(cave, door, true);
	project(source_player(), 2, loc(22, 8), 300, PROJ_FIRE,
		PROJECT_GRID | PROJECT_ITEM | PROJECT_KILL, 0, 0, NULL);
	require(square_isfloor(cave, door));

	/* A secret door gives nothing away */
	square_set_feat(cave, door, FEAT_SECRET);
	bolt(source_player(), door, 100, PROJ_FIRE, 0);
	require(square_issecretdoor(cave, door));

	/* Weak fire often fails */
	for (i = 0; i < 1000; i++) {
		square_set_feat(cave, door, FEAT_CLOSED);
		bolt(source_player(), door, 1, PROJ_FIRE, 0);
		if (square_iscloseddoor(cave, door)) break;
	}
	require(i < 1000);
	ok;
}

static int test_tunnel_predicate(void *state) {
	reset_level(loc(5, 8));
	require(square_istunnel(cave, loc(30, 8)));
	require(!square_istunnel(cave, loc(12, 8)));
	require(!square_istunnel(cave, loc(30, 7)));
	square_set_feat(cave, loc(30, 7), FEAT_FLOOR);
	require(!square_istunnel(cave, loc(30, 8)));
	ok;
}

/* Hit the tunnel until something falls, and return whether anything did */
static bool batter(struct source origin, int typ, int dam) {
	int i;

	for (i = 0; i < 200; i++) {
		project(origin, 2, loc(34, 8), dam, typ,
			PROJECT_JUMP | PROJECT_GRID, 0, 0, NULL);
		if (count(tunnel_start, tunnel_end, square_isrubble)) return true;
	}
	return false;
}

static int test_tunnels_collapse(void *state) {
	const int breakers[] = { PROJ_SOUND, PROJ_SHARD, PROJ_FORCE,
		PROJ_GRAVITY, PROJ_METEOR };
	size_t i;

	for (i = 0; i < N_ELEMENTS(breakers); i++) {
		reset_level(loc(5, 8));
		require(batter(source_player(), breakers[i], 100));
		eq(count(room_tl, room_br, square_isrubble), 0);
		update_stuff(player);
	}
	reset_level(loc(5, 8));
	require(!batter(source_player(), PROJ_FIRE, 100));
	require(!batter(source_player(), PROJ_SOUND, 1));

	/* Rooms and the town are safe */
	for (i = 0; i < 50; i++) {
		project(source_player(), 3, loc(12, 8), 200, PROJ_SOUND,
			PROJECT_JUMP | PROJECT_GRID, 0, 0, NULL);
	}
	eq(count(room_tl, room_br, square_isrubble), 0);
	cave->depth = 0;
	require(!batter(source_player(), PROJ_SOUND, 200));
	ok;
}

static int test_collapse_crushes(void *state) {
	struct loc spot = loc(34, 8);
	struct monster *mon;
	int i;

	/* Never entombed, but hurt */
	for (i = 0; i < 20; i++) {
		reset_level(loc(5, 8));
		mon = add_monster(spot);
		while (!terrain_collapse(source_player(), spot, 100)
				&& square_isfloor(cave, spot)) {}
		require(square_isrubble(cave, spot));
		require(square_ispassable(cave, spot));
		require(damage_to(mon) >= 4 && damage_to(mon) <= 32);
	}

	/* The player can be hurt, though not by their own doing */
	reset_level(spot);
	for (i = 0; i < 200; i++) {
		terrain_collapse(source_player(), spot, 100);
	}
	require(square_isfloor(cave, spot));
	mon = add_monster(loc(38, 8));
	while (square_isfloor(cave, spot)) {
		terrain_collapse(source_monster(mon->midx), spot, 100);
	}
	require(square_ispassable(cave, spot));
	require(player->chp < 5000);

	/* A killing blow is safe too */
	reset_level(loc(5, 8));
	mon = add_monster(spot);
	mon->hp = 1;
	while (square_isfloor(cave, spot)) {
		terrain_collapse(source_player(), spot, 100);
	}
	require(!square_monster(cave, spot));
	ok;
}

static int test_collapse_moves_objects(void *state) {
	struct loc spot = loc(34, 8), grid;
	int n = 0;

	reset_level(loc(5, 8));
	place_object(cave, spot, 5, false, false, ORIGIN_FLOOR, 0);
	require(square_object(cave, spot));
	while (square_isfloor(cave, spot)) {
		terrain_collapse(source_player(), spot, 100);
	}
	require(!square_object(cave, spot));
	grid.y = spot.y;
	for (grid.x = tunnel_start.x; grid.x <= tunnel_end.x; grid.x++) {
		if (square_object(cave, grid)) n++;
	}
	eq(n, 1);
	ok;
}

const char *suite_name = "effects/terrain";
struct test tests[] = {
	{ "water", test_water },
	{ "water conducts", test_water_conducts },
	{ "water needs wet target", test_water_needs_wet_target },
	{ "water shocks caster", test_water_shocks_caster },
	{ "monster lightning", test_monster_lightning },
	{ "big lake", test_big_lake },
	{ "webs burn", test_webs_burn },
	{ "doors burn", test_doors_burn },
	{ "tunnel predicate", test_tunnel_predicate },
	{ "tunnels collapse", test_tunnels_collapse },
	{ "collapse crushes", test_collapse_crushes },
	{ "collapse moves objects", test_collapse_moves_objects },
	{ NULL, NULL }
};
