/*
 * dice3d.c — procedural 3D polyhedron renderer.
 *
 * Fixed-point conventions:
 *   - Model coordinates: int16, UNIT (4096) = 1.0 = the circumradius.
 *   - Rotation matrices (DieMat): Q14, 16384 = 1.0, model -> camera.
 *   - Camera space: x right, y UP, z toward the viewer. Pebble's screen
 *     y runs down, so y is negated at the very last step.
 *   - Screen positions are carried in Q4 (1/16 px) relative to the die
 *     centre until they are rounded to pixels. Deciding visibility in
 *     sub-pixel space keeps that decision stable from frame to frame.
 *
 * Pipeline, per die:
 *   1. Rotate every vertex by die->orient and project with a mild
 *      perspective (near faces a little bigger — it is what makes the
 *      shape read as a solid rather than a flat pattern).
 *   2. A face is visible iff its projected loop is counter-clockwise
 *      with more than a sliver of area. That test is made on exactly the
 *      coordinates that get drawn, so what is culled and what is drawn
 *      can never disagree.
 *   3. Fill visible faces, flat-shaded from the rotated face normal.
 *   4. Draw edges from the visible set: an edge shared by two visible
 *      faces is an interior crease (thin), an edge with only one visible
 *      face is silhouette (heavy). Because edges come from the visible
 *      faces only, a culled face can never leave a stray line hanging
 *      off the die.
 *   5. Draw numerals as line strokes laid out in each face's own frame,
 *      so they turn and foreshorten with the face and stay inside it.
 *
 * No depth buffer: the solids are convex, so visible faces never overlap.
 *
 * Dice are drawn as a set (dice3d_draw_set): each die that touches the
 * clip is transformed once, then every shadow is drawn, then every die.
 *
 * Vertex / face tables come from tools/gen_dice.py (dice_tables.h).
 */

#include "dice3d.h"
#include "paint.h"
#include "theme.h"

#define UNIT       4096    /* 1.0 in model fixed point */
#define ONE        16384   /* 1.0 in matrix fixed point (Q14) */
#define MAX_VERTS  20
#define MAX_FACES  20
#define MAX_FACE_VERTS 5

typedef struct {
  int16_t x, y, z;
} DVec;

typedef struct {
  uint8_t v[MAX_FACE_VERTS]; /* CCW vertex loop, seen from outside */
  uint8_t n;                 /* 5 = pentagon, 4 = kite */
  int8_t  value;             /* numeral on this face */
  DVec    normal;            /* unit outward normal */
  DVec    center;            /* numeral anchor (incircle centre) */
  DVec    right;             /* unit in-plane axes for the numeral */
  DVec    up;
} DFace;

#include "dice_tables.h"

/* --- Tunables ----------------------------------------------------------- */

/* Camera distance in circumradii. Smaller = stronger perspective. */
#define CAM_DIST 5

/* Faces whose projected area is below this are treated as edge-on and
 * skipped. Units: 2 x area in Q4 px, so 768 = 1.5 px^2. */
#define AREA2_MIN 768

/* Light from the upper left, toward the viewer. Unit vector, UNIT scale. */
#define LIGHT_X (-2054)
#define LIGHT_Y  (2465)
#define LIGHT_Z  (2548)

/* How much of a face's incircle a numeral's bounding circle may fill, in
 * percent, before the stroke margin below is taken off. Side numerals
 * are kept small so they read as engraving, not as the time. */
#define GLYPH_FILL_ACTIVE 92
#define GLYPH_FILL_SIDE   62

/* Extra clearance between a numeral's strokes and the face edges, in
 * px, on top of half the stroke width. Keeps the time off the edges. */
#define GLYPH_MARGIN_PX   1

/* A moving die's frames are each on screen for a thirtieth of a second:
 * they are drawn without anti-aliasing and with a hairline silhouette,
 * which is a good part of the cost of a frame. 0 draws a moving die
 * exactly like a settled one. */
#ifndef FAST_MOVING
#define FAST_MOVING 1
#endif

/* Stroke weights. */
#define STROKE_SILHOUETTE   2
#define STROKE_SILHOUETTE_MOVING 1
#define STROKE_CREASE       1
#define STROKE_ACTIVE       3
#define STROKE_SIDE         1

/* --- Model lookup ------------------------------------------------------- */

typedef struct {
  const DVec  *verts;
  const DFace *faces;
  uint8_t      n_verts;
  uint8_t      n_faces;
  int16_t      inradius;
} Model;

