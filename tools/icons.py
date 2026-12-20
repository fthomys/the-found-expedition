"""Draw the project's icons into assets/: python tools/icons.py

The launcher is the notebook with the way to the cross, the running game the compass.
Both are our own drawings, in the colours of the launcher's window. Every size is drawn
by itself, at four times its size: the small ones get thicker lines and lose what would
only blur.

    launcher-<size>.png, game-<size>.png    built into the program for its windows
    launcher.ico                            the program in Windows, and the installer
    launcher.icns                           the Mac app
    discord-notebook.png, discord-compass.png    for the application at Discord, which takes
                                            them under the names notebook and compass

Needs Pillow and numpy; only for changing the icons, the build reads the files.
"""

import io
import math
import struct
from pathlib import Path

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter

ASSETS = Path(__file__).resolve().parent.parent / "assets"
SIZES = [16, 24, 32, 48, 64, 128, 256]
PAPER, INK, RED = (238, 222, 186), (41, 31, 20), (176, 40, 22)
LEATHER, BRASS = (124, 72, 36), (201, 158, 78)
OVER = 4


def noise(size, cell, seed):
    """Smooth noise around 0, about -0.5 to 0.5, in pixels of `size` with spots `cell` wide."""
    n = max(2, int(size / cell) + 2)
    small = np.random.default_rng(seed).random((n, n)).astype("float32")
    return np.asarray(Image.fromarray(small).resize((size, size), Image.BICUBIC)) - 0.5


class Sheet:
    """Units from 0 to 1000 on a picture drawn at four times its size. `bold` thickens the
    lines of small pictures, and `detail` says whether there is room for fine ones."""
    def __init__(self, size):
        self.out, self.px = size, size * OVER
        self.k = self.px / 1000
        self.bold = 1.0 if size >= 96 else 1.25 if size >= 48 else 1.7 if size >= 32 else 2.2
        self.detail = size >= 48
        self.image = Image.new("RGBA", (self.px, self.px), (0, 0, 0, 0))

    def mask(self, points):
        m = Image.new("L", (self.px, self.px), 0)
        ImageDraw.Draw(m).polygon([(x * self.k, y * self.k) for x, y in points], fill=255)
        return m

    def fill(self, mask, colour, rough=0.10, light=0.18, seed=1, edge=0.0):
        """A textured surface lit from the top left, darker towards its edge."""
        n, yy, xx = self.px, *np.mgrid[0:self.px, 0:self.px].astype("float32")
        tone = 1 + rough * (noise(n, n / 5, seed) + 0.6 * noise(n, n / 16, seed + 1) + 0.4 * noise(n, n / 60, seed + 2))
        tone *= 1 + light * (0.5 - (xx + yy) / (2 * n))
        if edge:
            soft = np.asarray(mask.filter(ImageFilter.GaussianBlur(28 * self.k))).astype("float32") / 255
            tone *= 1 - edge * np.clip(1 - (soft - 0.5) * 2, 0, 1)
        rgb = np.clip(np.array(colour, "float32")[None, None] * tone[..., None], 0, 255).astype("uint8")
        self.image.paste(Image.fromarray(rgb), (0, 0), mask)

    def shadow(self, mask, dx=10, dy=18, blur=16, strength=0.45):
        soft = ImageChops.offset(mask, int(dx * self.k), int(dy * self.k)).filter(ImageFilter.GaussianBlur(blur * self.k))
        layer = Image.new("RGBA", self.image.size, (20, 12, 6, 0)); layer.putalpha(soft.point(lambda v: int(v * strength)))
        self.image.alpha_composite(layer)

    def pen(self, points, width, colour=INK, seed=3, closed=False):
        """A line as a pen leaves it: a little off, thicker and thinner."""
        pts = np.array(points, "float64"); w = width * self.bold
        steps = [pts[0]]
        for a, b in zip(pts, pts[1:]):
            n = max(1, int(np.hypot(*(b - a)) / 12))
            steps += [a + (b - a) * (i + 1) / n for i in range(n)]
        p = np.array(steps); r = np.random.default_rng(seed)
        wave = np.interp(np.arange(len(p)), np.arange(0, len(p) + 8, 8), r.random(len(range(0, len(p) + 8, 8)))) - 0.5
        d = np.gradient(p, axis=0) if len(p) > 1 else np.array([[1, 0]]); d /= np.maximum(np.hypot(d[:, 0], d[:, 1]), 1e-6)[:, None]
        normal = np.stack([-d[:, 1], d[:, 0]], 1)
        p = p + normal * (wave * min(7, width * 0.35))[:, None]
        half = w / 2 * (1 + 0.35 * wave)
        draw = ImageDraw.Draw(self.image)
        side = [tuple(q * self.k) for q in p + normal * half[:, None]] + [tuple(q * self.k) for q in (p - normal * half[:, None])[::-1]]
        draw.polygon(side, fill=colour)
        for q, h in ((p[0], half[0]), (p[-1], half[-1])):
            draw.ellipse([(q[0] - h) * self.k, (q[1] - h) * self.k, (q[0] + h) * self.k, (q[1] + h) * self.k], fill=colour)

    def cross(self, x, y, r, width, colour=RED):
        self.pen([(x - r, y - 0.92 * r), (x - 0.1 * r, y + 0.04 * r), (x + r, y + r)], width, colour, 5)
        self.pen([(x + 0.95 * r, y - r), (x + 0.08 * r, y - 0.06 * r), (x - 0.92 * r, y + 0.95 * r)], width, colour, 8)

    def route(self, points, width, colour, dash=62, gap=44):
        line = curve(points); at = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(line, axis=0).T))])
        dash, gap = dash * (1 + 0.25 * (self.bold - 1)), gap * (1 + 0.5 * (self.bold - 1))
        start = 0
        while start < at[-1] - dash * 0.4:
            inside = line[(at >= start) & (at <= start + dash)]
            if len(inside) > 1: self.pen(inside, width, colour, int(start))
            start += dash + gap

    def done(self):
        return self.image.resize((self.out, self.out), Image.LANCZOS)


