"""The papers on the launcher's table, drawn by us: the map, the notebook, the passport and its
stamps, the photos, the telegram and the postcard.

    python tools/launcher_papers.py FOLDER

tools/launcher_art.py calls this first and hands the folder to Blender. Writing that depends on
the language is not in here: the launcher writes it onto the papers itself.
"""

import math
import random
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parent.parent
FONTS, SOURCES = ROOT / "third_party" / "fonts", ROOT / "assets" / "launcher" / "sources"
BROWN = (46, 28, 14)
MAP = (3072, 2048)
STAMP = (760, 560)


def font(name, size):
    return ImageFont.truetype(str(FONTS / f"{name}.ttf"), size)


def clouds(width, height, cell, seed, octaves=5):
    rng, total, share = np.random.default_rng(seed), np.zeros((height, width), "float32"), 0.5
    for octave in range(octaves):
        size = max(2, cell / 2 ** octave)
        grid = rng.random((int(height / size) + 3, int(width / size) + 3)).astype("float32")
        total += share * np.asarray(Image.fromarray(grid).resize((width, height), Image.BICUBIC))
        share *= 0.5
    return total


def paper(width, height, colour, seed, edge=0.35, rings=3):
    """Old paper: blotches, a dark edge, and rings that a wet mug left."""
    blotch, fibre = clouds(width, height, width / 5, seed), clouds(width, height, 14, seed + 1, 3)
    y, x = np.mgrid[0:height, 0:width]
    rim = np.minimum(np.minimum(x, width - x), np.minimum(y, height - y)) / min(width, height)
    light = (1 - 0.36 * np.clip((blotch - 0.42) * 2.4, 0, 1) - 0.10 * (fibre - 0.45)) * (
        1 - edge * np.exp(-rim * 16) * (0.5 + blotch))
    rng = random.Random(seed)
    for _ in range(rings):
        cx, cy, radius = rng.uniform(0.1, 0.9) * width, rng.uniform(0.1, 0.9) * height, rng.uniform(0.05, 0.10) * width
        away = np.hypot(x - cx, y - cy) / radius + 0.25 * (blotch - 0.5)
        light *= 1 - 0.13 * np.exp(-((away - 1) / 0.05) ** 2) - 0.045 * (away < 1)
    # What is darker is browner too.
    tint = np.array([1, 0.985, 0.95]) ** (1 + (1 - light[..., None]) * 2.5)
    return Image.fromarray(np.clip(np.array(colour, "float32") * light[..., None] * tint, 0, 255).astype("uint8"))


def print_on(sheet, mask, colour, strength=0.92, seed=9, wear=0.35):
    """The mask in this colour, thinner where the paper took less of it."""
    worn = np.clip((clouds(*sheet.size, 30, seed, 3) - 0.4) * 3, 0, 1)
    share = (np.asarray(mask, "float32") / 255 * strength * (1 - wear * worn))[..., None]
    mixed = np.asarray(sheet, "float32") * (1 - share) + np.array(colour, "float32") * share
    return Image.fromarray(mixed.astype("uint8"))


def shade(sheet, light):
    return Image.fromarray(np.clip(np.asarray(sheet, "float32") * light, 0, 255).astype("uint8"))


def curve(points, steps=24, closed=False):
    """Catmull-Rom: through every point."""
    points = [np.array(point, float) for point in points]
    count, line = len(points), []

    def at(i):
        return points[i % count] if closed else points[min(max(i, 0), count - 1)]

    for k in range(count if closed else count - 1):
        a, b, c, d = at(k - 1), at(k), at(k + 1), at(k + 2)
        for i in range(steps):
            t = i / steps
            line.append(tuple(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t
                                     + (3 * b - a - 3 * c + d) * t ** 3)))
    return line if closed else [*line, tuple(points[-1])]


def shaky(points, rng, by):
    return [(x + rng.uniform(-by, by), y + rng.uniform(-by, by)) for x, y in points]


def mountain(draw, rng, x, y, s):
    ridge = [(x - s, y), (x - .45 * s, y - .75 * s), (x - .2 * s, y - .62 * s), (x, y - 1.25 * s),
             (x + .28 * s, y - .7 * s), (x + .5 * s, y - .82 * s), (x + s, y)]
    draw.line(shaky(ridge, rng, 3), fill=255, width=8, joint="curve")
    for i in range(9):
        t = i / 9
        draw.line([(x + .02 * s + t * .55 * s, y - 1.2 * s + t * s),
                   (x - .10 * s + t * .52 * s, y - .85 * s + t * .86 * s)], fill=190, width=4)


def tree(draw, x, y, s):
    for i in range(5):
        a = math.pi + i * math.pi / 4
        cx, cy = x + math.cos(a) * s * .5, y - s + math.sin(a) * s * .35
        draw.arc((cx - s * .4, cy - s * .35, cx + s * .4, cy + s * .45), 160, 380, fill=230, width=5)
    draw.line((x, y - s * .6, x, y), fill=230, width=6)


