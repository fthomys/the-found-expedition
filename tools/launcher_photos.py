"""The four photos of the expedition on the launcher's table, scenes of our own that tell it from place 1 to 4.
Blender runs it:

    blender -b -P tools/launcher_photos.py -- PAPERS OUT 1|2|3|4 [PERCENT]

1 the crash, 2 the crocodile, 3 the swing over the gorge, 4 the treasure. PERCENT of the size is for trying things.
tools/launcher_art.py calls it, puts the sky behind and develops the pictures (assets/launcher/sources/photo-N.jpg).
"""

import json
import math
import os
import random
import sys

import bpy
import numpy as np
from mathutils import Euler, Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import launcher_table as t

SIZE = (2100, 1920)
own = random.Random(8)
anchors = {}        # places in the picture that are needed for developing it


def limb(start, end, first, second, material, parent):
    """An arm or a leg: thicker at one end, round at both."""
    length = (Vector(end) - Vector(start)).length
    ends = [(first * math.sin(a), (-first * math.cos(a)) / length) for a in np.linspace(0, math.pi / 2, 5)]
    ends += [(second * math.cos(a), 1 + second * math.sin(a) / length) for a in np.linspace(0, math.pi / 2, 5)]
    return t.rod(start, end, ends, material, parent, 20)


def ball(at, size, material, parent=None, turned=(0, 0, 0)):
    thing = t.lathe("ball", [(math.sin(a), -math.cos(a)) for a in np.linspace(0, math.pi, 18)], material, 32, parent, at, turned=turned)
    thing.scale = size if hasattr(size, "__len__") else (size,) * 3
    return thing


def hat(at, turned, size, parent=None):
    felt, band = t.plain("felt", (.30, .17, .08), .85, 0, .4, 9, .4), t.plain("band", (.05, .025, .015), .6, 0, .3)
    hold = t.group("hat", at, 0)
    hold.parent, hold.rotation_euler, hold.scale = parent, turned, (size,) * 3
    angle = np.linspace(0, 2 * np.pi, 64, endpoint=False)
    rings = [(.10, .31), (.17, .34), (.20, .30), (.225, .10), (.23, .0), (.30, -.012), (.40, .0), (.43, .012), (.40, -.006), (.23, -.02)]
    points = [(r * math.cos(a) * 1.12, r * math.sin(a), z + (.07 * math.sin(a) ** 2 * max(0, r - .24) / .19 if r > .24 else 0)
               - (.07 * math.exp(-(math.sin(a) * r / .05) ** 2) if z > .28 else 0)) for r, z in rings for a in angle]
    points += [(0, 0, .25)]
    faces = [*map(tuple, t.grid(64, len(rings), True)), *[(len(points) - 1, i, (i + 1) % 64, (i + 1) % 64) for i in range(64)]]
    t.mesh("hat", points, faces, felt, parent=hold)
    t.lathe("band", [(.232, .0), (.240, .02), (.235, .07), (.226, .08)], band, 48, hold).scale = (1.12, 1, 1)
    return hold


def explorer(at, turned, joints, size=1.0, parent=None, parachute=False):
    """Somebody with a hat, about 1.8 tall, looking along x. `joints` are the middles of the body's parts."""
    shirt, trousers = t.plain("shirt", (.50, .38, .20), .9, 0, .4, 14, .5), t.plain("trousers", (.17, .12, .07), .9, 0, .4, 12, .5)
    skin, boots = t.plain("skin", (.55, .30, .18), .6, 0, .1), t.plain("boots", (.06, .03, .018), .5, 0, .3)
    body = t.group("explorer", at, 0)
    body.parent, body.rotation_euler, body.scale = parent, turned, (size,) * 3
    hip, chest, head = (Vector(joints[name]) for name in ("hip", "chest", "head"))
    limb(hip, chest, .155, .20, shirt, body)
    limb(chest, chest.lerp(head, .5), .10, .06, skin, body)
    ball(head, (.115, .105, .14), skin, body)
    up = (head - chest).normalized()
    hat(head + up * .075, up.to_track_quat("Z", "X").to_euler(), .56, body)
    hair, black = t.plain("hair", (.12, .055, .02), .85, 0, .4, 20, .6), t.plain("pupil", (.012, .01, .01), .2)
    white = t.plain("eye white", (.80, .78, .72), .3, 0, 0)
    ball(head + Vector((-.030, 0, .012)), (.100, .112, .125), hair, body)
    ball(head + Vector((.125, 0, -.015)), (.030, .024, .030), skin, body)
    limb(head + Vector((.108, -.045, -.058)), head + Vector((.108, .045, -.058)), .017, .017, hair, body)
    for side in (-1, 1):
        ball(head + Vector((.092, side * .043, .022)), (.022, .026, .030), white, body)
        ball(head + Vector((.110, side * .042, .022)), (.008, .012, .015), black, body)
        limb(head + Vector((.104, side * .020, .062)), head + Vector((.090, side * .068, .066)), .009, .007, hair, body)
        ball(head + Vector((-.005, side * .112, -.005)), (.026, .016, .036), skin, body)
    limb(hip + Vector((-.02, 0, .02)), hip + Vector((.02, 0, .05)), .165, .165, trousers, body)
    for side, name in ((-1, "left"), (1, "right")):
        elbow, hand, knee, foot = (Vector(joints[f"{name} {part}"]) for part in ("elbow", "hand", "knee", "foot"))
        shoulder, thigh = chest + Vector((0, side * .19, .06)), hip + Vector((0, side * .09, -.04))
        limb(shoulder, elbow, .075, .058, shirt, body)
        limb(elbow, hand, .055, .040, skin, body)
        ball(hand, .055, skin, body)
        limb(thigh, knee, .105, .075, trousers, body)
        cuff = knee.lerp(foot, .38)
        limb(knee, cuff, .076, .070, trousers, body)
        limb(cuff, foot, .074, .056, boots, body)
        t.rod(cuff + (knee - foot) * .03, cuff - (knee - foot) * .07, [(0, 0), (.080, 0), (.086, .3), (.082, 1), (0, 1)], boots, body, 20)
        ahead = (foot - knee).normalized().cross(Vector((0, 1, 0)))
        limb(foot, foot + ahead * .17, .060, .050, boots, body)
        ball(elbow, .068, shirt, body)
    t.lathe("belt", [(.172, -.028), (.182, -.02), (.182, .02), (.172, .028)], boots, 28, body, hip + Vector((0, 0, .09)))
    t.box("buckle", (.02, .07, .055), hip + Vector((.185, 0, .09)), t.plain("buckle", (.70, .48, .16), .3, 1), body, .008, 2)
    scarf = t.plain("scarf", (.55, .05, .025), .8, 0, .3, 20, .4)
    neck = chest.lerp(head, .52)
    t.tube([neck + Vector((.105 * math.cos(b), .105 * math.sin(b), -.02 * math.cos(b))) for b in np.linspace(0, 2 * math.pi, 10)[:-1]], .036, scarf, body, True)
    limb(neck + Vector((.10, .02, -.03)), neck + Vector((.15, .05, -.20)), .034, .012, scarf, body)
    if parachute:
        harness(body, hip, chest, boots)
        return body
    strap = chest + Vector((.02, .20, .12))
    t.tube([strap, chest + Vector((.19, 0, -.08)), hip + Vector((.06, -.22, .02)), hip + Vector((-.16, -.10, .10)), chest + Vector((-.20, .08, .05)), strap],
           .018, boots, body, True)
    t.box("bag", (.24, .11, .20), hip + Vector((-.02, -.25, -.06)), boots, body, .03, 3)
    t.box("flap", (.25, .125, .10), hip + Vector((-.02, -.255, .005)), t.plain("flap", (.20, .10, .045), .6, 0, .4), body, .03, 3)
    return body


# Where the lines of the parachute come together, on both shoulders of the body.
RISERS = [Vector((-.10, side * .21, 2.12)) for side in (-1, 1)]


def harness(body, hip, chest, web):
    """The pack the parachute came out of, and the straps that hold it: over shoulders and chest and around the legs."""
    canvas, lining = t.plain("canvas", (.24, .25, .10), .9, 0, .45, 12, .5), t.plain("lining", (.60, .09, .04), .85, 0, .3, 10, .3)
    steel = t.plain("ring", (.55, .53, .48), .35, 1, .3)
    back = chest + Vector((-.33, 0, -.12))
    t.box("pack", (.26, .44, .54), back, canvas, body, .07, 4)
    t.box("pocket", (.10, .30, .22), back + Vector((-.15, 0, -.11)), canvas, body, .035, 3)
    # Open, with its flaps hanging out.
    t.box("inside", (.17, .34, .04), back + Vector((0, 0, .265)), lining, body, .01, 2)
    t.box("flap", (.03, .40, .26), back + Vector((-.20, 0, .27)), lining, body, .012, 2, (0, -.75, 0))
    for side in (-1, 1):
        t.box("flap", (.24, .03, .20), back + Vector((0, side * .29, .25)), lining, body, .012, 2, (side * .85, 0, 0))
        shoulder = chest + Vector((-.03, side * .17, .215))
        t.tube([back + Vector((.10, side * .16, .22)), shoulder, chest + Vector((.165, side * .15, .06)), chest + Vector((.185, side * .13, -.16)),
                hip + Vector((.10, side * .17, .14)), hip + Vector((-.12, side * .16, .12)), back + Vector((.10, side * .15, -.24))], .030, web, body)
        t.tube([hip + Vector((-.13, side * .12, .06)), hip + Vector((.0, side * .23, -.04)), hip + Vector((.15, side * .10, -.13)), hip + Vector((.02, side * .015, -.19)),
                hip + Vector((-.13, side * .06, -.10))], .026, web, body)
        riser = RISERS[side > 0]
        t.tube([shoulder + Vector((-.02, 0, 0)), shoulder.lerp(riser, .5) + Vector((-.01, side * .015, 0)), riser], .026, web, body)
        t.tube([riser + Vector((0, .035 * math.cos(b), .05 * math.sin(b))) for b in np.linspace(0, 2 * math.pi, 9)[:-1]], .012, steel, body, True)
    t.tube([chest + Vector((.19, -.13, -.08)), chest + Vector((.215, 0, -.085)), chest + Vector((.19, .13, -.08))], .026, web, body)
    t.box("clasp", (.03, .09, .07), chest + Vector((.235, 0, -.085)), steel, body, .01, 2)


