"""The launcher's table at night as a 3D scene, all of it made by this script. Blender runs it:

    blender -b -P tools/launcher_table.py -- PAPERS OUT MODE [NUMBERS]

    light                   the table once for each group of lamps, with normals, colours and depth
    ids DIVE RISE           which thing is where, and where the papers lie in each picture of both flights
    sheets                  the telegram and the card
    dive FIRST END COUNT    these of the COUNT pictures on the way down to the cross
    grove                   the jungle behind the table, as `light` does the table
    rise FIRST END COUNT    these of the COUNT pictures on the way up to it
    boards                  what hangs in front of it: planks, signs, tools, photos

tools/launcher_art.py calls it with all of them and turns the results into assets/launcher/.
"""

import json
import math
import os
import random
import sys

import bpy
import numpy as np
from mathutils import Euler, Vector

ARGUMENTS = sys.argv[sys.argv.index("--") + 1:]
PAPERS, OUT, MODE = ARGUMENTS[:3]
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FONTS, SOURCES = os.path.join(ROOT, "third_party", "fonts"), os.path.join(ROOT, "assets", "launcher", "sources")
SIZE = (1920, 1080)
CAMERA, LOOK, LENS = Vector((0, -13.3, 11.3)), Vector((0, -.5, 0)), 40
LAMP = Vector((1.55, 3.55, 1.28))
MAP_SIZE, CROSS = (9.8, 6.5), (2320 / 3072, 1056 / 2048)
# How bright the shader (runtime/launcher/scene.c) makes each group; the dive has to begin like it.
SHARES = {"lamp": 1.0, "moon": 0.62, "fire": 0.7}
MIST = (19, 150)

rng = random.Random(11)
things = {}         # name of a page or an action: the objects that stand for it
switched = {}       # strengths of what glows by itself


def start():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    preferences = bpy.context.preferences.addons["cycles"].preferences
    for kind in ("OPTIX", "CUDA", "HIP", "METAL", "ONEAPI"):
        try:
            preferences.compute_device_type = kind
        except TypeError:
            continue
        preferences.refresh_devices()
        found = [device for device in preferences.devices if device.type == kind]
        if found:
            for device in preferences.devices:
                device.use = device in found
            scene.cycles.device = "GPU"
            break
    cycles = scene.cycles
    cycles.samples, cycles.use_adaptive_sampling, cycles.adaptive_threshold = 110, True, .03
    cycles.use_denoising, cycles.denoiser = True, "OPENIMAGEDENOISE"
    cycles.max_bounces, cycles.diffuse_bounces, cycles.glossy_bounces = 5, 2, 3
    cycles.sample_clamp_indirect, cycles.caustics_reflective, cycles.caustics_refractive = 4, False, False
    scene.render.resolution_x, scene.render.resolution_y = SIZE
    scene.render.threads_mode, scene.render.threads = "FIXED", max(1, (os.cpu_count() or 4) * 3 // 8)
    scene.render.use_persistent_data = True
    world = bpy.data.worlds.new("night")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[1].default_value = 0
    scene.world = world
    layer = bpy.context.view_layer
    layer.use_pass_normal = layer.use_pass_z = layer.use_pass_object_index = layer.use_pass_mist = True
    # How far things are, for the haze. Unlike the depth it is mixed at edges as the picture is.
    world.mist_settings.start, world.mist_settings.depth, world.mist_settings.falloff = *MIST, "LINEAR"
    for name in ("colour", "way"):
        extra = layer.aovs.add()
        extra.name, extra.type = name, "COLOR"
    return scene


class Material:
    """Shorthand for the nodes of a material. `n` adds one: keywords i_Name set inputs, v0 the first."""

    def __init__(self, name):
        self.material = bpy.data.materials.new(name)
        self.material.use_nodes = True
        self.tree = self.material.node_tree
        self.tree.nodes.clear()
        self.surface = None

    def put(self, socket, value):
        if isinstance(value, bpy.types.NodeSocket):
            self.tree.links.new(value, socket)
        elif hasattr(value, "__len__") and len(value) == 3 and socket.type == "RGBA":
            socket.default_value = (*value, 1)
        else:
            socket.default_value = value

    def n(self, kind, **options):
        node = self.tree.nodes.new("ShaderNode" + kind)
        for key, value in options.items():
            if key.startswith("i_"):
                self.put(node.inputs[key[2:].replace("_", " ")], value)
            elif key[0] == "v" and key[1:].isdigit():
                self.put(node.inputs[int(key[1:])], value)
            else:
                setattr(node, key, value)
        return node

    def place(self):
        return self.n("NewGeometry").outputs["Position"]

    def noise(self, scale, detail=5, rough=.55, at=None, twist=0):
        node = self.n("TexNoise", i_Scale=scale, i_Detail=detail, i_Roughness=rough, i_Distortion=twist)
        self.put(node.inputs["Vector"], at or self.place())
        return node.outputs[0]

    def math(self, operation, a, b=0.0):
        return self.n("Math", operation=operation, v0=a, v1=b).outputs[0]

    def spread(self, value, low, high, to_low=0.0, to_high=1.0):
        return self.n("MapRange", v0=value, v1=low, v2=high, v3=to_low, v4=to_high).outputs[0]

    def mix(self, share, a, b):
        return self.n("MixRGB", v0=share, v1=a, v2=b).outputs[0]

    def ramp(self, value, stops):
        node = self.n("ValToRGB", v0=value)
        elements = node.color_ramp.elements
        while len(elements) < len(stops):
            elements.new(.5)
        for element, (at, colour) in zip(elements, stops):
            element.position, element.color = at, (*colour, 1)
        return node.outputs[0]

    def bump(self, height, strength, distance):
        return self.n("Bump", i_Strength=strength, i_Distance=distance, i_Height=height).outputs[0]

    def finish(self, colour, rough, metal=0.0, normal=None, specular=.35, **more):
        node = self.surface = self.n("BsdfPrincipled", i_Base_Color=colour, i_Roughness=rough, i_Metallic=metal,
                                     i_Specular_IOR_Level=specular)
        if normal is not None:
            self.put(node.inputs["Normal"], normal)
        for key, value in more.items():
            self.put(node.inputs[key.replace("_", " ")], value)
        self.n("OutputAOV", aov_name="colour", v0=colour)
        self.tree.links.new(node.outputs[0], self.n("OutputMaterial").inputs[0])
        return self.material

    def switch(self, name):
        node = self.n("Value")
        node.outputs[0].default_value = 0
        switched.setdefault(name, []).append(node)
        return node.outputs[0]


def plain(name, colour, rough=.6, metal=0.0, spots=.4, scale=6, bump=.3, distance=.01):
    m = Material(name)
    noise = m.noise(scale, 6, .62)
    dark = m.mix(m.spread(noise, .35, .68, 0, spots), colour, tuple(part * .35 for part in colour))
    return m.finish(dark, rough, metal, m.bump(noise, bump, distance))


def wood(name, dark, light, scale=1.0, along=0, rough=.62, bump=.5):
    m = Material(name)
    stretch = [7 * scale] * 3
    stretch[along] = .5 * scale
    at = m.n("Mapping", i_Vector=m.place(), i_Scale=tuple(stretch)).outputs[0]
    grain, fine = m.noise(1.6, 7, .62, at, 1.2), m.noise(9, 4, .6, at)
    colour = m.ramp(grain, [(.28, tuple(x * .4 for x in dark)), (.48, dark), (.72, light)])
    colour = m.mix(m.spread(fine, .45, .7, 0, .5), colour, tuple(x * .45 for x in dark))
    colour = m.mix(m.spread(m.noise(.7, 3, .5), .4, .7, 0, .5), colour, tuple(x * .6 for x in dark))
    return m.finish(colour, rough, 0, m.bump(m.math("ADD", grain, m.math("MULTIPLY", fine, .5)), bump, .03))


def leaf_green(name, dark, light):
    m = Material(name)
    tone = m.math("MULTIPLY", m.math("ADD", m.n("ObjectInfo").outputs["Random"], m.noise(2.2, 3, .5)), .6)
    colour = m.mix(tone, dark, light)
    colour = m.mix(m.math("MULTIPLY", m.n("Attribute", attribute_name="vein").outputs["Fac"], .4), colour, (.42, .50, .16))
    material = m.finish(colour, .42, specular=.4)
    through = m.n("BsdfTranslucent", i_Color=m.mix(.45, colour, (.50, .62, .06)))
    both = m.n("MixShader", v0=.35, v1=m.surface.outputs[0], v2=through.outputs[0])
    output = next(node for node in m.tree.nodes if node.type == "OUTPUT_MATERIAL")
    m.tree.links.new(both.outputs[0], output.inputs[0])
    return material


def printed(name, picture, rough=.88, way=False, bump=.25):
    m = Material(name)
    uv = m.n("TexCoord").outputs["UV"]
    image = m.n("TexImage", i_Vector=uv)
    image.image = bpy.data.images.load(os.path.join(PAPERS, picture + ".png"))
    height = m.math("ADD", m.noise(3), m.math("MULTIPLY", m.noise(60, 3), .15))
    material = m.finish(image.outputs[0], rough, 0, m.bump(height, bump, .05), .25)
    if way:
        route = m.n("TexImage", i_Vector=uv)
        route.image = bpy.data.images.load(os.path.join(PAPERS, "way.png"))
        route.image.colorspace_settings.name = "Non-Color"
        m.n("OutputAOV", aov_name="way", v0=route.outputs[0])
    return material


def link(thing, parent=None):
    (grove or bpy.context.collection).objects.link(thing)
    thing.parent = parent
    return thing


def group(name, at, degrees, page=None):
    empty = link(bpy.data.objects.new(name, None))
    empty.location, empty.rotation_euler = at, (0, 0, math.radians(degrees))
    if page:
        things[page] = empty
    return empty


def mesh(name, points, faces, material, smooth=True, uv=None, vein=None, parent=None, add=True):
    points, faces = np.asarray(points, "float32"), np.asarray(faces, "int32")
    data = bpy.data.meshes.new(name)
    data.vertices.add(len(points))
    data.vertices.foreach_set("co", points.ravel())
    data.loops.add(faces.size)
    data.loops.foreach_set("vertex_index", faces.ravel())
    data.polygons.add(len(faces))
    data.polygons.foreach_set("loop_start", np.arange(0, faces.size, faces.shape[1], dtype="int32"))
    data.update(calc_edges=True)
    data.polygons.foreach_set("use_smooth", np.full(len(faces), smooth))
    if uv is not None:
        data.uv_layers.new(name="uv").data.foreach_set("uv", np.asarray(uv, "float32")[faces.ravel()].ravel())
    if vein is not None:
        data.attributes.new("vein", "FLOAT", "POINT").data.foreach_set("value", np.asarray(vein, "float32"))
    data.materials.append(material)
    return link(bpy.data.objects.new(name, data), parent) if add else data


def grid(across, down, closed=False):
    first = np.arange((down - 1) * across).reshape(down - 1, across)
    first = first if closed else first[:, :-1]
    beside = first // across * across + (first % across + 1) % across
    return np.stack([first, beside, beside + across, first + across], -1).reshape(-1, 4)


def sheet(name, wide, high, material, at, degrees, height, across=90, down=60, parent=None, thick=0.0):
    u, v = np.meshgrid(np.linspace(0, 1, across), np.linspace(0, 1, down))
    x, y = (u - .5) * wide, (v - .5) * high
    thing = mesh(name, np.stack([x, y, height(x, y)], -1).reshape(-1, 3), grid(across, down), material,
                 uv=np.stack([u, v], -1).reshape(-1, 2), parent=parent)
    if thick:
        solid = thing.modifiers.new("solid", "SOLIDIFY")
        solid.thickness, solid.offset = thick, -1
    thing["across"], thing["down"] = across, down
    thing.location, thing.rotation_euler = at, (0, 0, math.radians(degrees))
    return thing


def lathe(name, profile, material, steps=72, parent=None, at=(0, 0, 0), smooth=True, turned=(0, 0, 0)):
    angle, profile = np.linspace(0, 2 * np.pi, steps, endpoint=False), np.array(profile, float)
    x, y = profile[:, :1] * np.cos(angle), profile[:, :1] * np.sin(angle)
    z = np.repeat(profile[:, 1:], steps, 1)
    thing = mesh(name, np.stack([x, y, z], -1).reshape(-1, 3), grid(steps, len(profile), True), material, smooth,
                 parent=parent)
    thing.location, thing.rotation_euler = at, turned
    if smooth:
        thing.modifiers.new("edges", "EDGE_SPLIT").split_angle = math.radians(38)
    return thing


BOX = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]


