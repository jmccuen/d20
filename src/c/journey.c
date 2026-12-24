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
 *
 * Each object in the scene has a rectangle it stays inside (the *_rect
 * functions). A change marks only its object's rectangle for repainting,
 * and drawing skips the objects that do not touch the rectangle being
 * repainted.
 */

#include "journey.h"
#include "paint.h"
#include "platform.h"
#include "text.h"
#include "theme.h"

#define TRAIL_MAX       10000
#define SLIDE_STEP_MS     800
#define SLIDE_SLEEP_MS   1400

/* Walk frames advance every this many px of travel. */
#define STRIDE_PX          5
#define WALK_MIN_PX        4   /* shortest walk worth animating */

#define FIRE_STATES        5   /* one flame per 20% of battery */
#define WALKER_W          34   /* the widest adventurer frame */

/* Sprite sizes from tools/gen_icons.py, and what goes with them:
 *   CAMP_SMOKE_Y   centre of the smoke plume's head, from the top
 *   CAMP_EMBERS_Y  the sprite from here down is the fire without its smoke
 *   s_fire_core_y  centre of each flame's body, from the top of the frame,
 *                  where the battery number goes (the flame shrinks as the
 *                  battery drops)
 *   GLOW_*         firelight radius: at an empty battery, and what a full
 *                  one adds
 *   NUMBER_SIZE    the numbers written in the smoke and the flame */
#if SMALL_SCREEN
#define FIRE_W            33
#define FIRE_H            35
static const int8_t s_fire_core_y[FIRE_STATES] = { 24, 22, 21, 20, 18 };
#define GLOW_MIN          12
#define GLOW_SPAN         14
#define GLOW_RISE         15
#define NUMBER_SIZE       TEXT_14
#define RES_FIRE          RESOURCE_ID_IMAGE_BONFIRE_SM
#else
#define CAMP_W            34
#define CAMP_H            44
#define CAMP_SMOKE_Y      11
#define CAMP_EMBERS_Y     31
#define FIRE_W            44
#define FIRE_H            46
static const int8_t s_fire_core_y[FIRE_STATES] = { 32, 30, 28, 26, 24 };
#define GLOW_MIN          16
#define GLOW_SPAN         19
#define GLOW_RISE         20
#define NUMBER_SIZE       TEXT_18
#define RES_FIRE          RESOURCE_ID_IMAGE_BONFIRE
#endif

/* Flag banner. */
#define FLAG_H            17
#define FLAG_H_SMALL      15
#define FLAG_NOTCH         5

#define LABEL_LEN         12

static struct {
  GPoint      origin;     /* where the scene's coordinates start in the window */
  JourneyGeom g;
  int32_t     steps;
  int32_t     goal;
  bool        sleeping;
  bool        animated;
  bool        sleep_shown;
  int32_t     sleep_secs;
  uint8_t     battery;
  char        label[LABEL_LEN];   /* written on the flag */
  GRect       flag;               /* the flag's rectangle with that label */

  int32_t     p_current;
  int32_t     p_target;
  int32_t     p_start;
  Animation  *slide;
} s_j;

static GBitmap *s_idle;
static GBitmap *s_walk[3];
static GBitmap *s_camp;
static GBitmap *s_camp_embers;
static GBitmap *s_fire_sheet;
static GBitmap *s_fire[FIRE_STATES];

/* Idle and three walk frames per adventurer, in the order of the
 * Adventurer enum in settings.h. Only the chosen one is loaded. */