def of(thing, point):
    """A place on something, in the scene."""
    bpy.context.view_layer.update()
    return thing.matrix_world @ Vector(point)


def parrot(at, turned, size):
    red, blue, yellow = (t.plain(name, colour, .6, 0, .3, 9, .3) for name, colour in
                         (("parrot red", (.62, .035, .02)), ("parrot blue", (.02, .10, .42)), ("parrot yellow", (.80, .48, .03))))
    pale, black = t.plain("parrot face", (.80, .76, .66), .6), t.plain("beak", (.03, .025, .02), .35)
    bird = t.group("parrot", at, 0)
    bird.rotation_euler, bird.scale = turned, (size,) * 3
    ball((0, 0, .30), (.15, .14, .24), red, bird, (0, -.25, 0))
    ball((.07, 0, .58), (.125, .115, .125), red, bird)
    ball((.13, 0, .56), (.08, .10, .08), pale, bird)
    ball((.21, 0, .55), (.075, .04, .07), black, bird, (0, .6, 0))
    for side in (-1, 1):
        ball((.13, side * .092, .60), .020, black, bird)
        ball((-.04, side * .125, .32), (.11, .045, .22), blue, bird, (0, -.30, 0))
        ball((.0, side * .135, .42), (.09, .040, .10), yellow, bird, (0, -.25, 0))
        t.tube([(.04, side * .05, .12), (.07, side * .05, 0)], .018, black, bird)
    for i, colour in ((-1, blue), (0, red), (1, blue)):
        ball((-.20, i * .035, -.10), (.030, .028, .34), colour, bird, (0, -.38, i * .1))


def glyph(at, size, material, seed, turned=(0, 0, 0)):
    """A sign cut into stone: a frame, and in it a pattern that is the same on both sides."""
    dice, parts = random.Random(seed), []
    cell = size / 7
    for i in range(7):
        parts += [((i - 3) * cell, side * 3 * cell) for side in (-1, 1)] + [(side * 3 * cell, (i - 3) * cell) for side in (-1, 1)]
    for row in range(5):
        for column in range(3):
            if dice.random() < .58:
                parts += [(side * column * cell, (row - 2) * cell) for side in ((-1, 1) if column else (1,))]
    turn = Euler(turned).to_matrix()
    t.many("glyph", t.brick(cell * .92, .07, cell * .92), [(Vector(at) + turn @ Vector((x, 0, z)), turned) for x, z in parts], material)


def camera_at(scene, at, look, lens, roll=0.0, sharp=None, stop=4.0):
    camera = t.add_camera(scene)
    camera.location = at
    camera.rotation_euler = ((Vector(look) - Vector(at)).to_track_quat("-Z", "Y") @ Euler((0, 0, math.radians(roll))).to_quaternion()).to_euler()
    camera.data.lens, camera.data.dof.use_dof = lens, sharp is not None
    camera.data.dof.focus_distance, camera.data.dof.aperture_fstop = sharp or 10, stop
    return camera


def bushes(count, seed):
    green = [t.leaf_green(f"crown{i}", (.020 + .01 * i, .065, .014), (.10 + .05 * i, .22, .035)) for i in range(3)]
    return [t.bush(f"crown{i}", green[i % 3], count, seed + i) for i in range(4)], green


