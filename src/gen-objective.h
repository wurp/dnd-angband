/**
 * \file gen-objective.h
 * \brief Kinds of optional objective, and putting them into levels
 */

#ifndef INCLUDED_GEN_OBJECTIVE_H
#define INCLUDED_GEN_OBJECTIVE_H

#include "h-basic.h"
#include "z-type.h"

struct chunk;
struct file_parser;

/**
 * What the player has to do
 */
enum objective_kind {
	OBJECTIVE_NONE = 0,
	OBJECTIVE_RESCUE,		/**< Bring a captive to a staircase */
	OBJECTIVE_HUNT,			/**< Kill a leader */
	OBJECTIVE_RAID,			/**< Empty a strongroom */
	OBJECTIVE_MAX
};

/**
 * One of a list of names
 */
struct objective_name {
	struct objective_name *next;
	char *name;
};

/**
 * A type of objective, as configured by objective.txt
 */
struct objective_type {
	struct objective_type *next;
	char *name;
	enum objective_kind kind;
	int min_depth;
	int max_depth;
	int rarity;
	struct objective_name *scenes;	/**< What monsters are doing there */
	struct objective_name *people;	/**< Who it may be about */
	char *arrival;
	char *status;
	char *success;
	char *failure;
};

extern struct objective_type *objective_types;
extern struct file_parser objective_parser;

const struct objective_type *lookup_objective_type(const char *name);
bool objective_stage_near(struct chunk *c, const struct objective_type *type,
	struct loc from, struct loc *centre);
bool objective_populate_level(struct chunk *c, struct loc avoid);

#endif /* !INCLUDED_GEN_OBJECTIVE_H */
