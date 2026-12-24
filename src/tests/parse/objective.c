/* parse/objective */
/* Exercise parsing used for objective.txt. */

#include "unit-test.h"
#include "datafile.h"
#include "gen-objective.h"
#include "init.h"
#include "test-utils.h"

int setup_tests(void **state) {
	/* Objectives refer to scenes and monsters. */
	set_file_paths();
	init_angband();
	objective_parser.cleanup();
	*state = objective_parser.init();
	return !*state;
}

int teardown_tests(void *state) {
	int r = objective_parser.finish(state) ? 1 : 0;

	cleanup_angband();
	return r;
}

static int test_missing_header0(void *state) {
	static const char *lines[] = {
		"kind:HUNT", "depth:1:2", "rarity:1", "scene:feast",
		"person:Someone", "arrival:Hello.", "status:Hello",
		"success:Hello.", "failure:Hello."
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
	struct objective_type *t;

	eq(parser_parse(p, "name:test"), PARSE_ERROR_NONE);
	t = (struct objective_type*) parser_priv(p);
	notnull(t);
	eq(t->rarity, 1);
	eq(parser_parse(p, "kind:RESCUE"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "depth:5:7"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "rarity:3"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "scene:feast"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "scene:party"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "person:Gondorian scout"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "arrival:Save "), PARSE_ERROR_NONE);
	eq(parser_parse(p, "arrival:{name}!"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "status:Test"), PARSE_ERROR_NONE);
	eq(parser_parse(p, "success:Yes."), PARSE_ERROR_NONE);
	eq(parser_parse(p, "failure:No."), PARSE_ERROR_NONE);

	eq(t->kind, OBJECTIVE_RESCUE);
	eq(t->min_depth, 5);
	eq(t->max_depth, 7);
	eq(t->rarity, 3);
	require(streq(t->scenes->name, "party"));
	require(streq(t->scenes->next->name, "feast"));
	require(streq(t->people->name, "Gondorian scout"));
	require(streq(t->arrival, "Save {name}!"));
	require(streq(t->status, "Test"));
	require(streq(t->success, "Yes."));
	require(streq(t->failure, "No."));
	ok;
}

static int test_bad0(void *state) {
	struct parser *p = (struct parser*) state;

	eq(parser_parse(p, "kind:NAP"), PARSE_ERROR_INVALID_VALUE);
	eq(parser_parse(p, "kind:NONE"), PARSE_ERROR_INVALID_VALUE);
	eq(parser_parse(p, "depth:0:5"), PARSE_ERROR_INVALID_VALUE);
	eq(parser_parse(p, "depth:5:4"), PARSE_ERROR_INVALID_VALUE);
	eq(parser_parse(p, "rarity:0"), PARSE_ERROR_INVALID_VALUE);
	eq(parser_parse(p, "scene:no such scene"), PARSE_ERROR_INVALID_VALUE);
	eq(parser_parse(p, "person:no such person"),
		PARSE_ERROR_INVALID_MONSTER);
	ok;
}

const char *suite_name = "parse/objective";
struct test tests[] = {
	{ "missing_header0", test_missing_header0 },
	{ "good0", test_good0 },
	{ "bad0", test_bad0 },
	{ NULL, NULL }
};
