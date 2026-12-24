"""Draw the signs on the touch buttons: python tools/touch_icons.py

Writes runtime/touch_icons.h from the lines below, and a sheet of them to look at to
build/touch-icons.png (needs Pillow). A sign lies on a grid of 24 by 24 with y downwards. A line
is a row of points; O x y r is a circle, and A x y r from to a part of one, in degrees with 0 to
the right and 90 downwards. runtime/key_art.c puts them on the marble of a button of the
player's disc.
"""

import math
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
GRID, STEPS = 24, 35        # each number becomes one of the 36 digits 0 to z

ICONS = {
    # a leap over the ground
    "JUMP": ["O 13 3.6 2", "12.6 7 11 12", "12.3 8.4 7.6 9.4 5.6 5.8", "12.3 8.4 16.6 10 19.4 7.4",
             "11 12 15.6 13.6 14 18", "11 12 7.4 15 3.4 14", "3.5 21.6 9.5 21.6", "13 21.6 20.5 21.6"],
    "STRIKE": ["O 7 4 2", "7 7.4 7 14", "7 9 13.4 8.6", "7 9.4 3.6 12.4 6 14.6", "7 14 3.4 21.4", "7 14 11.4 17 11.6 21.4",
               "15.8 5.6 17.2 3.6", "17 8.4 21.4 8.4", "15.8 11.2 17.2 13.2"],
    "CROUCH": ["O 8 8.4 2", "9 11.6 12.6 16", "9.8 12.8 5.4 15", "12.6 16 7 16.8 8.4 21.4", "4 21.4 13 21.4",
               "18.5 4.5 18.5 14.5", "15.3 11.3 18.5 14.5 21.7 11.3"],
    "RUN": ["O 15.4 3.6 2", "14 7 11.4 12.6", "13.6 8.2 17 11 20.4 9.4", "13.6 8.2 9.4 8.2 7.4 11.6", "11.4 12.6 15.4 15.6 14 21",
            "11.4 12.6 9.4 17 4 17.6", "2.6 5 6.6 5", "1.6 9 4.6 9"],
    # two footprints, one ahead of the other
    "SNEAK": ["7 14.6 5 11 5.4 7.6 7.6 6 9.8 7.6 10.2 11 9.4 14.6 7 14.6", "7 17 9.4 17 9.2 19.4 8.2 20.2 7.2 19.4 7 17",
              "14.6 11.2 13.8 7.6 14.2 4.2 16.4 2.6 18.6 4.2 19 7.6 17 11.2 14.6 11.2", "14.6 13.6 17 13.6 16.8 16 15.8 16.8 14.8 16 14.6 13.6"],
    "LOOK": ["2.4 12 6 8 12 6 18 8 21.6 12 18 16 12 18 6 16 2.4 12", "O 12 12 3"],
    # a satchel
    "ITEM": ["4 10 20 10 19 20 5 20 4 10", "7.6 10 8 6 10 4 14 4 16 6 16.4 10", "4 10 12 15.4 20 10", "12 14.4 12 17"],
    "HAND": ["7 13.4 5 10.4 4 11.4 7.4 18.4 10 21 16 21 18.4 18 19 8.6", "19 8.6 17.6 7.4 16.2 8.6 16 12", "16.2 8.6 16 5.4 14.6 4.4 13.2 5.4 13 11.4",
             "13.2 5.4 12.6 3.2 11.2 2.6 10 3.6 10 11.4", "10 5.6 8.4 4.8 7 5.8 7 13.4"],
    "SLING": ["12 22 12 14", "12 14 8 11.4 6.4 7.4 6.6 2.6", "12 14 16 11.4 17.4 7.4 17.2 2.6", "6.6 4.6 10 9.4 14 9.4 17.2 4.6"],
    "THROW": ["O 5 17.4 2.6", "6.8 14.8 8.4 12.6", "A 13.6 14.6 8 200 340", "17.4 11.4 21.4 12.4 22 8.2"],
    "PAUSE": ["8.6 6 8.6 18", "15.4 6 15.4 18"],
    "SKIP": ["4.6 6 11.4 12 4.6 18 4.6 6", "11.4 6 18.2 12 11.4 18 11.4 6", "20.4 6 20.4 18"],
    "BACK": ["9.4 4.6 4 10 9.4 15.4", "4 10 15 10 18.6 11.4 20 14.6 18.6 17.8 15 19.2 10 19.2"],
    # an arrow that comes round to where it began
    "AGAIN": ["A 12 12.6 8 -40 250", "17.6 2.8 18.2 7.4 13.6 8"],
    "UP": ["12 20 12 4.6", "5.4 11 12 4.6 18.6 11"],
    "DOWN": ["12 4 12 19.4", "5.4 13 12 19.4 18.6 13"],
    "LEFT": ["20 12 4.6 12", "11 5.4 4.6 12 11 18.6"],
    "RIGHT": ["4 12 19.4 12", "13 5.4 19.4 12 13 18.6"],
    # a finger and where it touches
    "TAP": ["9.6 21 6 15.8 7.2 14.4 9.6 16 9.6 7.6 11 6.4 12.4 7.6 12.4 12.6 17 13.6 18.4 15.4 17.4 21", "A 11 7.4 4.6 160 380"],
    "SWIPE": ["9.6 21 6 15.8 7.2 14.4 9.6 16 9.6 7.6 11 6.4 12.4 7.6 12.4 12.6 17 13.6 18.4 15.4 17.4 21", "2.6 4.4 7.6 4.4",
              "4.6 2.2 2.4 4.4 4.6 6.6", "14.4 4.4 21.4 4.4", "19.4 2.2 21.6 4.4 19.4 6.6"],
    "STICK": ["O 12 12 9", "O 12 12 3.6", "12 5.4 12 5.4", "12 18.6 12 18.6", "5.4 12 5.4 12", "18.6 12 18.6 12"],
}


