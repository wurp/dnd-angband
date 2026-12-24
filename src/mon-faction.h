/**
 * \file mon-faction.h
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
 */
#ifndef MONSTER_FACTION_H
#define MONSTER_FACTION_H

#include "h-basic.h"

struct file_parser;
struct monster_base;
struct monster_race;

/**
 * A kind of monster which belongs to a faction
 */
struct faction_base {
	struct faction_base *next;
	const struct monster_base *base;
};

/**
 * A quarrel which a faction has with another
 */
struct faction_feud {
	struct faction_feud *next;
	char *name;			/**< Name of the other faction */
	const struct faction *enemy;	/**< Worked out once all are loaded */
};

/**
 * A faction, as configured by faction.txt
 */
struct faction {
	struct faction *next;
	char *name;
	struct faction_base *bases;
	struct faction_feud *feuds;
};

extern struct faction *factions;
extern struct file_parser faction_parser;

const struct faction *lookup_faction(const char *name);
const struct faction *race_faction(const struct monster_race *race);
bool factions_feud(const struct faction *a, const struct faction *b);

#endif /* !MONSTER_FACTION_H */