def box(name, size, at, material, parent=None, round_=.05, steps=4, turned=(0, 0, 0)):
    x, y, z = (part / 2 for part in size)
    thing = mesh(name, [(a, b, c) for a in (-x, x) for b in (-y, y) for c in (-z, z)], BOX, material, False,
                 parent=parent)
    thing.location, thing.rotation_euler = at, turned
    if round_:
        bevel = thing.modifiers.new("bevel", "BEVEL")
        bevel.width, bevel.segments = round_, steps
        thing.data.polygons.foreach_set("use_smooth", [True] * 6)
        thing.modifiers.new("normals", "WEIGHTED_NORMAL")
    return thing


def tube(points, radius, material, parent=None, closed=False):
    curve = bpy.data.curves.new("tube", "CURVE")
    curve.dimensions, curve.bevel_depth, curve.bevel_resolution, curve.resolution_u = "3D", radius, 4, 8
    line = curve.splines.new("BEZIER")
    line.bezier_points.add(len(points) - 1)
    for bend, point in zip(line.bezier_points, points):
        bend.co, bend.handle_left_type, bend.handle_right_type = point, "AUTO", "AUTO"
    line.use_cyclic_u = closed
    curve.materials.append(material)
    return link(bpy.data.objects.new("tube", curve), parent)


def ring(x, y, z, radius, thick, material, parent, count=16):
    angles = np.linspace(0, 2 * np.pi, count, endpoint=False)
    return tube([(x + radius * math.cos(a), y + radius * math.sin(a), z) for a in angles], thick, material, parent, True)


def fern(name, material, length=2.6, pairs=32, width=.6, droop=1.1, seed=1):
    """A frond along x that rises and bends over, with two rows of folded leaflets."""
    own, points, faces, vein = random.Random(seed), [], [], []

    def stem(t):
        return Vector((length * (t - .18 * t * t * droop), 0, length * .62 * (t - droop * t * t)))

    steps = 26
    for i in range(steps + 1):
        at, thick = stem(i / steps), .022 * length * (1 - i / steps) ** .7 + .003
        for k in range(4):
            points.append((at.x, thick * math.cos(k * math.pi / 2), at.z + thick * math.sin(k * math.pi / 2)))
            vein.append(.6)
    for i in range(steps):
        faces += [(4 * i + k, 4 * i + (k + 1) % 4, 4 * i + 4 + (k + 1) % 4, 4 * i + 4 + k) for k in range(4)]
    for i in range(pairs):
        t = .08 + .91 * i / pairs
        at, ahead = stem(t), (stem(min(1, t + .02)) - stem(t)).normalized()
        reach = width * length * .5 * math.sin(math.pi * t ** .62) ** .8 * (1 - .25 * t) + .02
        for side in (-1, 1):
            out = (Vector((.42 + .35 * t, side, 0)).normalized() + ahead * .25).normalized()
            across = (ahead - ahead.dot(out) * out).normalized()
            broad, sag, first = length * .03 * (1.1 - .5 * t) * (1 + .15 * own.random()), own.uniform(.16, .34), len(points)
            for e in range(7):
                u = e / 6
                middle = at + out * reach * u + Vector((0, 0, reach * (.16 * u - sag * u * u * 1.6)))
                half = broad * math.sin(math.pi * min(1, u * .92 + .1)) ** .75 if e < 6 else 0
                fold = Vector((0, 0, half * .35))
                points += [tuple(middle - across * half + fold), tuple(middle), tuple(middle + across * half + fold)]
                vein += [0, 1, 0]
            for e in range(6):
                a = first + 3 * e
                faces += [(a, a + 1, a + 4, a + 3), (a + 1, a + 2, a + 5, a + 4)]
    return mesh(name, points, faces, material, vein=vein, add=False)


def broad_leaf(name, material, seed, length=2.6, width=.36, droop=.8):
    own, points, faces, vein, steps = random.Random(seed), [], [], [], 22
    for i in range(steps + 1):
        t = i / steps
        half = width * length * math.sin(math.pi * t ** .75) ** .8
        for side in (-1, -.5, 0, .5, 1):
            torn = 1 - (.28 * own.random() if abs(side) == 1 and i % 3 == 0 else 0)
            points.append((length * (t + abs(side) * .05), side * half * torn,
                           length * (.25 * t - droop * t * t * .5) + abs(side) * half * .25 * (1 - abs(side))))
            vein.append(1 if side == 0 else .25 * (i % 2))
    for i in range(steps):
        faces += [(5 * i + k, 5 * i + k + 1, 5 * i + k + 6, 5 * i + k + 5) for k in range(4)]
    return mesh(name, points, faces, material, vein=vein, add=False)


def put(data, at, turned, scale):
    thing = link(bpy.data.objects.new("leaf", data))
    thing.location, thing.rotation_euler, thing.scale = at, turned, (scale,) * 3
    return thing


def clump(leaves, at, count, scale, tilt):
    for i in range(count):
        angle = 2 * math.pi * (i + rng.random()) / count
        put(rng.choice(leaves), at, (rng.uniform(-.25, .25), -rng.uniform(*tilt), angle), scale * rng.uniform(.7, 1.15))


def lamp(kind, at, colour, power, size, look=None, group_="moon"):
    data = bpy.data.lights.new(group_, kind)
    data.color, data.energy = colour, power
    if kind == "SUN":
        data.angle = size
    elif kind == "AREA":
        data.size = size
    else:
        data.shadow_soft_size = size
    thing = link(bpy.data.objects.new(group_, data))
    thing.location = at
    if look is not None:
        thing.rotation_euler = (Vector(look) - Vector(at)).to_track_quat("-Z", "Y").to_euler()
    lamps.append((thing, group_, power))
    return thing


lamps = []
grove = None        # the collection of what stands behind the table
STAND = (math.pi / 2, 0, 0)     # a thing turned round z, now facing the player


def make_table():
    for i in range(9):
        dark = (.105 + .03 * rng.random(), .052 + .012 * rng.random(), .022)
        board = wood(f"board{i}", dark, (.27 + .06 * rng.random(), .15, .07), .55, 0, .55, .7)
        y = -6.4 + i * 1.27
        points = [(x, b, z) for x in (-9.5, 9.5) for b in (y + .018, y + 1.25) for z in (-.35, rng.uniform(-.012, .008))]
        bevel = mesh("board", points, BOX, board, False).modifiers.new("bevel", "BEVEL")
        bevel.width, bevel.segments = .035, 3


