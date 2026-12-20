/*
 * widgets.c — ribbon (banner + familiar + feather + date), the familiar
 * on its own (round layout), and the stat chips.
 *
 * A chip is an icon plus a big number, laid out either side by side
 * (rectangular layout) or stacked (round layout's side columns). Chips
 * keep every number in a fixed place at one size, which is most of what
 * makes a face readable at a glance.
 *
 * Bitmap ownership lives here: widgets_init loads the banner, feather
 * and icon sheets; widgets_apply_theme loads the chosen familiar and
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
#define TORCH_W    32
#define TORCH_H    58
#define TORCH_CORE_Y 22   /* centre of the flame's bright core, from the top */

static GBitmap *s_banner;
static GBitmap *s_feather;
static GBitmap *s_familiar;
static GBitmap *s_heart;
static GBitmap *s_weather_sheet;
static GBitmap *s_weather[WEATHER_COUNT];
static GBitmap *s_torch_sheet;
static GBitmap *s_torch[4];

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
  s_feather = load(RESOURCE_ID_IMAGE_FEATHER, "feather");
#endif
  s_heart = load(RESOURCE_ID_IMAGE_HEART_LG, "heart");
  load_strip(RESOURCE_ID_IMAGE_SKY, &s_weather_sheet, s_weather,
             WEATHER_COUNT, SKY_W, SKY_H);
  load_strip(RESOURCE_ID_IMAGE_TORCH_LG, &s_torch_sheet, s_torch,
             4, TORCH_W, TORCH_H);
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
  free_strip(&s_torch_sheet, s_torch, 4);
  free_strip(&s_weather_sheet, s_weather, WEATHER_COUNT);
  if (s_heart)    { gbitmap_destroy(s_heart);    s_heart    = NULL; }
  if (s_familiar) { gbitmap_destroy(s_familiar); s_familiar = NULL; }
  if (s_feather)  { gbitmap_destroy(s_feather);  s_feather  = NULL; }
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

void widgets_draw_ribbon(GContext *ctx, GRect b, int16_t doy,
                         const char *date, bool bt) {
  char buf[28];
  snprintf(buf, sizeof(buf), "Day %d \xC2\xB7 %s", doy, date);
#if defined(PBL_ROUND)
  /* No banner art on round: a pill that fits the top of the circle. */
  (void)bt;
  graphics_context_set_fill_color(ctx, theme_color(THEME_BG_PANEL));
  graphics_fill_rect(ctx, b, b.size.h / 2, GCornersAll);
  text_draw(ctx, buf, TEXT_18, grect_center_point(&b), TEXT_CENTRE,
            theme_color(THEME_INK));
#else
  if (s_banner) draw_bitmap_at(ctx, s_banner, b.origin);
  widgets_draw_familiar(ctx, GPoint(b.origin.x + 27, b.origin.y + 15), bt, false);
  if (s_feather) {
    draw_bitmap_at(ctx, s_feather, GPoint(b.origin.x + b.size.w - 40, b.origin.y + 8));
  }
  text_draw(ctx, buf, TEXT_18,
            GPoint(b.origin.x + b.size.w / 2, b.origin.y + b.size.h / 2),
            TEXT_CENTRE, theme_color(THEME_BANNER_INK));
#endif
}

/* --- Scene objects ---------------------------------------------------- */

static void draw_centred(GContext *ctx, GBitmap *bmp, GPoint c) {
  GSize sz = bitmap_size(bmp);
  draw_bitmap_at(ctx, bmp, GPoint(c.x - sz.w / 2, c.y - sz.h / 2));
}

uint8_t widgets_torch_state(uint8_t pct) {
  if (pct >= 40) return 0;
  if (pct >= 20) return 1;
  if (pct >=  5) return 2;
  return 3;
}

void widgets_draw_heart(GContext *ctx, GPoint c, const char *bpm) {
  draw_centred(ctx, s_heart, c);
  /* Written in the upper body of the heart, where it is widest. Fixed
   * white on the fixed red art. */
  text_draw(ctx, bpm, strlen(bpm) > 2 ? TEXT_14 : TEXT_18,
            GPoint(c.x, c.y - 3), TEXT_CENTRE, GColorWhite);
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

void widgets_draw_torch(GContext *ctx, GPoint top, uint8_t pct,
                        const char *pct_text, GColor ink) {
  uint8_t state = widgets_torch_state(pct);
  draw_bitmap_at(ctx, s_torch[state], GPoint(top.x - TORCH_W / 2, top.y));
  /* The number burns in the flame: black reads on orange and yellow.
   * Once the flame is down to embers there is nothing behind it, so it
   * takes the surrounding ink instead. */
  text_draw(ctx, pct_text, TEXT_18, GPoint(top.x, top.y + TORCH_CORE_Y),
            TEXT_CENTRE, state <= 1 ? GColorBlack : ink);
}
