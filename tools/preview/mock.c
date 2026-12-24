/* Host-side mock of the Pebble runtime for tools/preview. See run.sh. */
#include "pebble.h"
#include <math.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#undef time
#undef localtime

FILE *g_out;
static GColor s_fill, s_stroke, s_text;
static int s_width = 1;
static int s_ox, s_oy;   /* where the current layer's coordinates start (absolute) */

GFont fonts_get_system_font(const char *key) { return key; }
GPoint grect_center_point(const GRect *r) { return GPoint(r->origin.x + r->size.w / 2, r->origin.y + r->size.h / 2); }
bool g_24h = false;
bool clock_is_24h_style(void) { return g_24h; }

/* Approximate Gothic bold advance widths, px: digits, then a few others. */
static int glyph_w(const char *f, unsigned char ch) {
  int sz = !strcmp(f, "G14B") ? 14 : !strcmp(f, "G18B") ? 18 : !strcmp(f, "G24B") ? 24 : 28;
  int digit = sz == 14 ? 7 : sz == 18 ? 9 : sz == 24 ? 12 : 14;
  if (ch >= '0' && ch <= '9') return ch == '1' ? digit * 2 / 3 + 1 : digit;
  if (ch == '.' || ch == ' ') return digit / 2;
  if (ch == 'm' || ch == 'M') return digit * 3 / 2;
  if (ch >= 0x80) return ch == 0xC2 ? 0 : digit / 2;   /* degree sign, dash bytes */
  return digit;
}
GSize graphics_text_layout_get_content_size(const char *t, GFont f, GRect box,
                                            GTextOverflowMode m, GTextAlignment a) {
  int w = 0;
  for (const unsigned char *p = (const unsigned char *)t; *p; p++) w += glyph_w(f, *p);
  return GSize(w, 20);
}

static void emit_pts(GPath *p) {
  for (uint32_t i = 0; i < p->num_points; i++)
    fprintf(g_out, " %d %d", p->points[i].x + p->offset.x + s_ox, p->points[i].y + p->offset.y + s_oy);
  fputc('\n', g_out);
}
GPath *gpath_create(const GPathInfo *info) {
  GPath *p = calloc(1, sizeof(GPath));
  p->num_points = info->num_points;
  p->points = malloc(sizeof(GPoint) * info->num_points);
  memcpy(p->points, info->points, sizeof(GPoint) * info->num_points);
  return p;
}
void gpath_destroy(GPath *p) { free(p->points); free(p); }
void gpath_draw_filled(GContext *c, GPath *p) { fprintf(g_out, "POLY %d", s_fill.argb); emit_pts(p); }
void gpath_draw_outline(GContext *c, GPath *p) { fprintf(g_out, "PLINE %d %d", s_stroke.argb, s_width); emit_pts(p); }

void graphics_context_set_fill_color(GContext *c, GColor col) { s_fill = col; }
void graphics_context_set_stroke_color(GContext *c, GColor col) { s_stroke = col; }
void graphics_context_set_text_color(GContext *c, GColor col) { s_text = col; }
void graphics_context_set_stroke_width(GContext *c, uint8_t w) { s_width = w; }
void graphics_context_set_antialiased(GContext *c, bool aa) {}
void graphics_context_set_compositing_mode(GContext *c, GCompOp op) {}
void graphics_fill_rect(GContext *c, GRect r, uint16_t rad, GCornerMask m) {
  fprintf(g_out, "RECT %d %d %d %d %d %d\n", s_fill.argb, r.origin.x + s_ox, r.origin.y + s_oy, r.size.w, r.size.h, m ? rad : 0);
}
void graphics_fill_circle(GContext *c, GPoint p, uint16_t r) { fprintf(g_out, "FCIRC %d %d %d %d\n", s_fill.argb, p.x + s_ox, p.y + s_oy, r); }
void graphics_draw_circle(GContext *c, GPoint p, uint16_t r) { fprintf(g_out, "DCIRC %d %d %d %d %d\n", s_stroke.argb, s_width, p.x + s_ox, p.y + s_oy, r); }
void graphics_draw_line(GContext *c, GPoint a, GPoint b) {
  fprintf(g_out, "LINE %d %d %d %d %d %d\n", s_stroke.argb, s_width, a.x + s_ox, a.y + s_oy, b.x + s_ox, b.y + s_oy);
}
void graphics_draw_pixel(GContext *c, GPoint p) {
  fprintf(g_out, "LINE %d 1 %d %d %d %d\n", s_stroke.argb, p.x + s_ox, p.y + s_oy, p.x + s_ox, p.y + s_oy);
}
void graphics_draw_text(GContext *c, const char *t, GFont f, GRect r, GTextOverflowMode m, GTextAlignment a, GTextAttributes *at) {
  fprintf(g_out, "TEXT %d %s %d %d %d %d %d %s\n", s_text.argb, f, r.origin.x + s_ox, r.origin.y + s_oy, r.size.w, r.size.h, a, t);
}

