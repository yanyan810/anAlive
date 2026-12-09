"""Create a fictional, display-only drum-fed auto shotgun."""

import argparse
import json
from math import cos, pi, sin, tan
from pathlib import Path
import struct
import sys
from tempfile import TemporaryDirectory
import zlib

import bpy
import numpy as np
from mathutils import Euler, Matrix, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
from create_revolver import connect_rings, material, mesh, spline
from create_rifles import Prop, capsule
from weapon_asset_pipeline import (REVIEW_RESOLUTIONS, aim, backdrop, export_asset, frame_review_views,
                                  model_bounds, read_pixels, render_review_views, write_pixels)


PROJECT = Path(__file__).resolve().parents[2]
WEAPON_ID = "auto_shotgun"
DISPLAY_LENGTH = 1.30
REFERENCE_SPAN = 992
BARREL_EXTENSION = 72
SKIN_UV = .31
REVIEW_BACKGROUND = (.095,.14)


def packed_srgb_image(name, linear):
    """Convert linear artwork to tagged sRGB PNG before packing it into Blender."""
    height,width,_ = linear.shape
    linear = np.clip(linear,0,1)
    srgb = np.where(linear <= .0031308, linear*12.92, 1.055*linear**(1/2.4)-.055)
    rgb = np.rint(srgb*255).astype(np.uint8).reshape(height,width*3)
    scanlines = np.pad(rgb,((0,0),(1,0))).tobytes()

    def chunk(kind, data):
        payload = kind+data
        return struct.pack(">I",len(data)) + payload + struct.pack(">I",zlib.crc32(payload))

    with TemporaryDirectory(prefix="shotgun-texture-") as directory:
        path = Path(directory) / f"{name}.png"
        path.write_bytes(b"\x89PNG\r\n\x1a\n" +
                         chunk(b"IHDR",struct.pack(">IIBBBBB",width,height,8,2,0,0,0)) +
                         chunk(b"sRGB",b"\x00") + chunk(b"IDAT",zlib.compress(scanlines)) +
                         chunk(b"IEND",b""))
        image = bpy.data.images.load(str(path))
        image.colorspace_settings.name = "sRGB"
        image.pack()
        image.filepath = f"//{path.name}"
    return image


def weathered_finish(name, color, metalness, roughness, seed):
    """Pack a deterministic sRGB base-color tile for Blender and glTF."""
    mat = material(name, color, metalness, roughness)
    rng = np.random.default_rng(seed)
    size = 512
    noise = rng.normal(1, .091 if metalness else .11, (size, size))
    noise = .55*noise + .24*np.roll(noise,1,0) + .21*np.roll(noise,1,1)
    wear = np.zeros((size, size), dtype=np.float32)
    for _ in range(34 if metalness else 12):
        y, x = rng.integers(0, size, 2)
        distance = rng.integers(4, 38)
        slope = rng.uniform(-.55,.55)
        stroke = np.arange(distance)
        v = (y + np.rint(stroke*slope).astype(int)) % size
        u = (x + stroke) % size
        fade = np.sin(np.pi*(stroke+.5)/distance)**.55
        wear[v,u] += fade * rng.uniform(.025,.085 if metalness else .043)
        wear[(v+1)%size,u] += fade * .009
    linear = noise[:,:,None]*color + wear[:,:,None]*np.array([.74,.88,1.0])
    image = packed_srgb_image("shotgun_" + name.lower().replace(" ","_"),linear)
    tree = mat.node_tree
    tex = tree.nodes.new("ShaderNodeTexImage")
    tex.image = image
    shader = tree.nodes["Principled BSDF"]
    tree.links.new(tex.outputs["Color"],shader.inputs["Base Color"])
    shader.inputs["Specular IOR Level"].default_value = .48 if metalness else .29
    return mat


