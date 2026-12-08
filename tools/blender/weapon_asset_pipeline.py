"""Shared export and review studio for Blender-generated weapon display assets."""

from pathlib import Path
from itertools import product
import json
import struct
import zlib

import bpy
import numpy as np
from bpy_extras.object_utils import world_to_camera_view
from mathutils import Vector


REVIEW_RESOLUTIONS = {"side": (1400, 760), "oblique": (1320, 850), "fps": (1280, 720)}


def aim(obj, target):
    obj.rotation_euler = (Vector(target) - obj.location).to_track_quat("-Z", "Y").to_euler()


def softbox(collection, name, location, target, energy, size, height):
    light = bpy.data.lights.new(name, "AREA")
    light.energy, light.shape, light.size, light.size_y = energy, "RECTANGLE", size, height
    obj = bpy.data.objects.new(name, light)
    collection.objects.link(obj)
    obj.location = location
    aim(obj, target)


def configure_review_render(scene):
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.use_denoising = True
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.film_transparent = True
    scene.view_settings.view_transform = "AgX"


def build_studio(bounds, size=1.0, side_sign=1, fps_eye=(.18, .61, .18),
                 fps_target=(.075, -.35, .075), oblique_eye=(1.0, -.67, .43)):
    lower, upper = bounds
    center = (lower + upper) / 2
    length = upper.y - lower.y
    studio = bpy.data.collections.new("Review studio")
    scene = bpy.context.scene
    scene.collection.children.link(studio)
    configure_review_render(scene)
    scene.world = bpy.data.worlds.new("Review ambient light")
    scene.world.use_nodes = True
    scene.world.node_tree.nodes["Background"].inputs["Color"].default_value = (.34, .36, .4, 1)
    scene.world.node_tree.nodes["Background"].inputs["Strength"].default_value = .25
    lights = [
        ("Upper strip", (.48, -.10, .52), 18, .85, .17),
        ("Side strip", (.56, .08, .12), 3.8, .82, .075),
        ("Lower bounce", (.32, -.02, -.57), 7, .85, .18),
        ("Back edge", (-.42, -.23, .33), 11, .55, .25),
        ("Rear fill", (.10, .56, .21), 4, .37, .22),
    ]
    for name, offset, power, width, height in lights:
        softbox(studio, name, center + Vector(offset) * size, center,
                power * size ** 2, width * size, height * size)
    views = {
        "side": ((1.30 * side_sign, 0, 0), center, 0),
        "oblique": (oblique_eye, center, 66),
        "fps": (fps_eye, center + Vector(fps_target) * size, 36),
    }
    cameras = {}
    for name, (offset, target, lens) in views.items():
        camera = bpy.data.cameras.new(name)
        obj = bpy.data.objects.new(name, camera)
        studio.objects.link(obj)
        obj.location = center + Vector(offset) * size
        aim(obj, target)
        camera.clip_start = .025
        if lens:
            camera.lens = lens
        else:
            camera.type = "ORTHO"
            camera.ortho_scale = length * 1.14
        cameras[name] = (obj, *REVIEW_RESOLUTIONS[name])
    return cameras


def load_studio(source):
    """Reuse the saved cameras and lighting without reframing to the new bounds."""
    with bpy.data.libraries.load(str(source),link=False) as (_, imported):
        imported.collections = ["Review studio"]
        imported.worlds = ["Review ambient light"]
    studio = imported.collections[0]
    scene = bpy.context.scene
    scene.collection.children.link(studio)
    scene.world = imported.worlds[0]
    configure_review_render(scene)
    return {name: (studio.objects[name],*size) for name,size in REVIEW_RESOLUTIONS.items()}


def model_bounds(objects):
    depsgraph = bpy.context.evaluated_depsgraph_get()
    corners = [obj.matrix_world @ Vector(corner)
               for obj in objects for corner in obj.evaluated_get(depsgraph).bound_box]
    return tuple(Vector(fn(v[axis] for v in corners) for axis in range(3)) for fn in (min, max))


def frame_review_views(cameras, bounds):
    """Center the complete model and leave a border while retaining each viewing angle."""
    scene = bpy.context.scene
    lower, upper = bounds
    center = (lower + upper) / 2
    corners = [Vector(coords) for coords in product(*zip(lower, upper))]
    for camera, width, height in cameras.values():
        scene.render.resolution_x, scene.render.resolution_y = width, height
        back = camera.rotation_euler.to_matrix() @ Vector((0,0,1))
        distance = max((camera.location - center).length, .20)
        for _ in range(24):
            camera.location = center + distance * back
            bpy.context.view_layer.update()
            projected = [world_to_camera_view(scene, camera, corner) for corner in corners]
            if all(.075 <= point.x <= .925 and .075 <= point.y <= .925 and
                   point.z > camera.data.clip_start for point in projected):
                break
            if camera.data.type == "ORTHO":
                camera.data.ortho_scale *= 1.10
            else:
                distance *= 1.12
        else:
            raise ValueError(f"Unable to frame the complete model with the {camera.name} camera")


