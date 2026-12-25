/*
 * widgets.c — ribbon (quill + date + familiar on the banner), the
 * familiar on its own (round layout), the heart and the cloud.
 *
 * Every number is written inside its object: the BPM in the heart, the
 * temperature on the cloud.
 *
 * Bitmap ownership lives here: widgets_init loads the banner, quill,
 * heart and sky sheet; widgets_apply_theme loads the chosen familiar and
 * recolours the palettised bitmaps; widgets_deinit releases everything.
 *
 * Recolouring: the banner and familiar are palettised bitmaps, so a
 * theme change rewrites palette entries in place instead of shipping a
 * copy of the art per theme. The banner's original palette is kept so a
 * theme that leaves the banner "as drawn" can restore it.
 */

#include "widgets.h"
#include "paint.h"
#include "platform.h"
#include "settings.h"
#include "text.h"
#include "theme.h"

#define MAX_PALETTE 16

/* Sprite sizes from tools/gen_icons.py, and where the temperature is
 * written on the cloud: centred on the whole cloud as the eye reads it,
 * puffs included, not on the flat lower body (measured on a watch,
 * body-centred digits look low and touch the shadow line). The clear
 * sky's wisp sits lower and to the right. */
#if SMALL_SCREEN
#define SKY_W      35
#define SKY_H      23
#define SKY_TEXT_Y 10
#define SKY_CLEAR  GPoint(5, 12)
#define SKY_SIZE   TEXT_14
#define RES_SKY    RESOURCE_ID_IMAGE_SKY_SM
#else
#define SKY_W      47
#define SKY_H      30
#define SKY_TEXT_Y 13
#define SKY_CLEAR  GPoint(6, 16)
#define SKY_SIZE   TEXT_18
#define RES_SKY    RESOURCE_ID_IMAGE_SKY
#endif
#define HEART_W    34
#define HEART_H    30
#define FAMILIAR_W 14
#define FAMILIAR_H 12

static GBitmap *s_banner;
static GBitmap *s_familiar;
static GBitmap *s_feather;
static GBitmap *s_heart;
static GBitmap *s_weather_sheet;
static GBitmap *s_weather[WEATHER_COUNT];

static GColor   s_banner_orig[MAX_PALETTE];
static int      s_banner_n;

static const uint32_t s_familiar_res[FAMILIAR_COUNT] = {
  [FAMILIAR_RAVEN] = RESOURCE_ID_IMAGE_FAMILIAR_RAVEN,
  [FAMILIAR_OWL]   = RESOURCE_ID_IMAGE_FAMILIAR_OWL,
  [FAMILIAR_CAT]   = RESOURCE_ID_IMAGE_FAMILIAR_CAT,
  [FAMILIAR_BAT]   = RESOURCE_ID_IMAGE_FAMILIAR_BAT,
  [FAMILIAR_FOX]   = RESOURCE_ID_IMAGE_FAMILIAR_FOX,
  [FAMILIAR_FROG]  = RESOURCE_ID_IMAGE_FAMILIAR_FROG,
};

/* --- Palette helpers ---------------------------------------------------- */

static int palette_size(GBitmap *bmp) {
  switch (gbitmap_get_format(bmp)) {
    case GBitmapFormat1BitPalette: return 2;
    case GBitmapFormat2BitPalette: return 4;
    case GBitmapFormat4BitPalette: return 16;
    default:                       return 0;
  }
}

/* Every opaque palette entry becomes `color` (for 2-colour sprites). */
static void tint(GBitmap *bmp, GColor color) {
  if (!bmp) return;
  GColor *pal = gbitmap_get_palette(bmp);
  int n = palette_size(bmp);
  if (!pal) return;
  for (int i = 0; i < n; i++) {
    if (pal[i].a != 0) pal[i] = color;
  }
}

/* The banner art is one body colour and a few darker reds. Map them by
 * brightness onto the theme's banner roles. */
static void recolor_banner(void) {
  if (!s_banner || s_banner_n == 0) return;
  GColor *pal = gbitmap_get_palette(s_banner);
  GColor body = theme_color(THEME_BANNER_BODY);
  for (int i = 0; i < s_banner_n; i++) {
    GColor o = s_banner_orig[i];
    if (gcolor_equal(body, GColorClear) || o.a == 0) {
      pal[i] = o;
    } else if (o.r == 0 && o.g == 0 && o.b == 0) {
      pal[i] = theme_color(THEME_BANNER_LINE);
    } else if (o.r >= 2) {
      pal[i] = body;
    } else {
      pal[i] = theme_color(THEME_BANNER_SHADE);
    }
  }
}

static GBitmap *load(uint32_t id, const char *what) {
  GBitmap *b = gbitmap_create_with_resource(id);
  if (!b) APP_LOG(APP_LOG_LEVEL_WARNING, "widgets: %s failed to load", what);
  return b;
}

