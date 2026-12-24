"""Make the launcher's pictures: python tools/launcher_art.py

    python tools/launcher_art.py                    everything, some minutes with a fast graphics card
    python tools/launcher_art.py light sheets       only these parts: photos, papers, light, ids, outlines, sheets, dive, grove, rise, boards
    python tools/launcher_art.py --convert boards   only turn what is rendered into assets/launcher/

The photos are scenes of tools/launcher_photos.py, papers are drawn by tools/launcher_papers.py, the table is rendered
by tools/launcher_table.py. Into assets/launcher/:

    moon.jpg, lamp.jpg, fire.jpg      the table in the light of each, added up by the launcher
    normal.jpg, colour.jpg            for the light of the pointer
    depth.jpg                         how near everything is, for the shift when the pointer moves
    things.png                        which thing is where, 20 a number
    outlines.png                      how far it is to the edge of each thing, for the light around it
    way.png                           the way on the map: red, how far along green, the cross blue
    card, telegram                    .jpg and what is solid of them, .png
    stamps.png                        the four stamps in white
    dive.mjpeg                        the way down to the cross, JPEG pictures one after the other
    grove-*.jpg                       the jungle behind the table, the same as the table's
    grove-water.png                   where the stream is
    rise.mjpeg                        the way up to it
    boards-moon, boards-lamp, .png    what hangs there in both lights, and what is solid of it

    sources/photo-1.jpg to 4          the photos, which are printed on the papers

and runtime/launcher/table_places.h and .c, where on the table everything is. Needs Blender 5 (on the path,
or named by BLENDER), Pillow and numpy. Only for changing the pictures; the build reads the files.
"""

import argparse
import io
import json
import os
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parent.parent
WORK, ASSETS = ROOT / "build" / "launcher-art", ROOT / "assets" / "launcher"
PAPERS, RENDER = WORK / "papers", WORK / "render"
FRAMES, RISE = 192, 60
# The brightest number each file can hold; the shader multiplies by it.
SCALES = {"moon": 1.0, "lamp": 4.0, "fire": 2.0}
# As in tools/launcher_table.py: the share of the moon in the picture, and where the camera is and looks.
MOONLIGHT = .62
VIEWS = {"": (np.array([0, -13.3, 11.3]), np.array([0, -.5, 0])), "grove-": (np.array([0, -10.4, 6.4]), np.array([0, 10, 4.6]))}


def blender():
    named = os.environ.get("BLENDER") or shutil.which("blender")
    if named:
        return named
    found = sorted(Path("C:/Program Files/Blender Foundation").glob("Blender */blender.exe"))
    if not found:
        sys.exit("No Blender: put it on the path or name it with BLENDER")
    return str(found[-1])


def render(*arguments, script="launcher_table.py"):
    log = WORK / f"{'-'.join(arguments)}.log"
    with open(log, "w", encoding="utf-8") as output:
        code = subprocess.run([blender(), "-b", "--python-exit-code", "3", "-P", ROOT / "tools" / script, "--",
                               PAPERS, RENDER, *arguments], stdout=output, stderr=output).returncode
    if code:
        sys.exit(f"Blender ended with {code}, see {log}")
    print("rendered", *arguments, flush=True)


def tone(x):
    """The development of runtime/launcher/scene.c."""
    x = np.maximum(x, 0)
    x = np.clip(x * (2.51 * x + .03) / (x * (2.43 * x + .59) + .14), 0, 1)
    return np.where(x <= .0031308, x * 12.92, 1.055 * x ** (1 / 2.4) - .055)


# How bright the wood is stored in each light; runtime/launcher/boards.c takes some of it away again.
BOARD_LIGHT = {"moon": .62, "lamp": 1.0}


def bytes_of(x):
    return (255 * np.clip(x, 0, 1) + .5).astype("uint8")


def load(name):
    return {key: value.astype("float32") for key, value in np.load(RENDER / f"{name}.npz").items()}


def save(name, pixels, size=None, quality=88, fine=False):
    picture = Image.fromarray(bytes_of(pixels))
    if size:
        picture = picture.resize(size, Image.LANCZOS)
    options = {"quality": quality, "subsampling": 0 if fine else 2, "optimize": True} if name.endswith("jpg") else {"optimize": True}
    picture.save(ASSETS / name, **options)


