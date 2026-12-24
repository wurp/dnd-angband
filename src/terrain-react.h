/**
 * \file terrain-react.h
 * \brief How terrain reacts to magic
 */

#ifndef TERRAIN_REACT_H
#define TERRAIN_REACT_H

#include "source.h"

/**
 * The grids struck by a projection, nearest first.  All the arrays have room
 * for max entries, and the first num are in use.
 */
struct struck_grids {
	struct loc *grid;
	int *distance;
	int *dam;
	int num;
	int max;
};

void terrain_spread(struct struck_grids *struck, int typ);
bool terrain_ignites(struct chunk *c, struct loc grid, int typ);
bool terrain_burn(struct loc grid, int dam);
bool terrain_flood(struct loc centre, int num);
bool square_istunnel(struct chunk *c, struct loc grid);
bool terrain_collapse(struct source origin, struct loc grid, int dam);

#endif /* TERRAIN_REACT_H */
