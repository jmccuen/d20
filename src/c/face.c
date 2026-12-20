/*
 * face.c — owns FaceState and the layer tree.
 *
 * The face_on_* functions update FaceState, then either mark the
 * affected layers dirty or hand off to an animation. Layer update_procs
 * read from s_state and the static Die instances and dispatch to the
 * module draw functions. All colours come from theme.c.
 *
 * Animations:
 *   - Hour tick   -> TUMBLE_QUICK on the hour die (rolls over, one extra turn)
 *   - Minute tick -> TUMBLE_SHAKE on whichever minute die changed
 *   - Tap         -> physics_throw: all three dice rolled across the tray
 *   - journey.c owns its own slide animations for step/sleep updates.
 */

#include "face.h"
#include "die.h"
#include "journey.h"
#include "physics.h"
#include "settings.h"
#include "theme.h"
#include "tumble.h"
#include "widgets.h"

/* --- State -------------------------------------------------------------- */

typedef struct {
  int8_t   hour;          /* 1..12 */
  int8_t   minute;        /* 0..59 */
  int16_t  day_of_year;
  char     date_str[16];  /* e.g. "26 May" */

  int16_t  heart_rate;    /* BPM, 0 when unavailable */
  uint8_t  battery_pct;
  bool     bluetooth;
  bool     sleeping;

  int32_t  steps;
  int32_t  distance_m;    /* walked today, metres */

  bool     have_weather;
  int16_t  weather_temp_c;
} FaceState;

static FaceState s_state;

/* Layout, 228 px total. Sections butt up without overlap. */
#define RIBBON_H   28
#define STAGE_Y    28
#define STAGE_H   128
#define INFO_Y    156
#define INFO_H     72

/* Tray frame thickness; the felt is inset by this much. */
#define TRAY_INSET  6

static Layer *s_bg_layer;
static Layer *s_ribbon_layer;
static Layer *s_dice_layer;
static Layer *s_info_layer;

static Die s_hour_die;
static Die s_tens_die;
static Die s_ones_die;

static TumbleHandle s_hour_tumble;
static TumbleHandle s_tens_tumble;
static TumbleHandle s_ones_tumble;

/* False during the initial state push from main.c so the dice snap into
 * their first values without an animation. Flipped to true at the end of
 * the first face_on_tick so subsequent ticks and taps animate. */
static bool s_warm;

/* Dev-only auto-roll: fires face_on_tap every DEBUG_AUTO_ROLL_MS so the
 * throw is visible without the emulator's tap simulator. Comment out for
 * production builds. */
#define DEBUG_AUTO_ROLL
#define DEBUG_AUTO_ROLL_MS 5000

#ifdef DEBUG_AUTO_ROLL
static AppTimer *s_debug_timer;

static void debug_roll_fire(void *context);

static void debug_roll_schedule(void) {
  s_debug_timer = app_timer_register(DEBUG_AUTO_ROLL_MS, debug_roll_fire, NULL);
}

static void debug_roll_fire(void *context) {
  APP_LOG(APP_LOG_LEVEL_INFO, "auto-roll tick: heap %u free",
          (unsigned)heap_bytes_free());
  face_on_tap(0, 0);
  debug_roll_schedule();
}
#endif

/* --- Readouts ----------------------------------------------------------- */

/* "28°" in the user's unit, or an em dash before the first report. */
static void format_temp(char *buf, size_t n) {
  if (!s_state.have_weather) {
    snprintf(buf, n, "\xE2\x80\x94");
    return;
  }
  int t = s_state.weather_temp_c;
  if (settings_get()->temp_unit == TEMP_UNIT_F) {
    t = (t * 9 + (t >= 0 ? 2 : -2)) / 5 + 32;
  }
  snprintf(buf, n, "%d\xC2\xB0", t);
}

/* One decimal under 10 ("1.2k", "3.4km"), whole numbers above
 * ("12k", "15km"), so labels stay short. */
static void format_scaled(char *buf, size_t n, int32_t tenths,
                          const char *suffix) {
  if (tenths < 0) tenths = 0;
  if (tenths < 100) {
    snprintf(buf, n, "%ld.%ld%s", (long)(tenths / 10), (long)(tenths % 10), suffix);
  } else {
    snprintf(buf, n, "%ld%s", (long)((tenths + 5) / 10), suffix);
  }
}

static void format_trail(char *buf, size_t n) {
  switch (settings_get()->dist_unit) {
    case DIST_UNIT_KM:
      format_scaled(buf, n, s_state.distance_m / 100, "km");
      break;
    case DIST_UNIT_MI:
      /* 1 mi = 1609.344 m -> tenths of a mile = m / 160.9 */
      format_scaled(buf, n, s_state.distance_m * 10 / 1609, "mi");
      break;
    default:
      if (s_state.steps < 1000) {
        snprintf(buf, n, "%ld", (long)(s_state.steps < 0 ? 0 : s_state.steps));
      } else {
        format_scaled(buf, n, s_state.steps / 100, "k");
      }
      break;
  }
}

/* --- Update procs ------------------------------------------------------- */