static const uint32_t s_who_res[][4] = {
  { RESOURCE_ID_IMAGE_MAGE_IDLE, RESOURCE_ID_IMAGE_MAGE_WALK_1, RESOURCE_ID_IMAGE_MAGE_WALK_2, RESOURCE_ID_IMAGE_MAGE_WALK_3 },
  { RESOURCE_ID_IMAGE_FIGHTER_IDLE, RESOURCE_ID_IMAGE_FIGHTER_WALK_1, RESOURCE_ID_IMAGE_FIGHTER_WALK_2, RESOURCE_ID_IMAGE_FIGHTER_WALK_3 },
  { RESOURCE_ID_IMAGE_RANGER_IDLE, RESOURCE_ID_IMAGE_RANGER_WALK_1, RESOURCE_ID_IMAGE_RANGER_WALK_2, RESOURCE_ID_IMAGE_RANGER_WALK_3 },
  { RESOURCE_ID_IMAGE_ROGUE_IDLE, RESOURCE_ID_IMAGE_ROGUE_WALK_1, RESOURCE_ID_IMAGE_ROGUE_WALK_2, RESOURCE_ID_IMAGE_ROGUE_WALK_3 },
  { RESOURCE_ID_IMAGE_CLERIC_IDLE, RESOURCE_ID_IMAGE_CLERIC_WALK_1, RESOURCE_ID_IMAGE_CLERIC_WALK_2, RESOURCE_ID_IMAGE_CLERIC_WALK_3 },
  { RESOURCE_ID_IMAGE_BARD_IDLE, RESOURCE_ID_IMAGE_BARD_WALK_1, RESOURCE_ID_IMAGE_BARD_WALK_2, RESOURCE_ID_IMAGE_BARD_WALK_3 },
};
static int s_who = -1;

/* --- Geometry ----------------------------------------------------------- */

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

/* Where the adventurer stands: bottom-centre of the sprite. */
static int32_t walker_t(const JourneyGeom *g) {
  return g->walk_t0 + (int32_t)(g->walk_t1 - g->walk_t0) * s_j.p_current / TRAIL_MAX;
}

static GPoint walker_foot(void) {
  GPoint foot = trail_point(&s_j.g, walker_t(&s_j.g));
  foot.y += 2;
  return foot;
}

/* Any frame of the adventurer standing on `foot`, and the sleeper's "z"
 * up and to the right. */
static GRect walker_rect(GPoint foot) {
  return GRect(foot.x - WALKER_W / 2 - 1, foot.y - 45, WALKER_W + 8, 46);
}

static GRect fire_rect(const JourneyGeom *g) {
  return rect_grow(GRect(g->fire.x - FIRE_W / 2, g->fire.y - FIRE_H, FIRE_W, FIRE_H), 2);
}

static GPoint glow_centre(const JourneyGeom *g) {
  return GPoint(g->fire.x, g->fire.y - GLOW_RISE);
}

/* The firelight at its widest. */
static GRect glow_rect(const JourneyGeom *g) {
  GPoint c = glow_centre(g);
  int16_t r = GLOW_MIN + GLOW_SPAN;
  return rect_clip(GRect(c.x - r, c.y - r, 2 * r + 1, 2 * r + 1), g->glow_clip);
}

#if HAS_FIRST_CAMP
static GRect camp_rect(const JourneyGeom *g) {
  return rect_grow(GRect(g->camp.x - CAMP_W / 2, g->camp.y - CAMP_H, CAMP_W, CAMP_H), 2);
}
#endif

/* Where the flag's pole meets the ground. */
static GPoint flag_foot(const JourneyGeom *g) {
  return GPoint(g->fire.x + g->flag_dx, g->fire.y - 5);
}

/* The banner for a label: its text size, and its size with the notch. */
static void flag_shape(const JourneyGeom *g, const char *label,
                       TextSize *size, int16_t *w, int16_t *h) {
  *size = g->flag_small ? TEXT_14 : TEXT_18;
  int16_t tw = text_width(label, *size);
  if (tw > 34 && *size != TEXT_14) { *size = TEXT_14; tw = text_width(label, *size); }
  *h = *size == TEXT_14 ? FLAG_H_SMALL : FLAG_H;
  *w = tw + 9 + FLAG_NOTCH;
}

