"""Generate editable connected Tank, Shooter and Fast variants and runtime snapshots.

Usage (Blender 5): blender --factory-startup -b -t 2 --python-exit-code 1 --python tools/blender/create_phase2_enemy_variants.py
Pass -- --overwrite to replace only these generated files.
"""
import argparse
import json
import importlib.util
import math
import sys
import tempfile
from pathlib import Path

import bpy
from mathutils import Vector
from mathutils.bvhtree import BVHTree

ROOT = Path(__file__).resolve().parents[2]
ASSETS = ROOT / 'resources' / 'enemy' / 'boss'
TEXTURE = 'resources/enemy/boss/phase2-variant-palette.png'
spec = importlib.util.spec_from_file_location('yanenemy_phase2_exporter', ROOT / 'Tools/blender/yanengine_enemy_parts.py')
addon = importlib.util.module_from_spec(spec)
sys.modules[spec.name] = addon
spec.loader.exec_module(addon)

HP = {
    'tank': {'Body': 275, 'LeftArm': 110, 'RightArm': 110, 'LeftLeg': 100, 'RightLeg': 100},
    'shooter': {'Head': 38, 'Body': 135, 'LeftArm': 46, 'RightArm': 46, 'LeftLeg': 52, 'RightLeg': 52},
    'fast': {'Head': 40, 'Body': 110, 'LeftArm': 46, 'RightArm': 46, 'LeftLeg': 48, 'RightLeg': 48},
}
PALETTE = [
    (255, 255, 255), (156, 161, 169), (32, 39, 52), (236, 235, 218),
    (62, 106, 124), (103, 134, 148), (203, 217, 222), (109, 127, 134),
]
WIDTH = len(PALETTE) * 8


def clamp(x):
    return min(1., max(0., x))


def mix(a, b, t):
    return a + (b - a) * t


def uv_swatch(index):
    # At least three texels from a boundary so bilinear sampling never bleeds.
    return [(8 * index + 4) / WIDTH, .5]


def save_palette(path):
    image = bpy.data.images.new('Enemy Variant Palette', width=WIDTH, height=8, alpha=False)
    # Image pixels are linear; the PNG serializer encodes to sRGB.
    def linear(srgb):
        c = srgb / 255
        return c / 12.92 if c <= .04045 else ((c + .055) / 1.055) ** 2.4
    row = [v for rgb in PALETTE for _ in range(8) for v in (*map(linear, rgb), 1.)]
    image.pixels.foreach_set(row * 8)
    image.filepath_raw = str(path)
    image.file_format = 'PNG'
    image.save()
    bpy.data.images.remove(image)


def tank_shape(p):
    x, y, z = p
    span = abs(z)
    arm = clamp((span - .251) / .77)
    side = -1 if z < 0 else 1
    # Artwork stays in T bind pose: the game's shoulder transform lowers it.
    wide = 1.48 + .25 * clamp((y - 1.20) / .83)
    height = y * 1.24 + .032
    width = side * (min(span, .252) * wide + max(0, span - .252) * 1.49)
    muscle = math.sin(arm * math.pi * .85) * .19
    return (x * (2.44 if y > 1.2 else 1.72) * (1 + .69 * arm) - .07 * arm,
            height + (y - 1.965) * muscle * 8.5, width)


def shooter_shape(p):
    x, y, z = p
    span = abs(z)
    arm = clamp((span - .252) / .77)
    side = -1 if z < 0 else 1
    # Stretch the neck/head and keep contact rings connected.
    neck = clamp((y - 1.90) / .23)
    vertical = .023 + 1.30 * y + .22 * neck
    width = side * (min(span, .252) * .77 + max(0, span - .252) * 1.65)
    return (x * mix(.80, 1.13, clamp((y - 2.04) / .32)) - .15 * arm,
            vertical, width)


def fast_shape(p):
    x, y, z = p
    span = abs(z)
    side = -1 if z < 0 else 1
    # The Normal spine unrolls along the travel axis; chest and hips curve up
    # into a bridge, with the head tucked down below the front shoulder.
    hip, shoulder = 1.232, 1.984
    spine = clamp((y - hip) / (shoulder - hip))
    axis = mix(.62, -.59, spine)
    deck = .78 + .42 * math.sin(math.pi * spine)
    low = clamp((hip - y) / hip)
    high = clamp((y - shoulder) / .50)
    out_x = axis + x * .42 + .52 * low - .36 * high
    out_y = (deck + x * .58) * (1. - low) + low * .064 - .31 * high
    out_z = z * 1.44 + side * .20 * low * clamp((span - .006) / .10)
    if span > .252 and 1.87 < y < 2.045:
        stretch = clamp((span - .252) / .765)
        out_z = side * (.252 * 1.44 + .22 * stretch)
        out_y = mix(out_y, .055 + x * .08, stretch)
        out_x -= .41 * stretch
        out_x += .19 * math.sin(stretch * math.pi)
    return (out_x, out_y, out_z)


SHAPES = {'tank': tank_shape, 'shooter': shooter_shape, 'fast': fast_shape}


