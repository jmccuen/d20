/*
 * settings.c — persistence and AppMessage parsing for Settings.
 *
 * The struct is stored as one blob under PERSIST_KEY together with a
 * version byte. New fields go at the end of Settings: an older, shorter
 * blob is still read, and the fields it lacks keep their defaults. Bump
 * SETTINGS_VERSION only when existing fields change meaning; older
 * blobs are then discarded in favour of defaults.
 *
 * Clay sends a select's value as a string and a toggle as an integer,
 * so tuple_int() accepts either.
 */

#include "settings.h"
#include "platform.h"
#include "theme.h"
#include <stddef.h>
#include <stdlib.h>

#define PERSIST_KEY       1
#define SETTINGS_VERSION  2
/* Size of a stored blob before auto_roll / roll_on_shake were added. */
#define STORED_V2_SIZE    ((int)(offsetof(Stored, s) + offsetof(Settings, auto_roll)))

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
  /* As the settings page starts out (config.js): the page sends every
   * value on Save, so a different default here would change on the first
   * Save, whatever was being changed. */
  s->auto_roll  = AUTO_ROLL_HOUR;
  s->roll_on_shake = true;
  s->always_d20 = false;
  s->flick_d20 = true;
  s->adventurer = ADVENTURER_MAGE;
  s->roll_when_low = false;
  s->heart_rate = HAS_HEART ? HEART_RATE_MINUTE : HEART_RATE_HIDDEN;
  s->hide_weather = false;
  s->hide_sleep = false;
  s->show_complication = false;
}

static void clamp(Settings *s) {
  if (s->theme >= THEME_COUNT)           s->theme = THEME_PARCHMENT;
  if (s->dice_style >= DICE_STYLE_COUNT) s->dice_style = DICE_STYLE_THEME;
  if (s->temp_unit > TEMP_UNIT_F)        s->temp_unit = TEMP_UNIT_C;
  if (s->dist_unit > DIST_UNIT_MI)       s->dist_unit = DIST_UNIT_STEPS;
  if (s->familiar >= FAMILIAR_COUNT)     s->familiar = FAMILIAR_RAVEN;
  if (s->adventurer >= ADVENTURER_COUNT) s->adventurer = ADVENTURER_MAGE;
  if (s->hour_mode > HOUR_MODE_24)       s->hour_mode = HOUR_MODE_WATCH;
  if (s->step_goal < 1000)               s->step_goal = 1000;
  if (s->step_goal > 100000)             s->step_goal = 100000;
  if (s->auto_roll > AUTO_ROLL_MINUTE)   s->auto_roll = AUTO_ROLL_NEVER;
  if (s->heart_rate > HEART_RATE_HIDDEN) s->heart_rate = HEART_RATE_MINUTE;
  /* No sensor: whatever was sent, nothing asks for heart rate. */
  if (!HAS_HEART) s->heart_rate = HEART_RATE_HIDDEN;
}

void settings_load(void) {
  set_defaults(&s_settings);
  if (!persist_exists(PERSIST_KEY)) return;
  /* Read over the defaults: a shorter, older blob leaves the newer
   * fields at their default values. */
  Stored st;
  st.version = 0;
  st.s = s_settings;
  int n = persist_read_data(PERSIST_KEY, &st, sizeof(st));
  if (n >= STORED_V2_SIZE && st.version == SETTINGS_VERSION) {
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
  if (tuple_int(dict_find(iter, MESSAGE_KEY_AUTO_ROLL), &v))     { next.auto_roll  = (uint8_t)v; seen = true; }
  if (tuple_int(dict_find(iter, MESSAGE_KEY_ROLL_ON_SHAKE), &v)) { next.roll_on_shake = v != 0; seen = true; }
  if (tuple_int(dict_find(iter, MESSAGE_KEY_ALWAYS_D20), &v))    { next.always_d20 = v != 0; seen = true; }
  if (tuple_int(dict_find(iter, MESSAGE_KEY_FLICK_D20), &v))     { next.flick_d20 = v != 0; seen = true; }
  if (tuple_int(dict_find(iter, MESSAGE_KEY_ADVENTURER), &v))    { next.adventurer = (uint8_t)v; seen = true; }
  if (tuple_int(dict_find(iter, MESSAGE_KEY_LOW_POWER), &v))     { next.roll_when_low = v == 0; seen = true; }
  if (tuple_int(dict_find(iter, MESSAGE_KEY_HEART_RATE), &v))    { next.heart_rate = (uint8_t)v; seen = true; }
  /* The phone's own setting (how often it looks the weather up); 0 is never. */
  if (tuple_int(dict_find(iter, MESSAGE_KEY_WEATHER_INTERVAL), &v)) { next.hide_weather = v == 0; seen = true; }
  if (tuple_int(dict_find(iter, MESSAGE_KEY_SHOW_SLEEP), &v))    { next.hide_sleep = v == 0; seen = true; }
  /* The phone's own setting again (how often it sends the reading); 0 is off. */
  if (tuple_int(dict_find(iter, MESSAGE_KEY_COMPLICATION_INTERVAL), &v)) { next.show_complication = v != 0; seen = true; }
  if (!seen) return false;

  clamp(&next);
  if (next.theme == s_settings.theme &&
      next.dice_style == s_settings.dice_style &&
      next.temp_unit == s_settings.temp_unit &&
      next.dist_unit == s_settings.dist_unit &&
      next.familiar == s_settings.familiar &&
      next.hour_mode == s_settings.hour_mode &&
      next.step_goal == s_settings.step_goal &&
      next.auto_roll == s_settings.auto_roll &&
      next.roll_on_shake == s_settings.roll_on_shake &&
      next.always_d20 == s_settings.always_d20 &&
      next.flick_d20 == s_settings.flick_d20 &&
      next.adventurer == s_settings.adventurer &&
      next.roll_when_low == s_settings.roll_when_low &&
      next.heart_rate == s_settings.heart_rate &&
      next.hide_weather == s_settings.hide_weather &&
      next.hide_sleep == s_settings.hide_sleep &&
      next.show_complication == s_settings.show_complication) {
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