def rod(start, end, profile, material, parent, steps=24):
    """A turned rod between two points; the profile goes from 0 to 1 along it."""
    start, end = Vector(start), Vector(end)
    along = end - start
    turned = along.to_track_quat("Z", "Y").to_euler()
    return lathe("rod", [(radius, at * along.length) for radius, at in profile], material, steps, parent, start, turned=turned)


def make_dividers(m, book, height):
    """The pair of compasses that drew the sketch: its needle in the middle, its lead on the circle."""
    def on_page(x, y, above):
        return Vector((x, y, float(height(np.float64(max(x, -2.86)), np.float64(y))) + above))

    middle, reach, down = (-1.512, -.743), .72, math.radians(252)
    needle = on_page(*middle, .02)
    lead = on_page(middle[0] + reach * math.cos(down), middle[1] + reach * math.sin(down), .02)
    away = Vector((lead.y - needle.y, needle.x - lead.x, 0)).normalized()
    hinge = (needle + lead) / 2 + away * 1.32
    hinge = on_page(hinge.x, hinge.y, .13)
    lead_grey = plain("lead", (.03, .03, .035), .35, .5, .2, 20, .1)
    for tip, writes in ((needle, False), (lead, True)):
        knee = hinge.lerp(tip, .60)
        rod(hinge, knee, [(0, 0), (.052, .0), (.060, .12), (.045, .5), (.050, .93), (.062, .95), (.062, 1), (0, 1)], m["brass"], book)
        if writes:
            rod(knee, hinge.lerp(tip, .90), [(0, 0), (.040, 0), (.040, .55), (.056, .58), (.056, .80), (.030, 1), (0, 1)], m["steel"], book)
            rod(hinge.lerp(tip, .88), tip, [(0, 0), (.017, 0), (.017, .7), (0, 1)], lead_grey, book)
            screw = hinge.lerp(tip, .80)
            lathe("screw", [(0, .13), (.045, .13), (.052, .11), (.052, .05), (.02, .04), (.02, 0)], m["brass"], 20, book, screw)
        else:
            rod(knee, tip, [(0, 0), (.036, 0), (.030, .5), (.013, .72), (0, 1)], m["steel"], book)
    lathe("joint", [(0, .085), (.05, .085), (.055, .07), (.115, .065), (.125, .045), (.125, -.045), (0, -.05)], m["brass"], 40, book, hinge)
    lathe("slot", [(0, .10), (.030, .10), (.034, .085), (.034, .06)], m["steel"], 20, book, hinge)
    handle = hinge + away * .36
    rod(hinge + away * .09, on_page(handle.x, handle.y, .12),
        [(0, 0), (.045, 0), (.045, .12), (.062, .16), (.055, .28), (.062, .40), (.055, .52), (.062, .64), (.055, .76), (.062, .9), (.045, 1), (0, 1)],
        m["steel"], book)


def make_papers(m):
    def folded(x, y):
        edge = .05 * np.exp(-((np.abs(x) - 4.9) / .35) ** 2) * (1 + .6 * np.sin(y))
        return (.035 + edge + .018 * np.sin(x * 1.7 + y) + .022 * np.abs(((x / 9.8 + .5) * 4) % 1 - .5)
                + .02 * np.abs(((y / 6.5 + .5) * 2) % 1 - .5))

    sheet("map", *MAP_SIZE, printed("map", "map", way=True), (.25, 1.35, 0), -3.5, folded, 200, 140, thick=.012)

    book = group("book", (.35, -2.35, .06), 2.5, "play")

    def opened(x, y):
        x = np.abs(x)
        return (.12 + .20 * np.sin(np.clip(x / 2.9, 0, 1) ** .55 * np.pi) ** 1.1 * np.exp(-x * .35)
                + .10 * (1 - x / 2.9) - .13 * np.exp(-x / .07))

    box("cover", (6.1, 4.25, .09), (0, 0, .045), m["leather"], book, .04)
    for k in range(6):
        sheet("under", 5.78 + .02 * (k % 3), 3.94 + .015 * k, plain(f"under{k}", (.62, .52, .34), .9, 0, .3, 4, .2),
              (.012 * rng.uniform(-1, 1), .01 * k, 0), rng.uniform(-.25, .25),
              lambda x, y, k=k: opened(x, y) - .018 * (6 - k), 120, 6, book)
    sheet("notebook", 5.76, 3.93, printed("notebook", "notebook"), (0, 0, 0), 0,
          lambda x, y: opened(x, y) + .012 * np.sin(y * 2) * np.abs(x) / 3, 220, 120, book)
    tube([(.05, 2.05, .22), (.10, .6, .24), (.02, -1.0, .22), (.12, -2.05, .20), (.32, -2.55, .05), (.28, -2.95, .03)],
         .028, m["red"], book)

    make_dividers(m, book, opened)

    visas = group("visas", (-4.95, -2.35, .05), 11, "discs")
    box("cover", (3.75, 2.62, .05), (0, 0, .03), plain("cover", (.045, .10, .085), .5, 0, .4, 8, .4), visas, .03)
    sheet("passport", 3.55, 2.42, printed("passport", "passport", .85), (0, 0, 0), 0,
          lambda x, y: .07 + .09 * np.sin(np.clip(np.abs(x) / 1.8, 0, 1) ** .6 * np.pi) - .05 * np.exp(-np.abs(x) / .05),
          120, 60, visas)

    photos = group("photos", (5.15, -1.75, .05), 0, "saves")
    for i, (x, y, degrees) in enumerate(((.95, .55, -16), (-.62, .62, 9), (.62, -1.0, -7), (-.85, -.72, 14))):
        sheet(f"photo{i}", 1.44, 1.69, printed(f"photo{i}", f"photo-{i}", .35, bump=.1), (x, y, .03 + .02 * i), degrees,
              lambda x, y, i=i: .024 * (x / .7) ** 2 * (1 + .3 * i) + .03 * np.clip(y / .8, 0, 1) ** 2, 30, 30, photos, .008)

    card = sheet("postcard", 2.15, 1.29, printed("postcard", "postcard", .7), (-4.5, -4.75, .05), 7,
                 lambda x, y: .04 + .03 * (x / 1.1) ** 2, 40, 20, thick=.012)
    things["discord"] = card


def make_compass(m):
    compass = group("compass", (-2.55, .75, .08), 25, "controls")
    lathe("case", [(0, 0), (.74, 0), (.80, .05), (.82, .16), (.80, .25), (.74, .28), (.70, .27), (.68, .20), (.68, .17)],
          m["brass"], parent=compass)
    lathe("dial", [(0, .165), (.69, .165)], m["cream"], parent=compass, smooth=False)
    for i in range(32):
        angle, length = i * math.pi / 16, .13 if i % 8 == 0 else .08 if i % 4 == 0 else .045
        reach = .61 - length * .3
        box("tick", (length, .014 if i % 4 else .028, .006), (reach * math.cos(angle), reach * math.sin(angle), .170),
            m["black"], compass, 0, turned=(0, 0, angle))
    # The launcher writes the one in the east, which differs between its languages.
    for name, degrees in (("N", 90), ("S", -90), ("W", 180)):
        letter, angle = bpy.data.curves.new(name, "FONT"), math.radians(degrees)
        letter.body, letter.font = name, bpy.data.fonts.load(os.path.join(FONTS, "title.ttf"))
        letter.size, letter.align_x, letter.align_y, letter.extrude = .20, "CENTER", "CENTER", .004
        letter.materials.append(m["black"])
        written = link(bpy.data.objects.new(name, letter), compass)
        written.location, written.rotation_euler = (.42 * math.cos(angle), .42 * math.sin(angle), .172), (0, 0, angle - math.pi / 2)
    for side, material in ((1, m["red"]), (-1, m["steel"])):
        points = [(0, .05, .205), (0, -.05, .205), (side * .52, 0, .20), (0, 0, .232)]
        needle = mesh("needle", points, [(0, 3, 2, 2), (3, 1, 2, 2)], material, False, parent=compass)
        needle.rotation_euler = (0, 0, math.radians(118))
    lathe("pin", [(0, .25), (.03, .245), (.045, .22), (.04, .17)], m["brass"], parent=compass)
    lathe("glass", [(0, .262), (.4, .262), (.69, .25)], m["glass"], parent=compass)
    lathe("lid", [(0, .03), (.45, .03), (.70, .04), (.78, .09), (.80, .15), (.77, .15), (.74, .10), (.4, .07), (0, .07)],
          m["brass"], parent=compass, at=(0, .93, .30), turned=(math.radians(66), 0, 0))
    tube([(-.14, .82, .2), (.14, .82, .2)], .05, m["brass"], compass)
    ring(0, -.98, .12, .11, .025, m["brass"], compass, 12)