def palm(draw, x, y, s):
    top = (x + .28 * s, y - 1.1 * s)
    draw.line(curve([(x, y), (x + .1 * s, y - .6 * s), top]), fill=240, width=8)
    for i in range(7):
        a = -math.pi * i / 6
        end = (top[0] + math.cos(a) * s * .62, top[1] + math.sin(a) * s * .30 + .20 * s)
        bend = ((top[0] + end[0]) / 2, min(top[1] - .12 * s, end[1]) - .06 * s)
        draw.line(curve([top, bend, end]), fill=235, width=6)


def temple(draw, x, y, s):
    for i in range(5):
        w = s * (1 - .17 * i)
        draw.rectangle((x - w, y - (i + 1) * s * .2, x + w, y - i * s * .2), outline=255, width=7)
    draw.rectangle((x - .2 * s, y - 1.26 * s, x + .2 * s, y - s), outline=255, width=7)
    for side in (-1, 1):
        draw.line((x + side * .12 * s, y, x + side * .06 * s, y - s), fill=255, width=5)


def wind_rose(draw, x, y):
    for k in range(16):
        a, length = k * math.pi / 8, 150 if k % 4 == 0 else 105 if k % 2 == 0 else 60
        tip = (x + length * math.sin(a), y - length * math.cos(a))
        for side, solid in ((.39, True), (-.39, False)):
            foot = (x + 26 * math.sin(a + side), y - 26 * math.cos(a + side))
            if solid:
                draw.polygon([tip, foot, (x, y)], fill=235)
            else:
                draw.line([tip, foot, (x, y)], fill=235, width=4)
    draw.ellipse((x - 118, y - 118, x + 118, y + 118), outline=210, width=5)


COAST = [(330, 980), (380, 640), (640, 430), (980, 420), (1180, 300), (1560, 360), (1900, 250), (2300, 340),
         (2620, 560), (2740, 900), (2640, 1230), (2700, 1480), (2380, 1720), (1980, 1690), (1680, 1820),
         (1260, 1760), (900, 1800), (560, 1640), (430, 1330)]
WAY = [(520, 1420), (700, 1330), (860, 1170), (1010, 1010), (1240, 1130), (1420, 1150), (1620, 1040),
       (1790, 1100), (1890, 1300), (2080, 1330), (2200, 1190), (2320, 1060)]


