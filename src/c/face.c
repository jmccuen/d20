/*
 * face.c — owns FaceState, the layout and the four views the face is
 * painted from (page, ribbon, dice stage, info scene: see paint.h).
 *
 * The face_on_* functions update FaceState, then either mark what
 * changed for repainting or hand off to an animation, which marks its
 * own frames. The draw functions read s_state and the static Die
 * instances and dispatch to the module draw functions. All colours come
 * from theme.c; all positions come from the Layout built in
 * layout_build() — one for each of the four watches (platform.h).
 *
 * Animations:
 *   - Hour change   -> TUMBLE_QUICK on the hour die
 *   - Minute change -> TUMBLE_SHAKE on whichever minute die changed
 *   - Wrist flick   -> (if "roll on shake" is on) physics_throw: all three
 *                      dice thrown across the tray. With "D20 first" on,
 *                      one big D20 is thrown alone for a random 1..20
 *                      first, holds, then the dice are thrown to the time
 *   - Plugin roll   -> the same big D20, to a number rolled on the phone
 *   - Auto roll     -> a throw instead of the tumbles, every hour or every
 *                      minute, per the AUTO_ROLL setting
 *   - journey.c owns its own walk animation for step/sleep updates.
 *
 * None of these run for a sleeper, or (with the "low battery" setting)
 * once the battery is low: the dice just change. See calm().
 *
 * Everything health-related is read on the minute tick. Health events
 * are only subscribed to while heart rate is shown live (main.c).
 *
 * While the timeline quick view covers the bottom of the screen the face
 * is laid out in what is left: see s_visible_h.
 */

#include "face.h"
#include <stddef.h>
#include "die.h"
#include "dice3d.h"
#include "journey.h"
#include "paint.h"
#include "physics.h"
#include "platform.h"
#include "settings.h"
#include "theme.h"
#include "tumble.h"
#include "widgets.h"

/* --- State -------------------------------------------------------------- */

/* A complication is a plugin's shortText: seven characters or so. Room
 * for those to be two-byte ones, and the terminator. */
#define COMPLICATION_LEN 16

typedef struct {
  int16_t  day_of_year;
  char     date_str[16];  /* e.g. "26 May" */
  char     weekday[8];    /* e.g. "Wed" */

  int16_t  heart_rate;    /* BPM, 0 when unavailable */
  uint8_t  battery_pct;
  bool     plugged;
  bool     bluetooth;
  bool     sleeping;

  int32_t  steps;
  int32_t  distance_m;    /* walked today, metres */

  bool     have_weather;
  time_t   weather_until;  /* the report is stale after this */
  int16_t  weather_temp_c;
  int16_t  weather_temp_f;  /* WEATHER_TEMP_UNKNOWN: worked out from _c */
  uint8_t  weather_icon;  /* WeatherIcon */

  char     complication[COMPLICATION_LEN];   /* "" when there is none */
  time_t   complication_until;               /* stale after this */
} FaceState;

static FaceState s_state;

/* Last weather report, persisted so the cloud isn't blank at launch.
 * `until` came later: a blob stored before it is shorter, and is read as
 * a report that has already gone stale. `temp_f` came later still: a blob
 * without it is read as one that gave only Celsius. */
#define PERSIST_WEATHER 2
typedef struct {
  int16_t temp_c;
  uint8_t icon;
  int32_t until;    /* time_t */
  int16_t temp_f;
} StoredWeather;
#define STORED_WEATHER_V1_SIZE ((int)offsetof(StoredWeather, until))

/* The last complication, persisted so the banner does not open on the
 * day count and change a moment later. */
#define PERSIST_COMPLICATION 3
typedef struct {
  int32_t until;    /* time_t */
  char    text[COMPLICATION_LEN];
} StoredComplication;

/* How long a report is good for when the phone does not say. */
#define WEATHER_TTL_DEFAULT_MIN 180

/* --- Layout ------------------------------------------------------------- */

typedef struct {
  GSize   screen;
  GRect   ribbon;          /* view frames, window coordinates */
  GRect   stage;
  GRect   info;

  GRect   felt;            /* stage coordinates */
  bool    round_tray;
  int16_t tray_frame;      /* frame thickness around the felt */

  GPoint  hour_c, tens_c, ones_c;   /* stage coordinates */
  int16_t hour_r, hour24_r, minute_r;
  GPoint  spot_c;          /* the free-roll D20, alone in the tray */
  int16_t spot_r;

  /* Info-layer coordinates. */
  GRect   panel;           /* backing plate for the whole info area */
  GPoint  weather;         /* centre of the cloud frame */
  JourneyGeom journey;
  GPoint  heart;           /* centre */
  GPoint  familiar;        /* round only: on rectangular it is on the banner */
} Layout;

static Layout s_lay;

/* Rows of the screen the timeline quick view leaves showing, from the
 * top; 0 while it is away. Steps and battery are at the bottom of the
 * scene, so with it up the scene is cut down to them and moved into
 * view. */
static int16_t s_visible_h;

/* The dice stage's height on rectangular, and the least the row under it
 * needs for the fire. On the Time that is less than the flame at its
 * tallest, whose tip the row cuts off. */
#if SMALL_SCREEN
#define RECT_STAGE_H     88
#define RECT_COMPACT_H   29
#else
#define RECT_STAGE_H    120
#define RECT_COMPACT_H   48
#endif

