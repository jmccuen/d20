"""
gen_icons.py — build the info-area sprites.

Writes into resources/:
  scene/heart_lg.png                 34x30 heart; the BPM is written inside
  scene/sky.png                      6 frames of 60x38: a cloud big enough
                                     to carry the temperature, dressed for
                                     the weather (clear, partly, cloudy,
                                     rain, snow, storm)
  scene/torch_lg.png                 4 frames of 32x58: torch with a big
                                     layered flame (full, half, embers, out);
                                     the battery number sits in its core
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
        if (x - 6.5) ** 2 + (y - 5.5) ** 2 < 4:   # highlight, clear of the number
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


TW, TH = 32, 58          # torch frame
CORE_Y = 22              # centre of the flame core (TORCH_CORE_Y in widgets.c)
PALE = rgb(0xFFFFAA)


def flame_mask(tip, base, half_w, cx=16.0, lean=2.0):
    """Teardrop: pointed tip at row `tip`, round belly, base at `base`.
    The tip leans right by `lean` px, like a flame in a draught."""
    h = base - tip

    def inside(x, y):
        t = (y - tip) / h
        if t < 0 or t > 1:
            return False
        if t < 0.72:
            w = half_w * math.sin(t / 0.72 * math.pi / 2) ** 0.85
        else:
            w = half_w * (1 - ((t - 0.72) / 0.28) ** 2 * 0.45)
        c = cx + lean * (1 - t) ** 2
        return abs(x - c) <= w
    return inside


def layered_flame(tip, base, half_w):
    im = Image.new("RGBA", (TW, TH), CLEAR)
    h = base - tip
    layers = [  # (tip shift, half-width scale, fill, edge)
        (0.00, 1.00, DORA, DRED),
        (0.18, 0.80, ORA, ORA),
        (0.34, 0.62, YEL, YEL),
        (0.46, 0.46, PALE, PALE),
    ]
    for shift, scale, fill, edge in layers:
        m = flame_mask(tip + h * shift, base - 1 - h * shift * 0.15,
                       half_w * scale, lean=2.0 * (1 - shift))
        im.alpha_composite(raster(TW, TH, m, fill, outline=edge))
    return im


def torch_lg():
    """4 frames of 32x58: full, half, embers, out. Big layered flame whose
    pale core (centred on CORE_Y) carries the battery number."""
    frames = []
    for state in range(4):
        f = Image.new("RGBA", (TW, TH), CLEAR)
        # Handle: a tapering wooden stick.
        for y in range(38, TH):
            t = (y - 38) / (TH - 38)
            half = 5 - 2 * t
            for x in range(TW):
                d = abs(x + 0.5 - 16)
                if d <= half:
                    edge = d > half - 1 or y == TH - 1
                    grain = DBROWN if (x * 3 + y) % 7 == 0 else BROWN
                    f.putpixel((x, y), K if edge else grain)
        # Iron cup with two rivets.
        for y in range(33, 39):
            half = 9 - (y - 33) * 0.6
            for x in range(TW):
                d = abs(x + 0.5 - 16)
                if d <= half:
                    edge = d > half - 1 or y in (33, 38)
                    f.putpixel((x, y), K if edge else (LGRAY if y == 34 else DGRAY))
        for x in (11, 20):
            f.putpixel((x, 36), LGRAY)
        if state == 0:
            f.alpha_composite(layered_flame(0, 35, 14.5))
        elif state == 1:
            f.alpha_composite(layered_flame(9, 35, 12.0))
        elif state == 2:
            f.alpha_composite(layered_flame(25, 35, 6.5))
        else:
            for k, (x, y) in enumerate(((16, 30), (17, 27), (17, 24), (16, 21), (15, 18), (16, 15))):
                f.putpixel((x, y), DGRAY if k < 4 else LGRAY)
                f.putpixel((x + 1, y), DGRAY if k < 3 else LGRAY)
        frames.append(f)
    sheet = Image.new("RGBA", (TW * 4, TH), CLEAR)
    for i, fr in enumerate(frames):
        sheet.alpha_composite(fr, (TW * i, 0))
    return sheet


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
    os.makedirs(os.path.join(RES, "scene"), exist_ok=True)
    for n in ("idle_1", "walk_1", "walk_2", "walk_3"):
        scale2(f"mage/{n}.png", f"scene/mage_{n}.png")
    scale2("camp/camp.png", "scene/camp.png")


if __name__ == "__main__":
    main()
