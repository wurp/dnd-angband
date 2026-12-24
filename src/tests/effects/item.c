/* effects/item
 *
 * Tests for the odder magic items:  the stash inside bags of holding
 * (obj-stash.c), telekinesis (telekinesis.c), and pouring water
 * (terrain-react.c)
 */

#include "cave.h"
#include "cmd-core.h"
#include "effects.h"
#include "game-input.h"
#include "game-world.h"
#include "generate.h"
#include "init.h"
#include "mon-make.h"
#include "mon-util.h"
#include "obj-gear.h"
#include "obj-knowledge.h"
#include "obj-make.h"
#include "obj-pile.h"
#include "obj-stash.h"
#include "obj-tval.h"
#include "obj-util.h"
#include "player-birth.h"
#include "player-calcs.h"
#include "player-timed.h"
#include "player-util.h"
#include "savefile.h"
#include "source.h"
#include "telekinesis.h"
#include "terrain-react.h"
#include "test-utils.h"
#include "trap.h"
#include "unit-test.h"
#include "z-file.h"

static const struct loc room_tl = { 3, 3 }, room_br = { 23, 13 };
static const struct loc start = { 5, 8 };

/* What the pretend user will pick */
static struct object *item_choice, *stowed_choice;
static struct loc point_choice;

static bool pick_item(struct object **choice, const char *pmt,
		const char *str, cmd_code cmd, item_tester tester, int mode) {
	if (!item_choice || (tester && !tester(item_choice))) return false;
	*choice = item_choice;
	return true;
}

static bool pick_stowed(struct object **choice, struct object *stowed) {
	*choice = stowed_choice;
	return true;
}

static int pick_all(const char *prompt, int max) {
	return max;
}

static bool pick_grid(struct loc *choice, const struct point_set *grids,
		const char *verb,
		void (*describe)(struct loc grid, char *buf, size_t max)) {
	int i;

	for (i = 0; i < point_set_size((struct point_set *) grids); i++) {
		if (loc_eq(grids->pts[i], point_choice)) {
			*choice = point_choice;
			return true;
		}
	}
	return false;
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
	get_item_hook = pick_item;
	get_stowed_hook = pick_stowed;
	get_quantity_hook = pick_all;
	get_grid_hook = pick_grid;
	return 0;
}

int teardown_tests(void *state) {
	file_delete("Test-stash");
	wipe_mon_list(cave, player);
	cleanup_angband();
	return 0;
}

static void reset(void) {
	struct loc grid;
	struct object *obj, *next;
	int i;

	for (i = cave_monster_max(cave) - 1; i >= 1; i--) {
		if (cave_monster(cave, i)->race) delete_monster_idx(cave, i);
	}
	compact_monsters(cave, 0);
	for (grid.y = 1; grid.y < cave->height - 1; grid.y++) {
		for (grid.x = 1; grid.x < cave->width - 1; grid.x++) {
			bool room = grid.y >= room_tl.y && grid.y <= room_br.y
				&& grid.x >= room_tl.x && grid.x <= room_br.x;

			while ((obj = square_object(cave, grid)) != NULL) {
				square_delete_object(cave, grid, obj, false, false);
			}
			square_remove_all_traps(cave, grid);
			sqinfo_on(square(cave, grid)->info, SQUARE_GLOW);
			square_set_feat(cave, grid,
				room ? FEAT_FLOOR : FEAT_GRANITE);
		}
	}
	for (obj = player->gear; obj; obj = next) {
		bool none_left;

		next = obj->next;
		if (object_is_equipped(player->body, obj)) continue;
		obj = gear_object_for_use(player, obj, obj->number, false,
			&none_left);
		object_free(obj->known);
		object_free(obj);
	}
	stash_free(player);
	cave->depth = player->depth = 5;
	if (square_isplayer(cave, player->grid)) {
		square_set_mon(cave, player->grid, 0);
	}
	player_place(cave, player, start);
	player->timed[TMD_BLIND] = 0;
	calc_inventory(player);
	update_view(cave, player);
}

static struct object *make(int tval, const char *name, int num) {
	struct object *obj = object_new();

	object_prep(obj, lookup_kind(tval, lookup_sval(tval, name)), 0,
		RANDOMISE);
	obj->number = num;
	obj->known = object_new();
	object_set_base_known(player, obj);
	object_touch(player, obj);
	return obj;
}

static struct object *carry(int tval, const char *name, int num) {
	struct object *obj = make(tval, name, num);

	inven_carry(player, obj, false, false);
	calc_inventory(player);
	return obj;
}

static struct object *put_on_floor(struct loc grid, struct object *obj) {
	bool note = false;

	floor_carry(cave, grid, obj, &note);
	square_know_pile(cave, grid, NULL);
	return obj;
}

static bool do_item_effect(int index, const char *dice) {
	struct effect *effect = mem_zalloc(sizeof(*effect));
	bool ident = false, used;

	effect->index = index;
	effect->dice = dice_new();
	dice_parse_string(effect->dice, dice);
	used = effect_do(effect, source_player(), NULL, &ident, true, 6, 0, 0,
		NULL);
	free_effect(effect);
	return used;
}

