/*
 * physics.h — the tap throw: all three dice rolled across the tray.
 *
 * The throw is planned up front (see physics.c): candidate throws are
 * simulated and a good one is replayed with its path bent to end at
 * home and its rotation fixed to land on the right face. The dice
 * really travel the tray, bounce off the walls and each other, and come
 * to rest — no pull back at the end. As drawn, on their bent paths, they
 * are held apart too: one is not seen to pass through another.
 *
 * Minute and hour changes use tumble.c; physics is only for the throw.
 */

#pragma once

#include <pebble.h>
#include "die.h"

/* stage is the dice stage in the window: a throw repaints all of it
 * every frame. tray_bounds is what the dice bounce off, in stage
 * coordinates, and rim how much of its edge is the tray's frame, which
 * a die crosses in flight and does not come to rest on. round_tray: the
 * tray is the circle inscribed in tray_bounds (Pebble Round). Homes are
 * the dice's centres at the time of the call. */
void physics_init(GRect stage,
                  Die *hour, Die *tens, Die *ones,
                  GRect tray_bounds, int16_t rim, bool round_tray);
void physics_deinit(void);

/* Kicks off the throw; the dice settle on the given values, back at the
 * positions they had when physics_init ran. */
void physics_throw(int16_t hour_value, int16_t tens_value, int16_t ones_value);

/* Throws one die alone across the tray (the free D20 roll); it settles
 * on `value` wherever the throw ends, and its centre is left there.
 * from_edge: it comes in from the tray's wall, thrown at somewhere in
 * the middle of the tray, where otherwise it sets off from where it
 * lies. The die must outlive the throw. */
void physics_throw_one(Die *die, int16_t value, bool from_edge);

/* True while a throw is in progress. physics owns the dice's position
 * and orientation for that time. */
bool physics_is_active(void);

/* Stops a throw in flight; the dice settle at home on their values. */
void physics_cancel(void);
