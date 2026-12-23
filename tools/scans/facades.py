"""Walls of the panel houses: 12 x 12 m of real 3D windows, frames, sills and joints, turned into pictures. Runs in Blender as a Python module:
  pip install bpy pillow;  python facades.py <work folder of bake.py> <game folder>"""
import json, sys
from pathlib import Path
import bpy, numpy as np
from PIL import Image

WORK, OUT = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve() / 'Zones/Zone1'
N, METERS = 2048, 12.0
WALL, FRAME, GLASS, INSIDE, SNOW, SEAM, METAL, BOARD = range(8)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine, scene.cycles.use_denoising = 'CYCLES', False
scene.view_settings.view_transform = 'Raw'
scene.render.resolution_x = scene.render.resolution_y = N
scene.render.image_settings.file_format, scene.render.image_settings.color_depth = 'PNG', '16'
camera = bpy.data.objects.new('camera', bpy.data.cameras.new('camera'))
camera.data.type, camera.data.ortho_scale = 'ORTHO', METERS
camera.location = (METERS / 2, METERS / 2, 20)
scene.collection.objects.link(camera)
scene.camera = camera
material = bpy.data.materials.new('all')
material.use_nodes = True


def render(kind, samples):
    """X to the right, Y up, Z out of the wall"""
    t = material.node_tree
    t.nodes.clear()
    out, glow, geometry = (t.nodes.new(k) for k in ('ShaderNodeOutputMaterial', 'ShaderNodeEmission', 'ShaderNodeNewGeometry'))
    if kind == 'normal':
        half = t.nodes.new('ShaderNodeVectorMath')
        half.operation = 'MULTIPLY_ADD'
        half.inputs[1].default_value, half.inputs[2].default_value = (.5, .5, .5), (.5, .5, .5)
        t.links.new(geometry.outputs['Normal'], half.inputs[0])
        t.links.new(half.outputs[0], glow.inputs[0])
    elif kind == 'shade':
        shade = t.nodes.new('ShaderNodeAmbientOcclusion')
        shade.inputs['Distance'].default_value = .5
        t.links.new(shade.outputs['AO'], glow.inputs[0])
    else:
        info = t.nodes.new('ShaderNodeObjectInfo')
        t.links.new(info.outputs['Color'], glow.inputs[0])
    t.links.new(glow.outputs[0], out.inputs[0])
    scene.cycles.samples, scene.cycles.pixel_filter_type = samples, 'BOX' if kind == 'id' else 'BLACKMAN_HARRIS'
    path = WORK / 'raw/facade.png'
    scene.render.filepath = str(path)
    bpy.ops.render.render(write_still=True)
    image = bpy.data.images.load(str(path))
    image.colorspace_settings.name = 'Non-Color'
    a = np.empty(N * N * 4, np.float32)
    image.pixels.foreach_get(a)
    bpy.data.images.remove(image)
    return a.reshape(N, N, 4)[::-1, :, :3].astype(float)


def box(kind, x0, y0, x1, y1, z0, z1, value=0.0, round_=.012):
    """value: a number that the picture remembers for this thing"""
    mesh = bpy.data.meshes.new('box')
    points = [(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)]
    mesh.from_pydata(points, [], [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)])
    mesh.materials.append(material)
    o = bpy.data.objects.new('box', mesh)
    o.color = ((kind + .5) / 10, value, 0, 1)
    if round_:
        bevel = o.modifiers.new('round', 'BEVEL')
        bevel.width, bevel.segments = round_, 3
        for p in mesh.polygons:
            p.use_smooth = True
        o.modifiers.new('flat', 'WEIGHTED_NORMAL')
    scene.collection.objects.link(o)


