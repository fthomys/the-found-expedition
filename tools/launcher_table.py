"""The launcher's table at night as a 3D scene, all of it made by this script. Blender runs it:

    blender -b -P tools/launcher_table.py -- PAPERS OUT MODE [NUMBERS]

    light                   the table once for each group of lamps, with normals, colours and depth
    ids DIVE RISE           which thing is where, and where the papers lie in each picture of both flights
    sheets                  the telegram and the card
    dive FIRST END COUNT    these of the COUNT pictures on the way down to the cross
    grove                   the jungle behind the table, as `light` does the table
    rise FIRST END COUNT    these of the COUNT pictures on the way up to it
    boards                  what hangs in front of it: planks, signs, tools, photos
    look T [L T R B ...]    to try things: the way up at T, 0 to 1, in half the size, or only the parts between
                            these shares of the picture in full size

tools/launcher_art.py calls it with all of them and turns the results into assets/launcher/.
"""

import json
import math
import os
import random
import sys

import bpy
import numpy as np
from mathutils import Euler, Matrix, Quaternion, Vector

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
    for name in ("colour", "way", "water"):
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


def wood(name, dark, light, scale=1.0, along=0, rough=.62, bump=.5, knots=False):
    m = Material(name)
    stretch = [7 * scale] * 3
    stretch[along] = .5 * scale
    at = m.n("Mapping", i_Vector=m.place(), i_Scale=tuple(stretch)).outputs[0]
    grain, fine = m.noise(1.6, 7, .62, at, 1.2), m.noise(9, 4, .6, at)
    colour = m.ramp(grain, [(.28, tuple(x * .4 for x in dark)), (.48, dark), (.72, light)])
    colour = m.mix(m.spread(fine, .45, .7, 0, .5), colour, tuple(x * .45 for x in dark))
    colour = m.mix(m.spread(m.noise(.7, 3, .5), .4, .7, 0, .5), colour, tuple(x * .6 for x in dark))
    if knots:
        squeeze = [1.25] * 3
        squeeze[along] = .42
        spot = m.n("TexVoronoi", i_Vector=m.n("Mapping", i_Vector=m.place(), i_Scale=tuple(squeeze)).outputs[0], i_Scale=1.0).outputs["Distance"]
        spot = m.math("ADD", spot, m.math("MULTIPLY", m.math("SUBTRACT", grain, .5), .10))
        ring_ = m.math("ABSOLUTE", m.math("SUBTRACT", spot, .19))
        colour = m.mix(m.spread(ring_, 0, .035, .55, 0), colour, tuple(x * .45 for x in dark))
        colour = m.mix(m.spread(spot, .07, .13, .85, 0), colour, tuple(x * .3 for x in dark))
    return m.finish(colour, rough, 0, m.bump(m.math("ADD", grain, m.math("MULTIPLY", fine, .5)), bump, .03))


def worn(name, colour, under, rough, metal, under_metal, radius=.030, much=.75, **more):
    """A finish that is rubbed off at the edges, down to what is under it."""
    m = Material(name)
    fine, broad = m.noise(38, 4, .6), m.noise(5, 5, .6)
    edge = m.n("VectorMath", operation="DOT_PRODUCT", v0=m.n("Bevel", samples=6, i_Radius=radius).outputs[0], v1=m.n("NewGeometry").outputs["Normal"]).outputs["Value"]
    bare = m.math("MULTIPLY", m.spread(edge, .97, .80), m.spread(m.math("ADD", broad, m.math("MULTIPLY", fine, .4)), .62, .84, 0, much))
    dirt = m.mix(m.spread(broad, .45, .75, 0, .16), colour, tuple(part * .45 for part in colour))
    return m.finish(m.mix(bare, dirt, under), m.spread(broad, .3, .7, rough - .04, rough + .06), m.spread(bare, 0, 1, metal, under_metal),
                    m.bump(fine, .05, .003), **more)


def pebbled(name, colour, rough):
    """Black leather with a grain like small stones."""
    m = Material(name)
    cells = m.n("TexVoronoi", i_Vector=m.place(), i_Scale=52.0, feature="SMOOTH_F1").outputs["Distance"]
    soft = m.mix(m.spread(m.noise(4, 5, .6), .4, .7, 0, .5), colour, tuple(part * 1.9 for part in colour))
    return m.finish(soft, rough, 0, m.bump(m.math("SUBTRACT", 1, cells), .60, .016), .45)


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


def dome(radius, high=.5, steps=10):
    """The head of a rivet or a nail, for many()."""
    rings = [(radius * math.cos(a), radius * high * math.sin(a)) for a in np.linspace(0, math.pi / 2 - .15, 4)]
    angle = np.linspace(0, 2 * np.pi, steps, endpoint=False)
    points = [(r * math.cos(a), r * math.sin(a), z) for r, z in rings for a in angle]
    top = len(points) - steps
    return points, [*map(tuple, grid(steps, len(rings), True)), *[(top, top + i, top + i + 1, top + i + 1) for i in range(1, steps - 1)]]


def brick(x, y, z):
    return [(a * x / 2, b * y / 2, c * z / 2) for a in (-1, 1) for b in (-1, 1) for c in (-1, 1)], BOX


def many(name, shape, places, material, parent=None):
    """One mesh of the same small thing at all these places, each a point and how it is turned."""
    points, faces = np.array(shape[0], float), np.array(shape[1])
    turned = [points @ np.array(Euler(angles).to_matrix()).T + np.array(at) for at, angles in places]
    return mesh(name, np.concatenate(turned), np.concatenate([faces + i * len(points) for i in range(len(places))]), material,
                len(points) > 8, parent=parent)


def letters(text, size, material, parent, at, turned=(0, 0, 0), deep=.004):
    curve = bpy.data.curves.new(text, "FONT")
    curve.body, curve.font = text, bpy.data.fonts.load(os.path.join(FONTS, "title.ttf"), check_existing=True)
    curve.size, curve.align_x, curve.align_y, curve.extrude = size, "CENTER", "CENTER", deep
    curve.materials.append(material)
    written = link(bpy.data.objects.new(text, curve), parent)
    written.location, written.rotation_euler = at, turned
    return written


def twisted(path, radius, material, turns, parent=None):
    """A rope of three strands along a line through many points."""
    path = np.array(path, float)
    ahead = np.gradient(path, axis=0)
    ahead /= np.linalg.norm(ahead, axis=1)[:, None]
    beside = np.cross(ahead, [0, 0, 1])
    beside /= np.linalg.norm(beside, axis=1)[:, None]
    over = np.cross(beside, ahead)
    for strand in range(3):
        angle = 2 * np.pi * (np.linspace(0, turns, len(path)) + strand / 3)[:, None]
        points = path + radius * .52 * (np.cos(angle) * beside + np.sin(angle) * over)
        curve = bpy.data.curves.new("rope", "CURVE")
        curve.dimensions, curve.bevel_depth, curve.bevel_resolution = "3D", radius * .56, 3
        line = curve.splines.new("POLY")
        line.points.add(len(points) - 1)
        line.points.foreach_set("co", np.concatenate([points, np.ones((len(points), 1))], 1).astype("float32").ravel())
        line.use_smooth = True
        curve.materials.append(material)
        link(bpy.data.objects.new("rope", curve), parent)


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


def painted_leaf(name, dark, light, rib, veins=11, gloss=.36):
    """Leaves of wild_leaf(): a pale rib, veins that leave it at a slant with the green bulging between them."""
    m = Material(name)
    place = m.n("SeparateXYZ", v0=m.n("TexCoord").outputs["UV"])
    along, side = place.outputs[0], m.math("MULTIPLY", m.math("ABSOLUTE", m.math("SUBTRACT", place.outputs[1], .5)), 2)
    phase = m.math("FRACT", m.math("MULTIPLY", m.math("SUBTRACT", along, m.math("MULTIPLY", side, .24)), veins))
    beside = m.math("MULTIPLY", m.math("ABSOLUTE", m.math("SUBTRACT", phase, .5)), 2)
    lines = m.math("MULTIPLY", m.spread(beside, .80, 1.0), m.spread(side, 1.0, .55))
    ribs = m.math("MAXIMUM", m.spread(side, .10, .02), m.math("MULTIPLY", lines, .62))
    own = m.math("FRACT", m.math("ADD", m.n("ObjectInfo").outputs["Random"], m.n("Attribute", attribute_name="vein").outputs["Fac"]))
    spots = m.noise(3.4, 5, .6)
    colour = m.mix(m.math("ADD", m.math("MULTIPLY", own, .70), m.math("MULTIPLY", spots, .35)), dark, light)
    colour = m.mix(m.spread(side, .35, 1.0, 0, .50), colour, tuple(part * .45 for part in dark))
    colour = m.mix(m.math("MULTIPLY", m.spread(beside, .55, .05), .22), colour, tuple(min(1, part * 1.5) for part in light))
    # Some are old and dry at the rim.
    dry = m.math("MULTIPLY", m.spread(m.math("ADD", side, m.math("MULTIPLY", spots, .7)), 1.18, 1.42), m.spread(own, .62, .80))
    colour = m.mix(m.math("MULTIPLY", dry, .55), colour, (.24, .16, .045))
    colour = m.mix(ribs, colour, rib)
    bulge = m.math("SUBTRACT", m.math("SUBTRACT", 1, m.math("POWER", beside, 3.0)), m.math("MULTIPLY", ribs, .4))
    material = m.finish(colour, m.spread(spots, .3, .7, gloss - .06, gloss + .12), 0, m.bump(bulge, .55, .030), .5)
    through = m.n("BsdfTranslucent", i_Color=m.mix(.5, colour, (.42, .56, .07)))
    both = m.n("MixShader", v0=.30, v1=m.surface.outputs[0], v2=through.outputs[0])
    output = next(node for node in m.tree.nodes if node.type == "OUTPUT_MATERIAL")
    m.tree.links.new(both.outputs[0], output.inputs[0])
    return material


def wild_leaf(name, material, shape, seed=1, stalk=0.0, droop=.7, rise=.55, steps=34, half=7):
    """A leaf of length 1 along x, on a stalk that rises and bends over with it. Shapes: heart, split, oval, lance."""
    own = np.random.default_rng(seed)
    t, side = np.meshgrid(np.linspace(0, 1, steps + 1), np.linspace(-1, 1, 2 * half + 1), indexing="ij")
    if shape in ("heart", "split"):
        wide = .66 * np.maximum(t, 1e-4) ** .34 * (1 - t) ** .66
    elif shape == "oval":
        wide = .27 * np.sin(np.pi * t ** .74) ** .85 * (1 - .25 * t)
    else:
        wide = .125 * np.sin(np.pi * t ** .66) ** .8
    away = np.abs(side)
    if shape == "split":
        # Cut in from the rim between the veins, deeper in some places.
        for i in range(5):
            for which in (-1, 1):
                at, deep = .17 + .145 * i + own.uniform(-.02, .02), own.uniform(.42, .66)
                wide = np.where(np.sign(side) == which, wide * (1 - deep * np.exp(-((t - at) / .020) ** 2) * away ** .5), wide)
    y = side * wide * (1 + .035 * np.sin(t * 40 + side * 3 + seed))
    long = 1 + stalk
    path = (stalk + t - .10 * away * (shape in ("heart", "split")) * (1 - t) ** 3 * 2.2 + .05 * away * wide) / long
    def height(p):
        return long * (rise * p - droop * p ** 2.2 * .62)

    ripple = .010 * np.sin(t * 34 - away * 9) * away * (1 - t)
    points = np.stack([long * path * (1 - .10 * droop * path), y, height(path) + np.abs(y) * .30 - away ** 2 * wide * .22 + ripple], -1).reshape(-1, 3)
    uv = np.stack([t, side * .5 + .5], -1).reshape(-1, 2)
    faces = grid(2 * half + 1, steps + 1)
    if stalk:
        p, turn = np.linspace(0, (stalk + .06) / long, 12), np.arange(4) * math.pi / 2
        thick = np.linspace(.030, .016, 12)[:, None]
        tube_ = np.stack([np.repeat((long * p * (1 - .10 * droop * p))[:, None], 4, 1), thick * np.cos(turn), height(p)[:, None] - .012 + thick * np.sin(turn)], -1)
        faces = np.concatenate([faces, grid(4, 12, True) + len(points)])
        points, uv = np.concatenate([points, tube_.reshape(-1, 3)]), np.concatenate([uv, np.full((48, 2), (.5, .5))])
    return mesh(name, points, faces, material, uv=uv, vein=np.zeros(len(points)), add=False)