def make_radio(m):
    radio = group("radio", (-5.6, 3.15, 0), 20, "sound")
    box("body", (3.1, 1.25, 1.95), (0, 0, 1.0), wood("radio", (.14, .052, .018), (.34, .16, .06), 1.2, 0, .28, .15), radio,
        .22, 8)
    box("front", (2.78, .06, 1.62), (0, -.62, 1.0), m["bakelite"], radio, .06)
    box("cloth", (1.42, .05, 1.28), (-.60, -.655, 1.02), m["cloth"], radio)
    for i in range(6):
        box("bar", (.055, .07, 1.34), (-1.16 + i * .225, -.69, 1.02), m["brass"], radio, .02)
    glow = Material("dial")
    dial = glow.finish((.55, .36, .12), .4, Emission_Color=(1.0, .52, .13), Emission_Strength=glow.switch("fire"))
    lathe("dial", [(0, 0), (.46, 0)], dial, parent=radio, at=(.74, -.665, 1.30), turned=STAND)
    lathe("rim", [(.46, -.02), (.47, .05), (.53, .06), (.56, .02), (.56, -.04)], m["brass"], parent=radio,
          at=(.74, -.66, 1.30), turned=STAND)
    for i in range(13):
        angle = math.radians(-20 + i * 18.5)
        box("tick", (.09 if i % 3 else .13, .006, .018), (.74 + .36 * math.cos(angle), -.675, 1.30 + .36 * math.sin(angle)),
            m["black"], radio, 0, turned=(0, -angle, 0))
    box("hand", (.36, .01, .016), (.87, -.685, 1.41), m["red"], radio, 0, turned=(0, -.72, 0))
    for x in (.44, 1.04):
        lathe("knob", [(0, .20), (.12, .20), (.15, .17), (.16, 0)], m["bakelite"], 24, radio, (x, -.65, .56), False, STAND)
        lathe("collar", [(.17, .03), (.19, .03), (.20, 0)], m["brass"], 24, radio, (x, -.65, .56), turned=STAND)
    tube([(1.25, .35, 1.9), (1.45, .55, 3.2), (1.62, .72, 4.6)], .018, m["steel"], radio)


def make_camera(m):
    camera = group("camera", (4.65, 1.35, .08), -24, "picture")
    box("body", (2.15, .62, 1.42), (0, .35, .75), m["dark leather"], camera, .13, 6)
    box("plate", (1.95, .05, 1.24), (0, .03, .75), m["black"], camera, .04)
    box("bed", (1.25, 1.15, .06), (0, -.52, .17), m["black"], camera, .02)
    for side in (-1, 1):
        tube([(side * .58, 0, .52), (side * .52, -.95, .22)], .022, m["steel"], camera)
    for i in range(9):
        size = .98 - .052 * i
        box("bellows", (size, .055, size * .98), (0, -.03 - .088 * i, .78), m["black" if i % 2 == 0 else "dark leather"],
            camera, .02)
    box("board", (.78, .07, .86), (0, -.86, .76), m["black"], camera)
    front = {"steps": 64, "parent": camera, "at": (0, -.88, .78), "turned": STAND}
    lathe("shutter", [(0, 0), (.36, 0), (.37, .04), (.37, .13), (.34, .16), (.24, .16), (.22, .12), (.20, .10)],
          m["steel"], **front)
    lathe("ring", [(.25, .10), (.27, .24), (.24, .26), (.21, .25), (.19, .16)], m["brass"], **front)
    lens = Material("lens").finish((.012, .015, .04), .04, specular=1.0, Coat_Weight=1.0, Coat_Tint=(.5, .4, 1))
    lathe("lens", [(0, .20), (.10, .19), (.19, .15)], lens, **front)
    for i in range(18):
        angle = i * math.pi / 9
        box("grip", (.02, .02, .03), (.36 * math.cos(angle), -1.0, .78 + .36 * math.sin(angle)), m["black"], camera, 0)
    box("finder", (.42, .30, .24), (0, .30, 1.56), m["black"], camera, .04)
    box("window", (.26, .02, .13), (0, .14, 1.57), lens, camera, .01)
    for x in (-.75, .78):
        lathe("knob", [(0, .14), (.15, .14), (.17, .11), (.17, 0)], m["steel"], 32, camera, (x, .32, 1.46))
    tube([(-1.06, .35, 1.25), (-1.45, .1, .75), (-1.35, -.55, .10), (-.6, -1.45, .05), (.55, -1.55, .05), (1.4, -.8, .06),
          (1.42, 0, .7), (1.06, .35, 1.25)], .045, m["leather"], camera)


def make_lantern(m):
    lantern = group("lantern", (LAMP.x, LAMP.y, 0), 15, "quit")
    lathe("tank", [(0, .02), (.78, .02), (.82, .08), (.80, .42), (.70, .55), (.42, .64), (.36, .72), (.40, .82), (.40, .90),
                   (.30, .92)], m["red"], parent=lantern)
    globe = lathe("globe", [(.36, .90), (.47, 1.05), (.56, 1.35), (.55, 1.62), (.44, 1.92), (.36, 2.05)], m["glass"],
                  parent=lantern)
    lathe("cap", [(.34, 2.02), (.46, 2.06), (.48, 2.14), (.36, 2.20), (.30, 2.42), (.46, 2.50), (.46, 2.56), (.30, 2.66),
                  (.14, 2.78), (0, 2.80)], m["red"], parent=lantern)
    lathe("burner", [(0, .98), (.12, .98), (.16, .92), (.16, .80)], m["brass"], parent=lantern)
    for side in (-1, 1):
        tube([(side * .62, 0, .45), (side * .86, 0, .9), (side * .88, 0, 1.8), (side * .66, 0, 2.36), (side * .40, 0, 2.48)],
             .065, m["red"], lantern)
    for z, radius in ((1.12, .60), (1.72, .62)):
        ring(0, 0, z, radius, .016, m["steel"], lantern)
    tube([(-.86, 0, 1.9), (-.95, .25, 2.9), (0, .42, 3.45), (.95, .25, 2.9), (.86, 0, 1.9)], .022, m["steel"], lantern)
    burning = Material("flame")
    light = burning.n("Emission", i_Color=(1, .55, .16, 1), i_Strength=burning.switch("lamp"))
    burning.tree.links.new(light.outputs[0], burning.n("OutputMaterial").inputs[0])
    flame = lathe("flame", [(0, 1.0), (.075, 1.03), (.105, 1.13), (.09, 1.26), (.045, 1.42), (0, 1.54)], burning.material, 24,
                  lantern)
    globe.visible_shadow = flame.visible_shadow = False


def relief():
    picture = bpy.data.images.load(os.path.join(SOURCES, "medal.png"))
    picture.colorspace_settings.name = "Non-Color"
    pixels = np.empty(len(picture.pixels), "float32")
    picture.pixels.foreach_get(pixels)
    return pixels.reshape(picture.size[1], picture.size[0], -1)[::-1, :, 0] * .45


def make_small_things(m):
    tools = group("tools", (5.75, 3.95, 0), -12, "tools")
    box("chest", (2.7, 1.45, 1.15), (0, 0, .6), m["green"], tools, .06)
    box("lid", (2.76, 1.5, .26), (0, 0, 1.24), m["green"], tools, .07)
    tube([(-.5, -.1, 1.38), (-.45, -.1, 1.62), (.45, -.1, 1.62), (.5, -.1, 1.38)], .05, m["steel"], tools)
    for x in (-.85, .85):
        box("latch", (.24, .07, .46), (x, -.76, 1.08), m["steel"], tools, .02)
    box("hammer", (.62, .24, .24), (-1.95, -.9, .14), m["steel"], tools)
    tube([(-1.95, -.85, .14), (-1.75, -2.2, .10)], .075, wood("handle", (.25, .13, .05), (.5, .32, .16), 2, 1), tools)

    medal, height = group("medal", (-.95, 2.75, .10), -12), relief()
    radius, angle = np.linspace(.01, 3.24, 260), np.linspace(0, 2 * np.pi, 900, endpoint=False)
    angle, radius = np.meshgrid(angle, radius)
    x, y = radius * np.sin(angle), radius * np.cos(angle)
    per_unit = (len(height) - 1) / 6.6
    z = height[((3.3 - y) * per_unit).round().astype(int), ((x + 3.3) * per_unit).round().astype(int)]
    points = np.stack([x * .313, y * .313, .05 + z * .30 * .313 * 1.6], -1)
    rim = points[-1:] * (1, 1, 0)
    mesh("medal", np.concatenate([points, rim]).reshape(-1, 3), grid(900, 261, True)[:, ::-1], m["gold"], parent=medal)
    tube([(0, .78, .06), (.35, 1.35, .05), (1.0, 1.45, .05), (1.35, 1.0, .05), (2.0, 1.25, .05)], .026, m["dark leather"], medal)

    mug, enamel = group("mug", (-6.75, .35, 0), 0), plain("enamel", (.60, .58, .50), .3, 0, .5, 3, .1)
    lathe("mug", [(0, .03), (.50, .03), (.56, .08), (.58, 1.02), (.60, 1.06), (.55, 1.05), (.53, .80)], enamel, parent=mug)
    coffee = plain("coffee", (.05, .02, .008), .08, 0, .1)
    lathe("coffee", [(0, .80), (.54, .80)], coffee, parent=mug)
    tube([(.56, 0, .85), (.92, 0, .80), (.95, 0, .40), (.57, 0, .28)], .06, coffee, mug)

    rope = plain("rope", (.42, .30, .16), .9, 0, .5, 40, .8)
    for i in range(4):
        tube([(-7.6 + (.95 - .04 * i) * math.cos(a), -1.9 + (.8 - .03 * i) * math.sin(a), .10 + .10 * i + .02 * math.sin(3 * a))
              for a in np.linspace(0, 6.28, 40)], .085, rope)

    pencil = group("pencil", (-1.6, -4.75, .06), -6)
    tube([(-1.0, 0, 0), (.85, 0, 0)], .055, plain("pencil", (.62, .12, .02), .45, 0, .3), pencil)
    lathe("tip", [(0, .24), (.055, 0)], m["cream"], 12, pencil, (.85, 0, 0), turned=(0, math.pi / 2, 0))
    lathe("ferrule", [(.06, 0), (.06, .14)], m["brass"], 12, pencil, (-1.12, 0, 0), turned=(0, math.pi / 2, 0))


