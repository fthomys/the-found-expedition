"""The papers on the launcher's table, drawn by us: the map, the notebook, the passport and its
stamps, the photos, the telegram, the postcard, the page from the fire and the relief of the coins.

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


# The outline of Discord's logo and its eyes, on a field of 24x24. It is their trademark: it stays in its own shape and
# stands for nothing but the way to the Discord server (LEGAL.md).
DISCORD = (
    [(20.32, 4.37), (18.73, 3.72), (17.92, 3.45), (16.27, 3.02), (15.43, 2.85), (15.35, 2.89), (15.27, 3.04), (14.75, 4.14),
     (13.36, 3.99), (11.99, 3.93), (10.62, 3.99), (9.26, 4.14), (8.72, 3.04), (8.64, 2.89), (8.56, 2.85), (6.89, 3.22),
     (6.07, 3.45), (4.46, 4.03), (3.66, 4.38), (2.58, 6.14), (1.72, 7.86), (1.05, 9.58), (0.55, 11.29), (0.22, 12.99),
     (0.04, 14.69), (0.0, 16.38), (0.1, 18.06), (0.13, 18.11), (0.9, 18.65), (1.66, 19.14), (3.16, 19.97), (4.65, 20.63),
     (6.12, 21.14), (6.21, 21.12), (6.71, 20.39), (7.43, 19.12), (7.44, 19.06), (7.39, 19.02), (6.67, 18.72), (5.52, 18.12),
     (5.48, 18.06), (5.51, 18.0), (5.92, 17.69), (7.45, 18.28), (8.96, 18.7), (10.48, 18.95), (12.01, 19.04), (13.54, 18.95),
     (15.05, 18.7), (16.55, 18.28), (18.06, 17.69), (18.47, 18.0), (18.5, 18.06), (18.47, 18.12), (17.55, 18.61),
     (16.55, 19.06), (16.69, 19.38), (17.29, 20.39), (17.78, 21.11), (17.86, 21.14), (19.34, 20.63), (20.83, 19.97),
     (22.34, 19.14), (23.87, 18.11), (23.9, 18.06), (24.0, 16.15), (23.93, 14.3), (23.71, 12.51), (23.33, 10.78),
     (22.79, 9.11), (22.12, 7.49), (21.3, 5.92)],
    (8.02, 12.91, 2.16, 2.42), (15.995, 12.91, 2.16, 2.42))


def postage():
    """A postage stamp of our own: the temple in the evening, with a toothed edge."""
    wide, high, tooth, fine = 300, 372, 33.0, 3
    solid = Image.new("L", (wide * fine, high * fine), 255)
    draw = ImageDraw.Draw(solid)
    for length, across in ((wide, False), (high, True)):
        count = round(length / tooth)
        for i in range(count + 1):
            for side in (0, high if not across else wide):
                x, y = (side, i * length / count) if across else (i * length / count, side)
                draw.ellipse([fine * v for v in (x - 9, y - 9, x + 9, y + 9)], fill=0)
    stamp = paper(wide, high, (240, 230, 204), 77, .12, 0).resize(solid.size, Image.BICUBIC)
    left, top, right, bottom = [fine * v for v in (26, 26, wide - 26, high - 26)]
    sky = np.linspace(0, 1, bottom - top)[:, None, None]
    evening = np.array([(214, 92, 44)]) * (1 - sky) + np.array([(246, 188, 84)]) * sky
    stamp.paste(Image.fromarray(np.broadcast_to(evening, (bottom - top, right - left, 3)).astype("uint8")), (left, top))
    picture, ground = Image.new("RGBA", solid.size, 0), fine * 268
    draw = ImageDraw.Draw(picture)
    middle, dark, darker = (left + right) // 2, (24, 84, 78, 255), (14, 50, 50, 255)
    draw.ellipse((middle - fine * 74, fine * 72, middle + fine * 74, fine * 220), fill=(252, 226, 142, 255))
    for i in range(5):
        half = fine * (92 - 16 * i)
        draw.rectangle((middle - half, ground - fine * 26 * (i + 1), middle + half, ground - fine * 26 * i + fine), fill=dark)
    draw.rectangle((middle - fine * 20, ground - fine * 160, middle + fine * 20, ground - fine * 129), fill=dark)
    draw.rectangle((middle - fine * 8, ground - fine * 152, middle + fine * 8, ground - fine * 129), fill=(252, 226, 142, 255))
    draw.rectangle((middle - fine * 13, ground - fine * 128, middle + fine * 13, ground), fill=(214, 122, 60, 255))
    draw.rectangle((left, ground, right, bottom), fill=darker)
    for x, y, size in ((54, 276, 118), (246, 280, 92)):
        crown = (fine * (x + (14 if x < 150 else -14)), fine * (y - size))
        draw.line(curve([(fine * x, fine * y), (fine * x, fine * (y - size / 2)), crown]), fill=darker, width=fine * 8, joint="curve")
        for k in range(7):
            a = -math.pi * k / 6
            end = (crown[0] + math.cos(a) * fine * 44, crown[1] + math.sin(a) * fine * 24 + fine * 18)
            bend = ((crown[0] + end[0]) / 2, min(crown[1] - fine * 9, end[1]) - fine * 6)
            draw.line(curve([crown, bend, end]), fill=darker, width=fine * 9, joint="curve")
    draw.text((left + fine * 12, bottom - fine * 6), "5", font=font("heading", fine * 66), fill=(252, 226, 142, 255), anchor="ls")
    draw.text((right - fine * 10, bottom - fine * 14), "POST", font=font("typewriter", fine * 40), fill=(252, 226, 142, 255), anchor="rs")
    stamp.paste(picture, mask=picture)
    stamp.putalpha(solid)
    return stamp.resize((wide, high), Image.LANCZOS)


def postmark(size):
    """Discord's logo in two rings, and the waves beside it that make a stamp worthless. White is ink."""
    fine, (wide, high) = 3, size
    mask = Image.new("L", (wide * fine, high * fine), 0)
    draw = ImageDraw.Draw(mask)
    middle, radius = high * fine / 2, high * fine / 2 - 6
    for share, thick in ((1, 13), (.87, 5)):
        draw.ellipse([middle + side * radius * share for side in (-1, -1, 1, 1)], outline=255, width=thick * fine)
    by, outline, *eyes = radius * 1.26 / 24, DISCORD[0], *DISCORD[1:]
    draw.polygon([(middle + (x - 12) * by, middle + (y - 12) * by) for x, y in outline], fill=255)
    for x, y, rx, ry in eyes:
        x, y = middle + (x - 12) * by, middle + (y - 12) * by
        draw.ellipse((x - rx * by, y - ry * by, x + rx * by, y + ry * by), fill=0)
    for i in range(5):
        y = middle + (i - 2) * radius * .30
        begin = middle + math.sqrt(radius ** 2 - (y - middle) ** 2) + 9 * fine
        line = [(x, y + 11 * fine * math.sin((x - middle) / fine / 23)) for x in np.arange(begin, wide * fine, 6)]
        draw.line(line, fill=255, width=8 * fine, joint="curve")
    return mask.resize(size, Image.LANCZOS)


