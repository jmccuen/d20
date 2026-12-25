/* Host-side mock of the Pebble runtime for tools/preview. See run.sh. */
#include "pebble.h"
#include "face.h"
extern FILE *g_out;
extern struct tm g_tm;
extern int g_steps, g_dist, g_sleep, g_hr, g_activities;
extern bool g_24h;
int mock_anim_step(uint32_t dt);
int mock_fire_timers(void);
extern unsigned long g_now_ms;
extern time_t g_time;

/* Rows the timeline quick view leaves showing (PebbleOS: 59 rows off the
 * bottom of a rectangular screen at the large text size, 51 on the
 * Time's, everything below 112/180 of a round one). */
#ifdef PBL_ROUND
#define QUICK_VIEW_Y (PBL_DISPLAY_HEIGHT * 112 / 180)
#elif PBL_DISPLAY_HEIGHT < 200
#define QUICK_VIEW_Y (PBL_DISPLAY_HEIGHT - 51)
#else
#define QUICK_VIEW_Y (PBL_DISPLAY_HEIGHT - 59)
#endif

/* Draws the quick view's place over the last frame, as a plain slab. */
static void quick_view_slab(void) {
  fprintf(g_out, "BEGIN 0 0 %d %d\nRECT %d 0 %d %d %d 0\nEND\n", PBL_DISPLAY_WIDTH, PBL_DISPLAY_HEIGHT,
          0xEA, QUICK_VIEW_Y, PBL_DISPLAY_WIDTH, PBL_DISPLAY_HEIGHT - QUICK_VIEW_Y);
}
void mock_render(Layer *root);
DictionaryIterator *mock_dict(int n, const uint32_t *keys, const char **vals);
struct Window { Layer *root; GColor bg; };

static struct Window s_win;

/* A redraw, as the watch does one: only what the face marked is drawn,
 * on top of what the last frame left. */
static void frame(const char *name) {
  fprintf(g_out, "FRAME %s\n", name);
  mock_render(s_win.root);
}

