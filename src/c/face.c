/*
 * face.c — owns FaceState, the layout and the layer tree.
 *
 * The face_on_* functions update FaceState, then either mark layers
 * dirty or hand off to an animation. Layer update_procs read s_state
 * and the static Die instances and dispatch to the module draw
 * functions. All colours come from theme.c; all positions come from the
 * Layout built in layout_build() — one for rectangular screens (emery),
 * one for round (gabbro).
 *
 * Animations:
 *   - Hour change   -> TUMBLE_QUICK on the hour die
 *   - Minute change -> TUMBLE_SHAKE on whichever minute die changed
 *   - Tap / shake   -> physics_throw: all three dice thrown across the tray
 *                      (if "roll on shake" is on)
 *   - Auto roll     -> a throw instead of the tumbles, every hour or every
 *                      minute, per the AUTO_ROLL setting
 *   - journey.c owns its own walk animation for step/sleep updates.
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
  int16_t  day_of_year;
  char     date_str[16];  /* e.g. "26 May" */
  char     weekday[8];    /* e.g. "Wed" */

  int16_t  heart_rate;    /* BPM, 0 when unavailable */
  uint8_t  battery_pct;
  bool     bluetooth;
  bool     sleeping;

  int32_t  steps;
  int32_t  distance_m;    /* walked today, metres */

  bool     have_weather;
  int16_t  weather_temp_c;
  uint8_t  weather_icon;  /* WeatherIcon */
} FaceState;

static FaceState s_state;

/* Last weather report, persisted so the cloud isn't blank at launch. */
#define PERSIST_WEATHER 2
typedef struct {
  int16_t temp_c;
  uint8_t icon;
} StoredWeather;

/* --- Layout ------------------------------------------------------------- */

typedef struct {
  GRect   ribbon;          /* layer frames, window coordinates */
  GRect   stage;
  GRect   info;

  GRect   felt;            /* stage coordinates */
  bool    round_tray;
  int16_t tray_frame;      /* frame thickness around the felt */

  GPoint  hour_c, tens_c, ones_c;   /* stage coordinates */
  int16_t hour_r, hour24_r, minute_r;

  /* Info-layer coordinates. */
  GRect   panel;           /* backing plate for the whole info area */
  GPoint  weather;         /* centre of the cloud frame */
  JourneyGeom journey;
  GPoint  heart;           /* round only: heart and familiar beside the */
  GPoint  familiar;        /* tray (on rectangular they are on the banner) */
} Layout;

static Layout s_lay;

