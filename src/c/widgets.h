/*
 * widgets.h — date ribbon and the HP / torch stat row.
 *
 * Familiar art for the ribbon corner and the six class silhouettes for the
 * journey token will live alongside these in later phases.
 */

#pragma once

#include <pebble.h>

/* Load + cache the bitmap resources used by ribbon and stat-row draw
 * functions. Must be called once after the window is created and
 * before the first paint. widgets_deinit releases them. */
void widgets_init(void);
void widgets_deinit(void);

/* Re-applies theme colours to the palettised art (banner, familiar) and
 * loads the chosen familiar sprite (a Familiar value from settings.h).
 * Call after theme_set() and whenever settings change. */
void widgets_apply_theme(uint8_t familiar);

void widgets_draw_ribbon(GContext *ctx, GRect bounds,
                         int16_t day_of_year, const char *date_str,
                         bool bluetooth);

/* Heart with BPM rendered inside it. `at` is the heart's centre. */
void widgets_draw_heart(GContext *ctx, GPoint at, int16_t heart_rate);

/* Big torch sprite (64x64) with the battery percentage over the handle.
 * `at` is the centre of the sprite. */
void widgets_draw_torch(GContext *ctx, GPoint at, uint8_t battery_pct);