class Builder:
    def __init__(self, variant):
        self.variant = variant
        self.face = 0
        self.parts = []
        self.texture = TEXTURE

    def part(self, name, role, hp, fatal=False):
        part = dict(name=name, role=role, localHp=hp, sharedHpGroup='',
                    sharedDamageRate=1., breakable=True, deathOnZero=fatal,
                    bulletCollision=True, faces=[], triangles=[])
        self.parts.append(part)
        return part

    def triangle(self, part, points, swatch=0, center=None, orientation_hint=None):
        points = [Vector(p) for p in points]
        n = (points[1] - points[0]).cross(points[2] - points[0])
        if n.length_squared <= 1e-16:
            raise ValueError(f'Degenerate triangle in {self.variant}:{part["name"]}')
        desired = sum(points, Vector()) / 3 - center if center is not None else orientation_hint
        if desired is not None and desired.dot(n) < 0:
            points.reverse()
            n.negate()
        n.normalize()
        texcoord = uv_swatch(swatch)
        vertices = [dict(p=list(p), n=list(n), uv=texcoord) for p in points]
        part['faces'].append(self.face)
        part['triangles'].append(dict(face=self.face, vertices=vertices))
        self.face += 1

    def transform(self, normal):
        for base in normal['parts']:
            name = base['name']
            if name not in HP[self.variant]:
                continue
            part = self.part(name, base['role'], HP[self.variant][name],
                             name == 'Body' or (name == 'Head' and self.variant == 'fast'))
            for tri in base['triangles']:
                vertices = tri['vertices']
                self.triangle(part, [SHAPES[self.variant](v['p']) for v in vertices])

    def ellipsoid(self, part, center, radius, swatch, rings=5, sides=10):
        center = Vector(center)
        r = Vector(radius)
        south, north = center + Vector((0, -r.y, 0)), center + Vector((0, r.y, 0))
        points = []
        for ring in range(1, rings):
            phi = math.pi * (ring / rings - .5)
            row = []
            for k in range(sides):
                theta = 2 * math.pi * k / sides
                row.append(center + Vector((r.x * math.cos(phi) * math.cos(theta),
                                            r.y * math.sin(phi),
                                            r.z * math.cos(phi) * math.sin(theta))))
            points.append(row)
        for i in range(sides):
            j = (i + 1) % sides
            self.triangle(part, [south, points[0][i], points[0][j]], swatch, center)
            for row in range(len(points) - 1):
                a, b = points[row], points[row + 1]
                self.triangle(part, [a[i], b[i], b[j]], swatch, center)
                self.triangle(part, [a[i], b[j], a[j]], swatch, center)
            self.triangle(part, [north, points[-1][i], points[-1][j]], swatch, center)

    def eye(self, name, center, radius, hp):
        x, y, z = center
        d, h, w = radius
        part = self.part(name, 'Generic', hp)
        # Bulging eyes rather than decals: each destroys with its own mesh / hitbox.
        self.ellipsoid(part, center, radius, 1, 4, 10)
        self.ellipsoid(part, (x-d*.68, y, z), (d*.54, h*.74, w*.76), 3, 4, 10)
        self.ellipsoid(part, (x-d*1.12, y, z), (d*.26, h*.48, w*.30), 2, 4, 8)

    def decorate(self):
        if self.variant == 'tank':
            for label, side in [('l', 1), ('r', -1)]:
                self.eye('eye_' + label, (-.41, 1.86, .17 * side),
                         (.115, .139, .142), 24)
                part = self.part('ear_' + label, 'Generic', 30)
                self.ellipsoid(part, (-.026, 2.53, .375 * side), (.17, .22, .103), 1)
                self.ellipsoid(part, (-.153, 2.56, .395 * side), (.057, .148, .070), 7)
        elif self.variant == 'shooter':
            # Separate hit regions on the detachable head. Slots are intentionally
            # vertically staggered so the narrow silhouette remains legible.
            self.eye('eye_l', (-.213, 3.218, .108), (.057, .075, .056), 14)
            self.eye('eye_r', (-.213, 3.218, -.108), (.057, .075, .056), 14)
            self.eye('eye_center', (-.177, 3.360, 0.), (.065, .089, .064), 18)
        else:
            part = self.part('fluid_organ', 'Generic', 38)
            self.ellipsoid(part, (-.06, 1.18, 0.), (.43, .24, .25), 4, 5, 12)
            self.ellipsoid(part, (-.12, 1.35, 0.), (.28, .13, .165), 5, 4, 10)
            for z in (-.113, .113):
                self.ellipsoid(part, (.14, 1.208, z), (.20, .125, .106), 6, 4, 8)

    def document(self):
        return dict(version=1, coordinateSystem='yanengine', texture=self.texture,
                    hpGroups=[], parts=self.parts)


