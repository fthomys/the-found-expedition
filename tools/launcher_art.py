"""Make the launcher's pictures: python tools/launcher_art.py

    python tools/launcher_art.py                    everything, some minutes with a fast graphics card
    python tools/launcher_art.py light sheets       only these parts: papers, light, ids, sheets, dive, grove, rise, boards
    python tools/launcher_art.py --convert boards   only turn what is rendered into assets/launcher/

Papers are drawn by tools/launcher_papers.py, the table is rendered by tools/launcher_table.py. Into
assets/launcher/:

    moon.jpg, lamp.jpg, fire.jpg      the table in the light of each, added up by the launcher
    normal.jpg, colour.jpg            for the light of the pointer
    depth.jpg                         how near everything is, for the shift when the pointer moves
    things.png                        which thing is where, 20 a number
    way.png                           the way on the map: red, how far along green, the cross blue
    card, telegram                    .jpg and what is solid of them, .png
    stamps.png                        the four stamps in white
    dive.mjpeg                        the way down to the cross, JPEG pictures one after the other
    grove-*.jpg                       the jungle behind the table, the same as the table's
    rise.mjpeg                        the way up to it
    boards-moon, boards-lamp, .png    what hangs there in both lights, and what is solid of it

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
FRAMES, RISE = 48, 20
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


def render(*arguments):
    log = WORK / f"{'-'.join(arguments)}.log"
    with open(log, "w", encoding="utf-8") as output:
        code = subprocess.run([blender(), "-b", "--python-exit-code", "3", "-P", ROOT / "tools" / "launcher_table.py", "--",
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
        save(f"{of}{name}.jpg", (np.maximum(colour, 0) / SCALES[name]) ** (1 / 2.2), size)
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
    save(f"{of}depth.jpg", 1 - np.clip((depth - near) / (far - near), 0, 1), (960, 540), 90)


def convert_ids():
    found = load("ids")
    Image.fromarray((found["Index"] * 20).astype("uint8")).save(ASSETS / "things.png", optimize=True)
    way = [Image.fromarray(bytes_of(found["way"][..., i])) for i in range(3)]
    # The progress reaches past the line, so that the soft edge of the line has one too.
    Image.merge("RGB", (way[0].filter(ImageFilter.GaussianBlur(.7)), way[1].filter(ImageFilter.MaxFilter(5)),
                        way[2].filter(ImageFilter.GaussianBlur(.7)))).save(ASSETS / "way.png", optimize=True)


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


def film_picture(colour):
    file = io.BytesIO()
    Image.fromarray(bytes_of(tone(colour))).save(file, "JPEG", quality=80, optimize=True)
    return file.getvalue()


def dive_frame(number):
    found = load(f"dive-{number:03}")
    colour = with_way(found["Combined"][..., :3], found["way"])
    y = np.mgrid[0:colour.shape[0], 0:1][0][..., None] / colour.shape[0]
    return film_picture(colour * (1 + 1.15 * rise(.5926, .9259, y) * (1 - number / (FRAMES - 1))) * 1.02)


def rise_frame(number):
    """From the light of the table to that of the grove, which has air and no brighter foreground."""
    found, up = load(f"rise-{number:03}"), rise(0, 1, number / (RISE - 1))
    colour = with_way(found["Combined"][..., :3], found["way"])
    free = np.clip(found["way"][..., 1], 0, 1) * (found["Mist"] > .2)
    colour = haze(colour, found["Mist"], free, places()["moon"][number], up)
    y, x = np.mgrid[0:colour.shape[0], 0:colour.shape[1]] / np.array(colour.shape[:2])[:, None, None]
    edge = 1 - .55 * ((x - .5) ** 2 + (y - .5) ** 2)
    return film_picture(colour * ((1 + 1.15 * rise(.5926, .9259, y) * (1 - up)) * edge * 1.02)[..., None])


def convert_film(name, picture, count):
    with ThreadPoolExecutor(max(1, (os.cpu_count() or 4) // 2)) as pool:
        (ASSETS / f"{name}.mjpeg").write_bytes(b"".join(pool.map(picture, range(count))))


def convert_boards():
    """Both lights in one size, and what is solid. The colours go on past the edge, or it would have a dark seam."""
    for name in ("moon", "lamp"):
        found = load(f"boards-{name}")["Combined"]
        solid = np.clip(found[..., 3:], 0, 1)
        colour = Image.fromarray(bytes_of(tone(found[..., :3] / np.maximum(solid, 1e-3) * BOARD_LIGHT[name]) * (solid > .5)))
        spread = colour.filter(ImageFilter.MaxFilter(5))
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
    found, boards = places(), json.loads((RENDER / "boards.json").read_text(encoding="ascii"))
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
              "extern const short board_parts[BOARD_COUNT][4];", "", "#endif", ""]
    (ROOT / "runtime" / "launcher" / "table_places.h").write_text("\n".join(lines), encoding="ascii", newline="\n")
    lines = ['#include "table_places.h"', "", "/* Written by tools/launcher_art.py. */",
             *table_of("dive_papers", found["dive"], papers), *table_of("rise_papers", found["rise"], papers),
             "const short way_places[WAY_PLACES][2] = {",
             *[f"    {{ {x}, {y} }}," for x, y in way], "};", "",
             "const short board_parts[BOARD_COUNT][4] = {"]
    lines += [f"    {{ {', '.join(map(str, box))} }}," for box in boards["parts"].values()]
    lines += ["};", ""]
    (ROOT / "runtime" / "launcher" / "table_places.c").write_text("\n".join(lines), encoding="ascii", newline="\n")


def render_parts(wanted):
    if "papers" in wanted:
        subprocess.run([sys.executable, ROOT / "tools" / "launcher_papers.py", PAPERS], check=True)
    jobs = [(part, str(FRAMES), str(RISE)) if part == "ids" else (part,)
            for part in ("light", "ids", "sheets", "grove", "boards") if part in wanted]
    for part, count in (("dive", FRAMES), ("rise", RISE)):
        if part in wanted:
            jobs += [(part, "0", str(count // 2), str(count)), (part, str(count // 2), str(count), str(count))]
    with ThreadPoolExecutor(2) as pool:
        list(pool.map(lambda job: render(*job), jobs))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parts = ["papers", "light", "ids", "sheets", "dive", "grove", "rise", "boards"]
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
    steps = {"light": convert_light, "grove": lambda: convert_light("grove-"), "ids": convert_ids, "boards": convert_boards,
             "dive": lambda: convert_film("dive", dive_frame, FRAMES), "rise": lambda: convert_film("rise", rise_frame, RISE)}
    for part, step in steps.items():
        if part in wanted:
            step()
    write_places(convert_sheets())
    print(f"{sum(file.stat().st_size for file in ASSETS.glob('*.*')) / 1e6:.1f} MB in {ASSETS}")


if __name__ == "__main__":
    main()
