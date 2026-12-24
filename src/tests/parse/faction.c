/* parse/faction */
/* Exercise parsing used for faction.txt. */

#include "unit-test.h"
#include "datafile.h"
#include "init.h"
#include "mon-faction.h"
#include "mon-util.h"
#include "monster.h"
#include "test-utils.h"

int setup_tests(void **state) {
	/* Factions refer to monster bases. */
	set_file_paths();
	init_angband();
	faction_parser.cleanup();
	*state = faction_parser.init();
	return !*state;
}

int teardown_tests(void *state) {
	int r = faction_parser.finish(state) ? 1 : 0;

	cleanup_angband();
	return r;
}

static int test_missing_header0(void *state) {
	struct parser *p = (struct parser*) state;

	null(parser_priv(p));
	eq(parser_parse(p, "base:orc"), PARSE_ERROR_MISSING_RECORD_HEADER);
	eq(parser_parse(p, "enemy:elves"), PARSE_ERROR_MISSING_RECORD_HEADER);
	ok;
}

static int test_good0(void *state) {
	struct parser *p = (struct parser*) state;
	struct faction *f;

	eq(parser_parse(p, "name:pointy ears"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "base:humanoid"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "base:feline"), PARSE_ERROR_NONE);
	/* It's fine to refer to what is still to come */
	eq(parser_parse(p, "enemy:tusks"), PARSE_ERROR_NONE);
	f = (struct faction*) parser_priv(p);
	notnull(f);
	require(streq(f->name, "pointy ears"));
	notnull(f->bases);
	ptreq(f->bases->base, lookup_monster_base("feline"));
	ptreq(f->bases->next->base, lookup_monster_base("humanoid"));
	notnull(f->feuds);
	require(streq(f->feuds->name, "tusks"));

	eq(parser_parse(p, "name:tusks"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "base:orc"), PARSE_ERROR_NONE);
	ok;
}

static int test_bad0(void *state) {
	struct parser *p = (struct parser*) state;

	eq(parser_parse(p, "base:no such"), PARSE_ERROR_INVALID_MONSTER_BASE);
	/* Nobody can be in two factions */
	eq(parser_parse(p, "base:feline"), PARSE_ERROR_INVALID_VALUE);
	ok;
}

const char *suite_name = "parse/faction";
struct test tests[] = {
	{ "missing_header0", test_missing_header0 },
	{ "good0", test_good0 },
	{ "bad0", test_bad0 },
	{ NULL, NULL }
};
