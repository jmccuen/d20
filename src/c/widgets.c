/*
 * widgets.c — ribbon (banner + familiar + feather + date) and the heart
 * and torch widgets drawn over the info area.
 *
 * Bitmap ownership lives here: widgets_init loads the banner, feather and
 * torch atlas; widgets_apply_theme loads the chosen familiar and
 * recolours the palettised bitmaps; widgets_deinit releases everything.
 *
 * Recolouring: the banner and familiar are palettised bitmaps, so a
 * theme change rewrites palette entries in place instead of shipping a
 * copy of the art per theme. The banner's original palette is kept so a
 * theme that leaves the banner "as drawn" can restore it.
 */

#include "widgets.h"
#include "settings.h"
#include "theme.h"

/* Torch atlas is 256x64 — 4 frames of 64x64, left to right:
 * full / half / embers / dark. */
#define TORCH_FRAME_W   64
#define TORCH_FRAME_H   64
#define TORCH_N_FRAMES  4

#define MAX_PALETTE 16

static GBitmap *s_banner;
static GBitmap *s_feather;
static GBitmap *s_familiar;
static GBitmap *s_torch_sheet;
static GBitmap *s_torch_frames[TORCH_N_FRAMES];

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

/* The banner art is one body colour, a few dark reds and a black line.
 * Map them by brightness onto the theme's three banner roles. */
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

/* --- Lifecycle ---------------------------------------------------------- */

void widgets_init(void) {
  s_banner = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_TOP_BANNER);
  if (s_banner) {
    s_banner_n = palette_size(s_banner);
    GColor *pal = gbitmap_get_palette(s_banner);
    if (!pal) s_banner_n = 0;
    for (int i = 0; i < s_banner_n; i++) s_banner_orig[i] = pal[i];
  } else {
    APP_LOG(APP_LOG_LEVEL_WARNING, "widgets: banner failed to load");
  }

  s_feather = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_FEATHER);
  if (!s_feather) APP_LOG(APP_LOG_LEVEL_WARNING, "widgets: feather failed to load");

  s_torch_sheet = gbitmap_create_with_resource(RESOURCE_ID_IMAGE_TORCH_SHEET);
  if (!s_torch_sheet) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "widgets: torch sheet failed to load");
  } else {
    for (int i = 0; i < TORCH_N_FRAMES; i++) {
      s_torch_frames[i] = gbitmap_create_as_sub_bitmap(
        s_torch_sheet, GRect(i * TORCH_FRAME_W, 0, TORCH_FRAME_W, TORCH_FRAME_H));
    }
  }
}

void widgets_apply_theme(uint8_t familiar) {
  if (s_familiar) {
    gbitmap_destroy(s_familiar);
    s_familiar = NULL;
  }
  if (familiar >= FAMILIAR_COUNT) familiar = FAMILIAR_RAVEN;
  s_familiar = gbitmap_create_with_resource(s_familiar_res[familiar]);
  if (!s_familiar) APP_LOG(APP_LOG_LEVEL_WARNING, "widgets: familiar failed to load");
  recolor_banner();
}

void widgets_deinit(void) {
  /* Sub-bitmaps share data with their parent atlas — destroy them first. */
  for (int i = 0; i < TORCH_N_FRAMES; i++) {
    if (s_torch_frames[i]) {
      gbitmap_destroy(s_torch_frames[i]);
      s_torch_frames[i] = NULL;
    }
  }
  if (s_torch_sheet) { gbitmap_destroy(s_torch_sheet); s_torch_sheet = NULL; }
  if (s_familiar)    { gbitmap_destroy(s_familiar);    s_familiar    = NULL; }
  if (s_feather)     { gbitmap_destroy(s_feather);     s_feather     = NULL; }
  if (s_banner)      { gbitmap_destroy(s_banner);      s_banner      = NULL; }
}

/* --- Text helper -------------------------------------------------------- */

/* Text with a one-pixel halo, for numbers drawn over busy art. */
static void draw_text_halo(GContext *ctx, const char *txt, GFont font,
                           GRect r, GColor fg, GColor halo) {
  static const int8_t d[8][2] = {
    { -1, 0 }, { 1, 0 }, { 0, -1 }, { 0, 1 },
    { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 },
  };
  graphics_context_set_text_color(ctx, halo);
  for (int i = 0; i < 8; i++) {
    graphics_draw_text(ctx, txt, font,
      GRect(r.origin.x + d[i][0], r.origin.y + d[i][1], r.size.w, r.size.h),
      GTextOverflowModeFill, GTextAlignmentCenter, NULL);
  }
  graphics_context_set_text_color(ctx, fg);
  graphics_draw_text(ctx, txt, font, r, GTextOverflowModeFill,
                     GTextAlignmentCenter, NULL);
}

