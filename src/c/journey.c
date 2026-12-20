/*
 * journey.c — campfire, winding trail, adventurer and goal flag.
 *
 * Adventurer position is a fixed-point fraction of the walk span,
 * 0..TRAIL_MAX, so the slide animation is independent of the layout.
 * Three things move the target:
 *
 *   1. Step count update  -> target = steps / goal
 *   2. Sleep starts       -> target = 0 (back to camp)
 *   3. Sleep ends         -> target = steps / goal again
 *
 * Any target change schedules a slide from the current position to the
 * new target, replacing whatever was already in flight. The walk cycle
 * advances with distance walked, so the feet match the ground.
 */

#include "journey.h"
#include "text.h"
#include "theme.h"

#define TRAIL_MAX       10000
#define SLIDE_STEP_MS     800
#define SLIDE_SLEEP_MS   1400

/* Walk frames advance every this many px of travel. */
#define STRIDE_PX          5

/* Steps label: this far from the adventurer's centre line. */
#define LABEL_GAP         14

static struct {
  Layer      *layer;
  JourneyGeom g;
  int32_t     steps;
  int32_t     goal;
  bool        sleeping;
  int32_t     sleep_secs;

  int32_t     p_current;
  int32_t     p_target;
  int32_t     p_start;
  Animation  *slide;
} s_j;

static GBitmap *s_idle;
static GBitmap *s_walk[3];
static GBitmap *s_camp;

/* --- Slide animation ---------------------------------------------------- */

static void slide_update(Animation *anim, const AnimationProgress p) {
  (void)anim;
  int32_t span = s_j.p_target - s_j.p_start;
  s_j.p_current = s_j.p_start
                + (int32_t)((int64_t)span * p / ANIMATION_NORMALIZED_MAX);
  if (s_j.layer) layer_mark_dirty(s_j.layer);
}

static void slide_teardown(Animation *anim) {
  (void)anim;
  s_j.p_current = s_j.p_target;
  s_j.slide = NULL;
  if (s_j.layer) layer_mark_dirty(s_j.layer);
}

static const AnimationImplementation s_slide_impl = {
  .update   = slide_update,
  .teardown = slide_teardown,
};

static void start_slide(uint32_t duration_ms) {
  int32_t from = s_j.p_current;
  if (s_j.slide) animation_unschedule(s_j.slide);
  s_j.p_current = from;
  s_j.p_start = from;

  Animation *anim = animation_create();
  if (!anim) {
    s_j.p_current = s_j.p_target;
    if (s_j.layer) layer_mark_dirty(s_j.layer);
    return;
  }
  animation_set_implementation(anim, &s_slide_impl);
  animation_set_duration(anim, duration_ms);
  animation_set_curve(anim, AnimationCurveEaseInOut);
  s_j.slide = anim;
  animation_schedule(anim);
}

static int32_t step_target(void) {
  if (s_j.goal <= 0) return 0;
  int32_t c = s_j.steps < s_j.goal ? s_j.steps : s_j.goal;
  if (c < 0) c = 0;
  return (int32_t)((int64_t)c * TRAIL_MAX / s_j.goal);
}

static void retarget(uint32_t duration_ms) {
  int32_t t = s_j.sleeping ? 0 : step_target();
  if (t == s_j.p_target) return;
  s_j.p_target = t;
  start_slide(duration_ms);
}

/* --- Public API --------------------------------------------------------- */

void journey_init(Layer *layer, int32_t step_goal) {
  s_j.layer = layer;
  s_j.goal  = step_goal > 0 ? step_goal : 10000;

  s_idle    = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_MAGE_IDLE);
  s_walk[0] = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_MAGE_WALK_1);
  s_walk[1] = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_MAGE_WALK_2);
  s_walk[2] = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_MAGE_WALK_3);
  s_camp    = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_CAMP);
}

void journey_deinit(void) {
  if (s_j.slide) {
    animation_unschedule(s_j.slide);
    s_j.slide = NULL;
  }
  s_j.layer = NULL;
  GBitmap **all[] = { &s_idle, &s_walk[0], &s_walk[1], &s_walk[2], &s_camp };
  for (unsigned i = 0; i < sizeof(all) / sizeof(all[0]); i++) {
    if (*all[i]) { gbitmap_destroy(*all[i]); *all[i] = NULL; }
  }
}

void journey_set_geometry(const JourneyGeom *geom) {
  s_j.g = *geom;
}

void journey_set_steps(int32_t steps) {
  if (steps == s_j.steps) return;
  s_j.steps = steps;
  if (!s_j.sleeping) retarget(SLIDE_STEP_MS);
}

void journey_set_goal(int32_t goal) {
  if (goal <= 0 || goal == s_j.goal) return;
  s_j.goal = goal;
  if (!s_j.sleeping) retarget(SLIDE_STEP_MS);
}

