"""Build a solid, display-only revolver prop from a traced side silhouette."""

import argparse
from math import cos, pi, sin
from pathlib import Path
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
from weapon_asset_pipeline import export_asset


PROJECT = Path(__file__).resolve().parents[2]
STEM = "Revolver"
# Image-space coordinates are proportional art guides. The in-game size targets the pickup proxy.
UNIT = .00050


def point(depth, horizontal, vertical):
    return (depth * UNIT, (horizontal - 625) * UNIT, (280 - vertical) * UNIT)


def material(name, color, metallic, roughness):
    mat = bpy.data.materials.new(name)
    mat.diffuse_color = (*color, 1)
    mat.use_nodes = True
    shader = mat.node_tree.nodes["Principled BSDF"]
    shader.inputs["Base Color"].default_value = (*color, 1)
    shader.inputs["Metallic"].default_value = metallic
    shader.inputs["Roughness"].default_value = roughness
    return mat


def grip_material():
    mat = material("Charcoal · stippled elastomer", (.013, .014, .015), 0, .73)
    nodes, links = mat.node_tree.nodes, mat.node_tree.links
    shader = nodes["Principled BSDF"]
    size = 512
    rng = np.random.default_rng(71)
    # Wrapped tile of small, overlapping rubber grains.
    seed = rng.uniform(0, 1, (size, size)).astype(np.float32)
    grain = (seed + np.roll(seed, 1, 0) + np.roll(seed, 1, 1)) / 3
    fleck = np.clip((grain - .23) / .56, 0, 1)
    tone = .0055 + .020 * fleck ** 2
    pixels = np.stack((tone, tone * 1.04, tone * 1.095, np.ones_like(tone)), axis=-1)
    image = bpy.data.images.new("grip_stipple", width=size, height=size, alpha=False, float_buffer=True)
    image.pixels.foreach_set(pixels.ravel())
    image.pack()
    texture = nodes.new("ShaderNodeTexImage")
    texture.image = image
    links.new(texture.outputs["Color"], shader.inputs["Base Color"])
    bump = nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = .52
    bump.inputs["Distance"].default_value = .00055
    shader.inputs["Specular IOR Level"].default_value = .27
    links.new(texture.outputs["Color"], bump.inputs["Height"])
    links.new(bump.outputs["Normal"], shader.inputs["Normal"])
    return mat


def mesh(collection, name, vertices, faces, mat, flat_faces=(), uv_axes=None):
    data = bpy.data.meshes.new(name)
    data.from_pydata(vertices, [], faces)
    bm = bmesh.new()
    bm.from_mesh(data)
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    bm.to_mesh(data)
    bm.free()
    data.materials.append(mat)
    data.update()
    for poly in data.polygons:
        poly.use_smooth = poly.index not in flat_faces
    if uv_axes:
        uv = data.uv_layers.new()
        for loop in data.loops:
            co = data.vertices[loop.vertex_index].co
            uv.data[loop.index].uv = tuple((co[axis] - shift) / span for axis, shift, span in uv_axes)
    obj = bpy.data.objects.new(name, data)
    collection.objects.link(obj)
    return obj


def spline(nodes, subdivisions=4, closed=True):
    control = [Vector(p) for p in nodes]
    end = len(control) if closed else len(control) - 1
    result = []
    for i in range(end):
        a = control[i - 1] if closed or i else control[0]
        b, c = control[i], control[(i + 1) % len(control)]
        d = control[(i + 2) % len(control)] if closed else control[min(i + 2, end)]
        for step in range(subdivisions):
            t = step / subdivisions
            result.append(.5 * (2*b + (c-a)*t + (2*a-5*b+4*c-d)*t*t + (3*b-a-3*c+d)*t*t*t))
    return result if closed else result + [control[-1]]


def connect_rings(count, rings, close=False):
    return [(i*count+j, i*count+(j+1)%count, ((i+1)%rings)*count+(j+1)%count, ((i+1)%rings)*count+j)
            for i in range(rings if close else rings - 1) for j in range(count)]