def shrub(name, material, shape, count, seed, size=.62, spread=(.45, 1.0)):
    """Many small leaves around a ball, each of its own green, for undergrowth and the roof of the jungle."""
    own, leaf = random.Random(seed), wild_leaf("part", material, shape, seed, .12, .75, .45, 14, 3)
    corners_ = np.empty(len(leaf.vertices) * 3, "float32")
    leaf.vertices.foreach_get("co", corners_)
    corners_ = corners_.reshape(-1, 3) * size
    faces, uv = np.empty(len(leaf.loops), "int32"), np.empty(len(leaf.loops) * 2, "float32")
    leaf.loops.foreach_get("vertex_index", faces)
    leaf.uv_layers["uv"].data.foreach_get("uv", uv)
    flat = np.zeros((len(corners_), 2), "float32")
    flat[faces] = uv.reshape(-1, 2)
    points, sides, tones = [], [], []
    for i in range(count):
        up, angle = own.uniform(-.35, 1), own.uniform(0, 2 * math.pi)
        out = Vector((math.cos(angle) * math.sqrt(1 - up * up), math.sin(angle) * math.sqrt(1 - up * up), up))
        turned = np.array((out + Vector((0, 0, -.30))).to_track_quat("X", "Z").to_matrix()) * own.uniform(.7, 1.25)
        points.append(corners_ @ turned.T + np.array(out) * own.uniform(*spread))
        sides.append(faces.reshape(-1, 4) + i * len(corners_))
        tones.append(np.full(len(corners_), own.random()))
    return mesh(name, np.concatenate(points), np.concatenate(sides), material, uv=np.tile(flat, (count, 1)), vein=np.concatenate(tones), add=False)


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
    # Numbers of its own, here and in what follows, so that the leaves stay where they are.
    own = random.Random(3)
    heads = [((x + own.uniform(-.06, .06), -6.4 + i * 1.27 + down, .004), (own.uniform(-.2, .2), own.uniform(-.2, .2), 0))
             for i in range(9) for x in (-7.15, 7.3) for down in (.27, 1.0)]
    many("nails", dome(.05, .45), heads, plain("nail", (.10, .085, .07), .45, 1, .6, 30, .5))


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
        height = (.035 + edge + .018 * np.sin(x * 1.7 + y) + .022 * np.abs(((x / 9.8 + .5) * 4) % 1 - .5)
                  + .02 * np.abs(((y / 6.5 + .5) * 2) % 1 - .5))
        # The camera stands on its edge and presses it down.
        return .014 + (height - .014) * (1 - np.exp(-((x - 4.6) / 1.5) ** 4 - ((y + .05) / 1.2) ** 4))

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

    along, down = np.arange(-2.52, 2.53, .168), np.arange(-1.60, 1.61, .168)
    stitches = [((x, side * 2.05, .092), (0, 0, 0)) for x in along for side in (-1, 1)]
    stitches += [((side * 2.972, y, .092), (0, 0, math.pi / 2)) for y in down for side in (-1, 1)]
    many("stitches", brick(.095, .016, .012), stitches, m["cream"], book)
    for across in (-1, 1):
        for up in (-1, 1):
            corner = [(across * x, up * y, z) for z in (-.004, .104) for x, y in ((3.068, 2.143), (2.58, 2.143), (3.068, 1.655))]
            mesh("corner", corner, [(0, 1, 2, 2), (3, 5, 4, 4), (0, 3, 4, 1), (0, 2, 5, 3), (1, 4, 5, 2)], m["brass"], False, parent=book)
            many("pin", dome(.030, .6), [((across * 2.95, up * 2.03, .104), (0, 0, 0))], m["steel"], book)

    make_dividers(m, book, opened)

    visas = group("visas", (-4.95, -2.35, .05), 11, "discs")
    box("cover", (3.75, 2.62, .05), (0, 0, .03), plain("cover", (.045, .10, .085), .5, 0, .4, 8, .4), visas, .03)
    sheet("passport", 3.55, 2.42, printed("passport", "passport", .85), (0, 0, 0), 0,
          lambda x, y: .07 + .09 * np.sin(np.clip(np.abs(x) / 1.8, 0, 1) ** .6 * np.pi) - .05 * np.exp(-np.abs(x) / .05),
          120, 60, visas)

    clip = [(0, 0), (0, .30), (.05, .35), (.10, .30), (.10, -.06), (.05, -.12), (-.01, -.06), (-.01, .22)]
    tube([(1.32 + x, 1.02 + y, .165 - .05 * (y > .2)) for x, y in clip], .011, m["steel"], visas)

    photos = group("photos", (5.15, -1.75, .05), 0, "saves")
    for i, (x, y, degrees) in enumerate(((.95, .55, -16), (-.62, .62, 9), (.62, -1.0, -7), (-.85, -.72, 14))):
        sheet(f"photo{i}", 1.44, 1.69, printed(f"photo{i}", f"photo-{i}", .35, bump=.1), (x, y, .03 + .02 * i), degrees,
              lambda x, y, i=i: .024 * (x / .7) ** 2 * (1 + .3 * i) + .03 * np.clip(y / .8, 0, 1) ** 2, 30, 30, photos, .008)

    card = sheet("postcard", 2.15, 1.29, printed("postcard", "postcard", .7), (-4.5, -4.75, .05), 7,
                 lambda x, y: .04 + .03 * (x / 1.1) ** 2, 40, 20, thick=.012)
    things["discord"] = card
    things["github"] = make_burnt()


def make_burnt():
    """The page from the field diary, which was folded twice and curls up where the fire took it."""
    m = Material("burnt")
    uv = m.n("TexCoord").outputs["UV"]
    leaf = m.n("TexImage", i_Vector=uv)
    leaf.image = bpy.data.images.load(os.path.join(PAPERS, "burnt.png"))
    m.finish(leaf.outputs[0], .9, 0, m.bump(m.math("ADD", m.noise(3), m.math("MULTIPLY", m.noise(60, 3), .15)), .3, .05), .2, Alpha=leaf.outputs["Alpha"])
    size, at = 1.46, Vector((5.23, -4.66, .012))

    def height(x, y):
        towards = (x + y) / size
        folds = .045 * np.exp(-np.abs(x) / .20) + .040 * np.clip(np.abs(y - .04) / .7, 0, 1)
        return .20 * np.clip(towards + .22, 0, 1) ** 2 + .010 * np.sin(x * 5 + 1) * np.sin(y * 4) + .012 + folds

    return sheet("burnt", size, size, m.material, at, 5, height, 90, 90, thick=.006)


def make_compass(m):
    compass = group("compass", (-2.68, .72, .08), 13, "controls")
    lathe("case", [(0, 0), (.74, 0), (.80, .05), (.82, .16), (.80, .25), (.74, .28), (.70, .27), (.68, .20), (.68, .17)],
          m["brass"], parent=compass)
    paper_, ink, red = plain("dial paper", (.74, .64, .43), .55, 0, .45, 3.2, .1), m["black"], plain("dial red", (.52, .035, .02), .5, 0, .2)
    lathe("dial", [(0, .165), (.69, .165)], paper_, parent=compass, smooth=False)
    # The scale at the rim, a tick for every five degrees, and numbers between the letters.
    def ticks(count, inner, outer, wide, skip=0):
        places_ = [(((inner + outer) / 2 * math.cos(a), (inner + outer) / 2 * math.sin(a), .1665), (0, 0, a))
                   for a in (2 * math.pi * i / count for i in range(count) if not skip or i % skip)]
        many("ticks", brick(outer - inner, wide, .004), places_, ink, compass)

    ticks(72, .645, .680, .007, 6)
    ticks(12, .610, .680, .016)
    for reach in (.688, .600):
        lathe("circle", [(reach - .005, .1655), (reach - .004, .1675), (reach + .003, .1675), (reach + .004, .1655)], ink, parent=compass)
    for number in range(30, 360, 30):
        if number % 90:
            a = math.radians(90 - number)
            letters(str(number), .070, ink, compass, (.548 * math.cos(a), .548 * math.sin(a), .1665), (0, 0, a - math.pi / 2), .001)
    # The rose: each point has a dark half and a light one.
    for size, first, z in ((.27, math.pi / 4, .1665), (.375, 0, .1685)):
        for i in range(4):
            a = first + i * math.pi / 2
            tip = (size * math.cos(a), size * math.sin(a), z)
            for side, material in ((1, red if size > .3 else ink), (-1, m["cream"])):
                b = a + side * math.pi / 4
                mesh("point", [(0, 0, z), tip, (.085 * math.cos(b), .085 * math.sin(b), z)], [(0, 1, 2, 2)] if side > 0 else [(0, 2, 1, 1)], material, False, parent=compass)
            edge = [tip, (.085 * math.cos(a - math.pi / 4), .085 * math.sin(a - math.pi / 4), z), (0, 0, z)]
            for start, end in zip(edge, edge[1:]):
                tube([start, end], .0035, ink, compass)
    for reach in (.215, .235):
        lathe("circle", [(reach - .004, .1655), (reach - .003, .1672), (reach + .003, .1672), (reach + .004, .1655)], ink, parent=compass)
    for name, degrees in (("N", 90), ("E", 0), ("S", -90), ("W", 180)):
        a = math.radians(degrees)
        letters(name, .20, red if name == "N" else ink, compass, (.485 * math.cos(a), .485 * math.sin(a), .168), (0, 0, a - math.pi / 2))
    for side, material in ((1, m["red"]), (-1, m["steel"])):
        points = [(0, .062, .212), (0, -.062, .212), (side * .43, 0, .206), (0, 0, .240)]
        needle = mesh("needle", points, [(0, 3, 2, 2), (3, 1, 2, 2)], material, False, parent=compass)
        needle.rotation_euler = (0, 0, math.radians(104))
    lathe("pin", [(0, .262), (.028, .257), (.040, .240), (.062, .236), (.066, .228), (.050, .17)], m["brass"], parent=compass)
    lathe("jewel", [(0, .268), (.014, .264), (.020, .256)], red, 16, compass)
    lathe("glass", [(0, .262), (.4, .262), (.69, .25)], m["glass"], parent=compass)
    # The lid hangs on the case by its rim and is open so far that its inside faces the player.
    open_, hinge = math.radians(44), Vector((0, .885, .215))
    lid = {"parent": compass, "at": hinge - Euler((open_, 0, 0)).to_matrix() @ Vector((0, -.845, .13)), "turned": (open_, 0, 0)}
    lathe("lid", [(0, .0), (.45, .0), (.70, .015), (.79, .06), (.82, .13), (.80, .15), (.77, .15), (.745, .09), (.70, .06), (.4, .045), (0, .045)],
          m["brass"], **lid)
    for reach in (.62, .54):
        lathe("groove", [(reach - .012, .045), (reach - .008, .062), (reach + .008, .062), (reach + .012, .045)], m["brass"], **lid)
    # A rose engraved in the lid: eight points, each folded along its middle.
    rose = [(0, 0, .064)]
    for i in range(16):
        reach = .10 if i % 2 else .46 if i % 4 == 0 else .30
        rose.append((reach * math.cos(i * math.pi / 8), reach * math.sin(i * math.pi / 8), .050))
    star = mesh("rose", rose, [(0, i + 1, (i + 1) % 16 + 1, (i + 1) % 16 + 1) for i in range(16)], m["brass"], False, parent=compass)
    star.location, star.rotation_euler = lid["at"], lid["turned"]
    many("knurls", brick(.018, .030, .085), [((.822 * math.cos(a), .822 * math.sin(a), .15), (0, 0, a))
                                             for a in np.linspace(0, 2 * math.pi, 72, endpoint=False)], m["brass"], compass)
    rod((0, -.80, .14), (0, -.92, .14), [(0, 0), (.055, 0), (.075, .15), (.075, .85), (.05, 1), (0, 1)], m["brass"], compass)
    for start, end in ((-.24, -.085), (-.075, .075), (.085, .24)):
        rod((start, hinge.y, hinge.z), (end, hinge.y, hinge.z), [(0, 0), (.042, 0), (.050, .08), (.050, .92), (.042, 1), (0, 1)], m["brass"], compass, 16)
    box("leaf", (.46, .10, .035), (0, .83, .205), m["brass"], compass, .01, 2)
    leaf = box("leaf", (.13, .10, .035), (0, 0, 0), m["brass"], compass, .01, 2)
    leaf.location, leaf.rotation_euler = hinge + Vector((0, .05 * math.cos(open_), .05 * math.sin(open_))), (open_, 0, 0)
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
        many("grip", brick(.022, .16, .022), [((x + .152 * math.cos(a), -.75, .56 + .152 * math.sin(a)), (0, -a, 0))
                                              for a in np.linspace(0, 2 * math.pi, 18, endpoint=False)], m["bakelite"], radio)
        box("mark", (.018, .012, .075), (x + .03, -.853, .625), m["cream"], radio, 0, turned=(0, math.radians(25), 0))
    for size, at in (((1.50, .05, .035), (-.60, -.675, 1.675)), ((1.50, .05, .035), (-.60, -.675, .365)),
                     ((.035, .05, 1.34), (-1.335, -.675, 1.02)), ((.035, .05, 1.34), (.135, -.675, 1.02))):
        box("trim", size, at, m["brass"], radio, .008, 2)
    screws = [(x, z) for x in (-1.36, 1.36) for z in (.245, 1.755)]
    many("screws", dome(.036, .5), [((x, -.65, z), STAND) for x, z in screws], m["brass"], radio)
    many("slots", brick(.05, .012, .009), [((x, -.669, z), (0, i * .7 + .3, 0)) for i, (x, z) in enumerate(screws)], m["black"], radio)
    lathe("band", [(.27, 0), (.275, .004), (.285, .004), (.29, 0)], m["black"], parent=radio, at=(.74, -.668, 1.30), turned=STAND)
    for number, degrees in (("160", -8), ("120", 40), ("90", 90), ("70", 140), ("55", 188)):
        a = math.radians(degrees)
        letters(number, .075, m["black"], radio, (.74 + .205 * math.cos(a), -.674, 1.30 + .185 * math.sin(a)), STAND, .001)
    box("plate", (.52, .02, .10), (.74, -.655, .335), m["brass"], radio, .012, 2)
    letters("EXPEDITION", .065, m["black"], radio, (.74, -.667, .335), STAND, .001)
    lathe("socket", [(.07, 0), (.07, .05), (.04, .07), (.03, .16), (0, .16)], m["brass"], 20, radio, (1.25, .35, 1.93))
    tube([(1.25, .35, 1.9), (1.45, .55, 3.2), (1.62, .72, 4.6)], .018, m["steel"], radio)


