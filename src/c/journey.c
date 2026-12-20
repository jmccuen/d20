/*
 * journey.c — campfire, winding trail, adventurer with torch, goal flag.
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

/* Sprite sizes from tools/gen_icons.py. */
#define TORCH_W           26
#define TORCH_H           46
#define TORCH_STATES       5
#define CAMP_H            40
#define CAMP_CORE_Y       22   /* centre of the campfire flame's pale belly */

/* Centre of each torch flame's body, from the top of the frame, where
 * the battery number goes (the flame shrinks as the battery drops). */
static const int8_t s_torch_core_y[TORCH_STATES] = { 20, 21, 22, 24, 26 };

/* Flag banner. */
#define FLAG_H            17
#define FLAG_NOTCH         5

static struct {
  Layer      *layer;
  JourneyGeom g;
  int32_t     steps;
  int32_t     goal;
  bool        sleeping;
  int32_t     sleep_secs;
  uint8_t     battery;

  int32_t     p_current;
  int32_t     p_target;
  int32_t     p_start;
  Animation  *slide;
} s_j;

static GBitmap *s_idle;
static GBitmap *s_walk[3];
static GBitmap *s_camp;
static GBitmap *s_torch_sheet;
static GBitmap *s_torch[TORCH_STATES];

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
  s_j.battery = 100;

  s_idle    = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_MAGE_IDLE);
  s_walk[0] = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_MAGE_WALK_1);
  s_walk[1] = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_MAGE_WALK_2);
  s_walk[2] = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_MAGE_WALK_3);
  s_camp    = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_CAMPFIRE);
  s_torch_sheet = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_TORCH);
  for (int i = 0; i < TORCH_STATES; i++) {
    s_torch[i] = s_torch_sheet
      ? gbitmap_create_as_sub_bitmap(s_torch_sheet, GRect(i * TORCH_W, 0, TORCH_W, TORCH_H))
      : NULL;
  }
}