def crash(scene, m):
    """A small aeroplane, nose first in the roof of the jungle; who flew it hangs beside it from a parachute."""
    camera_at(scene, (0, -14, 5.6), (0, 4, 5.75), 40, -3, 17.0, 2.4)
    crowns, green = bushes(230, 40)
    ferns = [t.fern(f"palm{i}", green[1], droop=1.1 + .2 * i, seed=i + 30) for i in range(2)]
    for _ in range(210):
        y = own.uniform(-7, 46)
        height = 1.3 * math.sin(y * .33) + own.uniform(-.8, .8) - max(0, 5 - y) * .30 + max(0, y - 12) * .07
        t.put(own.choice(crowns), (own.uniform(-1, 1) * (8 + y * .62), y, height - 1.6), (own.uniform(-.3, .3), own.uniform(-.3, .3), own.uniform(0, 6)),
              own.uniform(1.9, 3.3))
    for x, y, z, size in ((-6.4, 9, 3.2, 1.5), (7.2, 13, 4.2, 1.7), (-9.5, 21, 4.8, 1.9), (3.0, 27, 5.0, 1.8)):
        t.tube([(x + .5, y, -3), (x + .1, y, z * .4), (x, y, z)], .16, m["leather"])
        t.rng = own
        t.clump(ferns, (x, y, z), 11, size * .62, (-.1, .7))
    yellow, red = t.plain("yellow paint", (.85, .42, .035), .42, 0, .4, 2.2, .1), t.plain("red paint", (.50, .035, .018), .42, 0, .4, 2.5, .1)
    plane = t.group("plane", (1.35, 3.2, 5.15), 0)
    nose = Vector((-.50, -.30, -.81)).normalized()
    top = nose.cross(Vector((.90, .05, -.43))).normalized()
    plane.rotation_euler = Matrix((nose, top.cross(nose), top)).transposed().to_euler()
    anchors["smoke"] = plane.location + nose * 1.7
    along = (0, math.pi / 2, 0)
    t.lathe("hull", [(0, -4.35), (.10, -4.3), (.24, -3.4), (.46, -1.7), (.64, -.2), (.70, .9), (.68, 1.35)], yellow, 40, plane, turned=along)
    t.lathe("stripe", [(.645, -.25), (.655, -.24), (.672, .02), (.665, .03)], red, 40, plane, turned=along)
    t.lathe("cowl", [(.68, 1.28), (.80, 1.36), (.84, 1.7), (.80, 2.05), (.66, 2.18), (.60, 2.10), (.58, 1.9)], red, 40, plane, turned=along)
    t.lathe("engine", [(0, 2.0), (.58, 2.0)], m["black"], 24, plane, turned=along)
    for i in range(7):
        a = i * 2 * math.pi / 7
        t.rod((2.03, .16 * math.cos(a), .16 * math.sin(a)), (2.03, .54 * math.cos(a), .54 * math.sin(a)), [(0, 0), (.09, 0), (.10, .9), (0, 1)],
              m["steel"], plane, 12)
    t.lathe("spinner", [(.20, 2.1), (.19, 2.35), (.10, 2.55), (0, 2.6)], m["steel"], 24, plane, turned=along)
    t.box("blade", (.07, .24, 1.35), (2.38, .12, .78), m["dark leather"], plane, .03, 3, (.12, .10, .25))
    t.box("blade", (.07, .24, .62), (2.38, -.05, -.42), m["dark leather"], plane, .03, 3, (-.10, 0, .25))
    t.box("blade", (.07, .24, .55), (2.62, -.15, -.92), m["dark leather"], plane, .03, 3, (-.35, -.95, .25))
    for side, reach in ((1, 4.3), (-1, 2.5)):
        t.box("wing", (1.45, reach, .15), (.45, side * (reach / 2 + .12), .86), yellow, plane, .07, 4)
        t.box("band", (1.47, .34, .165), (.45, side * (reach - .75), .86), red, plane, .07, 4)
        t.tube([(.75, side * .45, -.25), (.70, side * 2.0, .80)], .045, m["steel"], plane)
        t.tube([(.15, side * .45, -.25), (.20, side * 2.0, .80)], .045, m["steel"], plane)
        t.tube([(.95, side * .3, -.5), (1.05, side * .72, -1.05)], .06, m["steel"], plane)
        t.lathe("wheel", [(0, -.10), (.16, -.10), (.30, -.09), (.36, 0), (.30, .09), (.16, .10), (0, .10)], m["black"], 28, plane, (1.05, side * .78, -1.08),
                turned=(math.pi / 2, 0, 0))
        t.box("tail", (.85, 1.35, .09), (-3.72, side * .72, .16), yellow, plane, .04, 3)
        t.box("window", (.80, .03, .34), (.55, side * .66, .36), m["black"], plane, .02, 2)
    t.box("torn", (1.40, 1.35, .14), (.95, -3.22, .62), yellow, plane, .06, 3, (.55, .35, -.35))
    t.box("spar", (.10, 1.0, .07), (.30, -2.85, .84), m["dark leather"], plane, .02, 2, (.10, 0, .15))
    t.box("spar", (.08, .7, .06), (.72, -2.80, .82), m["dark leather"], plane, .02, 2, (.25, 0, -.10))
    for x in (.15, .95):
        t.tube([(x, -2.4, .84), (x + .10, -2.75, .62), (x + .25, -2.95, .66)], .016, m["steel"], plane)
    fin = [(x, y, z) for y in (-.045, .045) for x, z in ((-4.35, .05), (-3.15, .22), (-3.75, 1.35), (-4.40, 1.45))]
    t.mesh("fin", fin, [(0, 1, 2, 3), (4, 7, 6, 5), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)], red, False, parent=plane)
    t.letters("T.F.E. 1", .52, m["black"], plane, (-1.55, .545, .02), (math.pi / 2, 0, math.pi), .01)
    t.letters("T.F.E. 1", .52, m["black"], plane, (-1.55, -.545, .02), (math.pi / 2, 0, 0), .01)

    # What an old machine has: ribs under the cloth, seams, an emblem, patches, holes, and an open cockpit.
    dark = t.plain("seam", (.30, .13, .02), .7, 0, .2)
    ribs = [((.45, side * y, .938), (0, 0, 0)) for side, reach in ((1, 4.3), (-1, 2.5)) for y in np.arange(.45, reach + .02, .42)]
    t.many("ribs", t.brick(1.36, .022, .012), ribs, dark, plane)
    t.many("rivets", t.dome(.020, .6, 8), [((x, side * y, .938), (0, 0, 0)) for side, reach in ((1, 4.3), (-1, 2.5)) for y in np.arange(.24, reach + .02, .105)
                                         for x in (-.20, 1.10)], m["steel"], plane)
    for z in (-3.3, -2.4, -1.35, .55):
        reach = float(np.interp(z, [-4.3, -3.4, -1.7, -.2, .9], [.10, .24, .46, .64, .70]))
        t.lathe("seam", [(reach + .004, z - .012), (reach + .012, z), (reach + .008, z + .012)], dark, 40, plane, turned=along)
    rose = [(0, 0, .02)]
    for i in range(16):
        reach = .13 if i % 2 else .56 if i % 4 == 0 else .36
        rose.append((reach * math.cos(i * math.pi / 8), reach * math.sin(i * math.pi / 8), .008))
    cloth = t.plain("emblem", (.84, .76, .58), .6, 0, .3)
    t.lathe("disc", [(0, .004), (.62, .004), (.63, 0)], cloth, 48, plane, (.45, 2.35, .938))
    t.mesh("rose", rose, [(0, i + 1, (i + 1) % 16 + 1, (i + 1) % 16 + 1) for i in range(16)], red, False, parent=plane).location = (.45, 2.35, .940)
    for x, y, wide, long_, turn in ((.72, 3.55, .42, .34, .2), (.20, -.95, .36, .44, -.3)):
        t.box("patch", (wide, long_, .02), (x, y, .945), cloth, plane, .004, 1, (0, 0, turn))
        edge = [(a * wide * .44, side * long_ * .44, 0) for a in np.linspace(-1, 1, 6) for side in (-1, 1)] + [(side * wide * .44, b * long_ * .44, 1) for b in np.linspace(-.8, .8, 5) for side in (-1, 1)]
        t.many("stitches", t.brick(.05, .012, .01), [(Vector((x, y, .958)) + Euler((0, 0, turn)).to_matrix() @ Vector((a, b, 0)), (0, 0, turn + (math.pi / 2 if up else 0)))
                                                     for a, b, up in edge], m["black"], plane)
    hole = [((.26 + .06 * math.sin(k * 4.1)) * math.cos(a), (.20 + .05 * math.cos(k * 2.7)) * math.sin(a), 0) for k, a in enumerate(np.linspace(0, 2 * math.pi, 14)[:-1])]
    torn = t.mesh("hole", [(0, 0, 0), *hole], [(0, i + 1, (i + 1) % 13 + 1, (i + 1) % 13 + 1) for i in range(13)], m["black"], False, parent=plane)
    torn.location = (.30, -1.72, .944)
    t.many("ribs", t.brick(.52, .03, .02), [((.30, -1.72 + d, .952), (0, 0, .1 * d)) for d in (-.10, .06)], m["leather"], plane)
    ball((-1.02, 0, .40), (.46, .32, .20), m["black"], plane)
    t.tube([(-1.02 + .46 * math.cos(a), .32 * math.sin(a), .56 - .06 * math.cos(a)) for a in np.linspace(0, 2 * math.pi, 15)[:-1]], .045, m["leather"], plane, True)
    t.box("seat", (.10, .40, .36), (-1.34, 0, .62), m["leather"], plane, .05, 3, (0, -.25, 0))
    t.box("screen", (.03, .46, .26), (-.56, 0, .72), m["glass"], plane, .01, 2, (0, -.5, 0))
    for side in (-1, 1):
        for k in range(4):
            t.tube([(1.55 - .20 * k, side * .74, .10), (1.42 - .20 * k, side * .90, .02), (1.12 - .20 * k, side * .92, -.02)], .042, m["black"], plane)
    fire = t.Material("fire")
    burning = fire.n("Emission", i_Color=(1.0, .34, .05, 1), i_Strength=9)
    fire.tree.links.new(burning.outputs[0], fire.n("OutputMaterial").inputs[0])
    tip = of(plane, (1.75, 0, .75))
    for dx, dy, size in ((0, -.15, .70), (.28, 0, .52), (-.26, -.05, .46), (.46, -.2, .34), (-.05, -.35, .38)):
        flame = t.lathe("flame", [(0, 0), (.20, .12), (.27, .34), (.17, .72), (.06, 1.05), (0, 1.2)], fire.material, 20, None, tip + Vector((dx, dy, -.10)),
                        turned=(own.uniform(-.2, .2), own.uniform(-.1, .35), 0))
        flame.scale = (size,) * 3
    t.lamp("POINT", tip + Vector((0, -.7, .4)), (1, .42, .10), 90, .3)
    parrot(of(plane, (-4.36, 0, 1.46)), (0, 0, -2.2), 1.35)
    # The luggage did not stay on board.
    t.box("case", (.95, .30, .64), (3.75, 1.3, 3.10), m["leather"], None, .06, 4, (.25, .35, .3))
    for x in (-.24, .24):
        t.box("strap", (.09, .325, .665), Vector((3.75, 1.3, 3.10)) + Euler((.25, .35, .3)).to_matrix() @ Vector((x, 0, 0)), m["dark leather"], None, .01, 2, (.25, .35, .3))
    paper = t.plain("sheet", (.82, .77, .62), .9, 0, .2)
    for _ in range(15):
        t.box("sheet", (.30, .40, .008), (own.uniform(1.6, 5.4), own.uniform(1.2, 4), own.uniform(4.2, 8.6)), paper, None, 0, 1, [own.uniform(-1.4, 1.4) for _ in range(3)])
    # Startled birds, torn leaves, and what broke on the way down.
    bird = t.plain("bird", (.045, .03, .035), .9)
    for _ in range(16):
        x, z, size, flap = own.uniform(-6.5, 7.5), own.uniform(8.2, 11.6), own.uniform(.22, .42), own.uniform(-.25, .40)
        wing = [(-1, flap), (-.45, flap * .8 + .12), (0, 0), (.45, flap * .8 + .12), (1, flap), (.42, flap * .5), (0, -.14), (-.42, flap * .5)]
        t.mesh("bird", [(x + a * size, 17, z + c * size) for a, c in wing], [(0, 1, 7, 7), (1, 2, 6, 7), (2, 3, 5, 6), (3, 4, 5, 5)], bird, False)
    loose = t.broad_leaf("loose", green[1], 9, 1, .42, .6)
    for _ in range(34):
        t.put(loose, (1.2 + own.gauss(0, 1.8), own.uniform(1.6, 4), 4.6 + abs(own.gauss(0, 1.7))), [own.uniform(-3, 3) for _ in range(3)], own.uniform(.22, .42))
    for x, y, z, lean in ((-.6, 2.2, 3.4, -.5), (2.6, 2.6, 3.3, .55), (.5, 1.4, 2.9, -.2)):
        t.tube([(x, y, z - 1.2), (x + lean * .5, y, z), (x + lean * 1.1, y - .1, z + .85)], .07, m["leather"])
        t.lathe("splinter", [(.075, 0), (.05, .10), (0, .26)], t.plain("fresh wood", (.72, .50, .26), .8), 7, None, (x + lean * 1.08, y - .1, z + .82), turned=(0, lean, 0))
    petal = t.plain("blossom", (.80, .16, .20), .6, 0, .3, 3, .1)
    petals = t.broad_leaf("petal", petal, 3, 1, .42, .5)
    for _ in range(13):
        x, y, turn = own.uniform(-7, 7), own.uniform(-1.5, 3), own.uniform(0, 1)
        for i in range(6):
            t.put(petals, (x, y, 1.3 + .24 * y + .25 * own.random()), (0, -.75, turn + i * math.pi / 3), .30)

    # The lines run from the edge of the canopy to the two risers on the shoulders.
    pilot = explorer((-3.75, 4.0, 3.55), (0, 0, -.62), {
        "hip": (0, 0, .95), "chest": (.02, 0, 1.40), "head": (.09, 0, 1.74), "left elbow": (.16, -.40, 1.58), "left hand": (-.07, -.24, 1.90),
        "right elbow": (.16, .40, 1.58), "right hand": (-.07, .24, 1.90), "left knee": (.30, -.13, .62), "left foot": (.14, -.15, .20),
        "right knee": (.20, .13, .55), "right foot": (-.12, .14, .18)}, 1.42, parachute=True)
    silk = [t.plain("silk", (.86, .80, .66), .8, 0, .2, 5, .2), t.plain("red silk", (.62, .07, .03), .8, 0, .2, 5, .2)]
    held, gores = [of(pilot, point) for point in RISERS], 14
    chute = t.group("chute", (held[0] + held[1]) / 2 + Vector((-.25, .1, 2.75)), 0)
    chute.rotation_euler = (-.04, -.09, 0)
    for i in range(gores):
        a = np.linspace(i, i + 1, 9) * 2 * np.pi / gores
        down = np.linspace(.05, 1, 14) * math.radians(84)
        swell = 1 + .075 * np.sin(np.linspace(0, np.pi, 9))
        points = [(1.95 * math.sin(d) * math.cos(b) * (1 + (w - 1) * d), 1.95 * math.sin(d) * math.sin(b) * (1 + (w - 1) * d), 1.45 * math.cos(d) - .10 * (w - 1) / .075 * d ** 4)
                  for d in down for b, w in zip(a, swell)]
        t.mesh("gore", points, t.grid(9, 14), silk[i % 2], parent=chute)
        edge = of(chute, (1.94 * math.cos(a[0]), 1.94 * math.sin(a[0]), .15))
        side = min(held, key=lambda point: (point - edge).length)
        t.tube([edge, edge.lerp(side, .5) + Vector((0, 0, -.03)), side], .012, m["cream"])
    t.lathe("vent", [(.10, .0), (.13, .03), (.16, .0)], m["cream"], 24, chute, (0, 0, 1.44))
    t.lamp("SUN", (9, 4.5, 4.2), (1.0, .52, .20), 7.0, .02, (0, 0, 0))
    t.lamp("AREA", (-9, -8, 14), (.50, .60, .95), 1700, 14, (0, 6, 2))
    t.lamp("AREA", (3, -9, 9), (1.0, .80, .62), 420, 5, (0, 4, 5))


