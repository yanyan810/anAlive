"""Create the Assault Rifle and Burst Rifle exterior display assets."""

import argparse
from itertools import pairwise
from math import cos, pi, sin
from pathlib import Path
import sys

import bpy
import numpy as np
from mathutils import Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
from create_revolver import connect_rings, material, mesh, spline
from weapon_asset_pipeline import export_asset


PROJECT = Path(__file__).resolve().parents[2]


def inset(outline, offset):
    """Offset a flat outline for the thin bevel on each side of a shell."""
    points = list(map(Vector, outline))
    segments = list(pairwise(points + points[:1]))
    side = 1 if sum(a.x*b.y-b.x*a.y for a, b in segments) > 0 else -1
    normals = [Vector((a.y-b.y, b.x-a.x)).normalized()*side for a, b in segments]
    return [p + (normals[i-1]+normals[i])*offset/max(.45, 1+normals[i-1].dot(normals[i]))
            for i, p in enumerate(points)]


def capsule(x0, x1, y0, y1):
    if y1-y0 > x1-x0:
        return [(v,u) for u,v in capsule(y0,y1,x0,x1)]
    r = (y1-y0)*.5
    return [(cx+r*cos(t), (y0+y1)*.5+r*sin(t))
            for cx, a in ((x1-r, -pi/2), (x0+r, pi/2))
            for t in (a+pi*i/6 for i in range(7))]


class Prop:
    def __init__(self, name, image_span, center, direction):
        self.collection = bpy.data.collections.new(f"{name} | display asset")
        bpy.context.scene.collection.children.link(self.collection)
        self.unit = 1.5 / image_span
        self.center = center
        self.direction = direction

    def point(self, depth, u, v):
        cx, cy = self.center
        return Vector((depth, self.direction*(u-cx), cy-v))*self.unit

    def slab(self, name, mat, outline, half, bevel=1.8, depth=0):
        count = len(outline)
        inner = inset(outline, bevel)
        rim = inset(outline, bevel*.29)
        cut = min(bevel, half*.88)
        layers = [(depth-half,inner), (depth-half+cut*.29,rim), (depth-half+cut,outline),
                  (depth+half-cut,outline), (depth+half-cut*.29,rim), (depth+half,inner)]
        vertices = [self.point(layer, *p) for layer, border in layers for p in border]
        faces = connect_rings(count, len(layers))
        caps = len(faces), len(faces)+1
        faces += [tuple(reversed(range(count))), tuple(range(len(vertices)-count, len(vertices)))]
        return mesh(self.collection, name, vertices, faces, mat, caps, self.uv(mat))

    def ring(self, name, mat, outer, inner, half, bevel):
        count = len(outer)
        layers = [(-half+bevel, outer), (-half, inset(outer,bevel)), (-half,inset(inner,-bevel)),
                  (-half+bevel,inner), (half-bevel,inner), (half,inset(inner,-bevel)),
                  (half,inset(outer,bevel)), (half-bevel,outer)]
        vertices = [self.point(layer, *p) for layer, border in layers for p in border]
        faces = connect_rings(count,len(layers),True)
        flat = tuple(i for split in (1, 5) for i in range(split*count,(split+1)*count))
        return mesh(self.collection, name, vertices, faces, mat, flat, self.uv(mat))

    def loft(self, name, mat, sections, z_center, sides=32, squareness=1):
        vertices = []
        for u, wide, tall in sections:
            for i in range(sides):
                angle = i*2*pi/sides
                c, s = cos(angle), sin(angle)
                x = wide * (1 if c >= 0 else -1) * abs(c)**squareness
                z = tall * (1 if s >= 0 else -1) * abs(s)**squareness
                vertices.append(self.point(x,u,z_center+z))
        faces = connect_rings(sides, len(sections))
        caps = len(faces), len(faces)+1
        faces += [tuple(reversed(range(sides))), tuple(range(len(vertices)-sides,len(vertices)))]
        return mesh(self.collection, name, vertices, faces, mat, caps, self.uv(mat))

    def uv(self, mat):
        if any(n.type == "TEX_IMAGE" for n in mat.node_tree.nodes):
            return ((1,0,.28),(2,0,.28))
        return None

    def studs(self, mat, depth, centers):
        for u, v, r in centers:
            outline = [(u+r*cos(i*pi/8),v+r*sin(i*pi/8)) for i in range(16)]
            self.slab("Circular surface accent", mat, outline, .9, .55, depth)

    def stroke(self, name, mat, nodes, width, thickness, depth):
        curve = spline(nodes, 4, False)
        left, right = [], []
        for i, p in enumerate(curve):
            slope = curve[min(i+1,len(curve)-1)] - curve[max(0,i-1)]
            normal = Vector((-slope.y,slope.x)).normalized()*width
            left.append(p + normal)
            right.append(p - normal)
        self.slab(name,mat,left+right[::-1],thickness,min(width*.32,thickness),depth)