struct GBitmap { int res; GRect sub; GColor pal[16]; GColor *palp; int fmt; struct GBitmap *parent; };
GBitmap *gbitmap_create_with_resource(uint32_t id) {
  GBitmap *b = calloc(1, sizeof(GBitmap));
  const MockRes *r = &s_mock_res[id];
  b->res = id; b->sub = GRect(0, 0, r->w, r->h); b->fmt = r->fmt;
  for (int i = 0; i < 16; i++) b->pal[i].argb = r->pal[i];
  b->palp = b->pal;
  return b;
}
GBitmap *gbitmap_create_as_sub_bitmap(GBitmap *p, GRect r) {
  GBitmap *b = calloc(1, sizeof(GBitmap));
  *b = *p; b->sub = r; b->parent = p; b->palp = p->palp;
  return b;
}
void gbitmap_destroy(GBitmap *b) { free(b); }
GRect gbitmap_get_bounds(const GBitmap *b) { return GRect(0, 0, b->sub.size.w, b->sub.size.h); }
GBitmapFormat gbitmap_get_format(const GBitmap *b) { return (GBitmapFormat)b->fmt; }
GColor *gbitmap_get_palette(const GBitmap *b) { return b->fmt >= 2 ? b->palp : NULL; }
void graphics_draw_bitmap_in_rect(GContext *c, const GBitmap *b, GRect r) {
  const MockRes *res = &s_mock_res[b->res];
  fprintf(g_out, "BMP %s %d %d %d %d %d %d %d", res->file, b->sub.origin.x, b->sub.origin.y,
          b->sub.size.w, b->sub.size.h, r.origin.x + s_ox, r.origin.y + s_oy, res->n);
  for (int i = 0; i < res->n; i++) fprintf(g_out, " %d:%d", res->pal[i], b->palp[i].argb);
  fputc('\n', g_out);
}

struct Layer { GRect frame, bounds; LayerUpdateProc proc; Layer *kids[8]; int nk; };
Layer *layer_create(GRect f) {
  Layer *l = calloc(1, sizeof(Layer));
  l->frame = f; l->bounds = GRect(0, 0, f.size.w, f.size.h);
  return l;
}
void layer_destroy(Layer *l) { free(l); }
void layer_set_update_proc(Layer *l, LayerUpdateProc p) { l->proc = p; }
void layer_add_child(Layer *p, Layer *c) { p->kids[p->nk++] = c; }
void layer_mark_dirty(Layer *l) {}
GRect layer_get_bounds(const Layer *l) { return l->bounds; }
GRect layer_get_frame(const Layer *l) { return l->frame; }
void layer_set_frame(Layer *l, GRect f) { l->frame = f; }
void layer_set_bounds(Layer *l, GRect b) { l->bounds = b; }
struct Window { Layer *root; GColor bg; };
Layer *window_get_root_layer(const Window *w) { return w->root; }
void window_set_background_color(Window *w, GColor c) { w->bg = c; }