def build(rng):
    for o in list(bpy.data.objects):
        if o.type == 'MESH':
            bpy.data.objects.remove(o)
    box(SEAM, -1, -1, 13, 13, -.6, -.28, 0, 0)
    for row in range(4):
        for col in range(4):
            x, y, tone, gap = 3.0 * col, 3.0 * row, rng.uniform(), .014
            a0, b0, a1, b1 = x + .65, y + .90, x + 2.35, y + 2.42    # The window
            wall = lambda *q: box(WALL, *q, -.32, rng.uniform(-.006, .006), tone, .0)
            deep = rng.uniform(-.005, .008)
            for q in ((x + gap, y + gap, a0, y + 3 - gap), (a1, y + gap, x + 3 - gap, y + 3 - gap), (a0, y + gap, a1, b0), (a0, b1, a1, y + 3 - gap)):
                box(WALL, *q, -.32, deep, tone, 0)
            for q in ((a0 - .06, b0, a0, b1), (a1, b0, a1 + .06, b1), (a0 - .06, b1, a1 + .06, b1 + .06)):
                box(WALL, *q, -.1, deep + .025, tone, .008)
            box(METAL, a0 - .10, b0 - .035, a1 + .10, b0, -.2, .12, .5)
            box(SNOW, a0 - .08, b0 - .002, a1 + .08, b0 + rng.uniform(.03, .08), -.15, .10, 0, .03)
            kind = rng.uniform()
            back = -.17
            middle = a0 + (a1 - a0) * (.60 if rng.uniform() < .8 else .4)
            if kind < .10:    # Boarded up
                for k in range(6):
                    h = (b1 - b0) / 6
                    box(BOARD, a0, b0 + h * k + .006, a1, b0 + h * (k + 1) - .006, back, back + rng.uniform(.02, .05), rng.uniform(), .004)
                continue
            lit = rng.uniform(.55, 1) if kind > .80 else 0
            box(GLASS, a0, b0, a1, b1, back - .05, back, lit, 0)
            w = .055
            for q in ((a0, b0, a0 + w, b1), (a1 - w, b0, a1, b1), (a0, b0, a1, b0 + w), (a0, b1 - w, a1, b1), (middle - w / 2, b0, middle + w / 2, b1)):
                box(FRAME, *q, back - .02, back + .05, rng.uniform())
            box(FRAME, a0 + w, b1 - .48, middle, b1 - .44, back - .02, back + .04, .5)
    x = 3 * int(rng.integers(1, 4)) - .22    # A pipe of the rain water with its clamps
    pipe = bpy.data.curves.new('pipe', 'CURVE')
    pipe.dimensions, pipe.bevel_depth = '3D', .05
    line = pipe.splines.new('POLY')
    line.points.add(1)
    line.points[0].co, line.points[1].co = (x, -1, .09, 1), (x, 13, .09, 1)
    pipe.materials.append(material)
    o = bpy.data.objects.new('pipe', pipe)
    o.color = ((METAL + .5) / 10, .2, 0, 1)
    scene.collection.objects.link(o)
    for y in (1.5, 4.5, 7.5, 10.5):
        box(METAL, x - .07, y, x + .07, y + .05, -.02, .15, .2)


