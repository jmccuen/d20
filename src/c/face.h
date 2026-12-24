/*
 * face.h — watchface composition and event entry points.
 *
 * Owned by face.c. main.c calls face_init() / face_deinit() during window
 * load/unload and forwards every service callback to one of the face_on_*
 * functions below. face.c keeps the canonical FaceState and marks only what
 * changed on screen for repainting in response.
 */

#pragma once

#include <pebble.h>

void face_init(Window *window);
void face_deinit(void);

void face_on_tick(struct tm *tick_time, TimeUnits units_changed);
void face_on_battery(BatteryChargeState charge);

/* Health data is read on the minute tick. Events only need forwarding
 * while Settings.heart_rate is HEART_RATE_LIVE. */
#if defined(PBL_HEALTH)
void face_on_health(HealthEventType event);
#endif

void face_on_tap(AccelAxisType axis, int32_t direction);
void face_on_bluetooth(bool connected);

/* Weather pushed from PebbleKit JS: temperature in degrees Celsius
 * (converted to the user's unit at draw time) and a WeatherIcon, or -1
 * to keep the current icon. Persisted for the next launch. */
/* `ttl_min`: how long the report is good for, minutes; 0 if the phone
 * did not say. */
void face_on_weather(int16_t temp_c, int16_t icon, int32_t ttl_min);

/* An AppMessage that may carry settings from the config page. */
void face_on_settings(DictionaryIterator *iter);

/* The face is back in front after a notification or a menu. */
void face_on_focus(bool in_focus);

/* The timeline quick view has come or gone: `visible_h` rows of the
 * screen show, from the top. The whole height when nothing is in the
 * way. */
void face_on_unobstructed(int16_t visible_h);
