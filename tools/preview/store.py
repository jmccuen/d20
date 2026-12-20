"""
store.py — package `run.sh store` frames into store-page assets.

  SCALE=1 tools/preview/run.sh store emery
  SCALE=1 tools/preview/run.sh store gabbro
  python tools/preview/store.py output/store

Frames named <asset>_<NNN>.png become <platform>/<label>_<asset>.gif (33 ms per
frame, looping; identical neighbours merge into one long frame) or, for a
single frame, <platform>/<asset>.png. Everything stays at the screen's
native size, as store screenshots must be; round frames keep the circular
mask. Also writes a 2x contact sheet per platform for a quick look.
"""

import collections
import os
import re
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
BUILD = os.path.join(HERE, "build")


# File-name prefix per platform, so a Round 2 file can't be dropped into
# the Time 2 slot by mistake.
LABEL = {"emery": "time2", "gabbro": "round2"}


def main(out):
    for platform in ("emery", "gabbro"):
        src = os.path.join(BUILD, platform, "store")
        if not os.path.isdir(src):
            print(f"skip {platform}: run `SCALE=1 tools/preview/run.sh store {platform}` first")
            continue
        groups = collections.defaultdict(list)
        for f in sorted(os.listdir(src)):
            m = re.match(r"(.+)_(\d{3})\.png$", f)
            if m:
                groups[m.group(1)].append(os.path.join(src, f))
        dst = os.path.join(out, LABEL[platform])
        os.makedirs(dst, exist_ok=True)
        stills = []
        for asset, files in sorted(groups.items()):
            frames = [Image.open(f).convert("RGB") for f in files]
            if len(frames) == 1:
                name = f"{LABEL[platform]}_{asset}.png"
                frames[0].save(os.path.join(dst, name))
                stills.append(frames[0])
                print(f"  {LABEL[platform]}/{name}")
            else:
                name = f"{LABEL[platform]}_{asset}.gif"
                frames[0].save(os.path.join(dst, name), save_all=True,
                               append_images=frames[1:], duration=33, loop=0,
                               optimize=False, disposal=1)
                print(f"  {LABEL[platform]}/{name}  {len(frames)} frames")
        if stills:
            w, h = stills[0].size
            sheet = Image.new("RGB", (w * len(stills), h), "white")
            for i, im in enumerate(stills):
                sheet.paste(im, (i * w, 0))
            sheet.resize((sheet.width * 2, sheet.height * 2), Image.NEAREST).save(
                os.path.join(dst, "_sheet_2x.png"))


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "..", "output", "store"))