static void layout_build(GRect screen) {
  Layout *L = &s_lay;
  memset(L, 0, sizeof(*L));
  L->screen = screen.size;
#if defined(PBL_ROUND) && SMALL_SCREEN
  /* Round, 180 x 180: the round face below with what there is no room
   * for left out. The tray takes more of the screen, so that the dice
   * lose as little as they can, and the four things round it have a
   * corner each: the cloud and the familiar above, the flag and
   * tonight's camp below. Nowhere else beside the tray is wide enough
   * for the banner. The trail runs under the tray from the flag's pole
   * to the fire. */
  L->ribbon = GRect(40, 13, 100, 18);
  L->stage  = GRect(38, 33, 104, 104);
  L->info   = screen;
  L->felt   = GRect(0, 0, 104, 104);
  L->round_tray = true;
  L->tray_frame = 5;
  L->hour_r = 28;  L->hour24_r = 30;  L->minute_r = 17;
  L->hour_c = GPoint(35, 52);
  L->tens_c = GPoint(74, 35);
  L->ones_c = GPoint(77, 70);
  L->spot_c = GPoint(52, 52);
  L->spot_r = 39;

  L->weather  = GPoint(34, 47);
  L->familiar = GPoint(152, 52);

  JourneyGeom *j = &L->journey;
  j->arc    = true;
  j->arc_c  = GPoint(90, 90);
  j->arc_r  = 79;        j->arc_amp = 0;      j->arc_waves = 1;
  j->arc_a0 = 126;       j->arc_a1 = 58;
  j->fire   = GPoint(132, 158);
  /* From beside the pole, clear of the banner, to the fire. */
  j->walk_t0 = 1310;     j->walk_t1 = 6150;
  /* The pole stands where the trail starts, the banner flying out to the
   * bezel: a long label (kilometres, miles) has its tail under it. */
  j->flag_dx = -87;      j->flag_rise = 42;
  j->flag_dir = -1;      j->flag_small = true;
  j->glow_clip   = screen;
  j->glow_hole_c = GPoint(L->stage.origin.x + 52, L->stage.origin.y + 52);
  j->glow_hole_r = 52;
  j->ink   = THEME_PAGE_INK;
  j->trail = THEME_PAGE_TRAIL;
  j->glow  = THEME_PAGE_GLOW;
#elif defined(PBL_ROUND)
  /* Round: date pill at the top, round tray in the middle, and the
   * journey curving around the tray: the camp on the left, the route
   * running down and around the bottom of the screen, the flag on the
   * right. Cloud and heart above the camp, the familiar above the flag.
   * Built for 260 x 260 and scaled from the screen size. */
  int16_t S = screen.size.w;
  #define R(v) ((int16_t)((v) * S / 260))
  /* Low enough that the pill's ends stay 5 px clear of the bezel. */
  L->ribbon = GRect(R(60), R(21), R(140), R(24));
  L->stage  = GRect(R(60), R(45), R(140), R(140));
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

  L->spot_c = GPoint(R(70), R(70));
  L->spot_r = R(52);

  /* No plates: they get cut by the bezel. Everything sits straight on
   * the page in the page ink; only the date keeps its pill. */
  L->weather  = GPoint(R(50), R(64));
  L->heart    = GPoint(R(30), R(102));
  L->familiar = GPoint(R(214), R(70));
  /* With one of the cloud and the heart turned off, the other sits
   * between their two places. */
  if (settings_get()->hide_weather != (settings_get()->heart_rate == HEART_RATE_HIDDEN)) {
    L->weather = L->heart = GPoint(R(40), R(83));
  }

  /* The route: a clean arc of radius 110 about the screen centre (the
   * bezel's own curve; a wandering route fights it), from the camp left
   * this morning (152 degrees) under the tray towards tonight's camp on
   * the right. The flag's pole stands in the fire, left of centre, the
   * banner flying right above the flame: between the tray and the
   * bezel. The adventurer stops short of the camp. */
  JourneyGeom *j = &L->journey;
  j->arc    = true;
  j->arc_c  = GPoint(S / 2, S / 2);
  j->arc_r  = R(110);    j->arc_amp = 0;      j->arc_waves = 1;
  j->arc_a0 = 152;       j->arc_a1 = 50;
  j->camp   = GPoint(R(32), R(174));
  j->fire   = GPoint(R(216), R(198));
  j->walk_t0 = 1150;     j->walk_t1 = 7400;
  j->flag_dx = -R(10);   j->flag_rise = R(57);
  j->flag_dir = 1;       j->flag_small = true;
  j->glow_clip   = screen;
  j->glow_hole_c = GPoint(L->stage.origin.x + R(70), L->stage.origin.y + R(70));
  j->glow_hole_r = R(70);
  j->ink   = THEME_PAGE_INK;
  j->trail = THEME_PAGE_TRAIL;
  j->glow  = THEME_PAGE_GLOW;
  if (s_visible_h > 0) {
    /* The quick view covers the lower part of the circle, the tray's
     * bottom edge included. The second camp, with the battery and the
     * steps, moves up beside the tray; the first camp and the trail are
     * under the quick view. */
    j->compact = true;
    j->fire    = GPoint(R(222), s_visible_h - R(3));
    j->flag_dx = -R(14);
  }
  #undef R
#elif SMALL_SCREEN
  /* Rectangular, 144 x 168:
   *   0  - 20   ribbon: date, familiar
   *   20 - 108  dice stage
   *   108 - 168 info: the scene, with no first camp and no heart. The
   *             cloud is in the sky over the trail, which runs from the
   *             left edge to tonight's camp; the flag flies over the fire
   *             and the adventurer walks under both. */
  int16_t w = screen.size.w;
  L->ribbon = GRect(0, 0, w, 20);
  L->stage  = GRect(0, 20, w, RECT_STAGE_H);
  L->info   = GRect(0, 20 + RECT_STAGE_H, w, screen.size.h - 20 - RECT_STAGE_H);
  L->tray_frame = 5;
  L->felt   = GRect(5, 5, w - 10, RECT_STAGE_H - 10);
  L->hour_r = 34;  L->hour24_r = 36;  L->minute_r = 19;
  L->hour_c = GPoint(44, 44);
  L->tens_c = GPoint(105, 25);
  L->ones_c = GPoint(115, 63);
  L->spot_c = GPoint(w / 2, 44);
  L->spot_r = 35;

  L->panel   = GRect(3, 1, w - 6, L->info.size.h - 3);
  L->weather = GPoint(52, 13);
  bool compact = s_visible_h >= RECT_STAGE_H + RECT_COMPACT_H;
  if (compact) {
    int16_t h = s_visible_h - RECT_STAGE_H;
    L->ribbon  = GRect(0, 0, 0, 0);
    L->stage.origin.y = 0;
    L->info    = GRect(0, RECT_STAGE_H, w, h);
    L->panel   = GRect(3, 1, w - 6, h - 2);
    L->weather = GPoint(38, h / 2);
  }

  JourneyGeom *j = &L->journey;
  j->fire     = GPoint(121, 56);
  j->trail_x0 = 10;   j->trail_x1 = 106;
  j->mid = 53;        j->amp = 2;
  j->period = 64;     j->low_x = 52;
  j->walk_t0 = 1500;  j->walk_t1 = 8100;
  j->flag_dx = 8;     j->flag_rise = 50;  j->flag_dir = -1;
  j->flag_small = true;
  if (compact) {
    j->compact = true;
    j->fire    = GPoint(122, L->info.size.h - 2);
    j->flag_dx = -22;   j->flag_rise = 22;
  }
  j->glow_clip = GRect(L->panel.origin.x + 1, L->panel.origin.y + 1,
                       L->panel.size.w - 2, L->panel.size.h - 2);
  j->ink   = THEME_INK;
  j->trail = THEME_TRAIL;
  j->glow  = THEME_GLOW;
#else
  /* Rectangular, 200 x 228:
   *   0  - 28   ribbon: quill, date, familiar
   *   28 - 148  dice stage (tray + all three dice)
   *   148 - 228 info: the journey scene on one panel. */
  L->ribbon = GRect(0, 0, screen.size.w, 28);
  L->stage  = GRect(0, 28, screen.size.w, 120);
  L->info   = GRect(0, 148, screen.size.w, screen.size.h - 148);
  L->tray_frame = 6;
  L->felt   = GRect(6, 6, screen.size.w - 12, 120 - 12);
  L->hour_r = 46;  L->hour24_r = 50;  L->minute_r = 26;
  L->hour_c = GPoint(62, 60);
  /* Minute dice staggered (tens a little left, ones a little right) so
   * the pair reads as one number rather than a column. */
  L->tens_c = GPoint(143, 34);
  L->ones_c = GPoint(157, 85);
  L->spot_c = GPoint(screen.size.w / 2, 60);
  L->spot_r = 48;

  /* The info area as one scene, every number inside its object. Left:
   * the heart, and under it the camp left this morning, sleep in its
   * smoke. Middle: the weather on the cloud over a winding trail, which
   * dips under it. Right: tonight's camp, the battery in its fire, and
   * the goal flag planted in it with the steps on its banner. */
  int16_t w = screen.size.w;
  L->panel   = GRect(4, 3, w - 8, L->info.size.h - 7);
  L->heart   = GPoint(23, 19);
  L->weather = GPoint(102, 18);
  /* Quick view up, and room under the tray for a row: the ribbon goes,
   * the tray moves to the top, and the row holds heart, cloud, flag and
   * fire side by side. */
  bool compact = s_visible_h >= RECT_STAGE_H + RECT_COMPACT_H;
  if (compact) {
    int16_t h = s_visible_h - RECT_STAGE_H;
    L->ribbon  = GRect(0, 0, 0, 0);
    L->stage.origin.y = 0;
    L->info    = GRect(0, RECT_STAGE_H, w, h);
    L->panel   = GRect(4, 1, w - 8, h - 2);
    L->heart   = GPoint(24, h / 2);
    L->weather = GPoint(71, h / 2);
  }

  JourneyGeom *j = &L->journey;
  j->camp     = GPoint(34, 75);
  j->fire     = GPoint(169, 75);
  j->trail_x0 = 54;   j->trail_x1 = 146;
  j->mid = 66;        j->amp = 6;
  j->period = 64;     j->low_x = 102;
  if (settings_get()->hide_weather) {
    /* No cloud to dip under: the trail climbs a hill through the sky the
     * cloud left, and comes down to each camp. */
    j->mid = 58;      j->amp = 12;
    j->period = j->trail_x1 - j->trail_x0;
    j->low_x = j->trail_x0;
  }
  j->walk_t0 = 1300;  j->walk_t1 = 8300;
  j->flag_dx = 16;    j->flag_rise = 62;  j->flag_dir = -1;
  if (compact) {
    /* No room over the flame for the banner: the flag stands beside it. */
    j->compact = true;
    j->fire    = GPoint(172, L->info.size.h - 2);
    j->flag_dx = -26;   j->flag_rise = 31;
  }
  j->glow_clip = GRect(L->panel.origin.x + 1, L->panel.origin.y + 1,
                       L->panel.size.w - 2, L->panel.size.h - 2);
  j->ink   = THEME_INK;
  j->trail = THEME_TRAIL;
  j->glow  = THEME_GLOW;
#endif
  L->journey.scene = GRect(0, 0, L->info.size.w, L->info.size.h);
}

