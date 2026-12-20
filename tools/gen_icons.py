"""
gen_icons.py — build the info-area sprites.

Writes into resources/:
  scene/heart.png                    28x25 heart for the banner; the BPM is
                                     written inside
  scene/sky.png                      6 frames of 60x38: a cloud big enough
                                     to carry the temperature, dressed for
                                     the weather (clear, partly, cloudy,
                                     rain, snow, storm)
  scene/torch.png                    5 frames of 26x46: the torch the
                                     adventurer carries, one flame per 20%
                                     of battery; the number sits in its core
  scene/campfire.png                 36x40 campfire; last night's sleep is
                                     written in the flame
  scene/mage_*.png                   the original mage art, scaled 2x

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


def heart_lg(w, h):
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
        if (x - w * 0.16) ** 2 + (y - h * 0.16) ** 2 < 1.5:   # highlight, clear of the number
            return PINK
        if y > h * 0.57 and x > w * 0.56 and (x - w / 2) + (y - h / 2) > w * 0.24:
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


PALE = rgb(0xFFFFAA)
WHITE_HOT = rgb(0xFFFFFF)


def flame_mask(tip, base, half_w, cx, lean=2.0):
    """Teardrop: pointed tip at row `tip`, round belly, base at `base`.
    The tip leans right by `lean` px, like a flame in a draught."""
    h = base - tip

    def inside(x, y):
        t = (y - tip) / h
        if t < 0 or t > 1:
            return False
        if t < 0.66:
            w = half_w * math.sin(t / 0.66 * math.pi / 2) ** 0.8
        else:
            w = half_w * (1 - ((t - 0.66) / 0.34) ** 2 * 0.40)
        c = cx + lean * (1 - t) ** 2
        return abs(x - c) <= w
    return inside


def layered_flame(w, h, tip, base, half_w, layers, cx, lean=2.0):
    """layers: (tip shift, half-width scale, fill, edge), outermost first."""
    im = Image.new("RGBA", (w, h), CLEAR)
    fh = base - tip
    for shift, scale, fill, edge in layers:
        m = flame_mask(tip + fh * shift, base - fh * shift * 0.12,
                       half_w * scale, cx, lean=lean * (1 - shift))
        im.alpha_composite(raster(w, h, m, fill, outline=edge))
    return im


# The torch the adventurer carries: one look per 20% of battery, each
# with a flame body big enough to carry the number.
TW, TH = 26, 46
TORCH_BASE = 31          # flame base row; the cup starts just under it
TORCH_STATES = [  # (tip, half width, layers, sparks, smoke)
    (0,  12.5, [(0, 1, DORA, DRED), (0.14, .84, ORA, ORA), (0.28, .70, YEL, YEL),
                (0.40, .58, WHITE_HOT, PALE)], True, False),          # 80-100
    (3,  12.0, [(0, 1, DORA, DRED), (0.16, .82, ORA, ORA), (0.32, .66, YEL, YEL)],
     False, False),                                                    # 60-79
    (7,  11.5, [(0, 1, DORA, DRED), (0.20, .80, ORA, ORA)], False, False),  # 40-59
    (11, 11.0, [(0, 1, RED, DRED), (0.30, .74, DORA, DORA)], False, True),  # 20-39
    (15, 10.5, [(0, 1, DRED, K), (0.45, .55, RED, RED)], False, True),      # 0-19
]


def torch_frames():
    frames = []
    for tip, hw, layers, sparks, smoke in TORCH_STATES:
        f = Image.new("RGBA", (TW, TH), CLEAR)
        cx = TW / 2
        # Handle: a tapering wooden stick.
        for y in range(TORCH_BASE + 5, TH):
            t = (y - TORCH_BASE - 5) / (TH - TORCH_BASE - 5)
            half = 3.2 - 1.2 * t
            for x in range(TW):
                d = abs(x + 0.5 - cx)
                if d <= half:
                    edge = d > half - 1 or y == TH - 1
                    grain = DBROWN if (x * 3 + y) % 7 == 0 else BROWN
                    f.putpixel((x, y), K if edge else grain)
        # Iron cup.
        for y in range(TORCH_BASE - 1, TORCH_BASE + 5):
            half = 7 - (y - TORCH_BASE + 1) * 0.6
            for x in range(TW):
                d = abs(x + 0.5 - cx)
                if d <= half:
                    edge = d > half - 1 or y in (TORCH_BASE - 1, TORCH_BASE + 4)
                    f.putpixel((x, y), K if edge else (LGRAY if y == TORCH_BASE else DGRAY))
        f.alpha_composite(layered_flame(TW, TH, tip, TORCH_BASE + 1, hw, layers, cx))
        if sparks:
            for x, y in ((3, 6), (22, 2), (20, 9)):
                f.putpixel((x, y), YEL)
        if smoke:
            for k, (x, y) in enumerate(((15, tip - 2), (16, tip - 4), (16, tip - 6),
                                        (15, tip - 8), (14, tip - 10))):
                if y >= 0:
                    f.putpixel((x, y), DGRAY if k < 3 else LGRAY)
        frames.append(f)
    sheet = Image.new("RGBA", (TW * len(frames), TH), CLEAR)
    for i, fr in enumerate(frames):
        sheet.alpha_composite(fr, (TW * i, 0))
    return sheet


# Campfire: crossed logs on a ring of stones, a wide flame with a pale
# belly that carries last night's sleep.
CW, CH = 36, 40
STONE, LSTONE = rgb(0x555555), rgb(0xAAAAAA)


def campfire():
    f = Image.new("RGBA", (CW, CH), CLEAR)
    # Side tongues behind the main flame.
    tongues = [(0, 1, DORA, DRED), (0.25, .6, ORA, ORA)]
    f.alpha_composite(layered_flame(CW, CH, 10, 32, 6.5, tongues, 8.5, lean=-2))
    f.alpha_composite(layered_flame(CW, CH, 8, 32, 6.5, tongues, 27.5, lean=2))
    f.alpha_composite(layered_flame(CW, CH, 0, 33, 13.5,
        [(0, 1, DORA, DRED), (0.16, .84, ORA, ORA), (0.30, .70, YEL, YEL),
         (0.42, .56, PALE, PALE)], CW / 2))
    # Two crossed logs.
    def log(x0, y0, x1, y1):
        def inside(x, y):
            vx, vy = x1 - x0, y1 - y0
            t = max(0, min(1, ((x - x0) * vx + (y - y0) * vy) / (vx * vx + vy * vy)))
            px, py = x0 + vx * t, y0 + vy * t
            return (x - px) ** 2 + (y - py) ** 2 <= 2.6 ** 2
        return raster(CW, CH, inside, BROWN,
                      shade=lambda x, y: DBROWN if (x + 2 * y) % 5 == 0 else None)
    f.alpha_composite(log(5, 37, 31, 31))
    f.alpha_composite(log(5, 31, 31, 37))
    # Stones along the front.
    for sx in (3, 11, 19, 27):
        f.alpha_composite(raster(CW, CH,
            lambda x, y, sx=sx: ((x - sx - 3) / 3.6) ** 2 + ((y - 37) / 2.6) ** 2 <= 1,
            STONE, shade=lambda x, y: LSTONE if y < 37 else None))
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
    save(heart_lg(28, 25), "scene/heart.png")
    save(sky_frames(), "scene/sky.png")
    save(torch_frames(), "scene/torch.png")
    save(campfire(), "scene/campfire.png")
    for n in ("idle_1", "walk_1", "walk_2", "walk_3"):
        scale2(f"mage/{n}.png", f"scene/mage_{n}.png")


if __name__ == "__main__":
    main()