def curve(points, steps=30):
    p = [np.array(q, "float64") for q in points]; p = [p[0], *p, p[-1]]; out = []
    for a, b, c, d in zip(p, p[1:], p[2:], p[3:]):
        for t in np.linspace(0, 1, steps, endpoint=False):
            out.append(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    return np.array(out + [p[-1]])


def turned(points, degrees, centre=(500, 500)):
    a = math.radians(degrees); c, s = math.cos(a), math.sin(a)
    return [(centre[0] + (x - centre[0]) * c - (y - centre[1]) * s, centre[1] + (x - centre[0]) * s + (y - centre[1]) * c) for x, y in points]


def box(x0, y0, x1, y1, r):
    out = []
    for cx, cy, a in ((x1 - r, y0 + r, -90), (x1 - r, y1 - r, 0), (x0 + r, y1 - r, 90), (x0 + r, y0 + r, 180)):
        out += [(cx + r * math.cos(math.radians(a + t)), cy + r * math.sin(math.radians(a + t))) for t in range(0, 91, 10)]
    return out


def launcher(size):
    """A leather notebook, open at the page with the route."""
    s, t = Sheet(size), lambda p: turned(p, -6)
    ribbon = s.mask(t([(600, 840), (680, 840), (680, 985), (640, 945), (600, 985)])); s.shadow(ribbon); s.fill(ribbon, RED)
    cover = s.mask(t(box(120, 60, 880, 910, 54))); s.shadow(cover); s.fill(cover, LEATHER, 0.35, 0.5, 11, 0.45)
    page = s.mask(t(box(252, 112, 836, 858, 22))); s.shadow(page, 4, 6, 8, 0.5); s.fill(page, PAPER, 0.10, 0.12, 21, 0.16)
    if s.detail:
        for y in (190, 330, 470, 610, 750): s.pen(t([(160, y), (206, y + 2)]), 15, (226, 190, 128), y)
        s.route(t([(330, 770), (470, 720), (420, 560), (560, 500), (610, 420)]), 24, INK)
    elif size >= 24:
        s.route(t([(340, 770), (480, 690), (440, 590)]), 26, INK, 90, 70)
    s.cross(*t([(600, 330)] if s.detail else [(545, 440)])[0], 128 if s.detail else 190, 62 if s.detail else 58)
    return s.done()


def game(size):
    """A pocket compass."""
    s, c = Sheet(size), (500, 552)
    ring = lambda r, cy=c[1], cx=c[0]: s.mask([(cx + r * math.cos(a), cy + r * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 180)])
    loop = ImageChops.subtract(ring(98, 116), ring(54, 116)); s.shadow(loop); s.fill(loop, BRASS, 0.2, 0.5)
    outer = ring(404); s.shadow(outer); s.fill(outer, BRASS, 0.22, 0.9, 31, 0.30)
    inner = ring(337 if s.detail else 318); s.fill(inner, LEATHER, 0.2, -0.4, 33)
    face = ring(318 if s.detail else 298); s.fill(face, PAPER, 0.10, 0.12, 35, 0.20)
    for i in range(0, 360, 30 if s.detail else 90):
        if size < 32: break
        a, main = math.radians(i), i % 90 == 0
        r0, r1 = 288, 226 if main else 256
        s.pen([(c[0] + r0 * math.sin(a), c[1] - r0 * math.cos(a)), (c[0] + r1 * math.sin(a), c[1] - r1 * math.cos(a))], 24 if main else 13, INK, i)
    a = 38; wide = 66 if s.detail else 92; long = 240 if s.detail else 264
    for sign, colour in ((1, RED), (-1, INK)):
        half = turned([(c[0] - wide, c[1]), (c[0], c[1] - sign * long), (c[0] + wide, c[1])], a, c)
        m = s.mask(half); s.shadow(m, 4, 8, 6, 0.35); s.fill(m, colour, 0.15, 0.2, 41)
    if s.detail: s.fill(ring(30), BRASS, 0.1, 0.4)
    return s.done()


def write_ico(path, pictures):
    """Bitmaps for the small sizes and a PNG for 256 pixels, which every Windows reads."""
    entries, data = b"", b""
    offset = 6 + 16 * len(pictures)
    for picture in pictures:
        size = picture.width
        if size >= 256:
            buffer = io.BytesIO()
            picture.save(buffer, "PNG")
            block = buffer.getvalue()
        else:
            red, green, blue, alpha = picture.transpose(Image.FLIP_TOP_BOTTOM).split()
            pixels = Image.merge("RGBA", (blue, green, red, alpha)).tobytes()
            # The old one-bit mask: all zero, the pictures have an alpha channel.
            block = (struct.pack("<IiiHHIIiiII", 40, size, 2 * size, 1, 32, 0, len(pixels), 0, 0, 0, 0)
                     + pixels + bytes((size + 31) // 32 * 4 * size))
        entries += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(block), offset + len(data))
        data += block
    path.write_bytes(struct.pack("<HHH", 0, 1, len(pictures)) + entries + data)


def main():
    ASSETS.mkdir(exist_ok=True)
    for name, draw in (("launcher", launcher), ("game", game)):
        pictures = [draw(size) for size in SIZES]
        for picture in pictures:
            picture.save(ASSETS / f"{name}-{picture.width}.png", optimize=True)
        if name == "launcher":
            write_ico(ASSETS / "launcher.ico", pictures)
            large = [draw(size) for size in (512, 1024)]
            large[-1].save(ASSETS / "launcher.icns", append_images=[*pictures, *large[:-1]])
    for name, draw in (("notebook", launcher), ("compass", game)):
        draw(512).save(ASSETS / f"discord-{name}.png", optimize=True)
    for path in sorted(ASSETS.iterdir()):
        print(f"{path.name:20} {path.stat().st_size:8}")


if __name__ == "__main__":
    main()
