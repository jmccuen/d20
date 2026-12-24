"""
banner.py — a store banner (720x320) for each watch, and the listing icons.

  python tools/preview/banner.py output/store

Needs the GIFs store.py puts in output/store (the banner's screens are
their first frames) and, for the icons, a `run.sh static` build. Screens
are pasted at 1x, so the pixels match the watch.
"""

import os
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont, ImageSequence

HERE = os.path.dirname(os.path.abspath(__file__))
FONTS = "C:/Windows/Fonts"


def font(name, size):
    for n in (name, "georgiab.ttf", "arialbd.ttf"):
        try:
            return ImageFont.truetype(os.path.join(FONTS, n), size)
        except OSError:
            continue
    return ImageFont.load_default()


def gif_frame(path, frac):
    im = Image.open(path)
    frames = [f.convert("RGB").copy() for f in ImageSequence.Iterator(im)]
    return frames[min(len(frames) - 1, int(len(frames) * frac))]


def parchment(w, h):
    bg = Image.new("RGB", (w, h), (255, 238, 180))
    vignette = Image.new("L", (w, h), 0)
    ImageDraw.Draw(vignette).rounded_rectangle([18, 18, w - 19, h - 19], 40, fill=255)
    vignette = vignette.filter(ImageFilter.GaussianBlur(28))
    edge = Image.new("RGB", (w, h), (170, 85, 0))
    return Image.composite(bg, edge, vignette)


def shadow(canvas, box, radius, round_=False):
    sh = Image.new("L", canvas.size, 0)
    d = ImageDraw.Draw(sh)
    x0, y0, x1, y1 = box
    if round_:
        d.ellipse([x0 + 6, y0 + 8, x1 + 6, y1 + 8], fill=150)
    else:
        d.rounded_rectangle([x0 + 6, y0 + 8, x1 + 6, y1 + 8], radius, fill=150)
    sh = sh.filter(ImageFilter.GaussianBlur(8))
    canvas.paste((60, 30, 0), (0, 0), sh)


def watch_rect(canvas, screen, x, y):
    b = 12 if screen.width >= 200 else 9
    r = 26 if screen.width >= 200 else 20
    shadow(canvas, (x - b, y - b, x + screen.width + b, y + screen.height + b), r)
    ImageDraw.Draw(canvas).rounded_rectangle(
        [x - b, y - b, x + screen.width + b, y + screen.height + b], r, fill=(28, 28, 32))
    canvas.paste(screen, (x, y))


def watch_round(canvas, screen, x, y):
    b = 12 if screen.width >= 200 else 9
    shadow(canvas, (x - b, y - b, x + screen.width + b, y + screen.height + b), 0, True)
    ImageDraw.Draw(canvas).ellipse(
        [x - b, y - b, x + screen.width + b, y + screen.height + b], fill=(28, 28, 32))
    mask = Image.new("L", screen.size, 0)
    ImageDraw.Draw(mask).ellipse([0, 0, screen.width - 1, screen.height - 1], fill=255)
    canvas.paste(screen, (x, y), mask)


# Per watch: is it round, how many screens the banner shows, and how far
# each sits left of the one behind it. The small screens come three to a
# banner, the big ones two.
WATCHES = {
    "time2":     (False, 2, 166),
    "round2":    (True,  2, 150),
    "time":      (False, 3, 124),
    "timeround": (True,  3, 112),
}
THEMES = ("1_parchment", "4_frostfell", "2_midnight_24h")   # front to back