class ShotgunProp(Prop):
    def __init__(self):
        super().__init__("Auto Shotgun", REFERENCE_SPAN, (510,378), 1)
        self.unit = DISPLAY_LENGTH / REFERENCE_SPAN

    def depth_loft(self, name, mat, center, sections, count=72):
        """Lathe the sealed drum skin along the model's lateral axis."""
        vertices = [
            self.point(depth,center[0]+radius*cos(angle),center[1]+radius*sin(angle))
            for depth,radius in sections
            for angle in (i*2*pi/count for i in range(count))
        ]
        faces = connect_rings(count,len(sections))
        caps = len(faces), len(faces)+1
        faces += [tuple(reversed(range(count))), tuple(range(len(vertices)-count,len(vertices)))]
        return mesh(self.collection,name,vertices,faces,mat,caps,self.uv(mat))

    def drum_detail(self, name, mat, center, angles, radius, depth):
        first, last = angles
        inner, outer = radius
        path = [first + (last-first)*i/11 for i in range(12)]
        outer_edge = [(center[0]+outer*cos(t),center[1]+outer*sin(t)) for t in path]
        inner_edge = [(center[0]+inner*cos(t),center[1]+inner*sin(t)) for t in path[::-1]]
        return self.slab(name,mat,outer_edge+inner_edge,.55,.42,depth)


def coat_uv(model):
    """Project small surface marks by face orientation so the top and curved rims keep detail."""
    for obj in model.objects:
        data = obj.data
        if data.uv_layers.active is None:
            continue
        uv = data.uv_layers.active.data
        for poly in data.polygons:
            normal = poly.normal
            projection = max(range(3),key=lambda axis:abs(normal[axis]))
            u, v = ((1,2),(0,2),(1,0))[projection]
            for loop in poly.loop_indices:
                co = data.vertices[data.loops[loop].vertex_index].co
                uv[loop].uv = (co[u] / SKIN_UV, co[v] / SKIN_UV)


def add_fore_end(p, forge, steel, black, rubber, polymer):
    muzzle = [(u-BARREL_EXTENSION,width,height) for u,width,height in
              ((14,10.5,10.5),(16,12.7,12.7),(26,12.7,12.7),(31,11.2,11.2))]
    p.loft("Long external barrel profile",steel,
           muzzle+[(206,11.2,11.2),(217,13.0,13.0),(236,13.0,13.0),(257,11.5,11.5)],215,48)
    p.loft("Sealed muzzle shadow",black,
           [(u-BARREL_EXTENSION,width,height) for u,width,height in
            ((13,7.6,7.6),(14,9.0,9.0),(16,9.0,9.0))],215,44)
    p.loft("Barrel root collar",steel,[(209,14,14),(213,16,16),(228,16,16),(232,14,14)],215,44)
    p.slab("Low chambered fore-end",forge,
           [(225,198),(236,185),(252,182),(453,182),(468,190),(469,245),
            (460,259),(450,269),(260,274),(237,263),(225,250)],31,4.8)
    p.slab("Slim underbody seam",steel,
           [(244,262),(445,256),(450,262),(439,277),(264,281),(245,274)],25.5,2.6)
    p.slab("Vertical grip mounting pad",steel,
           [(277,271),(326,271),(335,277),(328,292),(286,293),(279,284)],21,2.8)
    foregrip = [(289,290),(318,289),(322,306),(321,324),(324,350),(322,381),
                (316,389),(300,392),(285,388),(280,380),(282,361),(284,320)]
    p.slab("Slim vertical grip",polymer,spline(foregrip,3),17.5,4.2)
    for side in (-1,1):
        p.slab("Handguard accessory panel",steel,
               [(248,220),(259,214),(311,214),(320,220),(322,237),(312,243),(259,244),(248,237)],
               2.7,2.2,side*31.4)
        for u in range(262,313,10):
            p.slab("Handguard accessory ridge",steel,
                   [(u,213),(u+4,213),(u+5,239),(u+3,244),(u-1,242)],1.75,.72,side*34.9)
        for u in (346,371,396,421):
            p.slab("Short blind fore-end slot",black,
                   [(u,240),(u+4,236),(u+8,237),(u+9,241),(u,256),(u-4,257),(u-7,254)],
                   .75,.62,side*30.8)
        for y in range(321,379,4):
            p.slab("Vertical grip traction rib",rubber,capsule(289,315,y,y+1.6),
                   .60,.29,side*17.15)