static void model_for(DieType type, Model *m) {
  if (type == DIE_HOUR) {
    m->verts = d12_verts;  m->n_verts = 20;
    m->faces = d12_faces;  m->n_faces = 12;
    m->inradius = D12_FACE_INRADIUS;
  } else if (type == DIE_HOUR24 || type == DIE_D20) {
    m->verts = d20_verts;  m->n_verts = 12;
    m->faces = d20_faces;  m->n_faces = 20;
    m->inradius = D20_FACE_INRADIUS;
  } else {
    m->verts = d10_verts;  m->n_verts = 12;
    m->faces = d10_faces;  m->n_faces = 10;
    m->inradius = D10_FACE_INRADIUS;
  }
}

/* The 24-hour die cheats: it has 20 faces (base labels 0..19) but must
 * show 0..23. Labels are drawn as (base + offset) mod 24, with offset 0
 * for hours 0..19 and 20 for hours 20..23. Every face still shows a
 * distinct number, the hour is always on the face we turn to the camera,
 * and the labels only shift twice a day (at 20:00 and 00:00). */
static int16_t label_offset(DieType type, int16_t value) {
  return (type == DIE_HOUR24 && value >= 20) ? 20 : 0;
}

static int16_t face_label(DieType type, int16_t value, const DFace *f) {
  if (type == DIE_D20) return f->value + 1;   /* faces 0..19 read 1..20 */
  if (type != DIE_HOUR24) return f->value;
  return (int16_t)((f->value + label_offset(type, value)) % 24);
}

static const DFace *face_for_value(DieType type, const Model *m,
                                   int16_t value) {
  int16_t base = type == DIE_D20 ? value - 1 : value - label_offset(type, value);
  for (int f = 0; f < m->n_faces; f++) {
    if (m->faces[f].value == base) return &m->faces[f];
  }
  return &m->faces[0];
}

/* --- Math --------------------------------------------------------------- */

static uint32_t isqrt32(uint32_t n) {
  if (n == 0) return 0;
  uint32_t x = n;
  uint32_t y = (x + 1u) >> 1;
  while (y < x) {
    x = y;
    y = (x + n / x) >> 1;
  }
  return x;
}

/* Rounded divide, denominator > 0. */
static int32_t div_round(int32_t num, int32_t den) {
  return (num >= 0) ? (num + den / 2) / den : -((-num + den / 2) / den);
}

static void mat_mul(const DieMat *a, const DieMat *b, DieMat *out) {
  DieMat r;
  for (int i = 0; i < 3; i++) {
    for (int j = 0; j < 3; j++) {
      int32_t acc = (int32_t)a->m[i * 3 + 0] * b->m[0 + j]
                  + (int32_t)a->m[i * 3 + 1] * b->m[3 + j]
                  + (int32_t)a->m[i * 3 + 2] * b->m[6 + j];
      r.m[i * 3 + j] = (int16_t)((acc + ONE / 2) >> 14);
    }
  }
  *out = r;
}

/* Rodrigues rotation about a unit axis. */
static void mat_axis_angle(const int16_t axis[3], int32_t angle, DieMat *out) {
  int32_t c = cos_lookup(angle) / 4;   /* TRIG_MAX_RATIO (65536) -> Q14 */
  int32_t s = sin_lookup(angle) / 4;
  int32_t t = ONE - c;
  int32_t ax = axis[0], ay = axis[1], az = axis[2];

  int32_t tx = (t * ax) >> 14;
  int32_t ty = (t * ay) >> 14;
  int32_t tz = (t * az) >> 14;

  int32_t xx = (tx * ax) >> 14, xy = (tx * ay) >> 14, xz = (tx * az) >> 14;
  int32_t yy = (ty * ay) >> 14, yz = (ty * az) >> 14, zz = (tz * az) >> 14;
  int32_t sx = (s * ax) >> 14,  sy = (s * ay) >> 14,  sz = (s * az) >> 14;

  out->m[0] = (int16_t)(c + xx);  out->m[1] = (int16_t)(xy - sz);  out->m[2] = (int16_t)(xz + sy);
  out->m[3] = (int16_t)(xy + sz); out->m[4] = (int16_t)(c + yy);   out->m[5] = (int16_t)(yz - sx);
  out->m[6] = (int16_t)(xz - sy); out->m[7] = (int16_t)(yz + sx);  out->m[8] = (int16_t)(c + zz);
}