def make_jungle():
    green = leaf_green("fern", (.03, .085, .016), (.14, .27, .045))
    ferns = [fern(f"fern{i}", green, droop=.9 + .25 * i, seed=i) for i in range(3)]
    broad = [broad_leaf(f"broad{i}", leaf_green(f"broad{i}", (.025, .08, .015), (.10, .22, .035)), i) for i in range(2)]
    for i in range(26):
        clump(ferns if i % 3 else broad, (-13 + i * 1.05, rng.uniform(6.4, 9.0), rng.uniform(-2.4, -1.2)), 7,
              rng.uniform(1.0, 1.7), (.2, 1.0))
    for x, y in ((-9.8, 2.6), (9.9, 1.5), (-9.9, -2.5), (9.7, -3.0)):
        clump(ferns, (x, y, -1.0), 7, 1.15, (.2, .8))
    box("ground", (60, 40, .2), (0, 12, -3.2), plain("earth", (.05, .035, .02), .95), None, 0)
    for i, (x, y, degrees) in enumerate(((-6.0, -3.95, 30), (7.2, .1, -50), (2.2, 5.1, 80), (-3.6, 4.3, 140))):
        put(broad[0], (x, y, .05), (0, .06, math.radians(degrees)), .33 if i % 2 else .27)
    return broad[1]


def make_light(leaf):
    lamp("POINT", LAMP, (1.0, .50, .16), 430, .13, group_="lamp")
    lamp("AREA", (1.0, -1.6, 6.2), (1.0, .60, .26), 130, 3.2, (0, -1.2, 0), "lamp")
    moon = lamp("SUN", (0, 0, 9), (.38, .66, 1.0), 1.15, .03)
    moon.rotation_euler = (math.radians(-38), math.radians(-36), 0)
    lamp("AREA", (0, -2, 12), (.22, .45, .60), 260, 14, (0, 0, 0))
    lamp("AREA", (8.5, -1, 6), (.35, .75, .62), 190, 3, (5.5, 3.5, .6))
    lamp("AREA", (-9.5, 8.5, .4), (1.0, .28, .05), 900, 2.2, (-2, 1, 0), "fire")
    # Leaves nobody sees, only their shadows in the moonlight.
    towards = moon.rotation_euler.to_matrix() @ Vector((0, 0, 1))
    for _ in range(120):
        at = Vector((rng.uniform(-9, 9), rng.uniform(-7, 8), 0)) + towards * rng.uniform(11, 15)
        shade = put(leaf, at, [rng.uniform(-3, 3) for _ in range(3)], rng.uniform(.5, 1.3))
        shade.visible_camera = shade.visible_diffuse = shade.visible_glossy = False


def rough(x, y, seed, octaves=5):
    """Smooth noise from 0 to 1 that repeats every 64 units."""
    grid_, total, share = np.random.default_rng(seed).random((64, 64)), np.zeros_like(x), .5
    for octave in range(octaves):
        u, v = x * 2 ** octave % 64, y * 2 ** octave % 64
        i, j = np.floor(u).astype(int) % 64, np.floor(v).astype(int) % 64
        u, v = u - np.floor(u), v - np.floor(v)
        u, v = u * u * (3 - 2 * u), v * v * (3 - 2 * v)
        right, below = (i + 1) % 64, (j + 1) % 64
        total += share * ((grid_[j, i] * (1 - u) + grid_[j, right] * u) * (1 - v)
                          + (grid_[below, i] * (1 - u) + grid_[below, right] * u) * v)
        share *= .5
    return total


def trunk(x, y, radius, low, high, seed, lean, material):
    across, down = 260, 300
    angle, t = np.meshgrid(np.linspace(0, 2 * np.pi, across, endpoint=False), np.linspace(0, 1, down))
    z, foot = low + (high - low) * t, np.exp(-t * 6)
    turn = angle / (2 * np.pi) * 64
    reach = (radius * (1 + 1.2 * foot * (.5 + .5 * np.cos(angle * 5 + seed)) ** 2)
             + radius * .30 * (rough(turn * .125, z * .12 + seed, seed) - .5)
             + radius * .16 * (rough(turn * .5, z * .25, seed + 1) - .5))
    points = np.stack([x + lean * t + reach * np.cos(angle), y + reach * np.sin(angle), z], -1)
    mesh("trunk", points.reshape(-1, 3), grid(across, down, True), material)


def bush(name, material, count, seed):
    """Leaves all over a ball, for undergrowth and the roof of the jungle."""
    own, leaf = random.Random(seed), broad_leaf("part", material, seed, .62, .45, .7)
    corners = np.empty(len(leaf.vertices) * 3, "float32")
    leaf.vertices.foreach_get("co", corners)
    corners = corners.reshape(-1, 3)
    faces = np.empty(len(leaf.loops), "int32")
    leaf.loops.foreach_get("vertex_index", faces)
    points, sides = [], []
    for i in range(count):
        up, angle = own.uniform(-.35, 1), own.uniform(0, 2 * math.pi)
        out = Vector((math.cos(angle) * math.sqrt(1 - up * up), math.sin(angle) * math.sqrt(1 - up * up), up))
        turned = np.array((out + Vector((0, 0, -.35))).to_track_quat("X", "Z").to_matrix())
        points.append(corners @ turned.T + np.array(out) * own.uniform(.55, .95))
        sides.append(faces.reshape(-1, 4) + i * len(corners))
    return mesh(name, np.concatenate(points), np.concatenate(sides), material, vein=np.zeros(count * len(corners)), add=False)


def liana(x, y, high, length, material, leaves):
    steps = max(4, int(length))
    points = [(x + .16 * math.sin(i * 1.3 + x), y + .1 * math.sin(i * .9), high - length * i / steps) for i in range(steps + 1)]
    tube(points, .045, material)
    for _ in range(int(length * 5)):
        i = rng.random() * steps
        a, b, share = points[int(i)], points[min(int(i) + 1, steps)], i % 1
        put(rng.choice(leaves), [p + (q - p) * share for p, q in zip(a, b)],
            (rng.uniform(-.8, .8), rng.uniform(.3, 1.2), rng.uniform(-3, 3)), rng.uniform(.10, .22))


POST = (-5.55, 5.6)


def make_grove(scene):
    """The jungle behind the table, which the camera rises to for the pages. It has light of its own, so that the
    table stays as it is."""
    global grove, rng
    before = [thing for thing in scene.objects if thing.type not in ("LIGHT", "EMPTY", "CAMERA")]
    grove, rng = bpy.data.collections.new("grove"), random.Random(77)
    scene.collection.children.link(grove)
    bark = wood("bark", (.048, .037, .021), (.135, .105, .056), .9, 2, .85, .9)
    green = [leaf_green(f"wild{i}", (.018, .060, .014), (.085, .19, .035)) for i in range(2)]
    ferns = [fern(f"wild fern{i}", green[0], droop=.95 + .22 * i, seed=i + 5) for i in range(3)]
    bushes = [bush(f"bush{i}", green[i % 2], 170, i) for i in range(3)]
    leaves = [broad_leaf(f"small{i}", green[1], i, 1, .4, .6) for i in range(2)]
    for x, y, radius, lean in ((-9.4, 14, 1.25, .5), (-3.4, 19, .95, -.4), (3.4, 21, 1.15, .6), (8.6, 14.5, 1.35, -.7), (13.5, 19, 1.1, .3),
                               (-14.5, 19, 1.4, .8), (5.9, 28, .9, -.3), (-.6, 29, .95, .4), (-7.2, 27, .9, .2), (17, 27, 1.2, 0)):
        trunk(x, y, radius, -4.5, 22, int(x * 3) % 60 + 60, lean, bark)
    for _ in range(95):
        y = rng.uniform(10.5, 32)
        put(rng.choice(bushes), (rng.uniform(-1, 1) * (8 + y * .55), y, rng.uniform(-3.6, -1.6) + y * .045),
            (rng.uniform(-.3, .3), 0, rng.uniform(0, 6)), rng.uniform(1.5, 3.0))
    for _ in range(46):
        y = rng.uniform(9, 26)
        put(rng.choice(bushes), (rng.uniform(-1, 1) * (8 + y * .5), y, 8.4 + y * .16 + rng.uniform(0, 2.6)),
            (3.14 + rng.uniform(-.4, .4), 0, rng.uniform(0, 6)), rng.uniform(1.6, 3.0))
    for i in range(22):
        clump(ferns, (-15 + i * 1.45, rng.uniform(9.5, 13), rng.uniform(-2.2, -1.0)), 7, rng.uniform(1.0, 1.6), (.2, 1.0))
    for x, y, length in ((-7.9, 8.6, 4.6), (-6.7, 9.5, 2.7), (-11.4, 10, 6), (6.9, 9, 3.4), (9.4, 9.8, 6.2), (11.2, 11, 4.4), (-2.6, 13, 4.2),
                         (1.7, 14, 3.4), (4.9, 12, 5.0), (-4.9, 11, 5.6)):
        liana(x, y, 11.5, length + 2, bark, leaves)
    post = wood("post", (.12, .06, .025), (.32, .18, .08), .9, 2, .6, .9)
    x, y = POST
    lathe("post", [(.30, -3.2), (.26, 0), (.235, 4), (.215, 9.55), (.17, 9.72), (0, 9.78)], post, 40, at=(x, y, 0))
    moon = Material("moon")
    glowing = moon.n("Emission", i_Color=(.80, .92, 1, 1), i_Strength=moon.switch("moon"))
    moon.tree.links.new(glowing.outputs[0], moon.n("OutputMaterial").inputs[0])
    # No haze over it: tools/launcher_art.py finds it in the green of the way, which nothing else here has.
    moon.n("OutputAOV", aov_name="way", v0=(0, 1, 0))
    lathe("moon", [(0, 0), (2.5, 0)], moon.material, 64, at=MOON, smooth=False, turned=(math.pi / 2, 0, 0))
    lit = [lamp("AREA", (1.5, 4.6, 1.2), (1.0, .50, .17), 1500, 1.4, (.5, 14, 6), "lamp"),
           lamp("POINT", (-2.6, 5.2, 2.2), (1.0, .52, .18), 260, .5, group_="lamp"),
           lamp("AREA", (-13, 9, 0), (1.0, .27, .05), 1500, 2.5, (-6, 15, 4), "fire"),
           lamp("AREA", (-20, 34, 22), (.42, .74, 1.0), 5200, 9, (0, 14, 3)), lamp("AREA", (9, -6, 14), (.20, .42, .52), 900, 9, (2, 13, 4))]
    # The trunks would take the moonlight off the table, so each has a moon of its own.
    table, sun = bpy.data.collections.new("table"), next(thing for thing, *_ in lamps if thing.data.type == "SUN")
    for thing in before:
        table.objects.link(thing)
    beside = lamp("SUN", (0, 0, 9), sun.data.color, sun.data.energy, sun.data.angle)
    beside.rotation_euler = sun.rotation_euler
    sun.light_linking.receiver_collection = sun.light_linking.blocker_collection = table
    for thing in (*lit, beside):
        thing.light_linking.receiver_collection = grove
    grove, rng = None, random.Random(5)


