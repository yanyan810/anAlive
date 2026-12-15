"""Build the original anAlive pickup set, in Blender's background mode.
blender --background --factory-startup --python-exit-code 1 --python Tools/blender/create_throwable_models.py
The art uses normalized coordinates (+Z up in Blender, +Y up in glTF). No external assets.
"""
from math import cos, sin, tau, pi
from pathlib import Path
import json

import bpy
from mathutils import Vector, Matrix

if not bpy.app.background:
    raise RuntimeError("Run in a fresh background session, not an open editing session")
root = Path(__file__).resolve().parents[2]
folder = root / "resources" / "throwables"
folder.mkdir(exist_ok=True)
palette = {d["id"]: d["visual"]["color"] for d in json.loads(
    (root / "resources/Data/throwables.json").read_text("utf-8"))["items"]}
bpy.ops.wm.read_factory_settings(use_empty=True)


def paint(name, rgb):
    mat = bpy.data.materials.new(name)
    mat.diffuse_color = (*rgb, 1)
    mat.use_nodes = True
    node = mat.node_tree.nodes.get("Principled BSDF")
    node.inputs["Base Color"].default_value = mat.diffuse_color
    return mat


shell = paint("Porcelain", (.83, .87, .89))
black = paint("Obsidian", (.022, .034, .052))
grey = paint("Slate", (.108, .153, .20))
silver = paint("Steel", (.38, .49, .57))
lime, amber, blue = [paint(key, palette[key]) for key in
                     ("corrosive_bottle", "lure_grenade", "burst_dart")]


def piece(mat, vertices, faces, bevel=0):
    mesh = bpy.data.meshes.new(mat.name)
    mesh.from_pydata(vertices, [], faces)
    mesh.update()
    mesh.materials.append(mat)
    obj = bpy.data.objects.new(mat.name, mesh)
    bpy.context.collection.objects.link(obj)
    if bevel:
        mod = obj.modifiers.new("Edge", "BEVEL")
        mod.width, mod.segments = bevel, 2
    return obj


def ring(mat, profile, sides=20, move=(0, 0, 0), axis=(0, 0, 1)):
    """Revolve a bottom-to-top profile into a closed faceted shell."""
    orient = Vector((0, 0, 1)).rotation_difference(Vector(axis))
    pts = [orient @ Vector((r * cos(a), r * sin(a), z)) + Vector(move)
           for z, r in profile for a in (tau * (i + .5) / sides for i in range(sides))]
    faces = [tuple(reversed(range(sides))), tuple(range(len(pts) - sides, len(pts)))]
    for k in range(0, len(pts) - sides, sides):
        for i in range(sides):
            a, b = k + i, k + (i + 1) % sides
            faces.append((a, b, b + sides, a + sides))
    piece(mat, pts, faces)


def badge(mat, polygon, y, depth, angle=0, bevel=0):
    # Cross-section in X/Z counterclockwise, extruded around the central axis.
    n = len(polygon)
    turn = Matrix.Rotation(angle, 3, 'Z')
    pts = [turn @ Vector((x, w, z)) for w in (y - depth/2, y + depth/2) for x, z in polygon]
    faces = [tuple(range(n)), tuple(reversed(range(n, 2*n)))]
    for i in range(n):
        j = (i + 1) % n
        faces.append((i, i+n, j+n, j))
    piece(mat, pts, faces, bevel)


def stripe(mat, x, y, z, w, d, h, angle=0, bevel=0):
    badge(mat, [(x-w/2,z-h/2),(x+w/2,z-h/2),(x+w/2,z+h/2),(x-w/2,z+h/2)],
          y, d, angle, bevel)


def export(name):
    bpy.ops.object.select_all(action="SELECT")
    bpy.context.view_layer.objects.active = bpy.context.selected_objects[0]
    bpy.ops.object.convert(target="MESH")
    bpy.ops.object.join()
    obj = bpy.context.active_object
    obj.name = obj.data.name = name
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.normals_make_consistent(inside=False)
    bpy.ops.object.mode_set(mode="OBJECT")
    bpy.ops.export_scene.gltf(filepath=str(folder / (name + ".gltf")), export_format="GLTF_SEPARATE",
                              export_yup=True, export_animations=False, export_texcoords=False)
    bpy.data.objects.remove(obj, do_unlink=True)


