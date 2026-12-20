/* Host-side mock of the Pebble runtime for tools/preview. See run.sh. */
#include "pebble.h"
#include "face.h"
extern FILE *g_out;
extern struct tm g_tm;
extern int g_steps;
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

int main(int argc, char **argv) {
  g_out = fopen(argv[1], "w");
  const char *mode = argc > 2 ? argv[2] : "static";
  srand(7);
  s_win.root = layer_create(GRect(0, 0, 200, 228));
  set_time(10, 25);
  face_init(&s_win);
  face_on_battery((BatteryChargeState){ .charge_percent = 85 });
  face_on_bluetooth(true);
  face_on_weather(28);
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
    /* every value on each die */
    for (int h = 1; h <= 12; h++) { set_time(h, h == 12 ? 0 : (h * 5 + h % 10) % 60); face_on_tick(&g_tm, MINUTE_UNIT); while (mock_anim_step(33)) {}
      char n[16]; sprintf(n, "val%02d", h); frame(n); }
  } else if (!strcmp(mode, "throw")) {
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