def add_receiver(p, forge, steel, black, trim, rubber, polymer):
    p.slab("Long upper receiver",forge,
           [(448,186),(460,181),(688,181),(709,186),(726,202),(744,210),
            (747,244),(731,263),(709,272),(460,270),(448,260)],35,4.6)
    p.slab("Straight lower receiver",trim,
           [(449,250),(716,251),(733,262),(735,292),(725,310),(704,317),
            (652,319),(633,313),(592,310),(561,312),(530,325),(464,315),
            (444,303),(442,266)],30.3,3.6)
    p.slab("Receiver and fore-end joint",black,
           [(445,187),(450,186),(455,190),(454,253),(455,266),(450,271),(444,267)],31.5,1.35)
    p.slab("Upper rail carrier",black,
           [(237,184),(249,172),(699,172),(726,182),(722,191),(247,191)],26.8,2.4)
    for start,end in ((253,452),(467,711)):
        for u in range(start,end,14):
            p.slab("Low-profile rail rib",steel,
                   [(u,175),(u+1.5,170),(u+9.5,170),(u+11,172),(u+11,179),(u,179)],
                   29.5,.85)
    p.slab("Front sight base",steel,[(242,176),(246,162),(255,156),(278,156),(289,174)],17,1.9)
    p.slab("Rear sight base",steel,[(651,177),(654,161),(665,155),(686,156),(694,176)],16,1.75)
    for side in (-1,1):
        p.slab("Front sight guard",steel,
               [(253,158),(254,147),(250,133),(255,126),(263,128),(266,141),(264,160)],
               3.4,1.15,side*9.8)
        p.slab("Rear sight guard",steel,
               [(664,158),(664,145),(661,136),(667,130),(675,130),(682,138),(679,158)],
               3.6,1.15,side*9.3)
    p.slab("Front sight insert",trim,[(258,155),(259,141),(263,139),(266,142),(265,157)],2.4,.85)
    p.slab("Rear sight saddle",black,[(664,152),(666,142),(676,142),(679,151),(676,158),(664,160)],
           7.1,.85)

    p.ring("Shallow trigger guard",steel,
           [(542,306),(562,296),(599,297),(623,308),(628,338),(616,359),(561,356),(543,340)],
           [(550,313),(564,305),(597,305),(613,313),(618,336),(612,350),(565,349),(551,335)],
           12,1.6)
    p.stroke("Curved trigger silhouette",steel,[(590,307),(597,319),(596,332),(587,342)],2.45,4.0,0)
    grip = [(616,307),(650,307),(666,314),(674,334),(687,364),(704,400),
            (717,438),(715,451),(699,458),(675,455),(653,447),(651,435),
            (652,424),(643,410),(643,399),(635,386),(633,373),(625,356),(617,337)]
    p.slab("Shaped rear grip",polymer,spline(grip,3),21.5,6.0)
    p.slab("Rear grip heel",rubber,[(652,435),(678,446),(706,448),(716,440),(716,451),
           (704,459),(677,456),(652,449)],20,2)

    for side in (-1,1):
        for u in range(495,694,25):
            p.slab("Stamped upper bead",black,capsule(u,u+3.4,192,209),.58,.48,side*34.85)
        p.slab("Long shallow upper stamping",steel,
               [(496,225),(510,220),(701,219),(723,227),(721,232),(705,234),(507,234)],
               .70,.80,side*35.1)
        p.slab("Side cover joint",black,
               [(505,233),(704,231),(719,228),(725,231),(703,235),(508,237)],
               .50,.48,side*35.15)
        p.slab("Compact lower side plate",forge,
               [(460,266),(503,265),(513,270),(513,289),(506,294),(461,293),(454,286),(454,273)],
               1.0,1.7,side*30.4)
        p.slab("Selector backing",black,
               [(646,273),(663,266),(675,269),(687,282),(677,297),(657,297),(646,291)],
               .72,1.0,side*30.5)
        p.slab("Short exterior lever",steel,
               [(655,283),(669,279),(688,273),(693,276),(689,281),(672,288),(660,291)],
               1.5,1.2,side*31.5)
        p.studs(steel,side*30.8,[(479,298,2.1),(543,294,2.5),(657,284,2.7),
                               (714,266,2.4),(717,285,2.6),(710,303,2.3)])
        p.studs(trim,side*31.4,[(253,228,2.3),(315,229,2.1),(431,195,1.9)])
        p.slab("Rear grip pebbled panel",rubber,
               spline([(638,346),(661,348),(675,372),(689,407),(702,441),
                       (690,449),(667,444),(661,426),(653,409),(650,391),(640,368)],2),
               .88,1.0,side*21.1)