def jaw(material, inside, length, wide, high, parent, upper):
    """Half of a crocodile's snout along -y, its hinge at the middle, open to the other half."""
    down, across = 90, 46
    u, v = np.meshgrid(np.linspace(0, 1, across), np.linspace(0, 1, down))
    width = wide * (1 - .50 * v ** .85 + .13 * np.exp(-((v - .93) / .075) ** 2) + .05 * np.sin(v * 15)) * np.sqrt(np.clip(1 - np.clip((v - .93) / .07, 0, 1) ** 2, 0.02, 1))
    tall = high * (1 - .62 * v ** .7) + (.22 * np.exp(-((v - .93) / .06) ** 2) if upper else 0)
    angle = np.pi * u
    x = width * np.sign(np.cos(angle)) * np.abs(np.cos(angle)) ** .75
    bumps = .055 * np.maximum(0, np.sin(v * 70)) * np.maximum(0, np.cos(np.clip(np.abs(x) / wide * 9 % 2 - 1, -1, 1) * np.pi / 2)) * (np.sin(angle) > .45)
    z = tall * np.sin(angle) ** .8 + bumps + .03 * (t.rough(x * 4 + 9, v * 22, 5) - .5)
    points = np.stack([x, -length * v, z if upper else -z], -1).reshape(-1, 3)
    t.mesh("jaw", points, t.grid(across, down), material, parent=parent)
    x = width * (1 - 2 * u)
    ridge = .07 * np.exp(-(x / .06) ** 2) + .025 * np.sin(v * 60) * np.exp(-(x / .5) ** 2)
    z = .30 * tall * (1 - (x / np.maximum(width, .01)) ** 2) - (ridge if upper else 0)
    t.mesh("mouth", np.stack([x, -length * v, z if upper else -z], -1).reshape(-1, 3), t.grid(across, down), inside, parent=parent)
    gum, tooth = t.plain("gum", (.42, .10, .09), .35, 0, .3, 8, .2), t.plain("tooth", (.80, .70, .48), .3, 0, .35, 7, .1)
    for side in (-1, 1):
        row = [(side * width[int(s * (down - 1)), 0] * .93, -length * s, 0) for s in np.linspace(.12, .985, 24)]
        t.tube(row, .055, gum, parent)
        for i, s in enumerate(np.linspace(.20, .975, 15)):
            size = (.20 + .16 * abs(math.sin(i * 1.9 + (0 if upper else 1.2))) + (.14 if s > .85 else 0)) * (.6 + .4 * s)
            edge = side * float(np.interp(s, np.linspace(0, 1, down), width[:, 0])) * .93
            point = t.lathe("tooth", [(.30, -.12), (.29, .08), (.21, .45), (.10, .80), (0, 1)], tooth, 14, parent, (edge, -length * s, 0),
                            turned=((math.pi if upper else 0) + own.uniform(-.12, .12), side * (-.16 if upper else .16), 0))
            point.scale = (size, size, size * 1.75)
    return width