def textured(name, color, roughness, seed):
    mat = material(name,color,0,roughness)
    rng = np.random.default_rng(seed)
    dim = 256
    salt = rng.uniform(.81,1.21,(dim,dim)).astype(np.float32)
    salt = (.7*salt + .15*np.roll(salt,1,0) + .15*np.roll(salt,1,1)) ** 2
    pixels = np.ones((dim,dim,4),dtype=np.float32)
    pixels[:,:,:3] = salt[:,:,None]*color
    image = bpy.data.images.new(name.lower().replace(" ","_"),width=dim,height=dim,
                               alpha=False,float_buffer=True)
    image.pixels.foreach_set(pixels.ravel())
    image.pack()
    tree = mat.node_tree
    tex = tree.nodes.new("ShaderNodeTexImage")
    tex.image = image
    tree.links.new(tex.outputs["Color"],tree.nodes["Principled BSDF"].inputs["Base Color"])
    return mat


def assault_rifle():
    p = Prop("Assault Rifle",991,(500,374),1)
    alloy = material("AR graphite alloy",(.035,.038,.042),.70,.35)
    satin = material("AR dark steel",(.052,.057,.062),.80,.29)
    edges = material("AR worn graphite edges",(.065,.072,.078),.63,.36)
    poly = material("AR black polymer",(.019,.021,.024),.04,.52)
    dark = material("AR recessed charcoal",(.008,.009,.011),.20,.57)
    grip = textured("AR Grip Grain",(.013,.014,.016),.76,37)
    for finish in (poly, dark, grip):
        finish.node_tree.nodes["Principled BSDF"].inputs["Specular IOR Level"].default_value = .26

    p.loft("Solid forward silhouette", satin,
           [(6,7.2,8),(9,10.2,10.3),(40,10.2,10.3),(44,7.8,8.4),(55,7.8,8.4),
            (58,9.7,10),(133,9.7,10),(139,7.2,7.7),(171,7.2,7.7),(177,9.8,9.8),
            (223,9.8,9.8),(233,14,13),(273,14,13),(280,11,11),(304,11,11)],308)
    p.loft("Sealed muzzle accent",dark,[(5,6,6.2),(6,7,7.1),(8,7,7.1)],308)
    for d in (-1,1):
        for y in (304.5,312):
            p.slab("Dark muzzle relief",dark,capsule(10,37,y-1.1,y+1.1),.55,.4,d*9.25)
    for u in (46,54,60):
        p.loft("Front edge ring", alloy, [(u-1.7,10.5,10.8),(u-.8,12,12),(u+.9,12,12),
                                       (u+1.7,10.5,10.8)],308,24)

    p.ring("Open triangular sight silhouette",alloy,
           [(219,306),(219,232),(225,225),(235,225),(245,234),(278,279),(283,298),(269,307)],
           [(230,290),(230,247),(231,242),(234,242),(241,248),(265,279),(267,284),(254,286)],10,1.8)
    p.slab("Front sight lower housing",alloy,[(209,324),(219,319),(221,291),(234,286),(275,285),
           (279,310),(270,326),(254,329),(238,323),(230,336),(211,337)],15,2.1)
    p.slab("Front post",satin,[(244,293),(246,276),(249,275),(252,276),(253,293)],3.5,.8)

    # Curved shroud with rounded ribs cut into the exterior surface.
    hand = [(269,17,24),(275,21,28),(283,22,30),(289,23,36)]
    for i in range(12):
        u = 290+16*i
        hand += [(u,23,37),(u+2,26,39),(u+4,27.5,40),(u+13,27,40),(u+15,24,38)]
    hand += [(484,24,38),(489,23,34),(495,26,32),(504,26,29),(513,21,23)]
    p.loft("Twelve-rib polymer handguard",poly,hand,311,40,.69)
    p.loft("Handguard front trim", alloy,[(267,17,22),(271,24,29),(277,25,30),
                                        (283,23,30),(286,22,27)],310,36,.8)
    p.loft("Handguard rear trim", satin,[(484,23,31),(489,28,32),(501,28,30),
                                       (507,25,27),(511,22,23)],309,40,.75)
    for d in (-1,1):
        p.slab("Lower shroud longitudinal band",dark,[(287,316),(480,316),(482,323),
               (479,346),(290,346),(286,338)],1.3,2.3,d*23.5)
        for u in range(295,479,16):
            p.slab("Lower shroud rib edge",poly,capsule(u,u+5,318,343),1.3,.8,d*25)

    p.loft("Rounded upper shell",alloy,[(499,20,22),(507,28,26),(520,32,26),(729,32,26),
             (745,30,23),(759,24,19),(770,21,15)],303,44,.68)
    p.slab("Shaped side shell",alloy,[(512,325),(535,319),(608,320),(629,316),(723,318),
          (756,310),(765,316),(766,342),(759,352),(740,356),(732,375),(738,392),
          (725,402),(690,402),(680,390),(679,371),(628,368),(617,377),(613,412),
          (529,405),(524,387),(523,348),(511,342)],26,4.0)
    p.slab("Magazine well surround",edges,[(523,327),(593,327),(613,336),(617,357),(612,414),
          (584,420),(526,407)],24,2.4)
    p.ring("Rounded trigger guard",alloy,[(608,367),(631,361),(661,362),(681,369),(685,394),
          (681,414),(614,416),(607,408)],[(617,377),(634,373),(659,372),(671,378),(675,392),
          (669,408),(620,410),(615,403)],12,1.4)
    p.stroke("Curved trigger silhouette",satin,[(649,370),(657,381),(656,394),(650,403)],2.6,4,0)

    p.ring("Open carrying handle",alloy,
           [(510,278),(513,242),(521,233),(541,229),(694,219),(710,215),(723,221),(732,239),
            (742,270),(730,281),(687,283),(534,281)],
           [(529,266),(527,250),(530,243),(545,240),(655,240),(663,240),(667,244),(669,250),
            (669,259),(665,264),(654,266),(542,266)],16,2.15)
    p.slab("Carry handle base",satin,[(516,265),(702,265),(738,269),(748,277),(737,286),
           (528,286),(514,280)],20,2.4)
    p.slab("Rear sight graphic housing",poly,[(685,218),(717,217),(725,225),(726,245),
           (719,251),(692,245)],19,2.0)
    p.slab("Rear sight flat",dark,[(716,253),(737,253),(741,263),(719,264)],14,1.25)
    p.slab("Rear sight blades",satin,[(711,222),(711,213),(721,215),(727,223)],7,1.0)
    p.slab("Rear sight crown",dark,[(691,219),(702,216),(710,215),(716,220),(713,227),
           (697,226)],15.8,1.15)

    mag = [(535,406),(560,411),(584,416),(613,417),(610,448),(604,480),(596,513),
           (587,542),(580,545),(547,537),(508,525),(510,514),(520,484),(529,450)]
    p.slab("Curved magazine shell",poly,spline(mag,3),19,2.7)
    p.slab("Magazine floor rim",dark,[(510,517),(548,530),(588,537),(584,546),(572,546),
           (505,528)],20,.8)
    p.slab("Angled grip blank",poly,[(681,376),(722,375),(735,386),(745,408),(774,448),
           (795,484),(778,493),(741,499),(727,481),(714,455),(700,440),(703,427),(684,405)],18,3.0)
    p.slab("Grip base trim",dark,[(731,482),(753,487),(787,479),(795,485),(785,492),
           (740,500),(727,494)],18.5,1.6)
    for d in (-1,1):
        p.slab("Grained grip panel",grip,[(711,422),(726,405),(741,406),(781,475),(774,484),
               (742,490),(733,478),(717,446)],1.35,1.2,d*17.6)
        for dx in (0,21,43):
            path = [(551+dx,421),(547+dx,452),(538+dx,487),(524+dx,527)]
            p.stroke("Magazine pressed channel",dark,path,1.65,.7,d*19)
            p.stroke("Magazine channel edge",edges,[(x+3,y) for x,y in path],.55,.55,d*19.25)
        p.slab("Side shell seam",dark,[(574,336),(580,333),(610,334),(621,343),(619,359),
               (609,363),(579,360),(576,356)],1.1,1.05,d*25)
        p.slab("Side cover accent",alloy,[(580,336),(610,337),(615,343),(610,352),(581,353)],
               1.45,1.3,d*26.2)
        p.slab("Upper side inset",dark,capsule(545,582,286,300),1.45,1.2,d*30)
        p.slab("Decorative selector accent",satin,[(681,349),(702,348),(716,351),
               (727,354),(723,360),(701,359),(689,357)],1.8,1.3,d*26.5)
        p.studs(edges,d*27,[(622,322,5.8),(623,357,4),(698,355,5),(741,280,7)])
        p.studs(alloy,d*21,[(534,270,9),(675,270,9),(716,233,4)])

    p.loft("Stock neck",satin,[(752,18,17),(763,22,22),(784,22,22),(791,18,19)],310,36,.7)
    p.slab("Stock top silhouette",poly,[(774,288),(969,287),(989,284),(996,291),(995,321),
          (988,345),(973,350),(906,345),(789,345),(777,339)],20,3.4)
    p.slab("Stock rear webbing",poly,[(879,332),(989,318),(990,350),(982,403),(975,442),
          (963,449),(949,434),(942,413),(920,391),(900,369),(877,354)],17,3)
    p.slab("Stock rail transition",dark,[(826,341),(892,340),(913,360),(922,399),(915,401),
           (881,374),(825,373),(821,369)],14,2.3)
    p.slab("Stock rubber pad",grip,[(986,284),(995,284),(998,293),(994,339),(988,398),
           (977,442),(972,449),(961,447),(965,430),(973,395),(981,336)],21,2.45)
    p.ring("Stock sling accent",satin,[(940,445),(949,434),(957,436),(967,445),(967,450),
          (955,460),(946,458),(939,451)],[(946,445),(951,440),(955,441),(961,446),
          (961,449),(954,454),(949,452),(945,449)],3,1.1)
    for d in (-1,1):
        for y in (315,324,333):
            for u in (789,840,892,944):
                p.slab("Stock rib shadow",dark,capsule(u,u+40,y-1.9,y+1.9),.7,.65,d*20)
    return p.collection