static DVec mat_apply(const DieMat *m, DVec v) {
  DVec r;
  r.x = (int16_t)(((int32_t)m->m[0] * v.x + (int32_t)m->m[1] * v.y + (int32_t)m->m[2] * v.z + ONE / 2) >> 14);
  r.y = (int16_t)(((int32_t)m->m[3] * v.x + (int32_t)m->m[4] * v.y + (int32_t)m->m[5] * v.z + ONE / 2) >> 14);
  r.z = (int16_t)(((int32_t)m->m[6] * v.x + (int32_t)m->m[7] * v.y + (int32_t)m->m[8] * v.z + ONE / 2) >> 14);
  return r;
}

/* --- Public rotation helpers -------------------------------------------- */

void dice3d_rest_pose(DieType type, int16_t value, DieMat *out) {
  Model m;
  model_for(type, &m);
  const DFace *f = face_for_value(type, &m, value);
  /* Rows (right, up, normal): the face normal lands on +z and the
   * numeral's up axis on +y. UNIT -> Q14 is a factor of 4. */
  out->m[0] = f->right.x * 4;  out->m[1] = f->right.y * 4;  out->m[2] = f->right.z * 4;
  out->m[3] = f->up.x * 4;     out->m[4] = f->up.y * 4;     out->m[5] = f->up.z * 4;
  out->m[6] = f->normal.x * 4; out->m[7] = f->normal.y * 4; out->m[8] = f->normal.z * 4;
}

void dice3d_rotate(const int16_t axis[3], int32_t angle,
                   const DieMat *base, DieMat *out) {
  DieMat r;
  mat_axis_angle(axis, angle, &r);
  mat_mul(&r, base, out);
}

void dice3d_compose(const DieMat *a, const DieMat *b, DieMat *out) {
  mat_mul(a, b, out);
}

void dice3d_transpose(const DieMat *a, DieMat *out) {
  DieMat r;
  for (int i = 0; i < 3; i++) {
    for (int j = 0; j < 3; j++) r.m[i * 3 + j] = a->m[j * 3 + i];
  }
  *out = r;
}

/* Scales a Q14 row to unit length. */
static void row_normalize(int32_t v[3]) {
  uint32_t sq = (uint32_t)(v[0] * v[0]) + (uint32_t)(v[1] * v[1])
              + (uint32_t)(v[2] * v[2]);
  int32_t len = (int32_t)isqrt32(sq);
  if (len == 0) return;
  for (int k = 0; k < 3; k++) v[k] = v[k] * ONE / len;
}

void dice3d_orthonormalize(DieMat *m) {
  int32_t r0[3] = { m->m[0], m->m[1], m->m[2] };
  int32_t r1[3] = { m->m[3], m->m[4], m->m[5] };
  row_normalize(r0);
  int32_t d = (r0[0] * r1[0] + r0[1] * r1[1] + r0[2] * r1[2]) >> 14;
  for (int k = 0; k < 3; k++) r1[k] -= (d * r0[k]) >> 14;
  row_normalize(r1);
  int32_t r2[3] = {
    (r0[1] * r1[2] - r0[2] * r1[1]) >> 14,
    (r0[2] * r1[0] - r0[0] * r1[2]) >> 14,
    (r0[0] * r1[1] - r0[1] * r1[0]) >> 14,
  };
  for (int k = 0; k < 3; k++) {
    m->m[k]     = (int16_t)r0[k];
    m->m[3 + k] = (int16_t)r1[k];
    m->m[6 + k] = (int16_t)r2[k];
  }
}

static int16_t sign_of(int32_t v) {
  return (v < 0) ? -1 : 1;
}