def add_drum(p, forge, steel, black, polymer):
    p.slab("Drum mounting skirt",forge,
           [(427,281),(509,285),(538,296),(543,318),(532,337),(508,345),
            (449,348),(423,334),(413,310),(417,292)],35,4.4)
    fixed = set(p.collection.objects)
    p.slab("Short sloped drum neck",steel,
           [(438,328),(519,327),(530,341),(526,365),(507,379),(449,378),(424,362),(424,345)],
           39.5,5.0)
    existing = set(p.collection.objects)
    center = (471,427)
    p.depth_loft("Broad drum shell with offset seam",steel,center,
                 [(-62,101),(-61,107),(-57,112),(-52,113.5),(-29,113.5),(-27,111.7),
                  (-24,111.7),(-22,113.5),(47,113.5),(54,112),(59,109),(62,104)],88)
    p.depth_loft("Dark joint at drum casing seam",black,center,
                 [(-26.7,111.9),(-26.1,112.05),(-24.9,112.05),(-24.4,111.9)],88)
    for side in (-1,1):
        p.depth_loft("Dark pressed drum faceplate",polymer,center,
                     [(side*59,105),(side*62,103),(side*64,99),(side*64.8,95)],88)
        p.depth_loft("Nearly flush circular face insert",steel,center,
                     [(side*64.4,18),(side*65.6,17),(side*66.5,15)],48)
        p.depth_loft("Center fastener shadow",black,center,[(side*66.3,9),(side*67.3,8.6)],32)
        for a in (.41,2.50,4.59):
            p.drum_detail("Shallow pressed crescent",black,center,(a,a+1.04),(63,69),side*64.65)
            p.drum_detail("Stamped crescent rim",steel,center,(a+.05,a+.96),(68.5,70.5),side*65)
        for a in (.12,2.21,4.31):
            p.drum_detail("Fine outer cover score",black,center,(a,a+1.9),(90.5,92.0),side*64.7)
        p.studs(steel,side*64.65,[(383,424,2.3),(513,352,2.0),(512,504,2.3)])
    source_center = p.point(0,*center)
    mounted_center = p.point(0,center[0],440)
    # The face normal begins on X. Rotate it onto the weapon's longitudinal Y axis.
    rotate = Matrix.Rotation(pi/2,4,"Z")
    thickness = Matrix.Diagonal((1,.82,1,1))
    transform = Matrix.Translation(mounted_center) @ thickness @ rotate @ Matrix.Translation(-source_center)
    for obj in p.collection.objects:
        if obj not in existing:
            obj.data.transform(transform)
            obj.data.update()
        if obj not in fixed:
            obj["moving_drum"] = True