/* --- Dice --------------------------------------------------------------- */

static Die s_hour_die;
static Die s_tens_die;
static Die s_ones_die;

static TumbleHandle s_hour_tumble;
static TumbleHandle s_tens_tumble;
static TumbleHandle s_ones_tumble;

/* The free D20 roll (wrist flick): while s_spot is set the tray shows
 * only s_spot_die, and the clock leaves the time dice alone. */
#define SPOT_SHOW_MS    4500   /* the throw (about 1.2 s) plus the hold */
static bool         s_spot;
static Die          s_spot_die;
static AppTimer    *s_spot_timer;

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
  int t = s_state.weather_temp_c;
  if (settings_get()->temp_unit == TEMP_UNIT_F) {
    if (s_state.weather_temp_f != WEATHER_TEMP_UNKNOWN) {
      t = s_state.weather_temp_f;
    } else {
      t = (t * 9 + (t >= 0 ? 2 : -2)) / 5 + 32;
    }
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

/* --- Repainting --------------------------------------------------------- */

static uint64_t now_ms(void) {
  time_t s;
  uint16_t ms;
  time_ms(&s, &ms);
  return (uint64_t)s * 1000 + ms;
}

static void mark_ribbon(void) {
  paint_mark(s_lay.ribbon);
}

static void mark_stage(void) {
  paint_mark(s_lay.stage);
}

/* `r` in the info scene's coordinates. */
static void mark_info(GRect r) {
  paint_mark(rect_offset(r, s_lay.info.origin));
}

static void mark_die(const Die *die) {
  paint_mark(rect_clip(rect_offset(die_bounds(die), s_lay.stage.origin), s_lay.stage));
}

/* --- Views -------------------------------------------------------------- */

/* The first view: it fills whatever is being repainted. */
static void page_draw(GContext *ctx, GRect clip) {
  (void)clip;
  GRect b = GRect(0, 0, s_lay.screen.w, s_lay.screen.h);
  graphics_context_set_fill_color(ctx, theme_color(THEME_BG_EDGE));
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  graphics_context_set_fill_color(ctx, theme_color(THEME_BG_BODY));
#if defined(PBL_ROUND)
  graphics_fill_circle(ctx, grect_center_point(&b), b.size.w / 2 - 3);
#else
  graphics_fill_rect(ctx, GRect(2, 2, b.size.w - 4, b.size.h - 4), 3, GCornersAll);
#endif
}

static void stage_draw(GContext *ctx, GRect clip) {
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

  if (s_spot) {
    const Die *alone[] = { &s_spot_die };
    dice_draw(ctx, alone, 1, clip);
    return;
  }

  /* Tens before ones: the ones die can overlap the tens die. */
  const Die *dice[] = { &s_hour_die, &s_tens_die, &s_ones_die };
  dice_draw(ctx, dice, 3, clip);
}

/* The cloud and the heart go only when their setting hides them. With
 * nothing to say they carry a dash: a part of the scene that came and
 * went with its data looked like a fault. */
#define NO_READING "\xE2\x80\x94"

static bool weather_shown(void) {
  return !settings_get()->hide_weather;
}

/* A report goes stale: the phone only sends one when the weather changes
 * or the last has nearly run out, so with the phone away the cloud would
 * otherwise show the same figure for days. */
static bool weather_fresh(void) {
  return s_state.have_weather && time(NULL) < s_state.weather_until;
}

static bool s_weather_fresh;   /* as the cloud was last marked */

/* Repaints the cloud if its report has gone stale, or a fresh one came. */
static void sync_weather(void) {
  bool fresh = weather_fresh();
  if (fresh == s_weather_fresh) return;
  s_weather_fresh = fresh;
  paint_mark(rect_offset(widgets_weather_bounds(s_lay.weather), s_lay.info.origin));
}

static bool heart_shown(void) {
  return HAS_HEART && settings_get()->heart_rate != HEART_RATE_HIDDEN;
}

/* The complication goes stale as the weather does: the phone sends one
 * when it changes or the last has nearly run out. Stale, or turned off,
 * the banner has its day count back. */
static bool complication_fresh(void) {
  return settings_get()->show_complication && s_state.complication[0] != '\0' &&
         time(NULL) < s_state.complication_until;
}

static bool s_complication_fresh;   /* as the banner was last marked */

/* Repaints the banner if the complication has come or gone. */
static void sync_complication(void) {
  bool fresh = complication_fresh();
  if (fresh == s_complication_fresh) return;
  s_complication_fresh = fresh;
  mark_ribbon();
}

static void ribbon_draw(GContext *ctx, GRect clip) {
  (void)clip;
  graphics_context_set_antialiased(ctx, true);
  widgets_draw_ribbon(ctx, GRect(0, 0, s_lay.ribbon.size.w, s_lay.ribbon.size.h),
                      s_state.day_of_year, s_state.weekday, s_state.date_str,
                      complication_fresh() ? s_state.complication : NULL,
                      s_state.bluetooth);
}

static void plate(GContext *ctx, GRect r) {
  graphics_context_set_fill_color(ctx, theme_color(THEME_BG_PANEL));
  graphics_fill_rect(ctx, r, 6, GCornersAll);
}

static void info_draw(GContext *ctx, GRect clip) {
  graphics_context_set_antialiased(ctx, true);

  if (s_lay.panel.size.w > 0) plate(ctx, s_lay.panel);

  /* Firelight first, then the sky, then the ground scene. */
  journey_draw_glow(ctx, clip);
  if (weather_shown() && rect_touches(widgets_weather_bounds(s_lay.weather), clip)) {
    char temp[12];
    if (weather_fresh()) format_temp(temp, sizeof(temp));
    else snprintf(temp, sizeof(temp), NO_READING);
    widgets_draw_weather(ctx, s_lay.weather, s_state.weather_icon, temp);
  }
  journey_draw(ctx, clip);

#if HAS_HEART
  if (heart_shown() && rect_touches(widgets_heart_bounds(s_lay.heart), clip)) {
    char hr[8];
    if (s_state.heart_rate > 0) snprintf(hr, sizeof(hr), "%d", s_state.heart_rate);
    else snprintf(hr, sizeof(hr), NO_READING);
    widgets_draw_heart(ctx, s_lay.heart, hr);
  }
#endif
#if defined(PBL_ROUND)
  if (rect_touches(widgets_familiar_bounds(s_lay.familiar), clip)) {
    widgets_draw_familiar(ctx, s_lay.familiar, s_state.bluetooth, true);
  }
#endif
}

/* --- Hour die ----------------------------------------------------------- */

static bool s_use24;

static int16_t hour_value(const struct tm *tt) {
  if (s_use24) return (int16_t)tt->tm_hour;
  int h = tt->tm_hour % 12;
  return (int16_t)(h == 0 ? 12 : h);
}

/* D20 relabelled 0..23 for 24-hour time; for 12-hour time a D12, or a
 * plain D20 showing 1..12 if the user asked for one. */
static DieType hour_die_type(void) {
  if (settings_use_24h()) return DIE_HOUR24;
  return settings_get()->always_d20 ? DIE_D20 : DIE_HOUR;
}

/* (Re)creates the hour die to match the hour mode and die choice. */
static void setup_hour_die(void) {
  time_t now = time(NULL);
  struct tm *tt = localtime(&now);
  DieType type = hour_die_type();
  s_use24 = settings_use_24h();
  die_init(&s_hour_die, type, s_lay.hour_c,
           type == DIE_HOUR ? s_lay.hour_r : s_lay.hour24_r, hour_value(tt));
}

/* --- Calm --------------------------------------------------------------- */

#define LOW_POWER_PCT 20

/* The battery is nearly out and the user wants what is left of it. */
static bool low_power(void) {
  return !settings_get()->roll_when_low && s_state.battery_pct <= LOW_POWER_PCT &&
         !s_state.plugged;
}

/* No rolls: the dice just change, and a flick does nothing. */
static bool calm(void) {
  return s_state.sleeping || low_power();
}

/* --- Settings ----------------------------------------------------------- */

static void refresh_trail_label(void) {
  char label[12];
  format_trail(label, sizeof(label));
  journey_set_label(label);
}

static time_t s_hr_live_at;   /* when the heart last followed a reading as it was made */

static void apply_settings(void) {
  const Settings *s = settings_get();
  theme_set(s->theme, s->dice_style);
  widgets_apply_theme(s->familiar);
  /* The scene is laid out around what is turned off. */
  layout_build(GRect(0, 0, s_lay.screen.w, s_lay.screen.h));
  journey_set_geometry(&s_lay.journey, s_lay.info.origin);
  journey_set_sleep_shown(!s->hide_sleep);
  if (s->heart_rate != HEART_RATE_LIVE) s_hr_live_at = 0;
  journey_set_goal(s->step_goal);
  journey_set_adventurer(s->adventurer);
  journey_set_animated(!low_power());
  refresh_trail_label();
  if (hour_die_type() != s_hour_die.type && !physics_is_active()) {
    tumble_cancel(&s_hour_tumble);
    setup_hour_die();
  }
}

/* --- Init / deinit ------------------------------------------------------ */

void face_init(Window *window) {
  Layer *root = window_get_root_layer(window);
  GRect bounds = layer_get_bounds(root);
  settings_load();
  layout_build(bounds);

  theme_set(settings_get()->theme, settings_get()->dice_style);
  window_set_background_color(window, theme_color(THEME_BG_BODY));

  s_state.battery_pct  = 100;
  s_state.bluetooth    = true;
  s_state.weather_icon = WEATHER_CLOUDY;
  s_state.weather_temp_f = WEATHER_TEMP_UNKNOWN;
  StoredWeather w;
  memset(&w, 0, sizeof(w));
  w.temp_f = WEATHER_TEMP_UNKNOWN;
  if (persist_read_data(PERSIST_WEATHER, &w, sizeof(w)) >= STORED_WEATHER_V1_SIZE) {
    s_state.have_weather   = true;
    s_state.weather_until  = (time_t)w.until;
    s_state.weather_temp_c = w.temp_c;
    s_state.weather_temp_f = w.temp_f;
    s_state.weather_icon   = w.icon < WEATHER_COUNT ? w.icon : WEATHER_CLOUDY;
  }
  s_weather_fresh = weather_fresh();

  StoredComplication sc;
  memset(&sc, 0, sizeof(sc));
  if (persist_read_data(PERSIST_COMPLICATION, &sc, sizeof(sc)) == (int)sizeof(sc)) {
    sc.text[COMPLICATION_LEN - 1] = '\0';
    memcpy(s_state.complication, sc.text, COMPLICATION_LEN);
    s_state.complication_until = (time_t)sc.until;
  }
  s_complication_fresh = complication_fresh();

  /* In drawing order: the info scene covers the whole screen on round.
   * relayout() moves them by these places in the list. */
  const PaintView views[] = {
    { bounds,       page_draw },
    { s_lay.ribbon, ribbon_draw },
    { s_lay.stage,  stage_draw },
    { s_lay.info,   info_draw },
  };
  paint_init(window, views, 4);

  setup_hour_die();
  die_init(&s_tens_die, DIE_TENS, s_lay.tens_c, s_lay.minute_r, 0);
  die_init(&s_ones_die, DIE_ONES, s_lay.ones_c, s_lay.minute_r, 0);

  tumble_init(&s_hour_tumble, &s_hour_die, s_lay.stage);
  tumble_init(&s_tens_tumble, &s_tens_die, s_lay.stage);
  tumble_init(&s_ones_tumble, &s_ones_die, s_lay.stage);

  {
    /* On round the frame is the outer ring of `felt`. */
    int16_t in = s_lay.round_tray ? s_lay.tray_frame : 0;
    dice3d_set_felt(GRect(s_lay.felt.origin.x + in, s_lay.felt.origin.y + in,
                          s_lay.felt.size.w - 2 * in, s_lay.felt.size.h - 2 * in),
                    s_lay.round_tray);
  }
  physics_init(s_lay.stage, &s_hour_die, &s_tens_die, &s_ones_die,
               s_lay.felt, s_lay.round_tray ? s_lay.tray_frame : 0, s_lay.round_tray);

  widgets_init();
  journey_init(settings_get()->step_goal);
  journey_set_geometry(&s_lay.journey, s_lay.info.origin);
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
  if (s_spot_timer) {
    app_timer_cancel(s_spot_timer);
    s_spot_timer = NULL;
  }
  journey_deinit();
  widgets_deinit();
  physics_deinit();
  tumble_cancel(&s_ones_tumble);
  tumble_cancel(&s_tens_tumble);
  tumble_cancel(&s_hour_tumble);
  paint_deinit();
}

/* --- Event handlers ----------------------------------------------------- */

static void update_die(Die *die, TumbleHandle *h, TumbleKind kind,
                       int16_t value) {
  if (die->value == value) return;
  if (s_warm && !calm()) {
    tumble_start(h, kind, value);
  } else {
    tumble_cancel(h);
    die_set_value(die, value);
    mark_die(die);
  }
}

/* Each die that is behind `tt` tips over to it, or just changes. */
static void show_time(const struct tm *tt) {
  update_die(&s_hour_die, &s_hour_tumble, TUMBLE_QUICK, hour_value(tt));
  update_die(&s_tens_die, &s_tens_tumble, TUMBLE_SHAKE, tt->tm_min / 10);
  update_die(&s_ones_die, &s_ones_tumble, TUMBLE_SHAKE, tt->tm_min % 10);
}

/* --- Heart rate --------------------------------------------------------- */

/* The watch has two figures. HealthMetricHeartRateBPM is its median for
 * the last minute it measured in: steady, and it changes once a minute
 * at most. HealthMetricHeartRateRawBPM is the sensor's latest reading:
 * about one a second while the watch is measuring, which is all through
 * a workout and for up to a minute at a time otherwise, as often as the
 * watch's own Health setting says. The face never makes it measure. */

#if defined(PBL_HEALTH) && HAS_HEART
#define HR_KEEP_S       (70 * 60)
#define HR_LIVE_KEEP_S  90
#define HR_LIVE_GAP_MS  2000

static time_t   s_hr_at;         /* when the watch last had a reading */
static uint64_t s_hr_drawn_ms;   /* when a live reading was last drawn */

static void set_heart_rate(int16_t bpm) {
  if (bpm == s_state.heart_rate) return;
  s_state.heart_rate = bpm;
  mark_info(widgets_heart_bounds(s_lay.heart));
}

/* The minute's figure. The watch stops reporting it 15 minutes after
 * measuring, and may measure only once an hour, so the last one stays up
 * until there has been time for another or the watch is off the wrist
 * (the sensor's own reading is then zero). After that the heart shows a
 * dash. */
static void poll_heart_rate(void) {
  if (settings_get()->heart_rate == HEART_RATE_HIDDEN) return;
  time_t now = time(NULL);
  if (now - s_hr_live_at < HR_LIVE_KEEP_S) return;   /* following the sensor */
  int16_t bpm =
    (int16_t)health_service_peek_current_value(HealthMetricHeartRateBPM);
  if (bpm > 0) {
    s_hr_at = now;
  } else if (now - s_hr_at < HR_KEEP_S &&
             health_service_peek_current_value(HealthMetricHeartRateRawBPM) > 0) {
    return;
  }
  set_heart_rate(bpm);
}

/* A reading as the sensor makes it. Redrawn every HR_LIVE_GAP_MS at
 * most: they come a second apart and seldom agree. */
static void live_heart_rate(void) {
  if (settings_get()->heart_rate != HEART_RATE_LIVE) return;
  int16_t bpm =
    (int16_t)health_service_peek_current_value(HealthMetricHeartRateRawBPM);
  if (bpm <= 0) return;   /* off the wrist: the minute's poll puts the dash up */
  time_t now = time(NULL);
  s_hr_at = now;
  s_hr_live_at = now;
  uint64_t ms = now_ms();
  if (ms - s_hr_drawn_ms < HR_LIVE_GAP_MS) return;
  s_hr_drawn_ms = ms;
  set_heart_rate(bpm);
}
#else
static void poll_heart_rate(void) {}
static void live_heart_rate(void) {}
#endif

static void poll_sleeping(void) {
#if defined(PBL_HEALTH)
  HealthActivityMask mask = health_service_peek_current_activities();
  s_state.sleeping = (mask & (HealthActivitySleep | HealthActivityRestfulSleep)) != 0;
  journey_set_sleeping(s_state.sleeping);
#endif
}

/* Once a minute. Steps arrive every few seconds on a walk, and each
 * update would wake the app to move the adventurer by less than a pixel. */
static void poll_health(void) {
#if defined(PBL_HEALTH)
  s_state.steps = (int32_t)health_service_sum_today(HealthMetricStepCount);
  s_state.distance_m =
    (int32_t)health_service_sum_today(HealthMetricWalkedDistanceMeters);
  journey_set_steps(s_state.steps);
  journey_set_sleep_seconds(
    (int32_t)health_service_sum_today(HealthMetricSleepSeconds));
  poll_sleeping();
  poll_heart_rate();
#endif
  refresh_trail_label();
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
  if (!s_warm || s_spot || calm() || physics_is_active()) return false;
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
  /* First, so someone who has just fallen asleep gets no roll. */
  poll_health();
  sync_weather();
  sync_complication();

  /* The hour die follows the settings, and the watch's own 12/24-hour
   * setting, which changes without a word to the app. apply_settings()
   * leaves the die alone while a throw is using it: caught up here. */
  if (!physics_is_active() &&
      (hour_die_type() != s_hour_die.type || settings_use_24h() != s_use24)) {
    tumble_cancel(&s_hour_tumble);
    setup_hour_die();
    mark_stage();
  }

  /* While a throw is in flight physics owns the dice. It settles on the
   * time sampled at the tap; the next tick catches up if the minute
   * moved meanwhile (at most one minute stale). */
  if (auto_throw(tt, units_changed)) {
    throw_dice(tt);
  } else if (!physics_is_active() && !s_spot) {
    show_time(tt);
  }

  if ((units_changed & DAY_UNIT) || s_state.date_str[0] == '\0') {
    s_state.day_of_year = tt->tm_yday + 1;
    char mon[8];
    strftime(mon, sizeof(mon), "%b", tt);
    snprintf(s_state.date_str, sizeof(s_state.date_str), "%d %s", tt->tm_mday, mon);
    strftime(s_state.weekday, sizeof(s_state.weekday), "%a", tt);
    mark_ribbon();
  }

  /* Partial repaints lean on the framebuffer keeping the last frame
   * (paint.h): once an hour, start from a clean one. */
  if (units_changed & HOUR_UNIT) paint_mark_all();

  s_warm = true;
}

void face_on_battery(BatteryChargeState s) {
  s_state.battery_pct = s.charge_percent;
  s_state.plugged = s.is_plugged;
  journey_set_battery(s.charge_percent);
  journey_set_animated(!low_power());
}

#if defined(PBL_HEALTH)
/* Only arrives while main.c is subscribed, for the heart to follow each
 * reading. Steps wait for the minute tick either way. */
void face_on_health(HealthEventType event) {
  switch (event) {
    case HealthEventHeartRateUpdate:
      live_heart_rate();
      break;
    case HealthEventSleepUpdate:
      poll_sleeping();
      break;
    default:
      break;
  }
}
#endif

/* --- Free D20 roll ------------------------------------------------------ */

/* The result has been on show long enough: back to the time, with a
 * throw. */
static void spot_done(void *context) {
  (void)context;
  s_spot_timer = NULL;
  physics_cancel();
  s_spot = false;
  mark_stage();
  time_t now = time(NULL);
  struct tm *tt = localtime(&now);
  if (calm()) show_time(tt);
  else throw_dice(tt);
}

/* Throws the free D20 to land on `value`, or on a random face if that is
 * not one of its twenty. Thrown in from the wall when it first appears;
 * while it is out it rolls again from where it lies. */
static void spot_roll(int16_t value) {
  physics_cancel();
  bool entering = !s_spot;
  if (entering) {
    tumble_cancel(&s_hour_tumble);
    tumble_cancel(&s_tens_tumble);
    tumble_cancel(&s_ones_tumble);
    die_init(&s_spot_die, DIE_D20, s_lay.spot_c, s_lay.spot_r,
             (int16_t)(1 + rand() % 20));
    s_spot = true;
    mark_stage();
  }
  if (value < 1 || value > 20) value = (int16_t)(1 + rand() % 20);
  physics_throw_one(&s_spot_die, value, entering);

  if (s_spot_timer) app_timer_cancel(s_spot_timer);
  s_spot_timer = app_timer_register(SPOT_SHOW_MS, spot_done, NULL);
}

/* One flick of the wrist can be reported twice, a moment apart, and the
 * second report would restart the throw the first one began. Kept well
 * under the length of a throw, so a second flick still rolls again. */
#define FLICK_COOLDOWN_MS 500
static uint64_t s_flick_ms;

/* A wrist flick throws the dice. With "D20 first" on, that is one big
 * D20 alone across the tray for a random 1..20. The time dice are hidden until the result has been shown; they
 * keep rolling on the clock as the auto-roll setting says. A flick while
 * the D20 is out throws it again. */
void face_on_tap(AccelAxisType axis, int32_t direction) {
  (void)axis; (void)direction;
  if (!s_warm) return;
  if (!settings_get()->roll_on_shake) return;
  if (calm()) return;   /* turning over in bed is not a roll */

  uint64_t now_at = now_ms();
  if (now_at - s_flick_ms < FLICK_COOLDOWN_MS) return;

  if (!settings_get()->flick_d20 && !s_spot) {
    if (physics_is_active()) return;  /* let an in-flight throw finish */
    s_flick_ms = now_at;
    /* Time-sampling rule: snapshot the wall clock once; all three dice
     * settle on this exact time. */
    time_t now = time(NULL);
    throw_dice(localtime(&now));
    return;
  }

  s_flick_ms = now_at;
  spot_roll(0);
}

/* The face's plugin rolled a D20 on the phone (asked to by voice, or
 * from another app): the same throw as a flick's, to the number the
 * phone already gave out. It was asked for, so it does not wait on the
 * flick setting; a sleeper and a low battery still get no roll. */
void face_on_roll(int16_t value) {
  if (!s_warm || calm()) return;
  if (value < 1 || value > 20) return;
  spot_roll(value);
}

void face_on_bluetooth(bool connected) {
  if (connected == s_state.bluetooth) return;
  s_state.bluetooth = connected;
  /* The familiar: on the banner, or on round beside the dice. */
#if defined(PBL_ROUND)
  mark_info(widgets_familiar_bounds(s_lay.familiar));
#else
  mark_ribbon();
#endif
}

void face_on_weather(int16_t temp_c, int16_t temp_f, int16_t icon, int32_t ttl_min) {
  uint8_t new_icon = (icon >= 0 && icon < WEATHER_COUNT) ? (uint8_t)icon
                                                         : s_state.weather_icon;
  if (ttl_min <= 0) ttl_min = WEATHER_TTL_DEFAULT_MIN;
  bool same = s_state.have_weather && temp_c == s_state.weather_temp_c &&
              temp_f == s_state.weather_temp_f && new_icon == s_state.weather_icon;
  s_state.have_weather = true;
  s_state.weather_temp_c = temp_c;
  s_state.weather_temp_f = temp_f;
  s_state.weather_icon = new_icon;
  s_state.weather_until = time(NULL) + ttl_min * 60;
  /* The phone sends a report when the weather changes, and the same one
   * again only as the last nears its end: a few writes a day at most. */
  StoredWeather w;
  memset(&w, 0, sizeof(w));
  w.temp_c = temp_c;
  w.temp_f = temp_f;
  w.icon = s_state.weather_icon;
  w.until = (int32_t)s_state.weather_until;
  persist_write_data(PERSIST_WEATHER, &w, sizeof(w));
  if (same) {
    sync_weather();   /* back from stale, perhaps: nothing else to redraw */
  } else {
    s_weather_fresh = weather_fresh();
    mark_info(widgets_weather_bounds(s_lay.weather));
  }
}

/* Copies what fits of `text`, never the first bytes alone of a character
 * that takes several. */
static void copy_utf8(char *dst, size_t n, const char *text) {
  size_t len = strlen(text);
  if (len > n - 1) {
    len = n - 1;
    while (len > 0 && ((unsigned char)text[len] & 0xC0) == 0x80) len--;
  }
  memcpy(dst, text, len);
  dst[len] = '\0';
}

void face_on_complication(const char *text, int32_t ttl_min) {
  char next[COMPLICATION_LEN];
  memset(next, 0, sizeof(next));
  copy_utf8(next, sizeof(next), text ? text : "");
  if (ttl_min <= 0) ttl_min = WEATHER_TTL_DEFAULT_MIN;
  bool same = strcmp(next, s_state.complication) == 0;
  memcpy(s_state.complication, next, sizeof(next));
  s_state.complication_until = next[0] ? time(NULL) + ttl_min * 60 : 0;
  /* As often as the weather is written: when the reading changes, no
   * oftener than the setting says, and as the last one nears its end. */
  StoredComplication sc;
  memset(&sc, 0, sizeof(sc));
  sc.until = (int32_t)s_state.complication_until;
  memcpy(sc.text, next, sizeof(next));
  persist_write_data(PERSIST_COMPLICATION, &sc, sizeof(sc));
  if (same) {
    sync_complication();   /* back from stale, perhaps */
  } else {
    s_complication_fresh = complication_fresh();
    /* Turned off, there is nothing of it on the banner to redraw. */
    if (settings_get()->show_complication) mark_ribbon();
  }
}

void face_on_settings(DictionaryIterator *iter) {
  if (!settings_apply(iter)) return;
  apply_settings();
  s_weather_fresh = weather_fresh();
  s_complication_fresh = complication_fresh();
  paint_mark_all();
}

void face_on_focus(bool in_focus) {
  if (in_focus) paint_mark_all();
}

/* Lays the face out again for s_visible_h. The dice keep their places on
 * the stage; the stage and the scene are what move. */
static void relayout(void) {
  /* A roll in flight holds the old stage: it ends where it was going. */
  physics_cancel();
  tumble_cancel(&s_hour_tumble);
  tumble_cancel(&s_tens_tumble);
  tumble_cancel(&s_ones_tumble);

  layout_build(GRect(0, 0, s_lay.screen.w, s_lay.screen.h));
  paint_set_frame(1, s_lay.ribbon);
  paint_set_frame(2, s_lay.stage);
  paint_set_frame(3, s_lay.info);
  tumble_init(&s_hour_tumble, &s_hour_die, s_lay.stage);
  tumble_init(&s_tens_tumble, &s_tens_die, s_lay.stage);
  tumble_init(&s_ones_tumble, &s_ones_die, s_lay.stage);
  physics_init(s_lay.stage, &s_hour_die, &s_tens_die, &s_ones_die,
               s_lay.felt, s_lay.round_tray ? s_lay.tray_frame : 0, s_lay.round_tray);
  journey_set_geometry(&s_lay.journey, s_lay.info.origin);
  paint_mark_all();
}

void face_on_unobstructed(int16_t visible_h) {
  if (visible_h >= s_lay.screen.h) visible_h = 0;
  if (visible_h == s_visible_h) return;
  s_visible_h = visible_h;
  relayout();
}