void dice3d_delta(const DieMat *from, const DieMat *to,
                  int16_t axis[3], int32_t *angle) {
  /* C = from * transpose(to) is the rotation carrying `to` onto `from`. */
  int32_t c[9];
  for (int i = 0; i < 3; i++) {
    for (int j = 0; j < 3; j++) {
      int32_t acc = (int32_t)from->m[i * 3 + 0] * to->m[j * 3 + 0]
                  + (int32_t)from->m[i * 3 + 1] * to->m[j * 3 + 1]
                  + (int32_t)from->m[i * 3 + 2] * to->m[j * 3 + 2];
      c[i * 3 + j] = (acc + ONE / 2) >> 14;
    }
  }

  /* The antisymmetric part is 2*sin(angle)*axis; the trace gives
   * 2*cos(angle) + 1. */
  int32_t wx = c[7] - c[5];
  int32_t wy = c[2] - c[6];
  int32_t wz = c[3] - c[1];
  int32_t mag = (int32_t)isqrt32((uint32_t)(wx * wx) + (uint32_t)(wy * wy)
                                 + (uint32_t)(wz * wz));
  int32_t cos2 = c[0] + c[4] + c[8] - ONE;
  if (cos2 >  2 * ONE) cos2 =  2 * ONE;
  if (cos2 < -2 * ONE) cos2 = -2 * ONE;
  if (mag  >  2 * ONE) mag  =  2 * ONE;

  if (mag >= 256) {
    axis[0] = (int16_t)(wx * ONE / mag);
    axis[1] = (int16_t)(wy * ONE / mag);
    axis[2] = (int16_t)(wz * ONE / mag);
    /* Halved so both arguments fit atan2_lookup's int16 parameters. */
    *angle = atan2_lookup((int16_t)(mag / 2 > 32767 ? 32767 : mag / 2),
                          (int16_t)(cos2 / 2));
    return;
  }

  if (cos2 > 0) {
    /* Already aligned. */
    axis[0] = 0; axis[1] = 0; axis[2] = ONE;
    *angle = 0;
    return;
  }

  /* Half a turn: the antisymmetric part vanishes, so recover the axis
   * from the diagonal (a_i^2 = (C_ii + 1) / 2) and fix the signs from
   * the symmetric off-diagonal terms. */
  int32_t d[3];
  for (int i = 0; i < 3; i++) {
    int32_t q = (c[i * 4] + ONE) / 2;
    if (q < 0) q = 0;
    d[i] = (int32_t)isqrt32((uint32_t)q * ONE);
  }
  if (d[0] >= d[1] && d[0] >= d[2]) {
    d[1] *= sign_of(c[1] + c[3]);
    d[2] *= sign_of(c[2] + c[6]);
  } else if (d[1] >= d[2]) {
    d[0] *= sign_of(c[1] + c[3]);
    d[2] *= sign_of(c[5] + c[7]);
  } else {
    d[0] *= sign_of(c[2] + c[6]);
    d[1] *= sign_of(c[5] + c[7]);
  }
  axis[0] = (int16_t)d[0];
  axis[1] = (int16_t)d[1];
  axis[2] = (int16_t)d[2];
  *angle = TRIG_MAX_ANGLE / 2;
}

/* --- Scene: transformed + projected geometry for one die ---------------- */

typedef struct {
  Model    model;
  int16_t  qx[MAX_VERTS];     /* Q4 px, relative to die centre, y UP */
  int16_t  qy[MAX_VERTS];
  GPoint   px[MAX_VERTS];     /* final screen pixels */
  int32_t  area2[MAX_FACES];  /* 2 x projected area, Q4 px^2 */
  uint32_t visible;           /* bit f set = face f drawn */
  uint32_t edge_out[MAX_VERTS]; /* bit b of [a]: a drawn face has the edge a -> b */
} Scene;

/* Perspective projection of a camera-space point to Q4 px (y up),
 * relative to the die centre. */
static void project_q4(DVec cam, int16_t radius, int16_t *qx, int16_t *qy) {
  int32_t den = CAM_DIST * UNIT - cam.z;
  int32_t k = (int32_t)radius * CAM_DIST * 16;
  *qx = (int16_t)div_round((int32_t)cam.x * k, den);
  *qy = (int16_t)div_round((int32_t)cam.y * k, den);
}

static GPoint to_pixel(GPoint center, int32_t qx, int32_t qy) {
  return GPoint(center.x + (int16_t)((qx + 8) >> 4),
                center.y - (int16_t)((qy + 8) >> 4));
}

static void scene_build(const Die *die, Scene *sc) {
  model_for(die->type, &sc->model);
  const Model *m = &sc->model;

  for (int i = 0; i < m->n_verts; i++) {
    DVec cam = mat_apply(&die->orient, m->verts[i]);
    project_q4(cam, die->radius, &sc->qx[i], &sc->qy[i]);
    sc->px[i] = to_pixel(die->center, sc->qx[i], sc->qy[i]);
  }

  sc->visible = 0;
  for (int f = 0; f < m->n_faces; f++) {
    const DFace *face = &m->faces[f];
    int32_t a2 = 0;
    for (int k = 0; k < face->n; k++) {
      int a = face->v[k];
      int b = face->v[(k + 1) % face->n];
      a2 += (int32_t)sc->qx[a] * sc->qy[b] - (int32_t)sc->qx[b] * sc->qy[a];
    }
    sc->area2[f] = a2;
    if (a2 > AREA2_MIN) sc->visible |= 1u << f;
  }

  memset(sc->edge_out, 0, sizeof(sc->edge_out));
  for (int f = 0; f < m->n_faces; f++) {
    if (!(sc->visible & (1u << f))) continue;
    const DFace *face = &m->faces[f];
    for (int k = 0; k < face->n; k++) {
      sc->edge_out[face->v[k]] |= 1u << face->v[(k + 1) % face->n];
    }
  }
}