/* --- Ribbon ------------------------------------------------------------- */

void widgets_draw_ribbon(GContext *ctx, GRect b, int16_t doy,
                         const char *date, bool bt) {
  if (s_banner) {
    graphics_context_set_compositing_mode(ctx, GCompOpSet);
    graphics_draw_bitmap_in_rect(ctx, s_banner, b);
  }

  /* Familiar on the left: present in the banner ink while the phone is
   * connected, a faint ghost when it is not. */
  if (s_familiar) {
    tint(s_familiar, bt ? theme_color(THEME_BANNER_INK)
                        : theme_color(THEME_INK_FAINT));
    GSize sz = gbitmap_get_bounds(s_familiar).size;
    graphics_context_set_compositing_mode(ctx, GCompOpSet);
    graphics_draw_bitmap_in_rect(ctx, s_familiar,
      GRect(b.origin.x + 27 - sz.w / 2, b.origin.y + 15 - sz.h / 2, sz.w, sz.h));
  }

  if (s_feather) {
    graphics_context_set_compositing_mode(ctx, GCompOpSet);
    graphics_draw_bitmap_in_rect(ctx, s_feather,
      GRect(b.origin.x + b.size.w - 40, b.origin.y + 8, 20, 20));
  }

  /* "Day 147 · 27 May", centred between familiar and feather. */
  char buf[28];
  snprintf(buf, sizeof(buf), "Day %d \xC2\xB7 %s", doy, date);
  graphics_context_set_text_color(ctx, theme_color(THEME_BANNER_INK));
  graphics_draw_text(ctx, buf, fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD),
    GRect(b.origin.x + 38, b.origin.y + 3, b.size.w - 76, 22),
    GTextOverflowModeFill, GTextAlignmentCenter, NULL);
}

/* --- Heart with BPM inside ---------------------------------------------- */

void widgets_draw_heart(GContext *ctx, GPoint c, int16_t hr) {
  graphics_context_set_antialiased(ctx, true);
  graphics_context_set_fill_color(ctx, theme_color(THEME_HEART));
  graphics_fill_circle(ctx, GPoint(c.x - 7, c.y - 4), 9);
  graphics_fill_circle(ctx, GPoint(c.x + 7, c.y - 4), 9);
  GPoint tri[3] = {
    { c.x - 16, c.y - 1 },
    { c.x + 16, c.y - 1 },
    { c.x,      c.y + 16 },
  };
  GPath path = { .num_points = 3, .points = tri };
  gpath_draw_filled(ctx, &path);

  /* hr == 0 means no reading yet: show an em dash, never "0". */
  char buf[6];
  const char *txt = "\xE2\x80\x94";
  if (hr > 0) {
    snprintf(buf, sizeof(buf), "%d", hr);
    txt = buf;
  }
  GFont font = fonts_get_system_font(hr >= 100 ? FONT_KEY_GOTHIC_14_BOLD
                                               : FONT_KEY_GOTHIC_18_BOLD);
  int16_t dy = hr >= 100 ? -9 : -12;
  graphics_context_set_text_color(ctx, theme_color(THEME_HEART_INK));
  graphics_draw_text(ctx, txt, font, GRect(c.x - 16, c.y + dy, 32, 20),
                     GTextOverflowModeFill, GTextAlignmentCenter, NULL);
}

/* --- Torch -------------------------------------------------------------- */

typedef enum {
  TORCH_FULL   = 0,
  TORCH_HALF   = 1,
  TORCH_EMBERS = 2,
  TORCH_DARK   = 3,
} TorchState;

static TorchState torch_state_for(uint8_t pct) {
  if (pct >= 40) return TORCH_FULL;
  if (pct >= 20) return TORCH_HALF;
  if (pct >=  5) return TORCH_EMBERS;
  return TORCH_DARK;
}

void widgets_draw_torch(GContext *ctx, GPoint at, uint8_t pct) {
  TorchState state = torch_state_for(pct);
  if (s_torch_frames[state]) {
    graphics_context_set_compositing_mode(ctx, GCompOpSet);
    graphics_draw_bitmap_in_rect(ctx, s_torch_frames[state],
      GRect(at.x - TORCH_FRAME_W / 2, at.y - TORCH_FRAME_H / 2,
            TORCH_FRAME_W, TORCH_FRAME_H));
  }

  /* Battery number over the handle, haloed so it reads on the wood and
   * on the flame alike. */
  char buf[6];
  snprintf(buf, sizeof(buf), "%d", pct);
  draw_text_halo(ctx, buf, fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD),
                 GRect(at.x - 20, at.y - 2, 40, 22),
                 GColorWhite, GColorBlack);
}