def profile(coll, name, mat, border, layers, smooth=4, uv_axes=None):
    outline = spline(border, smooth) if smooth else [Vector(p) for p in border]
    center = sum(outline, Vector((0, 0))) / len(outline)
    vertices = [point(depth, *(center + (p - center) * scale)) for depth, scale in layers for p in outline]
    count = len(outline)
    faces = connect_rings(count, len(layers))
    caps = len(faces), len(faces) + 1
    faces += [tuple(reversed(range(count))), tuple(range(len(vertices) - count, len(vertices)))]
    obj = mesh(coll, name, vertices, faces, mat, caps, uv_axes)
    if uv_axes:
        perimeter = [0.0]
        for i, p in enumerate(outline):
            perimeter.append(perimeter[-1] + (outline[(i+1) % count] - p).length * UNIT)
        uv = obj.data.uv_layers.active
        for poly in obj.data.polygons:
            if poly.index in caps:
                continue
            crosses_seam = {i % count for i in poly.vertices} == {0, count-1}
            for loop in poly.loop_indices:
                index = obj.data.loops[loop].vertex_index
                ring, edge = divmod(index, count)
                along = perimeter[count if crosses_seam and edge == 0 else edge]
                depth, scale = layers[ring]
                v = depth * UNIT + (1-scale) * .075 * (-1 if depth < 0 else 1)
                uv.data[loop].uv = (along / .17, v / .17)
    return obj


def rounded_layers(width, bevel=.06, center=0):
    return [(center-width, 1-bevel), (center-width*.94, 1-bevel*.45), (center-width*.70, 1),
            (center+width*.70, 1), (center+width*.94, 1-bevel*.45), (center+width, 1-bevel)]


def sweep(coll, name, mat, path, width, depth, offset=0, closed=False):
    curve = spline(path, 5, closed)
    sides = 12
    vertices = []
    for i, (u, v, radius) in enumerate(curve):
        a = curve[i - 1] if i or closed else curve[0]
        b = curve[(i + 1) % len(curve)] if closed else curve[min(i + 1, len(curve) - 1)]
        du, dv = Vector((b.x-a.x, b.y-a.y)).normalized()
        for j in range(sides):
            phase = 2*pi*j/sides
            f = width * max(.25, radius) * sin(phase)
            vertices.append(point(offset + depth*cos(phase), u - dv*f, v + du*f))
    faces = connect_rings(sides, len(curve), closed)
    if not closed:
        faces += [tuple(reversed(range(sides))), tuple(range(len(vertices)-sides, len(vertices)))]
    return mesh(coll, name, vertices, faces, mat)


def axial(coll, name, mat, sections, height, segments=64, flutes=0):
    vertices = []
    for u, lateral, vertical, zshift, indent, exponent in sections:
        for step in range(segments):
            phase = 2*pi*step/segments
            width, up = cos(phase), sin(phase)
            flute = indent * (.5 + .5*cos(flutes*phase))**8 if flutes else 0
            vertices.append(point(
                (lateral-flute)*abs(width)**exponent*(1 if width >= 0 else -1), u,
                height+zshift+(vertical-flute)*abs(up)**exponent*(1 if up >= 0 else -1),
            ))
    faces = connect_rings(segments, len(sections))
    caps = len(faces), len(faces)+1
    faces += [tuple(reversed(range(segments))), tuple(range(len(vertices)-segments, len(vertices)))]
    return mesh(coll, name, vertices, faces, mat, caps)


def capsule(left, right, top, bottom):
    radius = (bottom-top)/2
    return [(left, (top+bottom)/2), (left+radius, top), (right-radius, top),
            (right, (top+bottom)/2), (right-radius, bottom), (left+radius, bottom)]