def standing(outlines, thick, material, parent, at, bevel=.006):
    """plate() put up, its front towards the player."""
    thing = plate(outlines, thick, material, parent, at, 0, bevel)
    thing.rotation_euler = STAND
    return thing


def spot(parent, at, turned=(0, 0, 0)):
    """A place of its own on a thing, to build on with z pointing away from it."""
    empty = link(bpy.data.objects.new("spot", None), parent)
    empty.location, empty.rotation_euler = at, turned
    return empty


def circle(radius, count=64, deep=0.0):
    """An outline for plate(); with `deep` it has teeth to hold on to, two points for each and two for each gap."""
    return [((radius - deep * (i % 4 > 1)) * math.cos(a), (radius - deep * (i % 4 > 1)) * math.sin(a))
            for i, a in enumerate(np.linspace(0, 2 * math.pi, count, endpoint=False))]


def corners(x0, x1, y0, y1, radius, steps=6):
    turns = np.radians(np.linspace(0, 90, steps + 1))
    return [(x + radius * math.cos(a + first), y + radius * math.sin(a + first))
            for x, y, first in ((x1 - radius, y1 - radius, 0), (x0 + radius, y1 - radius, math.pi / 2),
                                (x0 + radius, y0 + radius, math.pi), (x1 - radius, y0 + radius, 1.5 * math.pi)) for a in turns]


def turned_to(x, z):
    """The angles of a thing whose own x and z point there."""
    x, z = Vector(x).normalized(), Vector(z)
    z = (z - x * z.dot(x)).normalized()
    return tuple(Matrix((x, z.cross(x), z)).transposed().to_euler())


def grip(parent, at, radius, high, material, turned=(0, 0, 0), teeth=30):
    """A wheel to turn with two fingers."""
    wheel = spot(parent, at, turned)
    plate([circle(radius, teeth * 4, radius * .07)], high * .72, material, wheel, (0, 0, high * .5), 0, .004)
    lathe("cap", [(0, high), (radius * .80, high), (radius * .90, high * .93), (radius * .90, high * .8)], material, 48, wheel)
    lathe("foot", [(radius * .84, 0), (radius * .84, high * .2)], material, 48, wheel)
    return wheel


def ticks(parent, count, radius, z, size, material, first=0.0, last=2 * math.pi):
    turns = np.linspace(first, last, count, endpoint=last - first < 6)
    many("ticks", brick(*size), [((radius * math.cos(a), radius * math.sin(a), z), (0, 0, a)) for a in turns], material, parent)


class Strap:
    """Something flat along a line through a few points: it hangs edge on where the line is steep and lies on its side where
    it is level."""

    def __init__(self, points, hangs=(0, 1, 0), steps=24):
        p = np.array(points, float)
        p = np.vstack([2 * p[0] - p[1], p, 2 * p[-1] - p[-2]])
        t = np.linspace(0, 1, steps, endpoint=False)[:, None]
        at = [.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3)
              for a, b, c, d in zip(p, p[1:], p[2:], p[3:])]
        at = np.vstack([*at, p[-2]])
        gone = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(at, axis=0), axis=1))])
        self.length = gone[-1]
        self.gone = np.linspace(0, self.length, max(60, int(self.length / .02)))
        self.at = np.stack([np.interp(self.gone, gone, at[:, i]) for i in range(3)], -1)
        for _ in range(6):
            self.at[1:-1] = (self.at[:-2] + 2 * self.at[1:-1] + self.at[2:]) / 4
        self.along = self.unit(np.gradient(self.at, axis=0))
        level = np.stack([self.along[:, 1], -self.along[:, 0], 0 * self.gone], -1)
        across = level + (1 - np.linalg.norm(level, axis=1, keepdims=True)) * np.array(hangs, float)
        across = self.unit(across - self.along * (across * self.along).sum(1, keepdims=True))
        for _ in range(25):
            across[1:-1] = (across[:-2] + 2 * across[1:-1] + across[2:]) / 4
        self.across = self.unit(across - self.along * (across * self.along).sum(1, keepdims=True))
        self.up = np.cross(self.across, self.along)

    @staticmethod
    def unit(rows):
        return rows / np.linalg.norm(rows, axis=1, keepdims=True)

    def place(self, gone, aside=0.0, lift=0.0):
        """A point on it and the angles of what lies there with its x along it."""
        def value(rows):
            return np.array([np.interp(gone, self.gone, rows[:, i]) for i in range(3)])

        along, across, up = value(self.along), value(self.across), value(self.up)
        return tuple(value(self.at) + across * aside + up * lift), turned_to(along, up)

    def band(self, wide, thick, material, parent, first=0.0, last=None, lift=0.0, point=0.0):
        """The strap itself between two places, `point` being how long its end takes to come to a tip."""
        last = self.length if last is None else last
        use = (self.gone >= first) & (self.gone <= last)
        at, across, up, gone = self.at[use], self.across[use], self.up[use], self.gone[use]
        half = np.full(len(at), wide / 2)
        if point:
            half *= np.sqrt(np.clip((last - gone) / point, .02, 1))
        soft = thick * .35
        edge = [(-1, soft, -.5), (-1, 0, -.15), (-1, 0, .15), (-1, soft, .5), (1, soft, .5), (1, 0, .15), (1, 0, -.15), (1, soft, -.5)]
        rows = np.stack([at + across * (side * (half - less))[:, None] + up * (lift + thick * high) for side, less, high in edge], 1)
        mesh("strap", rows.reshape(-1, 3), grid(8, len(at), True), material, parent=parent)
        for end in (0, len(at) - 1):
            many("end", ([tuple(point_) for point_ in rows[end]], [(0, 1, 2, 3), (0, 3, 4, 7), (7, 4, 5, 6)]), [((0, 0, 0), (0, 0, 0))], material, parent)

    def sewn(self, aside, material, parent, first, last, lift, step=.075, size=(.045, .011, .008)):
        many("stitches", brick(*size), [self.place(s, aside, lift) for s in np.arange(first, last, step)], material, parent)


def make_leather_case(m, camera, long, deep, lens):
    """The lower half of a leather case, cut out around the lens (its place along the camera, its height, its radius)."""
    count, straight, round_ = 420, 2 * (long - deep), math.pi * deep
    gone = np.linspace(0, 2 * (straight + round_), count, endpoint=False)
    x, y, out = np.empty(count), np.empty(count), np.empty((count, 2))
    for i, s in enumerate(gone):
        side = -1 if s < straight + round_ else 1
        s %= straight + round_
        if s < straight:
            x[i], y[i], out[i] = (deep - long + s) * -side, side * deep, (0, side)
        else:
            a = (s - straight) / deep - math.pi / 2
            out[i] = (math.cos(a) * -side, math.sin(a) * -side)
            x[i], y[i] = (long - deep) * -side + deep * out[i][0], deep * out[i][1]
    away, high = np.abs(x - lens[0]), np.full(count, .52)
    cut = (y < 0) & (away < lens[2])
    high[cut] = np.minimum(high[cut], lens[1] - np.sqrt(lens[2] ** 2 - away[cut] ** 2))
    for _ in range(14):
        high = (np.roll(high, 1) + 2 * high + np.roll(high, -1)) / 4

    def row(off, z):
        return np.stack([x + out[:, 0] * off, y + out[:, 1] * off, z], -1)

    rows = [row(.010, 0 * x), row(.045, 0 * x + .012), row(.066, 0 * x + .05), *[row(.070, .05 + (high - .08) * t) for t in (.25, .5, .75, 1)],
            row(.066, high - .010), row(.050, high), row(.024, high), row(.010, high - .012), row(.006, high - .10)]
    mesh("case", np.concatenate(rows), grid(count, len(rows), True), m["saddle"], parent=camera)
    # Two rows of thread below the edge, and one around the foot.
    for off, z in ((.074, high - .050), (.074, high - .085), (.073, 0 * x + .075)):
        line = row(off, z)
        ahead = np.roll(line, -1, 0) - line
        many("thread", brick(.040, .011, .010), [(tuple(line[i]), turned_to(ahead[i], (*out[i], 0))) for i in range(0, count, 5)], m["thread"], camera)
    rim = row(.037, high + .004)[::4]
    tube([tuple(at) for at in rim], .017, m["dark leather"], camera, True)
    for side in (-1, 1):
        stud = spot(camera, (side * .93, -deep - .070, .34), STAND)
        lathe("stud", [(0, .034), (.030, .030), (.044, .016), (.048, .008), (.062, .006), (.066, 0)], m["brass"], 28, stud)
    letters("T.F.E.", .105, m["dark leather"], camera, (.60, -deep - .0705, .235), STAND, .0012)


def make_lens(m, camera, at):
    lens = spot(camera, at, STAND)
    lathe("mount", [(.405, -.02), (.405, .030), (.392, .046), (.33, .050)], m["chrome"], 80, lens)
    many("screws", dome(.019, .5), [((.368 * math.cos(a), .368 * math.sin(a), .046), (0, 0, 0))
                                    for a in np.linspace(.45, 2 * math.pi + .45, 6, endpoint=False)], m["steel"], lens)
    plate([circle(.345, 4 * 52, .015)], .085, m["chrome"], lens, (0, 0, .100), 0, .005)
    # The ring with the distances, to be read from above.
    lathe("distances", [(.33, .145), (.334, .150), (.318, .262), (.310, .268), (.27, .270)], m["ink"], 80, lens)
    for number, degrees in (("1", 152), ("1.5", 128), ("2", 106), ("3", 86), ("5", 66), ("10", 44), ("20", 22)):
        a = math.radians(degrees)
        away = Vector((math.cos(a), math.sin(a), .14))
        letters(number, .078, m["cream"], lens, (.330 * math.cos(a), .330 * math.sin(a), .200), turned_to((math.sin(a), -math.cos(a), 0), away), .001)
    lathe("line", [(.302, .262), (.308, .272), (.306, .290), (.290, .296)], m["brass"], 80, lens)
    lathe("neck", [(.262, .27), (.262, .37)], m["chrome"], 80, lens)
    ticks(lens, 26, .263, .325, (.006, .008, .050), m["ink"], .15, 2.99)
    plate([circle(.292, 4 * 60, .010), circle(.24)], .062, m["chrome"], lens, (0, 0, .400), 0, .005)
    lathe("front", [(.272, .43), (.280, .445), (.280, .520), (.268, .536), (.250, .538)], m["chrome"], 80, lens)
    lathe("inside", [(.252, .539), (.240, .536), (.232, .505), (.224, .505), (.216, .475), (.208, .475), (.200, .445), (.190, .440)], m["ink"], 80, lens, smooth=False)
    lathe("holder", [(.196, .436), (.188, .452), (.176, .452), (.170, .440)], m["steel"], 80, lens)
    # Curved so far that the lamp above the table is seen in it.
    bend = np.radians(np.linspace(0, 58, 14))
    lathe("glass", [(.202 * math.sin(a), .345 + .202 * math.cos(a) - .010) for a in bend], m["lens"], 80, lens)
    # The knob to set the distance with, which stops at the far end.
    box("arm", (.05, .15, .030), (-.285, -.285, .100), m["chrome"], lens, .010, 3, turned=(0, 0, -.785))
    grip(lens, (-.345, -.345, .085), .050, .075, m["brass"], teeth=14)
    return lens


def make_film(m, camera):
    """A roll of film in its can, the end of it lying out."""
    base = plain("film", (.075, .034, .014), .24, 0, .3, 5, .05)
    frame = plain("frame", (.21, .105, .040), .30, 0, .75, 9, .05)
    turn = math.radians(118)
    towards = Vector((-math.sin(turn), math.cos(turn), 0))
    can = Vector((.99, -.58, .118))
    roll = spot(camera, can, (0, math.pi / 2, turn))
    lathe("can", [(0, -.222), (.132, -.222), (.146, -.212), (.146, -.182), (.132, -.176), (.132, .176), (.146, .182), (.146, .212), (.132, .222), (.058, .222),
                  (.058, .275), (.046, .282), (.040, .250), (0, .250)], m["brass"], 48, roll)
    lathe("label", [(.1335, -.120), (.1345, -.118), (.1345, .118), (.1335, .120)], m["wine"], 48, roll)
    for z in (-.088, .088):
        lathe("line", [(.1348, z - .010), (.1354, z - .008), (.1354, z + .008), (.1348, z + .010)], m["cream"], 48, roll)
    start = can + Vector((0, 0, .01))
    ways = [(0, 0), (.16, -.066), (.34, -.084), (.52, -.076), (.68, -.030), (.80, .050)]
    strip = Strap([start + towards * (.08 + far) + Vector((0, 0, high)) for far, high in ways], tuple(Vector((0, 0, 1)).cross(towards)))
    strip.band(.34, .006, base, camera)
    for side in (-1, 1):
        many("holes", brick(.022, .030, .003), [strip.place(s, side * .142, .0035) for s in np.arange(.05, strip.length - .02, .046)], m["cream"], camera)
    many("frames", brick(.165, .215, .003), [strip.place(s, 0, .0035) for s in np.arange(.14, strip.length - .10, .190)], frame, camera)


