/*
 * tumble.c — Pebble Animation glue for the clock-driven die rolls.
 *
 * At start we solve for the one rotation that carries the target rest
 * pose onto the die's current orientation (dice3d_delta). The animation
 * then plays that angle down to zero:
 *
 *   orient(p) = Rot(axis, angle * (1 - p)) * target_pose
 *
 * p = 0 reproduces the starting orientation exactly and p = 1 is the
 * rest pose exactly, and every frame is computed fresh from the target,
 * so nothing accumulates and nothing has to snap at the end.
 *
 * Animations are auto-destroyed when they stop (Pebble default), so
 * teardown is the canonical settle point.
 */

#include "tumble.h"
#include "dice3d.h"

#define DUR_ROLL_MS   1400
#define DUR_QUICK_MS  700
#define DUR_SHAKE_MS  260

static void tumble_update(Animation *anim, const AnimationProgress p) {
  TumbleHandle *h = (TumbleHandle *)animation_get_context(anim);
  if (!h || !h->die || !h->layer) return;

  int32_t remaining = ANIMATION_NORMALIZED_MAX - p;
  int32_t angle = (int32_t)((int64_t)h->angle * remaining
                            / ANIMATION_NORMALIZED_MAX);
  dice3d_rotate(h->axis, angle, &h->target_pose, &h->die->orient);
  h->die->moving = true;
  layer_mark_dirty(h->layer);
}

static void tumble_teardown(Animation *anim) {
  TumbleHandle *h = (TumbleHandle *)animation_get_context(anim);
  if (!h || !h->die) return;
  die_set_value(h->die, h->target_value);
  h->anim = NULL;
  if (h->layer) layer_mark_dirty(h->layer);
}

static const AnimationImplementation s_impl = {
  .setup    = NULL,
  .update   = tumble_update,
  .teardown = tumble_teardown,
};

void tumble_init(TumbleHandle *h, Die *die, Layer *layer) {
  h->die          = die;
  h->layer        = layer;
  h->target_value = die->value;
  h->anim         = NULL;
}

void tumble_cancel(TumbleHandle *h) {
  if (h->anim) {
    /* Unscheduling runs teardown, which settles the die and clears
     * h->anim. */
    animation_unschedule(h->anim);
    h->anim = NULL;
  }
}

void tumble_start(TumbleHandle *h, TumbleKind kind, int16_t target_value) {
  Die *die = h->die;

  /* Start from wherever the die is right now — mid-roll included — so a
   * retarget never jumps. Grab the orientation before cancelling,
   * because cancelling settles the die. */
  DieMat from = die->orient;
  tumble_cancel(h);

  h->target_value = target_value;
  dice3d_rest_pose(die->type, target_value, &h->target_pose);
  dice3d_delta(&from, &h->target_pose, h->axis, &h->angle);
  if (kind == TUMBLE_QUICK) h->angle += TRIG_MAX_ANGLE;
  if (kind == TUMBLE_ROLL)  h->angle += 2 * TRIG_MAX_ANGLE;

  Animation *anim = animation_create();
  if (!anim) {
    die_set_value(die, target_value);
    layer_mark_dirty(h->layer);
    return;
  }

  /* The die shows its new value from here on; `moving` keeps the
   * renderer from treating any face as settled until teardown. */
  die->value  = target_value;
  die->orient = from;
  die->moving = true;

  animation_set_implementation(anim, &s_impl);
  animation_set_handlers(anim, (AnimationHandlers){
    .started = NULL,
    .stopped = NULL,
  }, h);
  animation_set_duration(anim,
    (kind == TUMBLE_ROLL) ? DUR_ROLL_MS :
    (kind == TUMBLE_QUICK) ? DUR_QUICK_MS : DUR_SHAKE_MS);
  animation_set_curve(anim, AnimationCurveEaseInOut);

  h->anim = anim;
  animation_schedule(anim);
}
