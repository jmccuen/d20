#!/usr/bin/env bash
# Checks that repainting only what changed (src/c/paint.c) leaves the
# screen exactly as repainting everything would.
#
# Builds the preview twice, as it is and with PAINT_ALWAYS_FULL, runs the
# `soak` scenario in both (every kind of change, in a shuffled order), and
# compares every frame pixel for pixel. A difference is a stale pixel: a
# change that marked too small a rectangle, or none. The first few are
# saved as PNG pairs in tools/preview/build/<platform>/verify/.
#
# Then the `transitions` scenario: a roll cut across by a low battery, by
# sleep or by the timeline quick view must end in the same picture as
# going straight to that state (`transitions_ref`).
#
# Needs what run.sh needs.
#
#   tools/preview/verify.sh            # emery
#   tools/preview/verify.sh gabbro 400 # the round face, 400 events
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"
platform="${1:-emery}"
events="${2:-160}"
build="$here/build/$platform"
mkdir -p "$build"

python "$here/gen_res.py" "$root" "$build" "$platform"

CC="${CC:-python -m ziglang cc}"
srcs=$(ls "$root"/src/c/*.c | grep -v '/main\.c$')
case "$platform" in
  gabbro) plat="-DPBL_PLATFORM_GABBRO -DPBL_ROUND -DPBL_DISPLAY_WIDTH=260 -DPBL_DISPLAY_HEIGHT=260" ;;
  basalt) plat="-DPBL_PLATFORM_BASALT -DPBL_DISPLAY_WIDTH=144 -DPBL_DISPLAY_HEIGHT=168" ;;
  chalk)  plat="-DPBL_PLATFORM_CHALK -DPBL_ROUND -DPBL_DISPLAY_WIDTH=180 -DPBL_DISPLAY_HEIGHT=180" ;;
  emery)  plat="-DPBL_PLATFORM_EMERY" ;;
  *)      echo "unknown platform: $platform" >&2; exit 1 ;;
esac
for mode in partial full; do
  full=0; [ "$mode" = full ] && full=1
  $CC $plat -DPAINT_ALWAYS_FULL=$full -std=c11 -O1 -Wall -Wextra -Wno-unused-parameter \
    -Wno-unused-function -Wno-missing-field-initializers \
    -I"$build" -I"$here" -I"$root/src/c" \
    -o "$build/verify_$mode.exe" "$here/preview.c" "$here/mock.c" $srcs
  "$build/verify_$mode.exe" "$build/verify_$mode.log" soak "$events" 2>/dev/null
done

rm -rf "$build/verify"
status=0
python "$here/verify.py" "$build/verify_partial.log" "$build/verify_full.log" "$root" "$build/verify" || status=1

"$build/verify_partial.exe" "$build/transitions.log" transitions 2>/dev/null
"$build/verify_partial.exe" "$build/transitions_ref.log" transitions_ref 2>/dev/null
python "$here/verify.py" "$build/transitions.log" "$build/transitions_ref.log" "$root" "$build/verify/transitions" || status=1
exit $status
