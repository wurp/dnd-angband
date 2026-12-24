/**
 * \file objective.h
 * \brief Optional objectives:  what there is to do on a level, and how it goes
 */

#ifndef INCLUDED_OBJECTIVE_H
#define INCLUDED_OBJECTIVE_H

#include "h-basic.h"
#include "z-type.h"

struct chunk;
struct monster;
struct monster_race;
struct objective_type;
struct player;

/** How far a strongroom's inside extends from its centre */
#define STRONGROOM_RADIUS	1

/** Value of help in struct objective once it has come */
#define OBJECTIVE_HELP_CAME	(-1)

/**
 * The objective on a level.  There is none, or none any more, if type is NULL.
 */
struct objective {
	const struct objective_type *type;
	char name[80];			/**< Who it is about, if anyone */
	struct loc grid;		/**< The centre of a strongroom */
	uint16_t hoard;			/**< Grids of it not yet emptied, one bit for
						each in ddgrid_ddd order */
	int16_t help;			/**< Player turns until help comes for its
						guards, zero if the alarm hasn't been
						raised */
	struct monster_race *guard;	/**< What sort of monster comes to help */
};

bool monster_is_objective(const struct monster *mon);
bool monster_is_captive(const struct monster *mon);
bool monster_is_bound(const struct monster *mon);
const char *monster_given_name(const struct monster *mon);

void objective_announce(const struct chunk *c);
const char *objective_status(const struct chunk *c);
void objective_clear(struct chunk *c);
void objective_free_captive(struct monster *mon);
void objective_note_death(struct monster *mon);
void objective_note_loss(struct chunk *c);
void objective_note_alarm(struct loc home);
void objective_check(struct player *p);
void objective_process_turn(struct player *p);
void objective_leave_level(struct player *p);

#endif /* !INCLUDED_OBJECTIVE_H */