static void bg_update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  graphics_context_set_fill_color(ctx, theme_color(THEME_BG_EDGE));
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  graphics_context_set_fill_color(ctx, theme_color(THEME_BG_BODY));
  graphics_fill_rect(ctx, GRect(2, 2, b.size.w - 4, b.size.h - 4), 3, GCornersAll);
}

static void dice_stage_update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);

  graphics_context_set_fill_color(ctx, theme_color(THEME_TRAY_FRAME));
  graphics_fill_rect(ctx, b, 6, GCornersAll);
  graphics_context_set_fill_color(ctx, theme_color(THEME_TRAY_FELT));
  graphics_fill_rect(ctx,
    GRect(TRAY_INSET, TRAY_INSET, b.size.w - 2 * TRAY_INSET, b.size.h - 2 * TRAY_INSET),
    4, GCornersAll);

  /* All shadows first so no shadow lands on another die. Then the dice,
   * tens before ones: the ones die can overlap the tens die. */
  die_draw_shadow(ctx, &s_hour_die);
  die_draw_shadow(ctx, &s_tens_die);
  die_draw_shadow(ctx, &s_ones_die);
  die_draw(ctx, &s_hour_die);
  die_draw(ctx, &s_tens_die);
  die_draw(ctx, &s_ones_die);
}

static void ribbon_update(Layer *layer, GContext *ctx) {
  widgets_draw_ribbon(ctx, layer_get_bounds(layer),
                      s_state.day_of_year, s_state.date_str,
                      s_state.bluetooth);
}

static void info_update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);

  /* Panel the info widgets sit on. */
  graphics_context_set_fill_color(ctx, theme_color(THEME_BG_PANEL));
  graphics_fill_rect(ctx, GRect(4, 3, b.size.w - 8, b.size.h - 7), 4, GCornersAll);

  char temp[12], trail[12];
  format_temp(temp, sizeof(temp));
  format_trail(trail, sizeof(trail));
  journey_draw(ctx, b, temp, trail);
  widgets_draw_heart(ctx, GPoint(24, 19), s_state.heart_rate);
  widgets_draw_torch(ctx, GPoint(b.size.w - 26, b.size.h / 2 - 1),
                     s_state.battery_pct);
}

/* --- Settings ----------------------------------------------------------- */

static void apply_settings(void) {
  const Settings *s = settings_get();
  theme_set(s->theme, s->dice_style);
  widgets_apply_theme(s->familiar);
  journey_set_goal(s->step_goal);
}

static void redraw_all(void) {
  layer_mark_dirty(s_bg_layer);
  layer_mark_dirty(s_ribbon_layer);
  layer_mark_dirty(s_dice_layer);
  layer_mark_dirty(s_info_layer);
}

/* --- Init / deinit ------------------------------------------------------ */

void face_init(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(root);

  APP_LOG(APP_LOG_LEVEL_INFO, "face_init begin: heap %u free",
          (unsigned)heap_bytes_free());

  settings_load();
  theme_set(settings_get()->theme, settings_get()->dice_style);
  window_set_background_color(window, theme_color(THEME_BG_BODY));

  /* Defaults — overwritten by the initial push from main.c. */
  s_state.hour        = 12;
  s_state.minute      = 0;
  s_state.battery_pct = 100;
  s_state.bluetooth   = true;

  s_bg_layer = layer_create(bounds);
  layer_set_update_proc(s_bg_layer, bg_update);
  layer_add_child(root, s_bg_layer);

  s_ribbon_layer = layer_create(GRect(0, 0, bounds.size.w, RIBBON_H));
  layer_set_update_proc(s_ribbon_layer, ribbon_update);
  layer_add_child(root, s_ribbon_layer);

  /* Dice stage — one shared layer for the tray and all three dice.
   * Die centres are stage-local. The hour die anchors the left; the two
   * minute dice stack on the right, read top (tens) to bottom (ones). */
  s_dice_layer = layer_create(GRect(0, STAGE_Y, bounds.size.w, STAGE_H));
  layer_set_update_proc(s_dice_layer, dice_stage_update);
  layer_add_child(root, s_dice_layer);

  die_init(&s_hour_die, DIE_HOUR, GPoint(62, 62), 46, 12);
  die_init(&s_tens_die, DIE_TENS, GPoint(150, 37), 27, 0);
  die_init(&s_ones_die, DIE_ONES, GPoint(150, 90), 27, 0);

  s_info_layer = layer_create(GRect(0, INFO_Y, bounds.size.w, INFO_H));
  layer_set_update_proc(s_info_layer, info_update);
  layer_add_child(root, s_info_layer);

  tumble_init(&s_hour_tumble, &s_hour_die, s_dice_layer);
  tumble_init(&s_tens_tumble, &s_tens_die, s_dice_layer);
  tumble_init(&s_ones_tumble, &s_ones_die, s_dice_layer);

  physics_init(s_dice_layer, &s_hour_die, &s_tens_die, &s_ones_die,
               GRect(TRAY_INSET, TRAY_INSET,
                     bounds.size.w - 2 * TRAY_INSET, STAGE_H - 2 * TRAY_INSET));

  widgets_init();
  journey_init(s_info_layer, settings_get()->step_goal);
  apply_settings();
  APP_LOG(APP_LOG_LEVEL_INFO, "face_init done: heap %u free",
          (unsigned)heap_bytes_free());

  s_warm = false;

#ifdef DEBUG_AUTO_ROLL
  debug_roll_schedule();
#endif
}

