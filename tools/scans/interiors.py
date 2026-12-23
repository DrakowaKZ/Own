"""What one sees through the windows of the shops: lit rooms with full shelves, 6 x 2.7 m each. Runs in Blender as a Python module:
  pip install bpy pillow;  python interiors.py <work folder of bake.py> <game folder>"""
import json, sys
from pathlib import Path
import bpy, numpy as np
from PIL import Image

WORK, OUT = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve() / 'Zones/Zone1'
W, H = 1024, 512
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine, scene.cycles.samples = 'CYCLES', 64
scene.cycles.max_bounces, scene.cycles.diffuse_bounces, scene.cycles.glossy_bounces = 4, 3, 2
scene.cycles.use_adaptive_sampling, scene.cycles.adaptive_threshold = True, .04
scene.cycles.use_denoising, scene.cycles.denoiser = True, 'OPENIMAGEDENOISE'
scene.view_settings.view_transform = 'Standard'
scene.render.resolution_x, scene.render.resolution_y = W, round(W * 2.7 / 6)
MATERIALS = {}


def material(color, rough=.5, glow=0.0):
    key = (*np.round(color, 2), rough, glow)
    if key not in MATERIALS:
        m = bpy.data.materials.new('m')
        m.use_nodes = True
        b = next(n for n in m.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
        b.inputs['Base Color'].default_value, b.inputs['Roughness'].default_value = (*color, 1), rough
        b.inputs['Emission Color'].default_value, b.inputs['Emission Strength'].default_value = (*color, 1), glow
        MATERIALS[key] = m
    return MATERIALS[key]


def box(color, center, size, rough=.5, glow=0.0, round_=.008):
    a, c = np.array(size) / 2, np.array(center)
    points = [tuple(c + a * (x, y, z)) for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)]
    mesh = bpy.data.meshes.new('box')
    mesh.from_pydata(points, [], [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)])
    mesh.materials.append(material(color, rough, glow))
    o = bpy.data.objects.new('box', mesh)
    if round_:
        bevel = o.modifiers.new('round', 'BEVEL')
        bevel.width, bevel.segments = min(round_, min(size) * .3), 2
    scene.collection.objects.link(o)


def can(color, center, radius, height, rough=.35):
    bpy.ops.mesh.primitive_cylinder_add(vertices=20, radius=radius, depth=height, location=center)
    bpy.context.object.data.materials.append(material(color, rough))


GOODS = [(.75, .08, .06), (.85, .55, .08), (.08, .30, .55), (.12, .45, .18), (.80, .78, .70), (.45, .12, .35), (.9, .85, .3), (.25, .15, .08)]


def shelf(x, y, width, depth, levels, rng, pale=False, turned=False):
    """x along the window, y into the room"""
    at = lambda u, v, z: (x + (v if turned else u), y + (u if turned else v), z)
    size = lambda a, b, c: (b, a, c) if turned else (a, b, c)
    box((.75, .75, .73), at(0, depth / 2, levels * .21), size(width, .03, levels * .42))
    for k in range(levels):
        z = .12 + k * .42
        box((.78, .78, .76), at(0, 0, z), size(width, depth, .03))
        u = -width / 2 + .05
        while u < width / 2 - .1:
            color = np.array(GOODS[rng.integers(len(GOODS))]) * (1 if not pale else .35) + (.55 if pale else 0)
            wide, high, row = rng.uniform(.07, .20), rng.uniform(.13, .33), rng.integers(1, 4)
            if rng.uniform() < .08:
                u += wide
                continue
            for _ in range(row):
                if u > width / 2 - .1:
                    break
                if wide < .10:
                    can(color, at(u + wide / 2, -depth / 2 + .10, z + .015 + high / 2), wide * .45, high)
                else:
                    box(color, at(u + wide / 2, -depth / 2 + .14, z + .015 + high / 2), size(wide * .94, .2, high))
                    box((.9, .9, .85), at(u + wide / 2, -depth / 2 + .036, z + .015 + high * .55), size(wide * .6, .004, high * .25), round_=0)
                u += wide
            u += .012