def make_strap(m, camera):
    """One strap from ring to ring: it falls down on both sides and lies in a bow in front."""
    strap = Strap([(-1.318, 0, .80), (-1.338, -.01, .60), (-1.375, -.05, .36), (-1.43, -.17, .14), (-1.46, -.38, .03), (-1.42, -.66, .02), (-1.20, -.92, .02),
                   (-.82, -1.075, .02), (-.28, -1.125, .035), (.32, -1.125, .055), (.86, -1.06, .025), (1.24, -.88, .02), (1.435, -.58, .02), (1.45, -.28, .06),
                   (1.40, -.09, .28), (1.348, -.015, .58), (1.318, 0, .80)])
    wide, thick = .168, .030
    strap.band(wide, thick, m["saddle"], camera)
    for side in (-1, 1):
        strap.sewn(side * .064, m["thread"], camera, .16, strap.length - .14, thick / 2 + .001)
        strap.sewn(side * .064, m["thread"], camera, .16, .95, -thick / 2 - .001)
        strap.sewn(side * .064, m["thread"], camera, strap.length - .95, strap.length - .14, -thick / 2 - .001)
    # Where the buckle is, the end with the holes comes out of it on top and goes through a loop.
    buckle = float(strap.gone[np.argmin(np.abs(strap.at[:, 0] + .66) + (strap.at[:, 1] > -.6))])
    tail = buckle + .74
    strap.band(wide * .94, thick, m["saddle"], camera, buckle - .02, tail, thick + .002, .10)
    for side in (-1, 1):
        strap.sewn(side * .060, m["thread"], camera, buckle + .10, tail - .12, thick * 1.5 + .003)
    many("holes", dome(.015, .2), [strap.place(buckle + .30 + i * .095, 0, thick * 1.5 + .002) for i in range(4)], m["ink"], camera)
    at, angles = strap.place(buckle, 0, thick * 1.5 + .010)
    frame = spot(camera, at, angles)
    plate([corners(-.105, .085, -.125, .125, .035), corners(-.070, .050, -.092, .092, .018)], .030, m["brass"], frame, (0, 0, 0), 0, .008)
    rod((-.088, 0, .014), (.078, 0, .024), [(0, 0), (.013, 0), (.011, .8), (.008, 1), (0, 1)], m["brass"], frame, 12)
    lathe("hinge", [(.019, -.022), (.019, .022)], m["brass"], 16, frame, (-.088, 0, .010), turned=STAND)
    for s in (.17, .60):
        at, angles = strap.place(buckle + s, 0, thick * .5)
        loop = spot(camera, at, angles)
        box("loop", (.060, wide + .030, thick * 2 + .034), (0, 0, 0), m["dark leather"], loop, .012, 3)
    # Folded around a ring at both ends and riveted.
    for side in (-1, 1):
        first = 0 if side < 0 else strap.length
        for s, lift in ((.055, .020), (.055, -.020)):
            at, angles = strap.place(abs(first - s), 0, lift)
            box("fold", (.150, wide, .020), (0, 0, 0), m["saddle"], spot(camera, at, angles), .008, 2)
        at, angles = strap.place(abs(first - .085), 0, 0)
        rivet = spot(camera, at, angles)
        many("rivet", dome(.028, .55), [((0, 0, z), (turn, 0, 0)) for z, turn in ((.030, 0), (-.030, math.pi))], m["brass"], rivet)
        x = side * 1.300
        tube([(x + side * .012, y, z) for y, z in ((-.095, .80), (-.095, .90), (-.035, .950), (.035, .950), (.095, .90), (.095, .80))], .013, m["steel"], camera, True)
        lathe("eye", [(.056, -.014), (.060, 0), (.056, .014), (.030, .014), (.026, 0), (.030, -.014), (.056, -.014)], m["chrome"], 28, camera,
              (side * 1.262, 0, .955), turned=STAND)
        box("root", (.10, .075, .085), (side * 1.205, 0, .955), m["chrome"], camera, .018, 3)


def make_camera(m):
    """A small camera for film, as reporters had it in the thirties, half in its case."""
    camera = group("camera", (4.74, 1.37, .03), -14, "picture")
    camera.scale = (1.03,) * 3
    long, deep, lens = 1.17, .30, (-.08, .70, .455)
    make_leather_case(m, camera, long, deep, lens)
    plate([rounded(-long + .008, long - .008, deep - .008)], 1.00, m["pebbled"], camera, (0, 0, .55), 0, .008)
    plate([rounded(-long + .006, long - .006, deep - .006)], .020, m["ink"], camera, (0, 0, 1.048), 0, .002)
    plate([rounded(-long + .014, long - .014, deep - .014)], .150, m["chrome"], camera, (0, 0, 1.130), 0, .022)

    # The housing with the eyes: two to measure the distance, one to look through.
    face, top = -.232, 1.465
    plate([corners(-.80, .52, -.212, .222, .085)], .275, m["chrome"], camera, (0, 0, 1.327), 0, .022)
    for x in (-.655, .375):
        eye = spot(camera, (x, face, 1.340), STAND)
        lathe("eye", [(.058, -.002), (.064, .024), (.086, .024), (.094, .012), (.096, -.01)], m["steel"], 40, eye)
        lathe("pane", [(0, .008), (.062, .006)], m["lens"], 32, eye)
    standing([corners(-.425, -.125, 1.245, 1.435, .025), corners(-.395, -.155, 1.275, 1.405, .012)], .034, m["steel"], camera, (0, face, 0), .006)
    box("pane", (.25, .012, .14), (-.275, face - .002, 1.340), m["lens"], camera, 0)
    many("screws", dome(.016, .4), [((x, face - .001, 1.255), STAND) for x in (-.76, -.50, .20, .48)], m["steel"], camera)
    shoe = spot(camera, (-.46, .005, top))
    box("floor", (.27, .26, .014), (0, 0, .006), m["steel"], shoe, .004, 2)
    for y in (-.112, .112):
        box("wall", (.27, .022, .050), (0, y * 1.06, .025), m["chrome"], shoe, .006, 2)
        box("rail", (.27, .058, .014), (0, y * .92, .050), m["chrome"], shoe, .005, 2)
    many("screws", dome(.017, .4), [((x, 0, .013), (0, 0, 0)) for x in (-.075, .075)], m["chrome"], shoe)
    letters("EXPEDITION", .118, m["ink"], camera, (.115, .055, top + .0005), deep=.0012)
    letters("T.F.E.", .070, m["ink"], camera, (.115, -.085, top + .0005), deep=.0012)

    # On the left the wheel that winds the film back, on the right the one that moves it on, with its counter.
    back = grip(camera, (-1.0, 0, 1.205), .158, .215, m["chrome"], teeth=28)
    box("slot", (.19, .022, .008), (0, 0, .214), m["ink"], back, 0, turned=(0, 0, .35))
    lathe("collar", [(.185, 0), (.185, .018), (.17, .028), (.12, .028)], m["steel"], 48, back)
    wind = grip(camera, (.965, 0, 1.205), .188, .185, m["chrome"], teeth=36)
    lathe("counter", [(.095, .1865), (.158, .1865)], m["ink"], 48, wind)
    ticks(wind, 20, .137, .188, (.032, .007, .003), m["cream"])
    lathe("hub", [(0, .200), (.060, .200), (.074, .192), (.076, .184)], m["chrome"], 40, wind)
    box("hand", (.018, .018, .004), (-.045, -.075, .189), m["wine"], wind, 0)
    lathe("collar", [(.212, 0), (.212, .018), (.198, .028), (.14, .028)], m["steel"], 48, wind)
    speed = spot(camera, (.660, .055, 1.205))
    lathe("dial", [(0, .215), (.066, .215), (.082, .200), (.084, .125), (.132, .118), (.140, .105), (.140, .030), (.155, .020), (.155, 0)], m["chrome"], 48, speed)
    plate([circle(.088, 4 * 22, .008)], .055, m["chrome"], speed, (0, 0, .170), 0, .004)
    ticks(speed, 14, .110, .1225, (.030, .009, .003), m["ink"])
    lathe("release", [(0, .118), (.030, .112), (.044, .118), (.052, .100), (.052, .034), (.078, .022), (.080, 0)], m["steel"], 32, camera, (.700, -.175, 1.205))
    lathe("bed", [(0, .104), (.030, .104)], m["ink"], 24, camera, (.700, -.175, 1.216))

    # Below them on the front: the slow times and the lever for winding back.
    slow = spot(camera, (.640, -deep, .870), STAND)
    lathe("slow", [(0, .060), (.088, .060), (.104, .046), (.108, .012), (.126, .008), (.130, -.01)], m["chrome"], 48, slow)
    ticks(slow, 9, .066, .0605, (.032, .009, .003), m["ink"])
    lathe("middle", [(0, .070), (.018, .068), (.024, .060)], m["steel"], 20, slow)
    lever = spot(camera, (.905, -deep, .900), STAND)
    lathe("pin", [(0, .050), (.034, .046), (.044, .030), (.044, -.01)], m["chrome"], 28, lever)
    standing([[(-.030, .02), (.030, .02), (.022, -.150), (.034, -.185), (0, -.205), (-.034, -.185), (-.022, -.150)]], .018, m["chrome"], camera,
             (.905, -deep - .028, .900), .005)

    make_lens(m, camera, (lens[0], -deep + .004, lens[1]))
    make_film(m, camera)
    make_strap(m, camera)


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
    for z, reach in ((.115, .822), (.385, .806)):
        ring(0, 0, z, reach, .013, m["red"], lantern, 24)
    lathe("filler", [(0, .15), (.10, .15), (.125, .13), (.125, .04), (.15, .03), (.15, 0)], m["brass"], 24, lantern,
          (.44, -.42, .56), turned=(.18, .18, 0))
    tube([(.44, -.42, .72), (.58, -.34, .74), (.70, -.20, .62), (.68, -.04, .56)], .012, m["steel"], lantern)
    rod((.14, -.10, .86), (.56, -.40, .86), [(0, 0), (.018, 0), (.018, .86), (.085, .87), (.085, .97), (.06, 1), (0, 1)], m["brass"], lantern)
    many("vents", brick(.055, .03, .085), [((.325 * math.cos(a), .325 * math.sin(a), 2.31), (0, 0, a + math.pi / 2))
                                            for a in np.linspace(0, 2 * math.pi, 14, endpoint=False)], m["black"], lantern)
    many("rivets", dome(.035, .6), [((x * .885, -.055, z), STAND) for x in (-1, 1) for z in (.62, 1.95)], m["brass"], lantern)
    box("plate", (.40, .03, .17), (0, -.812, .25), m["brass"], lantern, .02, 2)
    letters("T.F.E.", .11, m["black"], lantern, (0, -.829, .25), STAND, .001)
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


def plate(outlines, thick, material, parent, at=(0, 0, 0), degrees=0, bevel=.006):
    """A flat piece cut along the first outline, the others being holes in it."""
    curve = bpy.data.curves.new("plate", "CURVE")
    curve.dimensions, curve.fill_mode = "2D", "BOTH"
    curve.extrude, curve.bevel_depth, curve.bevel_resolution = thick / 2 - bevel, bevel, 2
    for outline in outlines:
        line = curve.splines.new("POLY")
        line.points.add(len(outline) - 1)
        for point, (x, y) in zip(line.points, outline):
            point.co = (x, y, 0, 1)
        line.use_cyclic_u = True
    curve.materials.append(material)
    thing = link(bpy.data.objects.new("plate", curve), parent)
    thing.location, thing.rotation_euler = at, (0, 0, math.radians(degrees))
    return thing


def rounded(x0, x1, half, left=True, right=True, steps=14):
    """The outline of a knife's handle between two places, round at the ends that are its own."""
    def end(x, side):
        turn = np.linspace(-math.pi / 2, math.pi / 2, steps) * side
        return [(x + side * half * math.cos(a), half * math.sin(a)) for a in turn]

    return [*(end(x1 - half, 1) if right else [(x1, -half), (x1, half)]), *(end(x0 + half, -1) if left else [(x0, half), (x0, -half)])]


def blade(back, edge, thick, material, parent, at, degrees, ground=.45):
    """A blade along x: `back` and `edge` are the heights of its spine and its cutting edge, which it is ground down to
    over the lower part of its width."""
    back, edge = np.array(back, float), np.array(edge, float)
    middle = np.stack([back[:, 0], back[:, 1] + (edge[:, 1] - back[:, 1]) * ground], -1)
    rows = [(back, .46), (middle, .5), (edge, .02), (edge, -.02), (middle, -.5), (back, -.46)]
    points = np.stack([np.column_stack([line, np.full(len(line), z * thick)]) for line, z in rows], 1)
    thing = mesh("blade", points.reshape(-1, 3), grid(len(rows), len(back), True), material, parent=parent)
    thing.location, thing.rotation_euler = at, (0, 0, math.radians(degrees))
    thing.modifiers.new("edges", "EDGE_SPLIT").split_angle = math.radians(12)
    return thing


