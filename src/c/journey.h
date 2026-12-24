/*
 * journey.h — the adventure scene, and every number in it lives inside
 * its object:
 *   - the camp left this morning: a burnt-out campfire, last night's
 *     sleep in its plume of smoke;
 *   - a winding trail from it, the adventurer walking it as steps
 *     accumulate;
 *   - tonight's camp at the end of the trail: a lit campfire whose flame
 *     (one look per 20%) and firelight follow the battery, with the
 *     percentage in the flame, and the goal flag planted in it, today's
 *     steps (or distance) on its banner.
 *
 * The scene's geometry comes from face.c's layout, so the same code
 * serves the rectangular and round faces. journey.c owns the walk
 * animation and the scene bitmaps; face.c calls journey_set_*() when
 * inputs change, and each change marks its own part of the scene for
 * repainting (paint.h). face.c draws journey_draw_glow() before the sky
 * and journey_draw() after it, when it paints the info scene.
 */

#pragma once

#include <pebble.h>
#include "theme.h"

typedef struct {
  GRect   scene;        /* everything the scene draws is inside this */
  bool    compact;      /* only the second camp, its fire and the flag: the
                         * rest is off the screen (timeline quick view) */
  GPoint  camp;         /* bottom-centre of the burnt-out campfire */
  GPoint  fire;         /* bottom-centre of the lit campfire */

  /* The trail between the camps. Either a winding line,
   * y(x) = mid + amp * cos(2*pi * (x - low_x) / period) from trail_x0 to
   * trail_x1, or (arc) a route around arc_c from arc_a0 to arc_a1
   * degrees (0 = right, 90 = straight down) at radius
   * r(a) = arc_r + arc_amp * cos(arc_waves * a). */
  bool    arc;
  int16_t trail_x0, trail_x1;
  int16_t mid, amp, period, low_x;
  GPoint  arc_c;
  int16_t arc_r, arc_a0, arc_a1;
  int16_t arc_amp, arc_waves;

  /* The adventurer walks this part of the trail, in 1/10000ths of its
   * length. */
  int16_t walk_t0, walk_t1;

  int16_t flag_dx;      /* the pole, this far right of the fire's centre */
  int16_t flag_rise;    /* banner top, this far above the pole's foot */
  int8_t  flag_dir;     /* -1: banner flies left of the pole, +1: right */
  bool    flag_small;   /* smaller text on the banner */

  GRect   glow_clip;    /* the firelight never paints outside this, */
  GPoint  glow_hole_c;  /* nor inside this circle (the round tray; */
  int16_t glow_hole_r;  /* r 0 = none) */
  ThemeRole ink;        /* text colour: THEME_INK on a panel, */
  ThemeRole trail;      /* THEME_PAGE_* straight on the page */
  ThemeRole glow;       /* firelight on that surface */
} JourneyGeom;

void journey_init(int32_t step_goal);
void journey_deinit(void);
/* origin: where the scene's coordinates start in the window. */
void journey_set_geometry(const JourneyGeom *geom, GPoint origin);

void journey_set_steps(int32_t steps);
void journey_set_goal(int32_t goal);
void journey_set_sleeping(bool sleeping);

/* What is written on the flag: today's steps or distance, formatted by
 * the caller in the user's units. */
void journey_set_label(const char *label);

/* false: the adventurer is moved to a new place without walking there. */
void journey_set_animated(bool animated);

/* Today's total sleep duration in seconds, written in the smoke over the
 * first camp: a dash with no data (0). With the smoke turned off the
 * camp is drawn without it. */
void journey_set_sleep_seconds(int32_t seconds);
void journey_set_sleep_shown(bool shown);

/* Who walks the trail: an Adventurer from settings.h. Loads that
 * adventurer's sprites in place of the current ones. */
void journey_set_adventurer(uint8_t who);

/* Battery percentage, burning as the second camp's fire. */
void journey_set_battery(uint8_t pct);

/* The firelight, drawn under everything else in the scene (and under
 * the sky). Both draw only what touches `clip`. */
void journey_draw_glow(GContext *ctx, GRect clip);
void journey_draw(GContext *ctx, GRect clip);
