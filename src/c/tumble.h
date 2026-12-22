/*
 * tumble.h — in-place roll of one die from its current face to a new one.
 *
 * Used for clock-driven changes (the tap throw is physics.c's job). The
 * die rolls about a single fixed axis from whatever orientation it has
 * now into the rest pose of the new value, so there is no jump at either
 * end:
 *
 *   TUMBLE_SHAKE — minute change. Tips straight over to the new face,
 *                  shortest way round. Short and cheap: it runs 1,440
 *                  times a day, and each frame repaints only the die's
 *                  own rectangle (die_bounds).
 *   TUMBLE_QUICK — hour change. Same, plus one extra full turn so the
 *                  hour rolling over reads as an event.
 *
 * Time-sampling rule: tumble_start() captures the target value when it
 * is called. If the wall clock advances mid-animation the die still
 * settles on that captured value.
 */

#pragma once

#include <pebble.h>
#include "die.h"

typedef enum {
  TUMBLE_QUICK,
  TUMBLE_SHAKE,
} TumbleKind;

typedef struct {
  Die        *die;
  GRect       stage;         /* the dice stage in the window: the die's
                              * coordinates start at its origin */
  int16_t     target_value;
  Animation  *anim;
  DieMat      target_pose;   /* rest pose of target_value */
  int16_t     axis[3];       /* roll axis, Q14 unit */
  int32_t     angle;         /* total angle still to roll at progress 0 */
} TumbleHandle;

void tumble_init(TumbleHandle *h, Die *die, GRect stage);

/* Stops any in-flight roll. The die snaps to the value it was heading
 * for, so it is never left between faces. */
void tumble_cancel(TumbleHandle *h);

/* Replaces any in-flight roll with a new one toward target_value. */
void tumble_start(TumbleHandle *h, TumbleKind kind, int16_t target_value);