void face_deinit(void) {
#ifdef DEBUG_AUTO_ROLL
  if (s_debug_timer) {
    app_timer_cancel(s_debug_timer);
    s_debug_timer = NULL;
  }
#endif
  journey_deinit();
  widgets_deinit();
  physics_deinit();
  tumble_cancel(&s_ones_tumble);
  tumble_cancel(&s_tens_tumble);
  tumble_cancel(&s_hour_tumble);
  layer_destroy(s_info_layer);
  layer_destroy(s_dice_layer);
  layer_destroy(s_ribbon_layer);
  layer_destroy(s_bg_layer);
}

/* --- Event handlers ----------------------------------------------------- */

static void update_die(Die *die, TumbleHandle *h, TumbleKind kind,
                       int16_t value) {
  if (die->value == value) return;
  if (s_warm) {
    tumble_start(h, kind, value);
  } else {
    die_set_value(die, value);
    layer_mark_dirty(s_dice_layer);
  }
}

static void poll_health(void) {
#if defined(PBL_HEALTH)
  s_state.steps = (int32_t)health_service_sum_today(HealthMetricStepCount);
  s_state.distance_m =
    (int32_t)health_service_sum_today(HealthMetricWalkedDistanceMeters);
  journey_set_steps(s_state.steps);
  journey_set_sleep_seconds(
    (int32_t)health_service_sum_today(HealthMetricSleepSeconds));
  layer_mark_dirty(s_info_layer);
#endif
}

void face_on_tick(struct tm *tt, TimeUnits units_changed) {
  int new_hour = tt->tm_hour % 12;
  if (new_hour == 0) new_hour = 12;
  int new_minute = tt->tm_min;

  /* While a throw is in flight physics owns the dice. It settles on the
   * time sampled at the tap; the next tick catches up if the minute
   * moved meanwhile (at most one minute stale). */
  if (!physics_is_active()) {
    update_die(&s_hour_die, &s_hour_tumble, TUMBLE_QUICK, new_hour);
    update_die(&s_tens_die, &s_tens_tumble, TUMBLE_SHAKE, new_minute / 10);
    update_die(&s_ones_die, &s_ones_tumble, TUMBLE_SHAKE, new_minute % 10);
  }
  s_state.hour = new_hour;
  s_state.minute = new_minute;

  if ((units_changed & DAY_UNIT) || s_state.date_str[0] == '\0') {
    s_state.day_of_year = tt->tm_yday + 1;
    strftime(s_state.date_str, sizeof(s_state.date_str), "%d %b", tt);
    layer_mark_dirty(s_ribbon_layer);
  }

  poll_health();
  s_warm = true;
}

void face_on_battery(BatteryChargeState s) {
  s_state.battery_pct = s.charge_percent;
  layer_mark_dirty(s_info_layer);
}

#if defined(PBL_HEALTH)
void face_on_health(HealthEventType event) {
  switch (event) {
    case HealthEventHeartRateUpdate:
      s_state.heart_rate =
        (int16_t)health_service_peek_current_value(HealthMetricHeartRateBPM);
      layer_mark_dirty(s_info_layer);
      break;
    case HealthEventSleepUpdate: {
      HealthActivityMask mask = health_service_peek_current_activities();
      s_state.sleeping = (mask & (HealthActivitySleep | HealthActivityRestfulSleep)) != 0;
      journey_set_sleeping(s_state.sleeping);
      break;
    }
    case HealthEventMovementUpdate:
      poll_health();
      break;
    default:
      break;
  }
}
#endif

void face_on_tap(AccelAxisType axis, int32_t direction) {
  if (!s_warm) return;
  if (physics_is_active()) return;  /* let an in-flight throw finish */

  /* Time-sampling rule: snapshot the wall clock once; all three dice
   * settle on this exact time. Cancel clock rolls first so they don't
   * fight physics for the dice. */
  tumble_cancel(&s_hour_tumble);
  tumble_cancel(&s_tens_tumble);
  tumble_cancel(&s_ones_tumble);

  time_t now = time(NULL);
  struct tm *tm_now = localtime(&now);
  int hour = tm_now->tm_hour % 12;
  if (hour == 0) hour = 12;
  int minute = tm_now->tm_min;

  physics_throw(hour, minute / 10, minute % 10);
}

void face_on_bluetooth(bool connected) {
  s_state.bluetooth = connected;
  layer_mark_dirty(s_ribbon_layer);
}

void face_on_weather(int16_t temp_c) {
  s_state.have_weather = true;
  s_state.weather_temp_c = temp_c;
  layer_mark_dirty(s_info_layer);
}

void face_on_settings(DictionaryIterator *iter) {
  if (!settings_apply(iter)) return;
  apply_settings();
  redraw_all();
}
