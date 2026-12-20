/*
 * journey.h — the adventure scene: a campfire at the trailhead (the
 * sleep indicator, with last night's hours), a winding trail, the
 * adventurer walking it as steps accumulate with today's steps (or
 * distance) under their feet, and a goal flag at the end.
 *
 * The scene's geometry comes from face.c's layout, so the same code
 * serves the rectangular and round faces. journey.c owns the walk
 * animation; face.c calls journey_set_*() when inputs change and
 * journey_draw() from the info layer's update proc.
 */

#pragma once

#include <pebble.h>
#include "theme.h"

typedef struct {
  GPoint  camp;         /* bottom-centre of the campfire, on the ground */
  GPoint  sleep_label;  /* centre of "6h" */

  /* The winding trail: y(x) = mid + amp * cos(2*pi * (x - low_x) / period),
   * so it is lowest (furthest down the screen) at low_x. */
  int16_t trail_x0, trail_x1;
  int16_t mid, amp, period, low_x;

  int16_t walk_x0;      /* adventurer x at 0 steps */
  int16_t walk_x1;      /* adventurer x at the goal; the flag stands at
                           trail_x1 */
  ThemeRole ink;        /* text colour: THEME_INK on a panel, */
  ThemeRole trail;      /* THEME_PAGE_* straight on the page */
  ThemeRole ground_bg;  /* what the scene is drawn on (label halo) */
} JourneyGeom;

void journey_init(Layer *layer, int32_t step_goal);
void journey_deinit(void);
void journey_set_geometry(const JourneyGeom *geom);

void journey_set_steps(int32_t steps);
void journey_set_goal(int32_t goal);
void journey_set_sleeping(bool sleeping);

/* Today's total sleep duration in seconds. 0 = no data (shown as "—"). */
void journey_set_sleep_seconds(int32_t seconds);

/* trail_label is formatted by the caller in the user's units. */
void journey_draw(GContext *ctx, const char *trail_label);