static void layout_build(GRect screen) {
  Layout *L = &s_lay;
  memset(L, 0, sizeof(*L));
#if defined(PBL_ROUND)
  /* Round: date pill at the top, round tray in the middle, the cloud on
   * the upper left, heart and familiar either side of the tray, the
   * journey along the bottom chord. Built for 260 x 260 and scaled from
   * the screen size. */
  int16_t S = screen.size.w;
  #define R(v) ((int16_t)((v) * S / 260))
  L->ribbon = GRect(R(60), R(20), R(140), R(26));
  L->stage  = GRect(R(60), R(50), R(140), R(140));
  L->info   = screen;
  L->felt   = GRect(0, 0, R(140), R(140));
  L->round_tray = true;
  L->tray_frame = R(6);
  L->hour_r = R(36);  L->hour24_r = R(39);  L->minute_r = R(22);
  L->hour_c = GPoint(R(47), R(70));
  /* Minute dice staggered (tens a little left, ones a little right) so
   * the pair reads as one number rather than a column. */
  L->tens_c = GPoint(R(98), R(47));
  L->ones_c = GPoint(R(105), R(94));

  /* No plates: they get cut by the bezel. Everything sits straight on
   * the page in the page ink; only the date keeps its pill. */
  L->weather  = GPoint(R(50), R(70));
  L->heart    = GPoint(R(29), R(124));
  L->familiar = GPoint(R(231), R(124));

  /* The journey along the bottom chord. The torch is carried low so its
   * flame clears the tray; the adventurer stops short of the flag. */
  JourneyGeom *j = &L->journey;
  j->camp     = GPoint(R(82), R(236));
  j->trail_x0 = R(100);  j->trail_x1 = R(172);
  j->mid = R(237);       j->amp = R(2);
  j->period = R(60);     j->low_x = R(136);
  j->flag_top = R(206);
  j->walk_x0 = R(110);   j->walk_x1 = R(140);
  j->torch_dx = R(12);   j->torch_lift = R(5);
  j->glow_clip   = screen;
  j->glow_hole_c = GPoint(L->stage.origin.x + R(70), L->stage.origin.y + R(70));
  j->glow_hole_r = R(70);
  j->ink   = THEME_PAGE_INK;
  j->trail = THEME_PAGE_TRAIL;
  j->glow  = THEME_PAGE_GLOW;
  #undef R
#else
  /* Rectangular, 200 x 228:
   *   0  - 28   ribbon: heart, date, familiar
   *   28 - 156  dice stage (tray + all three dice)
   *   156 - 228 info: the journey scene on one panel. */
  L->ribbon = GRect(0, 0, screen.size.w, 28);
  L->stage  = GRect(0, 28, screen.size.w, 128);
  L->info   = GRect(0, 156, screen.size.w, screen.size.h - 156);
  L->tray_frame = 6;
  L->felt   = GRect(6, 6, screen.size.w - 12, 128 - 12);
  L->hour_r = 46;  L->hour24_r = 50;  L->minute_r = 27;
  L->hour_c = GPoint(62, 62);
  /* Minute dice staggered (tens a little left, ones a little right) so
   * the pair reads as one number rather than a column. */
  L->tens_c = GPoint(143, 37);
  L->ones_c = GPoint(157, 90);

  /* The info area as one scene, every number inside its object: sleep
   * in the campfire on the left, the adventurer walking the trail with
   * the battery in their torch, the steps on the goal flag, the weather
   * on the cloud above the flag. The adventurer stops short of the
   * flag, and the torch flame stays clear of the cloud. */
  int16_t w = screen.size.w;
  L->panel   = GRect(4, 3, w - 8, L->info.size.h - 7);
  L->weather = GPoint(164, 20);

  JourneyGeom *j = &L->journey;
  j->camp     = GPoint(23, 66);
  j->trail_x0 = 42;   j->trail_x1 = 148;
  j->mid = 60;        j->amp = 3;
  j->period = 110;    j->low_x = 95;
  j->flag_top = 39;
  j->walk_x0 = 54;    j->walk_x1 = 104;
  j->torch_dx = 11;   j->torch_lift = 12;
  j->glow_clip = GRect(L->panel.origin.x + 1, L->panel.origin.y + 1,
                       L->panel.size.w - 2, L->panel.size.h - 2);
  j->ink   = THEME_INK;
  j->trail = THEME_TRAIL;
  j->glow  = THEME_GLOW;
#endif
}

/* --- Layers and dice ---------------------------------------------------- */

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
 * throw is visible without the emulator's tap simulator. Uncomment for
 * emulator testing only. */
/* #define DEBUG_AUTO_ROLL */
#define DEBUG_AUTO_ROLL_MS 5000

#ifdef DEBUG_AUTO_ROLL
static AppTimer *s_debug_timer;

static void debug_roll_fire(void *context);

static void debug_roll_schedule(void) {
  s_debug_timer = app_timer_register(DEBUG_AUTO_ROLL_MS, debug_roll_fire, NULL);
}

static void debug_roll_fire(void *context) {
  face_on_tap(0, 0);
  debug_roll_schedule();
}
#endif

/* --- Readouts ----------------------------------------------------------- */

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

/* One decimal under 10 ("4.2k", "3.1km"), whole numbers above. */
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
#if defined(PBL_ROUND)
  graphics_fill_circle(ctx, grect_center_point(&b), b.size.w / 2 - 3);
#else
  graphics_fill_rect(ctx, GRect(2, 2, b.size.w - 4, b.size.h - 4), 3, GCornersAll);
#endif
}

static void dice_stage_update(Layer *layer, GContext *ctx) {
  GRect f = s_lay.felt;
  int16_t t = s_lay.tray_frame;

  graphics_context_set_antialiased(ctx, true);
  if (s_lay.round_tray) {
    GPoint c = grect_center_point(&f);
    graphics_context_set_fill_color(ctx, theme_color(THEME_TRAY_FRAME));
    graphics_fill_circle(ctx, c, f.size.w / 2);
    graphics_context_set_fill_color(ctx, theme_color(THEME_TRAY_FELT));
    graphics_fill_circle(ctx, c, f.size.w / 2 - t);
  } else {
    graphics_context_set_fill_color(ctx, theme_color(THEME_TRAY_FRAME));
    graphics_fill_rect(ctx, GRect(f.origin.x - t, f.origin.y - t,
                                  f.size.w + 2 * t, f.size.h + 2 * t), 6, GCornersAll);
    graphics_context_set_fill_color(ctx, theme_color(THEME_TRAY_FELT));
    graphics_fill_rect(ctx, f, 4, GCornersAll);
  }

  /* All shadows first so no shadow lands on another die. Then the dice,
   * tens before ones: the ones die can overlap the tens die. */
  die_draw_shadow(ctx, &s_hour_die);
  die_draw_shadow(ctx, &s_tens_die);
  die_draw_shadow(ctx, &s_ones_die);
  die_draw(ctx, &s_hour_die);
  die_draw(ctx, &s_tens_die);
  die_draw(ctx, &s_ones_die);
}

