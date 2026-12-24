/*
 * paint.h — repaints only the parts of the face that changed.
 *
 * PebbleOS redraws a window's whole layer tree when any layer is marked
 * dirty, and the window's own root layer starts each redraw by filling
 * the screen, which marks every row of the display changed. Here the
 * root layer draws nothing, so the framebuffer keeps the last frame, and
 * a change is reported as a rectangle with paint_mark(). On the next
 * redraw each marked rectangle is drawn again by every view that touches
 * it, clipped to it. The rest of the screen is not drawn at all, and
 * only the marked rows go to the display.
 *
 * A view is one surface of the face (the page, the ribbon, the dice
 * stage, the info scene): a frame in window coordinates and a draw
 * function working in the frame's own coordinates. Views are drawn in
 * the order given, a later one over an earlier one. The first view must
 * fill `clip`: whatever is in the framebuffer there is stale, and
 * anti-aliased edges blend with what they are drawn over.
 *
 * That the framebuffer survives from one redraw to the next is how
 * PebbleOS works, not something the SDK promises, so face.c also
 * repaints everything on the hour and when the face regains focus.
 */

#pragma once

#include <pebble.h>

/* 1 repaints the whole face for every change, as a plain layer tree
 * does: it tells a stale-pixel bug from a drawing bug, and it is the
 * reference tools/preview/verify.sh compares against. */
#ifndef PAINT_ALWAYS_FULL
#define PAINT_ALWAYS_FULL 0
#endif

/* `clip` is the part of the view to draw, in the view's coordinates.
 * Drawing outside it is cut off, so it only saves work to skip what
 * does not touch it. */
typedef void (*PaintProc)(GContext *ctx, GRect clip);

typedef struct {
  GRect     frame;   /* window coordinates */
  PaintProc draw;
} PaintView;

#define PAINT_MAX_VIEWS 4

/* Takes over the window's drawing and marks the whole face. */
void paint_init(Window *window, const PaintView *views, int n_views);
void paint_deinit(void);

/* Moves or resizes a view (by its place in the list given to
 * paint_init); an empty frame takes it off the screen. It marks nothing. */
void paint_set_frame(int view, GRect frame);

/* `rect` (window coordinates) has changed and needs drawing again. */
void paint_mark(GRect rect);
void paint_mark_all(void);

/* --- Rectangle helpers -------------------------------------------------- */

static inline bool rect_is_empty(GRect r) {
  return r.size.w <= 0 || r.size.h <= 0;
}

static inline bool rect_touches(GRect a, GRect b) {
  return !rect_is_empty(a) && !rect_is_empty(b) &&
         a.origin.x < b.origin.x + b.size.w && b.origin.x < a.origin.x + a.size.w &&
         a.origin.y < b.origin.y + b.size.h && b.origin.y < a.origin.y + a.size.h;
}

static inline bool rect_contains(GRect outer, GRect inner) {
  return inner.origin.x >= outer.origin.x && inner.origin.y >= outer.origin.y &&
         inner.origin.x + inner.size.w <= outer.origin.x + outer.size.w &&
         inner.origin.y + inner.size.h <= outer.origin.y + outer.size.h;
}

/* The part of `r` inside `within`; empty if there is none. */
static inline GRect rect_clip(GRect r, GRect within) {
  int16_t x0 = r.origin.x > within.origin.x ? r.origin.x : within.origin.x;
  int16_t y0 = r.origin.y > within.origin.y ? r.origin.y : within.origin.y;
  int16_t x1 = r.origin.x + r.size.w < within.origin.x + within.size.w
             ? r.origin.x + r.size.w : within.origin.x + within.size.w;
  int16_t y1 = r.origin.y + r.size.h < within.origin.y + within.size.h
             ? r.origin.y + r.size.h : within.origin.y + within.size.h;
  if (x1 <= x0 || y1 <= y0) return GRect(x0, y0, 0, 0);
  return GRect(x0, y0, x1 - x0, y1 - y0);
}

/* The smallest rectangle holding both; an empty one counts for nothing. */
static inline GRect rect_union(GRect a, GRect b) {
  if (rect_is_empty(a)) return b;
  if (rect_is_empty(b)) return a;
  int16_t x0 = a.origin.x < b.origin.x ? a.origin.x : b.origin.x;
  int16_t y0 = a.origin.y < b.origin.y ? a.origin.y : b.origin.y;
  int16_t x1 = a.origin.x + a.size.w > b.origin.x + b.size.w
             ? a.origin.x + a.size.w : b.origin.x + b.size.w;
  int16_t y1 = a.origin.y + a.size.h > b.origin.y + b.size.h
             ? a.origin.y + a.size.h : b.origin.y + b.size.h;
  return GRect(x0, y0, x1 - x0, y1 - y0);
}

static inline GRect rect_offset(GRect r, GPoint by) {
  return GRect(r.origin.x + by.x, r.origin.y + by.y, r.size.w, r.size.h);
}

static inline GRect rect_grow(GRect r, int16_t by) {
  return GRect(r.origin.x - by, r.origin.y - by, r.size.w + 2 * by, r.size.h + 2 * by);
}

/* The rectangle with corners a and b, both included. */
static inline GRect rect_of_points(GPoint a, GPoint b) {
  int16_t x0 = a.x < b.x ? a.x : b.x, x1 = a.x < b.x ? b.x : a.x;
  int16_t y0 = a.y < b.y ? a.y : b.y, y1 = a.y < b.y ? b.y : a.y;
  return GRect(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
}
