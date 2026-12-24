/* monster/feud
 *
 * Tests for factions (mon-faction.c), how those at feud behave (mon-feud.c), and
 * placing them (gen-clash.c)
 */

#include "cave.h"
#include "game-world.h"
#include "gen-clash.h"
#include "gen-region.h"
#include "generate.h"
#include "init.h"
#include "mon-ally.h"
#include "mon-faction.h"
#include "mon-feud.h"
#include "mon-group.h"
#include "message.h"
#include "mon-make.h"
#include "mon-msg.h"
#include "mon-predicate.h"
#include "mon-util.h"
#include "player-birth.h"
#include "player-calcs.h"
#include "player-util.h"
#include "test-utils.h"
#include "unit-test.h"

/* A big room, and a sealed cell */
static const struct loc room_tl = { 3, 3 }, room_br = { 43, 17 };
static const struct loc cell = { 60, 10 };

static void reset_level(void) {
	t_clear_level();
	t_carve(room_tl, room_br);
	t_carve(cell, cell);
	cave->depth = player->depth = 8;
	player->mhp = player->chp = 30000;
	t_move_player(cell);
}

static struct monster *add(struct loc grid, const char *race) {
	struct monster *mon = t_add_awake_monster(grid, race);

	mon->hp = mon->maxhp = 1000;
	return mon;
}

