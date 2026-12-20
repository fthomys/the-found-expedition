"""Draw the pictures of the Windows installer and the Mac disk image: python tools/package_art.py

Paper, ink and map are the launcher's (runtime/launcher/ui.c), drawn by us. Into assets/:

    installer-map.png, installer-page.png    the page with the map, and one without it
    installer-route-01.png and so on         how far the way to the cross is, laid over the
                                             map as the installation goes on
    installer-end-en.png, -de.png            all of the way, and the stamp
    dmg-background.png, dmg-background@2x.png    where the app is dragged to the cross

Needs Pillow and numpy; only for changing the pictures, the packages read the files.
"""

import math
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parent.parent
ASSETS, FONTS = ROOT / "assets", ROOT / "third_party" / "fonts"
INK, PENCIL, RED = (41, 31, 20), (110, 92, 70), (176, 40, 22)
# Drawn larger and scaled down at the end, for smooth lines.
OVER = 2
ROUTE_STEPS = 24


def speck(x, y, seed):
    """From 0 to 1, the same for the same place."""
    with np.errstate(over="ignore"):
        h = (x.astype("uint32") * np.uint32(374761393) + y.astype("uint32") * np.uint32(668265263)
             + np.uint32(seed * 2246822519 & 0xFFFFFFFF))
        h = (h ^ (h >> np.uint32(13))) * np.uint32(1274126177)
        return ((h ^ (h >> np.uint32(16))) & np.uint32(0xFFFF)).astype("float32") / 65535


def noise(x, y, seed):
    x, y = np.asarray(x, "float32"), np.asarray(y, "float32")
    ix, iy = np.floor(x).astype("int64"), np.floor(y).astype("int64")
    u, v = x - ix, y - iy
    u, v = u * u * (3 - 2 * u), v * v * (3 - 2 * v)
    above = speck(ix, iy, seed) * (1 - u) + speck(ix + 1, iy, seed) * u
    below = speck(ix, iy + 1, seed) * (1 - u) + speck(ix + 1, iy + 1, seed) * u
    return above * (1 - v) + below * v


def clouds(x, y, seed):
    return 0.5 * noise(x, y, seed) + 0.3 * noise(2 * x, 2 * y, seed + 1) + 0.2 * noise(4 * x, 4 * y, seed + 2)


def ramp(low, high, x):
    t = np.clip((x - low) / (high - low), 0, 1)
    return t * t * (3 - 2 * t)


def smooth(points, steps=24):
    """A curve through the points."""
    p = [np.array(point, "float64") for point in points]
    p, out = [p[0], *p, p[-1]], []
    for a, b, c, d in zip(p, p[1:], p[2:], p[3:]):
        for t in np.linspace(0, 1, steps, endpoint=False):
            out.append(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t ** 2
                              + (3 * b - a - 3 * c + d) * t ** 3))
    return np.array([*out, p[-1]])


def font(name, size):
    return ImageFont.truetype(str(FONTS / f"{name}.ttf"), round(size))