/* The outline of the drawn faces as one loop of vertices: the edges with
 * no drawn face on their other side, chained end to end. Returns the
 * number of vertices, 0 if those edges do not make a single loop. */
static int scene_outline(const Scene *sc, uint8_t loop[MAX_VERTS]) {
  uint8_t  next[MAX_VERTS];
  uint32_t leaves = 0;        /* bit a: an outline edge leaves vertex a */
  int count = 0, start = -1;
  int n = sc->model.n_verts;
  for (int a = 0; a < n; a++) {
    for (int b = 0; b < n; b++) {
      if (!(sc->edge_out[a] & (1u << b)) || (sc->edge_out[b] & (1u << a))) continue;
      if (leaves & (1u << a)) return 0;
      leaves |= 1u << a;
      next[a] = (uint8_t)b;
      count++;
      if (start < 0) start = a;
    }
  }
  if (count < 3) return 0;
  int len = 0, v = start;
  do {
    loop[len++] = (uint8_t)v;
    v = next[v];
  } while (v != start && len < count && (leaves & (1u << v)));
  return (v == start && len == count) ? len : 0;
}

static void fill_face(GContext *ctx, const Scene *sc, const DFace *face,
                      GPoint offset) {
  GPoint pts[MAX_FACE_VERTS];
  for (int k = 0; k < face->n; k++) {
    pts[k] = GPoint(sc->px[face->v[k]].x + offset.x,
                    sc->px[face->v[k]].y + offset.y);
  }
  GPath path = {
    .num_points = face->n,
    .points     = pts,
    .rotation   = 0,
    .offset     = { 0, 0 },
  };
  gpath_draw_filled(ctx, &path);
}

/* --- Shading ------------------------------------------------------------ */

/* Index into the 5-step die ramp: 0 = facing the light, 4 = turned away.
 * A face flat-on to the camera always lands on step 1, which is the
 * colour the settled numeral is drawn against. */
static int shade_step(const Die *die, const DFace *face) {
  DVec n = mat_apply(&die->orient, face->normal);
  int32_t b = ((int32_t)n.x * LIGHT_X + (int32_t)n.y * LIGHT_Y
             + (int32_t)n.z * LIGHT_Z) >> 12;       /* UNIT = fully lit */
  if (b > 3400) return 0;
  if (b > 1800) return 1;
  if (b >  500) return 2;
  if (b > -700) return 3;
  return 4;
}

/* --- Numerals ----------------------------------------------------------- */

/* Stroke digits on an 8 x 12 grid, y up. -1 lifts the pen, -2 ends. */
#define PEN_UP  (-1)
#define PEN_END (-2)

static const int8_t s_glyph_0[] = { 2,0, 6,0, 8,2, 8,10, 6,12, 2,12, 0,10, 0,2, 2,0, PEN_END };
static const int8_t s_glyph_1[] = { 2,9, 4,12, 4,0, PEN_UP, 2,0, 6,0, PEN_END };
static const int8_t s_glyph_2[] = { 0,10, 2,12, 6,12, 8,10, 8,7, 0,0, 8,0, PEN_END };
static const int8_t s_glyph_3[] = { 0,10, 2,12, 6,12, 8,10, 8,8, 6,6, 8,4, 8,2, 6,0, 2,0, 0,2,
                                    PEN_UP, 6,6, 3,6, PEN_END };
static const int8_t s_glyph_4[] = { 6,0, 6,12, 0,4, 8,4, PEN_END };
static const int8_t s_glyph_5[] = { 8,12, 1,12, 0,7, 6,7, 8,5, 8,2, 6,0, 2,0, 0,2, PEN_END };
static const int8_t s_glyph_6[] = { 7,12, 4,12, 0,8, 0,2, 2,0, 6,0, 8,2, 8,5, 6,7, 2,7, 0,5, PEN_END };
static const int8_t s_glyph_7[] = { 0,12, 8,12, 3,0, PEN_END };
static const int8_t s_glyph_8[] = { 2,6, 0,8, 0,10, 2,12, 6,12, 8,10, 8,8, 6,6, 2,6, 0,4, 0,2,
                                    2,0, 6,0, 8,2, 8,4, 6,6, PEN_END };
static const int8_t s_glyph_9[] = { 1,0, 4,0, 8,4, 8,10, 6,12, 2,12, 0,10, 0,7, 2,5, 6,5, 8,7, PEN_END };

