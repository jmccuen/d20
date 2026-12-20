"""
gen_icons.py — build the info-area sprites.

Writes into resources/:
  scene/heart_lg.png                 34x30 heart; the BPM is written inside
  scene/sky.png                      6 frames of 60x38: a cloud big enough
                                     to carry the temperature, dressed for
                                     the weather (clear, partly, cloudy,
                                     rain, snow, storm)
  scene/torch_lg.png                 4 frames of 28x48 (the torch, 2x)
  scene/sign.png                     48x36 signpost; steps are painted on it
  scene/mage_*.png, scene/camp.png   the original mage and camp art,
                                     scaled 2x (nearest neighbour)

Icons are rasterised from simple shapes: a pixel is inside or outside,
inside pixels touching the outside get the outline colour. Every colour
is one of Pebble's 64, so nothing is lost in conversion.

Run: `python tools/gen_icons.py` from the repo root.
"""

import math
import os
from PIL import Image

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
RES = os.path.join(ROOT, "resources")

K = (0, 0, 0, 255)
W = (255, 255, 255, 255)
CLEAR = (0, 0, 0, 0)


def rgb(h):
    return ((h >> 16) & 255, (h >> 8) & 255, h & 255, 255)


RED, DRED, PINK = rgb(0xFF0000), rgb(0xAA0000), rgb(0xFFAAAA)
YEL, ORA, DORA = rgb(0xFFFF00), rgb(0xFFAA00), rgb(0xFF5500)
LGRAY, GRAY, DGRAY = rgb(0xAAAAAA), rgb(0xAAAAAA), rgb(0x555555)
BLUE, LBLUE = rgb(0x0055FF), rgb(0x55AAFF)
BROWN, DBROWN = rgb(0xAA5500), rgb(0x550000)


def raster(w, h, inside, fill, outline=K, shade=None):
    """inside(x, y) -> bool on pixel centres. shade(x, y) -> colour or
    None overrides the fill for interior pixels."""
    im = Image.new("RGBA", (w, h), CLEAR)
    mask = [[inside(x + 0.5, y + 0.5) for x in range(w)] for y in range(h)]
    for y in range(h):
        for x in range(w):
            if not mask[y][x]:
                continue
            edge = any(
                not (0 <= x + dx < w and 0 <= y + dy < h and mask[y + dy][x + dx])
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))
            c = outline if edge else (shade(x, y) if shade else None) or fill
            im.putpixel((x, y), c)
    return im


def paste(dst, src, x, y):
    dst.alpha_composite(src, (x, y))


# --- Torch --------------------------------------------------------------

def flame(h, w=8):
    """Teardrop flame of height h whose base sits on the bottom row."""
    cx = 7

    def inside(x, y):
        t = (y - (16 - h)) / h            # 0 at tip, 1 at base
        if t < 0 or t > 1:
            return False
        half = (w / 2) * math.sin(min(1.0, t * 1.15) * math.pi / 2) ** 0.8
        if t > 0.8:
            half *= 1 - (t - 0.8) * 1.5
        return abs(x - cx) <= half + 0.3

    def shade(x, y):
        t = (y - (16 - h)) / h
        if abs(x - cx) <= 1.2 and t > 0.55:
            return W
        if abs(x - cx) <= 2.3 and t > 0.3:
            return YEL
        return None
    return raster(14, 16, inside, ORA, outline=DORA, shade=shade)