/* As PebbleOS renders a layer tree (layer_render_tree): a layer's frame
 * is in its parent's coordinates and clips it and its children, its
 * drawing starts at frame.origin + bounds.origin, and a layer with
 * nothing left to draw into is skipped along with its children. The log
 * has absolute coordinates, and BEGIN gives the clip. Nothing clears the
 * screen between frames: like the framebuffer, it keeps what was drawn. */
static void render_layer(Layer *l, int ox, int oy, int cx0, int cy0, int cx1, int cy1) {
  int fx = ox + l->frame.origin.x, fy = oy + l->frame.origin.y;
  if (fx > cx0) cx0 = fx;
  if (fy > cy0) cy0 = fy;
  if (fx + l->frame.size.w < cx1) cx1 = fx + l->frame.size.w;
  if (fy + l->frame.size.h < cy1) cy1 = fy + l->frame.size.h;
  if (cx1 <= cx0 || cy1 <= cy0) return;
  ox = fx + l->bounds.origin.x; oy = fy + l->bounds.origin.y;
  fprintf(g_out, "BEGIN %d %d %d %d\n", cx0, cy0, cx1 - cx0, cy1 - cy0);
  s_ox = ox; s_oy = oy;
  if (l->proc) l->proc(l, NULL);
  fprintf(g_out, "END\n");
  for (int i = 0; i < l->nk; i++) render_layer(l->kids[i], ox, oy, cx0, cy0, cx1, cy1);
}
void mock_render(Layer *root) {
  render_layer(root, 0, 0, 0, 0, PBL_DISPLAY_WIDTH, PBL_DISPLAY_HEIGHT);
}

int32_t sin_lookup(int32_t a) { return (int32_t)lround(sin(a * 2 * M_PI / TRIG_MAX_ANGLE) * TRIG_MAX_RATIO); }
int32_t cos_lookup(int32_t a) { return (int32_t)lround(cos(a * 2 * M_PI / TRIG_MAX_ANGLE) * TRIG_MAX_RATIO); }
int32_t atan2_lookup(int16_t y, int16_t x) {
  double r = atan2(y, x); if (r < 0) r += 2 * M_PI;
  return (int32_t)lround(r * TRIG_MAX_ANGLE / (2 * M_PI)) % TRIG_MAX_ANGLE;
}

struct Animation { const AnimationImplementation *impl; void *ctx; uint32_t dur, delay; AnimationCurve curve;
                   bool sched; uint32_t t; };
#define MAX_ANIMS 32
static Animation *s_anims[MAX_ANIMS];
Animation *animation_create(void) { return calloc(1, sizeof(Animation)); }
void animation_set_implementation(Animation *a, const AnimationImplementation *i) { a->impl = i; }
void animation_set_handlers(Animation *a, AnimationHandlers h, void *ctx) { a->ctx = ctx; }
void *animation_get_context(Animation *a) { return a->ctx; }
void animation_set_duration(Animation *a, uint32_t ms) { a->dur = ms; }
void animation_set_delay(Animation *a, uint32_t ms) { a->delay = ms; }
void animation_set_curve(Animation *a, AnimationCurve c) { a->curve = c; }
bool animation_schedule(Animation *a) {
  for (int i = 0; i < MAX_ANIMS; i++) if (!s_anims[i]) { s_anims[i] = a; a->sched = true; a->t = 0;
    if (a->impl->setup) a->impl->setup(a); return true; }
  return false;
}
static void finish(int i, bool run_end) {
  Animation *a = s_anims[i]; s_anims[i] = NULL;
  if (a->impl->teardown) a->impl->teardown(a);
  free(a);
}
bool animation_unschedule(Animation *a) {
  for (int i = 0; i < MAX_ANIMS; i++) if (s_anims[i] == a) { finish(i, false); return true; }
  return false;
}
static double curve(AnimationCurve c, double p) {
  switch (c) {
    case AnimationCurveEaseIn: return p * p * p;
    case AnimationCurveEaseOut: return 1 - pow(1 - p, 3);
    case AnimationCurveEaseInOut: return p < .5 ? 4 * p * p * p : 1 - pow(-2 * p + 2, 3) / 2;
    default: return p;
  }
}
unsigned long g_now_ms = 1000000;