def places():
    return json.loads((RENDER / "places.json").read_text(encoding="ascii"))


def haze(colour, mist, free, moon, share=1.0):
    """Blue air between the trunks, brighter around the moon, which is at `moon` in the picture and shows
    through where `free` is 1. Beyond the grove `share` is 0 and there is none."""
    y, x = np.mgrid[0:mist.shape[0], 0:mist.shape[1]] / np.array(mist.shape)[:, None, None]
    away = np.hypot((x - moon[0] / 1920) * 16 / 9, y - moon[1] / 1080)[..., None]
    far = np.clip(mist, 0, 1)[..., None] * 150
    thick = np.clip((1 - np.exp(-far / 26)) * (1.05 - .35 * np.clip((y - .55) * 2, 0, 1))[..., None], 0, .96)
    thick = (thick * (1 - free[..., None]) + .15 * free[..., None]) * share
    glow = np.exp(-away / .42)
    air = np.array([.012, .032, .046]) * (1 + 5.5 * glow) + np.array([.03, .075, .095]) * glow ** 2
    return colour * (1 - thick) + air * thick + np.array([.05, .09, .11]) * np.exp(-away / .10) * np.clip((far - 8) / 6, 0, 1) * share


def convert_light(of=""):
    for name, size in (("moon", None), ("lamp", None), ("fire", (1280, 720))):
        light = load(of + name)
        colour = light["Combined"][..., :3]
        if of:
            seen, free = load(of + "moon"), None
            free = np.clip(seen["way"][..., 1], 0, 1)
            # The air has light of its own only once, with the moon.
            colour = haze(colour * (MOONLIGHT if name == "moon" else 1), seen["Mist"], free, places()["moon"][-1])
            colour = colour / MOONLIGHT if name == "moon" else colour - haze(0 * colour, seen["Mist"], free, places()["moon"][-1])
        # The air of the jungle is one long gradient, in which a coarser picture shows its squares.
        air = bool(of) and name == "moon"
        save(f"{of}{name}.jpg", (np.maximum(colour, 0) / SCALES[name]) ** (1 / 2.2), size, 96 if air else 88, air)
    moon, (camera, look) = load(of + "moon"), VIEWS[of]
    back = (camera - look) / np.linalg.norm(camera - look)
    right = np.cross([0, 0, 1], back)
    right /= np.linalg.norm(right)
    # As seen by the camera, with y down as on the screen.
    seen = np.stack([moon["Normal"] @ right, -(moon["Normal"] @ np.cross(back, right)), moon["Normal"] @ back], -1)
    save(f"{of}normal.jpg", seen * .5 + .5, (1280, 720), 90, True)
    save(f"{of}colour.jpg", np.maximum(moon["colour"], 0) ** (1 / 2.2), (1280, 720), 86)
    depth = moon["Depth"]
    near, far = np.percentile(depth, 1), np.percentile(depth[depth < 1e4], 99) if not of else 60
    depth = 1 - np.clip((depth - near) / (far - near), 0, 1)
    if of:
        # The nearer things reach over their edge, and the shift changes slowly there: a hard step tears the edge of a trunk.
        depth = np.asarray(Image.fromarray(bytes_of(depth)).resize((960, 540), Image.LANCZOS).filter(ImageFilter.MaxFilter(11)).filter(ImageFilter.GaussianBlur(8))) / 255
        # Where the water is that the shader lets flow.
        save(f"{of}water.png", np.clip(moon["water"][..., 0], 0, 1), (960, 540))
    save(f"{of}depth.jpg", depth, (960, 540), 96 if of else 90)


def convert_ids():
    found = load("ids")
    Image.fromarray((found["Index"] * 20).astype("uint8")).save(ASSETS / "things.png", optimize=True)
    way = [Image.fromarray(bytes_of(found["way"][..., i])) for i in range(3)]
    # The progress reaches past the line, so that the soft edge of the line has one too.
    Image.merge("RGB", (way[0].filter(ImageFilter.GaussianBlur(.7)), way[1].filter(ImageFilter.MaxFilter(5)),
                        way[2].filter(ImageFilter.GaussianBlur(.7)))).save(ASSETS / "way.png", optimize=True)