static int count_feat(int feat) {
	struct loc grid;
	int n = 0;

	for (grid.y = 1; grid.y < cave->height - 1; grid.y++) {
		for (grid.x = 1; grid.x < cave->width - 1; grid.x++) {
			if (square(cave, grid)->feat == feat) n++;
		}
	}
	return n;
}

static int test_stash_round_trip(void *state) {
	int empty, loaded;

	reset();
	empty = player->upkeep->total_weight;
	item_choice = carry(TV_POTION, "Cure Light Wounds", 5);
	loaded = player->upkeep->total_weight;
	require(loaded > empty);

	require(do_item_effect(EF_STASH, "2"));
	eq(stash_count(player), 1);
	eq(player->stash->number, 5);
	notnull(player->stash->known);
	eq(player->upkeep->total_weight, empty);

	stowed_choice = player->stash;
	require(do_item_effect(EF_STASH, "2"));
	eq(stash_count(player), 0);
	null(player->stash);
	eq(player->upkeep->total_weight, loaded);
	stowed_choice = NULL;
	ok;
}

static int test_stash_capacity(void *state) {
	reset();
	stowed_choice = NULL;
	item_choice = carry(TV_POTION, "Cure Light Wounds", 2);
	require(do_item_effect(EF_STASH, "1"));

	/* No space for another stack */
	item_choice = carry(TV_SCROLL, "Light", 1);
	require(!do_item_effect(EF_STASH, "1"));
	require(object_is_carried(player, item_choice));
	eq(stash_count(player), 1);

	/* But more of the same will fit */
	item_choice = carry(TV_POTION, "Cure Light Wounds", 3);
	require(do_item_effect(EF_STASH, "1"));
	eq(stash_count(player), 1);
	eq(player->stash->number, 5);
	eq(player->stash->known->number, 5);
	ok;
}

static int test_stash_refuses_bag(void *state) {
	reset();
	item_choice = carry(TV_TOOL, "Bag of Holding", 1);
	require(!stash_accepts(item_choice));
	require(!do_item_effect(EF_STASH, "5"));
	null(player->stash);
	ok;
}

static int test_stash_full_pack(void *state) {
	reset();
	stash_add(player, make(TV_POTION, "Cure Light Wounds", 2));
	while (pack_slots_used(player) < z_info->pack_size) {
		carry(TV_TOOL, "Bag of Holding", 1);
	}
	stowed_choice = player->stash;
	require(!do_item_effect(EF_STASH, "5"));
	eq(stash_count(player), 1);
	stowed_choice = NULL;
	ok;
}

static int test_stash_saved(void *state) {
	reset();
	stash_add(player, make(TV_POTION, "Cure Light Wounds", 3));
	stash_add(player, make(TV_SCROLL, "Light", 1));
	lookup_kind(TV_RING, lookup_sval(TV_RING, "Digging"))->aware = true;
	lookup_kind(TV_RING, lookup_sval(TV_RING, "Escaping"))->aware = false;
	require(savefile_save("Test-stash"));
	lookup_kind(TV_RING, lookup_sval(TV_RING, "Digging"))->aware = false;

	/* As when the game starts */
	wipe_mon_list(cave, player);
	cave_free(cave);
	cave = NULL;
	player_init(player);
	null(player->stash);
	require(savefile_load("Test-stash", false));
	eq(stash_count(player), 2);
	eq(player->stash->number, 3);
	eq(player->stash->tval, TV_POTION);
	notnull(player->stash->known);
	eq(player->stash->next->tval, TV_SCROLL);
	require(lookup_kind(TV_RING, lookup_sval(TV_RING, "Digging"))->aware);
	require(!lookup_kind(TV_RING, lookup_sval(TV_RING, "Escaping"))->aware);
	if (!cave) {
		prepare_next_level(player);
	}
	on_new_level();
	ok;
}

static int test_telekinesis_object(void *state) {
	struct loc grid = loc(12, 8);

	reset();
	put_on_floor(grid, make(TV_POTION, "Cure Light Wounds", 2));
	point_choice = grid;
	require(do_item_effect(EF_TELEKINESIS, "50"));
	null(square_object(cave, grid));
	notnull(player->upkeep->inven[0]);
	eq(player->upkeep->inven[0]->tval, TV_POTION);
	eq(player->upkeep->inven[0]->number, 2);

	/* Too heavy */
	put_on_floor(grid, make(TV_HARD_ARMOR, "Full Plate Armour", 1));
	require(telekinesis(grid, 5));
	notnull(square_object(cave, grid));

	/* Nothing there */
	require(!telekinesis(loc(14, 8), 50));
	ok;
}