def add_stock(p, forge, steel, black, rubber, polymer):
    p.loft("Short machined hinge collar",forge,
           [(731,18,17),(736,23,21),(748,24,22),(765,24,22),(772,21,20),(778,19,18)],215,40,.81)
    p.loft("Stock neck",steel,[(766,17,17),(778,19,18),(814,19,18),(825,16,16)],216,36)
    p.loft("Long rounded stock cheekpiece",polymer,
           [(772,17,19),(786,21,22),(812,25.5,24),(951,26,24),(983,25,24),(1001,21,20)],
           218,44,.71)
    p.ring("Stock spar with narrow opening",forge,capsule(781,990,237,277),
           capsule(805,969,247,263),17,2.05)
    p.ring("Curved stock heel with sling opening",polymer,
           [(974,248),(994,252),(996,265),(992,290),(979,328),(963,351),(945,349),(944,339),(956,317),(965,283)],
           [(978,262),(986,264),(987,273),(984,288),(975,315),(968,325),(960,324),(960,318),(966,305),(974,279)],
           20.5,1.9)
    p.slab("Slim textured butt pad",rubber,
           [(995,196),(1003,197),(1008,204),(1007,239),(1004,267),(998,295),
            (988,325),(973,347),(964,352),(958,349),(974,325),(986,295),
            (994,265),(997,235)],26,2.4)
    for side in (-1,1):
        p.stroke("Low stock molding seam",black,[(805,231),(851,232),(921,231),(978,229)],
                 .54,.72,side*24.8)
        p.slab("Hinge plate",forge,[(728,259),(740,252),(753,255),(757,290),
               (750,308),(730,305),(728,293)],2.1,2.2,side*29.8)
        p.studs(steel,side*31.5,[(741,263,4.2),(740,299,3.1)])
        for v in range(215,296,8):
            u = 998 - max(0,v-248)*.20
            p.slab("Butt pad traction detail",black,
                   [(u-4,v),(u+3,v-1),(u+3,v+1),(u-4,v+2)],.70,.32,side*25.8)


def build_shotgun():
    p = ShotgunProp()
    forge = weathered_finish("Gunmetal oxide",(.043,.047,.052),.73,.43,41)
    polymer = weathered_finish("Textured graphite",(.012,.014,.017),0,.68,62)
    steel = material("Dark machined steel",(.032,.037,.043),.71,.39)
    trim = material("Coated receiver and small accents",(.050,.052,.056),.48,.50)
    black = material("Charcoal recess",(.008,.009,.011),.19,.57)
    rubber = material("Soft black elastomer",(.010,.012,.014),.03,.74)
    for finish in (black,rubber):
        finish.node_tree.nodes["Principled BSDF"].inputs["Specular IOR Level"].default_value = .28

    add_fore_end(p,forge,steel,black,rubber,polymer)
    add_receiver(p,forge,steel,black,trim,rubber,polymer)
    add_drum(p,forge,steel,black,polymer)
    add_stock(p,forge,steel,black,rubber,polymer)
    coat_uv(p.collection)
    return p.collection


def set_value(links, input_socket, value):
    if isinstance(value,bpy.types.NodeSocket):
        links.new(value,input_socket)
    else:
        input_socket.default_value = value