def draw_map():
    width, height = MAP
    rng, mask = random.Random(5), Image.new("L", MAP, 0)
    draw = ImageDraw.Draw(mask)
    coast = shaky(curve(COAST, 30, True), rng, 3.2)
    draw.line([*coast, coast[0]], fill=255, width=11, joint="curve")
    for k in range(1, 5):
        wave = [(1540 + (x - 1540) * (1 + .024 * k), 1030 + (y - 1030) * (1 + .034 * k)) for x, y in coast]
        draw.line([*wave, wave[0]], fill=130 - 22 * k, width=3)
    for place in ((1010, 760, 120), (1190, 700, 150), (1370, 780, 115), (1110, 860, 90), (2230, 640, 110),
                  (2370, 700, 130), (2140, 730, 80)):
        mountain(draw, rng, *place)
    for count, x, y, wide, high, size in ((60, 720, 1260, 330, 230, 48), (34, 1980, 1420, 260, 150, 46)):
        for _ in range(count):
            a, away = rng.random() * 2 * math.pi, rng.random() ** .5
            tree(draw, x + wide * away * math.cos(a), y + high * away * math.sin(a), size)
    for x, y in ((520, 800), (610, 740), (1480, 560), (1610, 520), (2520, 1010), (2470, 1120), (1390, 1610),
                 (1500, 1640), (2360, 1560)):
        palm(draw, x, y, 82)
    for place in ((2330, 1230, 120), (1650, 960, 84), (880, 1080, 64)):
        temple(draw, *place)
    river = curve([(1240, 790), (1330, 960), (1240, 1120), (1360, 1280), (1300, 1470), (1420, 1620), (1380, 1800)])
    for side in (-13, 13):
        draw.line([(x + side, y) for x, y in river], fill=210, width=5)
    for x, y in ((180, 300), (260, 1700), (2860, 1650), (2850, 300), (1700, 1940), (140, 1200)):
        for k in range(3):
            crest = [(x + i * 34, y + k * 26 + (9 if i % 2 else -9)) for i in range(5)]
            draw.line(curve(crest), fill=170, width=5)
    wind_rose(draw, 250, 250)
    for i, x in enumerate((2690, 2790, 2890)):
        draw.arc((x - 46, 1720 - 20 * i, x + 46, 1812), 180, 360, fill=230, width=11)
    draw.line(curve([(2936, 1770), (2975, 1700), (2960, 1650), (2925, 1650)]), fill=230, width=11)
    for inset, grey, thick in ((60, 200, 8), (82, 160, 3)):
        draw.rectangle((inset, inset, width - inset, height - inset), outline=grey, width=thick)

    sheet = print_on(paper(*MAP, (206, 170, 112), 3, .55, 5), mask.filter(ImageFilter.GaussianBlur(1)), BROWN)
    land = Image.new("L", MAP, 0)
    ImageDraw.Draw(land).polygon(coast, fill=255)
    water = ImageChops.invert(land)
    water = ImageChops.multiply(water.filter(ImageFilter.GaussianBlur(50)), water.point(lambda v: v * 130 // 255))
    sheet = print_on(sheet, water, (70, 96, 92), .75, 4, .2)
    light = np.ones((height, width, 1), "float32")
    for count, size, axis in ((4, width, 1), (2, height, 0)):
        for k in range(1, count):
            away = np.arange(size) - k * size // count
            fold = 1 - .20 * np.exp(-(away / 5) ** 2) + .06 * np.exp(-((np.abs(away) - 9) / 6) ** 2)
            light *= fold[None, :, None] if axis else fold[:, None, None]
    return shade(sheet, light)


def draw_way():
    """Red where the way to the treasure is, green how far along it, blue the cross at its end."""
    line = np.array(curve(WAY, 60))
    along = np.r_[0, np.cumsum(np.hypot(*np.diff(line, axis=0).T))]
    along /= along[-1]
    picture = Image.new("RGB", MAP, 0)
    draw = ImageDraw.Draw(picture)
    for dash in range(34):
        inside = [i for i in range(len(line)) if dash <= along[i] * 34 <= dash + .62]
        if len(inside) > 1:
            dashes = line[inside]
            ahead = np.gradient(dashes, axis=0)
            aside = 8.5 * np.stack([-ahead[:, 1], ahead[:, 0]], -1) / np.hypot(*ahead.T)[:, None]
            edge = np.concatenate([dashes + aside, (dashes - aside)[::-1]])
            draw.polygon([tuple(point) for point in edge], fill=(255, int(255 * along[inside[0]]), 0))
    x, y = WAY[-1]
    for side in (-1, 1):
        draw.line((x - 44, y - 4 - 44 * side, x + 44, y - 4 + 44 * side), fill=(0, 0, 255), width=22)
    return picture


def draw_notebook():
    size, rng = (2400, 1640), random.Random(5)
    away = np.abs(np.arange(size[0]) - size[0] / 2)
    sheet = shade(paper(*size, (222, 199, 150), 12, .45, 4),
                  (1 - .45 * np.exp(-away / 38) - .12 * np.exp(-away / 160))[None, :, None])
    mask = Image.new("L", size, 0)
    draw = ImageDraw.Draw(mask)
    for text, y in (("THE FOUND", 120), ("EXPEDITION", 290)):
        draw.text((130, y), text, font=font("heading", 150), fill=255)
    draw.line(shaky([(130, 482), (500, 474), (1010, 480)], rng, 3), fill=255, width=9)
    # The medal of the table, as somebody sketched it.
    x, y, r = 570, 1130, 300
    for share, grey, thick in ((1, 240, 9), (.66, 230, 7), (.42, 230, 7)):
        draw.ellipse((x - r * share, y - r * share, x + r * share, y + r * share), outline=grey, width=thick)
    for i in range(20):
        c, s = math.cos(i * math.pi / 10), math.sin(i * math.pi / 10)
        draw.line((x + r * .44 * c, y + r * .44 * s, x + r * .64 * c, y + r * .64 * s), fill=220, width=5)
    for i in range(8):
        a = i * math.pi / 4
        draw.polygon([(x + r * q * math.cos(a + b), y + r * q * math.sin(a + b))
                      for q, b in ((.95, 0), (.68, .14), (.68, -.14))], outline=230, width=6)
    for side in (-1, 1):
        draw.ellipse((x + side * 48 - 28, y - 40, x + side * 48 + 28, y), outline=240, width=6)
    draw.rectangle((x - 52, y + 34, x + 52, y + 72), outline=240, width=6)
    draw.line((x, y - 10, x - 12, y + 18, x + 12, y + 18), fill=240, width=6)
    for i in range(5):
        draw.line((x - r - 90 + i * 12, y + r - 10 + i * 14, x + r + 90 - i * 16, y + r - 14 + i * 14), fill=120, width=4)
    return print_on(sheet, mask, (40, 26, 16))


def draw_passport():
    size = (1900, 1300)
    away = np.abs(np.arange(size[0]) - size[0] / 2)
    sheet = shade(paper(*size, (196, 204, 186), 21, .35, 2), (1 - .4 * np.exp(-away / 26))[None, :, None])
    mask = Image.new("L", size, 0)
    draw = ImageDraw.Draw(mask)
    for y in range(0, size[1], 26):
        draw.line(curve([(k * 95, y + 10 * math.sin(k * 1.1 + y * .05)) for k in range(21)], 6), fill=46, width=2)
    return print_on(sheet, mask, (60, 110, 96), .8)


def draw_stamps():
    """The four in one grey picture, in the order of discs[] in runtime/disc.c. White is ink."""
    sheet = Image.new("L", (2 * STAMP[0], 2 * STAMP[1]), 0)
    stamps = (("rectangle", "Deutschland", "Deutsch"), ("circle", "Europe", "English"), ("hexagon", "USA", "English"),
              ("oval", "France", "Français"))
    for index, (shape, name, language) in enumerate(stamps):
        mask = Image.new("L", STAMP, 0)
        draw = ImageDraw.Draw(mask)
        if shape == "rectangle":
            draw.rounded_rectangle((60, 90, 700, 470), 34, outline=255, width=15)
            draw.rounded_rectangle((88, 118, 672, 442), 20, outline=255, width=6)
        elif shape == "hexagon":
            for share, thick in ((1, 15), (.91, 6)):
                draw.polygon([(380 + 350 * share * math.cos(k * math.pi / 3), 280 + 255 * share * math.sin(k * math.pi / 3))
                              for k in range(6)], outline=255, width=thick)
        else:
            left, top, right, bottom = (120, 20, 640, 540) if shape == "circle" else (30, 80, 730, 480)
            draw.ellipse((left, top, right, bottom), outline=255, width=15)
            draw.ellipse((left + 30, top + 29, right - 30, bottom - 29), outline=255, width=6)
        size = 112
        while draw.textlength(name, font=font("heading", size)) > (430 if shape == "circle" else 530):
            size -= 4
        draw.text((380, 262), name, font=font("heading", size), fill=255, anchor="mm")
        draw.text((380, 360), language, font=font("typewriter", 50), fill=255, anchor="mm")
        draw.text((380, 170), "PITFALL", font=font("typewriter", 44), fill=255, anchor="mm")
        worn = np.clip((clouds(*STAMP, 30, 31 + index, 3) - .4) * 3, 0, 1)
        sheet.paste(Image.fromarray((np.asarray(mask) * .86 * (1 - .75 * worn)).astype("uint8")),
                    (index % 2 * STAMP[0], index // 2 * STAMP[1]))
    return sheet


def draw_photo(index):
    sheet = paper(1640, 1920, (232, 222, 200), 60 + index, .2, 1)
    picture = np.asarray(Image.open(SOURCES / f"photo-{index + 1}.jpg").convert("RGB"), "float32") * .88 + 18
    grey = picture.mean(-1, keepdims=True)
    picture = (grey + (picture - grey) * .8) * np.array([1.05, 1, .86])
    sheet.paste(Image.fromarray(np.clip(picture, 0, 255).astype("uint8")), (120, 120))
    mask = Image.new("L", sheet.size, 0)
    ImageDraw.Draw(mask).text((132, 1432), str(index + 1), font=font("heading", 340), fill=235)
    return print_on(sheet, mask, (40, 28, 20))


def draw_telegram():
    sheet, mask = paper(1300, 900, (226, 204, 150), 41, .4, 1), Image.new("L", (1300, 900), 0)
    draw = ImageDraw.Draw(mask)
    draw.rectangle((50, 50, 1250, 850), outline=255, width=7)
    draw.line((50, 235, 1250, 235), fill=255, width=6)
    return print_on(sheet, mask, (30, 26, 24))


def draw_postcard():
    sheet, mask = paper(1500, 900, (220, 196, 150), 90, .5, 2), Image.new("L", (1500, 900), 0)
    draw = ImageDraw.Draw(mask)
    draw.line((750, 120, 750, 800), fill=200, width=5)
    draw.rectangle((1230, 110, 1400, 320), outline=255, width=8)
    for i in range(4):
        draw.line((840, 470 + i * 85, 1390, 470 + i * 85), fill=150, width=5)
    return print_on(sheet, mask, (36, 40, 90))


def main():
    folder = Path(sys.argv[1])
    folder.mkdir(parents=True, exist_ok=True)
    pictures = {"map": draw_map(), "way": draw_way(), "notebook": draw_notebook(), "passport": draw_passport(),
                "telegram": draw_telegram(), "postcard": draw_postcard(), "stamps": draw_stamps(),
                "card": paper(1900, 1460, (224, 202, 156), 101, .42, 3)}
    for name, picture in pictures.items():
        picture.save(folder / f"{name}.png")
    for index in range(4):
        draw_photo(index).save(folder / f"photo-{index}.png")


if __name__ == "__main__":
    main()
