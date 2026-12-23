"""Pictures of boughs for the trees of zone 1, taken from real 3D plants: color, relief and holes. Runs in Blender as a Python module:
  pip install bpy pillow;  python boughs.py <work folder of bake.py> <game folder>
All of them grow here from numbers."""
import json, math, sys
from math import pi
from pathlib import Path
import bpy, numpy as np
from mathutils import Vector

WORK, OUT = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve() / 'Zones/Zone1'
SIZE = 1024
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine, scene.cycles.samples, scene.cycles.use_denoising = 'CYCLES', 24, False
scene.render.film_transparent = True
scene.view_settings.view_transform = 'Raw'
scene.render.resolution_x = scene.render.resolution_y = SIZE
camera = bpy.data.objects.new('camera', bpy.data.cameras.new('camera'))
camera.data.type = 'ORTHO'
scene.collection.objects.link(camera)
scene.camera = camera


COLORS = {'needles': (.035, .075, .045), 'snow': (.74, .79, .88)}


def paint(material, mode, snow):
    """mode: color or normal. Snow lies on what looks at the camera, because a bough hangs with this side up"""
    material.use_nodes = True
    t = material.node_tree
    t.nodes.clear()
    new, link = t.nodes.new, t.links.new
    out, glow = new('ShaderNodeOutputMaterial'), new('ShaderNodeEmission')
    geometry = new('ShaderNodeNewGeometry')
    turn = new('ShaderNodeVectorTransform')
    turn.vector_type, turn.convert_from, turn.convert_to = 'NORMAL', 'WORLD', 'CAMERA'
    link(geometry.outputs['Normal'], turn.inputs[0])
    if mode == 'normal':
        half = new('ShaderNodeVectorMath')
        half.operation = 'MULTIPLY_ADD'
        half.inputs[1].default_value, half.inputs[2].default_value = (.5, .5, -.5), (.5, .5, .5)
        link(turn.outputs[0], half.inputs[0])
        link(half.outputs[0], glow.inputs['Color'])
    else:
        rgb = new('ShaderNodeAttribute')    # Every needle has a tone of its own
        rgb.attribute_name = 'tone'
        tone = new('ShaderNodeMix')
        tone.data_type, tone.blend_type = 'RGBA', 'MULTIPLY'
        tone.inputs['Factor'].default_value = 1.0
        kind = material.name.split('.')[0]
        tone.inputs[6].default_value = (*COLORS.get(kind, (.09, .065, .05)), 1)
        if kind == 'needles':
            link(rgb.outputs['Color'], tone.inputs[7])
        else:
            tone.inputs[7].default_value = (1, 1, 1, 1)
        base = tone.outputs[2]
        split, noise, add, ramp, mix = new('ShaderNodeSeparateXYZ'), new('ShaderNodeTexNoise'), new('ShaderNodeMath'), new('ShaderNodeMapRange'), new('ShaderNodeMix')
        noise.inputs['Scale'].default_value = 9
        link(geometry.outputs['Position'], noise.inputs['Vector'])
        link(turn.outputs[0], split.inputs[0])
        add.operation = 'MULTIPLY_ADD'    # Towards the camera is -Z in this space
        link(split.outputs['Z'], add.inputs[0])
        add.inputs[1].default_value = -.55
        link(noise.outputs[0], add.inputs[2])
        ramp.inputs['From Min'].default_value, ramp.inputs['From Max'].default_value = 1.12 - .55 * snow, 1.30 - .55 * snow
        link(add.outputs[0], ramp.inputs['Value'])
        mix.data_type = 'RGBA'
        link(ramp.outputs[0], mix.inputs['Factor'])
        link(base, mix.inputs[6])
        mix.inputs[7].default_value = (.70, .76, .87, 1)
        link(mix.outputs[2], glow.inputs['Color'])
    link(glow.outputs[0], out.inputs['Surface'])


