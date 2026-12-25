/*
 * widgets.h — date ribbon (with the quill and familiar), the familiar on
 * its own, the heart (heart rate) and the cloud (weather). The battery
 * is the second camp's fire: see journey.h.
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

/* Rectangular: quill + date + familiar across the banner (no quill on
 * the Time). Round: the date on a pill filling `bounds` (familiar drawn
 * separately). The date is "Day 147 · Wed 27 May", a size down if it does
 * not fit; on a small screen, "Wed 27 May".
 * `lead`: a complication to lead with in place of the day count
 * ("84% · Wed 27 May"), or NULL. It loses the weekday before it is left
 * out for want of room. */
void widgets_draw_ribbon(GContext *ctx, GRect bounds, int16_t day_of_year,
                         const char *weekday, const char *date_str,
                         const char *lead, bool bluetooth);

/* The familiar alone, centred on `c`; faint when bluetooth is false.
 * on_page: drawn straight on the page (round) rather than the banner. */
void widgets_draw_familiar(GContext *ctx, GPoint c, bool bluetooth, bool on_page);

/* The scene objects. Each carries its own number:
 *   heart   — heart centred on c, BPM written inside in white (only on
 *             a watch with a heart rate sensor: platform.h)
 *   weather — a cloud dressed for the weather centred on c, the
 *             temperature written on the cloud */
void widgets_draw_heart(GContext *ctx, GPoint c, const char *bpm);
void widgets_draw_weather(GContext *ctx, GPoint c, uint8_t icon, const char *temp);

/* The rectangle each of those stays inside, number included: what to
 * repaint when it changes. */
GRect widgets_familiar_bounds(GPoint c);
GRect widgets_heart_bounds(GPoint c);
GRect widgets_weather_bounds(GPoint c);
