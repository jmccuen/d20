#!/usr/bin/env bash
# Host-side preview of the watchface — no Pebble SDK or emulator needed.
#
# Compiles src/c against a mock pebble.h that logs every draw call, runs a
# scenario, and renders the log to PNGs (plus anim.gif for animations)
# with Pillow. Fonts and anti-aliasing are approximations; geometry,
# colours, sprites, layout and animation timing are the real code paths.
#
# Needs: python with Pillow, and a C compiler. Uses `cc` if set, else
# zig via `pip install ziglang`.
#
#   tools/preview/run.sh            # static: themes, dice styles, all hour values
#   tools/preview/run.sh throw      # tap throw, frame by frame
#   tools/preview/run.sh tick       # 10:59 -> 11:00 roll-over
#   tools/preview/run.sh throw24    # throw with the 24-hour D20
#   tools/preview/run.sh layouts    # the scene with each optional part turned off
#   tools/preview/run.sh plugins    # a complication on the banner, a D20 rolled on the phone
#   tools/preview/run.sh static gabbro   # same, on the round Pebble Round 2
#   tools/preview/run.sh gallery    # a still of every theme and adventurer
#   tools/preview/store.sh          # the store page's GIFs and banners, every watch
#   CFLAGS=-DFAST_MOVING=0 tools/preview/run.sh throw   # with a compile-time switch
#
# Output: tools/preview/build/<platform>/<scenario>/
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"
scenario="${1:-static}"
platform="${2:-emery}"    # emery (200x228), gabbro (260x260 round), basalt (144x168), chalk (180x180 round)
build="$here/build/$platform"
mkdir -p "$build"

python "$here/gen_res.py" "$root" "$build" "$platform"

CC="${CC:-python -m ziglang cc}"
# main.c is replaced by preview.c's driver.
srcs=$(ls "$root"/src/c/*.c | grep -v '/main\.c$')
case "$platform" in
  gabbro) plat="-DPBL_PLATFORM_GABBRO -DPBL_ROUND -DPBL_DISPLAY_WIDTH=260 -DPBL_DISPLAY_HEIGHT=260" ;;
  basalt) plat="-DPBL_PLATFORM_BASALT -DPBL_DISPLAY_WIDTH=144 -DPBL_DISPLAY_HEIGHT=168" ;;
  chalk)  plat="-DPBL_PLATFORM_CHALK -DPBL_ROUND -DPBL_DISPLAY_WIDTH=180 -DPBL_DISPLAY_HEIGHT=180" ;;
  emery)  plat="-DPBL_PLATFORM_EMERY" ;;
  *)      echo "unknown platform: $platform" >&2; exit 1 ;;
esac
$CC $plat ${CFLAGS:-} -std=c11 -O1 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function \
  -Wno-missing-field-initializers \
  -I"$build" -I"$here" -I"$root/src/c" \
  -o "$build/preview.exe" "$here/preview.c" "$here/mock.c" $srcs

rm -rf "$build/$scenario"   # no stale frames from a longer earlier run
"$build/preview.exe" "$build/$scenario.log" "$scenario" 2>/dev/null
# RENDER=0: the draw log only, for a script that renders it itself.
if [ "${RENDER:-1}" != 0 ]; then
  python "$here/render.py" "$build/$scenario.log" "$build/$scenario" "$root" "${SCALE:-2}"
fi
