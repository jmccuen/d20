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
  HOUR_MODE_WATCH,   /* follow clock_is_24h_style() */
  HOUR_MODE_12,      /* D12, 1..12 */
  HOUR_MODE_24,      /* D20, 0..23 */
} HourMode;

/* When the dice are thrown across the tray on their own. Between
 * throws a changed die still tips onto its new face in place. */
typedef enum {
  AUTO_ROLL_NEVER,   /* no automatic throws */
  AUTO_ROLL_HOUR,    /* a throw when the hour changes */
  AUTO_ROLL_MINUTE,  /* a throw every minute */
} AutoRoll;

/* What the heart shows. The watch decides when heart rate is measured
 * (its own Health setting, and all through a workout); this only picks
 * which of its readings the face follows. */
typedef enum {
  HEART_RATE_MINUTE,   /* the watch's figure for the minute */
  HEART_RATE_LIVE,     /* each reading while the watch is measuring */
  HEART_RATE_HIDDEN,   /* no heart */
} HeartRateMode;

typedef enum {
  FAMILIAR_RAVEN,
  FAMILIAR_OWL,
  FAMILIAR_CAT,
  FAMILIAR_BAT,
  FAMILIAR_FOX,
  FAMILIAR_FROG,
  FAMILIAR_COUNT,
} Familiar;

/* Who walks the trail. Order matches the config page and journey.c. */
typedef enum {
  ADVENTURER_MAGE = 0,
  ADVENTURER_FIGHTER,
  ADVENTURER_RANGER,
  ADVENTURER_ROGUE,
  ADVENTURER_CLERIC,
  ADVENTURER_BARD,
  ADVENTURER_COUNT,
} Adventurer;

typedef struct {
  uint8_t  theme;        /* ThemeId */
  uint8_t  dice_style;   /* DiceStyle */
  uint8_t  temp_unit;    /* TempUnit */
  uint8_t  dist_unit;    /* DistUnit */
  uint8_t  familiar;     /* Familiar */
  uint8_t  hour_mode;    /* HourMode */
  int32_t  step_goal;
  uint8_t  auto_roll;    /* AutoRoll */
  bool     roll_on_shake;  /* a shake / tap throws the dice, whatever auto_roll is */
  bool     always_d20;     /* 12-hour time on a D20 (1..12) instead of a D12 */
  bool     flick_d20;      /* a flick rolls a random D20 before the time dice */
  uint8_t  adventurer;     /* Adventurer: who walks the trail */
  /* The first three sit in what was padding, which blobs stored before
   * they existed hold as zeros: zero has to be the default for each. */
  bool     roll_when_low;  /* keep rolling and walking on a low battery */
  uint8_t  heart_rate;     /* HeartRateMode */
  bool     hide_weather;   /* no cloud, and the phone stops looking the weather up */
  bool     hide_sleep;     /* no smoke over the first camp, nor the hours in it */
  /* In padding too, so zero is the default here as well. */
  bool     show_complication;  /* the banner leads with a reading from a plugin */
} Settings;

/* Reads persisted settings (or defaults). Call once at startup. */
void settings_load(void);

const Settings *settings_get(void);

/* True if the hour die should show 24-hour time. */
bool settings_use_24h(void);

/* Applies any settings found in `iter` and persists them. Returns true
 * if anything changed. */
bool settings_apply(DictionaryIterator *iter);