def make_knife(m):
    """A pocket knife with its tools out. Each turns around a pin between two brass plates, in one of two layers."""
    knife = group("knife", (7.07, 1.58, .004), -19, "settings")
    knife.scale = (.95,) * 3
    # Duller than what else is of metal on the table: lying flat it would only mirror the dark.
    steel = plain("blade steel", (.76, .76, .73), .38, .42, .30, 9, .18)
    silver, brass = plain("nickel silver", (.66, .63, .55), .40, .42, .45, 8, .25), plain("dull brass", (.92, .62, .22), .42, .42, .35, 8, .2)
    horn = wood("horn", (.17, .060, .022), (.66, .30, .11), 2.6, 0, .30, .35)
    long, half, layers = .60, .150, (.108, .162)
    for z in (.034, .236):
        plate([rounded(-.36, .36, half, False, False)], .062, horn, knife, (0, 0, z), 0, .022)
        for side in (-1, 1):
            plate([rounded(*sorted((side * .365, side * long)), half, side < 0, side > 0)], .062, silver, knife, (0, 0, z), 0, .020)
    for z in (.072, .135, .198):
        plate([rounded(-long, long, half + .004)], .014, brass, knife, (0, 0, z), 0, .003)
    # The springs along the back, which keep the tools where they are.
    for z in layers:
        plate([[(-.55, -.148), (.55, -.148), (.55, -.085), (-.55, -.085)]], .040, steel, knife, (0, 0, z), 0, .004)
    pins = [(x, y, .266) for x, y in ((-.47, 0), (.47, 0), (-.27, -.07), (.27, -.07))]
    many("pins", dome(.026, .5), [(at, (0, 0, 0)) for at in pins], brass, knife)
    shield = [(.125 * math.cos(a), .058 * math.sin(a)) for a in np.linspace(0, 2 * math.pi, 41)[:-1]]
    plate([shield], .012, brass, knife, (0, .012, .268), 0, .003)
    letters("T.F.E.", .062, m["black"], knife, (0, .012, .2745), deep=.0008)

    # The large blade, with the nick for a fingernail.
    along = np.linspace(0, 1, 60)
    length, wide = .98, .165
    tip = -.012
    back = np.stack([-.06 + along * length, wide * .42 + (tip - wide * .42) * np.clip((along - .60) / .40, 0, 1) ** 2.1], -1)
    edge = np.stack([-.06 + along * length, -wide * .58 + (tip + wide * .58) * np.clip((along - .66) / .34, 0, 1) ** 2.4
                     + .05 * np.clip((.10 - along) / .10, 0, 1)], -1)
    edge[-1] = back[-1]
    blade(back, edge, .036, steel, knife, (.47, 0, layers[1]), 54)
    nick = [(.055 * math.cos(a), .011 * math.sin(a)) for a in np.linspace(0, math.pi, 12)]
    turn = math.radians(54)
    plate([nick], .002, m["black"], knife, (.47 + .44 * math.cos(turn) - .036 * math.sin(turn), .44 * math.sin(turn) + .036 * math.cos(turn), layers[1] + .0185), 54, .0005)

    # The saw, whose teeth are cut into its edge.
    along = np.linspace(0, 1, 65)
    teeth = np.where(np.arange(65) % 4 < 2, 0, .046) * (along > .16) * (along < .97)
    back = np.stack([-.05 + along * .84, .058 - .030 * along - .05 * np.clip((along - .94) / .06, 0, 1) ** 2], -1)
    edge = np.stack([-.05 + along * .84, -.075 + .020 * along + teeth], -1)
    blade(back, edge, .030, steel, knife, (-.47, 0, layers[0]), 80, .55)

    # Screwdriver, with the hook that opens bottles.
    driver = [(-.05, -.055), (.13, -.062), (.165, -.012), (.20, -.012), (.215, -.062), (.30, -.062), (.44, -.040), (.52, -.040), (.52, .040), (.44, .040),
              (.32, .062), (-.05, .060)]
    plate([driver], .036, steel, knife, (-.47, 0, layers[1]), 124, .005)

    # The corkscrew folds out of the middle of the back.
    down = -math.pi / 2
    turns = np.linspace(0, 1, 46)
    twist = [(.02 + .046 * min(1, 5 * s) * math.cos(9 * math.pi * s), -.24 - .38 * s, layers[0] + .046 * min(1, 5 * s) * math.sin(9 * math.pi * s)) for s in turns]
    tube([(.02, -.10, layers[0]), (.02, -.17, layers[0]), *twist], .0165, steel, knife)
    ring(-.50, -.195, layers[0], .060, .013, steel, knife, 14)
    return knife


def treasure():
    """The gold of the medal, with what little dirt stays in the recesses of a coin."""
    m = Material("treasure")
    clean = m.spread(m.n("Attribute", attribute_name="vein").outputs["Fac"], .12, .46)
    colour = m.mix(m.spread(m.noise(7, 6, .62), .38, .68, 0, .28), (1.0, .60, .16), (.80, .40, .08))
    return m.finish(m.mix(clean, (.20, .075, .012), colour), m.spread(clean, 0, 1, .45, .20), 1, m.bump(m.noise(60, 3), .06, .003))


def coin(side, radius, material, at, degrees, leans=None, lift=0.0):
    """Struck by hand: thin, not quite round, and not quite in the middle. `leans` is the way to what its edge lies on,
    `lift` how high that is."""
    picture = bpy.data.images.load(os.path.join(PAPERS, f"coin-{side}.png"), check_existing=True)
    picture.colorspace_settings.name = "Non-Color"
    pixels = np.empty(len(picture.pixels), "float32")
    picture.pixels.foreach_get(pixels)
    wide = picture.size[0]
    pixels = pixels.reshape(wide, wide, -1)
    own = np.random.default_rng(int(1000 * radius) + side)
    angle, share = np.linspace(0, 2 * np.pi, 360, endpoint=False), np.linspace(.004, 1, 110)
    edge = 1 + sum(own.uniform(.002, .009) * np.cos(k * angle + own.uniform(0, 6.3)) for k in (2, 3, 5, 7, 11))
    away = share[:, None] * edge[None]
    x, y = away * np.cos(angle), away * np.sin(angle)
    off = own.uniform(-.03, .03, 2)
    across, down = (((part + move) / 1.03 * .5 + .5).clip(0, 1) * (wide - 1) for part, move in ((x, off[0]), (y, off[1])))
    relief, clean = (pixels[down.round().astype(int), across.round().astype(int), channel] for channel in (0, 1))
    thick = .040 + .003 * np.cos(angle - 1)
    z = thick + .085 * radius * relief - .012 * np.clip((share[:, None] - .95) / .05, 0, 1) ** 2
    rings = [np.stack([x * radius, y * radius, z], -1), *(np.stack([x[-1] * radius * s, y[-1] * radius * s, h * thick], -1)[None] for s, h in ((1.008, .55), (.985, 0)))]
    shown = np.concatenate([clean, np.full((1, 360), .42), np.full((1, 360), .1)])
    thing = mesh("coin", np.concatenate(rings).reshape(-1, 3), grid(360, 112, True), material, vein=shown.ravel())
    thing.location = (*at, .002)
    if leans:
        # Turned around the edge on the other side, which stays on the table.
        way = Vector((*leans, 0)).normalized()
        lean = math.atan2(lift, 2 * radius)
        turn = Vector((-way.y, way.x, 0))
        thing.rotation_mode = "QUATERNION"
        thing.rotation_quaternion = Quaternion(turn, -lean) @ Euler((0, 0, math.radians(degrees))).to_quaternion()
        thing.location.z += radius * math.sin(lean)
    else:
        thing.rotation_euler.z = math.radians(degrees)
    return thing


def make_coins():
    """After all lamps: the lantern is too far away to be mirrored in the coins, so they get lights that fall on nothing
    else, low ones, in which only the edges of the relief flash as those of the medal do. The moon would tint them green."""
    gold, coins, others = treasure(), bpy.data.collections.new("coins"), bpy.data.collections.new("not the coins")
    for thing in (coin(0, .205, gold, (2.50, -4.97), 24), coin(1, .235, gold, (2.86, -4.80), -30, (-1, -.5), .050),
                  coin(1, .195, gold, (3.40, -5.03), 100), coin(0, .180, gold, (3.18, -4.63), -60, (-.9, -.42), .048),
                  coin(0, .205, gold, (3.72, -4.80), 12)):
        coins.objects.link(thing)
        others.objects.link(thing)
    for entry in others.collection_objects:
        entry.light_linking.link_state = "EXCLUDE"
    for moon in [thing for thing, name, _ in lamps if name == "moon" and thing.data.type == "AREA"]:
        moon.light_linking.receiver_collection = others
    for at, power, size in (((.9, -3.3, 1.5), 42, .4), ((5.2, -3.0, 1.5), 34, .4), ((2.4, -7.6, 1.6), 7, .4), ((3.4, -1.0, 4.4), .7, .9)):
        lamp("AREA", at, (1.0, .72, .40), power, size, (3.05, -4.85, 0), "lamp").light_linking.receiver_collection = coins


def make_small_things(m):
    tools = group("tools", (5.75, 3.95, 0), -12, "tools")
    box("chest", (2.7, 1.45, 1.15), (0, 0, .6), m["green"], tools, .06)
    box("lid", (2.76, 1.5, .26), (0, 0, 1.24), m["green"], tools, .07)
    tube([(-.5, -.1, 1.38), (-.45, -.1, 1.62), (.45, -.1, 1.62), (.5, -.1, 1.38)], .05, m["steel"], tools)
    for x in (-.85, .85):
        box("latch", (.24, .07, .46), (x, -.76, 1.08), m["steel"], tools, .02)
    guards = [(x * 1.30, y, z) for x in (-1, 1) for y in (-.70, .70) for z in (.12, 1.28)]
    for at in guards:
        box("guard", (.20, .16, .22), at, m["steel"], tools, .03, 2)
    many("rivets", dome(.028, .6), [((x, -.752, 1.24), STAND) for x in np.linspace(-1.05, 1.05, 9)]
         + [((x, y, 1.372), (0, 0, 0)) for x in np.linspace(-1.05, 1.05, 9) for y in (-.62, .62)], m["steel"], tools)
    for x in (-.5, .5):
        box("bracket", (.16, .22, .05), (x, -.1, 1.385), m["steel"], tools, .015, 2)
    letters("T.F.E.", .30, m["cream"], tools, (0, .18, 1.374), (0, 0, 0), .001)
    lathe("face", [(0, .06), (.10, .06), (.125, .03), (.125, 0), (.10, -.02)], m["steel"], 24, tools, (-2.27, -.9, .14), turned=(0, -math.pi / 2, 0))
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
    dark = plain("dark enamel", (.012, .016, .035), .3, 0, .3, 20, .1)
    ring(0, 0, 1.055, .578, .030, dark, mug, 24)
    for degrees, z, size in ((-62, .93, .050), (-68, .86, .026), (-112, .30, .036), (-24, .12, .045)):
        a = math.radians(degrees)
        chip = lathe("chip", [(0, .012), (size * .7, .011), (size, 0)], dark, 9, mug, (.575 * math.cos(a), .575 * math.sin(a), z),
                     turned=(0, math.pi / 2, a))
        chip.scale = (1.5, 1, 1)
    coffee = plain("coffee", (.05, .02, .008), .08, 0, .1)
    lathe("coffee", [(0, .80), (.54, .80)], coffee, parent=mug)
    tube([(.56, 0, .85), (.92, 0, .80), (.95, 0, .40), (.57, 0, .28)], .06, coffee, mug)

    rope = plain("rope", (.42, .30, .16), .9, 0, .5, 40, .8)
    turn = np.linspace(0, 4 * 2 * np.pi, 1400)
    coil = np.stack([-7.6 + (.95 - .012 * turn / 2) * np.cos(turn), -1.9 + (.80 - .010 * turn / 2) * np.sin(turn), .10 + .145 * turn / (2 * np.pi)], -1)
    twisted(coil, .105, rope, 62)

    pencil = group("pencil", (-1.6, -4.75, .06), -6)
    lying = (0, math.pi / 2, 0)
    lathe("shaft", [(.060, 0), (.060, 1.85)], plain("pencil", (.62, .12, .02), .45, 0, .3), 6, pencil, (-1.0, 0, 0), False, lying)
    lathe("tip", [(.020, .19), (.057, 0)], m["cream"], 24, pencil, (.85, 0, 0), turned=lying)
    lathe("lead", [(0, .07), (.020, 0)], m["black"], 16, pencil, (1.04, 0, 0), turned=lying)
    lathe("ferrule", [(.062, 0), (.066, .02), (.060, .035), (.066, .05), (.060, .065), (.066, .08), (.060, .095), (.062, .14)], m["brass"], 24,
          pencil, (-1.12, 0, 0), turned=lying)
    lathe("rubber", [(0, 0), (.045, .004), (.056, .03), (.056, .13)], plain("rubber", (.50, .16, .12), .8, 0, .4, 20, .3), 24, pencil,
          (-1.24, 0, 0), turned=lying)


