/*
 * widgets.h — date ribbon, familiar, and the scene objects that carry
 * the stats: heart (heart rate), cloud (weather), torch (battery).
 */

#pragma once

#include <pebble.h>

/* Frame order of resources/scene/sky.png (tools/gen_icons.py). */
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
 * on_page: drawn straight on the page (round) rather than the banner. */
void widgets_draw_familiar(GContext *ctx, GPoint c, bool bluetooth, bool on_page);

/* Torch frame for a battery percentage: 0 full .. 3 out. */
uint8_t widgets_torch_state(uint8_t pct);

/* The scene objects. Each carries its own number, so every number keeps
 * a fixed place and a high-contrast surface:
 *   heart   — big heart centred on c, BPM written inside in white
 *   weather — a cloud dressed for the weather centred on c, the
 *             temperature written on the cloud
 *   torch   — 2x torch whose flame burns down with the battery; top is
 *             the top-centre of the sprite; the number burns in the
 *             flame (`ink` once the flame is down to embers) */
void widgets_draw_heart(GContext *ctx, GPoint c, const char *bpm);
void widgets_draw_weather(GContext *ctx, GPoint c, uint8_t icon, const char *temp);
void widgets_draw_torch(GContext *ctx, GPoint top, uint8_t pct,
                        const char *pct_text, GColor ink);