void journey_set_sleeping(bool sleeping) {
  if (sleeping == s_j.sleeping) return;
  s_j.sleeping = sleeping;
  retarget(SLIDE_SLEEP_MS);
}

void journey_set_sleep_seconds(int32_t seconds) {
  if (seconds == s_j.sleep_secs) return;
  s_j.sleep_secs = seconds;
  if (s_j.layer) layer_mark_dirty(s_j.layer);
}

/* --- Drawing ------------------------------------------------------------ */

static void draw_bottom_centred(GContext *ctx, GBitmap *bmp, int16_t x,
                                int16_t bottom) {
  if (!bmp) return;
  GSize sz = gbitmap_get_bounds(bmp).size;
  graphics_context_set_compositing_mode(ctx, GCompOpSet);
  graphics_draw_bitmap_in_rect(ctx, bmp,
    GRect(x - sz.w / 2, bottom - sz.h, sz.w, sz.h));
}

static int16_t trail_y(const JourneyGeom *g, int16_t x) {
  int32_t a = (int32_t)(x - g->low_x) * TRIG_MAX_ANGLE / g->period;
  return g->mid + (int16_t)((int32_t)g->amp * cos_lookup(a) / TRIG_MAX_RATIO);
}

/* Goal flag: a pole with a pennant in the theme accent. */
static void draw_flag(GContext *ctx, GPoint foot) {
  graphics_context_set_stroke_color(ctx, GColorBlack);
  graphics_context_set_stroke_width(ctx, 2);
  graphics_draw_line(ctx, foot, GPoint(foot.x, foot.y - 18));
  GPoint pts[3] = {
    GPoint(foot.x + 1, foot.y - 18),
    GPoint(foot.x + 12, foot.y - 14),
    GPoint(foot.x + 1, foot.y - 10),
  };
  GPathInfo info = { .num_points = 3, .points = pts };
  GPath *path = gpath_create(&info);
  if (!path) return;
  graphics_context_set_fill_color(ctx, theme_color(THEME_ACCENT));
  gpath_draw_filled(ctx, path);
  graphics_context_set_stroke_width(ctx, 1);
  gpath_draw_outline(ctx, path);
  gpath_destroy(path);
}

void journey_draw(GContext *ctx, const char *trail_label) {
  const JourneyGeom *g = &s_j.g;
  GColor ink = theme_color(g->ink);

  /* Trail: a worn path of short dashes following the curve. Sparser
   * while sleeping. */
  graphics_context_set_stroke_color(ctx, theme_color(g->trail));
  graphics_context_set_stroke_width(ctx, 2);
  int16_t on = 4, period = s_j.sleeping ? 9 : 6;
  for (int16_t x = g->trail_x0; x < g->trail_x1; x += period) {
    int16_t e = x + on < g->trail_x1 ? x + on : g->trail_x1;
    graphics_draw_line(ctx, GPoint(x, trail_y(g, x)), GPoint(e, trail_y(g, e)));
  }
  draw_flag(ctx, GPoint(g->trail_x1, trail_y(g, g->trail_x1) + 1));

  draw_bottom_centred(ctx, s_camp, g->camp.x, g->camp.y);

  /* Last night's sleep by the campfire, whole hours. */
  char buf[8];
  if (s_j.sleep_secs <= 0) {
    snprintf(buf, sizeof(buf), "\xE2\x80\x94");
  } else {
    snprintf(buf, sizeof(buf), "%ldh", (long)((s_j.sleep_secs + 1800) / 3600));
  }
  text_draw(ctx, buf, TEXT_18, g->sleep_label, TEXT_CENTRE, ink);

  /* Adventurer on the trail: walk frames while sliding (advanced by
   * distance so the feet match the ground), idle otherwise. Today's
   * steps travel with them at chest height, on the side facing open
   * trail: ahead of them for most of the walk, behind them near the
   * flag so the label never runs into it. */
  int16_t x = g->walk_x0
            + (int16_t)((int64_t)(g->walk_x1 - g->walk_x0) * s_j.p_current / TRAIL_MAX);
  int16_t ground = trail_y(g, x) + 2;
  GBitmap *frame = s_idle;
  if (s_j.slide && !s_j.sleeping) {
    frame = s_walk[(x / STRIDE_PX) % 3];
  }
  draw_bottom_centred(ctx, frame, x, ground);
  bool ahead = (x - g->walk_x0) * 3 < (g->walk_x1 - g->walk_x0) * 2;
  GPoint at = GPoint(ahead ? x + LABEL_GAP : x - LABEL_GAP, ground - 15);
  text_draw_halo(ctx, trail_label, TEXT_18, at, ahead ? TEXT_LEFT : TEXT_RIGHT,
                 ink, theme_color(g->ground_bg));

  if (s_j.sleeping) {
    graphics_context_set_text_color(ctx, ink);
    graphics_draw_text(ctx, "z", fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD),
      GRect(x + 8, ground - 44, 14, 22),
      GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  }
}
