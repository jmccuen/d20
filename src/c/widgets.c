/*
 * widgets.c — ribbon (heart + date + familiar on the banner), the
 * familiar and heart on their own (round layout), and the cloud.
 *
 * Every number is written inside its object: the BPM in the heart, the
 * temperature on the cloud.
 *
 * Bitmap ownership lives here: widgets_init loads the banner, heart and
 * sky sheet; widgets_apply_theme loads the chosen familiar and
 * recolours the palettised bitmaps; widgets_deinit releases everything.
 *
 * Recolouring: the banner and familiar are palettised bitmaps, so a
 * theme change rewrites palette entries in place instead of shipping a
 * copy of the art per theme. The banner's original palette is kept so a
 * theme that leaves the banner "as drawn" can restore it.
 */

#include "widgets.h"
#include "settings.h"
#include "text.h"
#include "theme.h"

#define MAX_PALETTE 16

#define SKY_W      60
#define SKY_H      38

static GBitmap *s_banner;
static GBitmap *s_familiar;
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
  s_banner = load(RESOURCE_ID_IMAGE_TOP_BANNER, "banner");
  if (s_banner) {
    s_banner_n = palette_size(s_banner);
    GColor *pal = gbitmap_get_palette(s_banner);
    if (!pal) s_banner_n = 0;
    for (int i = 0; i < s_banner_n; i++) s_banner_orig[i] = pal[i];
  }
#endif
  s_heart = load(RESOURCE_ID_IMAGE_HEART, "heart");
  load_strip(RESOURCE_ID_IMAGE_SKY, &s_weather_sheet, s_weather,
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

/* The fullest date that fits: "Wed 27 May · Day 147", then without
 * "Day", then the weekday and date alone. */
static void fit_date(char *buf, size_t n, const char *wday, const char *date,
                     int16_t doy, int16_t avail) {
  snprintf(buf, n, "%s %s \xC2\xB7 Day %d", wday, date, doy);
  if (text_width(buf, TEXT_18) <= avail) return;
  snprintf(buf, n, "%s %s \xC2\xB7 %d", wday, date, doy);
  if (text_width(buf, TEXT_18) <= avail) return;
  snprintf(buf, n, "%s %s", wday, date);
}

void widgets_draw_ribbon(GContext *ctx, GRect b, int16_t doy, const char *wday,
                         const char *date, bool bt, const char *bpm) {
  char buf[32];
#if defined(PBL_ROUND)
  /* No banner art on round: a pill that fits the top of the circle. The
   * heart and familiar sit beside the dice instead. */
  (void)bt; (void)bpm;
  fit_date(buf, sizeof(buf), wday, date, doy, b.size.w - 14);
  graphics_context_set_fill_color(ctx, theme_color(THEME_BG_PANEL));
  graphics_fill_rect(ctx, b, b.size.h / 2, GCornersAll);
  text_draw(ctx, buf, TEXT_18, grect_center_point(&b), TEXT_CENTRE,
            theme_color(THEME_INK));
#else
  /* Heart on the left end of the banner, familiar on the right, the date
   * centred between them. */
  if (s_banner) draw_bitmap_at(ctx, s_banner, b.origin);
  int16_t left = b.origin.x + 34, right = b.origin.x + b.size.w - 33;
  widgets_draw_heart(ctx, GPoint(b.origin.x + 21, b.origin.y + 14), bpm);
  widgets_draw_familiar(ctx, GPoint(b.origin.x + b.size.w - 23, b.origin.y + 15), bt, false);
  fit_date(buf, sizeof(buf), wday, date, doy, right - left);
  text_draw(ctx, buf, TEXT_18, GPoint((left + right) / 2, b.origin.y + b.size.h / 2),
            TEXT_CENTRE, theme_color(THEME_BANNER_INK));
#endif
}

/* --- Scene objects ---------------------------------------------------- */

static void draw_centred(GContext *ctx, GBitmap *bmp, GPoint c) {
  GSize sz = bitmap_size(bmp);
  draw_bitmap_at(ctx, bmp, GPoint(c.x - sz.w / 2, c.y - sz.h / 2));
}

void widgets_draw_heart(GContext *ctx, GPoint c, const char *bpm) {
  draw_centred(ctx, s_heart, c);
  /* Written in the upper body of the heart, where it is widest. Fixed
   * white on the fixed red art. */
  text_draw(ctx, bpm, strlen(bpm) > 2 ? TEXT_14 : TEXT_18,
            GPoint(c.x, c.y - 2), TEXT_CENTRE, GColorWhite);
}

void widgets_draw_weather(GContext *ctx, GPoint c, uint8_t icon, const char *temp) {
  if (icon >= WEATHER_COUNT) icon = WEATHER_CLOUDY;
  draw_centred(ctx, s_weather[icon], c);
  /* Centred on the whole cloud as the eye reads it, puffs included
   * (rows ~1..29 of the frame, so row 17), not on the flat lower body:
   * measured on a watch, body-centred digits look low and touch the
   * shadow line. The clear sky's wisp sits 4 px lower and 7 px right.
   * Fixed black on the fixed white / grey cloud art. */
  GPoint t = GPoint(c.x, c.y - SKY_H / 2 + 17);
  if (icon == WEATHER_CLEAR) t = GPoint(c.x + 7, c.y - SKY_H / 2 + 21);
  text_draw(ctx, temp, TEXT_24, t, TEXT_CENTRE, GColorBlack);
}
