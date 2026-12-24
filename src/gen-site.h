/**
 * \file gen-site.h
 * \brief Finding room on a finished level for a gathering of monsters
 */

#ifndef INCLUDED_GEN_SITE_H
#define INCLUDED_GEN_SITE_H

#include "h-basic.h"
#include "z-type.h"

struct chunk;
struct monster_race;

/** How far from its centre a site spreads */
#define SITE_RADIUS		4

/** Most grids within SITE_RADIUS */
#define SITE_MAX_GRIDS		((2 * SITE_RADIUS + 1) * (2 * SITE_RADIUS + 1))

bool race_gathers(const struct monster_race *race);
int site_grids(struct chunk *c, struct loc centre, struct loc *grids);
bool site_find(struct chunk *c, int needed, struct loc avoid, int dist,
	bool nearest, struct loc *centre);

#endif /* !INCLUDED_GEN_SITE_H */
