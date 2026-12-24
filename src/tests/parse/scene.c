/* parse/scene */
/* Exercise parsing used for scene.txt. */

#include "unit-test.h"
#include "cave.h"
#include "datafile.h"
#include "gen-scene.h"
#include "generate.h"
#include "init.h"
#include "object.h"
#include "test-utils.h"

int setup_tests(void **state) {
	/* Scenes refer to terrain and groups of monsters. */
	set_file_paths();
	init_angband();
	scene_parser.cleanup();
	*state = scene_parser.init();
	return !*state;
}

int teardown_tests(void *state) {
	int r = scene_parser.finish(state) ? 1 : 0;

	cleanup_angband();
	return r;
}

static int test_missing_header0(void *state) {
	static const char *lines[] = {
		"depth:1:2", "rarity:1", "monsters:Orc", "guests:1:2",
		"sentries:1", "asleep:1", "alertness:5", "drowsy:100",
		"centre:CAMPFIRE", "objects:food:1", "text:Hello.",
		"sound:Hello.", "pose:waving", "antic:waves.", "alarm:waves!"
	};
	struct parser *p = (struct parser*) state;
	size_t i;

	null(parser_priv(p));
	for (i = 0; i < N_ELEMENTS(lines); i++) {
		eq(parser_parse(p, lines[i]), PARSE_ERROR_MISSING_RECORD_HEADER);
	}
	ok;
}

static int test_good0(void *state) {
	struct parser *p = (struct parser*) state;
	struct scene *s;

	eq(parser_parse(p, "name:test scene"), PARSE_ERROR_NONE);
	s = (struct scene*) parser_priv(p);
	notnull(s);
	eq(s->rarity, 1);
	eq(s->centre, FEAT_NONE);
	eq(s->asleep, false);

	eq(parser_parse(p, "depth:5:7"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "rarity:3"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "monsters:Dark dwarves"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "guests:2:4"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "sentries:1"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "asleep:1"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "alertness:9"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "drowsy:80"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "centre:CAMPFIRE"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "objects:soft armor:3"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "text:One "), PARSE_ERROR_NONE);
	eq(parser_parse(p, "text:two."), PARSE_ERROR_NONE);
	eq(parser_parse(p, "sound:Bang."), PARSE_ERROR_NONE);
	eq(parser_parse(p, "pose:testing"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "antic:tests: twice."), PARSE_ERROR_NONE);
	eq(parser_parse(p, "alarm:fails!"), PARSE_ERROR_NONE);

	require(streq(s->name, "test scene"));
	eq(s->min_depth, 5);
	eq(s->max_depth, 7);
	eq(s->rarity, 3);
	notnull(s->monsters);
	require(streq(s->monsters->group->name, "Dark dwarves"));
	eq(s->min_guests, 2);
	eq(s->max_guests, 4);
	eq(s->sentries, 1);
	eq(s->asleep, true);
	eq(s->alertness, 9);
	eq(s->drowsy, 80);
	eq(s->centre, FEAT_CAMPFIRE);
	notnull(s->objects);
	eq(s->objects->tval, TV_SOFT_ARMOR);
	eq(s->objects->number, 3);
	require(streq(s->text, "One two."));
	require(streq(s->sound, "Bang."));
	require(streq(s->pose, "testing"));
	notnull(s->antics);
	require(streq(s->antics->text, "tests: twice."));
	require(streq(s->alarm, "fails!"));
	ok;
}

static int test_bad0(void *state) {
	struct parser *p = (struct parser*) state;

	eq(parser_parse(p, "depth:0:7"), PARSE_ERROR_INVALID_VALUE);
	eq(parser_parse(p, "depth:7:5"), PARSE_ERROR_INVALID_VALUE);
	eq(parser_parse(p, "rarity:-1"), PARSE_ERROR_INVALID_VALUE);
	eq(parser_parse(p, "monsters:no such"),
		PARSE_ERROR_INVALID_MONSTER_BASE);
	eq(parser_parse(p, "guests:0:2"), PARSE_ERROR_INVALID_VALUE);
	eq(parser_parse(p, "guests:3:2"), PARSE_ERROR_INVALID_VALUE);
	eq(parser_parse(p, "sentries:-1"), PARSE_ERROR_INVALID_VALUE);
	eq(parser_parse(p, "asleep:2"), PARSE_ERROR_INVALID_VALUE);
	eq(parser_parse(p, "centre:NO_SUCH"), PARSE_ERROR_INVALID_VALUE);
	eq(parser_parse(p, "objects:no such:2"),
		PARSE_ERROR_UNRECOGNISED_TVAL);
	eq(parser_parse(p, "objects:food:0"), PARSE_ERROR_INVALID_VALUE);
	ok;
}

const char *suite_name = "parse/scene";
struct test tests[] = {
	{ "missing_header0", test_missing_header0 },
	{ "good0", test_good0 },
	{ "bad0", test_bad0 },
	{ NULL, NULL }
};