MOON = (-19.4, 62, 12.2)


def materials():
    glass = Material("glass")
    edge = glass.math("ADD", .05, glass.math("MULTIPLY", glass.n("LayerWeight", i_Blend=.25).outputs[1], .55))
    pane = glass.n("MixShader", v0=edge, v1=glass.n("BsdfTransparent").outputs[0],
                   v2=glass.n("BsdfGlossy", i_Roughness=.03).outputs[0])
    glass.tree.links.new(pane.outputs[0], glass.n("OutputMaterial").inputs[0])
    return {"glass": glass.material, "brass": plain("brass", (.78, .50, .16), .32, 1, .55, 5, .25),
            "steel": plain("steel", (.42, .41, .39), .38, 1, .5, 9, .25), "black": plain("black", (.022, .021, .02), .42, .1, .3, 14, .5),
            "leather": plain("leather", (.17, .075, .03), .55, 0, .55, 9, .55, .03),
            "dark leather": plain("dark leather", (.055, .035, .025), .5, 0, .4, 14, .6, .02),
            "red": plain("red", (.42, .045, .02), .42, .25, .55, 5, .3), "cloth": plain("cloth", (.33, .24, .14), .95, 0, .5, 30, .9),
            "bakelite": plain("bakelite", (.16, .055, .022), .25, 0, .6, 3, .05), "cream": plain("cream", (.72, .62, .42), .5, 0, .3, 8, .1),
            "gold": plain("gold", (1.0, .60, .16), .28, 1, .4, 7, .2), "green": plain("green", (.10, .14, .075), .6, .2, .6, 6, .4)}


def light_only(shares):
    for thing, name, power in lamps:
        thing.data.energy = power * shares.get(name, 0)
    for name, strength in (("lamp", 14), ("fire", .9), ("moon", 3.2)):
        for node in switched.get(name, ()):
            node.outputs[0].default_value = strength * shares.get(name, 0)


def render(scene, name, extra=()):
    """The picture as linear numbers in OUT/name.npz, and the passes named in `extra` beside it."""
    import OpenImageIO as oiio

    path = os.path.join(OUT, name + ".exr")
    settings = scene.render.image_settings
    settings.media_type = "MULTI_LAYER_IMAGE"
    settings.file_format, settings.color_depth = "OPEN_EXR_MULTILAYER", "32"
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)
    file, channels, part = oiio.ImageInput.open(path), {}, 0
    while file.seek_subimage(part, 0):
        spec = file.spec()
        pixels = file.read_image(part, 0, 0, spec.nchannels, "float").reshape(spec.height, spec.width, -1)
        for i, channel in enumerate(spec.channelnames):
            channels[f"{spec.getattribute('name') or ''}.{channel}"] = pixels[..., i]
        part += 1
    file.close()
    os.remove(path)

    def pick(key, letters):
        return np.stack([next(v for k, v in channels.items() if key in k and k.endswith("." + letter)) for letter in letters], -1)

    letters = {"Combined": "RGBA", "Normal": "XYZ", "colour": "RGB", "way": "RGB"}
    found = {key: pick(key, letters[key]).astype("float16") for key in ("Combined", *extra) if key in letters}
    for key in extra:
        if key not in letters:
            found[key] = next(v for k, v in channels.items() if key in k)
    np.savez(os.path.join(OUT, name + ".npz"), **found)
    print("RENDERED", name, flush=True)


# The part of each paper that is written on: its sheet, and from the top left to the bottom right.
WRITTEN = {"left page": ("notebook", .045, .06, .47, .94), "right page": ("notebook", .55, .06, .97, .94),
           "passport": ("passport", 0, 0, 1, 1), "telegram": ("telegram", 0, 0, 1, 1), "postcard": ("postcard", 0, 0, 1, 1),
           **{f"photo {i}": (f"photo{i}", .073, .0625, .927, .73) for i in range(4)}}


def seen_at(scene, camera, point):
    """Where a place of the scene is in the picture."""
    from bpy_extras.object_utils import world_to_camera_view

    bpy.context.view_layer.update()
    at = world_to_camera_view(scene, camera, Vector(point))
    return [round(at.x * SIZE[0], 1), round((1 - at.y) * SIZE[1], 1)]


def places(scene, camera):
    """Where the corners of the papers are in the picture, for the launcher to write on them. Nothing
    for a paper that is not all in front of the camera."""
    from bpy_extras.object_utils import world_to_camera_view

    bpy.context.view_layer.update()
    found = {}
    for name, (sheet_, x0, y0, x1, y1) in WRITTEN.items():
        thing = scene.objects[sheet_]
        across, down = thing["across"], thing["down"]
        found[name] = [thing.matrix_world @ thing.data.vertices[
            round((1 - v) * (down - 1)) * across + round(u * (across - 1))].co for u, v in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))]
    compass = scene.objects["compass"].matrix_world
    found["east"] = [compass @ Vector((.42 + x, y, .176)) for x, y in ((-.1, -.12), (-.1, .12), (.1, .12), (.1, -.12))]
    for name, corners in found.items():
        seen = [world_to_camera_view(scene, camera, corner) for corner in corners]
        found[name] = [] if min(at.z for at in seen) < .3 else [
            [round(at.x * SIZE[0], 1), round((1 - at.y) * SIZE[1], 1)] for at in seen]
    return found