# Faceted reagent flask: glass-green core with droplet medallion and level ticks.
ring(black, [(-1,.42),(-.95,.51),(-.84,.51),(-.79,.47)])
ring(lime, [(-.83,.48),(-.76,.51),(.25,.51),(.36,.48),(.55,.25),(.70,.24)])
ring(shell, [(-.78,.5),(-.74,.525),(-.57,.525),(-.54,.50)])
ring(shell, [(.22,.50),(.24,.526),(.34,.526),(.41,.472),(.55,.30),(.56,.26)])
ring(grey, [(.54,.29),(.58,.32),(.63,.32),(.65,.28)])
ring(black, [(.68,.27),(.71,.35),(.95,.35),(1,.30)], 12)
ring(lime, [(.81,.36),(.865,.36)], 12)
for i in range(2):
    a = i * pi
    badge(black, [(-.26,-.3),(0,-.46),(.26,-.3),(.26,.015),(0,.165),(-.26,.015)],
          .48, .095, a, .017)
    badge(shell, [(-.125,-.225),(-.085,-.30),(0,-.33),(.085,-.30),(.125,-.225),
                  (.10,-.15),(0,.024),(-.10,-.15)], .537, .025, a)
    for j in range(5):
        stripe(grey, 0, .506, -.42 + .125*j, .21 if j%2==0 else .12, .018, .036, a + pi/2)
export("corrosive_bottle")

# Amber sound beacon with a ceramic lower shell and a raised equalizer motif.
ring(black, [(-1,.42),(-.87,.69),(-.57,.86),(.42,.86),(.76,.69),(.9,.48)], 16)
ring(shell, [(-.88,.69),(-.64,.86),(-.56,.89),(-.41,.89),(-.37,.86)], 16)
ring(amber, [(-.32,.875),(-.29,.90),(.27,.9),(.30,.875)], 16)
ring(grey, [(.34,.86),(.4,.91),(.48,.91),(.69,.78),(.73,.69)], 16)
ring(amber, [(.72,.695),(.78,.695),(.9,.58),(.965,.38)], 16)
ring(shell, [(.94,.41),(1,.34)], 16)
for i in range(4):
    a = tau*i/4
    stripe(black, 0, .862, -.01, .61, .11, .58, a, .05)
    for j,h in enumerate([.14, .29, .43, .29, .14]):
        stripe(amber if j!=2 else shell, (j-2)*.103,.926,-.01,.059,.026,h,a)
    stripe(silver,0,.855,.015,.23,.128,.99,a+pi/4,.05)
export("lure_grenade")

# Comet-like, blue and white, with a swept four-point tail.
ring(black, [(-1.8,.115),(-1.70,.19),(-1.42,.19),(-.97,.15),(.87,.15)], 12)
ring(shell, [(-.92,.165),(-.86,.19),(.52,.19),(.6,.165)], 12)
ring(blue, [(.67,.17),(.76,.29),(.96,.29),(1.76,.044),(1.80,.026)], 8)
ring(grey, [(.76,.28),(.82,.30),(.92,.30),(.95,.29)], 8)
for z in (-1.7, -.77, -.59, .26, .41):
    ring(blue, [(z,.196),(z+.074,.196)], 12)
for i in range(4):
    a = i*pi/2
    badge(blue, [(.13,-1.5),(.54,-1.74),(.54,-1.39),(.15,-.80)],0,.092,a,.017)
    badge(shell, [(.16,-1.33),(.53,-1.545),(.53,-1.46),(.16,-1.23)],0,.105,a)
export("burst_dart")

# First-person only. One continuous simplified white mitt and a tapered sleeve.
# The engine mirrors X when importing; the cuff trails off the lower right.
ring(shell,[(-.68,.44),(-.57,.51),(-.05,.49),(.15,.37)],12,(-.38,.12,-.40))
stripe(shell,-.11,.37,-.48,.80,.43,.52,0,.135)
axis = Vector((-.56,.65,-1)).normalized()
for mat,profile in ((grey,[(0,.37),(.13,.4),(.2,.39)]),
                    (shell,[(.16,.39),(.27,.44),(2.5,.61)])):
    ring(mat, profile, 12, (-.47,.17,-.82), axis)
export("grip")