def build_revolver():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    coll = bpy.data.collections.new("Revolver | display asset")
    bpy.context.scene.collection.children.link(coll)
    steel = material("Satin stainless steel", (.49, .51, .535), .86, .29)
    polished = material("Polished steel bevels", (.61, .63, .66), .92, .23)
    fluted = material("Polished fluted cylinder", (.57, .59, .62), .90, .26)
    darker = material("Darkened steel", (.073, .082, .093), .68, .32)
    recess = material("Shadowed inset", (.016, .020, .024), .34, .36)
    graphite = material("Graphite sight finish", (.030, .034, .040), .5, .38)
    red = material("Crimson sight insert", (.38, .019, .013), .05, .37)
    rubber = grip_material()

    def body(name, mat, outline, width, bevel=.06, smooth=4):
        return profile(coll, name, mat, outline, rounded_layers(width, bevel), smooth)

    axial(coll, "Barrel shroud", steel, [
        (35, 43, 46, 2, 0, .61), (41, 51, 53, 2, 0, .61),
        (54, 54, 58, 1, 0, .60), (99, 54, 58, 1, 0, .60),
        (109, 49, 58, 1, 0, .62), (603, 50, 58, 1, 0, .61),
        (623, 51, 59, 1, 0, .58), (641, 50, 58, 1, 0, .60),
    ], 114)
    axial(coll, "Satin front collar", polished, [
        (30, 44, 43, -10, 0, .71), (34, 52, 50, -9, 0, .66),
        (41, 55, 51, -9, 0, .67), (91, 55, 51, -9, 0, .67),
        (103, 52, 48, -9, 0, .67),
    ], 113)
    axial(coll, "Closed muzzle shadow", recess, [
        (29, 26, 26, 0, 0, 1), (31, 29, 29, 0, 0, 1), (34, 29, 29, 0, 0, 1),
    ], 98)
    body("Tapered sight rib", steel, [(43, 53), (52, 39), (113, 39), (157, 40), (205, 55),
                                    (613, 55), (627, 58), (625, 69), (70, 67), (46, 64)], 27, .021, 0)
    body("Front sight", graphite, [(47, 40), (54, 17), (111, 17), (117, 39), (105, 47), (46, 47)], 16, .05, 0)
    body("Front sight insert", red, [(59, 15.5), (102, 15.5), (106, 25), (57, 25)], 16.5, .08, 0)

    body("Top strap and rear contour", steel, [
        (621, 68), (629, 54), (661, 54), (682, 47), (888, 46), (920, 37), (941, 40),
        (952, 69), (961, 111), (982, 142), (1011, 166), (1040, 179), (1049, 204),
        (1031, 241), (1008, 266), (973, 288), (940, 316), (927, 299), (909, 269),
        (912, 203), (908, 114), (895, 77), (706, 74), (698, 86), (650, 87), (627, 80),
    ], 48, .045, 3)
    body("Front frame shoulder", steel, [(624, 56), (666, 56), (692, 62), (703, 81),
                                        (703, 214), (692, 260), (679, 273), (642, 273), (642, 227),
                                        (625, 186), (624, 143)], 55, .058, 3)
    body("Lower frame scallop", steel, [
        (650, 210), (707, 218), (884, 215), (909, 209), (928, 236), (926, 293),
        (910, 285), (878, 265), (817, 263), (787, 272), (773, 290), (756, 282),
        (728, 269), (669, 272), (647, 264),
    ], 51, .054, 3)
    axial(coll, "Cylinder front seam", darker, [(694, 66, 68, 0, 0, 1), (705, 70, 73, 0, 0, 1),
                                                (716, 70, 73, 0, 0, 1)], 149)
    cylinder = [
        (705, 62, 67, 0, 0, 1), (707, 70, 74, 0, 0, 1), (713, 75, 77, 0, 0, 1),
        (719, 76, 78, 0, 11, 1), (733, 76, 78, 0, 21, 1), (763, 76, 78, 0, 22, 1),
        (790, 76, 78, 0, 20, 1), (808, 76, 78, 0, 14, 1), (822, 76, 78, 0, 7, 1),
        (829, 76, 78, 0, 2, 1), (838, 76, 78, 0, 0, 1), (888, 76, 78, 0, 0, 1),
        (894, 73, 75, 0, 0, 1), (899, 67, 68, 0, 0, 1),
    ]
    axial(coll, "Fluted display cylinder", fluted, cylinder, 148, segments=100, flutes=5)
    axial(coll, "Cylinder rear seam", recess, [(895, 68, 69, 0, 0, 1),
                                                (905, 61, 68, 0, 0, 1), (920, 55, 63, 0, 0, 1)], 149)

    sweep(coll, "Rounded trigger guard", polished,
          [(770, 285, 1.15), (803, 265, 1), (849, 260, .9), (900, 270, 1), (925, 303, 1.05),
           (919, 342, 1.05), (894, 367, .87), (850, 370, .85), (801, 356, .9), (777, 334, 1.0)], 5.8, 21, closed=True)
    sweep(coll, "Curved trigger face", steel, [(854, 267, 1.5), (869, 290, 1.5), (872, 312, 1.22),
                                               (857, 336, .9), (834, 349, .52)], 6.6, 12)
    body("Rear spur", steel, [(961, 128), (977, 121), (993, 126), (1010, 115),
                            (1034, 111), (1038, 119), (1021, 123), (997, 143), (979, 147)], 14, .11, 3)
    body("Rear sight rail", graphite, [(879, 46), (900, 42), (912, 34), (941, 31), (951, 43),
                                       (945, 58), (929, 55), (920, 48)], 24, .05, 0)
    body("Rear sight left ear", graphite, [(926, 41), (932, 23), (941, 23), (947, 44), (941, 53), (929, 52)], 7, .11, 3)
    profile(coll, "Rear sight right ear", graphite, [(926, 41), (932, 23), (941, 23), (947, 44),
            (941, 53), (929, 52)], rounded_layers(7, .11, 21), 3)
    # Keep the backsight notch open and mirror the two raised wings.
    bpy.data.objects["Rear sight left ear"].location.x = -21*UNIT

    grip = [
        (1019, 182), (1044, 177), (1082, 185), (1090, 223), (1112, 263),
        (1150, 339), (1186, 420), (1213, 490), (1218, 516), (1200, 531),
        (1155, 541), (1111, 543), (1066, 533), (1055, 519), (1047, 499),
        (1027, 480), (1030, 464), (1030, 444), (1020, 425), (1009, 412),
        (1014, 389), (1009, 369), (990, 352), (967, 349), (939, 354),
        (934, 341), (937, 317), (946, 286), (989, 266), (1010, 246), (1021, 221),
    ]
    profile(coll, "Sculpted wraparound grip", rubber, grip,
            [(-46, .71), (-44, .83), (-39, .93), (-29, .987), (-13, 1),
             (13, 1), (29, .987), (39, .93), (44, .83), (46, .71)], 4,
            ((1, .13, .15), (2, -.14, .19)))

    for side in (-1, 1):
        label = "L" if side == 1 else "R"
        profile(coll, f"Shroud inset {label}", recess, capsule(461, 629, 133, 158),
                rounded_layers(2.1, .12, side*49), 4)
        sweep(coll, f"Shroud inset highlight {label}", darker, [(484, 147, 1), (524, 147, 1),
                          (579, 147, 1), (625, 147, 1)], 4.0, 1.7, side*52)
        for i, u in enumerate((46, 67, 88)):
            outline = [(u-5, 83), (u-1, 78), (u+5, 79), (u+7, 85), (u+6, 103),
                       (u+2, 107), (u-4, 105), (u-6, 100)]
            profile(coll, f"Collar shadow {label}{i+1}", recess, outline,
                    rounded_layers(1.55, .07, side*55.2), 3)
        release = [(931, 179), (949, 170), (971, 169), (989, 178), (1001, 190),
                   (996, 201), (978, 201), (951, 197), (935, 192)]
        profile(coll, f"Side latch accent {label}", darker, release, rounded_layers(4, .09, side*48), 3)
        for i in range(5):
            u, v = 974 + 3.4*i, 178 + 2.2*i
            sweep(coll, f"Latch grooves {label}{i+1}", steel, [(u, v, .6), (u-4, v+11, 1),
                   (u-6, v+14, .4)], .8, .45, side*52)
        for u, v, radius, depth in ((953, 185, 8.0, 53.1), (967, 160, 5.2, 47.5), (940, 45, 5, 25)):
            outline = [(u+radius*cos(i*pi/8), v+radius*sin(i*pi/8)) for i in range(16)]
            profile(coll, f"Recessed hardware accent {label}", polished, outline,
                    rounded_layers(1.2, .12, side*depth), 0)
            sweep(coll, f"Hardware slot {label}", recess, [(u-radius*.63, v+radius*.25, 1),
                  (u+radius*.63, v-radius*.25, 1)], .8, .35, side*(depth+1.2))

    return coll


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--reference", type=Path)
    parser.add_argument("--asset-dir", type=Path, default=PROJECT / "resources/weapons" / STEM)
    parser.add_argument("--review-dir", type=Path, default=PROJECT / "generated/weapon-models" / STEM)
    parser.add_argument("--samples", type=int, default=48)
    parser.add_argument("--review-only", action="store_true")
    parser.add_argument("--geometry-only", action="store_true")
    args = parser.parse_args(sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else [])
    export_asset(build_revolver(), args.asset_dir.resolve(), args.review_dir.resolve(),
                 args.reference, STEM, args.samples, args.review_only, (20, 8, 1230, 549),
                 group_for=lambda obj: "Cylinder_" if obj.name.startswith(("Cylinder ", "Fluted display cylinder")) else "",
                 geometry_only=args.geometry_only)


if __name__ == "__main__":
    main()