# How far around a thing its outline is known, in pixels of the stage, and how many numbers of outlines.png one of them is.
AROUND, STEPS = 17, 7.4
# Gaps up to twice as wide as this are filled: the camera has film, case and strap close together.
CLOSED = {"picture": 9}


def distance(solid, reach):
    """From each pixel to the nearest one that is solid, up to `reach`."""
    down = np.where(solid, 0, reach + 1).astype("float32")
    for y in range(1, len(down)):
        down[y] = np.minimum(down[y], down[y - 1] + 1)
    for y in range(len(down) - 2, -1, -1):
        down[y] = np.minimum(down[y], down[y + 1] + 1)
    wide = np.pad(down, ((0, 0), (reach, reach)), constant_values=reach + 1) ** 2
    nearest = np.min([wide[:, reach + x:wide.shape[1] - reach + x] + x * x for x in range(-reach, reach + 1)], 0)
    return np.minimum(np.sqrt(nearest), reach + 1)


def shut(solid, reach):
    """Without the gaps that are narrower than twice `reach`."""
    return distance(distance(solid, reach) > reach, reach) > reach


def spread(area):
    """One pixel further in all four directions."""
    wide = np.pad(area, 1)
    return area | wide[2:, 1:-1] | wide[:-2, 1:-1] | wide[1:-1, 2:] | wide[1:-1, :-2]


