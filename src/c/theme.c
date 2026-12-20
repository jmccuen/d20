/*
 * theme.c — palette tables.
 *
 * Colours are stored as raw ARGB8 bytes so the tables can be static
 * const (the GColor* macros are compound literals, which are not
 * constant expressions). RGB() takes a normal 24-bit hex colour and
 * keeps the top two bits of each channel, which is exactly Pebble's
 * 64-colour space — so only use channel values 00 / 55 / AA / FF.
 */

#include "theme.h"

#define RGB(hex) ((uint8_t)(0xC0 | ((((hex) >> 22) & 3) << 4) \
                                 | ((((hex) >> 14) & 3) << 2) \
                                 |  (((hex) >>  6) & 3)))
#define CLEAR 0x00

#define N_PAGE_ROLES THEME_DIE_FACE_0
#define N_DICE_ROLES (THEME_ROLE_COUNT - THEME_DIE_FACE_0)

typedef struct {
  uint8_t page[N_PAGE_ROLES];
  uint8_t dice;                 /* default DiceStyle */
} ThemeDef;

static const ThemeDef s_themes[THEME_COUNT] = {
  [THEME_PARCHMENT] = {
    .page = {
      [THEME_BG_EDGE]      = RGB(0xAA5500),
      [THEME_BG_BODY]      = RGB(0xFFAA55),
      [THEME_BG_PANEL]     = RGB(0xFFFFAA),
      [THEME_INK]          = RGB(0x000000),
      [THEME_INK_FAINT]    = RGB(0xAA5500),
      [THEME_TRAY_FRAME]   = RGB(0xAA5500),
      [THEME_TRAY_FELT]    = RGB(0x005555),
      [THEME_TRAY_SHADOW]  = RGB(0x000000),
      [THEME_TRAIL]        = RGB(0xAA5500),
      [THEME_HEART]        = RGB(0xAA0000),
      [THEME_HEART_INK]    = RGB(0xFFFFFF),
      [THEME_ACCENT]       = RGB(0xAA0000),
      [THEME_ACCENT_INK]   = RGB(0xFFFFFF),
      [THEME_GLOW]         = RGB(0xFFFF55),
      [THEME_PAGE_GLOW]    = RGB(0xFFFFAA),
      [THEME_PAGE_INK]     = RGB(0x000000),
      [THEME_PAGE_TRAIL]   = RGB(0x550000),
      [THEME_BANNER_BODY]  = CLEAR,           /* banner art as drawn */
      [THEME_BANNER_SHADE] = CLEAR,
      [THEME_BANNER_LINE]  = CLEAR,
      [THEME_BANNER_INK]   = RGB(0x000000),
    },
    .dice = DICE_STYLE_BONE,
  },
  [THEME_MIDNIGHT] = {
    .page = {
      [THEME_BG_EDGE]      = RGB(0x000000),
      [THEME_BG_BODY]      = RGB(0x000055),
      [THEME_BG_PANEL]     = RGB(0xAAAAFF),
      [THEME_INK]          = RGB(0x000055),
      [THEME_INK_FAINT]    = RGB(0x5555AA),
      [THEME_TRAY_FRAME]   = RGB(0x5555AA),
      [THEME_TRAY_FELT]    = RGB(0x000055),
      [THEME_TRAY_SHADOW]  = RGB(0x000000),
      [THEME_TRAIL]        = RGB(0x5555AA),
      [THEME_HEART]        = RGB(0xAA0000),
      [THEME_HEART_INK]    = RGB(0xFFFFFF),
      [THEME_ACCENT]       = RGB(0xFFAA00),
      [THEME_ACCENT_INK]   = RGB(0x000000),
      [THEME_GLOW]         = RGB(0xFFFFAA),
      [THEME_PAGE_GLOW]    = RGB(0xAA5500),
      [THEME_PAGE_INK]     = RGB(0xFFFFFF),
      [THEME_PAGE_TRAIL]   = RGB(0x5555FF),
      [THEME_BANNER_BODY]  = RGB(0x0055AA),
      [THEME_BANNER_SHADE] = RGB(0x000055),
      [THEME_BANNER_LINE]  = RGB(0x000000),
      [THEME_BANNER_INK]   = RGB(0xFFFFFF),
    },
    .dice = DICE_STYLE_SILVER,
  },
  [THEME_BLOOD_MOON] = {
    .page = {
      [THEME_BG_EDGE]      = RGB(0x000000),
      [THEME_BG_BODY]      = RGB(0x550000),
      [THEME_BG_PANEL]     = RGB(0xFFFFAA),
      [THEME_INK]          = RGB(0x550000),
      [THEME_INK_FAINT]    = RGB(0xAA5500),
      [THEME_TRAY_FRAME]   = RGB(0xAA0000),
      [THEME_TRAY_FELT]    = RGB(0x550000),
      [THEME_TRAY_SHADOW]  = RGB(0x000000),
      [THEME_TRAIL]        = RGB(0xAA0000),
      [THEME_HEART]        = RGB(0xAA0000),
      [THEME_HEART_INK]    = RGB(0xFFFFFF),
      [THEME_ACCENT]       = RGB(0xFFAA00),
      [THEME_ACCENT_INK]   = RGB(0x000000),
      [THEME_GLOW]         = RGB(0xFFFF55),
      [THEME_PAGE_GLOW]    = RGB(0xAA5500),
      [THEME_PAGE_INK]     = RGB(0xFFFFAA),
      [THEME_PAGE_TRAIL]   = RGB(0xFF5500),
      [THEME_BANNER_BODY]  = RGB(0xAA0000),
      [THEME_BANNER_SHADE] = RGB(0x550000),
      [THEME_BANNER_LINE]  = RGB(0x000000),
      [THEME_BANNER_INK]   = RGB(0xFFFFAA),
    },
    .dice = DICE_STYLE_BONE,
  },
  [THEME_FROSTFELL] = {
    .page = {
      [THEME_BG_EDGE]      = RGB(0x0055AA),
      [THEME_BG_BODY]      = RGB(0xAAFFFF),
      [THEME_BG_PANEL]     = RGB(0xFFFFFF),
      [THEME_INK]          = RGB(0x000055),
      [THEME_INK_FAINT]    = RGB(0x55AAAA),
      [THEME_TRAY_FRAME]   = RGB(0x55AAAA),
      [THEME_TRAY_FELT]    = RGB(0x000055),
      [THEME_TRAY_SHADOW]  = RGB(0x000000),
      [THEME_TRAIL]        = RGB(0x0055AA),
      [THEME_HEART]        = RGB(0xAA0000),
      [THEME_HEART_INK]    = RGB(0xFFFFFF),
      [THEME_ACCENT]       = RGB(0x0055FF),
      [THEME_ACCENT_INK]   = RGB(0xFFFFFF),
      [THEME_GLOW]         = RGB(0xFFFFAA),
      [THEME_PAGE_GLOW]    = RGB(0xFFFFAA),
      [THEME_PAGE_INK]     = RGB(0x000055),
      [THEME_PAGE_TRAIL]   = RGB(0x0055AA),
      [THEME_BANNER_BODY]  = RGB(0x55AAFF),
      [THEME_BANNER_SHADE] = RGB(0x0055AA),
      [THEME_BANNER_LINE]  = RGB(0x000055),
      [THEME_BANNER_INK]   = RGB(0x000055),
    },
    .dice = DICE_STYLE_ICE,
  },
};