def triangles(objects):
    depsgraph = bpy.context.evaluated_depsgraph_get()
    total = 0
    for obj in objects:
        evaluated = obj.evaluated_get(depsgraph)
        mesh = evaluated.to_mesh()
        mesh.calc_loop_triangles()
        total += len(mesh.loop_triangles)
        evaluated.to_mesh_clear()
    return total


def configure_viewport(bounds, size):
    lower, upper = bounds
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type != "VIEW_3D":
                continue
            space = area.spaces.active
            space.region_3d.view_location = (lower + upper) / 2
            space.region_3d.view_rotation = Vector((-1, .64, -.28)).to_track_quat("-Z", "Y")
            space.region_3d.view_distance = size
            space.overlay.show_overlays = False
            space.shading.type = "MATERIAL"


def mesh_batches(objects, group_for=None):
    """Create temporary meshes grouped by surface material for the game renderer."""
    export_collection = bpy.data.collections.new("glTF export")
    bpy.context.scene.collection.children.link(export_collection)
    groups = {}
    for obj in objects:
        copy = obj.copy()
        copy.data = obj.data.copy()
        export_collection.objects.link(copy)
        group = group_for(obj) if group_for else ""
        groups.setdefault((group, tuple(obj.data.materials)), []).append(copy)
    batches = []
    for (prefix, materials), group in groups.items():
        bpy.ops.object.select_all(action="DESELECT")
        for obj in group:
            obj.select_set(True)
        active = group[0]
        bpy.context.view_layer.objects.active = active
        if len(group) > 1:
            bpy.ops.object.join()
        if len(materials) == 1:
            active.name = prefix + materials[0].name
        batches.append(active)
    return export_collection, batches


def render_review_views(cameras, review_dir, samples):
    scene = bpy.context.scene
    scene.cycles.samples = samples
    review_dir.mkdir(parents=True, exist_ok=True)
    for name, (camera, width, height) in cameras.items():
        scene.camera = camera
        scene.render.resolution_x, scene.render.resolution_y = width, height
        scene.render.filepath = str(review_dir / f"{name}.png")
        bpy.ops.render.render(write_still=True)


def export_asset(model, asset_dir, review_dir, source_path, stem, samples, review_only,
                 reference_box=None, *, studio_options=None, background=None, thumbnail_srgb=False,
                 reference_view="side", comparison_background=(1,1,1), studio_source=None,
                 frame_views=None, group_for=None, geometry_only=False):
    objects = list(model.objects)
    if geometry_only:
        export_geometry(objects, asset_dir, stem, group_for)
        return
    bounds = model_bounds(objects)
    studio_options = studio_options or {}
    cameras = load_studio(studio_source) if studio_source else build_studio(bounds, **studio_options)
    if frame_views:
        frame_views(cameras, bounds)
    scene = bpy.context.scene
    render_review_views(cameras, review_dir, samples)
    if source_path:
        compare_views(source_path, review_dir / f"{reference_view}.png", review_dir / "comparison.png",
                      reference_box, comparison_background)
    if not review_only:
        asset_dir.mkdir(parents=True, exist_ok=True)
        thumbnail(review_dir / "oblique.png", asset_dir / "preview.png", thumbnail_srgb)
    for name in cameras:
        backdrop(review_dir / f"{name}.png", background)
    if review_only:
        return

    export_geometry(objects, asset_dir, stem, group_for)
    scene.camera = cameras["oblique"][0]
    scene.render.resolution_x, scene.render.resolution_y = cameras["oblique"][1:]
    scene.render.filepath = "//oblique.png"
    bpy.ops.object.select_all(action="DESELECT")
    configure_viewport(bounds, studio_options.get("size", 1.0))
    bpy.context.preferences.filepaths.save_version = 0
    bpy.ops.wm.save_as_mainfile(filepath=str(review_dir / f"{stem}.blend"))