def burst_rifle():
    p = Prop("Burst Rifle",576,(376,227),-1)
    tan = material("Burst warm sand alloy",(.418,.283,.163),.50,.37)
    edge = material("Burst sand highlight",(.49,.35,.212),.44,.36)
    stock = material("Burst sand polymer",(.372,.246,.133),.05,.51)
    mag = material("Burst ochre magazine",(.31,.211,.09),.40,.47)
    grip = textured("Burst Grip Grain",(.326,.208,.102),.68,93)
    black = material("Burst graphite steel",(.038,.043,.049),.65,.35)
    rail = material("Burst charcoal polymer",(.031,.037,.044),.18,.43)
    inset_mat = material("Burst shadow finish",(.012,.015,.019),.23,.52)

    p.loft("Solid long front silhouette",black,
           [(504,8,7),(515,8.6,7),(530,8.6,6.3),(534,5.6,4.5),(594,5.6,4.5),(600,6.3,5.2),
            (608,6.3,5.2),(612,5.3,4.5),(636,5.3,4.5),(641,6.4,5.3),(661,6.4,5.3),
            (664,5.5,4.5)],205)
    p.loft("Closed muzzle inset",inset_mat,[(663.5,3.5,3.5),(664.5,3.5,3.5)],205)
    for u in (602,610,640):
        p.loft("Front shaft contour",rail,[(u-1.8,6.6,6),(u-1,7.5,6.6),(u+1,7.5,6.6),
                                        (u+1.8,6.6,6)],205,24)
    for d in (-1,1):
        p.slab("Blind muzzle side accent",inset_mat,capsule(643,661,203.6,206.4),.7,.45,d*6.25)

    shell = [(242,184),(249,179),(497,177),(505,180),(508,191),(507,214),(496,219),
             (395,219),(387,226),(384,245),(370,250),(340,257),(337,239),(331,233),
             (305,233),(298,238),(298,249),(286,247),(280,235),(253,233),(243,228)]
    p.slab("Continuous upper and sand side shell",tan,shell,15.3,3.1)
    p.slab("Bright edge of top shell",edge,[(251,179),(498,177),(505,181),(502,188),
           (250,188),(245,185)],15.7,1.4)
    p.slab("Lower shell overlap",stock,[(248,212),(312,214),(379,214),(390,220),(385,240),
           (372,245),(338,253),(334,236),(326,232),(305,232),(297,237),(293,245),
           (280,238),(251,232)],12.7,2.3)
    p.slab("Sand stock hinge",edge,[(233,185),(242,177),(251,177),(255,184),(252,228),
           (246,234),(233,229)],16.7,1.6)
    p.slab("Receiver heel band",black,[(243,179),(249,178),(249,228),(243,232),(239,228)],14,1)
    p.slab("Forward collar exterior",black,[(500,194),(513,189),(530,192),(532,208),
           (527,212),(501,211)],9.4,1.8)
    p.slab("Top rail spine",black,[(258,176),(498,175),(504,176),(504,181),(257,182)],12.5,.8)
    for u in range(266,500,6):
        p.slab("Top accessory rail rib",rail,[(u,174.5),(u+3,174.5),(u+4,176.6),
               (u+4,179.5),(u-1,179.5),(u-1,176.6)],13,.48)
    p.slab("Extended lower rail",black,[(387,211),(505,211),(507,214),(505,221),
           (389,223),(384,218)],12.5,1.1)
    for u in range(389,502,5):
        p.slab("Lower rail rib",rail,[(u,217),(u+3,217),(u+3,221),(u+1,223),(u-1,221)],13,.45)

    p.slab("Rear sight pedestal",black,[(252,177),(251,171),(258,168),(269,166),
           (280,170),(281,177),(276,182),(255,182)],9,1.2)
    p.slab("Rear sight upright",rail,[(259,170),(257,162),(261,153),(266,153),(269,161),
           (267,169)],5.3,1.0)
    p.slab("Front sight pedestal",black,[(504,190),(508,182),(523,181),(532,185),
           (534,192),(529,198),(510,198)],9.8,1.1)
    p.slab("Front sight base accent",rail,[(507,184),(507,179),(528,178),(529,185)],6.5,1)
    for d in (-1,1):
        p.slab("Front sight wing",rail,[(511,180),(510,159),(511,151),(516,149),
               (521,151),(521,160),(517,181)],2.5,1,d*5)
        p.slab("Rear sight wing",rail,[(257,170),(260,151),(264,151),(268,164),(266,172)],
               2.2,.65,d*4.8)

    p.slab("Stock core with sculpted heel",stock,[(97,195),(153,195),(165,193),(171,188),
           (237,179),(242,184),(241,226),(236,231),(138,231),(127,239),(120,249),
           (106,275),(98,280),(91,275)],13.1,2.8)
    p.slab("Stock cheek rest",edge,[(163,192),(175,187),(236,181),(243,185),(242,208),
           (174,212),(164,207)],13.9,2.0)
    p.slab("Heel pad",rail,[(90,190),(96,191),(100,196),(101,231),(99,278),
           (95,282),(88,282),(90,244),(90,219)],15.2,1.45)
    for v in range(196,277,4):
        p.slab("Heel pad molded grip",inset_mat,[(89,v),(99,v),(99,v+1.4),(89,v+1.4)],15.4,.4)

    p.slab("Flat-side ochre magazine",mag,[(336,253),(349,252),(368,249),(384,245),
           (384,289),(381,300),(338,304),(334,297)],11.3,1.6)
    p.slab("Magazine base lip",edge,[(334,296),(352,295),(383,290),(385,296),(384,304),
           (339,307),(334,303)],12.4,1.1)
    p.ring("Compact trigger guard",stock,[(297,240),(303,232),(331,231),(340,238),(341,251),
          (337,260),(305,261),(297,254)],[(302,240),(307,237),(328,236),(332,240),(333,251),
          (330,255),(308,256),(303,251)],7.7,1.05)
    p.stroke("Curved trigger silhouette",black,[(310,235),(307,241),(307,247),(312,252)],1.5,2.2,0)
    p.slab("Sand angled grip",stock,[(270,231),(287,232),(298,239),(294,252),(289,274),
           (277,294),(277,298),(245,287),(247,277),(258,258),(265,245)],11.2,2.2)
    for d in (-1,1):
        p.stroke("Stock cheek seam",tan,[(105,214),(137,214),(156,215),(174,213),
                 (223,212),(237,210)],.58,.62,d*13.1)
        p.stroke("Stock fold line",black,[(244,181),(242,194),(242,218),(241,230)],.8,.66,d*16.4)
        p.slab("Textured grip panel",grip,[(272,242),(286,242),(290,251),(285,272),
               (275,291),(251,284),(253,274),(264,251)],1.28,1.2,d*10.8)
        for x0,x1 in ((332,422),(429,445),(450,466),(471,487),(495,503)):
            p.slab("Upper row of dark blind slots",inset_mat,capsule(x0,x1,185,190),.75,.65,d*15.6)
        p.slab("Upper side slot",inset_mat,capsule(316,421,198,209),1.1,.85,d*15.1)
        p.slab("Side shell rail blank",rail,[(445,199),(502,198),(507,201),(506,211),
               (442,213),(440,204)],1.6,1.15,d*15.4)
        for u in range(452,500,7):
            p.slab("Side rail grip stripes",black,[(u,199),(u+2,199),(u+2,211),(u,211)],.54,.4,d*17.1)
        p.slab("Dark flush cover accent",black,capsule(387,421,199,209),1.25,.8,d*16.1)
        p.slab("Small sculpted side accent",rail,[(312,202),(318,199),(325,199),(329,204),
               (326,209),(319,211),(313,208)],2.25,1.1,d*16.4)
        p.slab("Selector contrast",edge,[(324,225),(331,220),(337,220),(341,226),
               (338,233),(330,236),(325,232)],1.35,1,d*15)
        p.studs(black,d*16.3,[(257,187,2.1),(258,203,2.0),(265,203,1.95),(294,224,4.8),
                              (330,228,3.4),(497,202,2.2),(514,188,2.4)])
        p.studs(black,d*14,[(177,194,2),(234,196,2.1)])
        for u in (343,379):
            p.stroke("Magazine contour line",tan,[(u,255),(u,274),(u-1,291)],.75,.55,d*11)
    return p.collection