/* Advance the clock and all animations by dt ms; returns number still running. */
int mock_anim_step(uint32_t dt) {
  int live = 0;
  g_now_ms += dt;
  for (int i = 0; i < MAX_ANIMS; i++) {
    Animation *a = s_anims[i]; if (!a) continue;
    a->t += dt;
    if (a->t < a->delay) { live++; continue; }
    double p = a->dur ? (double)(a->t - a->delay) / a->dur : 1;
    if (p >= 1) { a->impl->update(a, ANIMATION_NORMALIZED_MAX); finish(i, true); continue; }
    a->impl->update(a, (AnimationProgress)(curve(a->curve, p) * ANIMATION_NORMALIZED_MAX));
    live++;
  }
  return live;
}

/* One-shot timers: kept until mock_fire_timers() runs them. */
static struct { AppTimerCallback cb; void *data; } s_timers[4];
AppTimer *app_timer_register(uint32_t ms, AppTimerCallback cb, void *d) {
  for (int i = 0; i < 4; i++) {
    if (!s_timers[i].cb) { s_timers[i].cb = cb; s_timers[i].data = d; return (AppTimer *)&s_timers[i]; }
  }
  return NULL;
}
void app_timer_cancel(AppTimer *t) {
  for (int i = 0; i < 4; i++) if ((AppTimer *)&s_timers[i] == t) s_timers[i].cb = NULL;
}
int mock_fire_timers(void) {
  int n = 0;
  for (int i = 0; i < 4; i++) {
    AppTimerCallback cb = s_timers[i].cb;
    if (cb) { s_timers[i].cb = NULL; cb(s_timers[i].data); n++; }
  }
  return n;
}
uint16_t time_ms(time_t *t, uint16_t *ms) {
  if (t) *t = (time_t)(g_now_ms / 1000);
  if (ms) *ms = (uint16_t)(g_now_ms % 1000);
  return (uint16_t)(g_now_ms % 1000);
}

int g_steps = 4287, g_dist = 3120, g_sleep = 6 * 3600 + 720;
HealthValue health_service_sum_today(HealthMetric m) {
  return m == HealthMetricStepCount ? g_steps : m == HealthMetricWalkedDistanceMeters ? g_dist : g_sleep;
}
int g_hr = 72;
HealthValue health_service_peek_current_value(HealthMetric m) { return g_hr; }
int g_activities = 0;
HealthActivityMask health_service_peek_current_activities(void) { return g_activities; }

struct DictionaryIterator { Tuple *t[24]; int n; };
Tuple *dict_find(const DictionaryIterator *it, uint32_t key) {
  for (int i = 0; i < it->n; i++) if (it->t[i]->key == key) return it->t[i];
  return NULL;
}
DictionaryIterator *mock_dict(int n, const uint32_t *keys, const char **vals) {
  DictionaryIterator *d = calloc(1, sizeof(*d));
  for (int i = 0; i < n; i++) {
    Tuple *t = calloc(1, sizeof(Tuple) + 16);
    t->key = keys[i]; t->type = TUPLE_CSTRING; strcpy(t->value->cstring, vals[i]); t->length = strlen(vals[i]) + 1;
    d->t[d->n++] = t;
  }
  return d;
}

bool persist_exists(uint32_t key) { return false; }
int persist_read_data(uint32_t key, void *buf, size_t n) { return 0; }
int persist_write_data(uint32_t key, const void *buf, size_t n) { return (int)n; }
size_t heap_bytes_free(void) { return 50000; }

struct tm g_tm;
time_t g_time = 1000;   /* what time() reports; a scenario moves it on */
time_t mock_time(time_t *t) { if (t) *t = g_time; return g_time; }
struct tm *mock_localtime(const time_t *t) { return &g_tm; }
