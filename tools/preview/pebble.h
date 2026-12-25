/* Minimal mock of the Pebble SDK for host-side previews. Drawing calls
 * are logged to a text stream that render.py turns into images. */
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define PBL_COLOR 1
#define PBL_HEALTH 1
#ifndef PBL_DISPLAY_WIDTH
#define PBL_DISPLAY_WIDTH 200
#define PBL_DISPLAY_HEIGHT 228
#endif
#define PBL_IF_COLOR_ELSE(a, b) (a)

typedef struct { int16_t x, y; } GPoint;
typedef struct { int16_t w, h; } GSize;
typedef struct { GPoint origin; GSize size; } GRect;
GPoint grect_center_point(const GRect *r);
#define GPoint(x, y) ((GPoint){ (x), (y) })
#define GSize(w, h) ((GSize){ (w), (h) })
#define GRect(x, y, w, h) ((GRect){ { (x), (y) }, { (w), (h) } })

typedef union { uint8_t argb; struct { uint8_t b:2, g:2, r:2, a:2; }; } GColor8;
typedef GColor8 GColor;
#define GColorClear ((GColor){ .argb = 0x00 })
#define GColorBlack ((GColor){ .argb = 0xC0 })
#define GColorWhite ((GColor){ .argb = 0xFF })
static inline bool gcolor_equal(GColor a, GColor b) { return a.argb == b.argb; }

typedef struct GContext GContext;
typedef const char *GFont;
#define FONT_KEY_GOTHIC_14_BOLD "G14B"
#define FONT_KEY_GOTHIC_18_BOLD "G18B"
#define FONT_KEY_GOTHIC_24_BOLD "G24B"
#define FONT_KEY_GOTHIC_28_BOLD "G28B"
GFont fonts_get_system_font(const char *key);

typedef enum { GCornerNone = 0, GCornersAll = 15 } GCornerMask;
typedef enum { GTextOverflowModeWordWrap, GTextOverflowModeTrailingEllipsis, GTextOverflowModeFill } GTextOverflowMode;
typedef enum { GTextAlignmentLeft, GTextAlignmentCenter, GTextAlignmentRight } GTextAlignment;
typedef enum { GCompOpAssign, GCompOpSet } GCompOp;
typedef void GTextAttributes;

typedef struct { uint32_t num_points; GPoint *points; } GPathInfo;
typedef struct GPath { uint32_t num_points; GPoint *points; int32_t rotation; GPoint offset; } GPath;
GPath *gpath_create(const GPathInfo *info);
void gpath_destroy(GPath *p);
void gpath_draw_filled(GContext *ctx, GPath *p);
void gpath_draw_outline(GContext *ctx, GPath *p);

void graphics_context_set_fill_color(GContext *ctx, GColor c);
void graphics_context_set_stroke_color(GContext *ctx, GColor c);
void graphics_context_set_text_color(GContext *ctx, GColor c);
void graphics_context_set_stroke_width(GContext *ctx, uint8_t w);
void graphics_context_set_antialiased(GContext *ctx, bool aa);
void graphics_context_set_compositing_mode(GContext *ctx, GCompOp op);
void graphics_fill_rect(GContext *ctx, GRect r, uint16_t radius, GCornerMask m);
void graphics_fill_circle(GContext *ctx, GPoint c, uint16_t r);
void graphics_draw_circle(GContext *ctx, GPoint c, uint16_t r);
void graphics_draw_line(GContext *ctx, GPoint a, GPoint b);
void graphics_draw_pixel(GContext *ctx, GPoint p);
GSize graphics_text_layout_get_content_size(const char *t, GFont f, GRect box,
                                            GTextOverflowMode m, GTextAlignment a);
void graphics_draw_text(GContext *ctx, const char *t, GFont f, GRect r,
                        GTextOverflowMode m, GTextAlignment a, GTextAttributes *attr);

typedef enum { GBitmapFormat1Bit = 0, GBitmapFormat8Bit = 1, GBitmapFormat1BitPalette = 2,
               GBitmapFormat2BitPalette = 3, GBitmapFormat4BitPalette = 4 } GBitmapFormat;
typedef struct GBitmap GBitmap;
GBitmap *gbitmap_create_with_resource(uint32_t id);
GBitmap *gbitmap_create_as_sub_bitmap(GBitmap *parent, GRect r);
void gbitmap_destroy(GBitmap *b);
GRect gbitmap_get_bounds(const GBitmap *b);
GBitmapFormat gbitmap_get_format(const GBitmap *b);
GColor *gbitmap_get_palette(const GBitmap *b);
void graphics_draw_bitmap_in_rect(GContext *ctx, const GBitmap *b, GRect r);

typedef struct Layer Layer;
typedef void (*LayerUpdateProc)(Layer *l, GContext *ctx);
Layer *layer_create(GRect frame);
void layer_destroy(Layer *l);
void layer_set_update_proc(Layer *l, LayerUpdateProc p);
void layer_add_child(Layer *parent, Layer *child);
void layer_mark_dirty(Layer *l);
GRect layer_get_bounds(const Layer *l);
GRect layer_get_frame(const Layer *l);
void layer_set_frame(Layer *l, GRect frame);
void layer_set_bounds(Layer *l, GRect bounds);
typedef struct Window Window;
Layer *window_get_root_layer(const Window *w);
void window_set_background_color(Window *w, GColor c);