static void load_strip(uint32_t id, GBitmap **sheet, GBitmap **frames,
                       int n, int w, int h) {
  *sheet = load(id, "icon sheet");
  for (int i = 0; i < n; i++) {
    frames[i] = *sheet ? gbitmap_create_as_sub_bitmap(*sheet, GRect(i * w, 0, w, h))
                       : NULL;
  }
}

static void free_strip(GBitmap **sheet, GBitmap **frames, int n) {
  /* Sub-bitmaps share data with their parent — destroy them first. */
  for (int i = 0; i < n; i++) {
    if (frames[i]) { gbitmap_destroy(frames[i]); frames[i] = NULL; }
  }
  if (*sheet) { gbitmap_destroy(*sheet); *sheet = NULL; }
}

/* --- Lifecycle ---------------------------------------------------------- */

void widgets_init(void) {
#if !defined(PBL_ROUND)
#if SMALL_SCREEN
  /* The same banner with its middle cut out, and no room on it for the
   * quill. */
  s_banner = load(RESOURCE_ID_IMAGE_TOP_BANNER_SM, "banner");
#else
  s_banner = load(RESOURCE_ID_IMAGE_TOP_BANNER, "banner");
  s_feather = load(RESOURCE_ID_IMAGE_FEATHER, "feather");
#endif
  if (s_banner) {
    s_banner_n = palette_size(s_banner);
    GColor *pal = gbitmap_get_palette(s_banner);
    if (!pal) s_banner_n = 0;
    for (int i = 0; i < s_banner_n; i++) s_banner_orig[i] = pal[i];
  }
#endif
#if HAS_HEART
  s_heart = load(RESOURCE_ID_IMAGE_HEART_LG, "heart");
#endif
  load_strip(RES_SKY, &s_weather_sheet, s_weather,
             WEATHER_COUNT, SKY_W, SKY_H);
}

void widgets_apply_theme(uint8_t familiar) {
  if (s_familiar) {
    gbitmap_destroy(s_familiar);
    s_familiar = NULL;
  }
  if (familiar >= FAMILIAR_COUNT) familiar = FAMILIAR_RAVEN;
  s_familiar = load(s_familiar_res[familiar], "familiar");
  recolor_banner();
}

void widgets_deinit(void) {
  free_strip(&s_weather_sheet, s_weather, WEATHER_COUNT);
  if (s_heart)    { gbitmap_destroy(s_heart);    s_heart    = NULL; }
  if (s_feather)  { gbitmap_destroy(s_feather);  s_feather  = NULL; }
  if (s_familiar) { gbitmap_destroy(s_familiar); s_familiar = NULL; }
  if (s_banner)   { gbitmap_destroy(s_banner);   s_banner   = NULL; }
}

/* --- Drawing helpers ---------------------------------------------------- */

static void draw_bitmap_at(GContext *ctx, GBitmap *bmp, GPoint top_left) {
  if (!bmp) return;
  GSize sz = gbitmap_get_bounds(bmp).size;
  graphics_context_set_compositing_mode(ctx, GCompOpSet);
  graphics_draw_bitmap_in_rect(ctx, bmp,
    GRect(top_left.x, top_left.y, sz.w, sz.h));
}

static GSize bitmap_size(GBitmap *bmp) {
  return bmp ? gbitmap_get_bounds(bmp).size : GSize(0, 0);
}

/* --- Ribbon ------------------------------------------------------------- */

void widgets_draw_familiar(GContext *ctx, GPoint c, bool bt, bool on_page) {
  if (!s_familiar) return;
  /* Solid while the phone is connected, a faint ghost when it is not. */
  tint(s_familiar, !bt     ? theme_color(THEME_INK_FAINT)
                 : on_page  ? theme_color(THEME_PAGE_INK)
                            : theme_color(THEME_BANNER_INK));
  GSize sz = bitmap_size(s_familiar);
  draw_bitmap_at(ctx, s_familiar, GPoint(c.x - sz.w / 2, c.y - sz.h / 2));
}