class Page:
    """A picture in design pixels; `scale` of them are one pixel of the result."""

    def __init__(self, width, height, scale=2, clear=False):
        self.width, self.height, self.scale, self.k = width, height, scale, scale * OVER
        self.clear = clear
        # Without ink it is ink-coloured and transparent, so that edges have no bright seam.
        self.image = Image.new("RGBA", (width * self.k, height * self.k), (*RED, 0) if clear else (0, 0, 0, 255))

    def grid(self):
        y, x = np.mgrid[0:self.height * self.scale, 0:self.width * self.scale].astype("float32") / self.scale
        return x, y

    def surface(self, rgb, alpha=None):
        def full(values):
            values = (np.clip(values, 0, 1) * 255).astype("uint8")
            return Image.fromarray(values).resize(self.image.size, Image.BICUBIC)
        self.image.paste(full(np.stack(rgb, -1)), (0, 0), None if alpha is None else full(alpha))

    def desk(self):
        x, y = self.grid()
        board = np.floor(y / 124)
        seam = ramp(0, 3, y % 124) * ramp(0, 3, 124 - y % 124)
        grain = clouds(x / 90 + board * 17, y / 5, 40)
        dx, dy = x / self.width - 0.5, y / self.height - 0.5
        light = (0.72 + 0.45 * grain) * (0.55 + 0.45 * seam) * (1.1 - 1.1 * (dx * dx + dy * dy))
        self.surface((0.235 * light, 0.175 * light, 0.115 * light))

    def paper(self, left, top, right, bottom, fold=None, cover=0):
        """A page, or two with a fold between them, on `cover` pixels of leather."""
        x, y = self.grid()
        tear = 2.5 * (clouds(x / 7, y / 7, 7) - 0.5)
        page = np.minimum.reduce([x - left + tear, right + tear - x, y - top - tear, bottom + tear - y])
        if cover:
            edge = np.minimum.reduce([x - left, right - x, y - top, bottom - y]) + cover
            self.surface((x * 0, x * 0, x * 0), 0.5 * (1 - ramp(0, 24, -edge)))
            light = 0.75 + 0.5 * clouds(x / 6, y / 6, 60)
            self.surface((0.27 * light, 0.155 * light, 0.085 * light), ramp(0, 1.5, edge))
        stain = ramp(0.62, 0.8, clouds(x / 130, y / 130, 21))
        worn = 1 - 0.16 * (1 - ramp(0, 34, page)) * (0.5 + clouds(x / 30, y / 30, 3))
        light = worn * (0.965 + 0.07 * clouds(x / 3, y / 9, 9)) * (1 - 0.09 * stain)
        if fold:
            side = np.abs(x - fold)
            light = light * (1 - 0.42 * np.exp(-side / 16) - 0.10 * np.exp(-side / 70))
        self.surface((0.925 * light, (0.868 - 0.02 * stain) * light, (0.742 - 0.06 * stain) * light),
                     ramp(0, 1.5, page))

    def stroke(self, points, width, colour=INK):
        """A line as a pen leaves it, thicker and thinner."""
        p = np.array(points, "float64")
        if len(p) < 2:
            return
        d = np.gradient(p, axis=0)
        d /= np.maximum(np.hypot(d[:, 0], d[:, 1]), 1e-6)[:, None]
        normal = np.stack([-d[:, 1], d[:, 0]], 1)
        half = width * (0.36 + 0.28 * noise(p[:, 0] / 9, p[:, 1] / 9, 5))[:, None]
        draw = ImageDraw.Draw(self.image)
        draw.polygon([tuple(q) for q in np.concatenate([p + normal * half, (p - normal * half)[::-1]]) * self.k],
                     fill=colour)
        for (x, y), r in ((p[0], half[0][0]), (p[-1], half[-1][0])):
            draw.ellipse([v * self.k for v in (x - r, y - r, x + r, y + r)], fill=colour)

    def line(self, x0, y0, x1, y1, width, colour=INK):
        length = math.hypot(x1 - x0, y1 - y0)
        t = np.linspace(0, 1, max(2, int(length / 5) + 2))
        off = 2.4 * (noise(x0 + t * length / 45, np.full_like(t, y0 * 0.7 + 3), 11) - 0.5) / length
        self.stroke(np.stack([x0 + t * (x1 - x0) - off * (y1 - y0), y0 + t * (y1 - y0) + off * (x1 - x0)], 1),
                    width, colour)

    def dashes(self, points, width, colour, done=1.0):
        """A dashed way, or as much of it as is done."""
        line = smooth(points)
        at = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(line, axis=0).T))])
        for dash in np.arange(0, at[-1] - 2, 19):
            inside = line[(at >= dash) & (at <= min(dash + 11, done * at[-1]))]
            self.stroke(inside, width, colour)

    def cross(self, x, y, size, width, colour=RED):
        self.line(x - size, y - size * 0.9, x + size, y + size, width, colour)
        self.line(x + size * 0.95, y - size, x - size * 0.9, y + size * 0.95, width, colour)

    def text(self, x, y, text, size, colour=INK, face="hand", anchor="la", angle=0):
        box = Image.new("L", self.image.size)
        ImageDraw.Draw(box).multiline_text((x * self.k, y * self.k), text, 255, font(face, size * self.k), anchor,
                                           spacing=size * 0.32 * self.k)
        if angle:
            box = box.rotate(angle, Image.BICUBIC, center=(x * self.k, y * self.k))
        self.image.paste(colour, (0, 0), box)

    def palm(self, x, y, size=1.0):
        s = size
        self.stroke(smooth([(x, y), (x + 2 * s, y - 12 * s), (x + 6 * s, y - 24 * s)]), 2 * s ** 0.5)
        for k in range(-2, 3):
            self.stroke(smooth([(x + 6 * s, y - 24 * s), (x + (6 + 6 * k) * s, y - (31 - 1.5 * abs(k)) * s),
                                (x + (6 + 10 * k) * s, y - (22 + 4 * (2 - abs(k))) * s)]), 1.6 * s ** 0.5)

    def peak(self, x, y, width, height):
        top = x + width * 0.48
        self.line(x, y, top, y - height, 2)
        self.line(top, y - height, x + width, y, 2)
        for k in range(1, 4):
            self.line(top + 5 * k, y - height + 8 * k, top + 1.5 * k, y - height + 11 * k, 1, PENCIL)

    def wave(self, x, y):
        self.stroke(smooth([(x + 8 * i, y - 5 * (i % 2)) for i in range(5)]), 1.3, PENCIL)

    def stamp(self, x, y, title, below, angle):
        """A rubber stamp, with ink missing here and there."""
        k, side = self.k, 420 * self.k
        c = side / 2
        layer = Image.new("L", (side, side))
        draw = ImageDraw.Draw(layer)
        for shrink, width in ((0, 5), (9, 2)):
            draw.rounded_rectangle([c - (132 - shrink) * k, c - (46 - shrink) * k, c + (132 - shrink) * k,
                                    c + (46 - shrink) * k], 11 * k, outline=255, width=width * k)
        size = 40 * k
        while font("title", size).getlength(title) > 226 * k:
            size -= k / 2
        draw.text((c, c - 12 * k), title, 255, font("title", size), "mm")
        draw.text((c, c + 23 * k), below, 255, font("title", 17 * k), "mm")
        yy, xx = np.mgrid[0:side, 0:side].astype("float32") / k
        worn = ramp(0.28, 0.42, clouds(xx / 5, yy / 5, 77)) * (0.74 + 0.26 * clouds(xx / 40, yy / 40, 78))
        layer = Image.fromarray((np.asarray(layer) * worn * 0.92).astype("uint8")).rotate(angle, Image.BICUBIC)
        mask = Image.new("L", self.image.size)
        mask.paste(layer, (int(x * k - c), int(y * k - c)))
        self.image.alpha_composite(Image.merge("RGBA", (*Image.new("RGB", mask.size, RED).split(), mask)))

    def note(self, x, y, text, angle):
        """A slip of paper, taped on."""
        k = self.k
        slip = Image.new("RGBA", (300 * k, 100 * k), (250, 240, 178, 0))
        draw = ImageDraw.Draw(slip)
        draw.rectangle([6 * k, 12 * k, 292 * k, 88 * k], fill=(250, 240, 178, 255))
        draw.multiline_text((20 * k, 20 * k), text, INK, font("hand", 15.5 * k), spacing=4 * k)
        draw.polygon([(120 * k, 4 * k), (178 * k, 2 * k), (180 * k, 20 * k), (122 * k, 22 * k)], fill=(226, 214, 180, 255))
        slip = slip.rotate(angle, Image.BICUBIC, expand=True)
        shade = Image.new("L", self.image.size)
        shade.paste(slip.getchannel("A").point(lambda v: v * 70 // 255), (int((x + 3) * k), int((y + 4) * k)))
        self.image.paste((30, 20, 10), (0, 0), shade.filter(ImageFilter.GaussianBlur(4 * k)))
        self.image.paste(slip, (int(x * k), int(y * k)), slip)

    def save(self, name, scale=None):
        scale = scale or self.scale
        picture = self.image.resize((self.width * scale, self.height * scale), Image.LANCZOS)
        if not self.clear:
            # 256 colours are enough, at a third of the size. The little red there is would be
            # lost among the paper's browns without a strip of it for the choice.
            picture = picture.convert("RGB")
            choice = Image.new("RGB", (picture.width, picture.height * 5 // 4))
            choice.paste(picture)
            paper = np.array(picture.getpixel((picture.width // 2, picture.height // 2)), "float32")
            for step in range(16):
                colour = tuple(int(v) for v in paper + (np.array(RED) - paper) * step / 15)
                choice.paste(colour, (picture.width * step // 16, picture.height, picture.width, choice.height))
            picture = picture.quantize(palette=choice.quantize(256, Image.MEDIANCUT), dither=Image.NONE)
        picture.save(ASSETS / name, optimize=True)


# The size Inno Setup shows behind its pages at 100 %, and what it recommends for sharp ones.
INSTALLER = (596, 432)
WAY = [(318, 312), (354, 290), (347, 246), (388, 217), (439, 241), (468, 289), (516, 276), (533, 213)]
COAST = [(298, 197), (330, 156), (388, 147), (428, 162), (480, 142), (533, 160), (567, 204), (552, 254), (565, 300),
         (527, 342), (464, 336), (417, 358), (361, 344), (312, 333), (293, 289), (307, 244), (298, 197)]


def installer():
    for name in ("page", "map"):
        page = Page(*INSTALLER)
        page.paper(-12, -12, INSTALLER[0] + 12, INSTALLER[1] + 12)
        page.text(30, 20, "The Found Expedition", 32, face="title")
        page.line(30, 62, 330, 59, 2.2)
        if name == "page":
            page.palm(538, 372, 1.5)
            page.palm(562, 378, 1.1)
            for x, y in ((470, 378), (508, 388), (446, 392)):
                page.wave(x, y)
        else:
            page.stroke(smooth(COAST), 2.2)
            for x, y, width, height in ((379, 198, 38, 33), (408, 187, 36, 26), (437, 204, 42, 33)):
                page.peak(x, y, width, height)
            for x, y in ((334, 213), (401, 309), (424, 320), (543, 309), (323, 276)):
                page.palm(x, y, 0.92)
            for x, y in ((285, 371), (494, 375), (545, 129), (278, 140)):
                page.wave(x, y)
            page.dashes(WAY, 2, PENCIL)
            page.cross(533, 204, 9, 3.5)
        page.save(f"installer-{name}.png")
    for step in range(1, ROUTE_STEPS + 1):
        page = Page(*INSTALLER, clear=True)
        page.dashes(WAY, 3.5, (*RED, 255), step / ROUTE_STEPS)
        page.save(f"installer-route-{step:02}.png")
    for language, title in (("en", "APPROVED"), ("de", "GENEHMIGT")):
        page = Page(*INSTALLER, clear=True)
        page.dashes(WAY, 3.5, (*RED, 255))
        page.stamp(430, 268, title, "The Found Expedition", 10)
        page.save(f"installer-end-{language}.png")


def disk_image():
    """tools/package.py puts the app at (176, 226) and the Applications folder at (548, 226)."""
    page = Page(720, 470)
    page.desk()
    page.paper(24, 22, 696, 448, fold=360, cover=10)
    page.text(56, 44, "The Found Expedition", 29, face="title")
    page.line(56, 82, 326, 80, 2.2)
    page.dashes([(246, 236), (292, 262), (330, 226), (392, 196), (428, 236), (470, 250)], 3.4, RED)
    for x, y, size in ((300, 222, 1.0), (322, 300, 0.9), (436, 318, 0.9)):
        page.palm(x, y, size)
    page.peak(392, 168, 44, 34)
    page.peak(424, 170, 40, 28)
    for x, y in ((268, 318), (470, 350), (610, 344)):
        page.wave(x, y)
    page.cross(548, 222, 72, 9)
    page.text(536, 50, "Drag the notebook\nonto the cross", 24, RED, anchor="ma", angle=3)
    page.stroke(smooth([(622, 92), (644, 112), (634, 142)]), 2.2, RED)
    page.line(634, 142, 626, 131, 2.2, RED)
    page.line(634, 142, 645, 134, 2.2, RED)
    page.note(44, 336, "macOS will not open it the first time? Then:\nSystem Settings, Privacy & Security,\n"
              "\"Open Anyway\".", 1.6)
    page.save("dmg-background.png", 1)
    page.save("dmg-background@2x.png", 2)


if __name__ == "__main__":
    installer()
    disk_image()
    for path in sorted([*ASSETS.glob("installer-*.png"), *ASSETS.glob("dmg-*.png")]):
        print(f"{path.name:28} {path.stat().st_size:8}")