#define TRIG_MAX_ANGLE 0x10000
#define TRIG_MAX_RATIO 0xffff
int32_t sin_lookup(int32_t a);
int32_t cos_lookup(int32_t a);
int32_t atan2_lookup(int16_t y, int16_t x);

typedef int32_t AnimationProgress;
#define ANIMATION_NORMALIZED_MAX 65535
typedef enum { AnimationCurveLinear, AnimationCurveEaseIn, AnimationCurveEaseOut, AnimationCurveEaseInOut } AnimationCurve;
typedef struct Animation Animation;
typedef struct {
  void (*setup)(Animation *);
  void (*update)(Animation *, AnimationProgress);
  void (*teardown)(Animation *);
} AnimationImplementation;
typedef struct { void (*started)(Animation *, void *); void (*stopped)(Animation *, bool, void *); } AnimationHandlers;
Animation *animation_create(void);
void animation_set_implementation(Animation *a, const AnimationImplementation *i);
void animation_set_handlers(Animation *a, AnimationHandlers h, void *ctx);
void *animation_get_context(Animation *a);
void animation_set_duration(Animation *a, uint32_t ms);
void animation_set_delay(Animation *a, uint32_t ms);
void animation_set_curve(Animation *a, AnimationCurve c);
bool animation_schedule(Animation *a);
bool animation_unschedule(Animation *a);

typedef struct AppTimer AppTimer;
typedef void (*AppTimerCallback)(void *);
AppTimer *app_timer_register(uint32_t ms, AppTimerCallback cb, void *data);
void app_timer_cancel(AppTimer *t);
uint16_t time_ms(time_t *t_utc, uint16_t *out_ms);

typedef enum { SECOND_UNIT = 1, MINUTE_UNIT = 2, HOUR_UNIT = 4, DAY_UNIT = 8 } TimeUnits;
typedef struct { uint8_t charge_percent; bool is_charging, is_plugged; } BatteryChargeState;
typedef enum { ACCEL_AXIS_X, ACCEL_AXIS_Y, ACCEL_AXIS_Z } AccelAxisType;

typedef int32_t HealthValue;
typedef enum { HealthMetricStepCount, HealthMetricWalkedDistanceMeters, HealthMetricSleepSeconds, HealthMetricHeartRateBPM,
               HealthMetricHeartRateRawBPM } HealthMetric;
typedef enum { HealthEventSignificantUpdate, HealthEventMovementUpdate, HealthEventSleepUpdate, HealthEventHeartRateUpdate } HealthEventType;
typedef enum { HealthActivityNone = 0, HealthActivitySleep = 1, HealthActivityRestfulSleep = 2 } HealthActivity;
typedef uint32_t HealthActivityMask;
HealthValue health_service_sum_today(HealthMetric m);
HealthValue health_service_peek_current_value(HealthMetric m);
HealthActivityMask health_service_peek_current_activities(void);

typedef enum { TUPLE_BYTE_ARRAY, TUPLE_CSTRING, TUPLE_UINT, TUPLE_INT } TupleType;
typedef struct { uint32_t key; TupleType type; uint16_t length;
  union { char cstring[1]; uint8_t uint8; uint16_t uint16; uint32_t uint32; int8_t int8; int16_t int16; int32_t int32; } value[]; } Tuple;
typedef struct DictionaryIterator DictionaryIterator;
Tuple *dict_find(const DictionaryIterator *it, uint32_t key);
enum { MESSAGE_KEY_THEME = 1, MESSAGE_KEY_DICE_STYLE, MESSAGE_KEY_TEMP_UNIT, MESSAGE_KEY_DISTANCE_UNIT,
       MESSAGE_KEY_FAMILIAR, MESSAGE_KEY_STEP_GOAL, MESSAGE_KEY_HOUR_MODE, MESSAGE_KEY_WEATHER_TEMP,
       MESSAGE_KEY_WEATHER_CODE, MESSAGE_KEY_AUTO_ROLL, MESSAGE_KEY_ROLL_ON_SHAKE, MESSAGE_KEY_ALWAYS_D20, MESSAGE_KEY_FLICK_D20, MESSAGE_KEY_ADVENTURER,
       MESSAGE_KEY_LOW_POWER, MESSAGE_KEY_HEART_RATE, MESSAGE_KEY_WEATHER_INTERVAL, MESSAGE_KEY_SHOW_SLEEP,
       MESSAGE_KEY_WEATHER_TTL, MESSAGE_KEY_WEATHER_TEMP_F, MESSAGE_KEY_COMPLICATION_INTERVAL,
       MESSAGE_KEY_COMPLICATION, MESSAGE_KEY_COMPLICATION_TTL, MESSAGE_KEY_ROLL_D20 };
bool clock_is_24h_style(void);

bool persist_exists(uint32_t key);
int persist_read_data(uint32_t key, void *buf, size_t n);
int persist_write_data(uint32_t key, const void *buf, size_t n);

size_t heap_bytes_free(void);
#define APP_LOG_LEVEL_ERROR 1
#define APP_LOG_LEVEL_WARNING 2
#define APP_LOG_LEVEL_INFO 3
#define APP_LOG(level, ...) do { fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } while (0)

time_t mock_time(time_t *t);
struct tm *mock_localtime(const time_t *t);
#define time mock_time
#define localtime mock_localtime

#include "res_ids.h"
