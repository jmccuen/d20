/*
 * main.c — app lifecycle, service subscriptions, callback shims.
 *
 * This file owns the connection between PebbleOS services and the watchface
 * state in face.c. It should stay thin: subscribe, forward, unsubscribe.
 *
 * Two subscriptions follow the settings (prv_sync_services), because a
 * subscription is a reason for the system to wake the app: wrist flicks
 * only while they roll the dice, and health events only while the heart
 * follows each reading. Everything else health-related is read by face.c
 * on the minute tick.
 */

#include <pebble.h>
#include "face.h"
#include "settings.h"

static Window *s_window;

/* --- Service callbacks (thin shims) ------------------------------------- */

static void tick_handler(struct tm *tick_time, TimeUnits units_changed) {
  face_on_tick(tick_time, units_changed);
}

static void battery_handler(BatteryChargeState charge) {
  face_on_battery(charge);
}

#if defined(PBL_HEALTH)
static void health_handler(HealthEventType event, void *context) {
  face_on_health(event);
}
#endif

/* A wrist flick or a tap on the watch. Subscribed only while flicks roll
 * the dice (prv_sync_services). */
static void tap_handler(AccelAxisType axis, int32_t direction) {
  face_on_tap(axis, direction);
}

static void connection_handler(bool connected) {
  face_on_bluetooth(connected);
}

static void focus_handler(bool in_focus) {
  face_on_focus(in_focus);
}

/* The timeline quick view sliding over the bottom of the screen. The
 * face lays itself out for where it will end up, before it moves.
 * Subscribing is also what tells the system the face handles the quick
 * view: without it the system squashes or shifts the face itself. */
static void unobstructed_will_change(GRect final_area, void *context) {
  face_on_unobstructed(final_area.size.h);
}

static void unobstructed_did_change(void *context) {
  GRect area = layer_get_unobstructed_bounds(window_get_root_layer(s_window));
  face_on_unobstructed(area.size.h);
}

/* --- Subscriptions that follow the settings ----------------------------- */

static bool s_tap_subscribed;
#if defined(PBL_HEALTH)
static bool s_health_subscribed;
#endif

static void prv_sync_services(void) {
  const Settings *s = settings_get();

  if (s->roll_on_shake != s_tap_subscribed) {
    if (s->roll_on_shake) accel_tap_service_subscribe(tap_handler);
    else accel_tap_service_unsubscribe();
    s_tap_subscribed = s->roll_on_shake;
  }

#if defined(PBL_HEALTH)
  bool live = s->heart_rate == HEART_RATE_LIVE;
  if (live && !s_health_subscribed) {
    if (health_service_events_subscribe(health_handler, NULL)) {
      s_health_subscribed = true;
    } else {
      APP_LOG(APP_LOG_LEVEL_WARNING, "HealthService subscription failed");
    }
  } else if (!live && s_health_subscribed) {
    health_service_events_unsubscribe();
    s_health_subscribed = false;
  }
#endif
}

/* AppMessage inbox — pkjs pushes weather via WEATHER_TEMP, a plugin's
 * reading via COMPLICATION and a roll from the face's own plugin via
 * ROLL_D20; the config page pushes settings under their own keys. */
static void inbox_received(DictionaryIterator *iter, void *context) {
  Tuple *temp_t = dict_find(iter, MESSAGE_KEY_WEATHER_TEMP);
  if (temp_t) {
    Tuple *temp_f_t = dict_find(iter, MESSAGE_KEY_WEATHER_TEMP_F);
    Tuple *code_t = dict_find(iter, MESSAGE_KEY_WEATHER_CODE);
    Tuple *ttl_t = dict_find(iter, MESSAGE_KEY_WEATHER_TTL);
    face_on_weather((int16_t)temp_t->value->int32,
                    temp_f_t ? (int16_t)temp_f_t->value->int32 : WEATHER_TEMP_UNKNOWN,
                    code_t ? (int16_t)code_t->value->int32 : -1,
                    ttl_t ? ttl_t->value->int32 : 0);
  }
  Tuple *comp_t = dict_find(iter, MESSAGE_KEY_COMPLICATION);
  if (comp_t && comp_t->type == TUPLE_CSTRING) {
    Tuple *ttl_t = dict_find(iter, MESSAGE_KEY_COMPLICATION_TTL);
    face_on_complication(comp_t->value->cstring, ttl_t ? ttl_t->value->int32 : 0);
  }
  Tuple *roll_t = dict_find(iter, MESSAGE_KEY_ROLL_D20);
  if (roll_t) face_on_roll((int16_t)roll_t->value->int32);
  face_on_settings(iter);
  prv_sync_services();
}

static void inbox_dropped(AppMessageResult reason, void *context) {
  APP_LOG(APP_LOG_LEVEL_WARNING, "AppMessage dropped: %d", reason);
}

/* --- Window lifecycle --------------------------------------------------- */

static void prv_window_load(Window *window) {
  face_init(window);
}

static void prv_window_unload(Window *window) {
  face_deinit();
}

/* --- App init / deinit -------------------------------------------------- */

static void prv_init(void) {
  APP_LOG(APP_LOG_LEVEL_INFO, "boot: heap %u free",
          (unsigned)heap_bytes_free());
  s_window = window_create();
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load   = prv_window_load,
    .unload = prv_window_unload,
  });
  window_stack_push(s_window, true);

  tick_timer_service_subscribe(MINUTE_UNIT, tick_handler);
  battery_state_service_subscribe(battery_handler);
  connection_service_subscribe((ConnectionHandlers) {
    .pebble_app_connection_handler = connection_handler,
  });
  app_focus_service_subscribe_handlers((AppFocusHandlers) {
    .did_focus = focus_handler,
  });
  unobstructed_area_service_subscribe((UnobstructedAreaHandlers) {
    .will_change = unobstructed_will_change,
    .did_change  = unobstructed_did_change,
  }, NULL);
  /* face_init has loaded the settings by now. */
  prv_sync_services();

  /* AppMessage: weather, the complication and rolls from pkjs, and
   * settings from the config page.
   * The config page sends every setting in one message, about 180 bytes
   * for the seventeen there are now; a message that does not fit is
   * dropped whole and the settings silently do not change, so the inbox
   * has room for a good many more. */
  app_message_register_inbox_received(inbox_received);
  app_message_register_inbox_dropped(inbox_dropped);
  app_message_open(512, 64);

  /* Push current state so the first paint has real data. */
  face_on_battery(battery_state_service_peek());
  face_on_bluetooth(connection_service_peek_pebble_app_connection());

  unobstructed_did_change(NULL);   /* the quick view may be up already */

  time_t now = time(NULL);
  struct tm *tm_now = localtime(&now);
  face_on_tick(tm_now, MINUTE_UNIT | HOUR_UNIT | DAY_UNIT);
}

static void prv_deinit(void) {
#if defined(PBL_HEALTH)
  if (s_health_subscribed) health_service_events_unsubscribe();
#endif
  unobstructed_area_service_unsubscribe();
  app_focus_service_unsubscribe();
  connection_service_unsubscribe();
  if (s_tap_subscribed) accel_tap_service_unsubscribe();
  battery_state_service_unsubscribe();
  tick_timer_service_unsubscribe();
  window_destroy(s_window);
}

int main(void) {
  prv_init();
  app_event_loop();
  prv_deinit();
}
