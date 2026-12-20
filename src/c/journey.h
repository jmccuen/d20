/*
 * journey.h — the adventure scene, and every number in it lives inside
 * its object:
 *   - a campfire at the trailhead, last night's sleep in its flame;
 *   - a winding trail;
 *   - the adventurer walking it as steps accumulate, carrying a torch
 *     whose flame (one look per 20%) and glow follow the battery, with
 *     the percentage in the flame;
 *   - the goal flag at the end, today's steps (or distance) on its
 *     banner. The adventurer stops short of it, so the two never meet.
 *
 * The scene's geometry comes from face.c's layout, so the same code
 * serves the rectangular and round faces. journey.c owns the walk
 * animation and the scene bitmaps; face.c calls journey_set_*() when
 * inputs change, journey_draw_glow() before the sky and journey_draw()
 * after it, from the info layer's update proc.
 */

#pragma once

#include <pebble.h>
#include "theme.h"

typedef struct {
  GPoint  camp;         /* bottom-centre of the campfire, on the ground */

  /* The winding trail: y(x) = mid + amp * cos(2*pi * (x - low_x) / period),
   * so it is lowest (furthest down the screen) at low_x. It runs from
   * trail_x0 to the flag pole at trail_x1. */
  int16_t trail_x0, trail_x1;
  int16_t mid, amp, period, low_x;
  int16_t flag_top;     /* y of the top of the flag's banner */

  int16_t walk_x0;      /* adventurer x at 0 steps */
  int16_t walk_x1;      /* adventurer x at the goal, short of the flag */
  int16_t torch_dx;     /* torch handle: this far ahead of the adventurer, */
  int16_t torch_lift;   /* its foot this far above the ground */

  GRect   glow_clip;    /* the torchlight never paints outside this, */
  GPoint  glow_hole_c;  /* nor inside this circle (the round tray; */
  int16_t glow_hole_r;  /* r 0 = none) */
  ThemeRole ink;        /* text colour: THEME_INK on a panel, */
  ThemeRole trail;      /* THEME_PAGE_* straight on the page */
  ThemeRole glow;       /* torchlight on that surface */
} JourneyGeom;

void journey_init(Layer *layer, int32_t step_goal);
void journey_deinit(void);
void journey_set_geometry(const JourneyGeom *geom);

void journey_set_steps(int32_t steps);
void journey_set_goal(int32_t goal);
void journey_set_sleeping(bool sleeping);

/* Today's total sleep duration in seconds. 0 = no data (shown as "—"). */
void journey_set_sleep_seconds(int32_t seconds);

/* Battery percentage, carried as the torch. */
void journey_set_battery(uint8_t pct);

/* The torchlight, drawn under everything else in the scene (and under
 * the sky). */
void journey_draw_glow(GContext *ctx);

/* trail_label is formatted by the caller in the user's units. */
void journey_draw(GContext *ctx, const char *trail_label);
