/*
 * text.c — see text.h. Metrics: baseline at the nominal size, cap height
 * 9 / 11 / 14 / 18 px for Gothic 14 / 18 / 24 / 28.
 */

#include "text.h"

static const struct {
  const char *key;
  int8_t      baseline;   /* rows from the box top to the baseline */
  int8_t      cap;        /* digit / capital height */
} s_metrics[] = {
  [TEXT_14] = { FONT_KEY_GOTHIC_14_BOLD, 14,  9 },
  [TEXT_18] = { FONT_KEY_GOTHIC_18_BOLD, 18, 11 },
  [TEXT_24] = { FONT_KEY_GOTHIC_24_BOLD, 24, 14 },
  [TEXT_28] = { FONT_KEY_GOTHIC_28_BOLD, 28, 18 },
};

GFont text_font(TextSize size) {
  return fonts_get_system_font(s_metrics[size].key);
}

int16_t text_width(const char *t, TextSize size) {
  return graphics_text_layout_get_content_size(t, text_font(size),
    GRect(0, 0, 200, 40), GTextOverflowModeFill, GTextAlignmentLeft).w;
}

void text_draw(GContext *ctx, const char *t, TextSize size, GPoint c,
               TextAnchor anchor, GColor color) {
  int16_t top = c.y + s_metrics[size].cap / 2 - s_metrics[size].baseline;
  int16_t box_h = s_metrics[size].baseline + 10;   /* room for descenders */
  GRect r;
  GTextAlignment align;
  switch (anchor) {
    case TEXT_LEFT:  r = GRect(c.x, top, 120, box_h);       align = GTextAlignmentLeft;   break;
    case TEXT_RIGHT: r = GRect(c.x - 120, top, 120, box_h); align = GTextAlignmentRight;  break;
    default:         r = GRect(c.x - 60, top, 120, box_h);  align = GTextAlignmentCenter; break;
  }
  graphics_context_set_text_color(ctx, color);
  graphics_draw_text(ctx, t, text_font(size), r, GTextOverflowModeFill, align, NULL);
}

void text_draw_halo(GContext *ctx, const char *t, TextSize size, GPoint c,
                    TextAnchor anchor, GColor color, GColor halo) {
  for (int dy = -1; dy <= 1; dy++) {
    for (int dx = -1; dx <= 1; dx++) {
      if (dx || dy) {
        text_draw(ctx, t, size, GPoint(c.x + dx, c.y + dy), anchor, halo);
      }
    }
  }
  text_draw(ctx, t, size, c, anchor, color);
}