def draw_postcard():
    size = (1500, 900)
    sheet, mask = paper(*size, (220, 196, 150), 90, .5, 2), Image.new("L", size, 0)
    draw = ImageDraw.Draw(mask)
    draw.line((750, 120, 750, 800), fill=200, width=5)
    for i in range(3):
        draw.line((840, 600 + i * 85, 1390, 600 + i * 85), fill=150, width=5)
    sheet = print_on(sheet, mask, (36, 40, 90))
    stamp = postage().rotate(-3, Image.BICUBIC, expand=True)
    at = (1446 - stamp.width, 58)
    shadow = Image.new("L", size, 0)
    shadow.paste(stamp.getchannel("A"), (at[0] + 5, at[1] + 7))
    sheet = print_on(sheet, shadow.filter(ImageFilter.GaussianBlur(5)), (30, 20, 10), .55, wear=0)
    sheet.paste(stamp, at, stamp)
    ink, mark = Image.new("L", size, 0), postmark((690, 390)).rotate(7, Image.BICUBIC, expand=True)
    ink.paste(mark, (758, 62))
    # Ink goes into the paper: what is below shows through.
    below = np.asarray(sheet, "float32") / 255
    return print_on(sheet, ink, 255 * below * np.array([.30, .34, .92]), .95, 23, .55)


