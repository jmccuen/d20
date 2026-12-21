"""Drafts the other adventurers from the mage's frames.

The mage in resources/mage/ is hand-drawn. Each other class keeps its
pose and proportions and gets its own colours and its own thing to
carry, so the party reads as one set:

  fighter   red cloak, steel helm, sword
  ranger    green cloak and hood, longbow
  rogue     midnight cloak and hood, dagger
  cleric    blue robe trimmed in white, white hood, golden staff with a cross
  bard      purple cloak, yellow hat with a red feather, lute

Writes resources/<class>/idle_1.png and walk_1..3.png at the mage's
size. They are drafts: touch them up by hand, then run gen_icons.py,
which doubles every class into resources/scene/. Re-running this script
overwrites hand edits, so don't once you have made any.

    python tools/gen_adventurers.py
"""

import os

from PIL import Image

RES = os.path.join(os.path.dirname(__file__), "..", "resources")
FRAMES = ("idle_1", "walk_1", "walk_2", "walk_3")


def rgb(v):
    return ((v >> 16) & 255, (v >> 8) & 255, v & 255, 255)


CLEAR = (0, 0, 0, 0)

# The mage's colours, by what they paint.
STAFF = {rgb(0x63C5FF), rgb(0x70A6C9), rgb(0xA1E6FF)}
CLOAK, CLOAK_EDGE = rgb(0x2D2221), rgb(0x392C2B)
HOOD, HOOD_LIT = rgb(0x302620), rgb(0x554237)

STEEL, STEEL_LIT = rgb(0xAAAAAA), rgb(0xFFFFFF)
GOLD, GOLD_LIT = rgb(0xFFAA00), rgb(0xFFFF55)
WOOD, WOOD_LIT = rgb(0xAA5500), rgb(0xFFAA55)
STRING = rgb(0xFFFFFF)

# In the walk frames the hand holds the staff about here; a short weapon
# is the part of the staff in front of it.
HAND_X = 9

CLASSES = {
    "fighter": dict(cloak=rgb(0xAA0000), edge=rgb(0x550000),
                    hood=rgb(0x555555), hood_lit=STEEL, prop="sword"),
    "ranger":  dict(cloak=rgb(0x005500), edge=rgb(0x00AA00),
                    hood=rgb(0x005500), hood_lit=rgb(0x00AA00), prop="bow"),
    "rogue":   dict(cloak=rgb(0x000055), edge=rgb(0x5555AA),
                    hood=rgb(0x000055), hood_lit=rgb(0x0000AA), prop="dagger"),
    "cleric":  dict(cloak=rgb(0x55AAFF), edge=rgb(0xFFFFFF),
                    hood=rgb(0xFFFFFF), hood_lit=rgb(0xAAAAAA), prop="holy"),
    "bard":    dict(cloak=rgb(0xAA00AA), edge=rgb(0x550055),
                    hood=rgb(0xFFAA00), hood_lit=rgb(0xFFFF55), prop="lute"),
}


def recolour(im, c):
    swap = {CLOAK: c["cloak"], CLOAK_EDGE: c["edge"],
            HOOD: c["hood"], HOOD_LIT: c["hood_lit"]}
    px = im.load()
    for y in range(im.height):
        for x in range(im.width):
            px[x, y] = swap.get(px[x, y], px[x, y])


def staff_pixels(im):
    px = im.load()
    return [(x, y) for y in range(im.height) for x in range(im.width)
            if px[x, y] in STAFF]


def erase(im, x, y, fill):
    """Removes a staff pixel: bare air becomes clear, one that crossed the
    figure becomes cloak."""
    px = im.load()
    body = 0
    for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        nx, ny = x + dx, y + dy
        if 0 <= nx < im.width and 0 <= ny < im.height:
            p = px[nx, ny]
            if p[3] and p not in STAFF:
                body += 1
    px[x, y] = fill if body >= 2 else CLEAR


def put(im, pts, colour):
    for x, y in pts:
        if 0 <= x < im.width and 0 <= y < im.height:
            im.putpixel((x, y), colour)