def shoot(objects, mode, snow, eye, up):
    for m in {s.material for o in objects for s in o.material_slots if s.material}:
        paint(m, mode, snow)
    corners = np.array([o.matrix_world @ v.co for o in objects for v in o.data.vertices])
    look, up = Vector(eye), Vector(up)
    side = look.cross(up) * -1
    s, u = corners @ np.array(side), corners @ np.array(up)
    wide = max(s.max() - s.min(), u.max() - u.min()) * 1.02
    # The foot of the bough is at the middle of the lower edge
    foot = float(np.median(s[u < u.min() + .06 * (u.max() - u.min())]))
    wide = max(wide, 2.04 * max(s.max() - foot, foot - s.min()))
    middle = side * foot + up * float(u.min() + wide / 2 - .005 * wide) + look * 20
    camera.data.ortho_scale = wide
    camera.location = middle
    camera.rotation_euler = look.to_track_quat('Z', 'Y').to_euler() if abs(look.z) < .9 else (0, 0, 0)
    scene.render.image_settings.file_format, scene.render.image_settings.color_mode, scene.render.image_settings.color_depth = 'PNG', 'RGBA', '16'
    path = WORK / 'raw' / 'shot.png'
    scene.render.filepath = str(path)
    bpy.ops.render.render(write_still=True)
    image = bpy.data.images.load(str(path))
    image.colorspace_settings.name = 'Non-Color'
    a = np.empty(SIZE * SIZE * 4, np.float32)
    image.pixels.foreach_get(a)
    bpy.data.images.remove(image)
    return a.reshape(SIZE, SIZE, 4)[::-1], wide


def spread(rgb, alpha):
    """Fills the holes with the colors beside them, so that far pictures keep clean rims"""
    rgb, alpha = rgb.copy(), alpha.copy()
    levels = [(rgb * alpha[..., None], alpha)]
    while len(levels[-1][1]) > 1:
        c, a = levels[-1]
        down = lambda x: (x[::2, ::2] + x[1::2, ::2] + x[::2, 1::2] + x[1::2, 1::2]) / 4
        levels.append((down(c), down(a)))
    c, a = levels[-1]
    fill = c / max(a.max(), 1e-6)
    for c, a in levels[-2::-1]:
        fill = fill.repeat(2, 0).repeat(2, 1)
        w = np.clip(a * 4, 0, 1)[..., None]
        fill = np.where(a[..., None] > 1e-4, c / np.maximum(a, 1e-4)[..., None], 0) * w + fill * (1 - w)
    return fill


def save(name, a):
    from PIL import Image
    Image.fromarray((np.clip(a, 0, 1) * 255 + .5).astype(np.uint8)).save(OUT / name, **({'quality': 92, 'subsampling': 0} if name.endswith('jpg') else {}))


