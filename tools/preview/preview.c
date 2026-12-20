/* Host-side mock of the Pebble runtime for tools/preview. See run.sh. */
#include "pebble.h"
#include "face.h"
extern FILE *g_out;
extern struct tm g_tm;
extern int g_steps;
extern bool g_24h;
int mock_anim_step(uint32_t dt);
void mock_render_layer(Layer *l, int ox, int oy);
DictionaryIterator *mock_dict(int n, const uint32_t *keys, const char **vals);
struct Window { Layer *root; GColor bg; };

static struct Window s_win;

static void frame(const char *name) {
  fprintf(g_out, "FRAME %s\n", name);
  mock_render_layer(s_win.root, 0, 0);
}

static void set_time(int h, int m) {
  g_tm.tm_hour = h; g_tm.tm_min = m; g_tm.tm_yday = 146; g_tm.tm_mday = 27; g_tm.tm_mon = 4; g_tm.tm_year = 126;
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

static void settle(void) { while (mock_anim_step(33)) {} }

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
  face_on_battery((BatteryChargeState){ .charge_percent = 85 });
  face_on_bluetooth(true);
  face_on_weather(28, 1);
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
    face_on_tap(0, 0);
    int i = 0; char n[16];
    do { sprintf(n, "t%03d", i++); frame(n); } while (mock_anim_step(33));
    sprintf(n, "t%03d", i++); frame(n);
  } else if (!strcmp(mode, "throw24")) {
    hour_mode("2"); set_time(22, 47); face_on_tick(&g_tm, MINUTE_UNIT | HOUR_UNIT); settle();
    face_on_tap(0, 0);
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
