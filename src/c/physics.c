/*
 * physics.c — the tap throw.
 *
 * Fixed-timestep simulation (STEP_MS) advanced from the animation's
 * elapsed time, so the motion is the same whatever frame rate the
 * animation service happens to deliver.
 *
 * Two phases per die:
 *
 *   free   Position integrates velocity, with damping, wall bounces and
 *          die-die collisions. Orientation integrates a ROLL: each step
 *          the die turns about the axis perpendicular to its travel (in
 *          the tray plane) by distance / radius — what a die rolling
 *          across a table does — plus a little spin about the view axis
 *          that decays away. Orientation is built up step by step here,
 *          so a bounce visibly changes the tumble.
 *
 *   settle From settle_start_ms the die is pulled home and turned onto
 *          its target face. At the first settle frame we capture where
 *          it is and solve for the single rotation that takes its
 *          current orientation to the target rest pose; the rest of the
 *          window eases that angle to zero and the position to home.
 *          Every settle frame is computed afresh from the target, so the
 *          die lands exactly on its face with no snap.
 *
 * Settle windows are staggered — ones, then tens, then the hour die —
 * so the heavy die lands last.
 *
 * All math is integer. Positions are Q8 px (POS_SCALE).
 */

#include "physics.h"
#include "dice3d.h"
#include <stdlib.h>

#define MAX_BODIES   3
#define STEP_MS      20
#define POS_SCALE    256

/* Total length of the throw, and each die's settle window. */
#define DURATION_MS  1500
#define SETTLE_MS    560
static const int16_t s_settle_start_ms[MAX_BODIES] = {
  880,   /* hour — lands last */
  620,   /* tens */
  500,   /* ones — lands first */
};

/* Per-step damping, /256. */
#define LIN_DAMP     240
#define SPIN_DAMP    235

/* Fraction of speed kept after hitting a wall, /256. */
#define WALL_BOUNCE  200

/* Throw speed range, Q8 px per step. */
#define SPEED_MIN    (5 * POS_SCALE)
#define SPEED_MAX    (9 * POS_SCALE)

/* Initial twirl about the view axis, trig units per step. */
#define SPIN_MAX     2200

/* Rolling looks right at slightly more than true distance / radius. */
#define ROLL_GAIN_PCT 115

typedef struct {
  Die     *die;
  int16_t  home_x, home_y;
  int32_t  px, py;        /* Q8 px */
  int32_t  vx, vy;        /* Q8 px per step, screen axes (y down) */
  int32_t  spin;          /* trig units per step about view axis */

  bool     settling;
  int32_t  from_x, from_y;
  DieMat   target_pose;
  int16_t  axis[3];
  int32_t  angle;
} Body;

static Body       s_bodies[MAX_BODIES];
static Layer     *s_stage_layer;
static GRect      s_tray;
static Animation *s_anim;
static int32_t    s_steps_done;
static bool       s_seeded;

static const int16_t s_view_axis[3] = { 0, 0, 16384 };

/* --- Helpers ------------------------------------------------------------ */

static int32_t rand_in(int32_t lo, int32_t hi) {
  return lo + (rand() % (hi - lo + 1));
}

static int32_t isqrt32(uint32_t n) {
  if (n == 0) return 0;
  uint32_t x = n;
  uint32_t y = (x + 1u) >> 1;
  while (y < x) {
    x = y;
    y = (x + n / x) >> 1;
  }
  return (int32_t)x;
}

/* Ease-out cubic on 0..1024. */
static int32_t ease_out(int32_t u) {
  int32_t inv = 1024 - u;
  return 1024 - (int32_t)((int64_t)inv * inv * inv / (1024 * 1024));
}

/* --- Free phase --------------------------------------------------------- */

static void roll_body(Body *b) {
  Die *d = b->die;
  int32_t speed = isqrt32((uint32_t)(b->vx * b->vx + b->vy * b->vy));

  if (speed > 0) {
    /* Camera space has y up, so travel is (vx, -vy). The rolling axis
     * is view_axis x travel = (vy, vx, 0), normalised to Q14. */
    int16_t axis[3] = {
      (int16_t)((int64_t)b->vy * 16384 / speed),
      (int16_t)((int64_t)b->vx * 16384 / speed),
      0,
    };
    /* angle = distance / radius radians -> trig units. */
    int32_t angle = (int32_t)((int64_t)speed * TRIG_MAX_ANGLE * ROLL_GAIN_PCT
                              / (POS_SCALE * 628LL * d->radius));
    dice3d_rotate(axis, angle, &d->orient, &d->orient);
  }
  if (b->spin != 0) {
    dice3d_rotate(s_view_axis, b->spin, &d->orient, &d->orient);
  }
}

