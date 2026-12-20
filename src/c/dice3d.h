/*
 * dice3d.h — procedural 3D polyhedron renderer and the rotation helpers
 * the animation modules share.
 *
 *   DIE_HOUR        -> regular dodecahedron (D12), 20 vertices, 12 faces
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

/* Finds the single rotation that carries `to` onto `from`:
 *   from == Rot(axis, angle) * to,  angle in [0, half a turn].
 * Animating the angle down to zero therefore rolls a die from the
 * orientation `from` into `to` along the shortest path. */
void dice3d_delta(const DieMat *from, const DieMat *to,
                  int16_t axis[3], int32_t *angle);

void dice3d_draw_shadow(GContext *ctx, const Die *die);
void dice3d_draw(GContext *ctx, const Die *die);