def make_jungle():
    green = leaf_green("fern", (.03, .085, .016), (.14, .27, .045))
    ferns = [fern(f"fern{i}", green, droop=.9 + .25 * i, seed=i) for i in range(3)]
    broad = [broad_leaf(f"broad{i}", leaf_green(f"broad{i}", (.025, .08, .015), (.10, .22, .035)), i) for i in range(2)]
    large = [wild_leaf(f"large{i}", painted_leaf(f"large{i}", (.018, .075, .018), (.085, .220, .042), (.34, .44, .14)), shape, i + 3, .35, .95, .60, 90, 12) for i, shape in enumerate(("split", "heart"))]
    for leaf in large:
        leaf.transform(Matrix.Scale(1.75, 4))
    for i in range(26):
        clump(ferns if i % 3 else large, (-13 + i * 1.05, rng.uniform(6.4, 9.0), rng.uniform(-2.4, -1.2)), 7,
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


def bark(name, relief=True):
    """Dark in the furrows, pale on the ridges, with lichen, and moss where it is damp: low down and on top of things.
    Without `relief`, for roots and vines, the furrows are only painted."""
    m = Material(name)
    place = m.place()
    if relief:
        deep = m.n("Attribute", attribute_name="vein").outputs["Fac"]
    else:
        deep = m.spread(m.noise(1.4, 5, .6, m.n("Mapping", i_Vector=place, i_Scale=(6, 6, .9)).outputs[0], .8), .32, .66)
    fine, broad = m.noise(9, 6, .62), m.noise(.55, 4, .55)
    ridge = m.math("ADD", deep, m.math("MULTIPLY", m.math("SUBTRACT", fine, .5), .55))
    colour = m.ramp(ridge, [(.05, (.012, .008, .006)), (.42, (.070, .043, .026)), (.70, (.150, .098, .060)), (1.0, (.300, .215, .140))])
    colour = m.mix(m.spread(broad, .48, .62, 0, .45), colour, m.mix(deep, (.022, .026, .020), (.205, .215, .165)))
    lichen = m.math("MULTIPLY", m.spread(m.noise(2.6, 3, .5), .60, .66), m.spread(fine, .40, .56))
    colour = m.mix(m.math("MULTIPLY", lichen, .55), colour, (.38, .43, .30))
    up = m.n("SeparateXYZ", v0=m.n("NewGeometry").outputs["Normal"]).outputs[2]
    low = m.spread(m.n("SeparateXYZ", v0=place).outputs[2], 6.5, -.5, 0, .30)
    damp = m.math("ADD", m.math("ADD", m.math("MULTIPLY", m.noise(.9, 4, .6), .75), m.math("MULTIPLY", fine, .30)), m.math("ADD", m.math("MULTIPLY", up, .26), low))
    moss = m.spread(damp, .72, .86)
    fuzz = m.noise(26, 3, .6)
    colour = m.mix(moss, colour, m.mix(m.spread(m.math("ADD", fuzz, m.math("MULTIPLY", broad, .5)), .5, 1.0), (.026, .058, .010), (.200, .300, .050)))
    height = m.math("ADD", m.math("MULTIPLY", fine, m.math("SUBTRACT", 1, moss)), m.math("MULTIPLY", m.math("ADD", fuzz, .6), moss))
    return m.finish(colour, .86, 0, m.bump(height, .75, .055), .22)


def trunk(x, y, radius, low, high, seed, lean, material, fine=True, roots=6):
    """A tree of the jungle: furrowed bark, and roots that stand out from its foot like walls. Returns what tells the place
    on it at an angle and a height, and the way out from there."""
    across, down, own = *((620, 760) if fine else (220, 260)), np.random.default_rng(seed)
    fins = [(own.uniform(-.25, .25) + 2 * math.pi * i / roots, own.uniform(1.0, 2.0), own.uniform(.13, .20), own.uniform(2.2, 3.6)) for i in range(roots)]

    def shape(angle, z):
        # The seam of the noise lies behind the tree.
        turn, share = (angle - math.pi / 2) % (2 * math.pi) / (2 * math.pi) * 64, (z - low) / (high - low)
        reach = radius * (1.06 - .22 * share + .26 * (rough(turn * .125, z * .10 + seed, seed) - .48))
        for at, long, wide, tall in fins:
            off = (angle - at + .10 * np.sin(z * .9 + at) + math.pi) % (2 * math.pi) - math.pi
            reach = reach + radius * long * np.exp(-np.maximum(z + 1.2, -.6) / tall) * np.exp(-(off / (wide * (1.25 + .15 * np.maximum(z, 0)))) ** 2)
        warp = rough(turn * .25, z * .40 + seed, seed + 2, 3)
        long_ = rough(turn * .5 + 5 * warp, z * .30 + seed, seed + 3, 4)
        short = rough(turn * .75 + 3 * warp, z * 1.25 + seed, seed + 4, 3)
        furrow = np.maximum(np.exp(-((long_ - .47) / .042) ** 2), .72 * np.exp(-((short - .43) / .026) ** 2))
        ridge = (1 - furrow) * (.62 + .38 * np.clip(rough(turn * 1.0, z * 1.1, seed + 5, 3) * 1.6 - .2, 0, 1))
        return reach + radius * .105 * (ridge - 1), ridge, share

    angle, z = np.meshgrid(np.linspace(0, 2 * np.pi, across, endpoint=False), low + (high - low) * np.linspace(0, 1, down) ** 1.12)
    reach, ridge, share = shape(angle, z)
    points = np.stack([x + lean * share + reach * np.cos(angle), y + reach * np.sin(angle), z], -1)
    mesh("trunk", points.reshape(-1, 3), grid(across, down, True), material, vein=ridge.ravel())

    def on(angle, z):
        reach, _, share = shape(np.array([angle]), np.array([z]))
        return Vector((x + lean * share[0] + reach[0] * math.cos(angle), y + reach[0] * math.sin(angle), z)), Vector((math.cos(angle), math.sin(angle), 0))

    return on


def root(points, radii, material):
    """A tube that changes its thickness, for roots, vines and boughs."""
    thing = tube(points, 1, material)
    for bend, radius in zip(thing.data.splines[0].bezier_points, radii):
        bend.radius = radius
    return thing


def strangle(on, count, seed, material, top=11.5, foot=-1.5, front=(-2.9, -.25)):
    """Roots of a fig that has grown down around a tree."""
    own = random.Random(seed)
    for i in range(count):
        angle, swing, phase, thick = front[0] + (front[1] - front[0]) * (i + own.random()) / count, own.uniform(.12, .40), own.uniform(0, 6), own.uniform(.055, .135)
        points, radii = [], []
        for z in np.linspace(top, foot, 26):
            at, out = on(angle + swing * math.sin(z * .55 + phase) + .10 * math.sin(z * 1.7 + phase * 2), z)
            points.append(tuple(at + out * thick * .45))
            radii.append(thick * (1.15 + .55 * (top - z) / (top - foot) + .15 * math.sin(z * 3 + phase)))
        root(points, radii, material)


def fungus_finish():
    """Bands from the dark middle to a pale rim, and pores below."""
    m = Material("fungus")
    place = m.n("SeparateXYZ", v0=m.n("TexCoord").outputs["UV"])
    out = m.math("ADD", place.outputs[0], m.math("MULTIPLY", m.math("SUBTRACT", m.noise(3.2, 4, .6), .5), .16))
    bands = m.ramp(out, [(.10, (.050, .020, .012)), (.30, (.200, .070, .026)), (.40, (.105, .038, .018)), (.56, (.420, .165, .045)), (.64, (.250, .090, .030)),
                         (.80, (.640, .330, .100)), (.90, (.860, .640, .330)), (.99, (.950, .860, .640))])
    below = m.mix(m.spread(m.noise(34, 2, .5), .42, .60), (.60, .44, .25), (.90, .78, .54))
    colour = m.mix(m.n("Attribute", attribute_name="vein").outputs["Fac"], bands, below)
    return m.finish(colour, .52, 0, m.bump(m.math("ADD", m.noise(16, 4, .6), m.math("MULTIPLY", m.math("SINE", m.math("MULTIPLY", out, 46)), .5)), .5, .035), .4)


def bracket(name, material, seed):
    """A fungus like a shelf, growing out of a trunk along x: a fan with a wavy rim, domed above, flat below."""
    own = np.random.default_rng(seed)
    phases = own.uniform(0, 6, 3)
    far, turn = np.meshgrid(np.concatenate([np.linspace(0, 1, 26), np.linspace(.985, 0, 14)]), np.linspace(-1.72, 1.72, 64), indexing="ij")
    below = np.zeros_like(far)
    below[26:] = 1
    wave = 1 + .07 * np.sin(turn * 3 + phases[0]) + .035 * np.sin(turn * 8 + phases[1]) + .015 * np.sin(turn * 17 + phases[2])
    reach = far * wave * (1 - .10 * np.abs(turn / 1.72) ** 3)
    above = .58 * (1 - far ** 1.5) + .020 * np.sin(far * 25) * far - .06 * far ** 6 + .05 * np.sin(turn * 5 + phases[1]) * far ** 3
    under = -.07 + .05 * np.sin(turn * 5 + phases[1]) * far ** 3 - .24 * (1 - far) ** .8
    points = np.stack([reach * np.cos(turn), reach * np.sin(turn) * .92, np.where(below > 0, under, above)], -1)
    return mesh(name, points.reshape(-1, 3), grid(64, 40), material, uv=np.stack([far, turn / 3.44 + .5], -1).reshape(-1, 2), vein=below.ravel(), add=False)


def shelves(on, kinds, places):
    """A colony on a trunk: angle in degrees, height, size of each."""
    for i, (degrees, z, size) in enumerate(places):
        at, out = on(math.radians(degrees), z)
        thing = put(kinds[i % len(kinds)], at - out * size * .16, (rng.uniform(-.07, .07), rng.uniform(.04, .16), math.radians(degrees) + rng.uniform(-.12, .12)), size)
        thing.scale.z = size * rng.uniform(.85, 1.15)


def liana(points, thick, material, leaves, dense=4.0, size=(.16, .34)):
    """A vine through these points, a thinner one winding around it, with leaves."""
    line = Strap(points)
    count = max(6, int(line.length / .35))
    places = [np.array([np.interp(gone, line.gone, line.at[:, i]) for i in range(3)]) for gone in np.linspace(0, line.length, count)]
    turn = rng.uniform(0, 6)
    root([tuple(p + .05 * np.array((math.sin(i * 1.9 + turn), math.cos(i * 1.3), 0))) for i, p in enumerate(places)],
         [thick * (1 + .22 * math.sin(i * 1.1 + turn)) for i in range(count)], material)
    fine = np.linspace(0, line.length, count * 3)
    root([tuple(np.array([np.interp(gone, line.gone, line.at[:, i]) for i in range(3)]) + thick * 1.35 * np.array((math.cos(gone * 3.1 + turn), math.sin(gone * 3.1 + turn), 0)))
          for gone in fine], [thick * .38] * len(fine), material)
    for _ in range(int(line.length * dense)):
        gone = rng.random() * line.length
        at = [float(np.interp(gone, line.gone, line.at[:, i])) for i in range(3)]
        put(rng.choice(leaves), at, (rng.uniform(-.7, .7), rng.uniform(.5, 1.4), rng.uniform(-3.1, .1)), rng.uniform(*size))


# The stream through the jungle: its bends, half its width, and where it falls over a step and how far. The floor rises
# with it towards the back, or nothing of it would be seen from so low.
STREAM = [(3.2, 50), (2.6, 42), (2.1, 36), (1.8, 31), (1.5, 26.8), (.55, 23), (.25, 19.8), (-.45, 16.8), (-1.35, 13.8), (-1.6, 10.5), (-1.5, 7)]
WATER, BANKS = -2.42, 1.0
STEPS = [(15.6, .50), (18.9, .60), (22.6, .70), (26.8, .75), (31.5, .80), (37, .80)]


def level(y, soft):
    """How high the water stands, or with softer steps the floor beside it."""
    y = np.asarray(y, float)
    steps = [(np.clip((y - at + soft) / (2 * soft), 0, 1), fall) for at, fall in STEPS]
    return WATER + sum(fall * t * t * (3 - 2 * t) for t, fall in steps)


def from_stream(x, y):
    """How far places on the ground are from the middle of the stream."""
    if not hasattr(from_stream, "line"):
        from_stream.line = Strap([(a, b, 0) for a, b in STREAM]).at[::4, :2]
    x, y = np.asarray(x, float), np.asarray(y, float)
    return np.sqrt(np.min((x[..., None] - from_stream.line[:, 0]) ** 2 + (y[..., None] - from_stream.line[:, 1]) ** 2, -1))


def mossy(name, dark, light, moss=.5, own=False):
    """Stone and earth, green where rain stays on them, dark and shining where water wets them: where `vein` says so, or
    with `own` the lower half of a stone."""
    m = Material(name)
    fine, broad = m.noise(11, 6, .62), m.noise(1.3, 4, .55)
    colour = m.mix(m.spread(m.math("ADD", m.math("MULTIPLY", fine, .6), m.math("MULTIPLY", broad, .5)), .38, .72), dark, light)
    up = m.n("SeparateXYZ", v0=m.n("NewGeometry").outputs["Normal"]).outputs[2]
    green = m.spread(m.math("ADD", m.math("MULTIPLY", up, .45), m.math("ADD", m.math("MULTIPLY", broad, .55), m.math("MULTIPLY", fine, .25))), 1.02 - moss * .4, 1.16 - moss * .4)
    colour = m.mix(green, colour, m.mix(m.spread(m.noise(30, 3, .6), .4, .7), (.028, .062, .010), (.180, .280, .045)))
    if own:
        wet = m.spread(m.n("SeparateXYZ", v0=m.n("TexCoord").outputs["Object"]).outputs[2], .22, .02)
    else:
        wet = m.n("Attribute", attribute_name="vein").outputs["Fac"]
    colour = m.mix(m.math("MULTIPLY", wet, .65), colour, (.010, .012, .010))
    return m.finish(colour, m.spread(wet, 0, 1, .82, .16), 0, m.bump(m.math("ADD", fine, m.math("MULTIPLY", green, .3)), .7, .05), .4)


def rock(name, material, seed):
    turn, up = np.meshgrid(np.linspace(0, 2 * np.pi, 48, endpoint=False), np.linspace(-1.5, 1.5, 28))
    x, y, z = np.cos(turn) * np.cos(up), np.sin(turn) * np.cos(up), np.sin(up)
    # Cut flat in some directions, as stones are that broke once.
    own, reach = np.random.default_rng(seed), np.ones_like(x)
    for _ in range(9):
        way = own.normal(size=3)
        way /= np.linalg.norm(way)
        reach = np.minimum(reach, own.uniform(.68, .92) / np.maximum(x * way[0] + y * way[1] + z * way[2], .05))
    reach += .06 * np.sin(x * 5 + seed) * np.cos(y * 4) + .03 * np.sin(z * 11 + x * 7)
    return mesh(name, np.stack([x * reach, y * reach * .86, z * reach * .66], -1).reshape(-1, 3), grid(48, 28, True), material, add=False)


def make_stream(ferns, tufts):
    """The floor of the jungle and the stream in it. The `water` of the picture says where the launcher makes it flow."""
    x, y = np.meshgrid(np.linspace(-26, 26, 460), 7.5 + 82.5 * np.linspace(0, 1, 560) ** 1.5)
    away = from_stream(x, y)
    bank = np.clip((away - BANKS + .28 + .35 * (rough(x * .9 + 30, y * .9, 41, 3) - .45)) / .60, 0, 1)
    bank = bank * bank * (3 - 2 * bank)
    # It rises only around the stream and sinks again far away, or its end would be a straight line in the air.
    hill = np.exp(-(np.maximum(away - 1.5, 0) / 6.5) ** 2) * np.clip((62 - y) / 24, 0, 1)
    floor = WATER + (level(y, 1.7) - WATER) * (.12 + .88 * hill) + .24 + .50 * (rough(x * .35 + 30, y * .35, 40, 5) - .45) * np.clip(away / 2.5, .3, 1) + .12 * np.exp(-((away - BANKS - .6) / .45) ** 2)
    bed = level(y, .3) - .45
    height = bed + (np.maximum(floor, level(y, .3) + .10) - bed) * bank
    mesh("floor", np.stack([x, y, height], -1).reshape(-1, 3), grid(460, 560), mossy("earth", (.022, .014, .008), (.085, .054, .030), .55),
         vein=np.clip(1.2 - (height - level(y, .3)) / .16, 0, 1).ravel())

    m = Material("water")
    foam = m.n("Attribute", attribute_name="vein").outputs["Fac"]
    at = m.n("Mapping", i_Vector=m.place(), i_Scale=(2.6, 1.0, .8)).outputs[0]
    waves = m.math("ADD", m.noise(1.5, 3, .5, at, .6), m.math("MULTIPLY", m.noise(5, 2, .5, at), .35))
    strands = m.noise(3.2, 4, .6, m.n("Mapping", i_Vector=m.place(), i_Scale=(3.4, .8, .55)).outputs[0], .4)
    white = m.spread(m.math("ADD", foam, m.math("MULTIPLY", m.math("SUBTRACT", strands, .5), 1.5)), .42, .78)
    colour = m.mix(white, m.mix(m.spread(waves, .4, .9), (.008, .034, .040), (.020, .075, .085)), (.62, .80, .86))
    glow = m.mix(white, m.mix(m.spread(waves, .5, .9), (.06, .20, .27), (.16, .42, .52)), (.42, .72, .84))
    water = m.finish(colour, m.spread(white, 0, 1, .08, .55), 0, m.bump(waves, .35, .070), .9, Emission_Color=glow,
                     Emission_Strength=m.math("MULTIPLY", m.switch("moon"), .030))
    m.n("OutputAOV", aov_name="water", v0=(1, 1, 1))
    line = Strap([(a, b, 0) for a, b in STREAM], steps=60)
    side = np.linspace(-1, 1, 13)
    middle, across = line.at[::2, None, :], line.across[::2, None, :]
    points = middle + across * (side[None, :, None] * (BANKS + .55))
    # A step is not straight, and the water hangs over it a little.
    along = points[..., 1] + .16 * np.sin(points[..., 0] * 3.1) + .10 * np.sin(points[..., 0] * 7.3)
    points[..., 2] = level(along, .13)
    below = sum(np.where(along < at, np.exp(-(at - along) / (.30 + .25 * fall)), np.exp(-(along - at) / .10)) * (.70 + .5 * fall) for at, fall in STEPS)
    mesh("water", points.reshape(-1, 3), grid(13, len(points)), water, vein=np.clip(below + .30 * np.abs(side[None, :]) ** 6, 0, 1.2).ravel())

    own, stone = random.Random(8), mossy("stone", (.040, .040, .036), (.210, .200, .175), .42, True)
    rocks = [rock(f"rock{i}", stone, i + 2) for i in range(5)]

    def beside(y, off):
        i = int(np.argmin(np.abs(line.at[:, 1] - y)))
        place = line.at[i] + line.across[i] * off
        return place[0], place[1], float(level(place[1], .13))

    for _ in range(130):
        # More of them in front, where they are seen.
        which, size = own.choice((-1, 1)), own.uniform(.12, .28) if own.random() < .72 else own.uniform(.30, .52)
        x_, y_, z_ = beside(11 + 27 * own.random() ** 1.4, which * (BANKS + own.uniform(-.22, .40)))
        put(own.choice(rocks), (x_, y_, z_ + own.uniform(.0, .14) * size), (own.uniform(-.3, .3), own.uniform(-.3, .3), own.uniform(0, 6)), size)
    for at, fall in STEPS:
        for off in (-.92, -.52, .10, .60, .95):
            x_, y_, z_ = beside(at - own.uniform(.05, .30), off * BANKS + own.uniform(-.1, .1))
            size = own.uniform(.18, .30) if abs(off) < .9 else own.uniform(.36, .55)
            put(own.choice(rocks), (x_, y_, z_ + .04), (own.uniform(-.2, .2), own.uniform(-.2, .2), own.uniform(0, 6)), size)
    for i in range(70):
        x_, y_, z_ = beside(13.5 + 22 * own.random() ** 1.3, own.choice((-1, 1)) * (BANKS + own.uniform(.40, 1.2)))
        if i % 3:
            put(own.choice(tufts), (x_, y_, z_ + .16), (0, 0, own.uniform(0, 6)), own.uniform(.24, .50))
        else:
            for k in range(6):
                put(own.choice(ferns), (x_, y_, z_ + .24), (0, -own.uniform(.2, .9), k + own.random()), own.uniform(.22, .40))


POST = (-5.55, 5.6)


def make_grove(scene, m):
    """The jungle behind the table, which the camera rises to for the pages. It has light of its own, so that the
    table stays as it is."""
    global grove, rng
    m_gold, m_iron = m["gold"], plain("iron", (.10, .09, .08), .5, 1, .6, 18, .6)
    before = [thing for thing in scene.objects if thing.type not in ("LIGHT", "EMPTY", "CAMERA")]
    grove, rng = bpy.data.collections.new("grove"), random.Random(77)
    scene.collection.children.link(grove)
    tree, vine = bark("bark"), bark("vine", False)
    greens = [painted_leaf("deep green", (.014, .060, .018), (.050, .165, .040), (.26, .36, .12)), painted_leaf("fresh green", (.030, .095, .014), (.135, .270, .040), (.42, .50, .16)),
              painted_leaf("blue green", (.012, .052, .030), (.040, .140, .072), (.22, .36, .20), 13, .28)]
    frond = leaf_green("wild fern", (.020, .070, .014), (.115, .240, .036))
    ferns = [fern(f"wild fern{i}", frond, pairs=40, droop=.95 + .22 * i, seed=i + 5) for i in range(3)]
    shrubs = [shrub("shrub0", greens[0], "oval", 210, 1), shrub("shrub1", greens[1], "oval", 240, 2, .52), shrub("shrub2", greens[2], "heart", 130, 3, .55),
              shrub("shrub3", greens[1], "lance", 260, 4, .80)]
    large = [wild_leaf("split0", greens[0], "split", 3, .75, .95, .95, 90, 12), wild_leaf("heart0", greens[2], "heart", 2, .85, .90, 1.0, 44, 9),
             wild_leaf("split1", greens[2], "split", 8, .60, 1.05, .90, 90, 12), wild_leaf("heart1", greens[1], "heart", 5, .70, 1.0, .95, 44, 9)]
    small = [wild_leaf("ivy0", greens[1], "heart", 1, .20, .7, .3, 16, 4), wild_leaf("ivy1", greens[0], "heart", 4, .20, .8, .3, 16, 4)]
    on = {}
    for x, y, radius, lean in ((-9.4, 14, 1.25, .5), (-3.4, 19, .95, -.4), (3.4, 21, 1.15, .6), (8.6, 14.5, 1.35, -.7), (13.5, 19, 1.1, .3),
                               (-14.5, 19, 1.4, .8), (5.9, 28, .9, -.3), (-.6, 29, .95, .4), (-7.2, 27, .9, .2), (17, 27, 1.2, 0)):
        on[x] = trunk(x, y, radius, -4.5, 15 + .22 * y, int(x * 3) % 60 + 60, lean, tree, y < 22, 5 + int(abs(x) * 7) % 3)
    for _ in range(95):
        y = rng.uniform(10.5, 32)
        which, at = rng.choice(shrubs), (rng.uniform(-1, 1) * (8 + y * .55), y, rng.uniform(-3.6, -1.7) + y * .045)
        turned, scale = (rng.uniform(-.3, .3), 0, rng.uniform(0, 6)), rng.uniform(1.4, 2.7)
        if from_stream(*at[:2]) > BANKS + scale * .62:
            put(which, at, turned, scale)
    for _ in range(60):
        y = rng.uniform(9, 26)
        put(rng.choice(shrubs), (rng.uniform(-1, 1) * (8 + y * .5), y, 8.6 + y * .16 + rng.uniform(0, 2.6)),
            (3.14 + rng.uniform(-.4, .4), 0, rng.uniform(0, 6)), rng.uniform(1.4, 2.6))
    for i in range(22):
        at = (-15 + i * 1.45, rng.uniform(9.5, 13), rng.uniform(-2.2, -1.0))
        clump(ferns, at, 7, rng.uniform(1.0, 1.6) * min(1, .12 + float(from_stream(*at[:2])) * .24), (.2, 1.0))
    make_stream(ferns, shrubs[2:])
    # What grows in front, large enough to see how it is made.
    for x, y, z, scale in ((-5.2, 9.9, -1.3, 1.60), (1.5, 10.0, -1.7, 1.35), (3.9, 9.4, -1.5, 1.85), (6.4, 9.0, -1.4, 1.95), (8.6, 9.8, -.9, 1.7), (-7.9, 9.8, -.8, 1.8),
                           (2.6, 11.6, -1.1, 1.5), (10.6, 10.8, -.6, 1.9), (-10.4, 11.0, -.4, 1.9), (5.2, 12.2, -.4, 1.6), (-5.9, 11.8, -.3, 1.6)):
        for i in range(7):
            put(rng.choice(large), (x + rng.uniform(-.2, .2), y + rng.uniform(-.2, .2), z), (rng.uniform(-.3, .3), -rng.uniform(.15, .75), 2 * math.pi * (i + rng.random() * .8) / 7),
                scale * rng.uniform(.65, 1.1))
    strangle(on[-9.4], 9, 5, vine)
    strangle(on[3.4], 8, 9, vine)
    # Vines straight down, and some from tree to tree.
    for x, y, foot, bend in ((-7.9, 8.6, 5.0, .3), (-6.7, 9.5, 7.4, -.2), (-11.4, 10, 2.6, .5), (6.9, 9, 6.2, -.3), (9.4, 9.8, 3.4, .4), (11.2, 11, 5.6, -.4), (-2.6, 13, 6.4, .3),
                             (1.7, 14, 7.6, .2), (4.9, 12, 5.4, -.3), (-4.9, 11, 4.4, .25)):
        liana([(x + bend * math.sin(i * 1.1), y + .2 * math.cos(i), 13.5 + (foot - 13.5) * i / 5) for i in range(6)], rng.uniform(.045, .085), vine, small)
    for (x0, y0, z0), (x1, y1, z1), sag in (((-9.0, 13, 9.6), (-3.4, 18, 10.2), 2.6), ((3.6, 19.6, 10.4), (8.2, 13.4, 9.2), 3.0), ((-3.2, 17.8, 11), (3.2, 19.6, 11.2), 2.2),
                                            ((8.8, 13, 10), (13.4, 17.6, 10.4), 2.2)):
        liana([(x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, z0 + (z1 - z0) * t - 4 * sag * t * (1 - t)) for t in np.linspace(0, 1, 7)], rng.uniform(.07, .10), vine, small, 5.5)
    # Colonies of fungus, ivy and some flowers, for the pages that leave the jungle in view.
    kinds = [bracket(f"bracket{i}", fungus_finish() if not i else bpy.data.materials["fungus"], i) for i in range(4)]
    shelves(on[-3.4], kinds, ((-78, 2.55, .78), (-58, 2.95, .46), (-97, 3.10, .40), (-72, 3.35, .52)))
    shelves(on[3.4], kinds, ((-108, 3.55, .62), (-90, 3.95, .40), (-122, 4.02, .34)))
    shelves(on[8.6], kinds, ((-122, 2.00, .72), (-101, 2.25, .44), (-137, 2.62, .40), (-116, 2.78, .50), (-128, 4.60, .34), (-114, 4.82, .24)))
    for x, first, wide in ((-9.4, -66, 20), (8.6, -72, 22), (3.4, -62, 16), (-14.5, -50, 20)):
        for i in range(150):
            z = i * .065 - 1.0
            at, out = on[x](math.radians(first + wide * math.sin(z * 1.2) + rng.uniform(-13, 13)), z)
            put(rng.choice(small), at + out * .03, (rng.uniform(-.5, .5), rng.uniform(.7, 1.3), math.atan2(out.y, out.x) + rng.uniform(-.8, .8)),
                rng.uniform(.26, .46) * (1.15 - z * .05))
    petal = painted_leaf("petal", (.70, .10, .13), (.95, .32, .26), (1.0, .80, .45), 5, .45)
    petals = wild_leaf("petal", petal, "oval", 3, 0, .9, .75, 18, 5)
    for x, y, z in ((-6.2, 9.4, .55), (-5.0, 9.8, .15), (4.7, 9.2, .35), (6.3, 9.0, -.1), (5.6, 10.2, .9), (-1.9, 10.4, .4), (9.0, 9.6, .8)):
        turn = rng.uniform(0, 1)
        for ring_, (count, tilt, scale) in enumerate(((6, -.25, .46), (5, -.80, .34))):
            for i in range(count):
                put(petals, (x, y - .2, z + .03 * ring_), (0, tilt, turn + ring_ * .5 + i * 2 * math.pi / count), scale)
        for i in range(3):
            put(rng.choice(small), (x, y - .2, z - .08), (0, .15, -1.6 + turn + i * 2.1), .55)
        many("stamen", dome(.026, 1), [((x + .07 * math.cos(i * 1.26), y - .2 + .07 * math.sin(i * 1.26), z + .17), (.3, 0, 0)) for i in range(5)] + [((x, y - .2, z + .20), (.3, 0, 0))], m_gold, None)
    post = wood("post", (.12, .06, .025), (.32, .18, .08), .9, 2, .6, .9)
    x, y = POST
    turn = np.linspace(0, 5 * 2 * np.pi, 700)
    twisted(np.stack([x + .315 * np.cos(turn), y + .315 * np.sin(turn), 3.55 + .125 * turn / (2 * np.pi)], -1), .062, plain("cord", (.40, .28, .15), .9, 0, .5, 40, .8), 38)
    for z in (1.55, 6.9):
        lathe("band", [(.262, -.09), (.285, -.08), (.285, .08), (.262, .09)], m_iron, 40, at=(x, y, z))
        many("rivets", dome(.035, .6), [((x + .285 * math.cos(a), y + .285 * math.sin(a), z), (math.pi / 2, 0, a + math.pi / 2))
                                        for a in np.linspace(-math.pi, 0, 5)], m_iron)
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
           lamp("AREA", (-20, 34, 22), (.42, .74, 1.0), 5200, 9, (0, 14, 3)), lamp("AREA", (9, -6, 14), (.20, .42, .52), 900, 9, (2, 13, 4)),
           # From behind, for the light on the stream.
           lamp("AREA", (3.5, 33, 9), (.45, .80, 1.0), 1100, 3, (-.3, 18, -2))]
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
            "gold": plain("gold", (1.0, .60, .16), .28, 1, .4, 7, .2), "green": plain("green", (.10, .14, .075), .6, .2, .6, 6, .4),
            "chrome": worn("chrome", (.76, .75, .72), (.78, .50, .18), .25, .66, .80), "ink": plain("ink", (.016, .015, .014), .38, 0, .2, 20, .1),
            "saddle": worn("saddle", (.33, .140, .048), (.60, .34, .15), .50, 0, 0, .045, .55), "pebbled": pebbled("pebbled", (.026, .022, .019), .46),
            "thread": plain("thread", (.80, .64, .38), .85, 0, .2, 30, .2), "wine": plain("wine", (.40, .035, .022), .55, 0, .4, 9, .2),
            "lens": Material("lens").finish((.008, .010, .030), .045, specular=.9, Coat_Weight=.8, Coat_Roughness=.03, Coat_Tint=(.52, .40, 1))}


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

    letters = {"Combined": "RGBA", "Normal": "XYZ", "colour": "RGB", "way": "RGB", "water": "RGB"}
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
    for name, corners in found.items():
        seen = [world_to_camera_view(scene, camera, corner) for corner in corners]
        found[name] = [] if min(at.z for at in seen) < .3 else [
            [round(at.x * SIZE[0], 1), round((1 - at.y) * SIZE[1], 1)] for at in seen]
    return found


