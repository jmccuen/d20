/*
 * die.h — single die abstraction.
 *
 * A die is a position, a size, a face value and an orientation. The
 * orientation is a 3x3 rotation matrix (model space -> camera space) in
 * Q14 fixed point. At rest it is the "rest pose" for the die's value:
 * that face flat-on to the camera with its numeral upright. tumble.c and
 * physics.c overwrite it every frame while they animate the die, and
 * set `moving` so the renderer knows no face is the settled one yet.
 *
 * Always change the value through die_set_value() (or let an animation
 * do it) so value and orientation stay in step.
 */

#pragma once

#include <pebble.h>

typedef enum {
  DIE_HOUR,   /* 1..12; rendered as a D12 dodecahedron           */
  DIE_HOUR24, /* 0..23; rendered as a D20 icosahedron (relabelled) */
  DIE_D20,    /* 1..20; a plain D20 (12-hour hours, or a free roll) */
  DIE_TENS,   /* 0..5;  rendered as a D10 trapezohedron           */
  DIE_ONES,   /* 0..9;  rendered as a D10 trapezohedron           */
} DieType;

/* Row-major rotation matrix, 16384 = 1.0. */
typedef struct {
  int16_t m[9];
} DieMat;

typedef struct {
  GPoint   center;     /* layer-local coordinates */
  int16_t  radius;     /* circumradius in px */
  int16_t  value;      /* face value shown when settled */
  DieType  type;
  bool     moving;     /* true while an animation drives `orient` */
  DieMat   orient;
} Die;

void die_init(Die *die, DieType type, GPoint center, int16_t radius,
              int16_t value);

/* Snap to `value`: rest pose, not moving. */
void die_set_value(Die *die, int16_t value);

/* The rectangle a die and its shadow stay inside while it turns in
 * place: what to repaint when it changes. Layer-local coordinates. */
GRect die_bounds(const Die *die);

/* Draws the dice that touch `clip`, shadows under all of them, a later
 * die over an earlier one. */
void dice_draw(GContext *ctx, const Die *const *dice, int n, GRect clip);