static const int8_t *const s_glyphs[10] = {
  s_glyph_0, s_glyph_1, s_glyph_2, s_glyph_3, s_glyph_4,
  s_glyph_5, s_glyph_6, s_glyph_7, s_glyph_8, s_glyph_9,
};

#define GLYPH_H    12
#define GLYPH_GAP   3

/* Horizontal extent of a digit on the grid. "1" is narrow, so two-digit
 * hours (10, 11, 12) pack tighter and can be drawn larger. */
static void glyph_extent(int digit, int *lo, int *hi) {
  if (digit == 1) { *lo = 2; *hi = 6; }
  else            { *lo = 0; *hi = 8; }
}

static void draw_numeral(GContext *ctx, const Die *die, const Scene *sc,
                         const DFace *face, int value, int fill_pct,
                         int stroke, bool underline) {
  int digits[2];
  int n_digits = 0;
  if (value >= 10) digits[n_digits++] = value / 10;
  digits[n_digits++] = value % 10;

  int width = (n_digits - 1) * GLYPH_GAP;
  for (int i = 0; i < n_digits; i++) {
    int lo, hi;
    glyph_extent(digits[i], &lo, &hi);
    width += hi - lo;
  }

  /* Size the numeral so its box's half-diagonal, plus half the stroke
   * and a margin, fits inside fill_pct of the face incircle. `unit` is
   * one grid step in model fixed point. The underline bar hangs below
   * the box, so it counts toward the height. */
  int box_h = GLYPH_H + (underline ? 10 : 0);
  int32_t half_diag16 = (int32_t)isqrt32((uint32_t)(width * 8) * (width * 8)
                                         + (box_h * 8) * (box_h * 8));
  int32_t margin = (int32_t)(stroke + 2 * GLYPH_MARGIN_PX) * UNIT
                 / (2 * die->radius);
  int32_t room = (int32_t)sc->model.inradius * fill_pct / 100 - margin;
  if (room < UNIT / 32) room = UNIT / 32;
  int32_t unit = room * 16 / half_diag16;

  /* Project the face frame once: origin plus one quarter-unit step
   * along each axis. Numeral points are then affine combinations — the
   * perspective change across a single face is too small to matter. */
  DVec c  = face->center;
  DVec cr = { (int16_t)(c.x + face->right.x / 4), (int16_t)(c.y + face->right.y / 4),
              (int16_t)(c.z + face->right.z / 4) };
  DVec cu = { (int16_t)(c.x + face->up.x / 4), (int16_t)(c.y + face->up.y / 4),
              (int16_t)(c.z + face->up.z / 4) };
  int16_t ox, oy, rx, ry, ux, uy;
  project_q4(mat_apply(&die->orient, c),  die->radius, &ox, &oy);
  project_q4(mat_apply(&die->orient, cr), die->radius, &rx, &ry);
  project_q4(mat_apply(&die->orient, cu), die->radius, &ux, &uy);
  int32_t dux = rx - ox, duy = ry - oy;   /* per UNIT/4 along right */
  int32_t dvx = ux - ox, dvy = uy - oy;   /* per UNIT/4 along up */

  /* Grid point (gx2, gy2) in doubled, centred grid units -> pixel. */
  #define GLYPH_PX(gx2, gy2) to_pixel(die->center, \
      ox + ((gx2) * unit * dux + (gy2) * unit * dvx) / (2 * (UNIT / 4)), \
      oy + ((gx2) * unit * duy + (gy2) * unit * dvy) / (2 * (UNIT / 4)))

  int pen_x = 0;
  int y_shift = underline ? 5 : 0;   /* keep digit + bar centred */
  for (int i = 0; i < n_digits; i++) {
    int lo, hi;
    glyph_extent(digits[i], &lo, &hi);
    const int8_t *g = s_glyphs[digits[i]];
    bool have_prev = false;
    GPoint prev = GPoint(0, 0);
    while (*g != PEN_END) {
      if (*g == PEN_UP) {
        have_prev = false;
        g++;
        continue;
      }
      int32_t gx2 = 2 * (pen_x + g[0] - lo) - width;
      int32_t gy2 = 2 * g[1] - GLYPH_H + y_shift;
      GPoint p = GLYPH_PX(gx2, gy2);
      if (have_prev) graphics_draw_line(ctx, prev, p);
      prev = p;
      have_prev = true;
      g += 2;
    }
    pen_x += (hi - lo) + GLYPH_GAP;
  }

  if (underline) {
    /* Bar under 6 and 9 so they can be told apart on a side face. */
    GPoint a = GLYPH_PX(2 - width, -GLYPH_H - 5 + y_shift);
    GPoint b = GLYPH_PX(width - 2, -GLYPH_H - 5 + y_shift);
    graphics_draw_line(ctx, a, b);
  }
  #undef GLYPH_PX
}