# What hangs in front of the grove, each on a place of one sheet: left, top, width and height in pixels of
# the stage. tools/launcher_art.py makes the table of the launcher from it.
BOARDS_SIZE = (1310, 1390)
PROPS = ["hammer", "disc", "brush", "cog", "folder", "book", "spyglass", "glass", "chest", "axe"]
BOARDS = {**{f"plank {i}": (10, 10 + i * 96, 1290, 86) for i in range(4)},
          **{f"arrow {i}": (10 + i % 2 * 440, 396 + i // 2 * 104, 430, 94) for i in range(4)},
          "header": (10, 610, 760, 126), "rope": (1200, 396, 26, 256), "knot": (900, 400, 56, 84), "end": (970, 400, 44, 60), "nail": (1130, 460, 24, 24),
          "peg": (1080, 400, 34, 86), **{name: (10 + i * 130, 750, 120, 120) for i, name in enumerate(PROPS)},
          **{f"photo {i}": (10 + i * 310, 885, 300, 351) for i in range(4)}, "title": (10, 1250, 760, 126)}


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

    old = [wood(f"old{i}", (.115 + .015 * i, .062 + .007 * i, .030), (.33 + .03 * i, .205 + .015 * i, .108), .55, 0, .68, 1.0, True) for i in range(3)]
    rope = plain("rope", (.46, .33, .17), .9, 0, .5, 40, .8)
    for i in range(4):
        at, wide, high = middle(f"plank {i}")
        plank(wide - .10, high - .12, at, old[i % 3], 11 + i * 5)
        at, wide, high = middle(f"arrow {i}")
        plank(wide - .10, high - .12, at, old[(i + 1) % 3], 41 + i * 7, True)
    at, wide, high = middle("header")
    plank(wide - .10, high - .12, at, old[2], 90)
    at, wide, high = middle("title")
    plank(wide - .10, high - .12, at, old[1], 97)
    # Ivy over two of its corners, inside its place on the sheet.
    ivy, own = [broad_leaf(f"ivy{i}", leaf_green(f"ivy{i}", (.022, .062, .014), (.10, .20, .035)), i + 4, 1, .46, .35) for i in range(2)], random.Random(12)
    for side, count in ((-1, 13), (1, 8)):
        for i in range(count):
            x = side * (wide / 2 - .42 - .10 * i - .06 * own.random())
            put(own.choice(ivy), at + Vector((x, -.20 - .015 * i, high / 2 - .10 - .26 * own.random() * (1 - i / count))),
                (own.uniform(-.6, .6), own.uniform(.6, 1.5), -math.pi / 2 + own.uniform(-1.3, 1.3)), own.uniform(.24, .46) * (1 - .035 * i))
    at, wide, high = middle("rope")
    a_turn = high / 4
    # Three strands that are where they began after the height of the part, so that it can be repeated.
    for strand in range(3):
        turns = [2 * math.pi * (i / 48 * 4 + strand / 3) for i in range(-3, 52)]
        tube([(at.x + .045 * math.cos(a), .045 * math.sin(a), at.z + high * (i / 48 - .5)) for i, a in zip(range(-3, 52), turns)],
             .052, rope)
    # The rope wound around itself, with both of its ends behind.
    at, wide, high = middle("knot")
    around = np.linspace(.5 * math.pi, 8.5 * math.pi, 420)
    twisted(np.stack([at.x + .125 * np.cos(around), .125 * np.sin(around), at.z + .60 * np.linspace(.5, -.5, 420)], 1), .088, rope, 6)
    # The end of the rope, which goes on from the part above where that is turned upside down, and into its hole.
    at, wide, high = middle("end")
    hole = at + Vector((0, 0, high / 2 - .40))
    for strand in range(3):
        line = []
        for i in range(-3, 40):
            down = i / 39 * .52
            deep = max(0, down - .27)
            a = math.pi + 2 * math.pi * (strand / 3 - down / a_turn)
            line.append((at.x + .045 * math.cos(a), -.10 + 3.2 * deep ** 1.6 + .045 * math.sin(a), at.z + high / 2 - down + .35 * deep))
        tube(line, .052, rope)
    lathe("hole", [(0, 0), (.125, 0)], plain("hole", (.012, .008, .005), 1, 0, 0), 32, None, hole, False, STAND)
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
    box("wedge", (.05, .06, .05), place + Vector((.205, 0, .405)), pale, None, .01, 2, (0, math.radians(24), 0))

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
    seam = [(place + Vector((x, -.095, -.30)), (0, 0, 0)) for x in np.arange(-.41, .42, .062)]
    seam += [(place + Vector((x, -.095, z)), (0, math.pi / 2, 0)) for x in (-.43, .43) for z in np.arange(-.26, .19, .062)]
    many("seam", brick(.036, .008, .008), seam, m["cream"])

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
    many("keyhole", dome(.028, .3), [(place + Vector((0, -.20, .05)), STAND)], m["black"])
    many("rivets", dome(.022, .7), [(place + Vector((x, -.19, z)), STAND) for x in (-.32, .32) for z in (-.32, -.12, .10, .26)], m["steel"])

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
    make_knife(m)
    make_light(make_jungle())
    make_coins()
    telegram = sheet("telegram", 2.35, 1.62, printed("telegram", "telegram", .9), (3.50, -4.66, .10), -7,
                     lambda x, y: .05 + .10 * np.clip(x / 1.2, 0, 1) ** 2 + .02 * np.sin(y * 3), 50, 30, thick=.006)
    telegram.hide_render = True

    camera = add_camera(scene)
    if MODE in ("grove", "rise", "look"):
        make_grove(scene, m)
    if MODE == "look":
        scene.cycles.samples = 40
        light_only(SHARES)
        rise(camera, float(ARGUMENTS[3]))
        for first in range(4, max(5, len(ARGUMENTS)), 4):
            region = [float(share) for share in ARGUMENTS[first:first + 4]] or [0, 0, 1, 1]
            scene.render.resolution_percentage = 100 if ARGUMENTS[4:] else 50
            scene.render.use_border = scene.render.use_crop_to_border = bool(ARGUMENTS[4:])
            scene.render.border_min_x, scene.render.border_max_x = region[0], region[2]
            scene.render.border_min_y, scene.render.border_max_y = 1 - region[3], 1 - region[1]
            render(scene, "-".join(["look", ARGUMENTS[3], *ARGUMENTS[first:first + 4]]), ("Mist", "way", "water"))
    elif MODE in ("light", "grove"):
        if MODE == "grove":
            rise(camera, 1)
        for name in ("moon", "lamp", "fire"):
            light_only({name: 1})
            extra = ("Normal", "colour", "Depth", *(("Mist", "way", "water") if MODE == "grove" else ()))
            render(scene, name if MODE == "light" else f"grove-{name}", extra if name == "moon" else ())
    elif MODE in ("ids", "outlines"):
        # One sample exactly in the middle of each pixel: a mixed number would name another thing.
        scene.cycles.samples, scene.cycles.use_denoising, camera.data.dof.use_dof = 1, False, False
        scene.render.filter_size = .01
        for number, thing in enumerate(things.values(), 1):
            for part in (thing, *thing.children_recursive):
                part.pass_index = number
        if MODE == "outlines":
            scene.render.resolution_percentage = 200
            render(scene, "outlines", ("Index",))
            return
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
    scene.render.resolution_x, scene.render.resolution_y = (part * 2 for part in BOARDS_SIZE)
    scene.render.film_transparent = True
    camera.data.type, camera.data.ortho_scale, camera.data.dof.use_dof = "ORTHO", max(wide, high), False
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


def film(scene, camera, name, move, first, end, count, extra):
    """These pictures of a way of the camera, blurred as a film is because it goes by quickly."""
    for frame in range(count):
        move(frame)
        for what in ("location", "rotation_quaternion"):
            camera.keyframe_insert(what, frame=frame)
        for what in ("focus_distance", "aperture_fstop"):
            camera.data.dof.keyframe_insert(what, frame=frame)
    scene.render.motion_blur_shutter = .8
    for frame in range(first, end):
        scene.frame_set(frame)
        # The first and the last are the pictures that stand still.
        scene.render.use_motion_blur = 0 < frame < count - 1
        render(scene, f"{name}-{frame:03}", extra)


def ascend(scene, camera, first, end, count):
    scene.render.resolution_x, scene.render.resolution_y, scene.cycles.samples = 1600, 900, 48
    light_only(SHARES)
    film(scene, camera, "rise", lambda frame: rise(camera, frame / (count - 1)), first, end, count, ("way", "Mist"))


def dive(scene, camera, first, end, count):
    scene.render.resolution_x, scene.render.resolution_y, scene.cycles.samples = 1280, 720, 48
    light_only(SHARES)
    bpy.context.view_layer.update()
    film(scene, camera, "dive", lambda frame: fly(scene, camera, frame, count), first, end, count, ("way",))


if __name__ == "__main__":
    main()