def banner(store, watch):
    W, H = 720, 320
    is_round, count, step = WATCHES[watch]
    folder = os.path.join(store, watch)
    if not os.path.exists(os.path.join(folder, f"{watch}_{THEMES[0]}.gif")):
        print(f"  (no banner for {watch}: its GIFs are not in {store})")
        return
    screens = [gif_frame(os.path.join(folder, f"{watch}_{t}.gif"), 0) for t in THEMES[:count]]
    c = parchment(W, H)
    sw, sh = screens[0].size
    place = watch_round if is_round else watch_rect
    # The last screen at the right edge, each one before it overlapping the
    # next from the left and a little lower, the front one lowest.
    right = W - sw - 30
    for i in range(count - 1, -1, -1):
        x = right - step * (count - 1 - i)
        y = (H - sh) // 2 + (3 * (count - 1) - 6 * i if not is_round else 0)
        place(c, screens[i], x, y)
    front_x = right - step * (count - 1)

    # Text column: everything left of the front screen's bezel, with a margin.
    left, right = 40, front_x - 12 - 24
    d = ImageDraw.Draw(c)
    ink, red = (60, 20, 0), (150, 0, 0)

    def fit(fname, text, start):
        size = start
        while size > 10 and d.textlength(text, font=font(fname, size)) > right - left:
            size -= 1
        return font(fname, size)

    # Store-page voice: "It's Time to Roll for / Initiative".
    kicker = fit("BOOKOSBI.TTF", "It\u2019s Time to Roll for", 24)
    title = fit("BOOKOSB.TTF", "Initiative", 60)
    lines = ["Animated dice tumble across", "the tray as you log your", "daily adventures."]
    small = min((fit("BOOKOS.TTF", l, 18) for l in lines), key=lambda f: f.size)
    height = kicker.size + 4 + title.size + 12 + 14 + 3 * (small.size + 5)
    y = (H - height) // 2
    d.text((left, y), "It\u2019s Time to Roll for", font=kicker, fill=red)
    y += kicker.size + 4
    d.text((left, y), "Initiative", font=title, fill=ink)
    y += title.size + 12
    d.line([(left + 2, y), (right, y)], fill=red, width=3)
    y += 14
    for l in lines:
        d.text((left, y), l, font=small, fill=ink)
        y += small.size + 5
    name = f"{watch}_banner_720x320.png"
    c.save(os.path.join(folder, name))
    print(f"  {watch}/{name}")


def icons(out):
    src = os.path.join(HERE, "build", "emery", "static", "h24_20.png")
    if not os.path.exists(src):
        print("  (icons skipped: run `tools/preview/run.sh static` first)")
        return
    im = Image.open(src).convert("RGB")       # 2x render, D20 hour die
    # Bounds of the die: everything in the die's region that isn't felt.
    region = (14, 70, 226, 292)   # felt around the D20, clear of the frame and minute dice
    felt = im.getpixel((20, 290))
    sub = im.crop(region)
    xs, ys = [], []
    for y in range(sub.height):
        for x in range(sub.width):
            if sub.getpixel((x, y)) != felt:
                xs.append(x); ys.append(y)
    cx = region[0] + (min(xs) + max(xs)) // 2
    cy = region[1] + (min(ys) + max(ys)) // 2
    half = max(max(xs) - min(xs), max(ys) - min(ys)) // 2 + 30
    # Only the die's region is copied; the rest is plain felt, so the tray
    # frame and the minute dice never creep into the icon.
    clean = Image.new("RGB", im.size, felt)
    clean.paste(sub, region[:2])
    crop = Image.new("RGB", (2 * half, 2 * half), felt)
    crop.paste(clean.crop((cx - half, cy - half, cx + half, cy + half)), (0, 0))
    for size in (144, 48):
        ic = crop.resize((size, size), Image.LANCZOS)
        mask = Image.new("L", (size, size), 0)
        ImageDraw.Draw(mask).rounded_rectangle([0, 0, size - 1, size - 1], size // 5, fill=255)
        out_im = Image.new("RGBA", (size, size), (0, 0, 0, 0))
        out_im.paste(ic, (0, 0), mask)
        out_im.save(os.path.join(out, f"icon_{size}.png"))
        print(f"  icon_{size}.png")


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "..", "output", "store")
    for watch in WATCHES:
        banner(out, watch)
    icons(out)
