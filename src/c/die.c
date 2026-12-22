/*
 * die.c — die state helpers and the single entry point for die rendering.
 *
 * Settled and moving dice both render through dice3d.c; a settled die is
 * simply one whose orientation is its value's rest pose.
 */

#include "die.h"
#include "dice3d.h"

void die_init(Die *die, DieType type, GPoint center, int16_t radius,
              int16_t value) {
  die->center = center;
  die->radius = radius;
  die->type   = type;
  die_set_value(die, value);
}

void die_set_value(Die *die, int16_t value) {
  die->value  = value;
  die->moving = false;
  dice3d_rest_pose(die->type, value, &die->orient);
}

GRect die_bounds(const Die *die) {
  return dice3d_bounds(die);
}

void dice_draw(GContext *ctx, const Die *const *dice, int n, GRect clip) {
  dice3d_draw_set(ctx, dice, n, clip);
}