void widgets_draw_ribbon(GContext *ctx, GRect b, int16_t doy, const char *wday,
                         const char *date, const char *lead, bool bt) {
  char buf[32];
  int day_len = snprintf(buf, sizeof(buf), "Day %d \xC2\xB7 ", doy);
  snprintf(buf + day_len, sizeof(buf) - day_len, "%s %s", wday, date);
#if defined(PBL_ROUND)
  /* No banner art on round: a pill that fits the top of the circle. The
   * familiar sits beside the dice instead. */
  (void)bt;
  int16_t avail = b.size.w - 12;
  GPoint mid = grect_center_point(&b);
  GColor ink = theme_color(THEME_INK);
  graphics_context_set_fill_color(ctx, theme_color(THEME_BG_PANEL));
  graphics_fill_rect(ctx, b, b.size.h / 2, GCornersAll);
#else
  /* Quill on the left end of the banner, familiar on the right, the date
   * centred between them. */
  if (s_banner) draw_bitmap_at(ctx, s_banner, b.origin);
#if SMALL_SCREEN
  widgets_draw_familiar(ctx, GPoint(b.origin.x + b.size.w - 19, b.origin.y + 12), bt, false);
  int16_t left = b.origin.x + 11, right = b.origin.x + b.size.w - 28;
  GPoint mid = GPoint((left + right) / 2, b.origin.y + 11);
#else
  if (s_feather) draw_bitmap_at(ctx, s_feather, GPoint(b.origin.x + 12, b.origin.y + 6));
  widgets_draw_familiar(ctx, GPoint(b.origin.x + b.size.w - 22, b.origin.y + 15), bt, false);
  int16_t left = b.origin.x + 33, right = b.origin.x + b.size.w - 31;
  GPoint mid = GPoint((left + right) / 2, b.origin.y + b.size.h / 2);
#endif
  int16_t avail = right - left;
  GColor ink = theme_color(THEME_BANNER_INK);
#endif
  /* "Day 147 · Wed 27 May", a size down if the big one does not fit. A
   * small screen has "Wed 27 May": the whole of it would fit there on
   * some days and not on others. */
  const char *text = SMALL_SCREEN ? buf + day_len : buf;
  TextSize size = text_width(text, TEXT_18) <= avail ? TEXT_18 : TEXT_14;

  /* A complication leads in place of the day count: "84% · Wed 27 May",
   * then "84% · 27 May" if that is too long; if that is too, the banner
   * stays as it was. A small screen keeps it a size down, so the date
   * does not change size with the reading. text_draw's box is 120 wide. */
  char led[48];
  if (lead && lead[0]) {
    int16_t room = avail < 118 ? avail : 118;
    snprintf(led, sizeof(led), "%s \xC2\xB7 %s %s", lead, wday, date);
    if (!SMALL_SCREEN && text_width(led, TEXT_18) <= room) {
      text = led;  size = TEXT_18;
    } else if (text_width(led, TEXT_14) <= room) {
      text = led;  size = TEXT_14;
    } else {
      snprintf(led, sizeof(led), "%s \xC2\xB7 %s", lead, date);
      if (text_width(led, TEXT_14) <= room) {
        text = led;  size = TEXT_14;
      }
    }
  }
  text_draw(ctx, text, size, mid, TEXT_CENTRE, ink);
}

/* --- Scene objects ---------------------------------------------------- */

static void draw_centred(GContext *ctx, GBitmap *bmp, GPoint c) {
  GSize sz = bitmap_size(bmp);
  draw_bitmap_at(ctx, bmp, GPoint(c.x - sz.w / 2, c.y - sz.h / 2));
}

#if HAS_HEART
void widgets_draw_heart(GContext *ctx, GPoint c, const char *bpm) {
  draw_centred(ctx, s_heart, c);
  /* Written in the upper body of the heart, where it is widest. Fixed
   * white on the fixed red art. */
  text_draw(ctx, bpm, strlen(bpm) > 2 ? TEXT_14 : TEXT_18,
            GPoint(c.x, c.y - 3), TEXT_CENTRE, GColorWhite);
}
#endif

static GRect centred_rect(GPoint c, int16_t w, int16_t h, int16_t margin) {
  return rect_grow(GRect(c.x - w / 2, c.y - h / 2, w, h), margin);
}

GRect widgets_familiar_bounds(GPoint c) {
  return centred_rect(c, FAMILIAR_W, FAMILIAR_H, 1);
}

GRect widgets_heart_bounds(GPoint c) {
  return centred_rect(c, HEART_W, HEART_H, 2);
}

/* The clear sky's temperature is written right of centre, nearly to the
 * edge of the frame: hence the wider margin. */
GRect widgets_weather_bounds(GPoint c) {
  return centred_rect(c, SKY_W, SKY_H, 4);
}

void widgets_draw_weather(GContext *ctx, GPoint c, uint8_t icon, const char *temp) {
  if (icon >= WEATHER_COUNT) icon = WEATHER_CLOUDY;
  draw_centred(ctx, s_weather[icon], c);
  /* Fixed black on the fixed white / grey cloud art. */
  GPoint t = GPoint(c.x, c.y - SKY_H / 2 + SKY_TEXT_Y);
  if (icon == WEATHER_CLEAR) {
    GPoint at = SKY_CLEAR;
    t = GPoint(c.x + at.x, c.y - SKY_H / 2 + at.y);
  }
  text_draw(ctx, temp, SKY_SIZE, t, TEXT_CENTRE, GColorBlack);
}