static void move_body(Body *b) {
  b->px += b->vx;
  b->py += b->vy;

  int16_t r = b->die->radius;
  int32_t min_x = (s_tray.origin.x + r) * POS_SCALE;
  int32_t max_x = (s_tray.origin.x + s_tray.size.w - r) * POS_SCALE;
  int32_t min_y = (s_tray.origin.y + r) * POS_SCALE;
  int32_t max_y = (s_tray.origin.y + s_tray.size.h - r) * POS_SCALE;
  if (b->px < min_x) { b->px = min_x; b->vx = -b->vx * WALL_BOUNCE / 256; }
  if (b->px > max_x) { b->px = max_x; b->vx = -b->vx * WALL_BOUNCE / 256; }
  if (b->py < min_y) { b->py = min_y; b->vy = -b->vy * WALL_BOUNCE / 256; }
  if (b->py > max_y) { b->py = max_y; b->vy = -b->vy * WALL_BOUNCE / 256; }

  b->vx = b->vx * LIN_DAMP / 256;
  b->vy = b->vy * LIN_DAMP / 256;
  b->spin = b->spin * SPIN_DAMP / 256;
}

static void collide(Body *a, Body *b) {
  int32_t dx = (b->px - a->px) / POS_SCALE;
  int32_t dy = (b->py - a->py) / POS_SCALE;
  /* Dice are not spheres; let them overlap a little before they touch. */
  int32_t r_sum = (a->die->radius + b->die->radius) * 85 / 100;
  int32_t dist_sq = dx * dx + dy * dy;
  if (dist_sq >= r_sum * r_sum) return;

  int32_t dist = isqrt32((uint32_t)dist_sq);
  int32_t nx, ny;   /* Q8 unit normal, a -> b */
  if (dist == 0) { nx = 256; ny = 0; dist = 1; }
  else { nx = dx * 256 / dist; ny = dy * 256 / dist; }

  int32_t overlap = r_sum - dist;
  a->px -= overlap * nx / 2;  a->py -= overlap * ny / 2;
  b->px += overlap * nx / 2;  b->py += overlap * ny / 2;

  int32_t vn = ((b->vx - a->vx) * nx + (b->vy - a->vy) * ny) / 256;
  if (vn >= 0) return;
  int32_t ix = vn * nx / 256, iy = vn * ny / 256;
  a->vx += ix;  a->vy += iy;
  b->vx -= ix;  b->vy -= iy;

  /* A knock adds a little twirl. */
  a->spin += (rand() & 1) ? 600 : -600;
  b->spin += (rand() & 1) ? 600 : -600;
}

static void step_once(void) {
  for (int i = 0; i < MAX_BODIES; i++) {
    if (!s_bodies[i].settling) move_body(&s_bodies[i]);
  }
  for (int i = 0; i < MAX_BODIES; i++) {
    for (int j = i + 1; j < MAX_BODIES; j++) {
      if (!s_bodies[i].settling && !s_bodies[j].settling) {
        collide(&s_bodies[i], &s_bodies[j]);
      }
    }
  }
  for (int i = 0; i < MAX_BODIES; i++) {
    if (!s_bodies[i].settling) roll_body(&s_bodies[i]);
  }
}

/* --- Settle phase ------------------------------------------------------- */

static void begin_settle(Body *b) {
  b->settling = true;
  b->from_x = b->px;
  b->from_y = b->py;
  dice3d_rest_pose(b->die->type, b->die->value, &b->target_pose);
  dice3d_delta(&b->die->orient, &b->target_pose, b->axis, &b->angle);
}

static void apply_settle(Body *b, int32_t t_ms, int32_t start_ms) {
  int32_t u = (t_ms - start_ms) * 1024 / SETTLE_MS;
  if (u > 1024) u = 1024;
  int32_t e = ease_out(u);

  int32_t hx = b->home_x * POS_SCALE, hy = b->home_y * POS_SCALE;
  b->px = b->from_x + (hx - b->from_x) * e / 1024;
  b->py = b->from_y + (hy - b->from_y) * e / 1024;

  int32_t angle = (int32_t)((int64_t)b->angle * (1024 - e) / 1024);
  dice3d_rotate(b->axis, angle, &b->target_pose, &b->die->orient);
}

