/**
 * \file mon-faction.c
 * \brief Factions of monsters, and the feuds between them
 *
 * This work is free software; you can redistribute it and/or modify it
 * under the terms of either:
 *
 * a) the GNU General Public License as published by the Free Software
 *    Foundation, version 2, or
 *
 * b) the "Angband licence":
 *    This software may be copied and distributed for educational, research,
 *    and not for profit purposes provided that this copyright and statement
 *    are included in all such copies.  Other copyrights may also apply.
 *
 * Factions are defined entirely by faction.txt.  This file reads that, and says
 * who is in which.  How monsters at feud behave is up to mon-feud.c.
 */

#include "angband.h"
#include "datafile.h"
#include "init.h"
#include "mon-faction.h"
#include "mon-util.h"
#include "monster.h"

struct faction *factions;

/**
 * Return the faction with the given name, or NULL if there is none.
 */
const struct faction *lookup_faction(const char *name)
{
	const struct faction *f;

	for (f = factions; f; f = f->next) {
		if (streq(f->name, name)) return f;
	}
	return NULL;
}

/**
 * Get the faction in a list which has a base in it, or NULL if there is none.
 */
static const struct faction *faction_with_base(const struct faction *list,
		const struct monster_base *base)
{
	const struct faction_base *b;

	for (; list; list = list->next) {
		for (b = list->bases; b; b = b->next) {
			if (b->base == base) return list;
		}
	}
	return NULL;
}

/**
 * Get the faction a race belongs to, or NULL if it doesn't belong to any.
 */
const struct faction *race_faction(const struct monster_race *race)
{
	return faction_with_base(factions, race->base);
}

/**
 * Check if a faction lists another as its enemy
 */
static bool faction_hates(const struct faction *a, const struct faction *b)
{
	const struct faction_feud *feud;

	for (feud = a->feuds; feud; feud = feud->next) {
		if (feud->enemy == b) return true;
	}
	return false;
}

/**
 * Check if two factions, either of which may be NULL, are at feud
 */
bool factions_feud(const struct faction *a, const struct faction *b)
{
	return a && b && (faction_hates(a, b) || faction_hates(b, a));
}

/**
 * ------------------------------------------------------------------------
 * Parsing functions for faction.txt
 *
 * While parsing, the parser's private data is the list of factions so far, with
 * the most recent first; finish_parse_faction() puts them in file order.
 * ------------------------------------------------------------------------ */
static enum parser_error parse_faction_name(struct parser *p)
{
	struct faction *f = mem_zalloc(sizeof(*f));

	f->next = parser_priv(p);
	f->name = string_make(parser_getstr(p, "name"));
	parser_setpriv(p, f);
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_faction_base(struct parser *p)
{
	struct faction *f = parser_priv(p);
	const struct monster_base *base =
		lookup_monster_base(parser_getstr(p, "base"));
	struct faction_base *b;

	if (!f) return PARSE_ERROR_MISSING_RECORD_HEADER;
	if (!base) return PARSE_ERROR_INVALID_MONSTER_BASE;
	if (faction_with_base(f, base)) return PARSE_ERROR_INVALID_VALUE;
	b = mem_zalloc(sizeof(*b));
	b->base = base;
	b->next = f->bases;
	f->bases = b;
	return PARSE_ERROR_NONE;
}

static enum parser_error parse_faction_enemy(struct parser *p)
{
	struct faction *f = parser_priv(p);
	struct faction_feud *feud;

	if (!f) return PARSE_ERROR_MISSING_RECORD_HEADER;
	feud = mem_zalloc(sizeof(*feud));
	feud->name = string_make(parser_getstr(p, "name"));
	feud->next = f->feuds;
	f->feuds = feud;
	return PARSE_ERROR_NONE;
}

static struct parser *init_parse_faction(void)
{
	struct parser *p = parser_new();

	parser_setpriv(p, NULL);
	parser_reg(p, "name str name", parse_faction_name);
	parser_reg(p, "base str base", parse_faction_base);
	parser_reg(p, "enemy str name", parse_faction_enemy);
	return p;
}

static errr run_parse_faction(struct parser *p)
{
	return parse_file_quit_not_found(p, "faction");
}

static errr finish_parse_faction(struct parser *p)
{
	struct faction *f = parser_priv(p);

	factions = NULL;
	while (f) {
		struct faction *next = f->next;

		f->next = factions;
		factions = f;
		f = next;
	}
	parser_destroy(p);

	/* Now that they are all there, names can be looked up */
	for (f = factions; f; f = f->next) {
		struct faction_feud *feud;

		for (feud = f->feuds; feud; feud = feud->next) {
			feud->enemy = lookup_faction(feud->name);
			if (!feud->enemy) {
				quit_fmt("Faction '%s' has an unknown enemy, '%s'",
					f->name, feud->name);
			}
		}
	}
	return 0;
}

static void cleanup_faction(void)
{
	while (factions) {
		struct faction *next = factions->next;

		while (factions->bases) {
			struct faction_base *b = factions->bases;

			factions->bases = b->next;
			mem_free(b);
		}
		while (factions->feuds) {
			struct faction_feud *feud = factions->feuds;

			factions->feuds = feud->next;
			string_free(feud->name);
			mem_free(feud);
		}
		string_free(factions->name);
		mem_free(factions);
		factions = next;
	}
}

struct file_parser faction_parser = {
	"faction",
	init_parse_faction,
	run_parse_faction,
	finish_parse_faction,
	cleanup_faction
};

static void init_factions(void)
{
	event_signal_message(EVENT_INITSTATUS, 0,
		"Initializing arrays... (factions)");
	if (run_parser(&faction_parser)) quit("Cannot initialize factions");
}

static void cleanup_factions(void)
{
	cleanup_parser(&faction_parser);
}

/**
 * This refers to monster bases, so has to be loaded after those.
 */
struct init_module faction_module = {
	.name = "faction",
	.init = init_factions,
	.cleanup = cleanup_factions
};