def outline(number, index, closed=0):
    """The distance to the edge of one thing, below 0 inside of it, and where that is on the stage. From a picture of twice
    the size, so that it is smooth."""
    pad = 2 * AROUND + 2
    solid = np.pad(index == number, pad, mode="edge")
    rows, columns = np.where(solid.any(1))[0], np.where(solid.any(0))[0]
    top, left = max(0, rows[0] - pad) // 2 * 2, max(0, columns[0] - pad) // 2 * 2
    solid = solid[top:rows[-1] + pad, left:columns[-1] + pad]
    solid = solid[:len(solid) // 2 * 2, :solid.shape[1] // 2 * 2]
    # What peeps out behind something else is too small to have a light of its own.
    solid &= distance(distance(~solid, 4) > 2.5, 14) < 14
    # Neither has a gap in which the lines of both sides would run into each other.
    if closed:
        solid, wide = shut(solid, 2 * closed), ~shut(solid, 3 * closed)
        # Of the holes only those stay that are wide somewhere.
        while (grown := spread(wide) & ~solid).sum() > wide.sum():
            wide = grown
        solid = ~wide
    away = np.where(solid, .5 - distance(~solid, 2 * AROUND), distance(solid, 2 * AROUND) - .5) / 2
    wide, (high, across) = np.pad(away, 1, mode="edge"), away.shape
    away = sum(wide[y:y + high, x:x + across] for y in range(3) for x in range(3)) / 9
    away = away.reshape(len(away) // 2, 2, -1, 2).mean((1, 3))
    return away, ((left - pad) // 2, (top - pad) // 2)


def convert_outlines():
    """All of them on one sheet, and beside it where each one is on the stage and there."""
    index, names = load("outlines")["Index"].round().astype(int), places()["things"]
    found = {name: outline(i, index, CLOSED.get(name, 0)) for i, name in enumerate(names, 1)}
    wide, x, y, row, boxes = 2048, 0, 0, 0, {}
    for name in sorted(names, key=lambda name: -found[name][0].shape[0]):
        high, across = found[name][0].shape
        if x + across > wide:
            x, y, row = 0, y + row, 0
        boxes[name] = [*map(int, found[name][1]), across, high, x, y]
        x, row = x + across, max(row, high)
    sheet = np.full((y + row, wide), 255, "uint8")
    for name, (_, _, across, high, x, y) in boxes.items():
        sheet[y:y + high, x:x + across] = np.clip(128 + STEPS * found[name][0], 0, 255).round()
    Image.fromarray(sheet).save(ASSETS / "outlines.png", optimize=True)
    (RENDER / "outlines.json").write_text(json.dumps({"size": sheet.shape[::-1], "boxes": [boxes[name] for name in names]}), encoding="ascii")


def rise(low, high, x):
    t = np.clip((x - low) / (high - low), 0, 1)
    return t * t * (3 - 2 * t)


def table_light(shape):
    """What the shader does to a picture of the table besides adding up its lamps."""
    y, x = np.mgrid[0:shape[0], 0:shape[1]] / np.array(shape[:2])[:, None, None]
    return ((1 + 1.15 * rise(.5926, .9259, y)) * 1.02 * (1 - .55 * ((x - .5) ** 2 + (y - .5) ** 2)))[..., None]


def convert_sheets():
    """Returns where the telegram lies in the picture."""
    boxes = {}
    for name in ("card", "telegram"):
        pixels = load(name)["Combined"]
        # The telegram lies on the table and gets its light, the card is held up in front of it.
        light = 1.25 if name == "card" else table_light(pixels.shape)
        solid = np.clip(pixels[..., 3], 0, 1)
        rows, columns = np.where(solid.max(1) > .01)[0], np.where(solid.max(0) > .01)[0]
        top, bottom, left, right = rows[0], rows[-1] + 1, columns[0], columns[-1] + 1
        if name == "telegram":
            boxes[name] = (int(left), int(top), int(right - left), int(bottom - top))
        colour = tone(pixels[..., :3] / np.maximum(solid[..., None], 1e-3) * light)
        save(f"{name}.jpg", colour[top:bottom, left:right], fine=True)
        save(f"{name}.png", solid[top:bottom, left:right])
    stamps = Image.open(PAPERS / "stamps.png")
    stamps.resize((stamps.width // 2, stamps.height // 2), Image.LANCZOS).save(ASSETS / "stamps.png", optimize=True)
    return boxes


def with_way(colour, way):
    way = np.clip(np.maximum(way[..., :1], way[..., 2:]), 0, 1)
    ink = np.array([.75, .055, .017]) * np.maximum(colour.max(-1, keepdims=True), .05)
    return colour * (1 - .95 * way) + ink * .95 * way


def film_picture(colour, quality=80):
    file = io.BytesIO()
    Image.fromarray(bytes_of(tone(colour))).save(file, "JPEG", quality=quality, optimize=True)
    return file.getvalue()


def dive_frame(number):
    found = load(f"dive-{number:03}")
    colour = with_way(found["Combined"][..., :3], found["way"])
    y = np.mgrid[0:colour.shape[0], 0:1][0][..., None] / colour.shape[0]
    return film_picture(colour * (1 + 1.15 * rise(.5926, .9259, y) * (1 - number / (FRAMES - 1))) * 1.02, 76 if number < 12 else 56)


def rise_frame(number):
    """From the light of the table to that of the grove, which has air and no brighter foreground."""
    found, up = load(f"rise-{number:03}"), rise(0, 1, number / (RISE - 1))
    colour = with_way(found["Combined"][..., :3], found["way"])
    free = np.clip(found["way"][..., 1], 0, 1) * (found["Mist"] > .2)
    colour = haze(colour, found["Mist"], free, places()["moon"][number], up)
    y, x = np.mgrid[0:colour.shape[0], 0:colour.shape[1]] / np.array(colour.shape[:2])[:, None, None]
    edge = 1 - .55 * ((x - .5) ** 2 + (y - .5) ** 2)
    # In the middle everything is blurred by the speed.
    quality = round(66 + 20 * abs(2 * number / (RISE - 1) - 1) ** 2)
    return film_picture(colour * ((1 + 1.15 * rise(.5926, .9259, y) * (1 - up)) * edge * 1.02)[..., None], quality)


def convert_film(name, picture, count):
    with ThreadPoolExecutor(max(1, (os.cpu_count() or 4) // 2)) as pool:
        (ASSETS / f"{name}.mjpeg").write_bytes(b"".join(pool.map(picture, range(count))))


def convert_boards():
    """Both lights in one size, and what is solid. The colours go on past the edge, or it would have a dark seam."""
    for name in ("moon", "lamp"):
        found = load(f"boards-{name}")["Combined"]
        solid = np.clip(found[..., 3:], 0, 1)
        colour = Image.fromarray(bytes_of(tone(found[..., :3] / np.maximum(solid, 1e-3) * BOARD_LIGHT[name]) * (solid > .5)))
        spread = colour.filter(ImageFilter.MaxFilter(7))
        colour.paste(spread, mask=Image.fromarray(bytes_of(solid[..., 0] <= .5)))
        colour.save(ASSETS / f"boards-{name}.jpg", quality=88, optimize=True)
    save("boards.png", solid[..., 0])


def table_of(name, frames, papers):
    lines = [f"const float {name}[{len(frames)}][PAPER_COUNT][8] = {{"]
    for frame in frames:
        lines.append("    {")
        lines += [f"        {{ {', '.join(f'{number}f' for number in np.ravel(frame[paper] or np.zeros(8)))} }}," for paper in papers]
        lines.append("    },")
    return [*lines, "};", ""]


WAY_PLACES = 65


def noise(shape, cell, seed, stretch=1.0, octaves=5):
    """Clouds from 0 to 1, `stretch` times as wide as high."""
    rng, total, share, (h, w) = np.random.default_rng(seed), np.zeros(shape, "float32"), .5, shape
    for _ in range(octaves):
        grid = rng.random((int(h / cell) + 3, int(w / cell / stretch) + 3)).astype("float32")
        total, share, cell = total + share * np.asarray(Image.fromarray(grid).resize((w, h), Image.BICUBIC)), share / 2, max(cell / 2, 2)
    return total


def blend(low, high, share):
    return np.array(low) * (1 - share[..., None]) + np.array(high) * share[..., None]


def mountains(sky, x, y, base, tall, seed, colour):
    """A range of them across the picture, with a soft edge."""
    line = sum(tall / 2 ** k * np.interp(x[0] * 6 * 2 ** k, np.arange(400), np.random.default_rng(seed + k).random(400)) for k in range(5))
    solid = np.clip((y - (base - line)[None]) * 260, 0, 1)
    return sky * (1 - solid[..., None]) + np.array(colour) * solid[..., None]


def photo_picture(number):
    """Puts the sky and the air behind what was rendered, in linear light."""
    found = load(f"photo-{number}")
    front, solid = found["Combined"][..., :3], np.clip(found["Combined"][..., 3:], 0, 1)
    # At the edge of something the distance is mixed with that of the sky, which is taken out again.
    far = np.clip((found["Mist"] - (1 - solid[..., 0])) / np.maximum(solid[..., 0], .05), 0, 1) * 120
    shape = far.shape
    y, x = np.mgrid[0:shape[0], 0:shape[1]] / np.array([shape[0], shape[1]])[:, None, None]
    wide = shape[1] / shape[0]
    if number == 1:
        sun = np.hypot((x - .93) * wide, y - .50)
        sky = blend((.035, .080, .19), (1.05, .40, .11), rise(.0, .66, y)) + np.array([1.5, .62, .20]) * np.exp(-sun / .16)[..., None]
        clouds = rise(.50, .70, noise(shape, shape[0] / 5, 4, 4.5) + .10 * (.5 - np.abs(y - .28)))
        sky = sky * (1 - .55 * clouds[..., None]) + np.array([1.0, .36, .16]) * (clouds * (.25 + .9 * np.exp(-sun / .5)))[..., None]
        sky = mountains(sky, x, y, .66, .20, 5, (.36, .17, .13))
        sky = mountains(sky, x, y, .72, .16, 9, (.20, .10, .085))
        air = 1 - np.exp(-np.maximum(far - 20, 0) / 34)
        front = air[..., None] * np.array([.55, .23, .10]) * solid + front * (1 - air)[..., None]
        sx, sy = json.loads((RENDER / "photo-1.json").read_text(encoding="ascii"))["smoke"]
        up = np.clip((sy - y) / sy, 0, 1)
        bend = sx + .05 * up + .20 * up ** 2 + .05 * (noise(shape, shape[0] / 4, 21) - .5) * (1 + 3 * up)
        plume = np.exp(-((x - bend) / (.022 + .115 * up ** .8)) ** 2) * rise(0, .06, sy - y) * (1 - .55 * up)
        plume = np.clip(plume * (.30 + 1.5 * rise(.32, .68, noise(shape, shape[0] / 9, 22))), 0, .93)
        lit = rise(.35, .75, noise(shape, shape[0] / 9, 22)) * rise(-.03, .06, x - bend)
        smoke = blend((.030, .026, .030), (.62, .26, .11), lit * .75)
        sky = sky * (1 - plume[..., None]) + smoke * plume[..., None]
        # In front of what is further away than the aeroplane.
        behind = rise(17.6, 21, far) * plume
        front = front * (1 - behind[..., None]) + smoke * behind[..., None] * solid
    elif number == 2:
        moon = np.hypot((x - .20) * wide, y - .10)
        sky = blend((.05, .13, .085), (.012, .030, .020), rise(0, .55, moon)) + np.array([.20, .34, .24]) * np.exp(-moon / .10)[..., None]
        air = 1 - np.exp(-np.maximum(far - 9, 0) / 9)
        front = front * (1 - air[..., None]) + sky * solid * air[..., None] * (.72 + .5 * noise(shape, shape[0] / 4, 31, 3))[..., None]
    elif number == 3:
        sun = np.hypot((x - .515) * wide, y - .43)
        sky = blend((.30, .085, .075), (1.15, .46, .12), rise(-.1, .62, y)) + np.array([1.3, .55, .16]) * np.exp(-sun / .20)[..., None]
        streaks = rise(.52, .70, noise(shape, shape[0] / 7, 41, 7))
        sky = sky * (1 - .45 * streaks[..., None]) + np.array([.85, .22, .10]) * (streaks * .45)[..., None]
        sky = mountains(sky, x, y, .66, .16, 45, (.62, .22, .085))
        sky = mountains(sky, x, y, .74, .14, 48, (.36, .13, .065))
        air = 1 - np.exp(-np.maximum(far - 19, 0) / 24)
        air = np.where(far > 95, 0, np.clip(air + .55 * rise(.55, 1.0, y) * (far > 22), 0, .92))
        front = front * (1 - air[..., None]) + np.array([.80, .34, .13]) * solid * air[..., None]
        spray = rise(.62, 1.02, y)[..., None] * .75
        sky = sky * (1 - spray) + np.array([.95, .48, .24]) * spray
    else:
        sky, down = np.zeros((*shape, 3)), y / .56
        beam = np.exp(-((x - .385 - .11 * down) / (.030 + .060 * down)) ** 2) * (1 - rise(.75, 1.12, down))
        # It falls behind the idol's face, which is bright enough of its own.
        near = Image.fromarray(bytes_of(rise(22, 19.5, far))).filter(ImageFilter.MedianFilter(9))
        idol = np.asarray(near.filter(ImageFilter.GaussianBlur(shape[0] / 300)), "float32") / 255
        beam = beam * (1 - .85 * idol)
        front = front * (1 - .30 * idol * (np.abs(x - .5) < .11) * (y < .57))[..., None]
        front = front + (beam * (.12 + .22 * noise(shape, shape[0] / 7, 51)))[..., None] * np.array([1.0, .80, .50])
    return front + sky * (1 - solid)


def develop_photo(number):
    """An old film: soft lights that bleed, faded shadows, grain, a dark edge, and light that got into the camera."""
    colour = photo_picture(number)
    h, w = colour.shape[:2]
    y, x = np.mgrid[0:h, 0:w] / np.array([h, w])[:, None, None]
    bright = Image.fromarray(bytes_of(np.clip(colour - .75, 0, 1.5) / 1.5))
    glow = sum(np.asarray(bright.filter(ImageFilter.GaussianBlur(h * part)), "float32") / 255 * 1.5 for part in (.012, .045))
    colour = colour * {1: 1.0, 2: 1.25, 3: .92, 4: 1.0}[number] + glow * .45 * np.array([1, .72, .48])
    seen = tone(colour)
    seen = seen + .38 * (rise(0, 1, seen) - seen)
    grey = seen.mean(-1, keepdims=True)
    seen = (grey + (seen - grey) * .92) * np.array([1.03, 1.0, .93]) * .95 + np.array([.040, .030, .024])
    seen = seen * (1 - .95 * ((x - .5) ** 2 + (y - .5) ** 2) ** 1.25)[..., None]
    leaks = {1: (-.05, .75, .30), 2: (1.06, .18, .22), 3: (1.04, .85, .30), 4: (-.04, .10, .22)}[number]
    leak = np.exp(-(((x - leaks[0]) / .20) ** 2 + ((y - leaks[1]) / .55) ** 2)) * leaks[2] * (.6 + .8 * noise((h, w), h / 3, 60 + number))
    seen = 1 - (1 - seen) * (1 - leak[..., None] * np.array([1.0, .38, .10]))
    rng = np.random.default_rng(number)
    seen = seen + (rng.normal(0, .022, (h, w, 1)) + rng.normal(0, .008, (h, w, 3))) * (1.2 - grey)
    picture = Image.fromarray(bytes_of(seen))
    picture.resize((1400, 1280), Image.LANCZOS).save(ASSETS / "sources" / f"photo-{number}.jpg", quality=92, optimize=True)


def way_places():
    """Where the end of the red line is while it grows, in equal steps from 0 to 1, and from which on it is seen."""
    way = load("ids")["way"]
    solid = way[..., 0] > .6
    progress, (y, x) = way[..., 1][solid], np.nonzero(solid)
    # The line has gaps and begins under the compass: only what is seen counts, the rest lies between.
    steps = np.round(progress * (WAY_PLACES - 1)).astype(int)
    seen = [step for step in range(WAY_PLACES) if (steps == step).sum() > 12]
    cross_y, cross_x = (part.mean() for part in np.nonzero(way[..., 2] > .5))
    xs, ys = ([float(part[steps == step].mean()) for step in seen] for part in (x, y))
    at = [step / (WAY_PLACES - 1) for step in seen]
    return at[0], [[round(np.interp(i / (WAY_PLACES - 1), [*at, 1], [*line, end])) for line, end in ((xs, cross_x), (ys, cross_y))]
            for i in range(WAY_PLACES)]


def write_places(boxes):
    begin, way = way_places()
    found, boards, outlines = places(), *(json.loads((RENDER / f"{name}.json").read_text(encoding="ascii")) for name in ("boards", "outlines"))
    papers = list(found["dive"][0])
    lines = ["#ifndef FOUND_EXPEDITION_TABLE_PLACES_H", "#define FOUND_EXPEDITION_TABLE_PLACES_H", "",
             "/* Written by tools/launcher_art.py: where everything on the launcher's table is, in a picture of",
             " * 1920x1080. The things are in the order of their numbers in assets/launcher/things.png. */",
             "typedef enum {", f"    THING_NONE, {', '.join(f'THING_{name.upper()}' for name in found['things'])},",
             "    THING_COUNT", "} TableThing;",
             "", "typedef enum {", *[f"    PAPER_{name.upper().replace(' ', '_')}," for name in papers], "    PAPER_COUNT", "} TablePaper;",
             "", "/* Left, top, width, height. */"]
    lines += [f"#define TABLE_{name.upper()}_BOX {{ {', '.join(map(str, box))} }}" for name, box in boxes.items()]
    lines += ["", "/* The brightest number in each picture of light. */"]
    lines += [f'#define {name.upper()}_SCALE "{scale}"' for name, scale in SCALES.items()]
    lines += ["", f"#define DIVE_FRAMES {FRAMES}", f"#define RISE_FRAMES {RISE}", "",
              "/* The corners of the papers in each picture of the way down to the map and of the way up to the",
              " * grove, the first of which is the table as it always is: top left, top right, bottom right, bottom",
              " * left. Zeros for a paper behind the camera. */",
              "extern const float dive_papers[DIVE_FRAMES][PAPER_COUNT][8];",
              "extern const float rise_papers[RISE_FRAMES][PAPER_COUNT][8];", "",
              f"#define WAY_PLACES {WAY_PLACES}", "/* Before this much of it the red way on the map is still under the compass. */",
              f"#define WAY_BEGIN {begin:.3f}f", "",
              "/* Where the end of the red way is while it grows, in equal steps from none of it to all. */",
              "extern const short way_places[WAY_PLACES][2];", "",
              "/* What hangs in the grove, and where it is on its sheet: left, top, width, height. */",
              "typedef enum {", *[f"    BOARD_{name.upper().replace(' ', '_')}," for name in boards["parts"]], "    BOARD_COUNT", "} BoardPart;",
              "", f"#define BOARDS_W {boards['size'][0]}", f"#define BOARDS_H {boards['size'][1]}",
              "extern const short board_parts[BOARD_COUNT][4];", "",
              "/* How far it is to the edge of each thing: left, top, width and height on the stage, left and top on",
              " * outlines.png. There 128 is the edge, more is outside, and so many numbers are one pixel of the stage. */",
              f'#define OUTLINE_STEPS "{STEPS}"', f"#define OUTLINES_W {outlines['size'][0]}", f"#define OUTLINES_H {outlines['size'][1]}",
              "extern const short thing_outlines[THING_COUNT][6];", "", "#endif", ""]
    (ROOT / "runtime" / "launcher" / "table_places.h").write_text("\n".join(lines), encoding="ascii", newline="\n")
    lines = ['#include "table_places.h"', "", "/* Written by tools/launcher_art.py. */",
             *table_of("dive_papers", found["dive"], papers), *table_of("rise_papers", found["rise"], papers),
             "const short way_places[WAY_PLACES][2] = {",
             *[f"    {{ {x}, {y} }}," for x, y in way], "};", "",
             "const short board_parts[BOARD_COUNT][4] = {"]
    lines += [f"    {{ {', '.join(map(str, box))} }}," for box in boards["parts"].values()]
    lines += ["};", "", "const short thing_outlines[THING_COUNT][6] = {", "    { 0 },"]
    lines += [f"    {{ {', '.join(map(str, box))} }}," for box in outlines["boxes"]]
    lines += ["};", ""]
    (ROOT / "runtime" / "launcher" / "table_places.c").write_text("\n".join(lines), encoding="ascii", newline="\n")


def render_parts(wanted):
    if "photos" in wanted:
        with ThreadPoolExecutor(2) as pool:
            list(pool.map(lambda number: render(str(number), script="launcher_photos.py"), range(1, 5)))
            list(pool.map(develop_photo, range(1, 5)))
    if "papers" in wanted:
        subprocess.run([sys.executable, ROOT / "tools" / "launcher_papers.py", PAPERS], check=True)
    jobs = [(part, str(FRAMES), str(RISE)) if part == "ids" else (part,)
            for part in ("light", "ids", "outlines", "sheets", "grove", "boards") if part in wanted]
    for part, count in (("dive", FRAMES), ("rise", RISE)):
        if part in wanted:
            jobs += [(part, "0", str(count // 2), str(count)), (part, str(count // 2), str(count), str(count))]
    with ThreadPoolExecutor(2) as pool:
        list(pool.map(lambda job: render(*job), jobs))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parts = ["photos", "papers", "light", "ids", "outlines", "sheets", "dive", "grove", "rise", "boards"]
    parser.add_argument("parts", nargs="*", metavar="PART", help=", ".join(parts))
    parser.add_argument("--convert", action="store_true")
    args = parser.parse_args()
    if unknown := set(args.parts) - set(parts):
        parser.error(f"no part {unknown.pop()}")
    wanted = args.parts or parts
    for folder in (RENDER, ASSETS):
        folder.mkdir(parents=True, exist_ok=True)
    if not args.convert:
        render_parts(wanted)
    if args.convert and "photos" in wanted:
        for number in range(1, 5):
            develop_photo(number)
    steps = {"light": convert_light, "grove": lambda: convert_light("grove-"), "ids": convert_ids, "outlines": convert_outlines,
             "boards": convert_boards,
             "dive": lambda: convert_film("dive", dive_frame, FRAMES), "rise": lambda: convert_film("rise", rise_frame, RISE)}
    for part, step in steps.items():
        if part in wanted:
            step()
    write_places(convert_sheets())
    print(f"{sum(file.stat().st_size for file in ASSETS.glob('*.*')) / 1e6:.1f} MB in {ASSETS}")


if __name__ == "__main__":
    main()