def verify_exposed_parts(variant, document):
    # Probe the modeled weak points from the same side players see. A correct
    # assignment alone won't catch an eye buried inside the torso or head.
    rays = {
        'tank': {
            'eye_l': ((-3, 1.86, .17), (1, 0, 0)),
            'eye_r': ((-3, 1.86, -.17), (1, 0, 0)),
            'ear_l': ((-3, 2.68, .395), (1, 0, 0)),
            'ear_r': ((-3, 2.68, -.395), (1, 0, 0)),
        },
        'shooter': {
            'eye_l': ((-3, 3.218, .108), (1, 0, 0)),
            'eye_r': ((-3, 3.218, -.108), (1, 0, 0)),
            'eye_center': ((-3, 3.360, 0.), (1, 0, 0)),
        },
        'fast': {'fluid_organ': ((-.12, 5, 0.), (0, -1, 0))},
    }
    points, faces, names = [], [], []
    for part in document['parts']:
        for triangle in part['triangles']:
            first = len(points)
            points.extend(vertex['p'] for vertex in triangle['vertices'])
            faces.append((first, first + 1, first + 2))
            names.append(part['name'])
    tree = BVHTree.FromPolygons(points, faces, all_triangles=True)
    for expected, (start, direction) in rays[variant].items():
        _, _, idx, _ = tree.ray_cast(Vector(start), Vector(direction))
        hit = names[idx] if idx is not None else None
        if hit != expected:
            raise RuntimeError(f'{variant}:{expected} is not exposed (first hit={hit})')


def verify_roundtrip(obj, original):
    """Write via the normal Blender exporter and check topology / part metadata."""
    with tempfile.TemporaryDirectory(prefix='phase2-enemy-verify-') as folder:
        written = addon.export_asset(obj, Path(folder) / 'roundtrip.enemy.json')
    fields = ('name', 'role', 'localHp', 'breakable', 'deathOnZero')
    def signature(doc):
        return {part['name']: (tuple(part[key] for key in fields),
                               len(part['faces']), len(part['triangles'])) for part in doc['parts']}
    if signature(written) != signature(original):
        raise RuntimeError('Blender round trip lost a part, face, or its metadata')
    if written['texture'] != original['texture']:
        raise RuntimeError('Blender round trip lost the palette')
    return written


def export_shooter_alarm(document, path):
    # The torso eye is auxiliary vision and remains on Shooter after throwing.
    parts = [part for part in document['parts'] if part['name'] in {'Head', 'eye_l', 'eye_r'}]
    triangles = [tri for part in parts for tri in part['triangles']]
    positions = [vertex['p'] for tri in triangles for vertex in tri['vertices']]
    lo, hi = [min(p[i] for p in positions) for i in range(3)], [max(p[i] for p in positions) for i in range(3)]
    offset = ((lo[0] + hi[0]) / 2, lo[1], (lo[2] + hi[2]) / 2)
    result = Builder('shooter')
    body = result.part('Body', 'Body', 34, True)
    for i, tri in enumerate(triangles):
        body['faces'].append(i)
        body['triangles'].append(dict(face=i, vertices=[
            {**vertex, 'p': [vertex['p'][axis] - offset[axis] for axis in range(3)]}
            for vertex in tri['vertices']]))
    addon.write_asset(path, result.document())
    print('shooter alarm dimensions:', tuple(round(hi[i] - lo[i], 3) for i in range(3)))


def main():
    args = argparse.ArgumentParser()
    args.add_argument('--overwrite', action='store_true')
    opts = args.parse_args(sys.argv[sys.argv.index('--') + 1:] if '--' in sys.argv else [])
    normal = json.loads((ASSETS / 'normal.enemy.json').read_text(encoding='utf-8'))
    alarm = ASSETS / 'phase2-shooter-alarm.enemy.json'
    paths = [ROOT / TEXTURE, alarm]
    for variant in SHAPES:
        paths.extend((ASSETS / f'phase2-{variant}.enemy.json', ASSETS / f'phase2-{variant}-edit.blend'))
    if not opts.overwrite:
        for path in paths:
            if path.exists():
                raise FileExistsError(f'{path} already exists; pass -- --overwrite to regenerate')
    for index, variant in enumerate(SHAPES):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.context.preferences.filepaths.save_version = 0
        addon.register()
        if index == 0:
            save_palette(ROOT / TEXTURE)
        model = Builder(variant)
        model.transform(normal)
        model.decorate()
        document = model.document()
        verify_exposed_parts(variant, document)
        snapshot = ASSETS / f'phase2-{variant}.enemy.json'
        addon.write_asset(snapshot, document)
        if variant == 'shooter':
            export_shooter_alarm(document, alarm)
        obj, = addon.import_asset(bpy.context, snapshot)
        obj.name = f'Phase 2 {variant.title()}'
        obj.data.name = obj.name
        verify_roundtrip(obj, document)
        bpy.ops.file.pack_all()
        bpy.ops.wm.save_as_mainfile(filepath=str(ASSETS / f'phase2-{variant}-edit.blend'), compress=True)
        print(f'{variant}: {len(obj.data.vertices)} welded vertices, {len(obj.data.polygons)} faces, '
              f'{len(document["parts"])} parts')
        addon.unregister()


if __name__ == '__main__':
    main()

