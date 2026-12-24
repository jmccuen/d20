"""
store.py — the store page's GIFs, from the preview's `store` scenario.

  tools/preview/store.sh              # everything, into output/store
  python tools/preview/store.py output/store   # this step alone

Reads tools/preview/build/<platform>/store.log (`RENDER=0 run.sh store
<platform>` writes it) and renders it itself: frames named
<asset>_<NNN> become <watch>/<watch>_<asset>.gif, 33 ms a frame, looping,
with a run of identical frames kept as one long frame. Everything is at
the screen's own size, as store screenshots must be; a round screen
keeps its circle on a dark square.
"""

import collections
import os
import re
import sys

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
BUILD = os.path.join(HERE, "build")
sys.path.insert(0, HERE)
from render import render   # noqa: E402

# Folder and file-name prefix per platform, so a Round 2 file can't be
# dropped into the Time 2 slot by mistake.
WATCHES = (("emery", "time2"), ("gabbro", "round2"),
           ("basalt", "time"), ("chalk", "timeround"))

AROUND = (40, 40, 40)   # outside a round screen


def pebble_palette():
    """The watch's 64 colours and the dark surround: every frame is exactly
    these, so one palette serves the whole GIF."""
    levels = (0, 85, 170, 255)
    cols = [(r, g, b) for r in levels for g in levels for b in levels] + [AROUND]
    pal = Image.new("P", (1, 1))
    pal.putpalette([v for c in cols for v in c] + [0] * (768 - 3 * len(cols)))
    return pal


def write_gif(path, frames):
    """frames: P images. Identical neighbours are merged into one frame
    that is shown for as long as they were."""
    kept, durations = [], []
    for f in frames:
        if kept and f.tobytes() == kept[-1].tobytes():
            durations[-1] += 33
        else:
            kept.append(f)
            durations.append(33)
    kept[0].save(path, save_all=True, append_images=kept[1:], duration=durations,
                 loop=0, optimize=False, disposal=1)
    return len(kept), sum(durations)


def main(out):
    pal = pebble_palette()
    for platform, watch in WATCHES:
        log = os.path.join(BUILD, platform, "store.log")
        if not os.path.exists(log):
            print(f"skip {platform}: run `RENDER=0 tools/preview/run.sh store {platform}` first")
            continue
        groups = collections.OrderedDict()
        mask = None
        for name, im, (w, h, is_round) in render(log, ROOT):
            m = re.match(r"(.+)_(\d{3})$", name)
            if not m:
                continue
            im = im.convert("RGB")
            if is_round:
                if mask is None:
                    mask = Image.new("L", (w, h), 0)
                    ImageDraw.Draw(mask).ellipse([0, 0, w - 1, h - 1], fill=255)
                bg = Image.new("RGB", (w, h), AROUND)
                bg.paste(im, (0, 0), mask)
                im = bg
            groups.setdefault(m.group(1), []).append(
                im.quantize(palette=pal, dither=Image.Dither.NONE))
        dst = os.path.join(out, watch)
        os.makedirs(dst, exist_ok=True)
        for asset, frames in groups.items():
            name = f"{watch}_{asset}.gif"
            path = os.path.join(dst, name)
            n, ms = write_gif(path, frames)
            print(f"  {watch}/{name}  {ms / 1000:.1f} s, {n} frames, {os.path.getsize(path) // 1024} KB")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "output", "store"))
