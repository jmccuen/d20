/*
 * settings.c — persistence and AppMessage parsing for Settings.
 *
 * The struct is stored as one blob under PERSIST_KEY together with a
 * version byte; if the layout changes, bump SETTINGS_VERSION and old
 * blobs are discarded in favour of defaults.
 *
 * Clay sends a select's value as a string and a toggle as an integer,
 * so tuple_int() accepts either.
 */

#include "settings.h"
#include "theme.h"
#include <stdlib.h>

#define PERSIST_KEY       1
#define SETTINGS_VERSION  2

typedef struct {
  uint8_t  version;
  Settings s;
} Stored;

static Settings s_settings;

static void set_defaults(Settings *s) {
  s->theme      = THEME_PARCHMENT;
  s->dice_style = DICE_STYLE_THEME;
  s->temp_unit  = TEMP_UNIT_C;
  s->dist_unit  = DIST_UNIT_STEPS;
  s->familiar   = FAMILIAR_RAVEN;
  s->hour_mode  = HOUR_MODE_WATCH;
  s->step_goal  = 10000;
}

static void clamp(Settings *s) {
  if (s->theme >= THEME_COUNT)           s->theme = THEME_PARCHMENT;
  if (s->dice_style >= DICE_STYLE_COUNT) s->dice_style = DICE_STYLE_THEME;
  if (s->temp_unit > TEMP_UNIT_F)        s->temp_unit = TEMP_UNIT_C;
  if (s->dist_unit > DIST_UNIT_MI)       s->dist_unit = DIST_UNIT_STEPS;
  if (s->familiar >= FAMILIAR_COUNT)     s->familiar = FAMILIAR_RAVEN;
  if (s->hour_mode > HOUR_MODE_24)       s->hour_mode = HOUR_MODE_WATCH;
  if (s->step_goal < 1000)               s->step_goal = 1000;
  if (s->step_goal > 100000)             s->step_goal = 100000;
}

void settings_load(void) {
  set_defaults(&s_settings);
  Stored st;
  if (persist_exists(PERSIST_KEY) &&
      persist_read_data(PERSIST_KEY, &st, sizeof(st)) == (int)sizeof(st) &&
      st.version == SETTINGS_VERSION) {
    s_settings = st.s;
    clamp(&s_settings);
  }
}

const Settings *settings_get(void) {
  return &s_settings;
}

bool settings_use_24h(void) {
  switch (s_settings.hour_mode) {
    case HOUR_MODE_12: return false;
    case HOUR_MODE_24: return true;
    default:           return clock_is_24h_style();
  }
}

static bool tuple_int(Tuple *t, int32_t *out) {
  if (!t) return false;
  switch (t->type) {
    case TUPLE_CSTRING: *out = atoi(t->value->cstring); return true;
    case TUPLE_INT:
      if (t->length == 1)      *out = t->value->int8;
      else if (t->length == 2) *out = t->value->int16;
      else                     *out = t->value->int32;
      return true;
    case TUPLE_UINT:
      if (t->length == 1)      *out = t->value->uint8;
      else if (t->length == 2) *out = t->value->uint16;
      else                     *out = (int32_t)t->value->uint32;
      return true;
    default:
      return false;
  }
}

bool settings_apply(DictionaryIterator *iter) {
  Settings next = s_settings;
  int32_t v;
  bool seen = false;

  if (tuple_int(dict_find(iter, MESSAGE_KEY_THEME), &v))         { next.theme      = (uint8_t)v; seen = true; }
  if (tuple_int(dict_find(iter, MESSAGE_KEY_DICE_STYLE), &v))    { next.dice_style = (uint8_t)v; seen = true; }
  if (tuple_int(dict_find(iter, MESSAGE_KEY_TEMP_UNIT), &v))     { next.temp_unit  = (uint8_t)v; seen = true; }
  if (tuple_int(dict_find(iter, MESSAGE_KEY_DISTANCE_UNIT), &v)) { next.dist_unit  = (uint8_t)v; seen = true; }
  if (tuple_int(dict_find(iter, MESSAGE_KEY_FAMILIAR), &v))      { next.familiar   = (uint8_t)v; seen = true; }
  if (tuple_int(dict_find(iter, MESSAGE_KEY_STEP_GOAL), &v))     { next.step_goal  = v;          seen = true; }
  if (tuple_int(dict_find(iter, MESSAGE_KEY_HOUR_MODE), &v))     { next.hour_mode  = (uint8_t)v; seen = true; }
  if (!seen) return false;

  clamp(&next);
  if (next.theme == s_settings.theme &&
      next.dice_style == s_settings.dice_style &&
      next.temp_unit == s_settings.temp_unit &&
      next.dist_unit == s_settings.dist_unit &&
      next.familiar == s_settings.familiar &&
      next.hour_mode == s_settings.hour_mode &&
      next.step_goal == s_settings.step_goal) {
    return false;
  }
  s_settings = next;

  Stored st;
  memset(&st, 0, sizeof(st));
  st.version = SETTINGS_VERSION;
  st.s = s_settings;
  persist_write_data(PERSIST_KEY, &st, sizeof(st));
  return true;
}
