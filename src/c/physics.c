/*
 * physics.c — the tap throw.
 *
 * The throw is planned before a single frame is shown, then replayed.
 *
 *   1. Choose. Simulate random throws, positions only: dice launched
 *      from home, sliding with damping and rolling friction, bouncing off
 *      the tray walls and each other, until they stop. Use the first
 *      whose dice all travel a good distance and stop near enough to
 *      where they are to land (BEND_MAX_PCT), and in which no die has to
 *      be pushed far to keep clear of another (step 3); failing that in
 *      CANDIDATES tries, the best of the others that needs no such push,
 *      or the one pushed least. The time dice land at home. A die alone
 *      lands wherever its throw ends, so almost any throw will do. Integer
 *      maths and a private RNG make every run of a seed reproduce exactly.
 *
 *   2. Bend the path to the landing. Each die's leftover error (landing
 *      - stop) is blended in along its path in proportion to the distance
 *      travelled so far: it is invisible while the die moves, zero at
 *      launch and complete when the die stops — exactly on its landing.
 *      No end-of-throw pull back.
 *
 *   3. Keep apart. The dice that bounce off each other are the simulated
 *      ones. The ones on the screen are each on a bent path of their own,
 *      and are drawn larger than they fly as they set off and come home,
 *      so two that never touch in the simulation can cross on the screen,
 *      one straight through the other. What is shown is therefore the
 *      bent position plus a push: whenever two dice would be drawn closer
 *      than they may come in the simulation, both are moved apart along
 *      the line between them, each by its share of the path it has left,
 *      so that a die at rest is not moved at all. A die keeps its push,
 *      fading as the rest of its path runs out, and lands where it was
 *      going to. The push changes no faster than a die flies and is never
 *      longer than the path the die has left, so a die that cannot be
 *      kept clear (a minute die has no room to go round the hour die at
 *      rest) is let through and does not jump; the planner passes such
 *      throws over while it has others. Nothing more is simulated for
 *      this: the playback that was run once to learn D_end is what shows
 *      how far the dice get pushed.
 *
 *   4. Roll. Orientation comes from the displayed motion: every step the
 *      die turns about the axis perpendicular to its travel by
 *      distance / radius, like a die rolling on a table, plus a twist
 *      about the view axis that fades with speed. That accumulated
 *      rotation D(t) is computed once in planning, so we know where the
 *      die would end up, D_end * O_start. The rotation C that fixes it
 *      (D_end * C * O_start = rest pose of the target value) is blended
 *      in early, while the die is still moving fast:
 *
 *          O(t) = D(t) * Rot(c_axis, c_angle * s(t)) * O_start
 *
 *      with s going 0 -> 1 over the first part of the path. The die
 *      starts in exactly its current pose, ends exactly on its face, and
 *      when it stops moving it stops turning.
 *
 * All maths is integer. Positions are Q8 px.
 */

#include "physics.h"
#include "dice3d.h"
#include "paint.h"
#include <stdlib.h>

#define MAX_BODIES   3
#define STEP_MS      20
#define STEPS        110           /* sim horizon, 2.2 s */
#define TAIL_STEPS   3             /* hold after the last die stops */
#define POS_SCALE    256
#define CANDIDATES   32

/* Per-step velocity kept, /256 (air drag, mild), and rolling friction:
 * a constant deceleration in Q8 px/step^2, which is what makes a rolling
 * die slow evenly and then stop rather than creep. */
#define LIN_DAMP      254
#define FRICTION       20

/* Bounce: fraction of normal speed kept, /256. */
#define WALL_BOUNCE   205
#define DIE_BOUNCE    220

/* The speeds and distances below are for the Time 2's tray. A smaller
 * tray has them all cut down by s_scale_pct, so that a throw crosses it
 * the same number of times in the same time.
 *
 * Launch speed, Q8 px per step. The hour die is heavier: slower. With
 * wall and die losses a throw rolls for roughly 1-1.5 s. */
#define SPEED_MIN     (11 * POS_SCALE / 2)
#define SPEED_MAX     (10 * POS_SCALE)

/* Twist about the view axis at launch, trig units per step; it fades
 * in proportion to speed. */
#define TWIST_MAX     1800

/* Rolling looks right at a little more than true distance / radius. */
#define ROLL_GAIN_PCT 120

/* Fraction of a die's path over which the face correction is blended
 * in, percent. Early = hidden by fast motion. */
#define FIX_SPAN_PCT   55

/* Camera pull-back: in flight the dice are drawn and simulated at this
 * size, percent, which gives them room to cross the tray. They shrink
 * over the first FLIGHT_IN_PCT of their path and grow back over the
 * last FLIGHT_OUT_PCT, so they arrive home at full size. */
#define FLIGHT_SCALE_PCT 70
#define FLIGHT_IN_PCT     8
#define FLIGHT_OUT_PCT   35

/* A throw where a die travels less than this, px, is not a good one. Set
 * where a fair share of throws pass: a minute die's path is about 150 px
 * as often as not, and with the bar above that hardly any throw of three
 * dice passed, every candidate was simulated, and the throw used was the
 * least bad of them, short paths included. Lower, the shortest paths
 * that get used are longer. */