/* Rough perceived brightness of a 64-colour GColor (0..24). */
static int luma(GColor c) {
  return c.r * 3 + c.g * 4 + c.b;
}

/* The lightest or darkest step of the die ramp, whichever stands out
 * more against ramp step `fill_step`. */
static GColor contrast_ink(int fill_step) {
  GColor fill  = theme_color((ThemeRole)(THEME_DIE_FACE_0 + fill_step));
  GColor light = theme_color(THEME_DIE_FACE_0);
  GColor dark  = theme_color(THEME_DIE_FACE_4);
  int dl = luma(light) - luma(fill);
  int dd = luma(fill) - luma(dark);
  return (dl > dd) ? light : dark;
}

/* --- Public draw -------------------------------------------------------- */

static GRect s_felt;        /* the shadow stays on this; w 0 = anywhere */
static bool  s_felt_round;

void dice3d_set_felt(GRect felt, bool round) {
  s_felt = felt;
  s_felt_round = round;
}

/* How far the shadow falls from the die with nothing in its way. */
static GPoint shadow_reach(const Die *die) {
  return GPoint(die->radius / 7 + 1, die->radius / 5 + 1);
}

/* The longest shadow, up to `want`, that keeps the die's shadow on the
 * felt: a die near the tray's wall casts a shorter one rather than
 * painting the wall and whatever is beyond it. */
static GPoint shadow_offset(const Die *die, GPoint want) {
  if (s_felt.size.w <= 0) return want;
  int16_t r = die->radius;
  if (!s_felt_round) {
    int16_t room_x = s_felt.origin.x + s_felt.size.w - (die->center.x + r);
    int16_t room_y = s_felt.origin.y + s_felt.size.h - (die->center.y + r);
    if (want.x > room_x) want.x = room_x > 0 ? room_x : 0;
    if (want.y > room_y) want.y = room_y > 0 ? room_y : 0;
    return want;
  }
  int32_t cx = s_felt.origin.x + s_felt.size.w / 2;
  int32_t cy = s_felt.origin.y + s_felt.size.h / 2;
  int32_t reach = s_felt.size.w / 2 - r;
  for (int k = 8; k > 0; k--) {             /* full length, then shorter */
    int32_t dx = die->center.x + want.x * k / 8 - cx;
    int32_t dy = die->center.y + want.y * k / 8 - cy;
    if (reach >= 0 && dx * dx + dy * dy <= reach * reach) {
      return GPoint(want.x * k / 8, want.y * k / 8);
    }
  }
  return GPoint(0, 0);
}

/* The projection puts no vertex further from the centre than 1.021
 * radii (a point of the unit sphere at z = 1 / CAM_DIST): a sixteenth of
 * the radius covers that, 3 px the rounding and the silhouette stroke. */
GRect dice3d_bounds(const Die *die) {
  int16_t r = die->radius + die->radius / 16 + 3;
  GPoint shadow = shadow_reach(die);
  return GRect(die->center.x - r, die->center.y - r,
               2 * r + 1 + shadow.x, 2 * r + 1 + shadow.y);
}

static void set_antialiased(GContext *ctx, const Die *die) {
  graphics_context_set_antialiased(ctx, !(FAST_MOVING && die->moving));
}

static void draw_shadow(GContext *ctx, const Die *die, const Scene *sc) {
  /* The shadow is the die's own silhouette, slid down and to the right
   * (away from the light). */
  GPoint offset = shadow_offset(die, shadow_reach(die));
  set_antialiased(ctx, die);
  graphics_context_set_fill_color(ctx, theme_color(THEME_TRAY_SHADOW));

  /* One fill of the outline. Face by face costs a fill per face, most
   * of it hidden under the die, and anti-aliasing leaves a faint seam
   * along every edge two faces share. */
  uint8_t loop[MAX_VERTS];
  int n = scene_outline(sc, loop);
  if (n > 0) {
    GPoint pts[MAX_VERTS];
    for (int k = 0; k < n; k++) {
      pts[k] = GPoint(sc->px[loop[k]].x + offset.x, sc->px[loop[k]].y + offset.y);
    }
    GPath path = {
      .num_points = (uint32_t)n,
      .points     = pts,
      .rotation   = 0,
      .offset     = { 0, 0 },
    };
    gpath_draw_filled(ctx, &path);
    return;
  }
  for (int f = 0; f < sc->model.n_faces; f++) {
    if (!(sc->visible & (1u << f))) continue;
    fill_face(ctx, sc, &sc->model.faces[f], offset);
  }
}

