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
#
# Output: tools/preview/build/<scenario>/
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../.." && pwd)"
scenario="${1:-static}"
build="$here/build"
mkdir -p "$build"

python "$here/gen_res.py" "$root" "$build"

CC="${CC:-python -m ziglang cc}"
# main.c is replaced by preview.c's driver.
srcs=$(ls "$root"/src/c/*.c | grep -v '/main\.c$')
$CC -std=c11 -O1 -Wall -Wextra -Wno-unused-parameter -Wno-unused-function \
  -Wno-missing-field-initializers \
  -I"$build" -I"$here" -I"$root/src/c" \
  -o "$build/preview.exe" "$here/preview.c" "$here/mock.c" $srcs

"$build/preview.exe" "$build/$scenario.log" "$scenario" 2>/dev/null
python "$here/render.py" "$build/$scenario.log" "$build/$scenario" "$root" 2
