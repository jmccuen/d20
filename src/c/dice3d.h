/*
 * dice3d.h — procedural 3D polyhedron renderer and the rotation helpers
 * the animation modules share.
 *
 *   DIE_HOUR        -> regular dodecahedron (D12), 20 vertices, 12 faces
 *   DIE_HOUR24      -> regular icosahedron (D20), 12 vertices, 20 faces;
 *                      faces relabelled so 20 faces can show 0..23
 *   DIE_TENS/ONES   -> pentagonal trapezohedron (D10), 12 vertices, 10 faces
 *
 * Rotations are DieMat (Q14, model -> camera). Camera space is x right,
 * y up, z toward the viewer. Angles are Pebble trig units
 * (TRIG_MAX_ANGLE = one turn). Axes are Q14 unit vectors.
 */

#pragma once

#include <pebble.h>
#include "die.h"

/* Orientation that shows `value` flat-on with its numeral upright. */
void dice3d_rest_pose(DieType type, int16_t value, DieMat *out);

/* out = Rot(axis, angle) * base. `out` may alias `base`. */
void dice3d_rotate(const int16_t axis[3], int32_t angle,
                   const DieMat *base, DieMat *out);

/* out = a * b. `out` may alias either input. */
void dice3d_compose(const DieMat *a, const DieMat *b, DieMat *out);

/* out = transpose(a) — the inverse rotation. `out` may alias `a`. */
void dice3d_transpose(const DieMat *a, DieMat *out);

/* Re-orthonormalises a matrix that has picked up rounding drift from
 * many successive rotations. */
void dice3d_orthonormalize(DieMat *m);

/* Finds the single rotation that carries `to` onto `from`:
 *   from == Rot(axis, angle) * to,  angle in [0, half a turn].
 * Animating the angle down to zero therefore rolls a die from the
 * orientation `from` into `to` along the shortest path. */
void dice3d_delta(const DieMat *from, const DieMat *to,
                  int16_t axis[3], int32_t *angle);

/* The felt of the tray, in the coordinates the dice are drawn in (round:
 * the circle inscribed in it). Shadows are kept on it. */
void dice3d_set_felt(GRect felt, bool round);

/* Everything a die can draw, shadow included, whichever way it is
 * turned: in the coordinates of its centre. */
GRect dice3d_bounds(const Die *die);

/* Draws the dice whose bounds touch `clip`: every shadow first, so no
 * shadow lands on another die, then the dice in the order given (a
 * later die draws over an earlier one). At most DICE3D_MAX_SET dice. */
#define DICE3D_MAX_SET 3
void dice3d_draw_set(GContext *ctx, const Die *const *dice, int n, GRect clip);
