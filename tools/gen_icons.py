"""
gen_icons.py — build the info-area sprites.

Writes into resources/:
  scene/heart_lg.png                 34x30 heart; the BPM is written inside
  scene/sky.png                      6 frames of 47x30: a cloud big enough
                                     to carry the temperature, dressed for
                                     the weather (clear, partly, cloudy,
                                     rain, snow, storm)
  scene/campfire.png                 34x44 burnt-out campfire (the camp left
                                     this morning); last night's sleep is
                                     written in its smoke
  scene/bonfire.png                  5 frames of 44x46: the lit campfire at
                                     the end of the trail, one flame per 20%
                                     of battery; the percentage is written
                                     in the flame
  scene/<class>_*.png                the adventurers (mage, fighter, ranger,
                                     rogue, cleric, bard), scaled 2x from
                                     resources/<class>/ (nearest neighbour)
  small/sky.png, small/bonfire.png   the same sky and fire at three quarters
                                     of the size, for the Time and Time
                                     Round: 35x23 and 33x35 a frame. Drawn
                                     small from the shapes, not shrunk, so
                                     the outlines stay 1 px
  small/top_banner.png               144x20: the hand-drawn banner of
                                     parchment/ with its middle cut out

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


# Every shape below is written at the size the Time 2 and Round 2 show it.
# Z draws them at another: the small set is the same shapes at SMALL.
Z = 1.0
SMALL = 0.75


def zi(v):
    """A length in the drawing, in pixels of the image."""
    return int(v * Z + 0.5)


def canvas(w, h):
    return Image.new("RGBA", (zi(w), zi(h)), CLEAR)


def put(im, x, y, c, dx=0, dy=0):
    """One pixel, (dx, dy) image pixels from the drawing's (x, y)."""
    x, y = int(x * Z) + dx, int(y * Z) + dy
    if 0 <= x < im.width and 0 <= y < im.height:
        im.putpixel((x, y), c)


def raster(w, h, inside, fill, outline=K, shade=None):
    """inside(x, y) -> bool on pixel centres. shade(x, y) -> colour or
    None overrides the fill for interior pixels."""
    im = canvas(w, h)
    w, h = im.size
    mask = [[inside((x + 0.5) / Z, (y + 0.5) / Z) for x in range(w)] for y in range(h)]
    for y in range(h):
        for x in range(w):
            if not mask[y][x]:
                continue
            edge = any(
                not (0 <= x + dx < w and 0 <= y + dy < h and mask[y + dy][x + dx])
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))
            at = (x, y) if Z == 1 else ((x + 0.5) / Z - 0.5, (y + 0.5) / Z - 0.5)
            c = outline if edge else (shade(*at) if shade else None) or fill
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


# The sky is designed on a 60x38 grid and drawn at SKY_S of that, small
# enough to sit above the goal flag without crowding it.
SKY_S = 0.78
SKY_W, SKY_H = 47, 30


def big_cloud_inside(ox=0, oy=0, sx=1.0):
    # A flat-bottomed body (where the number goes) with three puffs on top.
    puffs = [(15, 13, 8), (30, 9, 10), (45, 13, 8)]

    def inside(x, y):
        x, y = x / SKY_S, y / SKY_S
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
                  shade=lambda x, y: shadow if y >= (oy + 27.4) * SKY_S else None)