def idle_prop(im, c):
    """Idle: the staff stands at x = 3, rows 1..10, in the left hand
    (row 7)."""
    staff = staff_pixels(im)
    prop = c["prop"]
    if prop == "holy":                       # golden staff, cross on top
        put(im, staff, GOLD)
        put(im, [(3, 0), (3, 1), (3, 2), (2, 1), (4, 1)], GOLD_LIT)
        return
    for x, y in staff:
        erase(im, x, y, c["cloak"])
    if prop == "sword":                      # point up, guard at the hand
        put(im, [(3, y) for y in range(2, 7)], STEEL_LIT)
        put(im, [(2, 7), (3, 7), (4, 7)], GOLD)
        put(im, [(3, 8)], WOOD)
    elif prop == "dagger":
        put(im, [(3, 5), (3, 6)], STEEL_LIT)
        put(im, [(3, 7)], GOLD)
    elif prop == "bow":                      # limb bowed left, string straight
        put(im, [(3, y) for y in range(3, 11)], STRING)
        put(im, [(3, 2), (2, 3), (2, 4), (1, 5), (1, 6), (1, 7),
                 (2, 8), (2, 9), (3, 10), (3, 11)], WOOD)
    elif prop == "lute":                     # neck up, round body at the hip
        put(im, [(3, y) for y in range(2, 8)], WOOD)
        put(im, [(2, 1), (3, 1)], WOOD_LIT)
        put(im, [(2, 8), (3, 8), (1, 9), (2, 9), (3, 9),
                 (1, 10), (2, 10), (3, 10), (2, 11)], WOOD_LIT)
        put(im, [(2, 9)], WOOD)
        put(im, [(2, 10)], rgb(0x550000))    # sound hole


def walk_prop(im, c):
    """Walking: the staff is carried across the body, its head up at the
    front (right), a dotted trail behind."""
    staff = sorted(staff_pixels(im))
    prop = c["prop"]
    front = [p for p in staff if p[0] >= HAND_X]
    back = [p for p in staff if p[0] < HAND_X]
    tip_x = max(x for x, _ in staff)
    if prop == "holy":
        put(im, staff, GOLD)
        put(im, [p for p in staff if p[0] >= tip_x - 1], GOLD_LIT)
        for x, y in [p for p in back if p[0] <= 3]:
            erase(im, x, y, c["cloak"])
    elif prop == "bow":                      # carried like the staff
        put(im, staff, WOOD)
        for x, y in [p for p in back if p[0] <= 3]:
            erase(im, x, y, c["cloak"])
    elif prop == "lute":                     # neck forward, notes trailing
        put(im, front, WOOD)
        put(im, [p for p in front if p[0] >= tip_x - 1], WOOD_LIT)
        put(im, back, rgb(0xFF55FF))
    else:                                    # sword / dagger: a short blade
        keep = front if prop == "sword" else [p for p in front if p[0] >= HAND_X + 3]
        for x, y in staff:
            if (x, y) not in keep:
                erase(im, x, y, c["cloak"])
        put(im, keep, STEEL_LIT)
        if prop == "sword":
            put(im, [min(front)], GOLD)      # hilt, at the hand


def extras(im, name, frame):
    """Small touches that are not the cloak, hood or prop."""
    if name == "bard":                       # feather in the hat
        px = im.load()
        top = min((y, x) for y in range(im.height) for x in range(im.width)
                  if px[x, y] in (CLASSES["bard"]["hood"], CLASSES["bard"]["hood_lit"]))
        y, x = top
        put(im, [(x - 1, y), (x - 2, y - 1)], rgb(0xFF0000))


def main():
    for name, c in CLASSES.items():
        os.makedirs(os.path.join(RES, name), exist_ok=True)
        for frame in FRAMES:
            im = Image.open(os.path.join(RES, "mage", frame + ".png")).convert("RGBA")
            # Prop first: it is found by the mage's staff colours.
            (idle_prop if frame.startswith("idle") else walk_prop)(im, c)
            recolour(im, c)
            extras(im, name, frame)
            im.save(os.path.join(RES, name, frame + ".png"))
        print(f"  resources/{name}/  {len(FRAMES)} frames")


if __name__ == "__main__":
    main()