/* Pole and banner. */
static GRect flag_rect(const JourneyGeom *g, const char *label) {
  TextSize size;
  int16_t w, h;
  flag_shape(g, label, &size, &w, &h);
  GPoint foot = flag_foot(g);
  int16_t tip = foot.x + (g->flag_dir < 0 ? -w : w);
  int16_t top = foot.y - g->flag_rise;
  return rect_grow(rect_of_points(GPoint(foot.x, top - 2), GPoint(tip, foot.y)), 2);
}

static void mark(GRect r) {
  paint_mark(rect_offset(r, s_j.origin));
}

/* Whole hours, as written in the smoke; -1 for no data. */
static int32_t sleep_hours(int32_t seconds) {
  return seconds <= 0 ? -1 : (seconds + 1800) / 3600;
}

/* Nothing of the first camp or the trail shows in the compact scene. */
static void mark_camp(void) {
#if HAS_FIRST_CAMP
  if (!s_j.g.compact) mark(camp_rect(&s_j.g));
#endif
}

/* --- Slide animation ---------------------------------------------------- */

/* Puts the adventurer at `p`: where they were and where they are both
 * need repainting. */
static void walker_move(int32_t p) {
  if (s_j.g.compact) {
    s_j.p_current = p;
    return;
  }
  GRect before = walker_rect(walker_foot());
  s_j.p_current = p;
  mark(rect_union(before, walker_rect(walker_foot())));
}

static void slide_update(Animation *anim, const AnimationProgress p) {
  (void)anim;
  int32_t span = s_j.p_target - s_j.p_start;
  walker_move(s_j.p_start
              + (int32_t)((int64_t)span * p / ANIMATION_NORMALIZED_MAX));
}

static void slide_teardown(Animation *anim) {
  (void)anim;
  s_j.slide = NULL;
  walker_move(s_j.p_target);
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

  Animation *anim = s_j.animated ? animation_create() : NULL;
  if (!anim) {
    walker_move(s_j.p_target);
    return;
  }
  animation_set_implementation(anim, &s_slide_impl);
  animation_set_duration(anim, duration_ms);
  animation_set_curve(anim, AnimationCurveEaseInOut);
  s_j.slide = anim;
  animation_schedule(anim);
  walker_move(from);   /* the idle frame becomes a walking one */
}

static int32_t step_target(void) {
  if (s_j.goal <= 0) return 0;
  int32_t c = s_j.steps < s_j.goal ? s_j.steps : s_j.goal;
  if (c < 0) c = 0;
  return (int32_t)((int64_t)c * TRAIL_MAX / s_j.goal);
}

/* How far the adventurer would walk to reach progress `t`, in pixels. */
static int32_t walk_px(int32_t t) {
  const JourneyGeom *g = &s_j.g;
  int32_t d = t - s_j.p_current;
  if (d < 0) d = -d;
  return (int32_t)trail_length(g) * (g->walk_t1 - g->walk_t0) / TRAIL_MAX
         * d / TRAIL_MAX;
}

/* `force`: walk there however short the way. Otherwise steps are saved
 * up until they are worth a few pixels: every walk is a second of
 * frames, and a day of step updates would be hundreds of them, each
 * moving the adventurer by a fraction of a pixel. The ends of the trail
 * are always reached. */
static void retarget(uint32_t duration_ms, bool force) {
  int32_t t = s_j.sleeping ? 0 : step_target();
  if (t == s_j.p_target) return;
  if (!force && t != 0 && t != TRAIL_MAX && walk_px(t) < WALK_MIN_PX) return;
  s_j.p_target = t;
  start_slide(duration_ms);
}

/* --- Public API --------------------------------------------------------- */

void journey_init(int32_t step_goal) {
  s_j.goal  = step_goal > 0 ? step_goal : 10000;
  s_j.battery = 100;
  s_j.animated = true;
  s_j.sleep_shown = true;

  s_who = -1;
  journey_set_adventurer(0);
#if HAS_FIRST_CAMP
  s_camp    = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_CAMPFIRE);
  s_camp_embers = s_camp
    ? gbitmap_create_as_sub_bitmap(s_camp, GRect(0, CAMP_EMBERS_Y, CAMP_W, CAMP_H - CAMP_EMBERS_Y))
    : NULL;