def crocodile(scene, m):
    """It snaps at the camera, with somebody's hat on a tooth."""
    camera_at(scene, (3.75, -7.7, 2.75), (.12, -1.05, 1.62), 31, 6, 6.6, 3.4)
    hide = t.Material("hide")
    cells = hide.n("TexVoronoi", i_Vector=hide.place(), i_Scale=5.5)
    cells.feature = "DISTANCE_TO_EDGE"
    edge = hide.spread(cells.outputs["Distance"], 0, .11)
    tone = hide.ramp(hide.noise(1.3, 5, .6), [(.3, (.045, .075, .018)), (.55, (.12, .16, .035)), (.75, (.24, .24, .07))])
    hide = hide.finish(hide.mix(hide.spread(edge, 0, 1, .75, 0), tone, (.012, .018, .008)), .36, 0, hide.bump(edge, .75, .06), .6)
    pink = t.plain("palate", (.62, .20, .17), .30, 0, .45, 3, .3)
    upper, lower = t.group("upper", (0, 1.2, 1.18), 0), t.group("lower", (0, 1.2, 1.06), 0)
    upper.rotation_euler, lower.rotation_euler = (math.radians(-33), 0, 0), (math.radians(9), 0, 0)
    jaw(hide, pink, 4.6, 1.16, .95, upper, True)
    jaw(hide, pink, 4.4, 1.10, .62, lower, False)
    ball((0, -1.9, -.02), (.52, 1.55, .13), t.plain("tongue", (.66, .19, .18), .28, 0, .3, 5, .35), lower)
    ball((0, .55, 0), (1.12, .85, .95), pink, None).location = (0, 1.55, 1.1)
    ball((0, 2.4, .72), (1.25, 1.75, .98), hide)
    eye = t.Material("eye")
    eye = eye.finish((.95, .62, .04), .08, 0, None, .8, Emission_Color=(1, .55, .03, 1), Emission_Strength=.35)
    for side in (-1, 1):
        ball((side * .66, -.18, 1.02), (.42, .48, .44), hide, upper)
        ball((side * .80, -.36, 1.20), (.30, .30, .30), eye, upper)
        ball((side * .93, -.60, 1.23), (.050, .070, .215), m["black"], upper, (.25, 0, side * .55))
        ball((side * .75, -.28, 1.41), (.40, .44, .15), hide, upper, (.40, side * .30, 0))
        ball((side * .21, -4.27, .44), (.13, .15, .09), hide, upper)
        ball((side * .22, -4.33, .50), (.055, .07, .04), m["black"], upper)
    hat((-.42, -4.33, -.50), (math.radians(208), math.radians(20), .4), 1.9, upper)
    water = t.Material("water")
    ripples = water.math("ADD", water.noise(1.1, 4, .55, twist=.6), water.math("MULTIPLY", water.noise(5, 3), .25))
    # Foam where the water is torn up: in a ring around the jaw, in shreds further out.
    from_jaw = water.n("Mapping", i_Vector=water.place(), i_Location=(0, 1.35 / 2.7, 0), i_Scale=(1 / 1.45, 1 / 2.7, 0)).outputs[0]
    away = water.math("ABSOLUTE", water.math("SUBTRACT", water.n("VectorMath", operation="LENGTH", v0=from_jaw).outputs["Value"], 1.0))
    torn = water.math("SUBTRACT", water.noise(3.4, 8, .72, twist=1.4), water.math("MULTIPLY", away, .30))
    white = water.spread(torn, .46, .56)
    water = water.finish(water.mix(white, (.018, .035, .018), (.62, .70, .62)), water.spread(white, 0, 1, .045, .7), 0, water.bump(ripples, .55, .30), .7)
    t.box("swamp", (90, 90, .02), (0, 26, 0), water, None, 0)
    foam = t.plain("foam", (.80, .86, .80), .5, 0, .1)
    drops = []
    for _ in range(1500):
        a, away = own.uniform(0, 2 * math.pi), abs(own.gauss(0, 1))
        base = Vector((1.30 * math.cos(a), -1.3 + 2.7 * math.sin(a), 0))
        drops.append((base * (1 + .16 * away) + Vector((0, 0, abs(own.gauss(0, .62)) * math.exp(-away * .45))), (0, 0, 0)))
    points, faces = t.dome(1, 1, 8)
    drop = (points + [(x, y, -z) for x, y, z in points], faces + [tuple(i + len(points) for i in reversed(face)) for face in faces])
    for size, part in ((.012, drops[:900]), (.020, drops[900:1350]), (.034, drops[1350:])):
        t.many("drops", (np.array(drop[0]) * size, drop[1]), part, foam)
    bark = t.wood("swamp bark", (.040, .035, .020), (.12, .10, .055), .9, 2, .85, .9)
    for x, y, radius, lean in ((-6.5, 9, .75, 1.2), (-2.6, 14, .65, -.6), (3.0, 16, .80, .5), (-10, 17, 1.1, .4), (7.5, 20, 1.0, -.8)):
        t.trunk(x, y, radius, -.6, 16, int(x * 3) % 60 + 60, lean, bark)
    crowns, green = bushes(150, 70)
    leaves = [t.broad_leaf(f"hanging{i}", green[1], i, 1, .4, .6) for i in range(2)]
    for _ in range(46):
        y = own.uniform(11, 30)
        t.put(own.choice(crowns), (own.uniform(-1, 1) * (7 + y * .6), y, own.uniform(-.2, 1.1)), (0, 0, own.uniform(0, 6)), own.uniform(1.0, 2.0))
    for _ in range(34):
        y = own.uniform(7, 26)
        t.put(own.choice(crowns), (own.uniform(-1, 1) * (7 + y * .6), y, 6.6 + y * .22 + own.uniform(0, 2)), (3.14, 0, own.uniform(0, 6)), own.uniform(1.3, 2.4))
    t.rng = own
    for x, y, length in ((-4.6, 6.5, 5.2), (-1.4, 9, 6.5), (1.9, 11, 5.0), (-7.5, 11, 6), (4.6, 12, 6)):
        t.liana(x, y, 10.5, length + 1.5, bark, leaves)
    # Slime between the jaws, water running off the teeth, and what is left of the last visitor.
    slime = t.Material("slime").finish((.75, .80, .70), .06, 0, None, .9, Transmission_Weight=.75, IOR=1.33)
    for side, s_, sag in ((1, .30, .05), (1, .42, .12), (-1, .33, .08), (-1, .52, .16), (1, .60, .22)):
        above, below = of(upper, (side * (1.02 - .55 * s_), -4.6 * s_, -.25)), of(lower, (side * (.98 - .50 * s_), -4.4 * s_, .28))
        t.tube([above, above.lerp(below, .35) + Vector((side * -.05, 0, -sag)), above.lerp(below, .7) + Vector((side * -.04, 0, -sag * .6)), below], .014, slime)
        ball(above.lerp(below, .42) + Vector((side * -.05, 0, -sag)), (.028, .028, .05), slime)
    for side in (-1, 1):
        for s_ in np.linspace(.35, .96, 9):
            start = of(upper, (side * (1.0 - .52 * s_), -4.6 * s_, -.42))
            for k in range(own.randint(1, 4)):
                ball(start + Vector((0, 0, -.18 * k - own.uniform(0, .16))), (.017, .017, .034), slime)
    leather, sole = t.plain("old boot", (.20, .085, .035), .55, 0, .5, 9, .5), t.plain("sole", (.05, .035, .025), .8)
    boot = t.group("boot", of(lower, (.10, -2.35, .34)), 0)
    boot.rotation_euler, boot.scale = (.15, -.25, 2.5), (1.25,) * 3
    t.lathe("shaft", [(.145, .16), (.15, .30), (.165, .52), (.175, .54), (.155, .54), (.135, .30)], leather, 28, boot)
    ball((.17, 0, .10), (.27, .125, .115), leather, boot)
    ball((-.02, 0, .13), (.16, .13, .15), leather, boot)
    t.box("sole", (.56, .24, .05), (.14, 0, .0), sole, boot, .02, 3)
    t.box("heel", (.16, .22, .07), (-.06, 0, -.05), sole, boot, .015, 2)
    for k in range(4):
        t.tube([(.10 + .012 * k, -.08, .22 + .075 * k), (.155 - .004 * k, 0, .235 + .075 * k), (.10 + .012 * k, .08, .22 + .075 * k)], .012, m["cream"], boot)
    # The edge of the pond: leaves with a flower, reeds, a frog that keeps out of it, and fireflies.
    pad, lily = t.leaf_green("pad", (.020, .085, .022), (.09, .24, .05)), t.plain("lily", (.86, .62, .66), .5, 0, .15, 3, .1)
    leaf = t.broad_leaf("lily leaf", lily, 4, 1, .34, .55)
    for x, y, size, flower in ((2.75, -2.05, .46, False), (2.35, -5.1, .34, True), (3.35, -3.6, .50, True), (-1.9, -4.2, .42, False), (-2.6, -3.3, .52, True), (3.9, -2.4, .46, False),
                               (-3.6, -1.6, .5, False), (4.4, -.9, .55, True), (-1.5, -5.0, .30, False), (3.6, .8, .5, False), (-4.6, .4, .55, True)):
        turn, a = own.uniform(0, 6), np.linspace(.22, 2 * np.pi - .22, 40)
        rim = [(size * (1 + .03 * math.sin(9 * b)) * math.cos(b + turn), size * (1 + .03 * math.sin(9 * b)) * math.sin(b + turn), .035 + .012 * math.sin(5 * b)) for b in a]
        t.mesh("pad", [(x, y, .018), *[(x + u, y + v, w) for u, v, w in rim]], [(0, i + 1, i + 2, i + 2) for i in range(39)], pad)
        if flower:
            for ring_, count, up in ((.0, 8, -.35), (.02, 7, -.85), (.03, 5, -1.2)):
                for i in range(count):
                    t.put(leaf, (x + .1, y, .05 + ring_), (0, up, turn + ring_ * 9 + i * 2 * math.pi / count), size * .52)
            ball((x + .1, y, .12), (.05, .05, .04), m["gold"])
    skin = t.plain("frog", (.16, .42, .05), .25, 0, .4, 8, .3)
    frog = t.group("frog", (2.75, -2.05, .04), 0)
    frog.rotation_euler, frog.scale = (0, 0, -1.9), (1.7,) * 3
    ball((0, 0, .10), (.17, .125, .095), skin, frog, (0, -.35, 0))
    for side in (-1, 1):
        ball((.10, side * .065, .19), .045, skin, frog)
        ball((.125, side * .078, .20), .030, m["gold"], frog)
        ball((.148, side * .088, .202), (.012, .014, .010), m["black"], frog)
        ball((-.08, side * .13, .05), (.12, .045, .055), skin, frog, (0, 0, side * .5))
        t.tube([(.10, side * .09, .08), (.15, side * .12, .03), (.20, side * .13, .008)], .020, skin, frog)
    reed, tail = t.leaf_green("reed", (.030, .080, .015), (.14, .24, .05)), t.plain("cattail", (.16, .07, .025), .9, 0, .4, 20, .5)
    for x, y in [(-3.5 + own.gauss(0, .5), -2.7 + own.gauss(0, .35)) for _ in range(9)] + [(4.6 + own.gauss(0, .45), .4 + own.gauss(0, .5)) for _ in range(11)]:
        high, lean = own.uniform(1.5, 2.7), own.uniform(-.25, .25)
        t.tube([(x, y, -.1), (x + lean * .3, y, high * .5), (x + lean, y, high)], .016, reed)
        if own.random() < .6:
            t.rod((x + lean * .93, y, high * .93), (x + lean * 1.12, y, high * 1.12), [(0, 0), (.045, .06), (.050, .5), (.045, .94), (0, 1)], tail, None, 14)
        for _ in range(2):
            t.put(t.broad_leaf("blade", reed, 7, 1.5, .035, .5), (x, y, .0), (0, -own.uniform(1.0, 1.35), own.uniform(0, 6)), own.uniform(.7, 1.15))
    glow = t.Material("firefly")
    light = glow.n("Emission", i_Color=(.75, 1.0, .25, 1), i_Strength=26)
    glow.tree.links.new(light.outputs[0], glow.n("OutputMaterial").inputs[0])
    for _ in range(26):
        ball((own.uniform(-6, 6), own.uniform(2.5, 12), own.uniform(.5, 5.2)), own.uniform(.020, .038), glow.material)
    # Two more of them, further back.
    for x, y in ((-4.3, 5.2), (-1.7, 8.6)):
        for side in (-1, 1):
            ball((x + side * .30, y, .10), (.24, .30, .20), hide)
            ball((x + side * .30, y - .20, .20), .12, eye)
            ball((x + side * .30, y - .315, .21), (.022, .02, .08), m["black"])
        ball((x, y - 1.3, .0), (.32, .9, .10), hide)
    t.lamp("AREA", (4.6, -8.2, 4.4), (1.0, .93, .80), 620, .7, (0, -1.2, 1.4))
    t.lamp("AREA", (-7, 18, 12), (.50, .85, .62), 4200, 6, (0, 2, 0))
    t.lamp("AREA", (-7, -1, 3.5), (.30, .62, .50), 420, 3, (0, -1.4, 1.2))


def cliff(side, material, seed, near, far, top):
    down, along = 220, 260
    v, u = np.meshgrid(np.linspace(0, 1, along), np.linspace(0, 1, down))
    y, z = near + (far - near) * v, top - 26 * u
    x = 6.2 + 1.6 * np.sin(y * .22 + seed) + u * 2.4 + 4.2 * (t.rough(y * .35 + seed, z * .30 + 9, seed) - .5) + 1.0 * (t.rough(y * 1.6, z * 1.3 + 9, seed + 1) - .5)
    x = np.where(u < .015, x + 14, x)
    points = np.stack([side * x, y, z + .7 * (t.rough(y * .5 + 4, u * 0 + 2, seed + 4) - .5)], -1)
    t.mesh("cliff", points.reshape(-1, 3), t.grid(along, down)[:, ::side], material)


