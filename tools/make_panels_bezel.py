"""Draws artwork/example_panels.png: an original 16:9 background for the move list panels.
Colours inspired by the SSF2T artwork (red / black / lavender checkerboard, violet-magenta dusk sky);
no image from the game or its artwork is used. The two gold frames match the loader's panel zones
(panels.h, panel_zone: 6%-94% of the height, margin = width / 96, game in 4:3 at 100%)."""
from PIL import Image, ImageDraw, ImageFilter
import random, sys
W, H = 2560, 1440
vx = (W - H * 4 // 3) // 2
m = W // 96
zy0, zy1 = H * 6 // 100, H * 94 // 100
img = Image.new('RGB', (W, H))
px = img.load()
sky = [(0.0, (22, 8, 38)), (0.45, (58, 18, 72)), (0.78, (128, 34, 98)), (1.0, (196, 72, 104))]
def lerp(a, b, t): return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(3))
def skycol(t):
    for (t0, c0), (t1, c1) in zip(sky, sky[1:]):
        if t <= t1: return lerp(c0, c1, (t - t0) / (t1 - t0))
    return sky[-1][1]
for y in range(H):
    c = skycol(y / (H - 1))
    for x in range(W): px[x, y] = c
d = ImageDraw.Draw(img)
# soft clouds
random.seed(7)
cl = Image.new('L', (W, H), 0); cd = ImageDraw.Draw(cl)
for _ in range(90):
    x, y, r = random.randint(0, W), random.randint(H // 3, H), random.randint(40, 160)
    cd.ellipse((x - r * 2, y - r, x + r * 2, y + r), fill=random.randint(20, 60))
cl = cl.filter(ImageFilter.GaussianBlur(40))
img = Image.composite(Image.new('RGB', (W, H), (236, 120, 150)), img, cl)
d = ImageDraw.Draw(img)
# lightning
def bolt(x, y, n, dx):
    pts = [(x, y)]
    for _ in range(n):
        x += random.randint(-28, 28) + dx; y += random.randint(30, 60); pts.append((x, y))
    d.line(pts, fill=(250, 235, 255), width=3)
    d.line(pts, fill=(200, 160, 255), width=1)
for x0, dx in ((70, 4), (W - 90, -4)):
    random.seed(x0); bolt(x0, zy0 + 20, 10, dx)
# checkerboard caps (top and bottom of each side)
cols = [(200, 32, 58), (14, 10, 16), (185, 180, 204)]
sq = zy0 // 2
for side in (0, 1):
    xs = 0 if side == 0 else vx + H * 4 // 3
    for band, (y0, y1) in enumerate(((0, zy0), (zy1, H))):
        for ci, x in enumerate(range(xs, xs + vx, sq)):
            for ri, y in enumerate(range(y0, y1, sq)):
                k = (ci + ri) % 2 and 1 or (0 if (ci // 2 + ri + band + side) % 2 else 2)
                d.rectangle((x, y, min(x + sq, xs + vx) - 1, min(y + sq, y1) - 1), fill=cols[k])
    d.rectangle((xs, zy0 - 3, xs + vx - 1, zy0), fill=(217, 169, 58))
    d.rectangle((xs, zy1, xs + vx - 1, zy1 + 3), fill=(217, 169, 58))
# panel frames
for side in (0, 1):
    x0, x1 = (m, vx - m) if side == 0 else (vx + H * 4 // 3 + m, W - m)
    for y in range(zy0 + m // 2, zy1 - m // 2):
        t = (y - zy0) / (zy1 - zy0)
        d.line((x0, y, x1 - 1, y), fill=lerp((12, 6, 20), (36, 10, 40), t))
    d.rectangle((x0, zy0 + m // 2, x1 - 1, zy1 - m // 2), outline=(217, 169, 58), width=4)
    d.rectangle((x0 + 9, zy0 + m // 2 + 9, x1 - 10, zy1 - m // 2 - 9), outline=(110, 78, 30), width=1)
    for cx, cy in ((x0, zy0 + m // 2), (x1 - 1, zy0 + m // 2), (x0, zy1 - m // 2), (x1 - 1, zy1 - m // 2)):
        d.rectangle((cx - 8, cy - 8, cx + 8, cy + 8), fill=(200, 32, 58), outline=(217, 169, 58), width=2)
# game area (covered by the game) and its edge
d.rectangle((vx, 0, vx + H * 4 // 3 - 1, H - 1), fill=(0, 0, 0))
d.rectangle((vx - 4, 0, vx - 1, H), fill=(200, 32, 58)); d.rectangle((vx + H * 4 // 3, 0, vx + H * 4 // 3 + 3, H), fill=(200, 32, 58))
img.save(sys.argv[1] if len(sys.argv) > 1 else 'artwork/example_panels.png', optimize=True)
