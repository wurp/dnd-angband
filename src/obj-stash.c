/**
 * \file obj-stash.c
 * \brief Items kept in the space inside every bag of holding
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
/*
 * All bags of holding open onto the same space, which belongs to the player
 * rather than to any one bag.  So the contents survive the loss of a bag, and
 * can be reached again through the next one.
 *
 * As with stores, the known version of each item in the stash hangs off the
 * item, and is not in a list of its own.
 */

#include "angband.h"
#include "effects.h"
#include "obj-gear.h"
#include "obj-pile.h"
#include "obj-stash.h"
#include "obj-util.h"

/**
 * Count the stacks in the stash
 */
int stash_count(const struct player *p)
{
	const struct object *obj;
	int n = 0;

	for (obj = p->stash; obj; obj = obj->next) n++;
	return n;
}

/**
 * Check whether something may be put in the stash at all.  Something that
 * itself opens onto the stash may not.
 */
bool stash_accepts(const struct object *obj)
{
	const struct effect *effect = object_effect(obj);

	return !effect || effect->index != EF_STASH;
}

/**
 * Find a stack in the stash which can absorb all of an item
 */
static struct object *stash_find_stack(const struct player *p,
		const struct object *obj)
{
	struct object *stack;

	for (stack = p->stash; stack; stack = stack->next) {
		if (object_mergeable(stack, obj, OSTACK_PACK)) return stack;
	}
	return NULL;
}

/**
 * Check whether the stash has space for all of an item
 *
 * \param p is the player
 * \param obj is the item, with the number to be added
 * \param capacity is the most stacks the stash can hold
 */
bool stash_has_room(const struct player *p, const struct object *obj,
		int capacity)
{
	return stash_count(p) < capacity || stash_find_stack(p, obj);
}

/**
 * Put an item in the stash.  The item must not be in any other list.
 */
void stash_add(struct player *p, struct object *obj)
{
	struct object *stack = stash_find_stack(p, obj);

	assert(obj->known);
	if (stack) {
		object_absorb(stack->known, obj->known);
		obj->known = NULL;
		object_absorb(stack, obj);
		stack->known->number = stack->number;
	} else {
		pile_insert_end(&p->stash, obj);
	}
}

/**
 * Take some or all of a stack out of the stash
 *
 * \return the items removed, which are no longer in any list
 */
struct object *stash_remove(struct player *p, struct object *obj, int num)
{
	assert(num > 0 && num <= obj->number);
	if (num < obj->number) return object_split(obj, num);

	pile_excise(&p->stash, obj);
	return obj;
}

/**
 * Destroy the stash and everything in it
 */
void stash_free(struct player *p)
{
	struct object *obj;

	for (obj = p->stash; obj; obj = obj->next) {
		if (obj->known) object_free(obj->known);
		obj->known = NULL;
	}
	object_pile_free(NULL, NULL, p->stash);
	p->stash = NULL;
}
