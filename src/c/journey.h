/*
 * journey.h — the adventure scene: a campfire at the trailhead (the
 * sleep indicator, with last night's hours), a dashed path along the
 * ground, the adventurer walking it as steps accumulate, and a goal flag.
 *
 * The scene's geometry comes from face.c's layout, so the same code
 * serves the rectangular and round faces. journey.c owns the walk
 * animation; face.c calls journey_set_*() when inputs change and
 * journey_draw() from the info layer's update proc.
 */

#pragma once

#include <pebble.h>

typedef struct {
  GPoint  camp;         /* bottom-centre of the campfire, on the ground */
  int16_t walk_x0;      /* adventurer x at 0 steps */
  int16_t walk_x1;      /* adventurer x at the goal */
  int16_t ground_y;     /* y of the path */
  int16_t path_x0;      /* dashed path span */
  int16_t path_x1;
  GRect   sleep_label;  /* "6.2h" */
  GRect   trail_label;  /* steps / distance readout */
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