static void format_bpm(char *buf, size_t n) {
  if (s_state.heart_rate > 0) snprintf(buf, n, "%d", s_state.heart_rate);
  else snprintf(buf, n, "\xE2\x80\x94");
}

static void ribbon_update(Layer *layer, GContext *ctx) {
  char hr[8];
  format_bpm(hr, sizeof(hr));
  graphics_context_set_antialiased(ctx, true);
  widgets_draw_ribbon(ctx, layer_get_bounds(layer), s_state.day_of_year,
                      s_state.weekday, s_state.date_str, s_state.bluetooth, hr);
}

static void plate(GContext *ctx, GRect r) {
  graphics_context_set_fill_color(ctx, theme_color(THEME_BG_PANEL));
  graphics_fill_rect(ctx, r, 6, GCornersAll);
}

static void info_update(Layer *layer, GContext *ctx) {
  (void)layer;
  graphics_context_set_antialiased(ctx, true);

  if (s_lay.panel.size.w > 0) plate(ctx, s_lay.panel);

  char temp[12], trail[12];
  format_temp(temp, sizeof(temp));
  format_trail(trail, sizeof(trail));

  /* Torchlight first, then the sky, then the ground scene. */
  journey_draw_glow(ctx);
  widgets_draw_weather(ctx, s_lay.weather, s_state.weather_icon, temp);
  journey_draw(ctx, trail);

#if defined(PBL_ROUND)
  char hr[8];
  format_bpm(hr, sizeof(hr));
  widgets_draw_heart(ctx, s_lay.heart, hr);
  widgets_draw_familiar(ctx, s_lay.familiar, s_state.bluetooth, true);
#endif
}

/* --- Dice --------------------------------------------------------------- */

static bool s_use24;

static int16_t hour_value(const struct tm *tt) {
  if (s_use24) return (int16_t)tt->tm_hour;
  int h = tt->tm_hour % 12;
  return (int16_t)(h == 0 ? 12 : h);
}

/* (Re)creates the hour die as a D12 or D20 to match the hour mode. */
static void setup_hour_die(void) {
  time_t now = time(NULL);
  struct tm *tt = localtime(&now);
  s_use24 = settings_use_24h();
  die_init(&s_hour_die, s_use24 ? DIE_HOUR24 : DIE_HOUR, s_lay.hour_c,
           s_use24 ? s_lay.hour24_r : s_lay.hour_r, hour_value(tt));
}

/* --- Settings ----------------------------------------------------------- */

