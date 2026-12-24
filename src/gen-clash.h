/**
 * \file gen-clash.h
 * \brief Clashes: monsters from factions at feud found fighting each other
 */

#ifndef INCLUDED_GEN_CLASH_H
#define INCLUDED_GEN_CLASH_H

#include "h-basic.h"
#include "z-type.h"

struct chunk;
struct faction;

/**
 * What sort of clash
 */
enum clash_kind {
	CLASH_ANY,		/**< Whatever suits the monsters */
	CLASH_BATTLE,		/**< Evenly matched bands */
	CLASH_HUNT		/**< The first side runs down the second */
};

bool clash_stage_near(struct chunk *c, const struct faction *side1,
	const struct faction *side2, enum clash_kind kind, struct loc from,
	struct loc *centre);
void clash_populate_level(struct chunk *c, struct loc avoid);

#endif /* !INCLUDED_GEN_CLASH_H */