static void set_date(int mon, int mday) {   /* 2026; mon 0-based */
  static const int cum[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
  g_tm.tm_year = 126; g_tm.tm_mon = mon; g_tm.tm_mday = mday;
  g_tm.tm_yday = cum[mon] + mday - 1;
  g_tm.tm_wday = (4 + g_tm.tm_yday) % 7;     /* 1 Jan 2026 was a Thursday */
}

static void set_time(int h, int m) {
  if (!g_tm.tm_year) set_date(4, 27);
  g_tm.tm_hour = h; g_tm.tm_min = m;
}

static void settings(const char *theme, const char *dice, const char *fam, const char *temp, const char *dist) {
  uint32_t k[] = { MESSAGE_KEY_THEME, MESSAGE_KEY_DICE_STYLE, MESSAGE_KEY_FAMILIAR, MESSAGE_KEY_TEMP_UNIT, MESSAGE_KEY_DISTANCE_UNIT };
  const char *v[] = { theme, dice, fam, temp, dist };
  face_on_settings(mock_dict(5, k, v));
}

static void hour_mode(const char *m) {
  uint32_t k[] = { MESSAGE_KEY_HOUR_MODE };
  const char *v[] = { m };
  face_on_settings(mock_dict(1, k, v));
}

/* A wrist flick: the free D20 roll. */
static void tap(void) { face_on_tap(0, 0); }

static void settle(void) { while (mock_anim_step(33)) {} }

/* Store assets: frames named <asset>_<NNN>; tools/preview/store.py turns
 * each asset into a GIF (identical frames merge into one long frame). */
static int s_n;
static char s_asset[32];
static void begin(const char *asset) { snprintf(s_asset, sizeof(s_asset), "%s", asset); s_n = 0; }
static void shot(void) { char n[48]; sprintf(n, "%s_%03d", s_asset, s_n++); frame(n); }
static void hold(int ms) { for (int t = 0; t < ms; t += 33) { g_now_ms += 33; shot(); } }
static void play(void) { do shot(); while (mock_anim_step(33)); shot(); }

/* One moment of someone's day: date, time and every stat. */
typedef struct {
  int mon, mday, h, m;
  int steps, batt, temp, icon, hr, sleep_h;
} Scene;

static void scene(const Scene *c) {
  g_steps = c->steps;
  g_dist  = c->steps * 3 / 4;
  g_hr    = c->hr;
  g_sleep = c->sleep_h * 3600 + 600;
  face_on_battery((BatteryChargeState){ .charge_percent = c->batt });
  face_on_weather(c->temp, WEATHER_TEMP_UNKNOWN, c->icon, 0);
  face_on_health(HealthEventHeartRateUpdate);
  set_date(c->mon, c->mday);
  set_time(c->h, c->m);
  face_on_tick(&g_tm, MINUTE_UNIT | HOUR_UNIT | DAY_UNIT);
  settle();
}

/* A minute passes with "throw every minute" on: the time dice are thrown. */
static void store_roll(const char *asset, const char *theme, const char *fam,
                       const char *temp, const char *dist, const Scene *c, unsigned seed) {
  uint32_t k[] = { MESSAGE_KEY_AUTO_ROLL };
  const char *minute[] = { "2" }, *never[] = { "0" };
  settings(theme, "0", fam, temp, dist);
  scene(c);
  face_on_settings(mock_dict(1, k, minute));
  srand(seed);
  begin(asset);
  hold(900);
  set_time(c->h, c->m + 1);
  face_on_tick(&g_tm, MINUTE_UNIT);
  play();
  hold(1600);
  face_on_settings(mock_dict(1, k, never));
}

/* Wrist flick: the free D20 thrown across the tray, the hold, then the
 * throw back to the time. */
static void store_d20(const char *asset, const char *theme, const Scene *c, unsigned seed) {
  settings(theme, "0", "0", "0", "0");
  scene(c);
  uint32_t k[] = { MESSAGE_KEY_FLICK_D20 };
  const char *on[] = { "1" }, *off[] = { "0" };
  face_on_settings(mock_dict(1, k, on));
  srand(seed);
  begin(asset);
  hold(700);
  tap();
  play();
  hold(1800);
  mock_fire_timers();
  play();
  hold(1200);
  face_on_settings(mock_dict(1, k, off));
}

static void store_day(void) {
  /* The torch passes through all five flames (one per 20%). */
  static const struct { int h, m, steps, batt, temp, icon, hr; } day[] = {
    {  7, 12,   350,  96, 12, 0,  64 },
    {  9, 38,  2200,  74, 17, 1,  92 },
    { 12,  5,  4400,  52, 22, 1,  78 },
    { 14, 47,  6600,  31, 24, 2, 118 },
    { 17, 20,  8500,  12, 19, 3,  96 },
    { 19, 56, 10200,   5, 15, 5,  70 },
  };
  set_date(4, 27);
  g_sleep = 7 * 3600 + 600;
  settings("0", "0", "0", "0", "0");
  begin("day");
  for (unsigned i = 0; i < sizeof(day) / sizeof(day[0]); i++) {
    g_steps = day[i].steps;
    g_dist  = day[i].steps * 3 / 4;
    g_hr    = day[i].hr;
    face_on_battery((BatteryChargeState){ .charge_percent = day[i].batt });
    face_on_weather(day[i].temp, WEATHER_TEMP_UNKNOWN, day[i].icon, 0);
    face_on_health(HealthEventHeartRateUpdate);
    set_time(day[i].h, day[i].m);
    face_on_tick(&g_tm, MINUTE_UNIT | HOUR_UNIT | (i == 0 ? DAY_UNIT : 0));
    play();
    hold(1100);
  }
}

static void store_still(const char *asset, const char *theme, const char *dice,
                        const char *fam, const char *temp, const char *dist,
                        const Scene *c) {
  settings(theme, dice, fam, temp, dist);
  scene(c);
  begin(asset);
  shot();
}

/* --- Store page --------------------------------------------------------- */

/* The five GIFs of a watch's store page. Each is a morning, a roll of
 * the D20, the throw back to the time, and then the day going by: the
 * hours, the steps, the weather and the battery. The first is the face
 * as it is installed; the next three are a theme each, with the other
 * ways of showing the hour. The fifth is what the Pebble app's plugins
 * put on the face: a complication leading the banner, kept up through
 * the day, and a D20 rolled on the phone. tools/preview/store.py makes
 * the GIFs. */

typedef struct { int h, m, steps, batt, temp, icon, hr; } Moment;

static void moment(const Moment *c, TimeUnits units) {
  g_steps = c->steps;
  g_dist  = c->steps * 3 / 4;
  g_hr    = c->hr;
  face_on_battery((BatteryChargeState){ .charge_percent = c->batt });
  face_on_weather(c->temp, WEATHER_TEMP_UNKNOWN, c->icon, 0);
  face_on_health(HealthEventHeartRateUpdate);
  set_time(c->h, c->m);
  face_on_tick(&g_tm, units);
}

/* A seed with which the next flick rolls `value`: a flick draws the
 * face the D20 comes in on, then the one it lands on. */
static unsigned seed_for_roll(int value) {
  for (unsigned s = 1; ; s++) {
    srand(s);
    rand();
    if (1 + rand() % 20 == value) return s;
  }
}

typedef struct {
  const char *asset;
  /* THEME, DICE_STYLE, FAMILIAR, ADVENTURER, TEMP_UNIT, DISTANCE_UNIT,
   * HOUR_MODE, ALWAYS_D20, LOW_POWER */
  const char *set[9];
  int mon, mday;       /* the date, 2026 */
  int roll;            /* what the D20 lands on */
  Moment day[5];
  /* With the Pebble app's plugins. `lead`: the complication the phone
   * has for the banner at each of the five moments; none, and the
   * setting is off. `phone_roll`: the D20 is rolled on the phone, by the
   * face's plugin, and not by a flick. */
  const char *lead[5];
  bool phone_roll;
} StoreGif;

static void store_gif(const StoreGif *g) {
  uint32_t k[] = { MESSAGE_KEY_THEME, MESSAGE_KEY_DICE_STYLE, MESSAGE_KEY_FAMILIAR,
                   MESSAGE_KEY_ADVENTURER, MESSAGE_KEY_TEMP_UNIT, MESSAGE_KEY_DISTANCE_UNIT,
                   MESSAGE_KEY_HOUR_MODE, MESSAGE_KEY_ALWAYS_D20, MESSAGE_KEY_LOW_POWER,
                   MESSAGE_KEY_AUTO_ROLL, MESSAGE_KEY_ROLL_ON_SHAKE, MESSAGE_KEY_FLICK_D20,
                   MESSAGE_KEY_HEART_RATE, MESSAGE_KEY_WEATHER_INTERVAL, MESSAGE_KEY_SHOW_SLEEP,
                   MESSAGE_KEY_COMPLICATION_INTERVAL };
  /* The rest as the settings page has them to begin with; the
   * complication is on for a GIF that has one. */
  const char *v[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, "1", "1", "1", "0", "60", "1",
                        g->lead[0] ? "15" : "0" };
  for (int i = 0; i < 9; i++) v[i] = g->set[i];
  face_on_settings(mock_dict(16, k, v));

  set_date(g->mon, g->mday);
  g_sleep = 7 * 3600 + 600;
  moment(&g->day[0], MINUTE_UNIT | HOUR_UNIT | DAY_UNIT);
  settle();

  begin(g->asset);
  hold(600);
  if (g->lead[0]) {     /* the phone's first reading takes the day count's place */
    face_on_complication(g->lead[0], 0);
    hold(900);
  }
  srand(seed_for_roll(g->roll));
  if (g->phone_roll) face_on_roll((int16_t)g->roll);
  else tap();
  play();
  hold(1300);
  mock_fire_timers();   /* the D20 has been on show long enough */
  play();
  hold(500);
  for (unsigned i = 1; i < sizeof(g->day) / sizeof(g->day[0]); i++) {
    if (g->lead[i]) face_on_complication(g->lead[i], 0);
    moment(&g->day[i], MINUTE_UNIT | HOUR_UNIT);
    play();
    hold(700);
  }
  hold(500);
}

static void store_gifs(void) {
  static const StoreGif gifs[] = {
    /* As installed: Parchment, the hour on a D12. With the dice at rest
     * on a low battery, the day ends above 20%. */
    { "1_parchment", { "0", "0", "0", "0", "0", "0", "0", "0", "1" }, 4, 27, 20,
      /*   h   m  steps batt temp icon  hr */
      { {  7, 12,   350,  96, 12, 0,  64 },
        {  9, 38,  2600,  74, 17, 1,  92 },
        { 12,  5,  5100,  52, 22, 1,  78 },
        { 14, 47,  7600,  33, 24, 2, 118 },
        { 17, 20, 10200,  22, 19, 3,  96 } } },
    /* Midnight, 24-hour time on a D20, miles and Fahrenheit. */
    { "2_midnight_24h", { "1", "0", "1", "1", "1", "2", "2", "0", "0" }, 9, 31, 14,
      { { 13,  5,  3900,  88, 14, 1,  71 },
        { 15, 40,  5800,  63, 13, 2,  88 },
        { 18, 22,  7400,  44, 10, 5, 104 },
        { 20, 51,  9100,  26,  8, 3,  76 },
        { 23, 14, 10600,   9,  6, 2,  62 } } },
    /* Blood Moon, 12-hour time on a D20, kilometres. */
    { "3_bloodmoon_d20", { "2", "0", "2", "3", "0", "1", "1", "1", "0" }, 1, 13, 1,
      { {  6, 21,   650, 100,  3, 5,  58 },
        {  8, 15,  2900,  81,  5, 3,  83 },
        { 10, 48,  5200,  60,  9, 2,  97 },
        { 13, 30,  8100,  42, 12, 1, 121 },
        { 16,  2, 11300,  15, 11, 0,  74 } } },
    /* Frostfell, the D12 again, a winter's day. */
    { "4_frostfell", { "3", "0", "3", "4", "0", "0", "1", "0", "0" }, 11, 21, 17,
      { {  8,  3,   900,  92, -6, 4,  61 },
        { 10, 30,  3300,  70, -3, 4,  85 },
        { 12, 45,  5600,  48,  0, 2,  79 },
        { 15, 10,  8200,  30,  1, 1, 102 },
        { 17, 55, 10400,   6, -2, 0,  68 } } },
    /* With the Pebble app's plugins: Parchment with emerald dice. The
     * banner leads with the phone's battery, which is what the app's own
     * list of complications comes to while the cloud has the temperature,
     * and the D20 is rolled on the phone. */
    { "5_plugins", { "0", "7", "4", "2", "0", "0", "0", "0", "1" }, 5, 21, 18,
      { {  8, 20,   700,  91, 16, 0,  66 },
        { 10, 45,  3100,  78, 21, 1,  90 },
        { 13, 10,  5600,  64, 25, 0,  81 },
        { 15, 35,  8300,  47, 26, 1, 112 },
        { 18,  5, 10800,  29, 22, 2,  73 } },
      { "96%", "84%", "71%", "58%", "42%" }, true },
  };
  for (unsigned i = 0; i < sizeof(gifs) / sizeof(gifs[0]); i++) store_gif(&gifs[i]);
}

int main(int argc, char **argv) {
  g_out = fopen(argv[1], "w");
  const char *mode = argc > 2 ? argv[2] : "static";
  srand(7);
  fprintf(g_out, "SCREEN %d %d %d\n", PBL_DISPLAY_WIDTH, PBL_DISPLAY_HEIGHT,
#ifdef PBL_ROUND
          1
#else
          0
#endif
  );
  s_win.root = layer_create(GRect(0, 0, PBL_DISPLAY_WIDTH, PBL_DISPLAY_HEIGHT));
  set_time(10, 25);
  face_init(&s_win);
  /* The scenarios are written for no automatic throws: a tick tips the
   * dice over, and the ones that want a throw ask for it. */
  { uint32_t k[] = { MESSAGE_KEY_AUTO_ROLL }; const char *never[] = { "0" };
    face_on_settings(mock_dict(1, k, never)); }
  face_on_battery((BatteryChargeState){ .charge_percent = 85 });
  face_on_bluetooth(true);
  face_on_weather(28, WEATHER_TEMP_UNKNOWN, 1, 0);
  face_on_health(HealthEventHeartRateUpdate);
  face_on_tick(&g_tm, MINUTE_UNIT | HOUR_UNIT | DAY_UNIT);
  while (mock_anim_step(33)) {}

  if (!strcmp(mode, "static")) {
    frame("parchment");
    settings("1", "0", "1", "1", "2"); frame("midnight");
    settings("2", "0", "2", "0", "1"); frame("bloodmoon");
    settings("3", "0", "3", "1", "0"); frame("frostfell");
    settings("0", "4", "4", "0", "0"); frame("obsidian");
    settings("0", "5", "5", "0", "0"); frame("ruby");
    settings("0", "0", "0", "0", "0");
    hour_mode("2");
    for (int h = 0; h < 24; h += 1) { set_time(h, 25); face_on_tick(&g_tm, MINUTE_UNIT); settle();
      char n[16]; sprintf(n, "h24_%02d", h); frame(n); }
    hour_mode("1");
    /* every value on each die */
    for (int h = 1; h <= 12; h++) { set_time(h, h == 12 ? 0 : (h * 5 + h % 10) % 60); face_on_tick(&g_tm, MINUTE_UNIT); while (mock_anim_step(33)) {}
      char n[16]; sprintf(n, "val%02d", h); frame(n); }
  } else if (!strcmp(mode, "throw")) {
    tap();
    int i = 0; char n[16];
    do { sprintf(n, "t%03d", i++); frame(n); } while (mock_anim_step(33));
    sprintf(n, "t%03d", i++); frame(n);
  } else if (!strcmp(mode, "store")) {
    store_gifs();
  } else if (!strcmp(mode, "gallery")) {
    /* A still of every theme and adventurer, and each kind of roll on its
     * own. The dice roll at every battery level. */
    { uint32_t k[] = { MESSAGE_KEY_LOW_POWER }; const char *off[] = { "0" };
      face_on_settings(mock_dict(1, k, off)); }
    /*                     mon day  h   m  steps batt temp icon  hr sleep */
    static const Scene
      wed   = {  4, 27, 10,  8,  4287, 88,  22, 1,  72, 7 },
      hallo = {  9, 31, 11, 47,  9100, 34,   8, 3,  64, 6 },
      fri13 = {  1, 13,  6, 21,   650, 100, 12, 5,  58, 8 },
      solst = { 11, 21,  2, 35,  6600, 52,  -3, 4,  96, 5 },
      july4 = {  6,  4,  7, 56, 12400, 13,  31, 0, 118, 7 },
      spring= {  2, 17,  8, 15,  2200, 71,  14, 2,  80, 9 },
      night = {  0,  1, 21, 47,  7300, 63,   1, 4,  67, 4 },
      lunch = {  3,  9, 12, 30,  5100, 45,  18, 1,  84, 7 },
      dusk  = {  8, 19,  6, 42,  8800, 27,  15, 3,  76, 6 },
      dawn  = {  2,  1,  5, 59,   120, 99,   4, 2,  61, 8 };
    store_still("still_parchment", "0", "0", "0", "0", "0", &wed);
    store_still("still_midnight",  "1", "0", "1", "1", "2", &hallo);
    store_still("still_bloodmoon", "2", "0", "2", "0", "1", &fri13);
    store_still("still_frostfell", "3", "0", "3", "0", "0", &solst);
    store_still("still_obsidian",  "0", "4", "4", "1", "0", &july4);
    store_still("still_emerald",   "1", "7", "5", "0", "1", &spring);
    store_roll("roll_parchment", "0", "0", "0", "0", &lunch, 11);
    store_roll("roll_midnight",  "1", "1", "1", "2", &dusk, 23);
    store_roll("roll_bloodmoon", "2", "2", "0", "1", &dawn, 37);
    store_roll("roll_frostfell", "3", "3", "1", "0", &spring, 41);
    hour_mode("2");
    store_still("still_d20", "3", "0", "3", "0", "0", &night);
    store_roll("roll_d20", "1", "4", "0", "0", &night, 53);
    hour_mode("1");
    store_d20("roll_free_d20", "0", &lunch, 5);
    { uint32_t k[] = { MESSAGE_KEY_ALWAYS_D20 }; const char *on[] = { "1" }, *off[] = { "0" };
      face_on_settings(mock_dict(1, k, on));
      store_still("still_d20_12h", "2", "0", "2", "0", "0", &dusk);
      face_on_settings(mock_dict(1, k, off)); }
    { /* the party: one still per adventurer */
      static const char *who[] = { "1", "2", "3", "4", "5" };
      static const char *name[] = { "still_fighter", "still_ranger", "still_rogue", "still_cleric", "still_bard" };
      static const char *theme[] = { "0", "1", "2", "3", "0" };
      uint32_t k[] = { MESSAGE_KEY_ADVENTURER };
      for (int i = 0; i < 5; i++) {
        const char *v[] = { who[i] };
        face_on_settings(mock_dict(1, k, v));
        store_still(name[i], theme[i], "0", "0", "0", "0", i % 2 ? &dusk : &lunch);
      }
      const char *mage[] = { "0" };
      face_on_settings(mock_dict(1, k, mage));
    }
    store_day();
  } else if (!strcmp(mode, "rollcfg")) {
    /* Settings check: prints how many animation frames each event runs. */
    #define FRAMES(label) do { int f = 0; while (mock_anim_step(33)) f++; \
      fprintf(stderr, "%-34s %d frames\n", label, f); } while (0)
    uint32_t k[] = { MESSAGE_KEY_AUTO_ROLL, MESSAGE_KEY_ROLL_ON_SHAKE };
    const char *v1[] = { "0", "1" }, *v2[] = { "2", "1" }, *v3[] = { "1", "0" };
    face_on_settings(mock_dict(2, k, v1));
    set_time(10, 26); face_on_tick(&g_tm, MINUTE_UNIT); FRAMES("never: minute tick (tumble)");
    tap();                                  FRAMES("flick on: flick (throw)");
    { uint32_t kd[] = { MESSAGE_KEY_FLICK_D20 }; const char *on[] = { "1" }, *off[] = { "0" };
      face_on_settings(mock_dict(1, kd, on));
      tap();                                FRAMES("flick + D20 first: flick (D20 throw)");
      mock_fire_timers();                   FRAMES("  ...then the time dice (throw)");
      face_on_settings(mock_dict(1, kd, off)); }
    face_on_settings(mock_dict(2, k, v2));
    set_time(10, 27); face_on_tick(&g_tm, MINUTE_UNIT); FRAMES("minute: minute tick (throw)");
    face_on_settings(mock_dict(2, k, v3));
    set_time(10, 28); face_on_tick(&g_tm, MINUTE_UNIT); FRAMES("hour: minute tick (tumble)");
    set_time(11, 0); face_on_tick(&g_tm, MINUTE_UNIT | HOUR_UNIT); FRAMES("hour: hour tick (throw)");
    tap();                                  FRAMES("flick off: flick (nothing)");
  } else if (!strcmp(mode, "soak")) {
    /* Every kind of change in a shuffled order, often before the last one
     * has finished animating, with a frame after every step. verify.sh
     * runs this twice, once repainting only what changed and once
     * repainting everything, and compares the frames. */
    unsigned r = 2463534242u;
    #define RND(n) ((int)(((r = r * 1664525u + 1013904223u) >> 8) % (unsigned)(n)))
    #define SET1(key, val) do { uint32_t k1[] = { key }; char b1[8]; const char *v1[] = { b1 }; \
      sprintf(b1, "%d", (val)); face_on_settings(mock_dict(1, k1, v1)); } while (0)
    int events = argc > 3 ? atoi(argv[3]) : 160;
    int h = 10, m = 25, yday = 146, n = 0;
    bool bt = true, quick_view = false;
    char name[16];
    for (int i = 0; i < events; i++) {
      bool tick = false;
      TimeUnits units = MINUTE_UNIT;
      switch (RND(20)) {
        case 0: case 1: case 2:                       /* a minute passes */
          tick = true; break;
        case 3:                                       /* the hour is about to turn */
          m = 58; tick = true; break;
        case 4:                                       /* midnight is */
          h = 23; m = 58; tick = true; break;
        case 5: case 6:                               /* a flick */
          tap(); break;
        case 7:                                       /* a walk */
          g_steps += RND(1800); g_dist = g_steps * 3 / 4; tick = true; break;
        case 8: {
          int pct = RND(101);
          bool plugged = RND(4) == 0;
          face_on_battery((BatteryChargeState){ .charge_percent = pct, .is_plugged = plugged }); break;
        }
        case 9: {                                     /* some reports go stale within minutes */
          int temp = RND(60) - 15;
          int icon = RND(6);
          face_on_weather(temp, WEATHER_TEMP_UNKNOWN, icon, RND(3) ? 0 : 2 + RND(5)); break;
        }
        case 10:
          g_hr = RND(5) ? 48 + RND(140) : 0; face_on_health(HealthEventHeartRateUpdate); break;
        case 11:
          bt = !bt; face_on_bluetooth(bt); break;
        case 12:                                      /* asleep, awake */
          g_activities = g_activities ? 0 : HealthActivitySleep;
          face_on_health(HealthEventSleepUpdate); break;
        case 13:
          g_sleep = RND(4) ? RND(10 * 3600) : 0; tick = true; break;
        case 14:                                      /* the D20 has been on show long enough */
          mock_fire_timers(); break;
        case 15:                                      /* the timeline quick view comes or goes */
          quick_view = !quick_view;
          face_on_unobstructed(quick_view ? QUICK_VIEW_Y : PBL_DISPLAY_HEIGHT); break;
        case 16:                                      /* hours pass: readings and reports go stale */
          g_time += 3 * 3600; tick = true; break;
        case 17: {                                    /* a plugin's reading for the banner, or none */
          static const char *const text[] = { "84%", ("72\xC2\xB0" "F"), "14:30", "$123.45", "" };
          int which = RND(5);
          face_on_complication(text[which], RND(3) ? 0 : 2 + RND(5)); break;
        }
        case 18:                                      /* the face's plugin rolled a D20 */
          face_on_roll(1 + RND(20)); break;
        default:
          switch (RND(15)) {
            case 0: SET1(MESSAGE_KEY_THEME, RND(4)); break;
            case 1: SET1(MESSAGE_KEY_DICE_STYLE, RND(8)); break;
            case 2: SET1(MESSAGE_KEY_DISTANCE_UNIT, RND(3)); break;
            case 3: SET1(MESSAGE_KEY_HOUR_MODE, RND(3)); break;
            case 4: SET1(MESSAGE_KEY_ADVENTURER, RND(6)); break;
            case 5: SET1(MESSAGE_KEY_FLICK_D20, RND(2)); break;
            case 6: SET1(MESSAGE_KEY_AUTO_ROLL, RND(3)); break;
            case 7: SET1(MESSAGE_KEY_ALWAYS_D20, RND(2)); break;
            case 8: SET1(MESSAGE_KEY_LOW_POWER, RND(2)); break;
            case 9: SET1(MESSAGE_KEY_FAMILIAR, RND(6)); break;
            case 10: SET1(MESSAGE_KEY_HEART_RATE, RND(3)); break;
            case 11: SET1(MESSAGE_KEY_WEATHER_INTERVAL, 30 * RND(2)); break;
            case 12: SET1(MESSAGE_KEY_SHOW_SLEEP, RND(2)); break;
            case 13: SET1(MESSAGE_KEY_COMPLICATION_INTERVAL, 15 * RND(2)); break;
            default: SET1(MESSAGE_KEY_STEP_GOAL, 2000 + 1000 * RND(12)); break;
          }
          break;
      }
      if (tick) {
        g_time += 60;
        if (++m >= 60) {
          m = 0; units |= HOUR_UNIT;
          if (++h >= 24) { h = 0; yday = (yday + 1) % 365; units |= DAY_UNIT; g_steps = 0; g_dist = 0; }
        }
        g_tm.tm_yday = yday; g_tm.tm_mday = 1 + yday % 28; g_tm.tm_mon = yday / 31; g_tm.tm_wday = yday % 7;
        set_time(h, m);
        face_on_tick(&g_tm, units);
      }
      /* One event in three is cut short by the next. A frame is only
       * looked at after an animation step: a roll changes its die when it
       * starts and marks it on its first frame, so in between the two
       * runs differ by design (one has not repainted the die yet). */
      int limit = RND(3) ? 400 : 1 + RND(12);
      int k = 0, live;
      do {
        live = mock_anim_step(33);
        sprintf(name, "s%05d", n++); frame(name);
      } while (live && ++k < limit);
    }
    #undef RND
    #undef SET1
  } else if (!strcmp(mode, "transitions") || !strcmp(mode, "transitions_ref")) {
    /* A roll cut across by the battery running low, by falling asleep or
     * by the quick view must leave the face as it would be had nothing
     * been rolling. verify.sh compares this run's frames with the _ref
     * run's, which goes straight to each end state. */
    bool ref = !strcmp(mode, "transitions_ref");
    { uint32_t k[] = { MESSAGE_KEY_FLICK_D20 }; const char *on[] = { "1" };
      face_on_settings(mock_dict(1, k, on)); }

    /* The battery falls under 20% while the D20 is in the air. */
    if (!ref) { tap(); for (int i = 0; i < 10; i++) mock_anim_step(33); }
    face_on_battery((BatteryChargeState){ .charge_percent = 15 });
    if (!ref) { settle(); mock_fire_timers(); settle(); }
    set_time(10, 26); face_on_tick(&g_tm, MINUTE_UNIT); settle();
    face_on_focus(true); frame("low_battery_mid_throw");

    /* Asleep while a minute's tumble is turning, a flick in bed, awake. */
    face_on_battery((BatteryChargeState){ .charge_percent = 85 });
    if (!ref) {
      set_time(10, 27); face_on_tick(&g_tm, MINUTE_UNIT);
      for (int i = 0; i < 3; i++) mock_anim_step(33);
      g_activities = HealthActivitySleep;
      set_time(10, 28); face_on_tick(&g_tm, MINUTE_UNIT);
      for (int i = 0; i < 5; i++) mock_anim_step(33);
      tap();
      set_time(10, 29); face_on_tick(&g_tm, MINUTE_UNIT); settle();
      g_activities = 0;
    }
    set_time(10, 30); face_on_tick(&g_tm, MINUTE_UNIT); settle();
    face_on_focus(true); frame("asleep_mid_tumble");

    /* The quick view arrives mid-throw and leaves mid-tumble. */
    if (!ref) {
      tap(); for (int i = 0; i < 8; i++) mock_anim_step(33);
      face_on_unobstructed(QUICK_VIEW_Y);
      settle(); mock_fire_timers(); settle();
      set_time(10, 31); face_on_tick(&g_tm, MINUTE_UNIT);
      for (int i = 0; i < 3; i++) mock_anim_step(33);
      face_on_unobstructed(PBL_DISPLAY_HEIGHT);
    }
    set_time(10, 32); face_on_tick(&g_tm, MINUTE_UNIT); settle();
    face_on_focus(true); frame("quick_view_mid_roll");
  } else if (!strcmp(mode, "layouts")) {
    /* The scene with each of its optional parts turned off, then with
     * nothing to show in them. */
    static const struct { const char *name, *heart, *weather, *sleep; } v[] = {
      { "all", "0", "30", "1" }, { "no_cloud", "0", "0", "1" }, { "no_heart", "2", "30", "1" },
      { "no_sleep", "0", "30", "0" }, { "no_cloud_no_heart", "2", "0", "1" }, { "steps_and_battery", "2", "0", "0" },
    };
    uint32_t k[] = { MESSAGE_KEY_HEART_RATE, MESSAGE_KEY_WEATHER_INTERVAL, MESSAGE_KEY_SHOW_SLEEP };
    for (unsigned i = 0; i < sizeof(v) / sizeof(v[0]); i++) {
      const char *vals[] = { v[i].heart, v[i].weather, v[i].sleep };
      face_on_settings(mock_dict(3, k, vals));
      settle();
      frame(v[i].name);
    }
    { const char *vals[] = { "0", "30", "1" }; face_on_settings(mock_dict(3, k, vals)); }
    g_hr = 0; g_sleep = 0; g_time += 4 * 3600;
    set_time(10, 26); face_on_tick(&g_tm, MINUTE_UNIT); settle();
    frame("no_readings");
    face_on_unobstructed(QUICK_VIEW_Y);
    frame("quick_view_no_readings");
    quick_view_slab();
    g_hr = 72; g_sleep = 6 * 3600 + 720; face_on_weather(28, WEATHER_TEMP_UNKNOWN, 1, 0);
    set_time(10, 27); face_on_tick(&g_tm, MINUTE_UNIT); settle();
    face_on_unobstructed(PBL_DISPLAY_HEIGHT);
    face_on_unobstructed(QUICK_VIEW_Y);
    frame("quick_view");
    quick_view_slab();
    tap();
    for (int i = 0; i < 14; i++) mock_anim_step(33);
    frame("quick_view_d20");
    quick_view_slab();
    face_on_unobstructed(PBL_DISPLAY_HEIGHT);
    settle(); mock_fire_timers(); settle();
    /* The widest and the narrowest of everything: the goal reached and a
     * long label on the flag, then the first steps of a day on a nearly
     * flat battery. */
    { uint32_t ku[] = { MESSAGE_KEY_DISTANCE_UNIT }; const char *km[] = { "1" }, *steps[] = { "0" };
      face_on_settings(mock_dict(1, ku, km));
      g_steps = 12400; g_dist = 9300; g_hr = 188;
      face_on_battery((BatteryChargeState){ .charge_percent = 100 });
      face_on_weather(-12, WEATHER_TEMP_UNKNOWN, 4, 0);
      face_on_health(HealthEventHeartRateUpdate);
      set_time(12, 59); face_on_tick(&g_tm, MINUTE_UNIT); settle();
      frame("goal_reached");
      face_on_settings(mock_dict(1, ku, steps));
      g_steps = 40; g_dist = 30;
      face_on_battery((BatteryChargeState){ .charge_percent = 7 });
      face_on_weather(4, WEATHER_TEMP_UNKNOWN, 3, 0);
      set_time(7, 2); face_on_tick(&g_tm, MINUTE_UNIT); settle();
      frame("first_steps");
      g_activities = HealthActivitySleep;
      set_time(23, 41); face_on_tick(&g_tm, MINUTE_UNIT); settle();
      frame("asleep");
      g_activities = 0; }
  } else if (!strcmp(mode, "plugins")) {
    /* What the phone's plugins put on the face. A reading leads the
     * banner: a short one, one as long as they come, one gone stale, and
     * the setting turned off. Then a D20 rolled on the phone, in flight
     * and landed on its number. */
    uint32_t k[] = { MESSAGE_KEY_COMPLICATION_INTERVAL };
    const char *on[] = { "15" }, *off[] = { "0" };
    face_on_settings(mock_dict(1, k, on));
    frame("complication_none");
    face_on_complication("84%", 0);
    frame("complication");
    face_on_complication("$123.45", 0);
    frame("complication_long");
    g_time += 4 * 3600;
    set_time(14, 26); face_on_tick(&g_tm, MINUTE_UNIT); settle();
    frame("complication_stale");
    face_on_weather(28, WEATHER_TEMP_UNKNOWN, 1, 0);
    face_on_complication("72\xC2\xB0" "F", 0);
    frame("complication_back");
    face_on_settings(mock_dict(1, k, off));
    frame("complication_off");
    face_on_settings(mock_dict(1, k, on));
    face_on_roll(17);
    for (int i = 0; i < 14; i++) mock_anim_step(33);
    frame("roll_in_flight");
    settle();
    frame("roll_17");
    mock_fire_timers(); settle();
    frame("roll_over");
  } else if (!strcmp(mode, "throw24")) {
    hour_mode("2"); set_time(22, 47); face_on_tick(&g_tm, MINUTE_UNIT | HOUR_UNIT); settle();
    tap();
    int i = 0; char n[16];
    do { sprintf(n, "t%03d", i++); frame(n); } while (mock_anim_step(33));
    sprintf(n, "t%03d", i++); frame(n);
  } else if (!strcmp(mode, "tick")) {
    set_time(10, 59); face_on_tick(&g_tm, MINUTE_UNIT); while (mock_anim_step(33)) {}
    set_time(11, 0); face_on_tick(&g_tm, MINUTE_UNIT | HOUR_UNIT);
    int i = 0; char n[16];
    do { sprintf(n, "k%03d", i++); frame(n); } while (mock_anim_step(33));
    sprintf(n, "k%03d", i++); frame(n);
  }
  fclose(g_out);
  return 0;
}
