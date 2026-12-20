/*
 * widgets.h — date ribbon, familiar, and the stat chips (heart rate,
 * weather, battery torch).
 */

#pragma once

#include <pebble.h>

typedef enum {
  CHIP_HEART,     /* variant unused */
  CHIP_WEATHER,   /* variant: WeatherIcon */
  CHIP_TORCH,     /* variant: widgets_torch_state(pct) */
} ChipKind;

/* Frame order of resources/icons/weather.png (tools/gen_icons.py). */
typedef enum {
  WEATHER_CLEAR,
  WEATHER_PARTLY,
  WEATHER_CLOUDY,
  WEATHER_RAIN,
  WEATHER_SNOW,
  WEATHER_STORM,
  WEATHER_COUNT,
} WeatherIcon;

/* Load + cache the bitmaps. Call once after the window is created and
 * before the first paint. widgets_deinit releases them. */
void widgets_init(void);
void widgets_deinit(void);

/* Re-applies theme colours to the palettised art (banner, familiar) and
 * loads the chosen familiar sprite (a Familiar value from settings.h).
 * Call after theme_set() and whenever settings change. */
void widgets_apply_theme(uint8_t familiar);

/* Rectangular: banner + familiar + feather + date across `bounds`.
 * Round: the date on a pill filling `bounds` (familiar drawn separately). */
void widgets_draw_ribbon(GContext *ctx, GRect bounds,
                         int16_t day_of_year, const char *date_str,
                         bool bluetooth);

/* The familiar alone, centred on `c`; faint when bluetooth is false.
 * on_panel: drawn on a panel plate (panel ink) rather than the banner. */
void widgets_draw_familiar(GContext *ctx, GPoint c, bool bluetooth, bool on_panel);

/* Torch frame for a battery percentage: 0 full .. 3 out. */
uint8_t widgets_torch_state(uint8_t pct);

/* Icon + number centred on `c`. stacked: icon above the number;
 * otherwise icon to the left of it. */
void widgets_draw_chip(GContext *ctx, ChipKind kind, uint8_t variant,
                       GPoint c, const char *text, bool stacked);