def points(line):
    kind, *numbers = line.split() if line[0] in "OA" else ("", *line.split())
    numbers = [float(number) for number in numbers]
    if not kind:
        return list(zip(numbers[::2], numbers[1::2]))
    x, y, r = numbers[:3]
    start, end = numbers[3:] if kind == "A" else (0, 360)
    count = max(3, round(abs(end - start) / 24))
    return [(x + r * math.cos(math.radians(start + (end - start) * i / count)),
             y + r * math.sin(math.radians(start + (end - start) * i / count))) for i in range(count + 1)]


def packed(line):
    digits = "0123456789abcdefghijklmnopqrstuvwxyz"
    return "".join(digits[max(0, min(STEPS, round(value * STEPS / GRID)))] for point in points(line) for value in point)


def main():
    most = max(len(lines) for lines in ICONS.values()) + 1
    text = ["/* Written by tools/touch_icons.py. Each line is a row of points, a digit from 0 to z for x and one for y. */",
            "#ifndef FOUND_EXPEDITION_TOUCH_ICONS_H", "#define FOUND_EXPEDITION_TOUCH_ICONS_H", "",
            f"enum {{ TOUCH_ICON_LINES = {most} }};", "#define TOUCH_ICONS(X) \\"]
    text += [f"    X({name}, {', '.join(chr(34) + packed(line) + chr(34) for line in lines)}) \\" for name, lines in ICONS.items()]
    (ROOT / "runtime" / "touch_icons.h").write_text("\n".join(text) + "\n\n#endif\n", encoding="utf-8", newline="\n")
    try:
        from PIL import Image, ImageDraw
    except ImportError:
        print("runtime/touch_icons.h written; without Pillow there is no sheet")
        return
    cell, columns, scale = 200, 6, 6.4
    sheet = Image.new("RGB", (cell * columns, cell * math.ceil(len(ICONS) / columns)), "#3f5a4c")
    draw = ImageDraw.Draw(sheet)
    for number, (name, lines) in enumerate(ICONS.items()):
        left, top = number % columns * cell, number // columns * cell
        draw.ellipse((left + 8, top + 8, left + cell - 8, top + cell - 8), fill="#1b1d1e", outline="#8f9490", width=4)
        for line in lines:
            row = [(left + cell / 2 + (x - 12) * scale * 0.88, top + cell / 2 + (y - 12) * scale * 0.88) for x, y in points(line)]
            draw.line(row, fill="#e4e0d6", width=9, joint="curve")
            for x, y in row:
                draw.ellipse((x - 4.5, y - 4.5, x + 4.5, y + 4.5), fill="#e4e0d6")
        draw.text((left + 10, top + 6), name, fill="#ffcf7a")
    sheet.save(ROOT / "build" / "touch-icons.png")
    print("runtime/touch_icons.h and build/touch-icons.png written")


if __name__ == "__main__":
    main()
