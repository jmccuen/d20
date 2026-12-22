# Renders the draw log from preview.exe into PNGs (and a GIF for animations).
#
# The screen is kept from one frame to the next, as the watch's framebuffer
# is: a frame's draw calls land on top of the previous frame, each layer's
# clipped to the rectangle its BEGIN line gives. A face that repaints only
# what changed (src/c/paint.c) therefore shows here exactly what it would
# leave on the watch, stale pixels included.
import sys, os
from PIL import Image, ImageDraw, ImageFont

L = [0, 85, 170, 255]
def col(a):
    a = int(a); return (L[(a >> 4) & 3], L[(a >> 2) & 3], L[a & 3], 255 if a >> 6 else 0)
# Gothic bold stand-in: a condensed bold face sized to Gothic's digit
# height, drawn on Gothic's baseline (cap top / digit height per size).
def _font(size):
    for name in ('bahnschrift.ttf', 'arialnb.ttf', 'arialbd.ttf'):
        try:
            f = ImageFont.truetype(name, size)
            if name == 'bahnschrift.ttf':
                f.set_variation_by_name('Bold SemiCondensed')
            return f
        except Exception:
            continue
    return ImageFont.load_default()
# (blank rows above the digits, digit height): Pebble's Gothic puts the
# baseline at the nominal size, cap height 9 / 11 / 14 / 18 (see src/c/text.c).
METRICS = {'G14B': (5, 9), 'G18B': (7, 11), 'G24B': (10, 14), 'G28B': (10, 18)}
FONTS = {k: _font(int(h * 1.42)) for k, (t, h) in METRICS.items()}
q = lambda v: min(3, int(v / 85 + 0.5))

