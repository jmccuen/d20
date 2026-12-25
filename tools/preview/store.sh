#!/usr/bin/env bash
# The store page's files for every watch: five GIFs and a banner each.
#
#   tools/preview/store.sh            # into output/store
#   tools/preview/store.sh some/dir
#
# output/store/<watch>/<watch>_1_parchment.gif      the face as installed
#                      <watch>_2_midnight_24h.gif   24-hour time on a D20
#                      <watch>_3_bloodmoon_d20.gif  12-hour time on a D20
#                      <watch>_4_frostfell.gif
#                      <watch>_5_plugins.gif        a complication on the banner,
#                                                   a D20 rolled on the phone
#                      <watch>_banner_720x320.png
# Each GIF is a roll of the D20 and then a day going by (preview.c,
# store_gifs). <watch> is time2, round2, time or timeround.
#
# Needs what run.sh needs.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
out="${1:-$here/../../output/store}"
for platform in emery gabbro basalt chalk; do
  RENDER=0 bash "$here/run.sh" store "$platform"
done
python "$here/store.py" "$out"
python "$here/banner.py" "$out"
