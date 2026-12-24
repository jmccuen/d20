/*
 * paint.c — see paint.h.
 *
 * The clipping is the layer system's own. A slot is a layer whose frame
 * is one marked rectangle, with a child layer per view: PebbleOS clips a
 * layer's drawing to its frame and to every ancestor's, so a view drawn
 * under a slot can only touch the slot's rectangle. A few slots, so that
 * changes far apart (a die and the heart) are not one big rectangle.
 */

#include "paint.h"

#define SLOTS 4

typedef struct {
  Layer *clip;                     /* frame = rect */
  Layer *views[PAINT_MAX_VIEWS];
  GRect  rect;                     /* window coordinates */
  bool   pending;
} Slot;

static Slot      s_slots[SLOTS];
static PaintView s_views[PAINT_MAX_VIEWS];
static int       s_n_views;
static GRect     s_screen;
static Slot     *s_drawing;        /* the slot whose views are being drawn */

/* In place of the window's own update proc, which fills the screen. */
static void root_update(Layer *layer, GContext *ctx) {
  (void)layer; (void)ctx;
}

/* Runs before the slot's views: they draw only if it has a rectangle. */
static void slot_update(Layer *layer, GContext *ctx) {
  (void)ctx;
  s_drawing = NULL;
  for (int i = 0; i < SLOTS; i++) {
    if (s_slots[i].clip == layer && s_slots[i].pending) {
      s_slots[i].pending = false;
      s_drawing = &s_slots[i];
    }
  }
}

static void view_update(Layer *layer, GContext *ctx) {
  if (!s_drawing) return;
  for (int v = 0; v < s_n_views; v++) {
    if (s_drawing->views[v] != layer) continue;
    GRect frame = s_views[v].frame;
    GRect clip = rect_clip(s_drawing->rect, frame);
    if (rect_is_empty(clip)) return;
    s_views[v].draw(ctx, rect_offset(clip, GPoint(-frame.origin.x, -frame.origin.y)));
    return;
  }
}

static void slot_set(Slot *slot, GRect rect) {
  slot->rect = rect;
  slot->pending = true;
  layer_set_frame(slot->clip, rect);
  /* The views' frames are in window coordinates: put the slot's origin
   * back where the window's is. */
  layer_set_bounds(slot->clip, GRect(-rect.origin.x, -rect.origin.y,
                                     rect.size.w, rect.size.h));
  /* Setting the same frame again marks nothing. */
  layer_mark_dirty(slot->clip);
}

static int32_t area(GRect r) {
  return (int32_t)r.size.w * r.size.h;
}

void paint_init(Window *window, const PaintView *views, int n_views) {
  Layer *root = window_get_root_layer(window);
  s_screen = layer_get_bounds(root);
  layer_set_update_proc(root, root_update);

  s_n_views = n_views > PAINT_MAX_VIEWS ? PAINT_MAX_VIEWS : n_views;
  for (int v = 0; v < s_n_views; v++) s_views[v] = views[v];

  for (int i = 0; i < SLOTS; i++) {
    Slot *slot = &s_slots[i];
    slot->pending = false;
    slot->clip = layer_create(s_screen);
    layer_set_update_proc(slot->clip, slot_update);
    layer_add_child(root, slot->clip);
    for (int v = 0; v < s_n_views; v++) {
      slot->views[v] = layer_create(s_views[v].frame);
      layer_set_update_proc(slot->views[v], view_update);
      layer_add_child(slot->clip, slot->views[v]);
    }
  }
  paint_mark_all();
}

void paint_deinit(void) {
  for (int i = 0; i < SLOTS; i++) {
    Slot *slot = &s_slots[i];
    for (int v = 0; v < s_n_views; v++) {
      if (slot->views[v]) layer_destroy(slot->views[v]);
      slot->views[v] = NULL;
    }
    if (slot->clip) layer_destroy(slot->clip);
    slot->clip = NULL;
    slot->pending = false;
  }
  s_n_views = 0;
  s_drawing = NULL;
}

void paint_set_frame(int view, GRect frame) {
  if (view < 0 || view >= s_n_views) return;
  s_views[view].frame = frame;
  for (int i = 0; i < SLOTS; i++) layer_set_frame(s_slots[i].views[view], frame);
}

void paint_mark_all(void) {
  if (s_n_views == 0) return;
  for (int i = 0; i < SLOTS; i++) s_slots[i].pending = false;
  slot_set(&s_slots[0], s_screen);
}

void paint_mark(GRect rect) {
  if (s_n_views == 0) return;
#if PAINT_ALWAYS_FULL
  rect = s_screen;
#endif
  rect = rect_clip(rect, s_screen);
  if (rect_is_empty(rect)) return;

  Slot *unused = NULL;
  for (int i = 0; i < SLOTS; i++) {
    Slot *slot = &s_slots[i];
    if (!slot->pending) {
      if (!unused) unused = slot;
    } else if (rect_contains(slot->rect, rect)) {
      return;
    }
  }
  if (unused) {
    slot_set(unused, rect);
    return;
  }

  /* All in use: grow the one that takes in the least extra screen. */
  Slot *into = &s_slots[0];
  int32_t least = INT32_MAX;
  for (int i = 0; i < SLOTS; i++) {
    int32_t extra = area(rect_union(s_slots[i].rect, rect)) - area(s_slots[i].rect);
    if (extra < least) {
      least = extra;
      into = &s_slots[i];
    }
  }
  slot_set(into, rect_union(into->rect, rect));
}
