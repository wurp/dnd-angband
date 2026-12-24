/* game/region */
/* Check that the regions in region.txt lie and look as they should. */

#include "unit-test.h"
#include "test-utils.h"
#include "cave.h"
#include "game-world.h"
#include "gen-region.h"
#include "generate.h"
#include "init.h"
#include "mon-make.h"
#include "monster.h"
#include "player.h"
#include "player-birth.h"
#include "player-util.h"
#include "z-rand.h"

#define LEVELS_PER_REGION 12

int setup_tests(void **state) {
	set_file_paths();
	init_angband();
#ifdef UNIX
	/* Necessary for creating the randart file. */
	create_needed_dirs();
#endif
	return !player_make_simple(NULL, NULL, "Tester");
}

int teardown_tests(void *state) {
	wipe_mon_list(cave, player);
	cleanup_angband();
	return 0;
}

static int test_placement(void *state) {
	uint32_t old_seed = seed_flavor;
	const struct dungeon_region *r;
	int i;

	for (i = 0; i < 200; i++) {
		int depth;

		seed_flavor = i * 7919;
		null(region_at_depth(0));
		for (r = regions; r; r = r->next) {
			int first = region_first_level(r);

			require(first >= r->min_start && first <= r->max_start);
			eq(region_last_level(r), first + r->levels - 1);
			/* No region should be hidden by another. */
			for (depth = first; depth < first + r->levels; depth++) {
				ptreq(region_at_depth(depth), r);
			}
		}
	}
	seed_flavor = old_seed;
	ok;
}

static int test_placement_varies(void *state) {
	uint32_t old_seed = seed_flavor;
	const struct dungeon_region *r;

	for (r = regions; r; r = r->next) {
		bool seen[128] = { false };
		int i, count = 0;

		for (i = 0; i < 1000; i++) {
			int first;

			seed_flavor = i * 7919;
			first = region_first_level(r);
			if (!seen[first]) count++;
			seen[first] = true;
		}
		eq(count, r->max_start - r->min_start + 1);
	}
	seed_flavor = old_seed;
	ok;
}

/*
 * What a region favors should make up much of its inhabitants.  Typically it is
 * over half, but a few big groups of something else can sway one level.
 */
static int test_inhabitants(void *state) {
	const struct dungeon_region *r;

	Rand_state_init(20261224);
	for (r = regions; r; r = r->next) {
		int i, total = 0, native = 0;

		for (i = 0; i < LEVELS_PER_REGION; i++) {
			int j;

			dungeon_change_level(player,
				region_first_level(r) + i % r->levels);
			prepare_next_level(player);
			for (j = 1; j < cave_monster_max(cave); j++) {
				struct monster *mon = cave_monster(cave, j);

				if (!mon->race) continue;
				total++;
				if (region_monster_weight(r, mon->race)
						> REGION_WEIGHT_NORMAL) {
					native++;
				}
			}
		}
		require(total > 0);
		require(native * 3 > total);
	}
	ok;
}

const char *suite_name = "game/region";
struct test tests[] = {
	{ "placement", test_placement },
	{ "placement_varies", test_placement_varies },
	{ "inhabitants", test_inhabitants },
	{ NULL, NULL }
};