static void draw_die(GContext *ctx, const Die *die, const Scene *sc) {
  const Model *m = &sc->model;

  set_antialiased(ctx, die);

  /* Pass 1: fills. Remember each face's shade for the numeral pass. */
  uint8_t step[MAX_FACES];
  for (int f = 0; f < m->n_faces; f++) {
    if (!(sc->visible & (1u << f))) continue;
    const DFace *face = &m->faces[f];
    step[f] = (uint8_t)shade_step(die, face);
    graphics_context_set_fill_color(ctx,
      theme_color((ThemeRole)(THEME_DIE_FACE_0 + step[f])));
    fill_face(ctx, sc, face, GPoint(0, 0));
  }

  /* Pass 2: creases — edges whose twin (b -> a) is also visible. Each
   * is drawn once, from its lower-numbered end. */
  graphics_context_set_stroke_color(ctx, theme_color(THEME_DIE_EDGE));
  graphics_context_set_stroke_width(ctx, STROKE_CREASE);
  for (int a = 0; a < m->n_verts; a++) {
    for (int b = a + 1; b < m->n_verts; b++) {
      if ((sc->edge_out[a] & (1u << b)) && (sc->edge_out[b] & (1u << a))) {
        graphics_draw_line(ctx, sc->px[a], sc->px[b]);
      }
    }
  }

  /* Pass 3: silhouette — edges with no visible twin. */
  graphics_context_set_stroke_color(ctx, theme_color(THEME_DIE_OUTLINE));
  graphics_context_set_stroke_width(ctx, (FAST_MOVING && die->moving)
                                           ? STROKE_SILHOUETTE_MOVING
                                           : STROKE_SILHOUETTE);
  for (int a = 0; a < m->n_verts; a++) {
    for (int b = 0; b < m->n_verts; b++) {
      if ((sc->edge_out[a] & (1u << b)) && !(sc->edge_out[b] & (1u << a))) {
        graphics_draw_line(ctx, sc->px[a], sc->px[b]);
      }
    }
  }

  /* Pass 4: numerals. At rest, the face showing die->value gets the
   * heavy stroke in the die's ink. Every other face — and every face
   * while the die is moving, so a roll doesn't give away the result —
   * gets a small, thin numeral in whichever end of the ramp contrasts
   * most with that face's fill. */
  int32_t side_min_area2 = (int32_t)die->radius * die->radius * 90;
  for (int f = 0; f < m->n_faces; f++) {
    if (!(sc->visible & (1u << f))) continue;
    const DFace *face = &m->faces[f];
    int16_t label = face_label(die->type, die->value, face);
    bool underline = (label == 6 || label == 9);
    if (!die->moving && label == die->value) {
      graphics_context_set_stroke_color(ctx, theme_color(THEME_DIE_INK));
      graphics_context_set_stroke_width(ctx, STROKE_ACTIVE);
      draw_numeral(ctx, die, sc, face, label, GLYPH_FILL_ACTIVE,
                   STROKE_ACTIVE, false);
    } else if (sc->area2[f] > side_min_area2) {
      graphics_context_set_stroke_color(ctx, contrast_ink(step[f]));
      graphics_context_set_stroke_width(ctx, STROKE_SIDE);
      draw_numeral(ctx, die, sc, face, label, GLYPH_FILL_SIDE,
                   STROKE_SIDE, underline);
    }
  }
}

/* Static: three of these are too much for the app's stack. */
static Scene s_scenes[DICE3D_MAX_SET];

void dice3d_draw_set(GContext *ctx, const Die *const *dice, int n, GRect clip) {
  bool drawn[DICE3D_MAX_SET];
  if (n > DICE3D_MAX_SET) n = DICE3D_MAX_SET;
  for (int i = 0; i < n; i++) {
    drawn[i] = rect_touches(dice3d_bounds(dice[i]), clip);
    if (drawn[i]) scene_build(dice[i], &s_scenes[i]);
  }
  /* All shadows first so no shadow lands on another die. */
  for (int i = 0; i < n; i++) {
    if (drawn[i]) draw_shadow(ctx, dice[i], &s_scenes[i]);
  }
  for (int i = 0; i < n; i++) {
    if (drawn[i]) draw_die(ctx, dice[i], &s_scenes[i]);
  }
}