def main():
    options = {
        "rifle": (assault_rifle,(5,214,999,549),1),
        "burst_rifle": (burst_rifle,(86,148,667,309),-1),
    }
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("weapon_id", choices=options)
    parser.add_argument("--reference",type=Path)
    parser.add_argument("--asset-dir",type=Path)
    parser.add_argument("--review-dir",type=Path)
    parser.add_argument("--samples",type=int,default=48)
    parser.add_argument("--review-only",action="store_true")
    parser.add_argument("--geometry-only",action="store_true")
    args = parser.parse_args(sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else [])
    stem = args.weapon_id
    build, reference_box, side = options[stem]
    magazine_parts = (
        ("Curved magazine", "Magazine floor", "Magazine pressed", "Magazine channel")
        if stem == "rifle" else ("Flat-side ochre magazine", "Magazine base lip", "Magazine contour line")
    )
    bpy.ops.wm.read_factory_settings(use_empty=True)
    export_asset(
        build(), (args.asset_dir or PROJECT / "resources/weapons" / stem).resolve(),
        (args.review_dir or PROJECT / "generated/weapon-models" / stem).resolve(),
        args.reference, stem, args.samples, args.review_only, reference_box,
        studio_options={"size": 2.50, "side_sign": side, "fps_eye": (.255,.61,.188),
                        "fps_target": (.072,-.43,.054)},
        background=(.095,.145), thumbnail_srgb=True,
        group_for=lambda obj: "Magazine_" if obj.name.startswith(magazine_parts) else "",
        geometry_only=args.geometry_only,
    )


if __name__ == "__main__":
    main()