def swing(scene, m):
    """Across the gorge on a vine, with the sun behind."""
    camera_at(scene, (0, -17, .4), (0, 10, 1.3), 40, 0, 17.3, 2.0)
    rock = t.Material("rock")
    layers = rock.noise(1.2, 7, .62, rock.n("Mapping", i_Vector=rock.place(), i_Scale=(.6, .6, 2.6)).outputs[0], .8)
    rock = rock.finish(rock.ramp(layers, [(.3, (.040, .026, .022)), (.55, (.16, .095, .060)), (.75, (.32, .20, .12))]), .9, 0, rock.bump(layers, .9, .25), .1)
    cliff(-1, rock, 3, -8, 46, 3.4)
    cliff(1, rock, 11, -6, 46, 1.6)
    sun = t.Material("sun")
    light = sun.n("Emission", i_Color=(1.0, .56, .16, 1), i_Strength=2.6)
    sun.tree.links.new(light.outputs[0], sun.n("OutputMaterial").inputs[0])
    t.lathe("sun", [(0, 0), (15, 0)], sun.material, 96, None, (3.4, 90, 9.5), False, t.STAND)
    fall = t.Material("fall")
    streaks = fall.noise(2.0, 6, .65, fall.n("Mapping", i_Vector=fall.place(), i_Scale=(3.4, 3.4, .16)).outputs[0], .4)
    shine = fall.n("Emission", i_Color=fall.ramp(streaks, [(.30, (.16, .22, .26)), (.52, (.60, .66, .66)), (.70, (1.0, .92, .80))]), i_Strength=.75)
    fall.tree.links.new(shine.outputs[0], fall.n("OutputMaterial").inputs[0])
    for x, y, wide, top in ((-6.2, 20, 1.7, 2.8), (-5.0, 21, .6, 2.8), (7.4, 31, 1.5, 1.2)):
        u, v = np.meshgrid(np.linspace(-.5, .5, 24), np.linspace(0, 1, 60))
        points = np.stack([x + u * wide * (1 + .5 * v), y - 2.6 * np.sqrt(v) - .3 * np.cos(u * 3), top - 26 * v], -1)
        t.mesh("fall", points.reshape(-1, 3), t.grid(24, 60), fall.material)
    crowns, green = bushes(150, 90)
    ferns = [t.fern(f"edge{i}", green[0], droop=1.0 + .25 * i, seed=i + 60) for i in range(3)]
    leaves = [t.broad_leaf(f"edge leaf{i}", green[1], i, 1, .4, .6) for i in range(2)]
    t.rng = own
    for side, top in ((-1, 3.4), (1, 1.6)):
        for _ in range(46):
            y = own.uniform(-7, 40)
            t.put(own.choice(crowns), (side * own.uniform(7.6, 14), y, top + own.uniform(-.2, .7)), (0, 0, own.uniform(0, 6)), own.uniform(.9, 1.9))
        for i in range(12):
            t.clump(ferns, (side * own.uniform(6.6, 8.6), -6.5 + i * 2.2, top + own.uniform(-.5, .1)), 7, own.uniform(.7, 1.2), (.0, .8))
        for i in range(7):
            t.liana(side * own.uniform(6.0, 7.4), -4 + i * 3.6, top + .2, own.uniform(3, 7), m["dark leather"], leaves)
    for x, y, size in ((-8.6, 4, 1.25), (9.4, 9, 1.35), (-10.5, 17, 1.2)):
        base = 3.2 if x < 0 else 1.4
        t.tube([(x, y, base - .5), (x * .96, y, base + 2.4 * size), (x * .88, y, base + 4.6 * size)], .17, m["leather"])
        t.clump(ferns, (x * .88, y, base + 4.6 * size), 12, size, (-.15, .6))
    # The vine comes from a tree outside the picture, goes through both hands and hangs on below.
    size, lean = 1.95, math.radians(-30)
    grip, vine = Vector((-.62, 0, 3.55)), t.plain("vine", (.10, .11, .04), .8, 0, .5, 20, .8)
    joints = {
        "hip": (.06, 0, .98), "chest": (-.02, 0, 1.44), "head": (.08, 0, 1.79), "left elbow": (.20, -.17, 1.80), "left hand": (-.13, -.02, 2.24),
        "right elbow": (.22, .17, 1.66), "right hand": (-.10, .02, 2.05), "left knee": (.50, -.12, 1.02), "left foot": (.80, -.12, .70),
        "right knee": (.38, .12, .66), "right foot": (.12, .12, .34)}
    middle = (Vector(joints["left hand"]) + Vector(joints["right hand"])) / 2
    explorer(grip - Euler((0, lean, 0)).to_matrix() @ (middle * size), (0, lean, 0), joints, size)
    line = [Vector((-7.2, .3, 14.6)), Vector((-3.75, .15, 8.6)), Vector((-1.35, .03, 4.72)), grip, Vector((-.02, .02, 2.55)), Vector((.12, .05, 1.0)), Vector((-.12, .0, -.9))]
    t.tube(line, .062, vine)
    for i in range(30):
        k = own.uniform(0, 5.95)
        at = line[int(k)].lerp(line[int(k) + 1], k % 1)
        t.put(own.choice(leaves), at, (own.uniform(-1, 1), own.uniform(.3, 1.3), own.uniform(-3, 3)), own.uniform(.20, .38))
    # The way over is gone: what is left of a bridge hangs on both sides, and a temple stands where it led to.
    plank_, cord = m["dark leather"], t.plain("bridge rope", (.16, .10, .05), .9, 0, .4, 30, .6)
    for side, x0, y0, z0, count in ((-1, -4.55, 6.5, 2.9, 11), (1, 5.35, 7.5, 1.35, 7)):
        t.rod((x0 + side * .5, y0 - .55, z0 - .4), (x0 + side * .5, y0 - .55, z0 + 1.5), [(0, 0), (.11, 0), (.09, 1), (0, 1)], plank_, None, 12)
        t.rod((x0 + side * .5, y0 + .55, z0 - .4), (x0 + side * .5, y0 + .55, z0 + 1.35), [(0, 0), (.11, 0), (.09, 1), (0, 1)], plank_, None, 12)
        path = [Vector((x0 - side * .30 * math.sin(min(k * .38, 2.2)) + own.gauss(0, .03), y0, z0 - .44 * k * (1 - .25 * math.exp(-k)))) for k in range(count + 2)]
        for d in (-.5, .5):
            t.tube([Vector((x0 + side * .5, y0 + d * 1.1, z0 + 1.2)), *[point + Vector((0, d, 0)) for point in path]], .030, cord)
        for k in range(1, count + 1):
            if k not in (4, 8):
                t.box("plank", (.07, 1.25, .26), path[k] + Vector((0, own.gauss(0, .05), 0)), plank_, None, .015, 2, (own.gauss(0, .16), side * own.gauss(.1, .15), own.gauss(0, .12)))
    ruin, base = t.plain("ruin", (.20, .13, .085), .95, 0, .5, 3, .8), Vector((9.9, 27, 3.6))
    for k in range(6):
        t.box("terrace", (6.6 - 1.0 * k, 5.0 - .75 * k, .72), base + Vector((0, 0, .72 * k)), ruin, None, .06, 2)
        t.many("steps", t.brick(1.2, .30, .16), [(base + Vector((0, -(2.55 - .375 * k) - .12 * j, -.26 + .72 * k + .17 * (3 - j))), (0, 0, 0)) for j in range(4)], ruin)
    top = base + Vector((0, 0, 4.7))
    t.box("shrine", (1.6, 1.3, 1.15), top, ruin, None, .06, 2)
    t.box("door", (.50, .10, .75), top + Vector((0, -.64, -.18)), m["black"], None, 0)
    t.box("roof", (2.05, 1.7, .30), top + Vector((0, 0, .70)), ruin, None, .06, 2)
    for k in range(5):
        t.box("comb", (.22, .3, .56 + .2 * (2 - abs(k - 2))), top + Vector(((k - 2) * .38, 0, 1.15)), ruin, None, .04, 2)
    # Stones that came loose at the jump.
    for _ in range(15):
        size = own.uniform(.03, .09)
        stone = t.box("stone", (size * 1.6, size * 1.2, size), (-4.0 + own.gauss(0, .35), own.uniform(-1, 3), own.uniform(-1.6, 2.2)), rock, None, size * .3, 2, [own.uniform(0, 3) for _ in range(3)])
    bird = t.plain("bird", (.02, .015, .015), .9)
    for x, z, size in ((5.6, 7.9, 1.0), (8.4, 9.2, .8), (6.9, 10.6, .65), (-4.6, 11.4, .7), (3.6, 12.0, .55), (10.6, 12.4, .6), (1.4, 12.9, .45)):
        wing = [(-1, 0, .22), (-.45, 0, .34), (0, 0, 0), (.45, 0, .34), (1, 0, .22), (.42, 0, .16), (0, 0, -.12), (-.42, 0, .16)]
        t.mesh("bird", [(x + a * size, 40, z + c * size) for a, _, c in wing], [(0, 1, 7, 7), (1, 2, 6, 7), (2, 3, 5, 6), (3, 4, 5, 5)], bird, False)
    t.lamp("SUN", (0, 0, 9), (1.0, .55, .22), 4.6, .03).rotation_euler = (math.radians(-78), 0, math.radians(-4))
    t.lamp("AREA", (-4, -14, 9), (.46, .40, .75), 420, 9, (0, 2, 0))
    t.lamp("AREA", (6, -10, 2), (1.0, .50, .28), 60, 5, (0, 0, 1.5))