#endif
  s_fire_sheet = gbitmap_create_with_resource(RES_FIRE);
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
  /* Sub-bitmaps share data with their parent: destroy them first. */
  for (int i = 0; i < FIRE_STATES; i++) {
    if (s_fire[i]) { gbitmap_destroy(s_fire[i]); s_fire[i] = NULL; }
  }
  if (s_fire_sheet) { gbitmap_destroy(s_fire_sheet); s_fire_sheet = NULL; }
  if (s_camp_embers) { gbitmap_destroy(s_camp_embers); s_camp_embers = NULL; }
  s_who = -1;
  GBitmap **all[] = { &s_idle, &s_walk[0], &s_walk[1], &s_walk[2], &s_camp };
  for (unsigned i = 0; i < sizeof(all) / sizeof(all[0]); i++) {
    if (*all[i]) { gbitmap_destroy(*all[i]); *all[i] = NULL; }
  }
}

void journey_set_adventurer(uint8_t who) {
  if (who >= sizeof(s_who_res) / sizeof(s_who_res[0])) who = 0;
  if (who == s_who) return;
  s_who = who;
  GBitmap **slot[4] = { &s_idle, &s_walk[0], &s_walk[1], &s_walk[2] };
  for (int i = 0; i < 4; i++) {
    if (*slot[i]) gbitmap_destroy(*slot[i]);
    *slot[i] = gbitmap_create_with_resource(s_who_res[who][i]);
  }
  /* The whole scene: this is also called before there is a geometry to
   * find the adventurer in. */
  mark(s_j.g.scene);
}

void journey_set_geometry(const JourneyGeom *geom, GPoint origin) {
  s_j.g = *geom;
  s_j.origin = origin;
  s_j.flag = flag_rect(&s_j.g, s_j.label);
  mark(s_j.g.scene);
}

void journey_set_animated(bool animated) {
  s_j.animated = animated;
}

void journey_set_steps(int32_t steps) {
  if (steps == s_j.steps) return;
  s_j.steps = steps;
  if (!s_j.sleeping) retarget(SLIDE_STEP_MS, false);
}

void journey_set_goal(int32_t goal) {
  if (goal <= 0 || goal == s_j.goal) return;
  s_j.goal = goal;
  if (!s_j.sleeping) retarget(SLIDE_STEP_MS, false);
}

void journey_set_label(const char *label) {
  if (strncmp(label, s_j.label, LABEL_LEN) == 0) return;
  GRect before = s_j.flag;
  strncpy(s_j.label, label, LABEL_LEN - 1);
  s_j.label[LABEL_LEN - 1] = '\0';
  s_j.flag = flag_rect(&s_j.g, s_j.label);
  mark(rect_union(before, s_j.flag));
}

void journey_set_sleeping(bool sleeping) {
  if (sleeping == s_j.sleeping) return;
  s_j.sleeping = sleeping;
  if (!s_j.g.compact) mark(s_j.g.scene);   /* the whole trail thins out */
  retarget(SLIDE_SLEEP_MS, true);
}

void journey_set_sleep_shown(bool shown) {
  if (shown == s_j.sleep_shown) return;
  s_j.sleep_shown = shown;
  mark_camp();
}

void journey_set_sleep_seconds(int32_t seconds) {
  bool shown = sleep_hours(seconds) != sleep_hours(s_j.sleep_secs);
  s_j.sleep_secs = seconds;
  if (shown) mark_camp();
}