static void apply_settings(void) {
  const Settings *s = settings_get();
  theme_set(s->theme, s->dice_style);
  widgets_apply_theme(s->familiar);
  journey_set_goal(s->step_goal);
  if (settings_use_24h() != s_use24 && !physics_is_active()) {
    tumble_cancel(&s_hour_tumble);
    setup_hour_die();
  }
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
  layout_build(bounds);

  settings_load();
  theme_set(settings_get()->theme, settings_get()->dice_style);
  window_set_background_color(window, theme_color(THEME_BG_BODY));

  s_state.battery_pct  = 100;
  s_state.bluetooth    = true;
  s_state.weather_icon = WEATHER_CLOUDY;
  StoredWeather w;
  if (persist_read_data(PERSIST_WEATHER, &w, sizeof(w)) == (int)sizeof(w)) {
    s_state.have_weather   = true;
    s_state.weather_temp_c = w.temp_c;
    s_state.weather_icon   = w.icon < WEATHER_COUNT ? w.icon : WEATHER_CLOUDY;
  }

  s_bg_layer = layer_create(bounds);
  layer_set_update_proc(s_bg_layer, bg_update);
  layer_add_child(root, s_bg_layer);

  s_ribbon_layer = layer_create(s_lay.ribbon);
  layer_set_update_proc(s_ribbon_layer, ribbon_update);
  layer_add_child(root, s_ribbon_layer);

  s_dice_layer = layer_create(s_lay.stage);
  layer_set_update_proc(s_dice_layer, dice_stage_update);
  layer_add_child(root, s_dice_layer);

  setup_hour_die();
  die_init(&s_tens_die, DIE_TENS, s_lay.tens_c, s_lay.minute_r, 0);
  die_init(&s_ones_die, DIE_ONES, s_lay.ones_c, s_lay.minute_r, 0);

  s_info_layer = layer_create(s_lay.info);
  layer_set_update_proc(s_info_layer, info_update);
  layer_add_child(root, s_info_layer);

  tumble_init(&s_hour_tumble, &s_hour_die, s_dice_layer);
  tumble_init(&s_tens_tumble, &s_tens_die, s_dice_layer);
  tumble_init(&s_ones_tumble, &s_ones_die, s_dice_layer);

  physics_init(s_dice_layer, &s_hour_die, &s_tens_die, &s_ones_die,
               s_lay.felt, s_lay.round_tray);

  widgets_init();
  journey_init(s_info_layer, settings_get()->step_goal);
  journey_set_geometry(&s_lay.journey);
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

/* Throws all three dice; they settle on the time in `tt`. Clock rolls
 * are cancelled first so they don't fight physics for the dice. */
static void throw_dice(const struct tm *tt) {
  tumble_cancel(&s_hour_tumble);
  tumble_cancel(&s_tens_tumble);
  tumble_cancel(&s_ones_tumble);
  physics_throw(hour_value(tt), tt->tm_min / 10, tt->tm_min % 10);
}

/* Whether this tick gets a throw instead of the in-place tumbles. */
static bool auto_throw(const struct tm *tt, TimeUnits units_changed) {
  if (!s_warm || physics_is_active()) return false;
  bool changed = s_hour_die.value != hour_value(tt) ||
                 s_tens_die.value != tt->tm_min / 10 ||
                 s_ones_die.value != tt->tm_min % 10;
  if (!changed) return false;
  switch (settings_get()->auto_roll) {
    case AUTO_ROLL_MINUTE: return true;
    case AUTO_ROLL_HOUR:   return (units_changed & HOUR_UNIT) ||
                                  s_hour_die.value != hour_value(tt);
    default:               return false;
  }
}

void face_on_tick(struct tm *tt, TimeUnits units_changed) {
  int new_minute = tt->tm_min;

  /* While a throw is in flight physics owns the dice. It settles on the
   * time sampled at the tap; the next tick catches up if the minute
   * moved meanwhile (at most one minute stale). */
  if (auto_throw(tt, units_changed)) {
    throw_dice(tt);
  } else if (!physics_is_active()) {
    update_die(&s_hour_die, &s_hour_tumble, TUMBLE_QUICK, hour_value(tt));
    update_die(&s_tens_die, &s_tens_tumble, TUMBLE_SHAKE, new_minute / 10);
    update_die(&s_ones_die, &s_ones_tumble, TUMBLE_SHAKE, new_minute % 10);
  }

  if ((units_changed & DAY_UNIT) || s_state.date_str[0] == '\0') {
    s_state.day_of_year = tt->tm_yday + 1;
    strftime(s_state.date_str, sizeof(s_state.date_str), "%d %b", tt);
    strftime(s_state.weekday, sizeof(s_state.weekday), "%a", tt);
    layer_mark_dirty(s_ribbon_layer);
  }

  poll_health();
  s_warm = true;
}

void face_on_battery(BatteryChargeState s) {
  s_state.battery_pct = s.charge_percent;
  journey_set_battery(s.charge_percent);
  layer_mark_dirty(s_info_layer);
}

#if defined(PBL_HEALTH)
void face_on_health(HealthEventType event) {
  switch (event) {
    case HealthEventHeartRateUpdate:
      s_state.heart_rate =
        (int16_t)health_service_peek_current_value(HealthMetricHeartRateBPM);
      layer_mark_dirty(s_ribbon_layer);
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
  if (!settings_get()->roll_on_shake) return;
  if (physics_is_active()) return;  /* let an in-flight throw finish */

  /* Time-sampling rule: snapshot the wall clock once; all three dice
   * settle on this exact time. */
  time_t now = time(NULL);
  throw_dice(localtime(&now));
}

void face_on_bluetooth(bool connected) {
  s_state.bluetooth = connected;
  layer_mark_dirty(s_ribbon_layer);
  layer_mark_dirty(s_info_layer);
}

void face_on_weather(int16_t temp_c, int16_t icon) {
  s_state.have_weather = true;
  s_state.weather_temp_c = temp_c;
  if (icon >= 0 && icon < WEATHER_COUNT) s_state.weather_icon = (uint8_t)icon;
  StoredWeather w = { .temp_c = temp_c, .icon = s_state.weather_icon };
  persist_write_data(PERSIST_WEATHER, &w, sizeof(w));
  layer_mark_dirty(s_info_layer);
}

void face_on_settings(DictionaryIterator *iter) {
  if (!settings_apply(iter)) return;
  apply_settings();
  redraw_all();
}