def export_geometry(objects, asset_dir, stem, group_for):
    asset_dir.mkdir(parents=True, exist_ok=True)
    studio_export, batches = mesh_batches(objects, group_for)
    bpy.ops.object.select_all(action="DESELECT")
    for obj in batches:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = batches[0]
    gltf_path = asset_dir / f"{stem}.gltf"
    bpy.ops.export_scene.gltf(
        filepath=str(gltf_path), export_format="GLTF_SEPARATE", use_selection=True,
        export_yup=True, export_apply=True, export_animations=False,
    )
    document = json.loads(gltf_path.read_text(encoding="utf-8"))
    triangle_count = triangles(objects)
    exported_triangles = sum(document["accessors"][p["indices"]]["count"] // 3
                             for mesh in document["meshes"] for p in mesh["primitives"])
    assert exported_triangles == triangle_count, (exported_triangles, triangle_count)
    for entry in document.get("buffers", []) + document.get("images", []):
        assert (asset_dir / entry["uri"]).is_file(), entry["uri"]
    for obj in batches:
        bpy.data.objects.remove(obj, do_unlink=True)
    bpy.data.collections.remove(studio_export)
    for data in list(bpy.data.meshes):
        if data.users == 0:
            bpy.data.meshes.remove(data)
    lower, upper = model_bounds(objects)
    print(f"ASSET {stem}: {len(objects)} editable meshes, {len(document['meshes'])} glTF meshes, "
          f"{triangle_count} triangles, "
          f"Blender bounds {tuple(round(v, 4) for v in upper - lower)}", flush=True)


def read_pixels(path):
    image = bpy.data.images.load(str(path), check_existing=False)
    width, height = image.size
    values = np.empty(width * height * 4, dtype=np.float32)
    image.pixels.foreach_get(values)
    bpy.data.images.remove(image)
    return values.reshape(height, width, 4)[::-1].copy()


def write_pixels(path, values):
    height, width, _ = values.shape
    image = bpy.data.images.new(path.stem, width=width, height=height, alpha=True)
    image.pixels.foreach_set(np.ascontiguousarray(values[::-1]).ravel())
    image.filepath_raw, image.file_format = str(path), "PNG"
    image.save()
    bpy.data.images.remove(image)


def thumbnail(path, output, tag_srgb):
    pixels = read_pixels(path)[::2, ::2]
    write_pixels(output, pixels)
    if tag_srgb:
        # Blender writes display-referred thumbnail pixels. Tag the PNG so WIC
        # chooses an sRGB texture view before the editor composites the image.
        data = output.read_bytes()
        chunk = b"sRGB\x00"
        ihdr_end = 8 + 12 + struct.unpack_from(">I", data, 8)[0]
        marker = struct.pack(">I", 1) + chunk + struct.pack(">I", zlib.crc32(chunk))
        output.write_bytes(data[:ihdr_end] + marker + data[ihdr_end:])


def backdrop(path, background):
    pixels = read_pixels(path)
    height, width, _ = pixels.shape
    x = np.linspace(-1, 1, width)[None, :]
    y = np.linspace(-1, 1, height)[:, None]
    glow = np.clip(1 - .5 * x*x - .5 * y*y, 0, 1)
    base, contrast = background or (.055, .10)
    floor = (base + contrast * glow)[:, :, None] * np.array([.85, .94, 1.08])
    pixels[:, :, :3] = pixels[:, :, :3] * pixels[:, :, 3:4] + floor * (1-pixels[:, :, 3:4])
    pixels[:, :, 3] = 1
    write_pixels(path, pixels)


def compare_views(reference, render, output, reference_box, background):
    """Align the two views at equal width."""
    source = read_pixels(reference)
    side = read_pixels(render)
    if reference_box:
        x0, y0, x1, y1 = reference_box
        source = source[y0:y1, x0:x1]
    rows, cols = np.where(side[:, :, 3] > .5)
    side = side[rows.min():rows.max()+1, cols.min():cols.max()+1]
    target_width = source.shape[1]
    target_height = round(side.shape[0] * target_width / side.shape[1])
    side = side[np.linspace(0, side.shape[0]-1, target_height).astype(int)][:,
                np.linspace(0, side.shape[1]-1, target_width).astype(int)]
    side[:, :, :3] = side[:, :, :3] * side[:, :, 3:4] + np.asarray(background) * (1 - side[:, :, 3:4])
    side[:, :, 3] = 1
    separator = np.full((4, target_width, 4), (.30, .32, .34, 1), dtype=np.float32)
    row = np.ones((30, target_width, 4), dtype=np.float32)
    stacked = np.concatenate((row, source, row, separator, row, side, row))
    write_pixels(output, np.pad(stacked, ((0, 0), (30, 30), (0, 0)), constant_values=1))
