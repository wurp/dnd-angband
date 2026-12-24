/* parse/region */
/* Exercise parsing used for region.txt. */

#include "unit-test.h"
#include "datafile.h"
#include "gen-region.h"
#include "generate.h"
#include "init.h"
#include "object.h"
#include "test-utils.h"

int setup_tests(void **state) {
	/* Regions refer to level profiles, terrain and groups of monsters. */
	set_file_paths();
	init_angband();
	region_parser.cleanup();
	*state = region_parser.init();
	return !*state;
}

int teardown_tests(void *state) {
	int r = region_parser.finish(state) ? 1 : 0;

	cleanup_angband();
	return r;
}

static int test_missing_header0(void *state) {
	struct parser *p = (struct parser*) state;

	null(parser_priv(p));
	eq(parser_parse(p, "text:Hello."), PARSE_ERROR_MISSING_RECORD_HEADER);
	eq(parser_parse(p, "depth:1:2:3"), PARSE_ERROR_MISSING_RECORD_HEADER);
	eq(parser_parse(p, "profile:modified"),
		PARSE_ERROR_MISSING_RECORD_HEADER);
	eq(parser_parse(p, "monsters:Orc:2"),
		PARSE_ERROR_MISSING_RECORD_HEADER);
	eq(parser_parse(p, "objects:sword:2"),
		PARSE_ERROR_MISSING_RECORD_HEADER);
	eq(parser_parse(p, "terrain:PASS_RUBBLE:1:1"),
		PARSE_ERROR_MISSING_RECORD_HEADER);
	ok;
}

static int test_good0(void *state) {
	struct parser *p = (struct parser*) state;
	struct dungeon_region *r;

	eq(parser_parse(p, "name:test place"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "text:One "), PARSE_ERROR_NONE);
	eq(parser_parse(p, "text:two."), PARSE_ERROR_NONE);
	eq(parser_parse(p, "depth:5:7:4"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "profile:modified"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "monsters:Orc:9"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "monsters:Dark dwarves:0"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "objects:soft armor:3"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "terrain:PASS_RUBBLE:4:6"), PARSE_ERROR_NONE);

	r = (struct dungeon_region*) parser_priv(p);
	notnull(r);
	require(streq(r->name, "test place"));
	require(streq(r->text, "One two."));
	require(streq(r->profile, "modified"));
	eq(r->min_start, 5);
	eq(r->max_start, 7);
	eq(r->levels, 4);
	/* Order matters for groups of monsters. */
	notnull(r->monsters);
	require(streq(r->monsters->group->name, "Orc"));
	eq(r->monsters->weight, 9);
	notnull(r->monsters->next);
	eq(r->monsters->next->weight, 0);
	eq(region_object_weight(r, TV_SOFT_ARMOR), 3);
	eq(region_object_weight(r, TV_SWORD), REGION_WEIGHT_NORMAL);
	eq(region_max_object_weight(r), 3);
	notnull(r->terrain);
	eq(r->terrain->feat, FEAT_PASS_RUBBLE);
	eq(r->terrain->patches, 4);
	eq(r->terrain->size, 6);
	ok;
}

static int test_bad0(void *state) {
	struct parser *p = (struct parser*) state;

	eq(parser_parse(p, "depth:0:7:4"), PARSE_ERROR_INVALID_VALUE);
	eq(parser_parse(p, "depth:7:5:4"), PARSE_ERROR_INVALID_VALUE);
	eq(parser_parse(p, "depth:5:7:0"), PARSE_ERROR_INVALID_VALUE);
	eq(parser_parse(p, "profile:no such"), PARSE_ERROR_NO_BUILDER_FOUND);
	eq(parser_parse(p, "monsters:no such:2"),
		PARSE_ERROR_INVALID_MONSTER_BASE);
	eq(parser_parse(p, "monsters:Orc:-1"), PARSE_ERROR_INVALID_VALUE);
	eq(parser_parse(p, "objects:no such:2"),
		PARSE_ERROR_UNRECOGNISED_TVAL);
	eq(parser_parse(p, "terrain:NO_SUCH:1:1"), PARSE_ERROR_INVALID_VALUE);
	/* Impassable terrain could cut a level in two. */
	eq(parser_parse(p, "terrain:GRANITE:1:1"), PARSE_ERROR_INVALID_VALUE);
	ok;
}

const char *suite_name = "parse/region";
struct test tests[] = {
	{ "missing_header0", test_missing_header0 },
	{ "good0", test_good0 },
	{ "bad0", test_bad0 },
	{ NULL, NULL }
};