#define MIN_TRAVEL_HOUR    90
#define MIN_TRAVEL_MINUTE 110
/* A die alone in the tray: far enough that it cannot just go out to one
 * wall and come straight back. */
#define MIN_TRAVEL_ALONE  200

/* Variety. The throws that stop nearest home are a few shapes over and
 * over, mostly straight out and back. So a throw is good enough, and
 * used, once no die's path has to be bent by more than this share of its
 * length; and the first die's launch direction is fixed before the
 * search, to one of SECTORS slices of the circle and never the slice of
 * the throw before. */
#define BEND_MAX_PCT  30
#define SECTORS  8
/* How far from the middle of the tray a die may be thrown in at, percent
 * of the room it has. */
#define AIM_PCT  60

/* Dice are not spheres: their centres may come within this share of
 * their radii together before they touch, percent. The same for the dice
 * simulated (collide) and for the dice drawn (keep_apart). */
#define TOUCH_PCT  85
/* Times over the pairs keep_apart goes: parting one pair can close
 * another, or put a die against the wall. */
#define APART_PASSES  3
/* A throw in which a die has to be pushed further than this off its
 * path, px, is passed over while there are others to try: that die is
 * being held on the wrong side of another, most often of the hour die
 * come to rest, which a minute die has no room to go round. */
#define PUSH_MAX  16
/* When no try is used outright, this many of the best that were not good
 * on paper are played through as well, for one that needs no such push. */
#define SPARES  2

typedef struct {
  Die     *die;
  int16_t  home_x, home_y;     /* captured at throw time */
  int16_t  home_r, fly_r;      /* full and in-flight radius */

  /* Simulation (raw, unbent). */
  int32_t  px, py, vx, vy;     /* Q8 */
  int32_t  twist, speed0;
  bool     from_edge;          /* launched from the tray's wall, not from home */

  /* Plan results. */
  int32_t  end_x, end_y;       /* where the raw sim stops, Q8 */
  int32_t  travel;             /* total raw path length, Q8 */
  int16_t  land_x, land_y;     /* where the die comes to rest: home, or for a
                                * die alone wherever its throw ends */

  /* Playback. */
  int32_t  walked;             /* raw path length so far, Q8 */
  int32_t  shown_x, shown_y;   /* displayed position, Q8 */
  int32_t  off_x, off_y;       /* of that, the push other dice have given it, Q8 */
  DieMat   roll;               /* D(t) */
  DieMat   start;              /* O_start */
  int16_t  fix_axis[3];
  int32_t  fix_angle;
} Body;

static Body       s_bodies[MAX_BODIES];
static Die       *s_time_dice[MAX_BODIES];
static int        s_count = MAX_BODIES;   /* bodies in this throw: 3, or 1 */
static GRect      s_stage;
static GRect      s_tray;
static int32_t    s_scale_pct = 100;   /* the tray's size, percent of the Time 2's */
static int16_t    s_rim;           /* the tray's edge inside s_tray: crossed in flight, not rested on */
static bool       s_round;
static Animation *s_anim;
static int32_t    s_steps_done;
static int32_t    s_steps_total;   /* this throw's length, <= STEPS */
static int32_t    s_last_move;     /* set by try_seed: last step anything moved */
static uint32_t   s_rng;
static uint32_t   s_seed;
static bool       s_good;          /* set by try_seed: the throw is one to use */
static int32_t    s_pushed;        /* the furthest any die has been pushed in this playback, Q8 */
static bool       s_seeded;
static int8_t     s_sector = -1;        /* slice the first die is launched into */
static int8_t     s_last_sector = -1;   /* and the one the last throw used */

static const int16_t s_view_axis[3] = { 0, 0, 16384 };
static const DieMat  s_identity = { { 16384, 0, 0, 0, 16384, 0, 0, 0, 16384 } };

/* --- Helpers ------------------------------------------------------------ */

static int32_t rng(void) {
  s_rng = s_rng * 1103515245u + 12345u;
  return (int32_t)((s_rng >> 16) & 0x7FFF);
}

/* rng() gives 15 bits. A span wider than that takes two draws: one alone
 * would only ever reach the lower part of it, and for a launch direction
 * (0 .. TRIG_MAX_ANGLE) that was half the circle, every die thrown down
 * the screen. */