/* Let time pass without anyone going passive or running off scared */
static void brawl(int turns) {
	while (turns--) {
		int i;

		for (i = 1; i < cave_monster_max(cave); i++) {
			struct monster *mon = cave_monster(cave, i);

			mon->m_timed[MON_TMD_FEAR] = 0;
			if (mon->race && mon->hp == mon->maxhp) mon->hp--;
		}
		t_monsters_act();
	}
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

static int test_factions(void *state) {
	const struct faction *orcs = lookup_faction("orcs");
	const struct faction *trolls = lookup_faction("trolls");
	const struct faction *wolves = lookup_faction("wolves");

	notnull(orcs);
	notnull(trolls);
	notnull(wolves);
	ptreq(race_faction(lookup_monster("cave orc")), orcs);
	null(race_faction(lookup_monster("apprentice")));
	require(factions_feud(orcs, trolls));
	require(factions_feud(trolls, orcs));
	require(!factions_feud(orcs, orcs));
	require(!factions_feud(orcs, wolves));
	require(!factions_feud(orcs, NULL));
	ok;
}

static int test_rivals_fight(void *state) {
	struct monster *orc, *troll, *wolf;
	int32_t exp = player->exp;

	reset_level();
	orc = add(loc(10, 10), "cave orc");
	troll = add(loc(16, 10), "stone troll");
	wolf = add(loc(12, 12), "wolf");
	brawl(40);
	require(orc->hp < 990);
	require(troll->hp < 990);
	/* The wolf has no part in it (but see brawl()) */
	eq(wolf->hp, 999);
	require(mflag_has(orc->mflag, MFLAG_FEUDED));
	require(!mflag_has(wolf->mflag, MFLAG_FEUDED));

	/* They can kill, but that's no credit to the player */
	troll->hp = 1;
	brawl(40);
	null(troll->race);
	eq(player->exp, exp);
	ok;
}

/* The player isn't told about blows out of sight */
static int test_quiet_out_of_sight(void *state) {
	struct monster *orc;
	uint16_t before;

	reset_level();
	orc = add(loc(10, 10), "cave orc");
	add(loc(11, 10), "stone troll");
	notice_stuff(player);
	before = messages_num();
	brawl(20);
	notice_stuff(player);
	require(orc->hp < 990);
	eq(messages_num(), before);
	require(!monster_messages_hushed());
	ok;
}

static int test_keeps_peace(void *state) {
	struct monster *orc, *troll;
	struct monster_group_info info = { 0, MON_GROUP_LEADER };

	/* Sleepers are left alone */
	reset_level();
	orc = add(loc(10, 10), "cave orc");
	troll = add(loc(11, 10), "stone troll");
	require(monster_is_rival(orc, troll));
	troll->m_timed[MON_TMD_SLEEP] = 1000;
	require(!monster_is_rival(orc, troll));
	troll->m_timed[MON_TMD_SLEEP] = 0;

	/* So are uniques about to be beaten, and those in vaults */
	sqinfo_on(square(cave, orc->grid)->info, SQUARE_VAULT);
	require(!monster_is_rival(orc, troll));
	sqinfo_off(square(cave, orc->grid)->info, SQUARE_VAULT);
	orc = add(loc(12, 10), "Bolg, Son of Azog");
	require(monster_is_rival(troll, orc));
	orc->hp = 200;
	require(!monster_is_rival(troll, orc));

	/* Those who came together stay friends */
	reset_level();
	info.index = monster_group_index_new(cave);
	require(place_new_monster(cave, loc(10, 10), lookup_monster("cave orc"),
		false, false, info, ORIGIN_DROP));
	info.role = MON_GROUP_MEMBER;
	require(place_new_monster(cave, loc(11, 10),
		lookup_monster("stone troll"), false, false, info, ORIGIN_DROP));
	require(!monster_is_rival(square_monster(cave, loc(10, 10)),
		square_monster(cave, loc(11, 10))));
	ok;
}

static int test_player_or_rival(void *state) {
	struct monster *orc, *troll;

	/* Whoever is nearer is the problem */
	reset_level();
	orc = add(loc(20, 10), "cave orc");
	troll = add(loc(26, 10), "stone troll");
	t_move_player(loc(11, 10));
	require(monster_ignores_player(orc));
	t_move_player(loc(16, 10));
	require(!monster_ignores_player(orc));
	require(monster_ignores_player(troll));

	/* It takes more to forget a player who has attacked */
	t_move_player(loc(11, 10));
	monster_start_quarrel(orc);
	require(!monster_ignores_player(orc));
	t_move_player(cell);
	require(monster_ignores_player(orc));
	ok;
}

static int test_chase(void *state) {
	struct monster *orc, *troll;
	int i;

	/* The troll hunts by sight, then around a corner */
	reset_level();
	t_carve(loc(44, 10), loc(50, 10));
	t_carve(loc(50, 11), loc(50, 16));
	troll = add(loc(43, 10), "stone troll");
	orc = add(loc(50, 10), "cave orc");
	orc->m_timed[MON_TMD_HOLD] = 1000;
	brawl(1);
	eq(troll->target.midx, orc->midx);
	monster_swap(orc->grid, loc(50, 16));
	require(!los(cave, troll->grid, orc->grid));
	require(monster_notices_rival(troll, orc));
	for (i = 0; i < 200 && distance(troll->grid, orc->grid) > 1; i++) {
		troll->target.midx = orc->midx;
		orc->m_timed[MON_TMD_HOLD] = 1000;
		brawl(1);
	}
	require(distance(troll->grid, orc->grid) <= 1);

	/* It doesn't go on for ever */
	reset_level();
	troll = add(loc(10, 10), "stone troll");
	t_carve(loc(10, 20), loc(10, 20));
	orc = add(loc(10, 20), "cave orc");
	troll->target.midx = orc->midx;
	brawl(500);
	null(monster_current_rival(troll));
	ok;
}

static int test_prey_runs(void *state) {
	struct monster *orc, *troll;
	int i;

	reset_level();
	troll = add(loc(10, 10), "stone troll");
	orc = add(loc(16, 10), "cave orc");
	troll->m_timed[MON_TMD_HOLD] = 1000;
	orc->m_timed[MON_TMD_FEAR] = 1000;
	require(monster_flees_rival(orc) == troll);
	require(monster_is_feuding(orc));
	for (i = 0; i < 10; i++) t_monsters_act();
	/* It gets out of reach */
	require(distance(orc->grid, troll->grid) >= 10);
	ok;
}

static int test_leaves_scene(void *state) {
	struct monster *orc;

	reset_level();
	orc = add(loc(10, 10), "cave orc");
	orc->part.role = SCENE_GUEST;
	add(loc(16, 10), "stone troll");
	brawl(1);
	eq(orc->part.role, SCENE_NONE);
	ok;
}

static int test_stage(void *state) {
	struct dungeon_region *old_regions = regions;
	const struct faction *f, *g;

	/* Regions can keep some monsters out */
	regions = NULL;
	for (f = factions; f; f = f->next) {
		for (g = factions; g; g = g->next) {
			enum clash_kind kind;

			if (!factions_feud(f, g)) continue;
			for (kind = CLASH_ANY; kind <= CLASH_HUNT; kind++) {
				struct loc centre;
				int i, n1 = 0, n2 = 0;

				reset_level();
				cave->depth = player->depth = 1;
				t_move_player(room_tl);
				require(clash_stage_near(cave, f, g, kind,
					player->grid, &centre));
				for (i = 1; i < cave_monster_max(cave); i++) {
					struct monster *mon = cave_monster(cave, i);

					if (!mon->race) continue;
					eq(mon->m_timed[MON_TMD_SLEEP], 0);
					if (race_faction(mon->race) == f) n1++;
					else if (race_faction(mon->race) == g) n2++;
					else require(false);
				}
				require(n1 && n2);
				if (kind == CLASH_BATTLE) require(n1 >= 3 && n2 >= 3);
				if (kind == CLASH_HUNT) require(n1 >= 3 && n2 <= 2);
			}
		}
	}
	regions = old_regions;
	ok;
}

const char *suite_name = "monster/feud";
struct test tests[] = {
	{ "factions", test_factions },
	{ "rivals fight", test_rivals_fight },
	{ "quiet out of sight", test_quiet_out_of_sight },
	{ "keeps peace", test_keeps_peace },
	{ "player or rival", test_player_or_rival },
	{ "chase", test_chase },
	{ "prey runs", test_prey_runs },
	{ "leaves scene", test_leaves_scene },
	{ "stage", test_stage },
	{ NULL, NULL }
};