def torch_frames():
    """The torch at 1x, 4 frames of 14x24 (full, half, embers, out);
    shipped at 2x by torch_lg()."""
    frames = []
    for state in range(4):
        f = Image.new("RGBA", (14, 24), CLEAR)
        # handle
        for y in range(14, 24):
            for x in range(5, 9):
                edge = x in (5, 8) or y == 23
                f.putpixel((x, y), K if edge else (BROWN if (y + x) % 5 else DBROWN))
        # cup
        for x in range(3, 11):
            f.putpixel((x, 12), K)
            f.putpixel((x, 13), K if x in (3, 10) else DGRAY)
        if state == 0:
            f.alpha_composite(flame(14, 9), (0, -4))
        elif state == 1:
            f.alpha_composite(flame(9, 7), (0, -4))
        elif state == 2:
            for x, y in ((6, 11), (7, 10), (8, 11), (5, 11), (9, 11)):
                f.putpixel((x, y), DORA if x in (5, 9) else ORA)
            f.putpixel((7, 11), YEL)
        else:
            for x, y in ((7, 9), (8, 7), (7, 5)):
                f.putpixel((x, y), DGRAY)
        frames.append(f)
    sheet = Image.new("RGBA", (14 * 4, 24), CLEAR)
    for i, fr in enumerate(frames):
        sheet.alpha_composite(fr, (14 * i, 0))
    return sheet


# --- Scene-sized pieces ---------------------------------------------------

TAN, LTAN, DTAN = rgb(0xFFAA55), rgb(0xFFFFAA), rgb(0xAA5500)
CREAM = rgb(0xFFFFFF)


def heart_lg(w=34, h=30):
    sx, sy = w / 16, h / 14

    def inside(x, y):
        x, y = x / sx, y / sy
        if (x - 4.6) ** 2 + (y - 4.6) ** 2 <= 4.3 ** 2:
            return True
        if (x - 11.4) ** 2 + (y - 4.6) ** 2 <= 4.3 ** 2:
            return True
        if y < 5.2 or y > 13.8:
            return False
        return abs(x - 8) <= 7.6 * (13.8 - y) / 8.6

    def shade(x, y):
        if (x - 9) ** 2 + (y - 8) ** 2 < 9:
            return PINK
        if y > 17 and x > 19 and (x - 17) + (y - 15) > 8:
            return DRED
        return None
    return raster(w, h, inside, RED, shade=shade)


SKY_W, SKY_H = 60, 38


def big_cloud_inside(ox=0, oy=0, sx=1.0):
    # A flat-bottomed body (where the number goes) with three puffs on top.
    puffs = [(15, 13, 8), (30, 9, 10), (45, 13, 8)]

    def inside(x, y):
        x, y = (x - ox - 30) / sx + 30, y - oy
        if 5 <= x <= 55 and 13 <= y <= 29:
            # rounded ends
            if x < 11:
                return (x - 11) ** 2 + (y - 21) ** 2 <= 8.2 ** 2
            if x > 49:
                return (x - 49) ** 2 + (y - 21) ** 2 <= 8.2 ** 2
            return True
        return any((x - cx) ** 2 + (y - cy) ** 2 <= r * r for cx, cy, r in puffs)
    return inside


def big_cloud(fill=W, shadow=LGRAY, ox=0, oy=0, sx=1.0):
    return raster(SKY_W, SKY_H, big_cloud_inside(ox, oy, sx), fill,
                  shade=lambda x, y: shadow if y >= oy + 27 else None)


def big_sun(cx, cy, r, rays=True):
    im = Image.new("RGBA", (SKY_W, SKY_H), CLEAR)
    if rays:
        for k in range(12):
            a = k * math.pi / 6
            for t in range(int(r + 2), int(r + 6)):
                x, y = cx + math.cos(a) * t, cy + math.sin(a) * t
                if 0 <= x < SKY_W and 0 <= y < SKY_H:
                    im.putpixel((int(x), int(y)), ORA)
    im.alpha_composite(raster(SKY_W, SKY_H,
        lambda x, y: (x - cx) ** 2 + (y - cy) ** 2 <= r * r, YEL, outline=DORA,
        shade=lambda x, y: W if (x - cx + r / 2.5) ** 2 + (y - cy + r / 2.5) ** 2 < r / 1.5 else None))
    return im