def standard_material(mat, eye, light, direct, ambient, specular, half_lambert):
    """Show the exported color and normals under Object3D.PS's showroom lighting terms."""
    nodes, links = mat.node_tree.nodes, mat.node_tree.links
    bsdf = next(n for n in nodes if n.type == "BSDF_PRINCIPLED")
    base = bsdf.inputs["Base Color"]
    color = base.links[0].from_socket if base.is_linked else tuple(base.default_value)[:3]
    geo = nodes.new("ShaderNodeNewGeometry")

    def vector(op, a, b=None):
        node = nodes.new("ShaderNodeVectorMath")
        node.operation = op
        set_value(links,node.inputs[0],a)
        if b is not None:
            set_value(links,node.inputs[3 if op == "SCALE" else 1],b)
        return node.outputs["Value" if op == "DOT_PRODUCT" else "Vector"]

    def number(op, a, b):
        node = nodes.new("ShaderNodeMath")
        node.operation = op
        set_value(links,node.inputs[0],a)
        set_value(links,node.inputs[1],b)
        return node.outputs[0]

    def positive(a):
        return number("MAXIMUM",a,0)

    normal = vector("NORMALIZE",geo.outputs["Normal"])
    light_dot = vector("DOT_PRODUCT",normal,light)
    diffuse = positive(light_dot)
    if half_lambert:
        diffuse = number("POWER",number("MULTIPLY",number("ADD",light_dot,1),.5),2)
    diffuse_rgb = vector("ADD",vector("SCALE",direct,diffuse),ambient)
    view = vector("NORMALIZE",vector("SUBTRACT",eye,geo.outputs["Position"]))
    half = vector("NORMALIZE",vector("ADD",light,view))
    exponent = number("POWER",positive(vector("DOT_PRODUCT",normal,half)),36)
    highlight = vector("SCALE",specular,exponent)
    combined = vector("ADD",vector("MULTIPLY",color,diffuse_rgb),highlight)
    output = next(n for n in nodes if n.type == "OUTPUT_MATERIAL")
    emission = nodes.new("ShaderNodeEmission")
    links.new(combined,emission.inputs["Color"])
    links.new(emission.outputs[0],output.inputs["Surface"])


def standard_preview(asset_dir, review_dir):
    # Import the final asset so the check uses the same materials, UVs and normals
    # as the game. Local muzzle lights, post-processing and the UI are outside this view.
    lighting = json.loads((PROJECT / "resources/levels/showroom/showroom.lighting.json").read_text())
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(asset_dir / f"{WEAPON_ID}.gltf"))
    scene = bpy.context.scene
    lower, upper = model_bounds([obj for obj in scene.objects if obj.type == "MESH"])
    center = (lower + upper) / 2
    showroom_inverse = Euler((.25,1.19,-.08),"XYZ").to_matrix().transposed()

    def local(game_direction):
        x,y,z = showroom_inverse @ Vector(game_direction)
        return Vector((x,-z,y))

    def rgb(block):
        return tuple(channel * block["intensity"] * block["enabled"] for channel in block["color"])

    directional, ambient = lighting["directional"], lighting["ambient"]
    light = local(-Vector(directional["direction"])).normalized()
    eye = center + local((0,0,-(.42+upper.y-lower.y)))
    sun_specular = tuple(c*lighting["material"]["specularStrength"] for c in rgb(directional))
    for mat in bpy.data.materials:
        if mat.use_nodes and any(n.type == "BSDF_PRINCIPLED" for n in mat.node_tree.nodes):
            standard_material(mat,eye,light,rgb(directional),rgb(ambient),sun_specular,
                              lighting["material"]["diffuseMode"] == "half_lambert")
    camera = bpy.data.cameras.new("Showroom authoring view")
    camera.sensor_fit = "VERTICAL"
    camera.lens = camera.sensor_height / (2*tan(pi/6))
    obj = bpy.data.objects.new(camera.name,camera)
    scene.collection.objects.link(obj)
    obj.location = eye
    obj.rotation_euler = (center-eye).to_track_quat("-Z","Y").to_euler()
    scene.camera = obj
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 12
    scene.view_settings.view_transform = "Standard"
    scene.render.film_transparent = True
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.resolution_x, scene.render.resolution_y = 1050, 880
    output = review_dir / "standard_shader_check.png"
    scene.render.filepath = str(output)
    bpy.ops.render.render(write_still=True)
    backdrop(output,(.24,.22))


def frame_shotgun_views(cameras, bounds):
    center = (bounds[0]+bounds[1])/2
    fps_camera = cameras["fps"][0]
    fps_camera.location = center + Vector((1.33,1.26,.43))
    fps_camera.data.lens = 53
    aim(fps_camera,center)
    frame_review_views(cameras,bounds)