def treasure(scene, m):
    """An idol of gold in a shaft of light, and on the floor the shadow of whoever takes the picture."""
    camera_at(scene, (.15, -7.4, 2.35), (0, 1.5, 1.95), 33, -2, 9.0, 3.2)
    stones = [t.plain(f"stone{i}", (.20 + .03 * i, .165 + .02 * i, .115 + .015 * i), .9, 0, .6, 2.2 + i, .8, .06) for i in range(3)]
    for row in range(8):
        for i in range(9):
            wide = 1.5 + .12 * own.uniform(-1, 1)
            t.box("block", (wide, .8, .92), ((i - 4 + (row % 2) * .5) * 1.55, 4.6 + own.uniform(-.07, .07), .46 + row * .95), own.choice(stones), None, .07, 3,
                  (own.uniform(-.01, .01), 0, 0))
    for i in range(8):
        for k in range(8):
            t.box("slab", (1.42, 1.42, .3), ((i - 3.5) * 1.46, -6.4 + k * 1.46, -.15 + own.uniform(-.02, .02)), own.choice(stones), None, .05, 3,
                  (own.uniform(-.012, .012), own.uniform(-.012, .012), 0))
    for side in (-1, 1):
        for y in (2.9, -.6):
            for k in range(8):
                t.box("pillar", (1.15 - .06 * (k % 2), 1.15 - .06 * (k % 2), .86), (side * 3.5, y, .43 + k * .88), own.choice(stones), None, .08, 3)
            t.lathe("ring", [(.30, 0), (.34, .06), (.40, .06), (.44, 0)], stones[2], 32, None, (side * 3.5, y - .57, 2.2), turned=t.STAND)
            t.lathe("knob", [(0, .10), (.16, .08), (.20, 0)], stones[2], 24, None, (side * 3.5, y - .57, 2.2), turned=t.STAND)
    for k, (wide, high) in enumerate(((2.9, .34), (2.3, .34), (1.7, .62))):
        t.box("step", (wide, wide * .86, high), (0, 1.8, .17 + .34 * k + (.14 if k == 2 else 0)), stones[1], None, .06, 3)
    idol(m, (0, 1.75, 1.30))
    coin = ([(.085 * math.cos(a), .085 * math.sin(a), z) for z in (-.012, .012) for a in np.linspace(0, 2 * math.pi, 14, endpoint=False)],
            [*map(tuple, t.grid(14, 2, True)), *[(14, 14 + i, 15 + i, 15 + i) for i in range(1, 13)], *[(0, i + 1, i, i) for i in range(1, 13)]])
    heaps = []
    for x, y, count, reach in ((-1.95, .75, 330, .62), (1.85, .55, 260, .55), (2.45, 1.9, 200, .6), (-2.5, 2.2, 170, .5), (.3, -.35, 40, 1.3)):
        for _ in range(count):
            a, away = own.uniform(0, 2 * math.pi), abs(own.gauss(0, .55)) * reach
            tall = max(0, .55 * reach * math.exp(-(away / reach) ** 2 * 2.2)) * (count > 50)
            heaps.append(((x + away * math.cos(a), y + away * math.sin(a), .02 + tall * own.uniform(.75, 1)),
                          (own.gauss(0, .5), own.gauss(0, .5), 0) if tall > .05 else (own.gauss(0, .05), own.gauss(0, .05), 0)))
    t.many("coins", coin, heaps, m["gold"])
    clay = t.plain("clay", (.42, .16, .07), .7, 0, .5, 6, .4)
    for x, y, size, material in ((-2.75, 1.25, .62, clay), (2.85, 1.05, .52, clay), (-1.55, 2.9, .5, m["gold"])):
        pot = t.lathe("pot", [(0, 0), (.42, 0), (.72, .45), (.78, .85), (.55, 1.30), (.36, 1.45), (.40, 1.62), (.50, 1.68), (.46, 1.70), (.32, 1.60)], material, 40,
                      None, (x, y, 0))
        pot.scale = (size,) * 3
    a = np.linspace(0, 2 * np.pi * 2.3, 40)
    coil = [(-.98 + (.50 - .018 * k * .6) * math.cos(b), -.55 + (.42 - .014 * k * .6) * math.sin(b), .10 + .010 * k) for k, b in enumerate(a)]
    snake = t.Material("snake")
    rings = snake.math("SINE", snake.math("MULTIPLY", snake.n("SeparateXYZ", i_Vector=snake.place()).outputs[0], 34))
    snake = snake.finish(snake.mix(snake.spread(rings, -.2, .2), (.50, .035, .02), (.03, .022, .02)), .3, 0, None, .6)
    t.tube([*coil, (-1.10, -.55, .66), (-1.02, -.62, .98), (-.92, -.74, 1.16), (-.84, -.92, 1.14)], .085, snake)
    ball((-.80, -1.0, 1.12), (.105, .17, .075), snake, None, (.15, 0, .3))
    t.tube([(-.77, -1.15, 1.10), (-.74, -1.26, 1.07), (-.76, -1.34, 1.03)], .010, t.plain("tongue", (.6, .02, .02)))
    torch = t.Material("torch")
    burning = torch.n("Emission", i_Color=(1.0, .42, .08, 1), i_Strength=16)
    torch.tree.links.new(burning.outputs[0], torch.n("OutputMaterial").inputs[0])
    for side in (-1, 1):
        t.rod((side * 2.62, 3.4, 2.5), (side * 2.42, 3.1, 3.25), [(0, 0), (.05, 0), (.075, .9), (.10, 1), (0, 1)], m["dark leather"], None)
        flame = t.lathe("flame", [(0, 0), (.10, .08), (.13, .22), (.08, .42), (0, .66)], torch.material, 20, None, (side * 2.41, 3.08, 3.25))
        flame.visible_shadow = False
        t.lamp("POINT", (side * 2.35, 2.9, 3.6), (1.0, .46, .13), 105, .12)
    # Signs in the walls, on the steps and on the pillars.
    for i, (x, z) in enumerate(((-2.35, 3.33), (2.36, 3.33), (-.78, 5.22), (.78, 5.22), (-2.35, 1.42), (2.36, 1.42), (0, 6.15), (-1.55, 6.15), (1.55, 6.15))):
        glyph((x, 4.18, z), .74, stones[2], 20 + i)
    for i in range(3):
        glyph(((i - 1) * .52, .985, .97), .40, stones[2], 40 + i)
    for i in range(4):
        glyph(((i - 1.5) * .56, .785, .52), .25, stones[2], 50 + i)
    for side in (-1, 1):
        for k, z in enumerate((3.9, 3.05, 1.30)):
            glyph((side * 3.5, 2.30, z), .62, stones[2], 60 + k)
            glyph((side * 2.905, -.6, z), .62, stones[2], 70 + k, (0, 0, side * -math.pi / 2))
    # Roots and leaves have found their way in.
    root, green = t.wood("root", (.060, .045, .026), (.17, .13, .075), .9, 2, .9, .9), t.leaf_green("cave leaf", (.020, .060, .014), (.10, .20, .035))
    leaves = [t.broad_leaf(f"cave leaf{i}", green, i, 1, .4, .6) for i in range(2)]
    t.rng = own
    for x, y, length, thick in ((-2.75, 3.7, 3.0, .06), (-2.2, 3.9, 1.9, .045), (2.55, 3.8, 2.6, .055), (3.0, 1.9, 3.6, .05), (-3.0, 1.9, 2.8, .055), (1.75, 4.0, 1.5, .04)):
        line = [Vector((x + .13 * math.sin(k * 1.4 + x), y + .06 * math.cos(k * 1.1), 7.2 - k * length / 5)) for k in range(6)]
        t.tube(line, thick, root)
        t.tube([line[3], line[3] + Vector((.22, -.05, -.45)), line[3] + Vector((.16, -.05, -1.0))], thick * .5, root)
        for _ in range(12):
            k = own.uniform(0, 4.95)
            t.put(own.choice(leaves), line[int(k)].lerp(line[int(k) + 1], k % 1), (own.uniform(-1, 1), own.uniform(.4, 1.3), own.uniform(-3, 3)), own.uniform(.16, .32))
    # Stones of colour in the gold, a chest, two who came before, and the map that led here.
    cut = ([(math.cos(a) * r, math.sin(a) * r, z) for r, z in ((.55, .45), (1, .12), (.02, -.9)) for a in np.linspace(0, 2 * math.pi, 8, endpoint=False)],
           [*map(tuple, t.grid(8, 3, True)), (0, 1, 2, 3), (0, 3, 4, 7), (4, 5, 6, 7)])
    for name, colour in (("ruby", (.75, .01, .03)), ("sapphire", (.02, .10, .85)), ("emerald", (.01, .60, .16))):
        stone = t.Material(name).finish(colour, .04, 0, None, .9, Emission_Color=(*colour, 1), Emission_Strength=.22)
        places = []
        for x, y, z in ((-1.95, .55, .33), (1.85, .35, .30), (2.45, 1.6, .33), (.2, -.6, .06), (-2.3, 1.7, .25)):
            for _ in range(5):
                dx, dy = own.gauss(0, .26), own.gauss(0, .20)
                places.append(((x + dx, y + dy, .05 + z * math.exp(-(dx * dx + dy * dy) * 5)), [own.uniform(-1, 1) for _ in range(3)]))
        t.many(name, (np.array(cut[0]) * .078, cut[1]), places, stone)
    chest = t.group("chest", (2.15, -.62, 0), -24)
    timber = t.wood("chest wood", (.085, .040, .016), (.24, .125, .055), 1.4, 0, .6, .7)
    t.box("body", (1.05, .66, .50), (0, 0, .25), timber, chest, .03, 2)
    t.box("inside", (.94, .55, .06), (0, 0, .49), m["gold"], chest, .02, 2)
    lid = t.box("lid", (1.08, .68, .26), (0, .47, .72), timber, chest, .10, 5, (-1.15, 0, 0))
    for x in (-.36, .36):
        t.box("band", (.10, .69, .53), (x, 0, .25), m["steel"], chest, .015, 2)
        t.box("band", (.10, .71, .29), (x, .47, .72), m["steel"], chest, .015, 2, (-1.15, 0, 0))
    t.box("lock", (.17, .06, .19), (0, -.345, .38), m["brass"], chest, .02, 2)
    t.many("coins", coin, [((own.gauss(0, .24), own.gauss(0, .12), .53 + own.uniform(0, .13)), (own.gauss(0, .5), own.gauss(0, .5), 0)) for _ in range(120)], m["gold"], chest)
    bone = t.plain("bone", (.66, .58, .42), .7, 0, .5, 8, .3)
    for x, y, turn, tilt in ((1.22, -2.05, -.25, .10), (-2.62, -.35, .45, -.2)):
        skull = t.group("skull", (x, y, .17), 0)
        skull.rotation_euler, skull.scale = (0, tilt, turn), (1.15,) * 3
        ball((0, .02, .06), (.155, .185, .155), bone, skull)
        t.box("cheeks", (.21, .14, .13), (0, -.115, -.035), bone, skull, .045, 4)
        t.box("jaw", (.16, .12, .05), (0, -.12, -.125), bone, skull, .02, 3)
        for side in (-1, 1):
            ball((side * .062, -.158, .025), (.044, .03, .046), m["black"], skull)
        ball((0, -.186, -.045), (.017, .02, .028), m["black"], skull)
        t.many("teeth", t.brick(.018, .02, .036), [(((i - 2.5) * .024, -.180, -.098), (0, 0, 0)) for i in range(6)], bone, skull)
    scroll = t.sheet("scroll", 1.0, .72, t.printed("scroll", "map", .85), (-1.30, -2.15, .05), 20, lambda x, y: .01 + .42 * np.clip(np.abs(x) - .36, 0, 1) ** 1.5, 60, 20, thick=.006)
    scroll.scale, scroll.rotation_euler.x = (1.30,) * 3, .10
    t.lamp("AREA", (-1.2, -4.6, 3.4), (1.0, .72, .42), 13, .6, (0, -2.0, 0))
    air = t.Material("air")
    scatter = air.n("VolumeScatter", i_Color=(1, .93, .80, 1), i_Density=.014, i_Anisotropy=.35)
    air.tree.links.new(scatter.outputs[0], air.n("OutputMaterial").inputs["Volume"])
    t.box("air", (10, 12.5, 8), (0, -1.6, 4), air.material, None, 0)
    beam = t.lamp("SPOT", (-1.7, .1, 9.2), (1.0, .88, .66), 3300, .10, (.05, 1.8, 2.0))
    beam.data.spot_size, beam.data.spot_blend = math.radians(21), .35
    explorer((.80, -8.6, 0), (0, 0, math.pi / 2), {
        "hip": (0, 0, .95), "chest": (.04, 0, 1.42), "head": (.10, 0, 1.75), "left elbow": (.22, -.42, 1.52), "left hand": (.30, -.13, 1.72),
        "right elbow": (.22, .42, 1.52), "right hand": (.30, .13, 1.72), "left knee": (.05, -.16, .50), "left foot": (0, -.20, .08),
        "right knee": (.05, .16, .50), "right foot": (0, .20, .08)}, 1.25)
    t.lamp("SPOT", (1.35, -13.2, 3.55), (1.0, .72, .45), 5200, .05, (.2, 0, .6)).data.spot_size = math.radians(60)