/* Order: FACE_0..FACE_4, EDGE, OUTLINE, INK. Index 0 (THEME) is unused. */
static const uint8_t s_dice[DICE_STYLE_COUNT][N_DICE_ROLES] = {
  [DICE_STYLE_BONE] = {
    RGB(0xFFFFFF), RGB(0xFFFFAA), RGB(0xFFAA55), RGB(0xAA5500), RGB(0x550000),
    RGB(0xAA5500), RGB(0x000000), RGB(0x000000),
  },
  [DICE_STYLE_SILVER] = {
    RGB(0xFFFFFF), RGB(0xAAAAAA), RGB(0x555555), RGB(0x000055), RGB(0x000000),
    RGB(0x555555), RGB(0x000000), RGB(0x000000),
  },
  [DICE_STYLE_ICE] = {
    RGB(0xFFFFFF), RGB(0xAAFFFF), RGB(0x55AAFF), RGB(0x0055AA), RGB(0x000055),
    RGB(0x0055AA), RGB(0x000000), RGB(0x000055),
  },
  [DICE_STYLE_OBSIDIAN] = {
    RGB(0xAAAAAA), RGB(0x555555), RGB(0x000055), RGB(0x000000), RGB(0x000000),
    RGB(0x555555), RGB(0xAAAAAA), RGB(0xFFFFFF),
  },
  [DICE_STYLE_RUBY] = {
    RGB(0xFFAAAA), RGB(0xFF0000), RGB(0xAA0000), RGB(0x550000), RGB(0x000000),
    RGB(0x550000), RGB(0x000000), RGB(0xFFFFFF),
  },
  [DICE_STYLE_SAPPHIRE] = {
    RGB(0x55AAFF), RGB(0x0055FF), RGB(0x0000AA), RGB(0x000055), RGB(0x000000),
    RGB(0x000055), RGB(0x000000), RGB(0xFFFFFF),
  },
  [DICE_STYLE_EMERALD] = {
    RGB(0xAAFFAA), RGB(0x55FF55), RGB(0x00AA00), RGB(0x005500), RGB(0x000000),
    RGB(0x005500), RGB(0x000000), RGB(0x000000),
  },
};

static uint8_t s_active[THEME_ROLE_COUNT];
static bool    s_ready;

void theme_set(uint8_t theme_id, uint8_t dice_style) {
  if (theme_id >= THEME_COUNT) theme_id = THEME_PARCHMENT;
  const ThemeDef *t = &s_themes[theme_id];
  if (dice_style == DICE_STYLE_THEME || dice_style >= DICE_STYLE_COUNT) {
    dice_style = t->dice;
  }
  memcpy(s_active, t->page, N_PAGE_ROLES);
  memcpy(s_active + THEME_DIE_FACE_0, s_dice[dice_style], N_DICE_ROLES);
  s_ready = true;
}

GColor theme_color(ThemeRole role) {
  if (!s_ready) theme_set(THEME_PARCHMENT, DICE_STYLE_THEME);
  return (GColor){ .argb = s_active[role] };
}