def review_baseline(source, destination, samples, full_bounds):
    bpy.ops.wm.open_mainfile(filepath=str(source),load_ui=False)
    cameras = {name: (bpy.data.objects[name],*size) for name,size in REVIEW_RESOLUTIONS.items()}
    frame_shotgun_views(cameras,full_bounds)
    render_review_views(cameras,destination,samples)
    for name in cameras:
        backdrop(destination / f"{name}.png",REVIEW_BACKGROUND)


def review_drum_front(review_dir, samples, full_bounds):
    scene = bpy.context.scene
    data = bpy.data.cameras.new("Forward drum face inspection")
    camera = bpy.data.objects.new(data.name,data)
    scene.collection.objects.link(camera)
    camera.location = (1.26,-1.50,-.29)
    data.lens = 64
    aim(camera,(0,-.02,-.04))
    cameras = {"magazine_front": (camera,1320,850)}
    frame_review_views(cameras,full_bounds)
    render_review_views(cameras,review_dir,samples)
    backdrop(review_dir / "magazine_front.png",REVIEW_BACKGROUND)


def compare_revisions(review_dir, baseline_dir):
    for name in REVIEW_RESOLUTIONS:
        before = read_pixels(baseline_dir / f"{name}.png")
        after = read_pixels(review_dir / f"{name}.png")
        if before.shape != after.shape:
            raise ValueError(f"Review frames for {name} must have identical dimensions")
        separator = np.full((8,before.shape[1],4),(.40,.42,.45,1),dtype=np.float32)
        write_pixels(review_dir / f"before_after_{name}.png",
                     np.concatenate((before,separator,after)))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--reference",type=Path)
    parser.add_argument("--baseline-blend",type=Path,
                        help="Render the earlier version and use its framing for the new model")
    parser.add_argument("--baseline-render-dir",type=Path,
                        help="Directory for source frames, defaults to the review directory's before folder")
    parser.add_argument("--asset-dir",type=Path,default=PROJECT / "resources/weapons" / WEAPON_ID)
    parser.add_argument("--review-dir",type=Path,default=PROJECT / "generated/weapon-models" / WEAPON_ID)
    parser.add_argument("--samples",type=int,default=48)
    parser.add_argument("--review-only",action="store_true")
    parser.add_argument("--geometry-only",action="store_true")
    args = parser.parse_args(sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else [])
    asset_dir = args.asset_dir.resolve()
    review_dir = args.review_dir.resolve()
    baseline_dir = (args.baseline_render_dir or review_dir / "before").resolve()
    baseline = args.baseline_blend.resolve() if args.baseline_blend else None
    bpy.ops.wm.read_factory_settings(use_empty=True)
    model = build_shotgun()
    full_bounds = model_bounds(model.objects)
    if baseline:
        review_baseline(baseline,baseline_dir,args.samples,full_bounds)
        bpy.ops.wm.read_factory_settings(use_empty=True)
        model = build_shotgun()
    export_asset(
        model, asset_dir, review_dir, args.reference,
        WEAPON_ID, args.samples, args.review_only, (0,39,1920,1025),
        studio_options={"size": 2.19, "oblique_eye": (1.07,.60,.52)},
        background=REVIEW_BACKGROUND, thumbnail_srgb=True, reference_view="oblique",
        comparison_background=(.24,.255,.265), studio_source=baseline, frame_views=frame_shotgun_views,
        group_for=lambda obj: "Drum_" if obj.get("moving_drum") else "",
        geometry_only=args.geometry_only,
    )
    if args.geometry_only:
        return
    if baseline:
        compare_revisions(review_dir,baseline_dir)
    review_drum_front(review_dir,args.samples,full_bounds)
    if not args.review_only:
        standard_preview(asset_dir,review_dir)


if __name__ == "__main__":
    main()