def idol(m, at):
    gold, dark = m["gold"], t.plain("dark gold", (.42, .20, .035), .35, 1, .5, 7, .3)
    hold = t.group("idol", at, 0)
    gem = t.Material("gem").finish((.01, .50, .20), .05, 0, None, .9, Emission_Color=(.02, .9, .35, 1), Emission_Strength=.8)
    t.box("legs", (1.30, .85, .34), (0, -.08, .17), gold, hold, .10, 4)
    for side in (-1, 1):
        t.box("knee", (.42, .55, .42), (side * .42, -.36, .30), gold, hold, .12, 4)
        t.box("arm", (.26, .36, .62), (side * .60, -.02, .78), gold, hold, .11, 4, (0, side * -.12, 0))
        t.box("hand", (.27, .46, .20), (side * .44, -.38, .60), gold, hold, .08, 4)
    t.box("body", (.92, .56, .80), (0, .04, .74), gold, hold, .14, 4)
    t.lathe("sun", [(0, .05), (.17, .05), (.20, .03), (.27, .03), (.29, 0)], dark, 32, hold, (0, -.25, .88), turned=t.STAND)
    ball((0, -.31, .88), (.085, .05, .085), gem, hold)
    t.box("head", (1.14, .74, .92), (0, 0, 1.56), gold, hold, .16, 5)
    t.box("brow", (1.06, .16, .16), (0, -.38, 1.84), dark, hold, .06, 3)
    t.box("nose", (.20, .20, .34), (0, -.42, 1.60), gold, hold, .07, 3)
    t.box("mouth", (.74, .10, .23), (0, -.37, 1.29), m["black"], hold, .04, 3)
    for i in range(6):
        t.box("tooth", (.095, .10, .17), ((i - 2.5) * .112, -.41, 1.29), gold, hold, .02, 2)
    for side in (-1, 1):
        t.lathe("socket", [(.115, .03), (.13, .07), (.17, .07), (.185, 0)], dark, 32, hold, (side * .28, -.36, 1.66), turned=t.STAND)
        ball((side * .28, -.38, 1.66), (.115, .06, .115), gem, hold)
        t.lathe("ear", [(0, .06), (.08, .10), (.12, .04), (.20, .08), (.26, .06), (.27, 0), (.27, -.10)], gold, 32, hold, (side * .64, -.10, 1.50), turned=(math.pi / 2, 0, side * .5))
    for k in range(9):
        a = math.radians(-64 + 16 * k)
        ball((.40 * math.sin(a), -.27 - .06 * math.cos(a), 1.16 - .10 * math.cos(a)), .045, gem if k % 4 == 0 else dark, hold)
    t.many("lines", t.brick(.018, .02, .24), [((x, -.525, .20), (0, 0, 0)) for x in (-.16, -.08, 0, .08, .16)], dark, hold)
    t.many("dots", t.dome(.024, .7), [((side * .28 + .165 * math.cos(b), -.43, 1.66 + .165 * math.sin(b)), t.STAND) for side in (-1, 1) for b in np.linspace(0, 2 * math.pi, 13)[:-1]], gold, hold)
    for side in (-1, 1):
        ball((side * .66, -.14, 1.16), (.05, .05, .09), gem, hold)
        t.many("stripes", t.brick(.28, .02, .025), [((side * .60, -.205, z), (0, 0, 0)) for z in (.62, .72, .82, .92)], dark, hold)
    for k in range(4):
        t.many("studs", t.dome(.028, .7), [((x * (.88 - .16 * k) / 2, -.265 + .03 * k, 2.10 + .185 * k), t.STAND) for x in np.linspace(-1, 1, 6 - k)], dark if k % 2 else gold, hold)
        t.box("crown", (1.02 - .17 * k, .56 - .06 * k, .20), (0, .02, 2.10 + .185 * k), gold if k % 2 else dark, hold, .04, 3)
    for i in range(7):
        a = math.radians(-66 + 22 * i)
        feather = t.box("feather", (.17, .07, .78), (.98 * math.sin(a), .20, 1.95 + .92 * math.cos(a)), dark if i % 2 else gold, hold, .06, 3, (0, a, 0))
        feather.data.materials[0] = dark if i % 2 else gold


def main():
    scene = t.start()
    m = t.materials()
    scene.render.resolution_x, scene.render.resolution_y = SIZE
    scene.render.resolution_percentage = int(t.ARGUMENTS[3]) if len(t.ARGUMENTS) > 3 else 100
    scene.render.film_transparent, scene.cycles.samples = True, 60 if len(t.ARGUMENTS) > 3 else 200
    scene.cycles.volume_bounces = 1
    scene.world.mist_settings.start, scene.world.mist_settings.depth = 0, 120
    [crash, crocodile, swing, treasure][int(t.MODE) - 1](scene, m)
    t.render(scene, f"photo-{t.MODE}", ("Mist",))
    wide, high = t.SIZE
    with open(os.path.join(t.OUT, f"photo-{t.MODE}.json"), "w", encoding="ascii") as file:
        seen = {name: t.seen_at(scene, scene.camera, at) for name, at in anchors.items()}
        json.dump({name: (x / wide, y / high) for name, (x, y) in seen.items()}, file)


main()