# GitHub's mark on a field of 24x24, as the lines of an SVG path: from the first point on, each part is three points
# further. It is their trademark: it stays in its own shape and stands for nothing but the way to the repository (LEGAL.md).
GITHUB = ((12, .297), (
    (-6.63, 0, -12, 5.373, -12, 12), (0, 5.303, 3.438, 9.8, 8.205, 11.385), (.6, .113, .82, -.258, .82, -.577),
    (0, -.285, -.01, -1.04, -.015, -2.04), (-3.338, .724, -4.042, -1.61, -4.042, -1.61), (-.546, -1.385, -1.335, -1.755, -1.335, -1.755),
    (-1.087, -.744, .084, -.729, .084, -.729), (1.205, .084, 1.838, 1.236, 1.838, 1.236), (1.07, 1.835, 2.809, 1.305, 3.495, .998),
    (.108, -.776, .417, -1.305, .76, -1.605), (-2.665, -.3, -5.466, -1.332, -5.466, -5.93), (0, -1.31, .465, -2.38, 1.235, -3.22),
    (-.135, -.303, -.54, -1.523, .105, -3.176), (0, 0, 1.005, -.322, 3.3, 1.23), (.96, -.267, 1.98, -.399, 3, -.405),
    (1.02, .006, 2.04, .138, 3, .405), (2.28, -1.552, 3.285, -1.23, 3.285, -1.23), (.645, 1.653, .24, 2.873, .12, 3.176),
    (.765, .84, 1.23, 1.91, 1.23, 3.22), (0, 4.61, -2.805, 5.625, -5.475, 5.92), (.42, .36, .81, 1.096, .81, 2.22),
    (0, 1.606, -.015, 2.896, -.015, 3.286), (0, .315, .21, .69, .825, .57), (4.755, -1.593, 8.19, -6.093, 8.19, -11.388),
    (0, -6.627, -5.373, -12, -12, -12)))


def github_mark(x, y, size):
    """Its outline as points, `size` large around x, y."""
    at, line, t = np.array(GITHUB[0], float), [], np.linspace(0, 1, 13)[1:, None]
    for part in GITHUB[1]:
        a, b, c = (at + part[i:i + 2] for i in (0, 2, 4))
        line += list((1 - t) ** 3 * at + 3 * (1 - t) ** 2 * t * a + 3 * (1 - t) * t * t * b + t ** 3 * c)
        at = c
    return [(x + (px - 12) * size / 24, y + (py - 12.1) * size / 24) for px, py in line]


