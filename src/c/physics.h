/*
 * physics.h — the tap throw: all three dice rolled across the tray.
 *
 * One animation drives a small fixed-timestep simulation:
 *
 *   - Each die is kicked off in a random direction. It slides, bounces
 *     off the tray walls and the other dice, and slows under damping.
 *   - While it travels it ROLLS: the spin axis is perpendicular to the
 *     direction of travel and the spin rate follows the speed, the way
 *     a die rolling on a table turns. A bounce changes the direction of
 *     travel, so it changes the tumble too.
 *   - Each die then has a settle window in which it eases back to its
 *     home spot while rolling over, about one fixed axis, onto the face
 *     it must show. The windows are staggered — ones, then tens, then
 *     the heavy hour die last.
 *
 * Minute and hour changes use tumble.c; physics is only for the throw.
 */

#pragma once

#include <pebble.h>
#include "die.h"

void physics_init(Layer *stage_layer,
                  Die *hour, Die *tens, Die *ones,
                  GRect tray_bounds);
void physics_deinit(void);

/* Kicks off the throw; the dice settle on the given values, back at the
 * positions they had when physics_init ran. */
void physics_throw(int16_t hour_value, int16_t tens_value, int16_t ones_value);

/* True while a throw is in progress. physics owns the dice's position
 * and orientation for that time. */
bool physics_is_active(void);