def big_sun(cx, cy, r, rays=True):
    cx, cy, r = cx * SKY_S, cy * SKY_S, r * SKY_S
    im = canvas(SKY_W, SKY_H)
    if rays:
        for k in range(12):
            a = k * math.pi / 6
            for t in range(int((r + 2) * Z), int((r + 5) * Z)):
                x, y = cx * Z + math.cos(a) * t, cy * Z + math.sin(a) * t
                if 0 <= x < im.width and 0 <= y < im.height:
                    im.putpixel((int(x), int(y)), ORA)
    im.alpha_composite(raster(SKY_W, SKY_H,
        lambda x, y: (x - cx) ** 2 + (y - cy) ** 2 <= r * r, YEL, outline=DORA))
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
    for x, y in ((9, 24), (17, 26), (25, 24), (33, 26), (40, 24)):
        for d in range(zi(4)):
            put(f, x, y, BLUE, -(d // 2), d)
            put(f, x, y, LBLUE, 1 - d // 2, d)
    frames.append(f)
    f = big_cloud(oy=-1)                                    # snow
    for x, y in ((10, 26), (20, 27), (30, 26), (39, 27)):
        for d in range(-2, 3):
            for dx, dy in ((d, 0), (0, d)):
                put(f, x, y, BLUE if abs(d) == 2 else LBLUE, dx, dy)
    frames.append(f)
    f = big_cloud(fill=LGRAY, shadow=DGRAY, oy=-1)          # storm
    bolt = [(24, 22), (23, 23), (22, 24), (21, 25), (22, 25), (23, 25), (24, 25),
            (23, 26), (22, 27), (21, 28), (20, 29)]
    for x, y in bolt:
        for dx in (0, 1):
            put(f, x, y, YEL, dx)
        put(f, x, y, DORA, -1)
    frames.append(f)
    sheet = Image.new("RGBA", (zi(SKY_W) * len(frames), zi(SKY_H)), CLEAR)
    for i, fr in enumerate(frames):
        sheet.alpha_composite(fr, (zi(SKY_W) * i, 0))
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
    im = canvas(w, h)
    fh = base - tip
    for shift, scale, fill, edge in layers:
        m = flame_mask(tip + fh * shift, base - fh * shift * 0.12,
                       half_w * scale, cx, lean=lean * (1 - shift))
        im.alpha_composite(raster(w, h, m, fill, outline=edge))
    return im


STONE, LSTONE = rgb(0x555555), rgb(0xAAAAAA)


# The camp at the end of the trail: a lit campfire whose flame is the
# battery, one look per 20%, each big enough to carry the percentage.
BW, BH = 44, 46
BONFIRES = [  # (tip, half width, layers), lowest battery first
    (20, 14.0, [(0, 1, DRED, K), (0.40, .60, RED, RED)]),                     # 0-19
    (15, 14.5, [(0, 1, RED, DRED), (0.28, .74, DORA, DORA)]),                 # 20-39
    (10, 15.5, [(0, 1, DORA, DRED), (0.20, .80, ORA, ORA)]),                  # 40-59
    (5,  16.0, [(0, 1, DORA, DRED), (0.16, .84, ORA, ORA), (0.30, .68, YEL, YEL)]),  # 60-79
    (0,  16.5, [(0, 1, DORA, DRED), (0.16, .84, ORA, ORA), (0.30, .70, YEL, YEL),
                (0.42, .56, PALE, PALE)]),                                     # 80-100
]


def camp_log(w, h, x0, y0, x1, y1, fill, grain):
    def inside(x, y):
        vx, vy = x1 - x0, y1 - y0
        t = max(0, min(1, ((x - x0) * vx + (y - y0) * vy) / (vx * vx + vy * vy)))
        px, py = x0 + vx * t, y0 + vy * t
        return (x - px) ** 2 + (y - py) ** 2 <= 2.6 ** 2
    return raster(w, h, inside, fill,
                  shade=lambda x, y: grain if (int(x) + 2 * int(y)) % 5 == 0 else None)


def camp_stones(f, w, h, xs, cy):
    for sx in xs:
        f.alpha_composite(raster(w, h,
            lambda x, y, sx=sx: ((x - sx - 3) / 3.6) ** 2 + ((y - cy) / 2.6) ** 2 <= 1,
            STONE, shade=lambda x, y: LSTONE if y < cy else None))


def bonfires():
    sheet = Image.new("RGBA", (zi(BW) * len(BONFIRES), zi(BH)), CLEAR)
    for i, (tip, hw, layers) in enumerate(BONFIRES):
        f = canvas(BW, BH)
        if i >= 3:                                   # side tongues on a big fire
            tongues = [(0, 1, DORA, DRED), (0.25, .6, ORA, ORA)]
            f.alpha_composite(layered_flame(BW, BH, tip + 12, 38, 8, tongues, 10.5, lean=-2))
            f.alpha_composite(layered_flame(BW, BH, tip + 10, 38, 8, tongues, 33.5, lean=2))
        f.alpha_composite(layered_flame(BW, BH, tip, 39, hw, layers, BW / 2))
        f.alpha_composite(camp_log(BW, BH, 6, 43, 38, 36, BROWN, DBROWN))
        f.alpha_composite(camp_log(BW, BH, 6, 36, 38, 43, BROWN, DBROWN))
        camp_stones(f, BW, BH, (3, 11, 19, 27, 35), 43)
        sheet.alpha_composite(f, (zi(BW) * i, 0))
    return sheet


# Campfire, unlit: burnt logs on a ring of stones, a plume of grey smoke
# rising from them that carries last night's sleep. Grey and tapering
# down to the logs, so it reads as smoke and not as a cloud; no flame, so
# it never reads as the lit camp.
CW, CH = 34, 44
ASH = rgb(0x555555)
SMOKE_Y = 11             # centre of the plume's head (CAMP_SMOKE_Y in journey.c)


def campfire():
    f = canvas(CW, CH)
    # The plume: a billowing head, leaning right, tapering to the logs.
    blobs = [(13, 12, 8.5), (21, 10, 8.5), (26, 14, 4.5), (9, 15, 4.5),
             (19, 20, 5), (16, 25, 3.6), (18, 29, 2.6), (17, 32, 1.8)]
    f.alpha_composite(raster(CW, CH,
        lambda x, y: any((x - cx) ** 2 + (y - cy) ** 2 <= r * r for cx, cy, r in blobs),
        LGRAY, outline=DGRAY))
    for x, y in ((29, 6), (31, 9), (5, 8), (27, 21), (11, 24)):   # stray wisps
        put(f, x, y, DGRAY)
    f.alpha_composite(camp_log(CW, CH, 5, 41, 29, 34, DBROWN, ASH))   # burnt logs
    f.alpha_composite(camp_log(CW, CH, 5, 34, 29, 41, DBROWN, ASH))
    for x, y in ((15, 37), (18, 38), (16, 36)):                       # last embers
        put(f, x, y, DORA)
    camp_stones(f, CW, CH, (2, 10, 18, 26), 41)
    return f


def small_banner(w=144, h=20):
    """The four corners of the hand-drawn banner, moved together."""
    src = Image.open(os.path.join(RES, "parchment/top_banner.png")).convert("RGBA")
    left, top = 50, 10
    right, bottom = src.width - (w - left), src.height - (h - top)
    out = Image.new("RGBA", (w, h), CLEAR)
    out.alpha_composite(src.crop((0, 0, left, top)), (0, 0))
    out.alpha_composite(src.crop((right, 0, src.width, top)), (left, 0))
    out.alpha_composite(src.crop((0, bottom, left, src.height)), (0, top))
    out.alpha_composite(src.crop((right, bottom, src.width, src.height)), (left, top))
    return out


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
    global Z
    save(heart_lg(), "scene/heart_lg.png")
    save(campfire(), "scene/campfire.png")
    for folder, z in (("scene", 1.0), ("small", SMALL)):
        Z = z
        save(sky_frames(), f"{folder}/sky.png")
        save(bonfires(), f"{folder}/bonfire.png")
    Z = 1.0
    save(small_banner(), "small/top_banner.png")
    # The adventurers: the hand-drawn mage and the classes drafted from it
    # by gen_adventurers.py, all doubled.
    for who in ("mage", "fighter", "ranger", "rogue", "cleric", "bard"):
        for n in ("idle_1", "walk_1", "walk_2", "walk_3"):
            scale2(f"{who}/{n}.png", f"scene/{who}_{n}.png")


if __name__ == "__main__":
    main()
