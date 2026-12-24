/*
 * platform.h — what differs between the watches the face is built for.
 *
 *   emery   Time 2              200 x 228
 *   gabbro  Round 2             260 x 260, round
 *   basalt  Time, Time Steel    144 x 168
 *   chalk   Time Round          180 x 180, round
 */

#pragma once

#include <pebble.h>

/* SMALL_SCREEN: the scene is drawn with the smaller art of
 * resources/small, its numbers a size down.
 * HAS_HEART: the watch has a heart rate sensor. Without one there is no
 * heart in the scene and no setting for it.
 * HAS_FIRST_CAMP: the scene has room for the camp left this morning, with
 * last night's sleep in its smoke. */
#if defined(PBL_PLATFORM_BASALT) || defined(PBL_PLATFORM_CHALK)
#define SMALL_SCREEN   1
#define HAS_HEART      0
#define HAS_FIRST_CAMP 0
#else
#define SMALL_SCREEN   0
#define HAS_HEART      1
#define HAS_FIRST_CAMP 1
#endif