def room(name, seed, wall, floor, lamp, furniture):
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    rng = np.random.default_rng(seed)
    for color, center, size in ((floor, (0, 2.5, -.05), (6, 5, .1)), ((.8, .8, .78), (0, 2.5, 2.95), (6, 5, .1)), (wall, (0, 5.05, 1.45), (6, .1, 2.9)),
                                (wall, (-3.05, 2.5, 1.45), (.1, 5, 2.9)), (wall, (3.05, 2.5, 1.45), (.1, 5, 2.9))):
        box(color, center, size, .35 if color is floor else .8, round_=0)
    for x in (-1.5, 1.5):
        for y in (1.2, 3.4):
            box(lamp, (x, y, 2.86), (1.3, .18, .05), glow=14)
    furniture(rng)
    eye = bpy.data.objects.new('camera', bpy.data.cameras.new('camera'))    # From the street, only the opening of the window is in the picture
    scene.collection.objects.link(eye)
    scene.camera = eye
    eye.location, eye.rotation_euler = (0, -7, 1.35), (np.pi / 2, 0, 0)
    eye.data.sensor_width, eye.data.lens = 6.0, 7.0
    path = WORK / 'raw/room.png'
    scene.render.filepath, scene.render.image_settings.file_format = str(path), 'PNG'
    bpy.ops.render.render(write_still=True)
    import cv2    # The noise of the light goes, the edges stay
    a = cv2.fastNlMeansDenoisingColored(cv2.imread(str(path)), None, 1, 2, 5, 11)[..., ::-1]
    a = np.asarray(Image.fromarray(a.copy()).resize((W, H), Image.LANCZOS), float) / 255
    y, x = np.mgrid[0:H, 0:W]
    frost = np.clip(1 - np.minimum(np.minimum(x, W - 1 - x) / W * 6, np.minimum(y, H - 1 - y) / H * 2.7) / .16, 0, 1)[..., None] ** 2    # Rime in the corners of the glass
    Image.fromarray((np.clip(a * (1 - .5 * frost) + .10 * frost, 0, 1) * 255).astype(np.uint8)).save(OUT / f'{name}_emissive.jpg', quality=91, subsampling=0)
    values = {'baseColor.color': [.03, .035, .045, 1.0], 'roughness.factor': .08, 'emissive.enable': True, 'emissive.intensity': 2.4, 'emissive.color': [1.0, 1.0, 1.0, 1.0],
              'emissive.textureMap': f'./{name}_emissive.jpg'}
    (OUT / f'{name}.material').write_text(json.dumps({'materialType': '@gemroot:Atom_Feature_Common@/Assets/Materials/Types/StandardPBR.materialtype',
                                                      'materialTypeVersion': 5, 'propertyValues': values}, indent=4) + '\n', newline='\n')
    print(name, 'done', flush=True)


def food(rng):
    for x in (-2.2, 0, 2.2):
        shelf(x, 4.7, 2.0, .45, 5, rng)
    for x in (-1.5, .1, 1.7):
        shelf(x, 2.6, 2.2, .5, 3, rng, turned=True)
    shelf(-2.5, .8, .9, .4, 3, rng)
    box((.55, .33, .16), (1.9, .8, .5), (1.6, .6, 1.0))
    box((.05, .05, .06), (1.7, .75, 1.12), (.35, .3, .25))


def chemist(rng):
    for x in (-2.2, 0, 2.2):
        shelf(x, 4.7, 2.05, .4, 6, rng, pale=True)
    box((.85, .87, .88), (0, 2.4, .5), (5.0, .6, 1.0))
    box((.05, .45, .22), (0, 2.09, .55), (5.0, .02, .25))
    for x in (-1.5, .8):
        box((.05, .05, .06), (x, 2.4, 1.18), (.4, .1, .3))
    for size in ((.9, .06, .3), (.3, .06, .9)):
        box((.05, .8, .3), (0, 4.4, 2.45), size, glow=1.2)
    shelf(2.4, .9, .9, .4, 4, rng, pale=True)


def cafe(rng):
    box((.30, .15, .07), (0, 4.0, .55), (5.0, .6, 1.1))
    shelf(0, 4.75, 4.8, .3, 5, rng)
    for x, y in ((-1.9, 1.2), (.1, 1.5), (2.0, 1.1), (-.9, 2.7), (1.2, 2.8)):
        can((.35, .18, .08), (x, y, .74), .42, .04)
        can((.08, .08, .08), (x, y, .37), .04, .72)
        can((.9, .88, .82), (x + .1, y, .81), .045, .09)
        for d in (-.62, .62):
            box((.40, .08, .07), (x + d, y, .44), (.4, .4, .07))
            box((.40, .08, .07), (x + d * 1.3, y, .75), (.05, .4, .6))
        can((1.0, .75, .4), (x, y, 2.05), .16, .16)


if __name__ == '__main__':
    ROOMS = {'shop_inside': (5, (.70, .66, .55), (.45, .43, .40), (1.0, .82, .58), food), 'shop_inside_white': (6, (.75, .80, .80), (.6, .62, .62), (.92, .97, 1.0), chemist),
             'shop_inside_cafe': (7, (.45, .22, .14), (.25, .13, .07), (1.0, .62, .30), cafe)}
    for name in sys.argv[3:] or ROOMS:
        room(name, *ROOMS[name])
