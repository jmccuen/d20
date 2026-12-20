/*
 * settings.h — user configuration, persisted on the watch.
 *
 * The phone-side config page (src/pkjs, built with Clay) sends each
 * setting under its message key. settings_apply() folds an incoming
 * message into the stored settings and saves them; face.c then re-reads
 * settings_get() and redraws.
 */

#pragma once

#include <pebble.h>

typedef enum {
  TEMP_UNIT_C,
  TEMP_UNIT_F,
} TempUnit;

typedef enum {
  DIST_UNIT_STEPS,   /* step count ("4.2k") */
  DIST_UNIT_KM,      /* walked distance ("3.1km") */
  DIST_UNIT_MI,      /* walked distance ("1.9mi") */
} DistUnit;

typedef enum {
  FAMILIAR_RAVEN,
  FAMILIAR_OWL,
  FAMILIAR_CAT,
  FAMILIAR_BAT,
  FAMILIAR_FOX,
  FAMILIAR_FROG,
  FAMILIAR_COUNT,
} Familiar;

typedef struct {
  uint8_t  theme;        /* ThemeId */
  uint8_t  dice_style;   /* DiceStyle */
  uint8_t  temp_unit;    /* TempUnit */
  uint8_t  dist_unit;    /* DistUnit */
  uint8_t  familiar;     /* Familiar */
  int32_t  step_goal;
} Settings;

/* Reads persisted settings (or defaults). Call once at startup. */
void settings_load(void);

const Settings *settings_get(void);

/* Applies any settings found in `iter` and persists them. Returns true
 * if anything changed. */
bool settings_apply(DictionaryIterator *iter);