def render(log, root):
    """Yields (name, image, (width, height, round)) for each frame of a draw log."""
    sources = {}
    def bmp(path):
        if path not in sources:
            sources[path] = Image.open(os.path.join(root, 'resources', path)).convert('RGBA')
        return sources[path]
    sprites = {}
    def sprite(path, sx, sy, sw, sh, remap):
        key = (path, sx, sy, sw, sh, remap)
        if key not in sprites:
            src = bmp(path).crop((sx, sy, sx + sw, sy + sh))
            out = Image.new('RGBA', src.size)
            px = src.load(); po = out.load()
            table = dict(remap)
            for j in range(sh):
                for i in range(sw):
                    r, g, b, a = px[i, j]
                    k = 0 if a < 128 else (0xC0 | q(r) << 4 | q(g) << 2 | q(b))
                    if table: k = table.get(k, k)
                    po[i, j] = col(k) if k >> 6 else (0, 0, 0, 0)
            sprites[key] = out
        return sprites[key]

    screen = None; layer = None; clip = None; name = None; d = None
    SW, SH, ROUND = 200, 228, 0
    for line in open(log, encoding='utf-8', errors='replace'):
        p = line.rstrip('\n').split(' ')
        cmd = p[0]
        if cmd == 'SCREEN':
            SW, SH, ROUND = int(p[1]), int(p[2]), int(p[3])
        elif cmd == 'FRAME':
            if name is not None: yield name, screen.copy(), (SW, SH, ROUND)
            name = p[1]
            if screen is None: screen = Image.new('RGBA', (SW, SH), (0, 0, 0, 255))
        elif cmd == 'BEGIN':
            x, y, w, h = map(int, p[1:5])
            clip = (max(x, 0), max(y, 0), min(x + w, SW), min(y + h, SH))
            # Drawn at absolute coordinates on a canvas the size of the
            # screen, then cut to the clip: what is drawn never depends on
            # where the clip happens to be.
            layer = Image.new('RGBA', (SW, SH), (0, 0, 0, 0)); d = ImageDraw.Draw(layer)
        elif cmd == 'END':
            if clip[2] > clip[0] and clip[3] > clip[1]:
                screen.alpha_composite(layer.crop(clip), (clip[0], clip[1]))
        elif cmd == 'RECT':
            c, x, y, w, h, r = map(int, p[1:7])
            if w > 0 and h > 0:
                d.rounded_rectangle([x, y, x + w - 1, y + h - 1], radius=r, fill=col(c))
        elif cmd == 'FCIRC':
            c, x, y, r = map(int, p[1:5]); d.ellipse([x - r, y - r, x + r, y + r], fill=col(c))
        elif cmd == 'DCIRC':
            c, w, x, y, r = map(int, p[1:6]); d.ellipse([x - r, y - r, x + r, y + r], outline=col(c), width=w)
        elif cmd in ('POLY', 'PLINE'):
            c = int(p[1]); off = 2 if cmd == 'POLY' else 3
            pts = list(map(int, p[off:])); pts = [(pts[i], pts[i + 1]) for i in range(0, len(pts), 2)]
            if cmd == 'POLY': d.polygon(pts, fill=col(c))
            else: d.line(pts + [pts[0]], fill=col(c), width=int(p[2]))
        elif cmd == 'LINE':
            c, w, x0, y0, x1, y1 = map(int, p[1:7])
            a, b = (x0, y0), (x1, y1)
            d.line([a, b], fill=col(c), width=w)
            if w >= 2:
                r = (w - 1) / 2
                for (px_, py_) in (a, b): d.ellipse([px_ - r, py_ - r, px_ + r, py_ + r], fill=col(c))
        elif cmd == 'TEXT':
            c, f = int(p[1]), p[2]; x, y, w, h, al = map(int, p[3:8]); t = ' '.join(p[8:])
            font = FONTS[f]; tw = d.textlength(t, font=font)
            tx = x if al == 0 else x + (w - tw) / 2 if al == 1 else x + w - tw
            top, hgt = METRICS[f]
            d.text((tx, y + top + hgt), t, fill=col(c), font=font, anchor='ls')
        elif cmd == 'BMP':
            path = p[1]; sx, sy, sw, sh, x, y, n = map(int, p[2:9])
            remap = tuple(tuple(map(int, kv.split(':'))) for kv in p[9:9 + n])
            out = sprite(path, sx, sy, sw, sh, remap)
            # alpha_composite takes no destination off the canvas
            cx, cy = max(-x, 0), max(-y, 0)
            if cx < out.width and cy < out.height and x < SW and y < SH:
                part = out.crop((cx, cy, min(out.width, SW - x), min(out.height, SH - y)))
                layer.alpha_composite(part, (x + cx, y + cy))
    if name is not None: yield name, screen.copy(), (SW, SH, ROUND)

if __name__ == '__main__':
    log, outdir, root = sys.argv[1], sys.argv[2], sys.argv[3]
    scale = int(sys.argv[4]) if len(sys.argv) > 4 else 1
    os.makedirs(outdir, exist_ok=True)
    frames = []
    SW, SH, ROUND = 200, 228, 0
    for name, im, (SW, SH, ROUND) in render(log, root):
        frames.append((name, im))
    if ROUND:
        mask = Image.new('L', (SW, SH), 0)
        ImageDraw.Draw(mask).ellipse([0, 0, SW - 1, SH - 1], fill=255)
        out = []
        for n, im in frames:
            bg = Image.new('RGBA', (SW, SH), (40, 40, 40, 255)); bg.paste(im, (0, 0), mask); out.append((n, bg))
        frames = out
    for n, im in frames:
        im.convert('RGB').resize((SW * scale, SH * scale), Image.NEAREST).save(os.path.join(outdir, n + '.png'))
    if len(frames) > 3:
        ims = [im.convert('RGB').resize((SW * 2, SH * 2), Image.NEAREST) for _, im in frames]
        ims[0].save(os.path.join(outdir, 'anim.gif'), save_all=True, append_images=ims[1:] + [ims[-1]] * 20, duration=33, loop=0)
    print(len(frames), 'frames')