static int32_t rng_in(int32_t lo, int32_t hi) {
  uint32_t span = (uint32_t)(hi - lo) + 1;
  uint32_t r = (uint32_t)rng();
  if (span > 0x8000u) r = (r << 15) | (uint32_t)rng();
  return lo + (int32_t)(r % span);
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

static int32_t len_q8(int32_t dx, int32_t dy) {
  uint64_t sq = (uint64_t)((int64_t)dx * dx) + (uint64_t)((int64_t)dy * dy);
  int shift = 0;
  while (sq > 0xFFFFFFFFull) {
    sq >>= 2;
    shift++;
  }
  return isqrt32((uint32_t)sq) << shift;
}

/* Smoothstep on 0..1024. */
static int32_t smooth(int32_t u) {
  if (u <= 0) return 0;
  if (u >= 1024) return 1024;
  return (int32_t)((int64_t)u * u * (3 * 1024 - 2 * u) / (1024 * 1024));
}

/* --- Simulation --------------------------------------------------------- */

/* Where a die thrown in towards `dir` comes from: the point of the wall
 * straight behind (ax, ay), Q8, which it is thrown at. */
static void edge_start(const Body *b, int32_t dir, int32_t ax, int32_t ay,
                       int32_t *x, int32_t *y) {
  int32_t ux = cos_lookup(dir), uy = sin_lookup(dir);
  int32_t r = b->fly_r;
  if (s_round) {
    int32_t lim = (s_tray.size.w / 2 - r) * POS_SCALE;
    int32_t qx = ax - (s_tray.origin.x + s_tray.size.w / 2) * POS_SCALE;
    int32_t qy = ay - (s_tray.origin.y + s_tray.size.h / 2) * POS_SCALE;
    int32_t qu = (int32_t)(((int64_t)qx * ux + (int64_t)qy * uy) / TRIG_MAX_RATIO);
    int64_t disc = (int64_t)qu * qu + (int64_t)lim * lim
                 - (int64_t)qx * qx - (int64_t)qy * qy;
    int32_t t = qu + (disc > 0 ? isqrt32((uint32_t)disc) : 0);
    *x = ax - (int32_t)((int64_t)t * ux / TRIG_MAX_RATIO);
    *y = ay - (int32_t)((int64_t)t * uy / TRIG_MAX_RATIO);
    return;
  }
  /* How far back along the launch direction each pair of walls is. */
  int64_t tx = INT32_MAX, ty = INT32_MAX;
  if (ux > 0) tx = (int64_t)(ax - (s_tray.origin.x + r) * POS_SCALE) * TRIG_MAX_RATIO / ux;
  if (ux < 0) tx = (int64_t)((s_tray.origin.x + s_tray.size.w - r) * POS_SCALE - ax) * TRIG_MAX_RATIO / -ux;
  if (uy > 0) ty = (int64_t)(ay - (s_tray.origin.y + r) * POS_SCALE) * TRIG_MAX_RATIO / uy;
  if (uy < 0) ty = (int64_t)((s_tray.origin.y + s_tray.size.h - r) * POS_SCALE - ay) * TRIG_MAX_RATIO / -uy;
  int64_t t = tx < ty ? tx : ty;
  *x = ax - (int32_t)(t * ux / TRIG_MAX_RATIO);
  *y = ay - (int32_t)(t * uy / TRIG_MAX_RATIO);
}

/* What a die is thrown in at, Q8: anywhere in the middle part of the
 * tray. Thrown through the centre of a round tray it meets the far wall
 * square on and only ever runs back and forth along the one line. */
static void aim_point(const Body *b, int32_t *ax, int32_t *ay) {
  int32_t cx = (s_tray.origin.x + s_tray.size.w / 2) * POS_SCALE;
  int32_t cy = (s_tray.origin.y + s_tray.size.h / 2) * POS_SCALE;
  int32_t rx = (s_tray.size.w / 2 - b->fly_r) * POS_SCALE * AIM_PCT / 100;
  int32_t ry = (s_tray.size.h / 2 - b->fly_r) * POS_SCALE * AIM_PCT / 100;
  if (rx < 0) rx = 0;
  if (ry < 0) ry = 0;
  if (s_round) {
    int32_t a = rng_in(0, TRIG_MAX_ANGLE - 1);
    int32_t d = rng_in(0, rx);
    *ax = cx + (int32_t)((int64_t)cos_lookup(a) * d / TRIG_MAX_RATIO);
    *ay = cy + (int32_t)((int64_t)sin_lookup(a) * d / TRIG_MAX_RATIO);
    return;
  }
  *ax = cx + rng_in(-rx, rx);
  *ay = cy + rng_in(-ry, ry);
}

static void sim_reset(uint32_t seed) {
  s_rng = seed;
  for (int i = 0; i < s_count; i++) {
    Body *b = &s_bodies[i];
    b->px = b->home_x * POS_SCALE;
    b->py = b->home_y * POS_SCALE;
    int32_t dir   = rng_in(0, TRIG_MAX_ANGLE - 1);
    if (i == 0 && s_sector >= 0) {
      int32_t slice = TRIG_MAX_ANGLE / SECTORS;
      dir = s_sector * slice + dir % slice;
    }
    if (b->from_edge) {
      int32_t ax, ay;
      aim_point(b, &ax, &ay);
      edge_start(b, dir, ax, ay, &b->px, &b->py);
    }
    int32_t speed = rng_in(SPEED_MIN, SPEED_MAX) * s_scale_pct / 100;
    /* The big hour die is thrown a little more gently; a die alone in
     * the tray has the room for a full throw. */
    if (s_count > 1 && b->die->type != DIE_TENS && b->die->type != DIE_ONES) {
      speed = speed * 3 / 4;
    }
    b->vx = (int32_t)((int64_t)cos_lookup(dir) * speed / TRIG_MAX_RATIO);
    b->vy = (int32_t)((int64_t)sin_lookup(dir) * speed / TRIG_MAX_RATIO);
    b->speed0 = speed;
    b->twist = rng_in(-TWIST_MAX, TWIST_MAX);
  }
}

static void bounce_walls(Body *b) {
  int32_t r = b->fly_r;
  if (s_round) {
    int32_t cx = (s_tray.origin.x + s_tray.size.w / 2) * POS_SCALE;
    int32_t cy = (s_tray.origin.y + s_tray.size.h / 2) * POS_SCALE;
    int32_t lim = (s_tray.size.w / 2 - r) * POS_SCALE;
    int32_t dx = b->px - cx, dy = b->py - cy;
    int32_t d = len_q8(dx, dy);
    if (d > lim && d > 0) {
      /* Back inside, then reflect the outward part of the velocity. */
      b->px = cx + (int32_t)((int64_t)dx * lim / d);
      b->py = cy + (int32_t)((int64_t)dy * lim / d);
      int32_t nx = dx * 256 / d, ny = dy * 256 / d;     /* Q8 unit */
      int32_t vn = (b->vx * nx + b->vy * ny) / 256;
      if (vn > 0) {
        int32_t k = vn + vn * WALL_BOUNCE / 256;
        b->vx -= k * nx / 256;
        b->vy -= k * ny / 256;
      }
    }
    return;
  }
  int32_t min_x = (s_tray.origin.x + r) * POS_SCALE;
  int32_t max_x = (s_tray.origin.x + s_tray.size.w - r) * POS_SCALE;
  int32_t min_y = (s_tray.origin.y + r) * POS_SCALE;
  int32_t max_y = (s_tray.origin.y + s_tray.size.h - r) * POS_SCALE;
  if (b->px < min_x) { b->px = min_x; b->vx = -b->vx * WALL_BOUNCE / 256; }
  if (b->px > max_x) { b->px = max_x; b->vx = -b->vx * WALL_BOUNCE / 256; }
  if (b->py < min_y) { b->py = min_y; b->vy = -b->vy * WALL_BOUNCE / 256; }
  if (b->py > max_y) { b->py = max_y; b->vy = -b->vy * WALL_BOUNCE / 256; }
}

static void collide(Body *a, Body *b) {
  int32_t dx = (b->px - a->px) / POS_SCALE;
  int32_t dy = (b->py - a->py) / POS_SCALE;
  /* Dice are not spheres; let them overlap a little before they touch. */
  int32_t r_sum = (a->fly_r + b->fly_r) * TOUCH_PCT / 100;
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
  int32_t k = (vn + vn * DIE_BOUNCE / 256) / 2;   /* equal masses */
  int32_t ix = k * nx / 256, iy = k * ny / 256;
  a->vx += ix;  a->vy += iy;
  b->vx -= ix;  b->vy -= iy;
}

/* Keeps a displayed (bent) position inside the tray. Home is inside, so
 * this never moves the final frame. */
static void clamp_to_tray(const Body *b, int32_t *x, int32_t *y) {
  int32_t r = b->fly_r;
  if (s_round) {
    int32_t cx = (s_tray.origin.x + s_tray.size.w / 2) * POS_SCALE;
    int32_t cy = (s_tray.origin.y + s_tray.size.h / 2) * POS_SCALE;
    int32_t lim = (s_tray.size.w / 2 - r) * POS_SCALE;
    int32_t dx = *x - cx, dy = *y - cy;
    int32_t d = len_q8(dx, dy);
    if (d > lim && d > 0) {
      *x = cx + (int32_t)((int64_t)dx * lim / d);
      *y = cy + (int32_t)((int64_t)dy * lim / d);
    }
    return;
  }
  int32_t lo_x = (s_tray.origin.x + r) * POS_SCALE;
  int32_t hi_x = (s_tray.origin.x + s_tray.size.w - r) * POS_SCALE;
  int32_t lo_y = (s_tray.origin.y + r) * POS_SCALE;
  int32_t hi_y = (s_tray.origin.y + s_tray.size.h - r) * POS_SCALE;
  if (*x < lo_x) *x = lo_x;
  if (*x > hi_x) *x = hi_x;
  if (*y < lo_y) *y = lo_y;
  if (*y > hi_y) *y = hi_y;
}

/* One raw step. Returns nothing; positions/velocities update in place. */
static void sim_step(void) {
  for (int i = 0; i < s_count; i++) {
    Body *b = &s_bodies[i];
    b->px += b->vx;
    b->py += b->vy;
    bounce_walls(b);

    b->vx = b->vx * LIN_DAMP / 256;
    b->vy = b->vy * LIN_DAMP / 256;
    int32_t sp = len_q8(b->vx, b->vy);
    int32_t friction = FRICTION * s_scale_pct / 100;
    if (sp <= friction) {
      b->vx = 0;
      b->vy = 0;
    } else {
      b->vx -= b->vx * friction / sp;
      b->vy -= b->vy * friction / sp;
    }
  }
  for (int i = 0; i < s_count; i++) {
    for (int j = i + 1; j < s_count; j++) {
      collide(&s_bodies[i], &s_bodies[j]);
    }
  }
  /* A collision can push a die into a wall; put it back. */
  for (int i = 0; i < s_count; i++) bounce_walls(&s_bodies[i]);
}

/* --- Planning ----------------------------------------------------------- */

/* A die alone lands where its throw ends: the nearest place to that
 * where it fits in the tray at its full size, clear of the rim. */
static void land_alone(Body *b) {
  int32_t x = b->end_x / POS_SCALE, y = b->end_y / POS_SCALE, r = b->home_r + s_rim;
  int32_t cx = s_tray.origin.x + s_tray.size.w / 2, cy = s_tray.origin.y + s_tray.size.h / 2;
  if (s_round) {
    int32_t lim = s_tray.size.w / 2 - r;
    if (lim < 0) lim = 0;
    int32_t dx = x - cx, dy = y - cy;
    if (dx * dx + dy * dy > lim * lim) {
      /* Rounded up, so that the die is never left a pixel over. */
      int32_t d = isqrt32((uint32_t)(dx * dx + dy * dy)) + 1;
      x = cx + dx * lim / d;
      y = cy + dy * lim / d;
    }
  } else {
    /* Too big for the tray one way: the middle of it, that way. */
    int32_t rx = s_tray.size.w / 2 - r, ry = s_tray.size.h / 2 - r;
    if (rx < 0) rx = 0;
    if (ry < 0) ry = 0;
    if (x < cx - rx) x = cx - rx;
    if (x > cx + rx) x = cx + rx;
    if (y < cy - ry) y = cy - ry;
    if (y > cy + ry) y = cy + ry;
  }
  b->land_x = (int16_t)x;
  b->land_y = (int16_t)y;
}

/* Positions-only run of `seed`; fills end_x/end_y/travel for every die.
 * Returns a score, lower is better; throws where a die barely moves are
 * heavily penalised (but still scored, so there is always a best). */
static int32_t try_seed(uint32_t seed) {
  sim_reset(seed);
  int32_t lx[MAX_BODIES], ly[MAX_BODIES];
  for (int i = 0; i < s_count; i++) {
    s_bodies[i].travel = 0;
    lx[i] = s_bodies[i].px;
    ly[i] = s_bodies[i].py;
  }
  s_last_move = 0;
  for (int k = 0; k < STEPS; k++) {
    sim_step();
    bool live = false;
    for (int i = 0; i < s_count; i++) {
      Body *b = &s_bodies[i];
      int32_t d = len_q8(b->px - lx[i], b->py - ly[i]);
      if (d > 0) s_last_move = k + 1;
      if (d > 0 || b->vx != 0 || b->vy != 0) live = true;
      b->travel += d;
      lx[i] = b->px;
      ly[i] = b->py;
    }
    /* Nothing moved and nothing is moving: every later step is the same
     * as this one. Most throws stop well short of the horizon, and all
     * of this runs before the first frame of a flick is shown. */
    if (!live) break;
  }
  int32_t score = 0;
  s_good = true;
  for (int i = 0; i < s_count; i++) {
    Body *b = &s_bodies[i];
    b->end_x = b->px;
    b->end_y = b->py;
    if (s_count == 1) land_alone(b);
    int32_t min_travel = s_count == 1 ? MIN_TRAVEL_ALONE
                       : (b->die->type == DIE_TENS || b->die->type == DIE_ONES)
                       ? MIN_TRAVEL_MINUTE : MIN_TRAVEL_HOUR;
    min_travel = min_travel * s_scale_pct / 100;
    int32_t short_by = min_travel - b->travel / POS_SCALE;
    if (short_by > 0) {
      score += 4096 + short_by * 64;
      s_good = false;
    }
    /* Distance from the landing, weighted by how short the path is: the
     * same error is easier to hide along a long path. */
    int32_t err = len_q8(b->land_x * POS_SCALE - b->end_x,
                         b->land_y * POS_SCALE - b->end_y);
    score += (int32_t)((int64_t)err * 1024 / (b->travel / POS_SCALE + 1));
    if ((int64_t)err * 100 > (int64_t)b->travel * BEND_MAX_PCT) s_good = false;
  }
  return score;
}

/* 0..1024: how much of its path a die has behind it. */
static int32_t path_frac(const Body *b) {
  if (b->travel <= 0) return 1024;
  int32_t f = (int32_t)((int64_t)b->walked * 1024 / b->travel);
  return f > 1024 ? 1024 : f;
}

/* 0..1024: how far into flight size the die is. */
static int32_t flight_amount(const Body *b) {
  if (b->travel <= 0) return 0;
  int32_t f = (int32_t)((int64_t)b->walked * 1024 / b->travel);   /* 0..1024 */
  /* A die thrown in from the wall is in flight from its first frame. */
  int32_t in  = b->from_edge ? 1024 : smooth(f * 100 / FLIGHT_IN_PCT);
  int32_t out = smooth((1024 - f) * 100 / FLIGHT_OUT_PCT);
  return in < out ? in : out;
}

/* The radius a die is drawn at, where it is on its path. */
static int16_t drawn_radius(const Body *b) {
  return (int16_t)(b->home_r - ((b->home_r - b->fly_r) * flight_amount(b) + 512) / 1024);
}

/* Parts any two dice that would be drawn overlapping: (x, y) are where
 * the dice are about to be shown, Q8, and frac how far along each is. */
static void keep_apart(int32_t *x, int32_t *y, const int32_t *frac) {
  for (int pass = 0; pass < APART_PASSES; pass++) {
    bool moved = false;
    for (int i = 0; i < s_count; i++) {
      for (int j = i + 1; j < s_count; j++) {
        const Body *a = &s_bodies[i], *b = &s_bodies[j];
        int32_t touch = (drawn_radius(a) + drawn_radius(b)) * POS_SCALE * TOUCH_PCT / 100;
        int32_t dx = x[j] - x[i], dy = y[j] - y[i];
        int32_t d = len_q8(dx, dy);
        if (d >= touch) continue;
        /* Each gives way by the share of its path it has left: a die that
         * has come to rest is where it lands, and stays there. */
        int32_t wa = 1024 - frac[i], wb = 1024 - frac[j];
        if (wa + wb <= 0) continue;
        if (d == 0) { dx = 1; dy = 0; d = 1; }
        int32_t over = touch - d;
        int32_t ma = (int32_t)((int64_t)over * wa / (wa + wb));
        int32_t mb = over - ma;
        x[i] -= (int32_t)((int64_t)dx * ma / d);
        y[i] -= (int32_t)((int64_t)dy * ma / d);
        x[j] += (int32_t)((int64_t)dx * mb / d);
        y[j] += (int32_t)((int64_t)dy * mb / d);
        clamp_to_tray(a, &x[i], &y[i]);
        clamp_to_tray(b, &x[j], &y[j]);
        moved = true;
      }
    }
    if (!moved) break;
  }
}

/* Advances the raw sim one step and the bent, rolled playback with it. */
static void play_step(void) {
  int32_t old_x[MAX_BODIES], old_y[MAX_BODIES];
  for (int i = 0; i < s_count; i++) {
    old_x[i] = s_bodies[i].px;
    old_y[i] = s_bodies[i].py;
  }
  sim_step();
  int32_t x[MAX_BODIES], y[MAX_BODIES], bent_x[MAX_BODIES], bent_y[MAX_BODIES];
  int32_t was_x[MAX_BODIES], was_y[MAX_BODIES], frac[MAX_BODIES];
  for (int i = 0; i < s_count; i++) {
    Body *b = &s_bodies[i];
    int32_t was = path_frac(b);
    b->walked += len_q8(b->px - old_x[i], b->py - old_y[i]);
    frac[i] = path_frac(b);
    int32_t nx = b->px + (int32_t)((int64_t)(b->land_x * POS_SCALE - b->end_x) * frac[i] / 1024);
    int32_t ny = b->py + (int32_t)((int64_t)(b->land_y * POS_SCALE - b->end_y) * frac[i] / 1024);
    clamp_to_tray(b, &nx, &ny);
    bent_x[i] = nx;
    bent_y[i] = ny;
    /* The push it has had so far fades as its path runs out, and is gone
     * when it lands. */
    if (was < 1024) {
      b->off_x = (int32_t)((int64_t)b->off_x * (1024 - frac[i]) / (1024 - was));
      b->off_y = (int32_t)((int64_t)b->off_y * (1024 - frac[i]) / (1024 - was));
    } else {
      b->off_x = 0;
      b->off_y = 0;
    }
    x[i] = nx + b->off_x;
    y[i] = ny + b->off_y;
    clamp_to_tray(b, &x[i], &y[i]);
    was_x[i] = x[i];
    was_y[i] = y[i];
  }
  keep_apart(x, y, frac);
  int32_t step_max = SPEED_MAX * s_scale_pct / 100;
  for (int i = 0; i < s_count; i++) {
    Body *b = &s_bodies[i];
    /* A push changes by no more in a step than a die thrown its hardest
     * moves in one: a die let past another, or one whose push changes
     * sides, is seen to go and does not jump. */
    int32_t change = len_q8(x[i] - was_x[i], y[i] - was_y[i]);
    if (change > step_max) {
      x[i] = was_x[i] + (int32_t)((int64_t)(x[i] - was_x[i]) * step_max / change);
      y[i] = was_y[i] + (int32_t)((int64_t)(y[i] - was_y[i]) * step_max / change);
    }
    b->off_x = x[i] - bent_x[i];
    b->off_y = y[i] - bent_y[i];
    /* And it is never further off its path than the path it has left is
     * long: the push then runs out no faster than the die moves, and a
     * die held back to the last is let through and not snapped home. */
    int32_t push = len_q8(b->off_x, b->off_y);
    int32_t left = b->travel - b->walked;
    if (left < 0) left = 0;
    if (push > s_pushed) s_pushed = push;
    if (push > left) {
      b->off_x = (int32_t)((int64_t)b->off_x * left / push);
      b->off_y = (int32_t)((int64_t)b->off_y * left / push);
      x[i] = bent_x[i] + b->off_x;
      y[i] = bent_y[i] + b->off_y;
    }
    int32_t dx = x[i] - b->shown_x, dy = y[i] - b->shown_y;
    b->shown_x = x[i];
    b->shown_y = y[i];

    /* Roll with the displayed motion. Camera space has y up, so travel
     * is (dx, -dy) and the rolling axis is (dy, dx, 0). */
    int32_t d = len_q8(dx, dy);
    if (d > 0) {
      int16_t axis[3] = {
        (int16_t)((int64_t)dy * 16384 / d),
        (int16_t)((int64_t)dx * 16384 / d),
        0,
      };
      int32_t angle = (int32_t)((int64_t)d * TRIG_MAX_ANGLE * ROLL_GAIN_PCT
                                / (POS_SCALE * 628LL * b->fly_r));
      dice3d_rotate(axis, angle, &b->roll, &b->roll);

      int32_t tw = (int32_t)((int64_t)b->twist * len_q8(b->vx, b->vy)
                             / (b->speed0 > 0 ? b->speed0 : 1));
      if (tw != 0) dice3d_rotate(s_view_axis, tw, &b->roll, &b->roll);
      dice3d_orthonormalize(&b->roll);
    }
  }
}

static void play_reset(void) {
  sim_reset(s_seed);
  for (int i = 0; i < s_count; i++) {
    Body *b = &s_bodies[i];
    b->walked = 0;
    b->shown_x = b->px;
    b->shown_y = b->py;
    b->off_x = 0;
    b->off_y = 0;
    b->roll = s_identity;
  }
  s_pushed = 0;
}

/* Orientation for the current playback state. */
static void pose_now(Body *b, DieMat *out) {
  int32_t u = (b->travel > 0)
            ? (int32_t)((int64_t)b->walked * 1024 * 100 / ((int64_t)b->travel * FIX_SPAN_PCT))
            : 1024;
  DieMat fixed;
  dice3d_rotate(b->fix_axis, (int32_t)((int64_t)b->fix_angle * smooth(u) / 1024),
                &b->start, &fixed);
  dice3d_compose(&b->roll, &fixed, out);
}

/* Plays the throw try_seed(seed) has just measured from end to end,
 * unseen: leaves D_end in each die's roll and the furthest push in
 * s_pushed. */
static void dry_run(uint32_t seed) {
  s_seed = seed;
  s_steps_total = s_last_move + TAIL_STEPS;
  if (s_steps_total > STEPS) s_steps_total = STEPS;
  play_reset();
  for (int k = 0; k < s_steps_total; k++) play_step();
}

static void plan(void) {
  /* 1. Choose a throw: a new direction, then the first good one in it. */
  s_sector = (int8_t)(rand() % SECTORS);
  if (s_sector == s_last_sector) {
    s_sector = (int8_t)((s_sector + 1 + rand() % (SECTORS - 1)) % SECTORS);
  }
  s_last_sector = s_sector;

  /* The seeds are random, so the first good throw is a random one of
   * the good throws. The search runs before the first frame: a die alone
   * nearly always passes at once; three dice take a dozen tries or so
   * on the rectangular trays and more on the round ones, where about a
   * third of throws still go through every candidate. */
  int32_t push_max = PUSH_MAX * s_scale_pct / 100 * POS_SCALE;
  uint32_t spare_seed[SPARES] = { 0 };
  int32_t spare_score[SPARES] = { 0 };
  int spares = 0;
  uint32_t least_seed = 0;       /* of the throws played through, the one pushed least */
  int32_t least = INT32_MAX;
  bool found = false;
  for (int c = 0; c < CANDIDATES && !found; c++) {
    uint32_t seed = (uint32_t)rand() * 2654435761u + (uint32_t)c;
    int32_t score = try_seed(seed);
    if (s_good) {
      /* 2 to 4. Good on paper: played through, which is needed in any
       * case to learn D_end, and used unless a die has to be pushed far
       * off its path to keep clear of another. */
      dry_run(seed);
      found = s_pushed <= push_max;
      if (!found && s_pushed < least) {
        least = s_pushed;
        least_seed = seed;
      }
      continue;
    }
    /* Not good on paper: one of the spares, if it is among the best. */
    int at = spares;
    while (at > 0 && score < spare_score[at - 1]) at--;
    if (at >= SPARES) continue;
    if (spares < SPARES) spares++;
    for (int k = spares - 1; k > at; k--) {
      spare_seed[k] = spare_seed[k - 1];
      spare_score[k] = spare_score[k - 1];
    }
    spare_seed[at] = seed;
    spare_score[at] = score;
  }
  /* Nothing used outright: the spares, best first. try_seed leaves the
   * end, the travel and the landing of the seed it is given. */
  for (int k = 0; k < spares && !found; k++) {
    try_seed(spare_seed[k]);
    dry_run(spare_seed[k]);
    found = s_pushed <= push_max;
    if (!found && s_pushed < least) {
      least = s_pushed;
      least_seed = spare_seed[k];
    }
  }
  /* None of them either: the one pushed least, which may have to be
   * played through again to be the one in hand. */
  if (!found && s_seed != least_seed) {
    try_seed(least_seed);
    dry_run(least_seed);
  }
  /* Then solve for the correction that lands each die on its face. */
  for (int i = 0; i < s_count; i++) {
    Body *b = &s_bodies[i];
    DieMat target, roll_t, need;
    dice3d_rest_pose(b->die->type, b->die->value, &target);
    /* C = D_end^T * target * O_start^T */
    dice3d_transpose(&b->roll, &roll_t);
    dice3d_compose(&roll_t, &target, &need);
    DieMat start_t;
    dice3d_transpose(&b->start, &start_t);
    dice3d_compose(&need, &start_t, &need);
    dice3d_delta(&need, &s_identity, b->fix_axis, &b->fix_angle);
  }
  play_reset();
}

/* --- Animation hooks ---------------------------------------------------- */

static void apply_frame(void) {
  for (int i = 0; i < s_count; i++) {
    Body *b = &s_bodies[i];
    b->die->radius = drawn_radius(b);
    b->die->center.x = (int16_t)((b->shown_x + POS_SCALE / 2) / POS_SCALE);
    b->die->center.y = (int16_t)((b->shown_y + POS_SCALE / 2) / POS_SCALE);
    pose_now(b, &b->die->orient);
  }
}

static void anim_update(Animation *anim, AnimationProgress p) {
  (void)anim;
  int32_t target = (int32_t)((int64_t)p * s_steps_total / ANIMATION_NORMALIZED_MAX);
  if (target > s_steps_total) target = s_steps_total;
  while (s_steps_done < target) {
    play_step();
    s_steps_done++;
  }
  apply_frame();
  paint_mark(s_stage);
}

static void anim_teardown(Animation *anim) {
  (void)anim;
  for (int i = 0; i < s_count; i++) {
    Body *b = &s_bodies[i];
    b->die->center = GPoint(b->land_x, b->land_y);
    b->die->radius = b->home_r;
    die_set_value(b->die, b->die->value);
  }
  s_anim = NULL;
  paint_mark(s_stage);
}

static const AnimationImplementation s_impl = {
  .setup    = NULL,
  .update   = anim_update,
  .teardown = anim_teardown,
};

/* --- Public API --------------------------------------------------------- */

void physics_init(GRect stage, Die *hour, Die *tens, Die *ones,
                  GRect tray_bounds, int16_t rim, bool round_tray) {
  s_stage       = stage;
  s_tray        = tray_bounds;
  /* Against the trays these were tuned in: 188 x 108, and 140 across. */
  s_scale_pct   = round_tray ? tray_bounds.size.w * 100 / 140
                : (tray_bounds.size.w + tray_bounds.size.h) * 100 / (188 + 108);
  if (s_scale_pct > 100) s_scale_pct = 100;
  s_rim         = rim;
  s_round       = round_tray;
  s_time_dice[0] = hour;
  s_time_dice[1] = tens;
  s_time_dice[2] = ones;
  s_count = MAX_BODIES;
  for (int i = 0; i < MAX_BODIES; i++) {
    s_bodies[i] = (Body){ .die = s_time_dice[i] };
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

/* Throws the first `count` bodies' dice; they settle on `values`. */
static void start_throw(Die **dice, const int16_t *values, int count, bool from_edge) {
  /* An earlier throw is torn down with its own body count. */
  if (s_anim) animation_unschedule(s_anim);
  s_anim = NULL;

  s_count = count;
  for (int i = 0; i < s_count; i++) {
    Body *b = &s_bodies[i];
    b->die = dice[i];
    /* Home is wherever the die rests now: face.c may have re-created
     * the hour die (12h <-> 24h) since init. */
    b->home_x = b->die->center.x;
    b->home_y = b->die->center.y;
    b->home_r = b->die->radius;
    b->land_x = b->home_x;
    b->land_y = b->home_y;
    b->fly_r  = (int16_t)(b->home_r * FLIGHT_SCALE_PCT / 100);
    b->from_edge = from_edge;
    b->start = b->die->orient;
    b->die->value  = values[i];
    b->die->moving = true;
  }
  plan();
  s_steps_done = 0;
  /* The dice are where the throw starts before the first frame: one
   * thrown in from the wall is never seen lying at home first. */
  apply_frame();

  Animation *anim = animation_create();
  if (!anim) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "physics: animation_create failed");
    for (int i = 0; i < s_count; i++) {
      s_bodies[i].die->center = GPoint(s_bodies[i].land_x, s_bodies[i].land_y);
      die_set_value(s_bodies[i].die, values[i]);
    }
    paint_mark(s_stage);
    return;
  }
  animation_set_implementation(anim, &s_impl);
  animation_set_duration(anim, s_steps_total * STEP_MS);
  animation_set_curve(anim, AnimationCurveLinear);
  s_anim = anim;
  animation_schedule(anim);
}

void physics_throw(int16_t hour_value, int16_t tens_value, int16_t ones_value) {
  int16_t values[MAX_BODIES] = { hour_value, tens_value, ones_value };
  start_throw(s_time_dice, values, MAX_BODIES, false);
}

void physics_throw_one(Die *die, int16_t value, bool from_edge) {
  start_throw(&die, &value, 1, from_edge);
}

bool physics_is_active(void) {
  return s_anim != NULL;
}

void physics_cancel(void) {
  /* Unscheduling runs the teardown, which settles the dice at home. */
  if (s_anim) animation_unschedule(s_anim);
  s_anim = NULL;
}
