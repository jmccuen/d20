/*
 * text.h — placing system-font text by where its glyphs actually are.
 *
 * Pebble's Gothic fonts draw with blank rows above the glyphs: the
 * baseline sits at the font's nominal size from the top of the text box
 * (14, 18, 24, 28), and digits / capitals rise the cap height above it
 * (9, 11, 14, 18 px). Centring a text box therefore puts the digits too
 * low. These helpers take the point where the *digits* should be centred.
 */

#pragma once

#include <pebble.h>

typedef enum {
  TEXT_14,   /* GOTHIC_14_BOLD */
  TEXT_18,   /* GOTHIC_18_BOLD */
  TEXT_24,   /* GOTHIC_24_BOLD */
  TEXT_28,   /* GOTHIC_28_BOLD */
} TextSize;

typedef enum {
  TEXT_CENTRE,   /* c is the centre of the digits */
  TEXT_LEFT,     /* c is the middle of the digits' left edge */
  TEXT_RIGHT,    /* c is the middle of the digits' right edge */
} TextAnchor;

GFont   text_font(TextSize size);
int16_t text_width(const char *t, TextSize size);
void    text_draw(GContext *ctx, const char *t, TextSize size, GPoint c,
                  TextAnchor anchor, GColor color);

/* Same, with a 1 px halo of `halo` around the glyphs, for text that
 * crosses other drawing (a trail, a sprite). */
void    text_draw_halo(GContext *ctx, const char *t, TextSize size, GPoint c,
                       TextAnchor anchor, GColor color, GColor halo);
