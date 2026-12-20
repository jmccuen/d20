"""
gen_icons.py — build the info-area sprites.

Writes into resources/:
  icons/heart.png                    16x14
  icons/weather.png                  6 frames of 22x16 (clear, partly,
                                     cloudy, rain, snow, storm)
  icons/torch.png                    4 frames of 14x24 (full, half,
                                     embers, out)
  icons/flag.png                     goal flag at the end of the trail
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


# --- Heart --------------------------------------------------------------

def heart():
    def inside(x, y):
        if (x - 4.6) ** 2 + (y - 4.6) ** 2 <= 4.3 ** 2:
            return True
        if (x - 11.4) ** 2 + (y - 4.6) ** 2 <= 4.3 ** 2:
            return True
        # Triangle from the lobes' outer edges down to the point.
        if y < 5.2 or y > 13.8:
            return False
        half = 7.6 * (13.8 - y) / 8.6
        return abs(x - 8) <= half

    def shade(x, y):
        if (x - 4.8) ** 2 + (y - 4.2) ** 2 < 2.2:
            return PINK
        if y > 7.5 and x > 8.5:
            return DRED
        return None
    return raster(16, 14, inside, RED, shade=shade)


# --- Weather ------------------------------------------------------------

def cloud_inside(ox, oy, s=1.0):
    blobs = [(6, 8, 3.6), (10.5, 5.5, 4.6), (15, 8, 3.6)]

    def inside(x, y):
        x, y = (x - ox) / s, (y - oy) / s
        if 4 <= x <= 17 and 7 <= y <= 11.6:
            return True
        return any((x - cx) ** 2 + (y - cy) ** 2 <= r * r for cx, cy, r in blobs)
    return inside


def cloud(fill=W, shadow=LGRAY, ox=0, oy=0):
    return raster(22, 16, cloud_inside(ox, oy), fill,
                  shade=lambda x, y: shadow if y >= oy + 10 else None)


def sun(cx=11, cy=8, r=4.2, rays=True):
    im = Image.new("RGBA", (22, 16), CLEAR)
    if rays:
        for k in range(8):
            a = k * math.pi / 4
            for t in (r + 1.6, r + 2.6):
                x, y = cx + math.cos(a) * t, cy + math.sin(a) * t
                if 0 <= x < 22 and 0 <= y < 16:
                    im.putpixel((int(x), int(y)), ORA)
    disc = raster(22, 16, lambda x, y: (x - cx) ** 2 + (y - cy) ** 2 <= r * r,
                  YEL, outline=DORA,
                  shade=lambda x, y: W if (x - cx + 1.5) ** 2 + (y - cy + 1.5) ** 2 < 1.5 else None)
    im.alpha_composite(disc)
    return im


def weather_frames():
    frames = []
    frames.append(sun())                                   # clear
    f = sun(cx=7, cy=6, r=3.6)                              # partly
    f.alpha_composite(raster(22, 16, cloud_inside(3, 3, 0.85), W,
                             shade=lambda x, y: LGRAY if y >= 12 else None))
    frames.append(f)
    frames.append(cloud(oy=1))                              # cloudy
    f = cloud(oy=-2)                                        # rain
    for x, y in ((6, 12), (11, 13), (16, 12)):
        for d in range(3):
            if y + d < 16:
                f.putpixel((x - d // 2, y + d), BLUE)
    frames.append(f)
    f = cloud(oy=-2)                                        # snow
    for x, y in ((6, 13), (11, 14), (16, 13)):
        for dx, dy in ((0, 0), (1, 0), (-1, 0), (0, 1), (0, -1)):
            if 0 <= y + dy < 16:
                f.putpixel((x + dx, y + dy), LBLUE if (dx or dy) else W)
    frames.append(f)
    f = cloud(fill=GRAY, shadow=DGRAY, oy=-2)               # storm
    bolt = [(12, 9), (11, 10), (10, 11), (11, 11), (12, 11), (11, 12),
            (10, 13), (9, 14), (13, 10), (12, 12)]
    for x, y in bolt:
        f.putpixel((x, y), YEL)
    frames.append(f)
    sheet = Image.new("RGBA", (22 * len(frames), 16), CLEAR)
    for i, fr in enumerate(frames):
        sheet.alpha_composite(fr, (22 * i, 0))
    return sheet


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


# --- Flag ---------------------------------------------------------------

def flag():
    f = Image.new("RGBA", (10, 16), CLEAR)
    for y in range(1, 16):
        f.putpixel((1, y), K)
        f.putpixel((2, y), DBROWN)
    for y in range(1, 8):
        for x in range(3, 3 + (8 - abs(y - 4)) - 1):
            edge = y in (1, 7) or x == 3 + (8 - abs(y - 4)) - 2
            f.putpixel((x, y), K if edge else RED)
    f.putpixel((1, 0), K)
    f.putpixel((2, 0), K)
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
    save(heart(), "icons/heart.png")
    save(weather_frames(), "icons/weather.png")
    save(torch_frames(), "icons/torch.png")
    save(flag(), "icons/flag.png")
    os.makedirs(os.path.join(RES, "scene"), exist_ok=True)
    for n in ("idle_1", "walk_1", "walk_2", "walk_3"):
        scale2(f"mage/{n}.png", f"scene/mage_{n}.png")
    scale2("camp/camp.png", "scene/camp.png")


if __name__ == "__main__":
    main()
