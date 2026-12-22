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

python "$here/gen_res.py" "$root" "$build"

CC="${CC:-python -m ziglang cc}"
srcs=$(ls "$root"/src/c/*.c | grep -v '/main\.c$')
case "$platform" in
  gabbro) plat="-DPBL_ROUND -DPBL_DISPLAY_WIDTH=260 -DPBL_DISPLAY_HEIGHT=260" ;;
  *)      plat="" ;;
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
python "$here/verify.py" "$build/verify_partial.log" "$build/verify_full.log" "$root" "$build/verify"
