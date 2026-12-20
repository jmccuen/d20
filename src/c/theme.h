/*
 * theme.h — colour roles and the active palette.
 *
 * Every colour the face draws comes from theme_color(role). Two
 * independent choices feed the active palette:
 *
 *   - the theme (Parchment, Midnight, Blood Moon, Frostfell) supplies the
 *     page, tray, banner and widget colours, plus a default dice style;
 *   - the dice style supplies the die ramp, edge, outline and ink. Style
 *     DICE_STYLE_THEME means "use the theme's default".
 *
 * settings.c stores the two ids; face.c calls theme_set() with them at
 * startup and whenever the settings change.
 */

#pragma once

#include <pebble.h>

typedef enum {
  THEME_PARCHMENT,
  THEME_MIDNIGHT,
  THEME_BLOOD_MOON,
  THEME_FROSTFELL,
  THEME_COUNT,
} ThemeId;

typedef enum {
  DICE_STYLE_THEME,     /* follow the theme */
  DICE_STYLE_BONE,
  DICE_STYLE_SILVER,
  DICE_STYLE_ICE,
  DICE_STYLE_OBSIDIAN,
  DICE_STYLE_RUBY,
  DICE_STYLE_SAPPHIRE,
  DICE_STYLE_EMERALD,
  DICE_STYLE_COUNT,
} DiceStyle;

typedef enum {
  /* Page */
  THEME_BG_EDGE,        /* outermost frame */
  THEME_BG_BODY,        /* band inside the frame */
  THEME_BG_PANEL,       /* the surface the info area is drawn on */
  THEME_INK,            /* text and line work on the panel */
  THEME_INK_FAINT,      /* de-emphasised line work (e.g. no-phone familiar) */

  /* Dice tray */
  THEME_TRAY_FRAME,
  THEME_TRAY_FELT,
  THEME_TRAY_SHADOW,    /* shadow a die casts on the felt */

  /* Info-area widgets */
  THEME_TRAIL,
  THEME_HEART,
  THEME_HEART_INK,
  THEME_ACCENT,         /* the goal flag */
  THEME_ACCENT_INK,     /* the steps written on the flag */
  THEME_GLOW,           /* torchlight on BG_PANEL */
  THEME_PAGE_GLOW,      /* torchlight on BG_BODY (round face) */
  THEME_PAGE_INK,       /* text drawn straight on BG_BODY (round face) */
  THEME_PAGE_TRAIL,     /* trail drawn straight on BG_BODY */

  /* Ribbon. BANNER_BODY / SHADE / LINE recolour the banner bitmap's
   * palette; GColorClear in BANNER_BODY means "leave the art as drawn". */
  THEME_BANNER_BODY,
  THEME_BANNER_SHADE,
  THEME_BANNER_LINE,
  THEME_BANNER_INK,

  /* Dice — filled from the dice style, not the theme. FACE_0 is the
   * most lit step, FACE_4 the least. A settled numeral is drawn in
   * DIE_INK on DIE_FACE_1, so that pair carries the contrast. */
  THEME_DIE_FACE_0,
  THEME_DIE_FACE_1,
  THEME_DIE_FACE_2,
  THEME_DIE_FACE_3,
  THEME_DIE_FACE_4,
  THEME_DIE_EDGE,       /* creases between faces */
  THEME_DIE_OUTLINE,    /* silhouette */
  THEME_DIE_INK,        /* the settled numeral */

  THEME_ROLE_COUNT,
} ThemeRole;

/* Out-of-range ids fall back to Parchment / the theme's own dice. */
void theme_set(uint8_t theme_id, uint8_t dice_style);

GColor theme_color(ThemeRole role);