def cloud(n, size, seed, octaves=5):
    rng, f = np.random.default_rng(seed), np.hypot(*np.meshgrid(np.fft.fftfreq(n) * n, np.fft.rfftfreq(n) * n, indexing='ij'))
    total = np.zeros((n, n))
    for k in range(octaves):
        band = n / size * 2 ** k
        wave = np.fft.irfft2(np.fft.rfft2(rng.normal(size=(n, n))) * np.exp(-((f - band) / (band * .5)) ** 2), (n, n))
        total += wave / wave.std() * .55 ** k
    return total / total.std() * .5


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def tile(source, kind, times):
    side = -(-N // times)
    a = np.asarray(Image.open(WORK / f'tx/{source}_{kind}_2k.jpg').convert('RGB').resize((side, side), Image.LANCZOS))
    return np.asarray(Image.fromarray(np.tile(a, (times, times, 1))).resize((N, N), Image.BICUBIC), float) / 255


def bake(name, seed, wall, band, source):
    rng = np.random.default_rng(seed)
    build(rng)
    ids, normal, shade = render('id', 1), render('normal', 6) * 2 - 1, render('shade', 20)[..., 0]
    kind, value = np.floor(ids[..., 0] * 10).astype(int), ids[..., 1]
    x, y = np.meshgrid((np.arange(N) + .5) / N * METERS, METERS - (np.arange(N) + .5) / N * METERS)
    rgb, rough, glow = np.zeros((N, N, 3)), np.full((N, N), .85), np.zeros((N, N, 3))

    scan = tile(source, 'Diffuse', 3)
    grey = scan.mean(-1, keepdims=True)
    skin = np.array(wall) * (1 + .9 * (grey - grey.mean())) * (1 + .3 * (scan / np.maximum(grey, .05) - 1))
    skin *= (.93 + .12 * value + .07 * cloud(N, 700, seed))[..., None]
    if band:
        under = ((y % 3) < .82)[..., None] * smooth(-.75, -.2, cloud(N, 260, seed + 1))[..., None]    # Paint that wears off
        skin = skin * (1 - under) + under * np.array(band) * (.85 + .5 * (grey - grey.mean()))
    # Water runs down from the sills and from the joints
    streaks = np.asarray(Image.fromarray(cloud(N, 60, seed + 2, 4).astype(np.float32)).resize((N, 24), Image.BOX).resize((N, N), Image.BICUBIC), float)
    below = np.exp(-np.maximum(.88 - y % 3, 0) / .45) * ((y % 3) < .88) * ((x % 3 > .5) & (x % 3 < 2.5)) + .5 * np.exp(-(3 - y % 3) / .35)
    skin *= (1 - np.clip(below * (.30 + .9 * streaks), 0, .55))[..., None]
    paint = lambda k, color, r: (rgb.__setitem__(kind == k, color[kind == k]), rough.__setitem__(kind == k, r[kind == k] if np.ndim(r) else r))
    flat = lambda *c: np.array(c) * np.ones((N, N, 1))
    paint(WALL, skin, np.clip(tile(source, 'arm', 3)[..., 1] + .1, .5, 1))
    paint(FRAME, flat(.80, .79, .76) * (1 + .12 * cloud(N, 90, seed + 3))[..., None], .45)
    paint(METAL, flat(.42, .43, .45) * (1 + .3 * cloud(N, 120, seed + 4))[..., None], .5)
    paint(SNOW, flat(.90, .93, .98), .65)
    paint(SEAM, flat(.13, .12, .12), .95)
    paint(BOARD, flat(.42, .31, .21) * (.7 + .5 * value + .25 * streaks)[..., None], .85)
    # Behind the glass: a dark room, curtains, and here and there a warm lamp
    cell = (np.floor(x / 3) + 4 * np.floor(y / 3)).astype(int)
    u, v = (x % 3 - .65) / 1.70, (y % 3 - .90) / 1.52
    rooms = np.random.default_rng(seed + 9).uniform(size=(16, 4))[np.clip(cell, 0, 15)]
    left, right = .10 + .32 * rooms[..., 0], .90 - .32 * rooms[..., 1]
    cloth = ((u < left) | (u > right)) & (rooms[..., 2] > .25)
    folds = .75 + .25 * np.sin(u * 95 + 2 * np.sin(v * 4 + 6 * rooms[..., 3]))
    room = np.where(cloth[..., None], np.array([.34, .32, .30]) * folds[..., None], np.array([.035, .045, .06]) * (1 + .8 * v)[..., None])
    paint(GLASS, room, .06)
    lamp = np.exp(-((u - .5 - .2 * (rooms[..., 3] - .5)) ** 2 * 5 + (v - .78) ** 2 * 4))
    warm = np.where(cloth, .55 * folds, .35 + .75 * lamp)[..., None] * np.array([1.0, .58, .25]) + (lamp ** 6)[..., None] * np.array([.3, .3, .2])
    glow[kind == GLASS] = (warm * value[..., None])[kind == GLASS]

    rgb *= (.45 + .55 * shade)[..., None]
    snow = smooth(.5, .9, normal[..., 1] + .15 * cloud(N, 60, seed + 5)) * (kind != GLASS)
    rgb = rgb * (1 - snow[..., None]) + snow[..., None] * np.array([.88, .91, .97])
    bump = tile(source, 'nor_gl', 3) * 2 - 1
    normal[..., :2] += bump[..., :2] * np.where(kind == WALL, .9, 0)[..., None]
    ripple = np.stack([cloud(N, 500, seed + 6, 2), cloud(N, 500, seed + 7, 2)], -1) * .025    # Old glass is never flat
    normal[..., :2] += ripple * (kind == GLASS)[..., None]
    normal[..., 2] = np.maximum(normal[..., 2], .12)
    normal /= np.linalg.norm(normal, axis=-1, keepdims=True)
    for part, a in (('basecolor', rgb), ('normal', normal * .5 + .5), ('roughness', rough[..., None].repeat(3, 2)), ('emissive', glow)):
        a = Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8))
        (a.resize((1024, 1024), Image.LANCZOS) if part in ('roughness', 'emissive') else a).save(OUT / f'{name}_{part}.jpg', quality=90, subsampling=0)
    values = {'roughness.lowerBound': 0.0, 'roughness.upperBound': 1.0, 'emissive.enable': True, 'emissive.intensity': 2.2, 'emissive.color': [1.0, 1.0, 1.0, 1.0],
              **{f'{k}.textureMap': f'./{name}_{k.lower()}.jpg' for k in ('baseColor', 'normal', 'roughness', 'emissive')}}
    (OUT / f'{name}.material').write_text(json.dumps({'materialType': '@gemroot:Atom_Feature_Common@/Assets/Materials/Types/StandardPBR.materialtype',
                                                      'materialTypeVersion': 5, 'propertyValues': values}, indent=4) + '\n', newline='\n')
    print(name, 'done', flush=True)


if __name__ == '__main__':
    HOUSES = {'facade': (307, (.60, .58, .55), None, 'cracked_concrete_wall'), 'facade_ochre': (311, (.56, .48, .41), (.62, .57, .50), 'damaged_plaster'),
              'facade_blue': (313, (.62, .62, .61), (.22, .36, .45), 'cracked_concrete_wall')}
    for house in sys.argv[3:] or HOUSES:
        bake(house, *HOUSES[house])
