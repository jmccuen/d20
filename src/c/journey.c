/*
 * journey.c — two camps, the winding trail between them, the adventurer,
 * and the goal flag.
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
#define CAMP_H            44
#define CAMP_SMOKE_Y      11   /* centre of the smoke plume's head, from the top */
#define FIRE_W            36
#define FIRE_H            40
#define FIRE_STATES        5   /* one flame per 20% of battery */

/* Centre of each flame's body, from the top of the frame, where the
 * battery number goes (the flame shrinks as the battery drops). */
static const int8_t s_fire_core_y[FIRE_STATES] = { 27, 25, 23, 22, 20 };

/* Flag banner. */
#define FLAG_H            17
#define FLAG_H_SMALL      15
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
static GBitmap *s_fire_sheet;
static GBitmap *s_fire[FIRE_STATES];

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
  s_fire_sheet = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_BONFIRE);
  for (int i = 0; i < FIRE_STATES; i++) {
    s_fire[i] = s_fire_sheet
      ? gbitmap_create_as_sub_bitmap(s_fire_sheet, GRect(i * FIRE_W, 0, FIRE_W, FIRE_H))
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
  for (int i = 0; i < FIRE_STATES; i++) {
    if (s_fire[i]) { gbitmap_destroy(s_fire[i]); s_fire[i] = NULL; }
  }
  if (s_fire_sheet) { gbitmap_destroy(s_fire_sheet); s_fire_sheet = NULL; }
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

/* A point on the trail, t = 0 (first camp) .. TRAIL_MAX (second camp). */
static GPoint trail_point(const JourneyGeom *g, int32_t t) {
  if (g->arc) {
    int32_t deg10 = g->arc_a0 * 10 + (int32_t)(g->arc_a1 - g->arc_a0) * 10 * t / TRAIL_MAX;
    int32_t a = deg10 * TRIG_MAX_ANGLE / 3600;
    int32_t r = g->arc_r
              + (int32_t)g->arc_amp * cos_lookup(a * g->arc_waves) / TRIG_MAX_RATIO;
    return GPoint(g->arc_c.x + (int16_t)(r * cos_lookup(a) / TRIG_MAX_RATIO),
                  g->arc_c.y + (int16_t)(r * sin_lookup(a) / TRIG_MAX_RATIO));
  }
  int16_t x = g->trail_x0 + (int16_t)((int32_t)(g->trail_x1 - g->trail_x0) * t / TRAIL_MAX);
  int32_t a = (int32_t)(x - g->low_x) * TRIG_MAX_ANGLE / g->period;
  return GPoint(x, g->mid + (int16_t)((int32_t)g->amp * cos_lookup(a) / TRIG_MAX_RATIO));
}

/* Trail length in px, near enough for dash spacing and the walk cycle. */
static int16_t trail_length(const JourneyGeom *g) {
  if (!g->arc) return g->trail_x1 - g->trail_x0;
  int32_t span = g->arc_a1 - g->arc_a0;
  if (span < 0) span = -span;
  return (int16_t)(span * g->arc_r * 2 * 355 / 113 / 360);
}

/* Flame for a battery percentage: one per 20%. */
static uint8_t fire_state(uint8_t pct) {
  uint8_t st = pct / 20;
  return st >= FIRE_STATES ? FIRE_STATES - 1 : st;
}

static bool walking(void) {
  return s_j.slide && !s_j.sleeping;
}

/* Where the adventurer stands: bottom-centre of the sprite. */
static int32_t walker_t(const JourneyGeom *g) {
  return g->walk_t0 + (int32_t)(g->walk_t1 - g->walk_t0) * s_j.p_current / TRAIL_MAX;
}

void journey_draw_glow(GContext *ctx) {
  const JourneyGeom *g = &s_j.g;
  GPoint c = GPoint(g->fire.x, g->fire.y - 17);
  /* Firelight: solid near the flame, a dithered fringe beyond it; both
   * shrink as the battery drops, so a dying fire lights almost nothing. */
  int16_t outer = 13 + s_j.battery * 17 / 100;
  int16_t inner = outer * 12 / 20;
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

/* Goal flag: a pole planted in the second camp's fire, with a
 * swallowtail banner in the theme accent, today's steps written on it.
 * `foot` is where the pole meets the ground. */
static void draw_flag(GContext *ctx, const JourneyGeom *g, GPoint foot,
                      const char *label) {
  TextSize size = g->flag_small ? TEXT_14 : TEXT_18;
  int16_t tw = text_width(label, size);
  if (tw > 34 && size != TEXT_14) { size = TEXT_14; tw = text_width(label, size); }
  int16_t h = size == TEXT_14 ? FLAG_H_SMALL : FLAG_H;
  int16_t w = tw + 9 + FLAG_NOTCH;
  int16_t top = foot.y - g->flag_rise;
  int16_t d = g->flag_dir < 0 ? -1 : 1;

  graphics_context_set_stroke_color(ctx, GColorBlack);
  graphics_context_set_stroke_width(ctx, 2);
  graphics_draw_line(ctx, foot, GPoint(foot.x, top - 2));

  /* x0 at the pole, x1 at the swallowtail. */
  int16_t x0 = foot.x + d, x1 = foot.x + d * w;
  GPoint pts[5] = {
    GPoint(x0, top),
    GPoint(x1, top),
    GPoint(x1 - d * FLAG_NOTCH, top + h / 2),
    GPoint(x1, top + h - 1),
    GPoint(x0, top + h - 1),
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
  text_draw(ctx, label, size,
            GPoint(x0 + d * (w - FLAG_NOTCH) / 2, top + h / 2),
            TEXT_CENTRE, theme_color(THEME_ACCENT_INK));
}

void journey_draw(GContext *ctx, const char *trail_label) {
  const JourneyGeom *g = &s_j.g;
  GColor ink = theme_color(g->ink);

  /* Trail: a worn path of short dashes. Sparser while sleeping. */
  graphics_context_set_stroke_color(ctx, theme_color(g->trail));
  graphics_context_set_stroke_width(ctx, 2);
  int16_t len = trail_length(g);
  int16_t on = 3, period = s_j.sleeping ? 11 : 8;
  for (int16_t d = 0; d < len; d += period) {
    int16_t e = d + on < len ? d + on : len;
    graphics_draw_line(ctx, trail_point(g, (int32_t)d * TRAIL_MAX / len),
                       trail_point(g, (int32_t)e * TRAIL_MAX / len));
  }

  /* The camp at the end of the trail. The flag first, so its pole stands
   * in the fire; then the fire, the battery burning in its flame: black
   * on the bright flames, white on the last, dark red one. */
  draw_flag(ctx, g, GPoint(g->fire.x + g->flag_dx, g->fire.y - 5), trail_label);
  uint8_t st = fire_state(s_j.battery);
  draw_bottom_centred(ctx, s_fire[st], g->fire.x, g->fire.y);
  char pct[6];
  snprintf(pct, sizeof(pct), "%d", s_j.battery);
  text_draw(ctx, pct, (st >= 2 && strlen(pct) < 3) ? TEXT_18 : TEXT_14,
            GPoint(g->fire.x, g->fire.y - FIRE_H + s_fire_core_y[st]), TEXT_CENTRE,
            st == 0 ? GColorWhite : GColorBlack);

  /* The burnt-out campfire, last night's sleep (whole hours) in its
   * smoke: fixed black on the fixed grey plume. */
  draw_bottom_centred(ctx, s_camp, g->camp.x, g->camp.y);
  char buf[8];
  if (s_j.sleep_secs <= 0) {
    snprintf(buf, sizeof(buf), "\xE2\x80\x94");
  } else {
    snprintf(buf, sizeof(buf), "%ldh", (long)((s_j.sleep_secs + 1800) / 3600));
  }
  text_draw(ctx, buf, strlen(buf) > 2 ? TEXT_14 : TEXT_18,
            GPoint(g->camp.x, g->camp.y - CAMP_H + CAMP_SMOKE_Y), TEXT_CENTRE,
            GColorBlack);

  /* Adventurer on the trail: walk frames while sliding (advanced by
   * distance so the feet match the ground), idle otherwise. */
  GPoint foot = trail_point(g, walker_t(g));
  foot.y += 2;
  GBitmap *frame = s_idle;
  if (walking()) {
    int32_t walked = (int32_t)len * walker_t(g) / TRAIL_MAX;
    frame = s_walk[(walked / STRIDE_PX) % 3];
  }
  draw_bottom_centred(ctx, frame, foot.x, foot.y);

  if (s_j.sleeping) {
    graphics_context_set_text_color(ctx, ink);
    graphics_draw_text(ctx, "z", fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD),
      GRect(foot.x + 8, foot.y - 44, 14, 22),
      GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  }
}