# What hangs in front of the grove, each on a place of one sheet: left, top, width and height in pixels of
# the stage. tools/launcher_art.py makes the table of the launcher from it.
BOARDS_SIZE = (1310, 1250)
PROPS = ["hammer", "disc", "brush", "cog", "folder", "book", "spyglass", "glass", "chest", "axe"]
BOARDS = {**{f"plank {i}": (10, 10 + i * 96, 1290, 86) for i in range(4)},
          **{f"arrow {i}": (10 + i % 2 * 440, 396 + i // 2 * 104, 430, 94) for i in range(4)},
          "header": (10, 610, 760, 126), "rope": (1200, 396, 26, 256), "loop": (1130, 400, 56, 44), "nail": (1130, 460, 24, 24),
          "peg": (1080, 400, 34, 86), **{name: (10 + i * 130, 750, 120, 120) for i, name in enumerate(PROPS)},
          **{f"photo {i}": (10 + i * 310, 885, 300, 351) for i in range(4)}}


def plank(wide, high, at, material, seed, arrow=False):
    """A board seen from the front, with sawn ends or one cut to a point."""
    across, down = 220, 40
    u, v = np.meshgrid(np.linspace(-.5, .5, across), np.linspace(-.5, .5, down))
    x, z = u * wide, v * high
    if arrow:
        z = z * (1 - .97 * np.clip((u - .5 + .45 * high / wide) / (.45 * high / wide), 0, 1))
    # The ends are pushed in and out over a part of the length, so that no point passes the next one.
    end = np.clip((np.abs(u) - .5 + .5 / wide) / (.5 / wide), 0, 1) ** 2 * (u < 0 if arrow else 1)
    x = x + np.sign(u) * end * .16 * (rough(v * 8 + seed, v * 0 + 3, seed + 2) - .72)
    z = z + .05 * (rough(u * wide * .8 + seed, v * 0 + seed, seed + 1) - .5) * v * 2 * (np.abs(z) > .02)
    edge = np.clip(np.minimum((.5 - np.abs(u)) * wide, np.abs(np.abs(z) - np.abs(z).max(0)[None, :])) / .06, 0, 1)
    y = -.09 * np.sqrt(1 - (1 - edge) ** 2) - .025 * (rough(x * 1.2 + seed, z * 6 + seed, seed + 3) - .5)
    cracks = rough(x * .55 + seed * 3, z * 9 + seed, seed + 7, 3)
    y = y + .06 * np.clip((cracks - .70) * 9, 0, 1)
    thing = mesh("plank", np.stack([x, y, z], -1).reshape(-1, 3), grid(across, down), material)
    solid = thing.modifiers.new("solid", "SOLIDIFY")
    solid.thickness, solid.offset = .12, -1
    thing.location = at
    return thing


def make_boards(m):
    """Seen straight from the front: x to the right, z up, one unit is 100 pixels."""
    def middle(name):
        left, top, wide, high = BOARDS[name]
        return Vector(((left + wide / 2) / 100, 0, -(top + high / 2) / 100)), wide / 100, high / 100

    old = [wood(f"old{i}", (.115 + .015 * i, .062 + .007 * i, .030), (.33 + .03 * i, .205 + .015 * i, .108), .55, 0, .68, 1.0) for i in range(3)]
    rope = plain("rope", (.46, .33, .17), .9, 0, .5, 40, .8)
    for i in range(4):
        at, wide, high = middle(f"plank {i}")
        plank(wide - .10, high - .12, at, old[i % 3], 11 + i * 5)
        at, wide, high = middle(f"arrow {i}")
        plank(wide - .10, high - .12, at, old[(i + 1) % 3], 41 + i * 7, True)
    at, wide, high = middle("header")
    plank(wide - .10, high - .12, at, old[2], 90)
    at, wide, high = middle("rope")
    # Three strands that are where they began after the height of the part, so that it can be repeated.
    for strand in range(3):
        turns = [2 * math.pi * (i / 48 * 4 + strand / 3) for i in range(-3, 52)]
        tube([(at.x + .045 * math.cos(a), .045 * math.sin(a), at.z + high * (i / 48 - .5)) for i, a in zip(range(-3, 52), turns)],
             .052, rope)
    at, wide, high = middle("loop")
    tube([(at.x + .19 * math.cos(a), -.04 * math.sin(a), at.z + .125 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 13)[:-1]], .062,
         rope, closed=True)
    lathe("hole", [(0, 0), (.12, 0)], plain("hole", (.012, .008, .005), 1, 0, 0), 24, None, at + Vector((0, .05, 0)), False, STAND)
    lathe("nail", [(0, .05), (.05, .045), (.075, .02), (.08, 0)], m["steel"], 24, None, middle("nail")[0], turned=STAND)
    at, wide, high = middle("peg")
    pale = wood("pale", (.42, .27, .13), (.74, .55, .31), 1.2, 2, .6, .5)
    for side in (-1, 1):
        box("half", (.10, .10, .76), at + Vector((side * .065, 0, 0)), pale, None, .025, 2, (0, side * .05, 0))
    box("spring", (.30, .13, .07), at + Vector((0, -.02, .06)), m["steel"], None, .02, 2)
    for i in range(4):
        at, wide, high = middle(f"photo {i}")
        photo = sheet("photo", wide - .04, high - .04, printed(f"photo {i}", f"photo-{i}", .5, bump=.1), at, 0,
                      lambda x, y: .05 * np.sin(x * 1.1 + i) + .09 * np.clip(-y / 1.7, 0, 1) ** 3 * np.sin(x * .9 + 1.2 + i), thick=.01)
        photo.rotation_euler = STAND
    make_props(m, {name: middle(name)[0] for name in PROPS}, pale)


def make_props(m, at, pale):
    """What hangs beside an entry, about one unit large."""
    def turned(profile, material, place, degrees, steps=40):
        """A lathe that lies in the picture, its axis turned from upright."""
        return lathe("prop", profile, material, steps, None, place, turned=(0, math.radians(degrees), 0))

    def flat(profile, material, place, steps=48):
        return lathe("prop", profile, material, steps, None, place, turned=STAND)

    place = at["hammer"]
    turned([(0, -.50), (.055, -.50), (.065, -.2), (.045, .3), (0, .3)], pale, place + Vector((.03, 0, -.05)), 24)
    box("head", (.52, .17, .19), place + Vector((.16, 0, .30)), m["steel"], None, .03, 3, (0, math.radians(24), 0))

    place = at["disc"]
    silver = Material("silver")
    around = silver.n("SeparateXYZ", i_Vector=silver.n("TexCoord").outputs["Object"]).outputs
    angle = silver.math("ARCTAN2", around[0], around[1])
    # Two bright wedges across from each other, with the colours of light that is taken apart beside them.
    wedge = silver.math("ABSOLUTE", silver.math("SINE", silver.math("ADD", angle, .55)))
    shine = silver.ramp(wedge, [(0, (.86, .88, .90)), (.16, (.62, .72, .84)), (.30, (.36, .55, .52)), (.46, (.40, .33, .46)),
                                (.72, (.26, .28, .33)), (1, (.34, .36, .40))])
    silver = silver.finish(shine, .45, 0, None, .6)
    flat([(.085, .0), (.085, .02), (.17, .02), (.18, .016), (.50, .016), (.52, 0)], silver, place)
    flat([(.17, .022), (.20, .022)], plain("disc ring", (.09, .10, .12), .4, 0, .1), place)

    place = at["brush"]
    turned([(0, -.08), (.05, -.08), (.036, .2), (.05, .42), (0, .47)], m["red"], place + Vector((.02, 0, .02)), 32)
    direction = Vector((math.sin(math.radians(32)), 0, math.cos(math.radians(32))))
    turned([(.07, -.13), (.08, 0), (.055, .06)], m["brass"], place + Vector((.02, 0, .02)) - direction * .08, 32)
    turned([(0, -.34), (.02, -.30), (.09, -.16), (.075, 0), (0, 0)], plain("bristle", (.20, .10, .04), .8, 0, .6, 40, 1), place + Vector((.02, 0, .02)) - direction * .17, 32)

    place = at["cog"]
    flat([(.11, -.04), (.11, .05), (.36, .05), (.37, .04), (.37, -.04)], m["brass"], place)
    for i in range(10):
        a = i * math.pi / 5
        box("tooth", (.15, .10, .13), place + Vector((.42 * math.cos(a), 0, .42 * math.sin(a))), m["brass"], None, .02, 2, (0, -a, 0))
    for i in range(5):
        a = i * 2 * math.pi / 5 + .3
        flat([(0, .051), (.055, .052)], m["black"], place + Vector((.24 * math.cos(a), 0, .24 * math.sin(a))), 20)

    place = at["folder"]
    box("back", (.92, .05, .66), place + Vector((0, .05, .02)), m["leather"], None, .04, 3)
    box("tab", (.34, .05, .16), place + Vector((-.26, .05, .36)), m["leather"], None, .03, 3)
    box("sheet", (.80, .03, .60), place + Vector((.02, 0, .06)), m["cream"], None, .01, 1, (0, .03, 0))
    box("front", (.94, .06, .56), place + Vector((0, -.06, -.06)), m["leather"], None, .05, 3)
    flat([(0, .05), (.05, .045), (.06, 0)], m["brass"], place + Vector((0, -.08, .10)), 24)

    place = at["book"]
    box("cover", (.66, .16, .90), place, m["dark leather"], None, .05, 4, (0, .10, 0))
    box("strap", (.10, .19, .92), place + Vector((.15, 0, 0)), m["leather"], None, .02, 2, (0, .10, 0))
    box("plate", (.30, .19, .18), place + Vector((-.10, 0, .18)), m["brass"], None, .02, 2, (0, .10, 0))

    place = at["spyglass"]
    for low, high, radius in ((-.52, -.12, .085), (-.14, .20, .115), (.18, .54, .145)):
        turned([(0, low), (radius, low), (radius, high - .06), (radius + .022, high - .06), (radius + .022, high), (0, high)],
               m["brass"] if low != -.14 else m["leather"], place, 52)

    place = at["glass"]
    direction = Vector((math.sin(math.radians(40)), 0, math.cos(math.radians(40))))
    ring_at = place + direction * .16
    tube([ring_at + Vector((.29 * math.cos(a), 0, .29 * math.sin(a))) for a in np.linspace(0, 2 * math.pi, 17)[:-1]], .045, m["brass"], closed=True)
    flat([(0, 0), (.27, 0)], plain("pane", (.30, .42, .44), .12, .2, .1), ring_at + Vector((0, .02, 0)))
    turned([(0, -.36), (.055, -.35), (.065, -.2), (.04, 0), (0, 0)], m["dark leather"], ring_at - direction * .32, 40)

    place = at["chest"]
    box("body", (.92, .30, .46), place + Vector((0, 0, -.14)), pale, None, .03, 2)
    box("lid", (.96, .34, .24), place + Vector((0, 0, .20)), pale, None, .09, 5)
    for x in (-.32, .32):
        box("band", (.09, .37, .74), place + Vector((x, 0, .0)), m["steel"], None, .02, 2)
    box("lock", (.16, .40, .20), place + Vector((0, 0, .04)), m["brass"], None, .03, 3)

    place = at["axe"]
    turned([(0, -.52), (.05, -.52), (.055, -.3), (.04, .3), (.045, .46), (0, .46)], pale, place, -18)
    along, over = np.meshgrid(np.linspace(0, 1, 24), np.linspace(-1, 1, 24))
    half = .105 + .17 * along ** 2.2
    points = np.stack([-.17 + .50 * along + .055 * along ** 3 * (1 - over ** 2), -.10 * (1 - along) ** .7 - .012, .20 + over * half], -1)
    points = points.reshape(-1, 3) @ np.array(Euler((0, math.radians(-18), 0)).to_matrix()).T + np.array(place)
    head = mesh("head", points, grid(24, 24), m["steel"])
    head.modifiers.new("solid", "SOLIDIFY").thickness = .02


# Where the camera looks at the grove from.
RISEN, RISEN_LOOK = Vector((0, -10.4, 6.4)), Vector((0, 10, 4.6))


def rise(camera, t):
    """The camera between the table, 0, and the grove, 1."""
    t = t * t * (3 - 2 * t)
    camera.rotation_mode = "QUATERNION"
    camera.location = CAMERA.lerp(RISEN, t)
    camera.rotation_quaternion = (LOOK - CAMERA).to_track_quat("-Z", "Y").slerp((RISEN_LOOK - RISEN).to_track_quat("-Z", "Y"), t)
    camera.data.dof.focus_distance = 16.7 * (1 - t) + 11.5 * t
    camera.data.dof.aperture_fstop = 3.0 * (1 - t) + 1.5 * t


def fly(scene, camera, frame, count):
    """The camera on its way down to the cross; frame 0 is where it always is."""
    x, y = (CROSS[0] - .5) * MAP_SIZE[0], (.5 - CROSS[1]) * MAP_SIZE[1]
    cross = scene.objects["map"].matrix_world @ Vector((x, y, .05))
    from_turn = (LOOK - CAMERA).to_track_quat("-Z", "Y")
    to_place = cross + Vector((-.15, -.55, 1.05))
    to_turn = (cross - to_place).to_track_quat("-Z", "Y") @ Euler((0, 0, math.radians(9))).to_quaternion()
    t = frame / (count - 1)
    t = (t * t * (3 - 2 * t)) ** 1.35
    camera.rotation_mode = "QUATERNION"
    camera.location = CAMERA.lerp(to_place, t) + Vector((0, 0, .9 * math.sin(math.pi * t)))
    camera.rotation_quaternion = from_turn.slerp(to_turn, min(1, t * 1.15))
    camera.data.dof.focus_distance = (cross - camera.location).length * t + 16.7 * (1 - t)


def add_camera(scene):
    data = bpy.data.cameras.new("camera")
    camera = link(bpy.data.objects.new("camera", data))
    camera.location, camera.rotation_euler = CAMERA, (LOOK - CAMERA).to_track_quat("-Z", "Y").to_euler()
    data.lens, data.dof.use_dof, data.dof.focus_distance, data.dof.aperture_fstop = LENS, True, 16.7, 3.0
    scene.camera = camera
    return camera


def main():
    scene = start()
    m = materials()
    if MODE == "boards":
        boards(scene, add_camera(scene), m)
        return
    make_table()
    make_papers(m)
    make_compass(m)
    make_radio(m)
    make_camera(m)
    make_lantern(m)
    make_small_things(m)
    make_light(make_jungle())
    telegram = sheet("telegram", 2.35, 1.62, printed("telegram", "telegram", .9), (4.95, -4.35, .10), -7,
                     lambda x, y: .05 + .10 * np.clip(x / 1.2, 0, 1) ** 2 + .02 * np.sin(y * 3), 50, 30, thick=.006)
    telegram.hide_render = True

    camera = add_camera(scene)
    if MODE in ("grove", "rise", "look"):
        make_grove(scene)
    if MODE == "look":
        scene.render.resolution_percentage, scene.cycles.samples = 50, 40
        light_only(SHARES)
        rise(camera, float(ARGUMENTS[3]))
        render(scene, "look", ("Depth",))
    elif MODE in ("light", "grove"):
        if MODE == "grove":
            rise(camera, 1)
        for name in ("moon", "lamp", "fire"):
            light_only({name: 1})
            extra = ("Normal", "colour", "Depth", *(("Mist", "way") if MODE == "grove" else ()))
            render(scene, name if MODE == "light" else f"grove-{name}", extra if name == "moon" else ())
    elif MODE == "ids":
        # One sample exactly in the middle of each pixel: a mixed number would name another thing.
        scene.cycles.samples, scene.cycles.use_denoising, camera.data.dof.use_dof = 1, False, False
        scene.render.filter_size = .01
        for number, thing in enumerate(things.values(), 1):
            for part in (thing, *thing.children_recursive):
                part.pass_index = number
        render(scene, "ids", ("Index", "way"))
        with open(os.path.join(OUT, "places.json"), "w", encoding="ascii") as file:
            dive_count, rise_count = map(int, ARGUMENTS[3:5])
            found = {"things": list(things), "dive": [], "rise": [], "moon": []}
            for frame in range(dive_count):
                fly(scene, camera, frame, dive_count)
                found["dive"].append(places(scene, camera))
            for frame in range(rise_count):
                rise(camera, frame / (rise_count - 1))
                found["rise"].append(places(scene, camera))
                found["moon"].append(seen_at(scene, camera, MOON))
            json.dump(found, file)
    elif MODE == "sheets":
        make_sheets(scene, camera, telegram, m)
    elif MODE == "dive":
        first, end, count = map(int, ARGUMENTS[3:6])
        dive(scene, camera, first, end, count)
    elif MODE == "rise":
        first, end, count = map(int, ARGUMENTS[3:6])
        ascend(scene, camera, first, end, count)


def boards(scene, camera, m):
    """The sheet of BOARDS in the light of the moon and in that of the lamp, which stands below."""
    make_boards(m)
    wide, high = (part / 100 for part in BOARDS_SIZE)
    scene.render.resolution_x, scene.render.resolution_y = (round(part * 1.25) for part in BOARDS_SIZE)
    scene.render.film_transparent = True
    camera.data.type, camera.data.ortho_scale, camera.data.dof.use_dof = "ORTHO", wide, False
    camera.location, camera.rotation_euler = (wide / 2, -20, -high / 2), (math.pi / 2, 0, 0)
    for name, angle, colour, power in (("moon", (52, 0, -38), (.46, .72, 1.0), 2.6), ("moon", (20, 0, 30), (.34, .52, .62), .8),
                                       ("lamp", (128, 0, 16), (1.0, .55, .22), 4.4), ("lamp", (80, 0, -20), (1.0, .62, .30), 1.1)):
        thing = lamp("SUN", (0, 0, 0), colour, power, .10, group_=name)
        thing.rotation_euler = [math.radians(part) for part in angle]
    for name in ("moon", "lamp"):
        light_only({name: 1})
        render(scene, f"boards-{name}")
    with open(os.path.join(OUT, "boards.json"), "w", encoding="ascii") as file:
        json.dump({"size": BOARDS_SIZE, "parts": BOARDS}, file)


def make_sheets(scene, camera, telegram, m):
    scene.render.film_transparent, camera.data.dof.use_dof = True, False
    everything = [thing for thing in scene.objects if thing.type not in ("LIGHT", "CAMERA", "EMPTY")]
    for thing in everything:
        thing.hide_render = thing is not telegram
    light_only(SHARES)
    render(scene, "telegram")
    telegram.hide_render = True
    bpy.context.view_layer.update()
    towards = camera.matrix_world.to_quaternion()
    card = group("card", camera.location + towards @ Vector((0, 0, -9.4)), 0)
    card.rotation_mode, card.rotation_quaternion = "QUATERNION", towards
    sheet("card", 5.75, 4.42, printed("card", "card"), (0, -.03, 0), 0,
          lambda x, y: .05 * np.sin(x * 1.1 + .5) * np.sin(y * .8) + .10 * np.clip(np.abs(x) / 2.9, 0, 1) ** 4 * np.sin(y * 2),
          120, 90, card, .012)
    box("clip", (1.25, .34, .10), (0, 2.12, .12), m["brass"], card)
    tube([(-.42, 2.24, .14), (-.38, 2.52, .16), (.38, 2.52, .16), (.42, 2.24, .14)], .035, m["brass"], card)
    light_only({})
    lamp("POINT", card.location + towards @ Vector((2.2, 3.4, 2.4)), (1, .62, .28), 420, .5, group_="card")
    lamp("AREA", card.location + towards @ Vector((-3, -1, 6)), (.75, .85, 1), 70, 5, card.location, "card")
    render(scene, "card")


def ascend(scene, camera, first, end, count):
    """Blurred as a film is, because it goes by in half a second."""
    scene.render.resolution_x, scene.render.resolution_y, scene.cycles.samples = 1280, 720, 64
    light_only(SHARES)
    for frame in range(count):
        rise(camera, frame / (count - 1))
        for what in ("location", "rotation_quaternion"):
            camera.keyframe_insert(what, frame=frame)
        for what in ("focus_distance", "aperture_fstop"):
            camera.data.dof.keyframe_insert(what, frame=frame)
    scene.render.use_motion_blur, scene.render.motion_blur_shutter = True, .4
    for frame in range(first, end):
        scene.frame_set(frame)
        # The first and the last are the pictures that stand still.
        scene.render.use_motion_blur = 0 < frame < count - 1
        render(scene, f"rise-{frame:03}", ("way", "Mist"))


def dive(scene, camera, first, end, count):
    scene.render.resolution_x, scene.render.resolution_y, scene.cycles.samples = 1280, 720, 48
    light_only(SHARES)
    bpy.context.view_layer.update()
    for frame in range(first, end):
        fly(scene, camera, frame, count)
        render(scene, f"dive-{frame:03}", ("way",))


main()