static int test_telekinesis_full_pack(void *state) {
	struct loc grid = loc(12, 8);

	reset();
	while (pack_slots_used(player) < z_info->pack_size) {
		carry(TV_TOOL, "Bag of Holding", 1);
	}
	put_on_floor(grid, make(TV_POTION, "Cure Light Wounds", 2));
	require(telekinesis(grid, 50));
	null(square_object(cave, grid));
	notnull(square_object(cave, player->grid));
	ok;
}

static int test_telekinesis_gold(void *state) {
	struct loc grid = loc(12, 8);
	int32_t au;

	reset();
	put_on_floor(grid, make(TV_GOLD, "gold", 1))->pval = 50;
	au = player->au;
	require(telekinesis(grid, 50));
	null(square_object(cave, grid));
	eq(player->au, au + 50);
	ok;
}

static int test_telekinesis_monster(void *state) {
	struct loc grid = loc(10, 8);
	struct monster *mon;

	reset();
	mon = t_add_monster(cave, grid, "cave spider");
	update_mon(mon, cave, true);
	player->lev = 50;
	require(telekinesis(grid, 50));
	require(mon->grid.x > grid.x);

	/* Uniques stand firm */
	reset();
	mon = t_add_monster(cave, grid, "Fang, Farmer Maggot's Dog");
	update_mon(mon, cave, true);
	require(telekinesis(grid, 50));
	require(loc_eq(mon->grid, grid));
	player->lev = 1;
	ok;
}

static int test_telekinesis_door(void *state) {
	struct loc grid = loc(24, 8);

	reset();
	square_add_door(cave, grid, true);
	square_set_door_lock(cave, grid, 5);
	update_view(cave, player);
	require(telekinesis(grid, 50));
	require(square_isopendoor(cave, grid));
	require(telekinesis(grid, 50));
	require(square_iscloseddoor(cave, grid));
	ok;
}

static int test_telekinesis_unseen(void *state) {
	struct loc grid = loc(12, 8);

	reset();
	put_on_floor(grid, make(TV_POTION, "Cure Light Wounds", 2));
	square_set_feat(cave, loc(9, 8), FEAT_GRANITE);
	square_set_feat(cave, loc(9, 7), FEAT_GRANITE);
	square_set_feat(cave, loc(9, 9), FEAT_GRANITE);
	update_view(cave, player);
	require(!telekinesis(grid, 50));
	notnull(square_object(cave, grid));
	ok;
}

static int test_flood(void *state) {
	int floors;

	reset();
	floors = count_feat(FEAT_FLOOR);
	require(do_item_effect(EF_FLOOD, "20"));
	eq(count_feat(FEAT_WATER), 20);
	eq(count_feat(FEAT_FLOOR), floors - 20);
	require(square_iswatery(cave, loc(11, 8)));

	/* Pouring more makes the pool bigger */
	require(do_item_effect(EF_FLOOD, "20"));
	eq(count_feat(FEAT_WATER), 40);
	ok;
}

static int test_flood_lava(void *state) {
	reset();
	square_set_feat(cave, loc(11, 8), FEAT_LAVA);
	require(terrain_flood(loc(11, 8), 5));
	eq(count_feat(FEAT_LAVA), 0);
	eq(count_feat(FEAT_WATER), 4);
	ok;
}

static int test_flood_town(void *state) {
	reset();
	cave->depth = 0;
	require(!do_item_effect(EF_FLOOD, "20"));
	eq(count_feat(FEAT_WATER), 0);
	cave->depth = 5;
	ok;
}

static int test_ready_to_activate(void *state) {
	struct object *obj;

	reset();
	require(obj_is_ready_to_activate(carry(TV_TOOL, "Bag of Holding", 1)));
	obj = carry(TV_RING, "Telekinesis", 1);
	require(obj_is_activatable(obj));
	require(!obj_is_ready_to_activate(obj));

	/* Only single use tools stack */
	eq(object_similar(make(TV_TOOL, "Bag of Holding", 1),
		make(TV_TOOL, "Bag of Holding", 1), OSTACK_PACK), false);
	eq(object_similar(make(TV_TOOL, "Card of Fate", 1),
		make(TV_TOOL, "Card of Fate", 1), OSTACK_PACK), true);
	ok;
}

const char *suite_name = "effects/item";
struct test tests[] = {
	{ "stash_round_trip", test_stash_round_trip },
	{ "stash_capacity", test_stash_capacity },
	{ "stash_refuses_bag", test_stash_refuses_bag },
	{ "stash_full_pack", test_stash_full_pack },
	{ "telekinesis_object", test_telekinesis_object },
	{ "telekinesis_full_pack", test_telekinesis_full_pack },
	{ "telekinesis_gold", test_telekinesis_gold },
	{ "telekinesis_monster", test_telekinesis_monster },
	{ "telekinesis_door", test_telekinesis_door },
	{ "telekinesis_unseen", test_telekinesis_unseen },
	{ "flood", test_flood },
	{ "flood_lava", test_flood_lava },
	{ "flood_town", test_flood_town },
	{ "ready_to_activate", test_ready_to_activate },
	{ "stash_saved", test_stash_saved },
	{ NULL, NULL }
};