void journey_set_battery(uint8_t pct) {
  if (pct > 100) pct = 100;
  if (pct == s_j.battery) return;
  s_j.battery = pct;
  mark(rect_union(fire_rect(&s_j.g), glow_rect(&s_j.g)));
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

/* Flame for a battery percentage: one per 20%. */
static uint8_t fire_state(uint8_t pct) {
  uint8_t st = pct / 20;
  return st >= FIRE_STATES ? FIRE_STATES - 1 : st;
}

static bool walking(void) {
  return s_j.slide && !s_j.sleeping;
}

/* floor(sqrt(n)) for the small radii used here. */
static int16_t isqrt16(int32_t n) {
  int16_t r = 0;
  while ((int32_t)(r + 1) * (r + 1) <= n) r++;
  return r;
}

void journey_draw_glow(GContext *ctx, GRect clip) {
  const JourneyGeom *g = &s_j.g;
  GRect k = rect_clip(g->glow_clip, clip);
  if (!rect_touches(glow_rect(g), k)) return;
  GPoint c = glow_centre(g);
  /* Firelight: solid near the flame, a dithered fringe beyond it; both
   * shrink as the battery drops, so a dying fire lights almost nothing.
   * The solid core is drawn as one or two lines per row and only the
   * fringe pixel by pixel. */
  int16_t outer = GLOW_MIN + s_j.battery * GLOW_SPAN / 100;
  int16_t inner = outer * 12 / 20;
  int32_t o2 = (int32_t)outer * outer, i2 = (int32_t)inner * inner;
  int16_t kx0 = k.origin.x, kx1 = k.origin.x + k.size.w - 1;
  int32_t h2 = (int32_t)g->glow_hole_r * g->glow_hole_r;
  graphics_context_set_stroke_color(ctx, theme_color(g->glow));
  graphics_context_set_stroke_width(ctx, 1);
  for (int16_t dy = -outer; dy <= outer; dy++) {
    int16_t y = c.y + dy;
    if (y < k.origin.y || y >= k.origin.y + k.size.h) continue;
    int16_t wo = isqrt16(o2 - (int32_t)dy * dy);
    int16_t wi = (int32_t)dy * dy <= i2 ? isqrt16(i2 - (int32_t)dy * dy) : -1;

    /* The part of this row inside the hole (the round tray), if any. */
    int16_t hx0 = 1, hx1 = 0;
    int32_t hy = y - g->glow_hole_c.y;
    if (g->glow_hole_r > 0 && hy * hy <= h2) {
      int16_t hw = isqrt16(h2 - hy * hy);
      hx0 = g->glow_hole_c.x - hw;
      hx1 = g->glow_hole_c.x + hw;
    }

    /* Fringe: every other pixel, outside the core. */
    for (int16_t dx = -wo; dx <= wo; dx++) {
      if (dx >= -wi && dx <= wi) { dx = wi; continue; }
      int16_t x = c.x + dx;
      if (x < kx0 || x > kx1 || ((x + y) & 1)) continue;
      if (x >= hx0 && x <= hx1) continue;
      graphics_draw_pixel(ctx, GPoint(x, y));
    }

    /* Core: one line, or the two pieces either side of the hole. */
    if (wi < 0) continue;
    int16_t x0 = c.x - wi, x1 = c.x + wi;
    if (x0 < kx0) x0 = kx0;
    if (x1 > kx1) x1 = kx1;
    if (hx0 > hx1) {
      if (x0 <= x1) graphics_draw_line(ctx, GPoint(x0, y), GPoint(x1, y));
    } else {
      int16_t a1 = x1 < hx0 - 1 ? x1 : hx0 - 1;
      int16_t b0 = x0 > hx1 + 1 ? x0 : hx1 + 1;
      if (x0 <= a1) graphics_draw_line(ctx, GPoint(x0, y), GPoint(a1, y));
      if (b0 <= x1) graphics_draw_line(ctx, GPoint(b0, y), GPoint(x1, y));
    }
  }
}

/* Goal flag: a pole planted in the second camp's fire, with a
 * swallowtail banner in the theme accent, today's steps written on it. */
static void draw_flag(GContext *ctx, const JourneyGeom *g, const char *label) {
  TextSize size;
  int16_t w, h;
  flag_shape(g, label, &size, &w, &h);
  GPoint foot = flag_foot(g);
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
  GPath path = {
    .num_points = 5,
    .points     = pts,
    .rotation   = 0,
    .offset     = { 0, 0 },
  };
  graphics_context_set_fill_color(ctx, theme_color(THEME_ACCENT));
  gpath_draw_filled(ctx, &path);
  graphics_context_set_stroke_width(ctx, 1);
  gpath_draw_outline(ctx, &path);
  text_draw(ctx, label, size,
            GPoint(x0 + d * (w - FLAG_NOTCH) / 2, top + h / 2),
            TEXT_CENTRE, theme_color(THEME_ACCENT_INK));
}

void journey_draw(GContext *ctx, GRect clip) {
  const JourneyGeom *g = &s_j.g;
  GColor ink = theme_color(g->ink);

  /* Trail: a worn path of short dashes. Sparser while sleeping. */
  graphics_context_set_stroke_color(ctx, theme_color(g->trail));
  graphics_context_set_stroke_width(ctx, 2);
  int16_t len = trail_length(g);
  int16_t on = 3, period = s_j.sleeping ? 11 : 8;
  for (int16_t d = 0; d < len && !g->compact; d += period) {
    int16_t e = d + on < len ? d + on : len;
    GPoint a = trail_point(g, (int32_t)d * TRAIL_MAX / len);
    GPoint b = trail_point(g, (int32_t)e * TRAIL_MAX / len);
    if (!rect_touches(rect_grow(rect_of_points(a, b), 2), clip)) continue;
    graphics_draw_line(ctx, a, b);
  }

  /* The camp at the end of the trail. The flag first, so its pole stands
   * in the fire; then the fire, the battery burning in its flame: black
   * on the bright flames, white on the last, dark red one. */
  if (rect_touches(s_j.flag, clip)) draw_flag(ctx, g, s_j.label);
  if (rect_touches(fire_rect(g), clip)) {
    uint8_t st = fire_state(s_j.battery);
    draw_bottom_centred(ctx, s_fire[st], g->fire.x, g->fire.y);
    char pct[6];
    snprintf(pct, sizeof(pct), "%d", s_j.battery);
    text_draw(ctx, pct, NUMBER_SIZE,
              GPoint(g->fire.x, g->fire.y - FIRE_H + s_fire_core_y[st]), TEXT_CENTRE,
              st == 0 ? GColorWhite : GColorBlack);
  }

  if (g->compact) return;

#if HAS_FIRST_CAMP
  /* The burnt-out campfire, last night's sleep (whole hours) in its
   * smoke: fixed black on the fixed grey plume. */
  if (rect_touches(camp_rect(g), clip)) {
    if (s_j.sleep_shown) {
      draw_bottom_centred(ctx, s_camp, g->camp.x, g->camp.y);
      char buf[8];
      if (sleep_hours(s_j.sleep_secs) < 0) {
        snprintf(buf, sizeof(buf), "\xE2\x80\x94");
      } else {
        snprintf(buf, sizeof(buf), "%ldh", (long)sleep_hours(s_j.sleep_secs));
      }
      text_draw(ctx, buf, strlen(buf) > 2 ? TEXT_14 : NUMBER_SIZE,
                GPoint(g->camp.x, g->camp.y - CAMP_H + CAMP_SMOKE_Y), TEXT_CENTRE,
                GColorBlack);
    } else {
      draw_bottom_centred(ctx, s_camp_embers, g->camp.x, g->camp.y);
    }
  }
#endif

  /* Adventurer on the trail: walk frames while sliding (advanced by
   * distance so the feet match the ground), idle otherwise. */
  GPoint foot = walker_foot();
  if (!rect_touches(walker_rect(foot), clip)) return;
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