/* --- Animation hooks ---------------------------------------------------- */

static void anim_update(Animation *anim, AnimationProgress p) {
  (void)anim;
  int32_t t_ms = (int32_t)((int64_t)p * DURATION_MS / ANIMATION_NORMALIZED_MAX);

  /* Advance the free simulation up to now, stopping each die's free
   * phase at its settle start. */
  int32_t target_steps = t_ms / STEP_MS;
  while (s_steps_done < target_steps) {
    int32_t step_t = (s_steps_done + 1) * STEP_MS;
    for (int i = 0; i < MAX_BODIES; i++) {
      if (!s_bodies[i].settling && step_t > s_settle_start_ms[i]) {
        begin_settle(&s_bodies[i]);
      }
    }
    step_once();
    s_steps_done++;
  }

  for (int i = 0; i < MAX_BODIES; i++) {
    Body *b = &s_bodies[i];
    if (b->settling) apply_settle(b, t_ms, s_settle_start_ms[i]);
    b->die->center.x = (int16_t)((b->px + POS_SCALE / 2) / POS_SCALE);
    b->die->center.y = (int16_t)((b->py + POS_SCALE / 2) / POS_SCALE);
  }

  layer_mark_dirty(s_stage_layer);
}

static void anim_teardown(Animation *anim) {
  (void)anim;
  for (int i = 0; i < MAX_BODIES; i++) {
    Body *b = &s_bodies[i];
    b->die->center = GPoint(b->home_x, b->home_y);
    die_set_value(b->die, b->die->value);
  }
  s_anim = NULL;
  layer_mark_dirty(s_stage_layer);
}

static const AnimationImplementation s_impl = {
  .setup    = NULL,
  .update   = anim_update,
  .teardown = anim_teardown,
};

/* --- Public API --------------------------------------------------------- */

void physics_init(Layer *stage_layer, Die *hour, Die *tens, Die *ones,
                  GRect tray_bounds) {
  s_stage_layer = stage_layer;
  s_tray        = tray_bounds;
  Die *dice[MAX_BODIES] = { hour, tens, ones };
  for (int i = 0; i < MAX_BODIES; i++) {
    s_bodies[i] = (Body){
      .die    = dice[i],
      .home_x = dice[i]->center.x,
      .home_y = dice[i]->center.y,
    };
  }
  if (!s_seeded) {
    srand((unsigned)time(NULL));
    s_seeded = true;
  }
  s_anim = NULL;
}

void physics_deinit(void) {
  if (s_anim) {
    animation_unschedule(s_anim);
    s_anim = NULL;
  }
}

void physics_throw(int16_t hour_value, int16_t tens_value, int16_t ones_value) {
  if (s_anim) animation_unschedule(s_anim);

  int16_t values[MAX_BODIES] = { hour_value, tens_value, ones_value };
  for (int i = 0; i < MAX_BODIES; i++) {
    Body *b = &s_bodies[i];
    b->die->value  = values[i];
    b->die->moving = true;
    b->die->center = GPoint(b->home_x, b->home_y);
    b->px = b->home_x * POS_SCALE;
    b->py = b->home_y * POS_SCALE;

    /* Random direction from a random angle; the hour die is heavier
     * and gets thrown a little slower. */
    int32_t dir   = rand() % TRIG_MAX_ANGLE;
    int32_t speed = rand_in(SPEED_MIN, SPEED_MAX);
    if (b->die->type == DIE_HOUR) speed = speed * 3 / 4;
    b->vx = (int32_t)((int64_t)cos_lookup(dir) * speed / TRIG_MAX_RATIO);
    b->vy = (int32_t)((int64_t)sin_lookup(dir) * speed / TRIG_MAX_RATIO);
    b->spin = rand_in(-SPIN_MAX, SPIN_MAX);
    b->settling = false;
  }
  s_steps_done = 0;

  Animation *anim = animation_create();
  if (!anim) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "physics_throw: animation_create failed");
    for (int i = 0; i < MAX_BODIES; i++) {
      die_set_value(s_bodies[i].die, values[i]);
    }
    layer_mark_dirty(s_stage_layer);
    return;
  }
  animation_set_implementation(anim, &s_impl);
  animation_set_duration(anim, DURATION_MS);
  animation_set_curve(anim, AnimationCurveLinear);
  s_anim = anim;
  animation_schedule(anim);
}

bool physics_is_active(void) {
  return s_anim != NULL;
}