def sky_frames():
    frames = []
    f = big_sun(17, 14, 9)                                  # clear: big sun,
    f.alpha_composite(big_cloud(oy=4, ox=7, sx=0.78))       # small wisp
    frames.append(f)
    f = big_sun(46, 9, 7)                                   # partly
    f.alpha_composite(big_cloud(oy=1))
    frames.append(f)
    f = big_cloud(fill=LGRAY, shadow=DGRAY, ox=8, oy=-3, sx=0.7)   # cloudy
    f.alpha_composite(big_cloud(oy=1))
    frames.append(f)
    f = big_cloud(oy=-1)                                    # rain
    for x, y in ((12, 31), (22, 33), (32, 31), (42, 33), (50, 31)):
        for d in range(4):
            if y + d < SKY_H:
                f.putpixel((x - d // 2, y + d), BLUE)
                if x - d // 2 + 1 < SKY_W:
                    f.putpixel((x - d // 2 + 1, y + d), LBLUE)
    frames.append(f)
    f = big_cloud(oy=-1)                                    # snow
    for x, y in ((13, 33), (26, 35), (38, 33), (50, 35)):
        for d in range(-2, 3):
            for px, py in ((x + d, y), (x, y + d), (x + d, y + d), (x + d, y - d)):
                if 0 <= py < SKY_H:
                    f.putpixel((px, py), BLUE if abs(d) == 2 else LBLUE)
    frames.append(f)
    f = big_cloud(fill=LGRAY, shadow=DGRAY, oy=-1)          # storm
    bolt = [(30, 29), (29, 30), (28, 31), (27, 32), (28, 32), (29, 32), (30, 32),
            (29, 33), (28, 34), (27, 35), (26, 36)]
    for x, y in bolt:
        for dx in (0, 1):
            f.putpixel((x + dx, y), YEL)
        f.putpixel((x - 1, y), DORA)
    frames.append(f)
    sheet = Image.new("RGBA", (SKY_W * len(frames), SKY_H), CLEAR)
    for i, fr in enumerate(frames):
        sheet.alpha_composite(fr, (SKY_W * i, 0))
    return sheet


def torch_lg():
    t = torch_frames()
    return t.resize((t.width * 2, t.height * 2), Image.NEAREST)


def sign(w=48, h=36):
    """Wooden signpost: a board (rows 0..20) on a post down to the ground."""
    f = Image.new("RGBA", (w, h), CLEAR)
    cx = w // 2
    for y in range(18, h):
        for x in range(cx - 2, cx + 2):
            edge = x in (cx - 2, cx + 1) or y == h - 1
            f.putpixel((x, y), K if edge else (DTAN if y % 4 else DBROWN))

    def inside(x, y):
        return 1 <= x <= w - 1 and 1 <= y <= 21
    board = raster(w, h, inside, LTAN,
                   shade=lambda x, y: (TAN if y >= 19 else None))
    f.alpha_composite(board)
    # nail heads
    for x in (4, w - 5):
        f.putpixel((x, 4), DTAN)
        f.putpixel((x, 18), DTAN)
    return f


def scale2(src, dst):
    im = Image.open(os.path.join(RES, src)).convert("RGBA")
    im = im.resize((im.width * 2, im.height * 2), Image.NEAREST)
    im.save(os.path.join(RES, dst))
    print(f"  resources/{dst}  {im.width}x{im.height}")


def save(im, rel):
    path = os.path.join(RES, rel)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    im.save(path)
    print(f"  resources/{rel}  {im.width}x{im.height}")


def main():
    save(heart_lg(), "scene/heart_lg.png")
    save(sky_frames(), "scene/sky.png")
    save(torch_lg(), "scene/torch_lg.png")
    save(sign(), "scene/sign.png")
    os.makedirs(os.path.join(RES, "scene"), exist_ok=True)
    for n in ("idle_1", "walk_1", "walk_2", "walk_3"):
        scale2(f"mage/{n}.png", f"scene/mage_{n}.png")
    scale2("camp/camp.png", "scene/camp.png")


if __name__ == "__main__":
    main()