def draw_burnt():
    """A page torn out of the field diary, folded, stained, and half saved from the fire. GitHub's mark is stamped on it."""
    size, fine = 1100, 2
    sheet = paper(size, size, (228, 212, 172), 131, .16, 0)

    def pen():
        mask = Image.new("L", (fine * size, fine * size), 0)
        return mask, ImageDraw.Draw(mask)

    def onto(sheet, mask, colour, strength=.92, seed=9, wear=.35):
        return print_on(sheet, mask.resize(sheet.size, Image.LANCZOS), colour, strength, seed, wear)

    rng = random.Random(5)
    ruled, draw = pen()
    for y in range(150, size, 58):
        draw.line([(fine * x, fine * (y + 2 * math.sin(x / 190 + y))) for x in range(0, size + 40, 40)], fill=150, width=3)
    sheet = onto(sheet, ruled, (92, 112, 128), .60, 133)
    margin, draw = pen()
    draw.line([(fine * (112 + .012 * y), fine * y) for y in range(0, size + 60, 60)], fill=190, width=4)
    sheet = onto(sheet, margin, (150, 60, 44), .60, 134)

    # What was found, with its measures, and what there is to say about it.
    ink, draw = pen()
    temple(draw, fine * 330, fine * 420, fine * 165)
    palm(draw, fine * 150, fine * 426, fine * 84)
    draw.line(shaky([(fine * x, fine * (428 + 3 * math.sin(x / 31))) for x in range(120, 600, 26)], rng, 3), fill=230, width=6)
    for x0, y0, x1, y1 in ((164, 450, 496, 450), (536, 214, 536, 414)):
        along = math.atan2(y1 - y0, x1 - x0)
        draw.line([fine * v for v in (x0, y0, x1, y1)], fill=220, width=4)
        for x, y, way in ((x0, y0, 0), (x1, y1, math.pi)):
            for side in (-.45, .45):
                draw.line([fine * v for v in (x, y, x + 20 * math.cos(along + way + side), y + 20 * math.sin(along + way + side))], fill=220, width=4)
    hand = {height: font("hand", fine * height) for height in (44, 50, 78)}
    for x, y, height, text in ((132, 92, 78, "Day 23"), (262, 498, 44, "38 paces"), (550, 330, 44, "31 ft"),
                               (140, 556, 50, "Rope bridge gone, went"), (140, 614, 50, "down by the vines."), (140, 672, 50, "Two crocodiles, one"),
                               (140, 730, 50, "of them has my hat."), (140, 846, 50, "Found the source!"), (140, 904, 50, "It is open to all.")):
        draw.text((fine * x, fine * y), text, font=hand[height], fill=235, anchor="ls")
    draw.line(shaky([(fine * x, fine * (862 + 3 * math.sin(x / 40))) for x in range(138, 470, 22)], rng, 3), fill=235, width=7)
    sheet = onto(sheet, ink, (34, 34, 62), .90, 135, .40)

    # The stamp, pressed on askew.
    stamp, draw = pen()
    draw.polygon([(fine * x, fine * y) for x, y in github_mark(760, 722, 330)], fill=255)
    draw.text((fine * 760, fine * 934), "GitHub", font=font("typewriter", fine * 92), fill=255, anchor="mm")
    stamp = stamp.rotate(9, Image.BICUBIC, center=(fine * 760, fine * 780))
    below = np.asarray(sheet, "float32") / 255
    sheet = onto(sheet, stamp, 255 * below * np.array([.20, .16, .17]), .96, 23, .42)

    y, x = np.mgrid[0:size, 0:size].astype("float32")
    rough, grain = clouds(size, size, 300, 141) - .48, clouds(size, size, 46, 142, 4) - .48
    light = np.ones((size, size), "float32")
    # It was folded twice: along a fold the ink is rubbed off, and one side of it is in the shade.
    for away, reach in ((x - 548 + 14 * rough, 70), (y - 520 + 16 * rough, 60)):
        light *= 1 - .20 * np.exp(-np.abs(away) / reach) * (away > 0) + .07 * np.exp(-np.abs(away) / reach) * (away <= 0)
        light *= 1 + .22 * np.exp(-(away / 3.2) ** 2) * (grain > -.06)
    # Smaller creases across it, a mug that stood on it, and mud.
    for turned, off, deep in ((.5, 260, .10), (-.32, 730, .12), (1.25, 420, .08), (-.9, 980, .10)):
        away = x * math.sin(turned) + y * math.cos(turned) - off + 60 * rough + 9 * grain
        light *= 1 - deep * np.exp(-np.abs(away) / 16) * (away > 0) + .5 * deep * np.exp(-np.abs(away) / 9) * (away <= 0)
    mug = np.hypot(x - 905, y - 1010) / 205 + .05 * rough
    colour = np.asarray(sheet, "float32") * light[..., None]
    stain = .42 * np.exp(-((mug - 1) / .035) ** 2) * (.45 + 1.4 * np.clip(rough + .3, 0, 1)) + .10 * (mug < 1)
    for _ in range(26):
        at, r = (rng.uniform(60, 1040), rng.uniform(380, 1060)), rng.uniform(2, 9) ** 1.12
        stain = np.maximum(stain, .62 * np.clip(1.4 - np.hypot(x - at[0], (y - at[1]) * rng.uniform(.8, 1.3)) / r, 0, 1))
    colour = colour * (1 - np.clip(stain, 0, 1)[..., None] * (1 - np.array([.50, .33, .18])))

    def between(low, high, value):
        share = np.clip((value - low) / (high - low), 0, 1)
        return (share * share * (3 - 2 * share))[..., None]

    # How far the fire is from each place, in pixels: it took one corner, and a spark fell on the page.
    corner = np.hypot(x - 1150, y + 70) - 560 + 300 * rough + 90 * grain
    hole = np.hypot(x - 1000, y - 560) - 17 + 60 * rough + 46 * grain
    left = np.minimum(corner, hole)
    scorched = left + 30 * grain
    colour = colour * (1 - (1 - between(26, 150, scorched)) * (1 - np.array([.62, .40, .22])))
    colour = colour * between(10, 52, scorched) + np.array([26, 19, 15]) * (1 - between(10, 52, scorched))
    ash = (1 - between(4, 20, left)) * between(.02, .16, grain + .5 * rough)
    colour = colour * (1 - .6 * ash) + np.array([120, 112, 104]) * .6 * ash
    # The other edges are worn, and the one it was torn out at shows its fibres.
    torn = x - 24 - 60 * np.maximum(grain, -.1) - 26 * np.maximum(rough, 0)
    worn = np.minimum(np.minimum(size - x, size - y), y) - 9 - 34 * np.maximum(grain + .12, 0) - 60 * np.maximum(rough - .10, 0)
    fibre = (1 - between(3, 20, torn))
    colour = colour * (1 - .8 * fibre) + np.array([240, 230, 206]) * .8 * fibre
    colour = colour * (1 - .35 * (1 - between(0, 26, worn)))
    # Where the thread went through.
    for i in range(5):
        torn = np.minimum(torn, np.hypot(x - 62, (y - 150 - 200 * i) * .7) - 7)
    solid = between(-1.5, 1.5, np.minimum(np.minimum(left, torn), worn))[..., 0]
    # Flakes that came off would hang in the air, because the page curls up there.
    whole = Image.fromarray((255 * (solid > .5)).astype("uint8")).resize((size // 2, size // 2), Image.NEAREST)
    ImageDraw.floodfill(whole, (size // 6, size // 3), 128)
    whole = whole.point(lambda v: 255 * (v == 128)).filter(ImageFilter.MaxFilter(5)).resize((size, size), Image.BILINEAR)
    solid = solid * (np.asarray(whole) > 100)
    return Image.fromarray(np.dstack([colour, 255 * solid]).clip(0, 255).astype("uint8"), "RGBA")


COIN = 720


def draw_coin(side):
    """An old coin worn by many hands, the sun or a cross with temples between its arms: red is how high its relief is,
    green how clean, since dirt stays beside what stands out."""
    face, middle = Image.new("L", (COIN, COIN), 0), COIN / 2
    draw = ImageDraw.Draw(face)

    def around(angle, away):
        return middle + away * math.sin(angle), middle - away * math.cos(angle)

    def spot(x, y, r, light):
        draw.ellipse((x - r, y - r, x + r, y + r), fill=light)

    for i in range(64):
        spot(*around(i * math.pi / 32, 334), 11, 200)
    draw.ellipse((middle - 236, middle - 236, middle + 236, middle + 236), outline=170, width=8)
    legend = ("+ SOL + INVICTVS + ANNO + 1642 ", "+ TERRA + INCOGNITA + REX + VIII ")[side]
    for i, letter in enumerate(legend):
        angle, one = 2 * math.pi * i / len(legend), Image.new("L", (90, 90), 0)
        ImageDraw.Draw(one).text((45, 45), letter, font=font("typewriter", 66), fill=235, anchor="mm", stroke_width=3, stroke_fill=235)
        one = one.rotate(-math.degrees(angle), Image.BICUBIC)
        x, y = around(angle, 282)
        face.paste(255, (round(x - 45), round(y - 45)), one)
    if side == 0:
        for i in range(16):
            angle, wide, far = i * math.pi / 8, .13 if i % 2 else .17, 172 if i % 2 else 218
            draw.polygon([around(angle - wide, 104), around(angle + (.10 if i % 2 else 0), far), around(angle + wide, 104)], fill=150 if i % 2 else 200)
        spot(middle, middle, 112, 120)
        spot(middle, middle, 102, 190)
        for x in (-38, 38):
            draw.ellipse((middle + x - 24, middle - 38, middle + x + 24, middle - 10), fill=70)
            spot(middle + x, middle - 24, 9, 230)
            draw.arc((middle + x - 32, middle - 66, middle + x + 32, middle - 14), 200, 340, fill=250, width=9)
        draw.polygon([(middle - 9, middle - 34), (middle + 9, middle - 34), (middle + 19, middle + 22), (middle - 19, middle + 22)], fill=250)
        draw.ellipse((middle - 36, middle + 38, middle + 36, middle + 64), fill=245)
        draw.line((middle - 34, middle + 51, middle + 34, middle + 51), fill=80, width=7)
    else:
        for turned in range(4):
            a = turned * math.pi / 2
            for away, half, long in ((100, 20, 200), (196, 58, 26)):
                (x, y), wide, high = around(a, away if long != 200 else 100), (half, long / 2)[turned % 2], (long / 2, half)[turned % 2]
                draw.rectangle((x - wide, y - high, x + wide, y + high), fill=225)
            x, y = around(a + math.pi / 4, 142)
            for step in range(4):
                draw.rectangle((x - 46 + 11 * step, y + 30 - 18 * (step + 1), x + 46 - 11 * step, y + 32 - 18 * step), fill=130 + 28 * step)
    relief = np.asarray(face.filter(ImageFilter.GaussianBlur(5)), "float32") / 255
    # Flat where it was touched most, with a few dents and scratches.
    worn = clouds(COIN, COIN, 330, 161 + side, 3)
    relief = np.minimum(relief, 1.18 - .95 * worn) * (1 - .55 * np.clip((worn - .50) * 4, 0, 1))
    scratches = Image.new("L", (COIN, COIN), 0)
    draw, rng = ImageDraw.Draw(scratches), random.Random(7 + side)
    for _ in range(26):
        x, y, angle, long = rng.uniform(60, 660), rng.uniform(60, 660), rng.uniform(0, 6.3), rng.uniform(30, 190)
        draw.line((x, y, x + long * math.cos(angle), y + long * math.sin(angle)), fill=rng.randint(60, 170), width=rng.choice((2, 2, 3)))
    relief = relief - .25 * np.asarray(scratches, "float32") / 255 - .10 * (clouds(COIN, COIN, 60, 171 + side, 4) - .48)
    around_it = np.asarray(Image.fromarray((255 * np.clip(relief, 0, 1)).astype("uint8")).filter(ImageFilter.GaussianBlur(15)), "float32") / 255
    clean = .40 + 1.25 * (relief - around_it) - .55 * np.clip(clouds(COIN, COIN, 190, 181 + side, 4) - .50, 0, 1)
    return Image.fromarray((255 * np.clip(np.dstack([.12 + .85 * relief, clean, clean]), 0, 1)).astype("uint8"))


def main():
    folder = Path(sys.argv[1])
    folder.mkdir(parents=True, exist_ok=True)
    pictures = {"map": draw_map(), "way": draw_way(), "notebook": draw_notebook(), "passport": draw_passport(),
                "telegram": draw_telegram(), "postcard": draw_postcard(), "stamps": draw_stamps(), "burnt": draw_burnt(),
                "card": paper(1900, 1460, (224, 202, 156), 101, .42, 3)}
    for name, picture in pictures.items():
        picture.save(folder / f"{name}.png")
    for side in range(2):
        draw_coin(side).save(folder / f"coin-{side}.png")
    for index in range(4):
        draw_photo(index).save(folder / f"photo-{index}.png")


if __name__ == "__main__":
    main()