def sheet(name, shots, snow):
    """Four boughs in one picture"""
    color, normal, hole = (np.zeros((SIZE * 2, SIZE * 2, k)) for k in (3, 3, 1))
    for k, (objects, eye, up) in enumerate(shots):
        for o in bpy.data.objects:
            o.hide_render = o.type == 'MESH' and o not in objects
        at = np.s_[k // 2 * SIZE:k // 2 * SIZE + SIZE, k % 2 * SIZE:k % 2 * SIZE + SIZE]
        a, wide = shoot(objects, 'color', snow, eye, up)
        n, _ = shoot(objects, 'normal', snow, eye, up)
        clean = lambda x: x[..., :3] / np.maximum(x[..., 3:], 1e-4)    # The files hold colors that are not multiplied, but the rims are
        color[at], normal[at], hole[at] = spread(a[..., :3], a[..., 3]), spread(n[..., :3], n[..., 3]), a[..., 3:]
        print(name, k, 'meters', round(wide, 2), 'covered', round(float(a[..., 3].mean()), 3), flush=True)
    half = lambda x: (x[::2, ::2] + x[1::2, ::2] + x[::2, 1::2] + x[1::2, 1::2]) / 4
    save(f'{name}_basecolor.jpg', np.where(color <= .0031, color * 12.92, 1.055 * np.maximum(color, 1e-6) ** (1 / 2.4) - .055))
    save(f'{name}_normal.jpg', normal)
    save(f'{name}_opacity.png', hole.repeat(3, 2)[..., 0])
    values = {'roughness.factor': .8, 'specularF0.factor': .3, 'opacity.mode': 'Cutout', 'opacity.alphaSource': 'Split', 'opacity.factor': .62, 'opacity.alphaAffectsSpecular': 1.0,
              'baseColor.textureMap': f'./{name}_basecolor.jpg', 'normal.textureMap': f'./{name}_normal.jpg', 'opacity.textureMap': f'./{name}_opacity.png'}
    (OUT / f'{name}.material').write_text(json.dumps({'materialType': '@gemroot:Atom_Feature_Common@/Assets/Materials/Types/StandardPBR.materialtype',
                                                      'materialTypeVersion': 5, 'propertyValues': values}, indent=4) + '\n', newline='\n')


def twig(seed):
    """A bare bough, about a meter long"""
    rng = np.random.default_rng(seed)
    curve = bpy.data.curves.new(f'twig_{seed}', 'CURVE')
    curve.dimensions, curve.bevel_depth, curve.bevel_resolution = '3D', 1.0, 1

    def grow(p, way, length, radius, order):
        n = max(4, int(length / .035))
        points = [p]
        for k in range(n):
            way = way + rng.normal(0, .11, 3) * (1, 1, .5)
            way /= np.linalg.norm(way)
            p = p + way * length / n
            points.append(p)
            if order < 3 and k >= 1 and rng.uniform() < (.85, .80, .6)[order]:
                turn = (1 if k % 2 else -1) * rng.uniform(.45, .95)
                c, s = math.cos(turn), math.sin(turn)
                new = np.array([way[0] * c - way[1] * s, way[0] * s + way[1] * c, way[2] + rng.normal(0, .25)])
                grow(p, new, length * rng.uniform(.30, .58) * (1.15 - .7 * k / n), radius * (1 - .7 * k / n) * .62, order + 1)
        line = curve.splines.new('POLY')
        line.points.add(len(points) - 1)
        for k, q in enumerate(points):
            line.points[k].co = (*q, 1)
            line.points[k].radius = max(.0028, radius * (1 - .75 * k / len(points)))

    grow(np.zeros(3), np.array([0, 1.0, 0]), .95, .014, 0)
    o = bpy.data.objects.new(curve.name, curve)
    scene.collection.objects.link(o)
    o.data.materials.append(bpy.data.materials.new(curve.name))
    bpy.context.view_layer.update()
    mesh = bpy.data.objects.new(curve.name + '_mesh', bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get())))
    scene.collection.objects.link(mesh)
    bpy.data.objects.remove(o)
    return mesh


def mesh_of(name, points, faces, tones=None):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata([tuple(p) for p in points], [], faces)
    mesh.materials.append(bpy.data.materials.new(name))
    if tones is not None:
        mesh.color_attributes.new('tone', 'FLOAT_COLOR', 'POINT').data.foreach_set('color', np.c_[tones, np.ones(len(tones))].astype(np.float32).ravel())
    else:
        mesh.polygons.foreach_set('use_smooth', np.ones(len(faces), bool))
    o = bpy.data.objects.new(name, mesh)
    scene.collection.objects.link(o)
    return o