void journey_deinit(void) {
  if (s_j.slide) {
    animation_unschedule(s_j.slide);
    s_j.slide = NULL;
  }
  s_j.layer = NULL;
  /* Sub-bitmaps share data with their parent: destroy them first. */
  for (int i = 0; i < TORCH_STATES; i++) {
    if (s_torch[i]) { gbitmap_destroy(s_torch[i]); s_torch[i] = NULL; }
  }
  if (s_torch_sheet) { gbitmap_destroy(s_torch_sheet); s_torch_sheet = NULL; }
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

void journey_set_battery(uint8_t pct) {
  if (pct > 100) pct = 100;
  if (pct == s_j.battery) return;
  s_j.battery = pct;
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

/* Torch look for a battery percentage: one per 20%. */
static uint8_t torch_state(uint8_t pct) {
  if (pct >= 80) return 0;
  if (pct >= 60) return 1;
  if (pct >= 40) return 2;
  if (pct >= 20) return 3;
  return 4;
}

/* The adventurer's position and the ground under their feet. */
static int16_t walker_x(const JourneyGeom *g) {
  return g->walk_x0
       + (int16_t)((int64_t)(g->walk_x1 - g->walk_x0) * s_j.p_current / TRAIL_MAX);
}

/* Top-left of the torch frame, for the adventurer at x. */
static GPoint torch_origin(const JourneyGeom *g, int16_t x) {
  int16_t ground = trail_y(g, x) + 2;
  return GPoint(x + g->torch_dx - TORCH_W / 2, ground - g->torch_lift - TORCH_H);
}

void journey_draw_glow(GContext *ctx) {
  const JourneyGeom *g = &s_j.g;
  GPoint o = torch_origin(g, walker_x(g));
  GPoint c = GPoint(o.x + TORCH_W / 2, o.y + 18);
  /* Solid near the flame, a dithered fringe beyond it; both shrink as
   * the battery drops, so a dying torch lights almost nothing. */
  int16_t outer = 9 + s_j.battery * 21 / 100;
  int16_t inner = outer * 11 / 20;
  int32_t o2 = (int32_t)outer * outer, i2 = (int32_t)inner * inner;
  GRect k = g->glow_clip;
  graphics_context_set_stroke_color(ctx, theme_color(g->glow));
  for (int16_t dy = -outer; dy <= outer; dy++) {
    int16_t y = c.y + dy;
    if (y < k.origin.y || y >= k.origin.y + k.size.h) continue;
    for (int16_t dx = -outer; dx <= outer; dx++) {
      int16_t x = c.x + dx;
      if (x < k.origin.x || x >= k.origin.x + k.size.w) continue;
      int32_t d2 = (int32_t)dx * dx + (int32_t)dy * dy;
      if (d2 > o2) continue;
      if (g->glow_hole_r > 0) {
        int32_t hx = x - g->glow_hole_c.x, hy = y - g->glow_hole_c.y;
        if (hx * hx + hy * hy <= (int32_t)g->glow_hole_r * g->glow_hole_r) continue;
      }
      if (d2 > i2 && ((x + y) & 1)) continue;
      graphics_draw_pixel(ctx, GPoint(x, y));
    }
  }
}

/* Goal flag: a pole with a swallowtail banner in the theme accent,
 * flying away from the trail, today's steps written on it. */
static void draw_flag(GContext *ctx, GPoint foot, int16_t top, const char *label) {
  TextSize size = TEXT_18;
  int16_t tw = text_width(label, size);
  if (tw > 34) { size = TEXT_14; tw = text_width(label, size); }
  int16_t w = tw + 10 + FLAG_NOTCH;

  graphics_context_set_stroke_color(ctx, GColorBlack);
  graphics_context_set_stroke_width(ctx, 2);
  graphics_draw_line(ctx, foot, GPoint(foot.x, top - 2));

  int16_t x0 = foot.x + 1, x1 = foot.x + w;
  GPoint pts[5] = {
    GPoint(x0, top),
    GPoint(x1, top),
    GPoint(x1 - FLAG_NOTCH, top + FLAG_H / 2),
    GPoint(x1, top + FLAG_H - 1),
    GPoint(x0, top + FLAG_H - 1),
  };
  GPathInfo info = { .num_points = 5, .points = pts };
  GPath *path = gpath_create(&info);
  if (path) {
    graphics_context_set_fill_color(ctx, theme_color(THEME_ACCENT));
    gpath_draw_filled(ctx, path);
    graphics_context_set_stroke_width(ctx, 1);
    gpath_draw_outline(ctx, path);
    gpath_destroy(path);
  }
  text_draw(ctx, label, size, GPoint(x0 + (w - FLAG_NOTCH) / 2, top + FLAG_H / 2),
            TEXT_CENTRE, theme_color(THEME_ACCENT_INK));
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
  draw_flag(ctx, GPoint(g->trail_x1, trail_y(g, g->trail_x1) + 1), g->flag_top,
            trail_label);

  /* The campfire, last night's sleep (whole hours) in its flame. */
  draw_bottom_centred(ctx, s_camp, g->camp.x, g->camp.y);
  char buf[8];
  if (s_j.sleep_secs <= 0) {
    snprintf(buf, sizeof(buf), "\xE2\x80\x94");
  } else {
    snprintf(buf, sizeof(buf), "%ldh", (long)((s_j.sleep_secs + 1800) / 3600));
  }
  text_draw(ctx, buf, strlen(buf) > 2 ? TEXT_14 : TEXT_18,
            GPoint(g->camp.x, g->camp.y - CAMP_H + CAMP_CORE_Y), TEXT_CENTRE,
            GColorBlack);

  /* Adventurer on the trail: walk frames while sliding (advanced by
   * distance so the feet match the ground), idle otherwise. */
  int16_t x = walker_x(g);
  int16_t ground = trail_y(g, x) + 2;
  GBitmap *frame = s_idle;
  if (s_j.slide && !s_j.sleeping) {
    frame = s_walk[(x / STRIDE_PX) % 3];
  }
  draw_bottom_centred(ctx, frame, x, ground);

  /* The torch in their hand, the battery burning in its flame: black on
   * the bright flames, white on the last, dark red one. */
  uint8_t st = torch_state(s_j.battery);
  GPoint o = torch_origin(g, x);
  if (s_torch[st]) {
    graphics_context_set_compositing_mode(ctx, GCompOpSet);
    graphics_draw_bitmap_in_rect(ctx, s_torch[st], GRect(o.x, o.y, TORCH_W, TORCH_H));
  }
  char pct[6];
  snprintf(pct, sizeof(pct), "%d", s_j.battery);
  text_draw(ctx, pct, strlen(pct) > 2 ? TEXT_14 : TEXT_18,
            GPoint(o.x + TORCH_W / 2, o.y + s_torch_core_y[st]), TEXT_CENTRE,
            st == TORCH_STATES - 1 ? GColorWhite : GColorBlack);

  if (s_j.sleeping) {
    graphics_context_set_text_color(ctx, ink);
    graphics_draw_text(ctx, "z", fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD),
      GRect(x - 18, ground - 44, 14, 22),
      GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  }
}