def fir_bough(seed):
    """A flat fan of shoots full of needles, a meter long, and the snow that lies on it"""
    rng = np.random.default_rng(seed)
    shoots = []

    def grow(p, way, length, order):
        n = max(3, int(length / .03))
        path = [p]
        for k in range(n):
            way = way + rng.normal(0, .05, 3) * (1, 1, .4)
            way /= np.linalg.norm(way)
            path.append(path[-1] + way * length / n)
        shoots.append((np.array(path), order))
        if order == 2 or length < .07:
            return
        step, d, side = (.046, .036)[order], (.05, .035)[order], 1 if rng.uniform() < .5 else -1
        while d < length * .97:
            f = d / length
            k = min(n - 1, int(f * n))
            turn = side * rng.uniform(.75, 1.05) * (1 - .25 * f)
            c, s = math.cos(turn), math.sin(turn)
            way2 = path[k + 1] - path[k]
            way2 /= np.linalg.norm(way2)
            long = .47 * min(1, (f + .10) / .30) * (1 - f) ** .75 + .05 if order == 0 else length * .42 * (1 - .75 * f)
            grow(path[k], np.array([way2[0] * c - way2[1] * s, way2[0] * s + way2[1] * c, rng.normal(0, .10)]), long * rng.uniform(.78, 1.15), order + 1)
            side, d = -side, d + step * rng.uniform(.6, 1.1)

    grow(np.zeros(3), np.array([0, 1.0, .02]), .97, 0)
    points, faces, tones, wood, wood_faces, lumps, lump_faces = [], [], [], [], [], [], []
    ball = [(math.cos(a) * math.cos(b), math.sin(a) * math.cos(b), math.sin(b)) for b in np.linspace(-pi / 2, pi / 2, 6) for a in np.linspace(0, 2 * pi, 9)[:-1]]
    for path, order in shoots:
        thin = (.009, .0045, .0028)[order]
        last = len(path) - 2
        for k, (a, b) in enumerate(zip(path[:-1], path[1:])):
            way = (b - a) / np.linalg.norm(b - a)
            side = np.array([-way[1], way[0], 0])
            n = len(wood)
            wood += [a - side * thin, a + side * thin, b + side * thin, b - side * thin]
            wood_faces.append((n, n + 1, n + 2, n + 3))
            for _ in range(14):
                root, around = a + (b - a) * rng.uniform(), rng.uniform(-.35, pi + .35)
                out = side * math.cos(around) + np.array([0, 0, 1]) * math.sin(around) * .8
                needle = way * rng.uniform(.5, .9) + out
                needle *= rng.uniform(.020, .032) / np.linalg.norm(needle)
                flat = np.cross(needle, (0, 0, 1))
                flat *= .0022 / max(np.linalg.norm(flat), 1e-6)
                n = len(points)
                points += [root - flat, root + flat, root + needle]
                faces.append((n, n + 1, n + 2))
                tones += [np.array([.9, 1, 1.05]) * rng.uniform(.55, 1.5)] * 3
            heap = math.sin(a[0] * 17 + seed) + math.sin(a[1] * 13 + 2 * seed)    # Snow lies in heaps, and the tips stay green
            if order and k < last and rng.uniform() < .44 + .28 * heap:
                n, size = len(lumps), rng.uniform(.008, .015)
                middle, long = (a + b) / 2 + (0, 0, .012), rng.uniform(1.0, 2.2)
                lumps += [middle + size * (way * x * long + side * y * rng.uniform(.8, 1.15) + np.array([0, 0, z * .6])) for x, y, z in ball]
                lump_faces += [(n + 8 * i + j, n + 8 * i + (j + 1) % 8, n + 8 * i + 8 + (j + 1) % 8, n + 8 * i + 8 + j) for i in range(5) for j in range(8)]
    return mesh_of('needles', points, faces, np.array(tones)), mesh_of('wood', wood, wood_faces), mesh_of('snow', lumps, lump_faces)


if __name__ == '__main__':
    (WORK / 'raw').mkdir(exist_ok=True)
    if 'firs' not in sys.argv:
        bare = [twig(k) for k in (1, 2, 3, 4)]
        sheet('twigs_bare', [([o], (0, 0, 1), (0, 1, 0)) for o in bare], .62)
        sheet('twigs_frost', [([o], (0, 0, 1), (0, 1, 0)) for o in bare], .95)
    boughs = [fir_bough(k) for k in (11, 12, 13, 14)]
    sheet('fir_snow', [(b, (0, 0, 1), (0, 1, 0)) for b in boughs], .30)
    sheet('fir_green', [(b[:2], (0, 0, 1), (0, 1, 0)) for b in boughs], 0)
