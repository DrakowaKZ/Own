"""Turns the O3DE level of zone 1 into files for Unreal: python export_scene.py <game folder> <output folder> [--dense <cache folder> [2k|4k|8k]]
--dense: scans, rocks and firs at full detail from Poly Haven (about 0.4 GB is downloaded once) instead of the light ones of the game.
O3DE: meters, right-handed, Z up. The models are written as real glTF (Y up); Unreal then shows (x, -y, z) * 100.
scene.json holds places and materials, already in Unreal's axes and centimeters."""
import json, shutil, struct, sys
from math import cos, radians, sin
from pathlib import Path
import numpy as np
from PIL import Image

GAME, OUT, MORE = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve(), sys.argv[3:]
sys.path[:0] = [str(Path(__file__).resolve().parents[1]), str(Path(__file__).resolve().parents[1] / 'scans')]
sys.argv = ['make_zone1.py', str(GAME)]
import make_zone1 as z

DENSE, TWINS = None, {}
if MORE:
    assert MORE[0] == '--dense' and len(MORE) in (2, 3), __doc__
    cache = Path(MORE[1]).resolve()
    sys.argv = ['bake.py', str(cache), str(GAME)]
    import bake, dense
    DENSE = dense.Dense(cache, MORE[2] if len(MORE) > 2 else '4k', bake)
    TWINS = dense.models(DENSE, z.art, z)

SKIP = ('shard', 'shadow_', 'thrower', 'armored', 'drone', 'snowflakes')    # Enemies and falling snow are not part of the trial
FINE = 64.0      # Around the stop the ground has points every 20 cm
for part in ('Meshes', 'Textures'):
    shutil.rmtree(OUT / part, ignore_errors=True)
    (OUT / part).mkdir(parents=True)


def read_glb(path):
    data = path.read_bytes()
    n = struct.unpack('<I', data[12:16])[0]
    g, blob = json.loads(data[20:20 + n]), data[28 + n:]

    def get(k, kind, width):
        a, view = g['accessors'][k], g['bufferViews'][g['accessors'][k]['bufferView']]
        return np.frombuffer(blob, kind, a['count'] * width, view.get('byteOffset', 0) + a.get('byteOffset', 0)).reshape(-1, width)
    p = g['meshes'][0]['primitives'][0]
    return (*(get(p['attributes'][k], np.float32, w) for k, w in (('POSITION', 3), ('NORMAL', 3), ('TEXCOORD_0', 2))), get(p['indices'], np.uint32, 1).ravel())


def write_glb(name, parts):
    """parts: (material, points, normals, uv, index) in O3DE's axes. Returns the box in Unreal's centimeters."""
    blob, views, accessors, primitives = b'', [], [], []
    for k, (_, points, normals, uv, index) in enumerate(parts):
        length = np.linalg.norm(normals, axis=1, keepdims=True)
        normals = np.where(length > 1e-6, normals / np.maximum(length, 1e-6), (0, 0, 1))
        first = len(accessors)
        for data, kind, comp, target in ((points[:, [0, 2, 1]] * (1, 1, -1), 'VEC3', 5126, 34962), (normals[:, [0, 2, 1]] * (1, 1, -1), 'VEC3', 5126, 34962),
                                         (uv, 'VEC2', 5126, 34962), (index, 'SCALAR', 5125, 34963)):
            data = np.ascontiguousarray(data, np.float32 if comp == 5126 else np.uint32)
            accessor = {'bufferView': len(views), 'componentType': comp, 'count': len(data), 'type': kind}
            if len(accessors) == first:
                accessor.update(min=data.min(0).tolist(), max=data.max(0).tolist())
            accessors.append(accessor)
            views.append({'buffer': 0, 'byteOffset': len(blob), 'byteLength': data.nbytes, 'target': target})
            blob += data.tobytes()
        primitives.append({'attributes': {'POSITION': first, 'NORMAL': first + 1, 'TEXCOORD_0': first + 2}, 'indices': first + 3, 'material': k})
    text = json.dumps({'asset': {'version': '2.0', 'generator': 'export_scene.py'}, 'scene': 0, 'scenes': [{'nodes': [0]}], 'nodes': [{'mesh': 0, 'name': name}],
                       'meshes': [{'name': name, 'primitives': primitives}], 'materials': [{'name': p[0]} for p in parts],
                       'accessors': accessors, 'bufferViews': views, 'buffers': [{'byteLength': len(blob)}]}, separators=(',', ':')).encode()
    text += b' ' * (-len(text) % 4)
    (OUT / 'Meshes' / f'{name}.glb').write_bytes(struct.pack('<III', 0x46546C67, 2, 28 + len(text) + len(blob)) + struct.pack('<II', len(text), 0x4E4F534A)
                                                 + text + struct.pack('<II', len(blob), 0x004E4942) + blob)
    every = np.concatenate([p[1] for p in parts]).astype(float) * (100, -100, 100)
    return [every.min(0).round(2).tolist(), every.max(0).round(2).tolist()]


# ---------------------------------------------------------------- Materials

def material(name):
    v = json.loads((z.OUT / f'{name}.material').read_text())['propertyValues']
    get = v.get
    picture = lambda key: get(f'{key}.textureMap', '')[2:] or None
    color, base = np.array(get('baseColor.color', [1, 1, 1, 1])[:3], float), picture('baseColor')
    share = get('baseColor.factor', 1.0)
    if base and get('baseColor.textureBlendMode') == 'Lerp':
        multiply, plus = np.full(3, share), color * (1 - share)
    elif base:
        multiply, plus = color * share, color * (1 - share)
    else:
        multiply, plus = color, np.zeros(3)
    # O3DE gives the light of a material in EV100; one unit of the picture is one nit here
    nits = .125 * 2 ** get('emissive.intensity', 0) if get('emissive.enable') else 0.0
    mode = {'Cutout': 'masked', 'Blended': 'blend'}.get(get('opacity.mode'), 'opaque')
    return {'mode': 'unlit' if name == 'sky_dome' else mode, 'two_sided': bool(get('general.doubleSided')), 'shadows': get('general.castShadows', True),
            'multiply': multiply.tolist(), 'plus': plus.tolist(), 'tile': [get('uv.tileU', 1.0), get('uv.tileV', 1.0)],
            'roughness': 1.0 if picture('roughness') else get('roughness.factor', 1.0), 'metallic': 1.0 if picture('metallic') else get('metallic.factor', 0.0),
            'specular': get('specularF0.factor', .5), 'opacity': get('opacity.factor', 1.0), 'emissive': (np.array(get('emissive.color', [1, 1, 1, 1])[:3]) * nits).tolist(),
            'textures': {k: t for k in ('baseColor', 'normal', 'roughness', 'metallic', 'emissive', 'opacity') if (t := picture(k))}}


# ---------------------------------------------------------------- The level

entities = json.loads((GAME / 'Levels' / z.LEVEL / f'{z.LEVEL}.prefab').read_text())['Entities']


def matrix(entity):
    t = next(c for c in entity['Components'].values() if c['$type'] == z.TRANSFORM)
    data = t.get('Transform Data', {})
    a, b, c = (radians(q) for q in data.get('Rotate', (0, 0, 0)))
    rx = np.array([[1, 0, 0], [0, cos(a), -sin(a)], [0, sin(a), cos(a)]])
    ry = np.array([[cos(b), 0, sin(b)], [0, 1, 0], [-sin(b), 0, cos(b)]])
    rz = np.array([[cos(c), -sin(c), 0], [sin(c), cos(c), 0], [0, 0, 1]])
    m = np.eye(4)
    m[:3, :3], m[:3, 3] = rx @ ry @ rz, data.get('Translate', (0, 0, 0))
    scale = data.get('UniformScale', 1.0)
    m[:3, :3] *= scale
    parent = entities.get(t.get('Parent Entity'))
    return matrix(parent) @ m if parent else m


MIRROR = np.diag([1.0, -1.0, 1.0])
kinds = lambda entity: {c['$type']: c for c in entity['Components'].values()}
groups, lights, shapes, used = {}, [], {}, set()
for key, entity in entities.items():
    parts = kinds(entity)
    if 'AZ::Render::EditorMeshComponent' in parts:
        config = lambda kind: parts[kind]['Controller']['Configuration']
        file = config('AZ::Render::EditorMeshComponent')['ModelAsset']['assetHint'].split('/')[-1].removesuffix('.glb.azmodel')
        name = config('EditorMaterialComponent')['materials']['{}']['MaterialAsset']['assetHint'].split('/')[-1].removesuffix('.azmaterial')
        if not file.startswith(SKIP):
            groups.setdefault(parts[z.TRANSFORM]['Parent Entity'], []).append((file, name))
    if 'AZ::Render::EditorAreaLightComponent' in parts:
        c = parts['AZ::Render::EditorAreaLightComponent']['Controller']['Configuration']
        assert c['LightType'] == 6 and c['IntensityMode'] == 1, entity['Name']
        p = matrix(entity)[:3, 3]
        lights.append({'name': entity['Name'], 'position': (MIRROR @ p * 100).round(2).tolist(), 'color': c['Color'], 'candela': c['Intensity'],
                       'radius': c['AttenuationRadius'] * 100, 'shadows': bool(np.hypot(*(p[:2] - z.STOP)) < 45)})

files = {f.stem.lower(): f for f in z.OUT.glob('*.glb')}
MATERIALS, meshes, objects = {}, {}, []


def mesh_of(parts):
    """One mesh for a whole model; glass apart, because Nanite cannot draw it"""
    key = tuple(sorted(parts))
    if key not in shapes:
        shapes[key] = []
        name = files[key[0][0]].stem.removesuffix('_' + key[0][1])
        if name in TWINS:
            every = [(m, v[:, :3], v[:, 3:6], v[:, 6:], index.ravel()) for m, (v, index) in TWINS[name]().items()]
        else:
            every = [(m, *read_glb(files[f])) for f, m in key]
        for m, *_ in every:
            MATERIALS.setdefault(m, DENSE.materials[m] if DENSE and m in DENSE.materials else material(m))
        for solid in (True, False):
            chosen = [part for part in every if (MATERIALS[part[0]]['mode'] in ('opaque', 'masked', 'scan', 'leaf')) == solid]
            if chosen:
                full = name if solid else f'{name}_clear'
                while full in meshes:
                    full += '_b'
                meshes[full] = {'box': write_glb(full, chosen), 'slots': [c[0] for c in chosen], 'nanite': solid, 'shadows': any(MATERIALS[c[0]]['shadows'] for c in chosen)}
                shapes[key].append(full)
    return shapes[key]


for parent, parts in groups.items():
    m = matrix(entities[parent])
    turn = MIRROR @ m[:3, :3] @ MIRROR
    scale = np.linalg.norm(turn[:, 0])
    for name in mesh_of(parts):
        objects.append({'name': entities[parent]['Name'], 'mesh': name, 'position': (MIRROR @ m[:3, 3] * 100).round(3).tolist(),
                        'axis_x': (turn[:, 0] / scale).round(7).tolist(), 'axis_z': (turn[:, 2] / scale).round(7).tolist(), 'scale': round(float(scale), 5)})

# ---------------------------------------------------------------- The ground: tiles of 128 m, fine ones at the stop

height = np.asarray(Image.open(z.OUT / 'zone1_height_gsi16.tif'), float) / 65535 * z.HEIGHT_RANGE - 32


def ground(x, y):
    """Between the points of the height map, as the terrain does"""
    a, b = np.clip(x + 512, 0, 1022.999), np.clip(512 - y, 0, 1022.999)
    i, j = a.astype(int), b.astype(int)
    u, v = a - i, b - j
    return (height[j, i] * (1 - u) + height[j, i + 1] * u) * (1 - v) + (height[j + 1, i] * (1 - u) + height[j + 1, i + 1] * u) * v


def noise(x, y):
    """Small waves of the wind on the snow, 0..1"""
    a = np.sin(1.9 * x + .9 * y + 1.6 * np.sin(.7 * y - .3 * x)) * .5 + np.sin(4.7 * x + 2.1 * y + 1.3 * np.sin(1.7 * y)) * .3 + np.sin(9.1 * x - 3.3 * y + np.sin(5.1 * y)) * .2
    return a * .5 + .5


lines = np.concatenate([z.STREET, *z.LANES])


def tile(name, x0, x1, y0, y1, step):
    xs, ys = np.linspace(x0, x1, round((x1 - x0) / step) + 1), np.linspace(y0, y1, round((y1 - y0) / step) + 1)
    x, y = np.meshgrid(xs, ys)
    h = ground(x, y)
    if step < 1:
        near = lines[(np.abs(lines - z.STOP) < FINE + 40).all(1)]
        road = np.full(x.shape, 1e9)
        for px, py in near:
            road = np.minimum(road, np.hypot(x - px, y - py))
        edge = np.minimum.reduce([x - x0, x1 - x, y - y0, y1 - y])    # The rim meets the coarse tiles
        deck = np.maximum(np.abs(x - z.STOP[0]) - 7, np.abs(y - z.STOP[1]) - 4.5)
        h = h + .055 * noise(x, y) * z.smooth(7.6, 10, road) * z.smooth(0, 2, edge) * z.smooth(0, 1.5, deck)
    gy, gx = np.gradient(h, ys, xs)
    normals = np.stack([-gx, -gy, np.ones_like(h)], -1).reshape(-1, 3)
    points = np.stack([x, y, h], -1).reshape(-1, 3)
    uv = np.stack([(x + 512.5) / 1024, (512.5 - y) / 1024], -1).reshape(-1, 2)
    w = len(xs)
    q = (np.arange(len(ys) - 1)[:, None] * w + np.arange(w - 1)).ravel()
    index = np.stack([q, q + 1, q + w + 1, q, q + w + 1, q + w], 1).ravel()
    meshes[name] = {'box': write_glb(name, [('ground', points, normals, uv, index)]), 'slots': ['ground'], 'nanite': True, 'shadows': True}
    objects.append({'name': name, 'mesh': name, 'position': [0, 0, 0], 'axis_x': [1, 0, 0], 'axis_z': [0, 0, 1], 'scale': 1.0})


sx, sy = (round(float(v)) for v in z.STOP)
fx, fy = (max(-512, sx - FINE), min(511, sx + FINE)), (max(-511, sy - FINE), min(512, sy + FINE))
tile('ground_stop', *fx, *fy, .2)
for k, (x0, x1, y0, y1) in enumerate(((-512, fx[0], -511, 512), (fx[1], 511, -511, 512), (fx[0], fx[1], -511, fy[0]), (fx[0], fx[1], fy[1], 512))):
    if x1 - x0 >= 1 and y1 - y0 >= 1:
        for i in range(int(np.ceil((x1 - x0) / 256))):
            for j in range(int(np.ceil((y1 - y0) / 256))):
                tile(f'ground_{k}_{i}_{j}', x0 + 256 * i, min(x1, x0 + 256 * i + 256), y0 + 256 * j, min(y1, y0 + 256 * j + 256), 1)

# ---------------------------------------------------------------- Pictures

textures = {}


def picture(file, kind):
    if file not in textures:
        shutil.copy(DENSE.pictures[file] if DENSE and file in DENSE.pictures else z.OUT / file, OUT / 'Textures' / file)
        textures[file] = kind


KIND = {'baseColor': 'color', 'emissive': 'color', 'normal': 'normal', 'roughness': 'mask', 'metallic': 'mask', 'opacity': 'mask', 'arm': 'mask'}
layers = []
for name in ('ice', 'rock', 'road', 'dirt', 'snow', 'grass'):
    layers.append({'name': name, **material(name), 'share': json.loads((z.OUT / f'{name}.material').read_text())['propertyValues'].get('baseColor.factor', .4)})
for m in [*MATERIALS.values(), *layers]:
    for k, file in m['textures'].items():
        picture(file, KIND[k])
picture('zone1_macro_color.png', 'color')
masks = [np.asarray(Image.open(z.OUT / f"zone1_{layer['name']}_gsi8.png").convert('L')) for layer in layers]
for k in (0, 1):
    Image.fromarray(np.stack(masks[3 * k:3 * k + 3], -1)).save(OUT / 'Textures' / f'ground_masks_{k}.png')
    textures[f'ground_masks_{k}.png'] = 'mask'
for name, color, kind in (('plain_white', (255, 255, 255), 'color'), ('plain_mask', (255, 255, 255), 'mask'), ('plain_normal', (128, 128, 255), 'normal')):
    Image.new('RGB', (8, 8), color).save(OUT / 'Textures' / f'{name}.png')
    textures[f'{name}.png'] = kind

deck = z.height_at(*z.STOP) + .25
scene = {'materials': MATERIALS, 'layers': layers, 'textures': textures, 'meshes': meshes, 'objects': objects, 'lights': lights,
         'sun': {'way': (MIRROR @ -z.TO_SUN).tolist(), 'color': [1.0, .70, .42], 'lux': 2.5 * 2 ** 2.9}, 'sky_light': 2 ** .3,
         'stop': (MIRROR @ np.array([*z.STOP, deck]) * 100).tolist()}
(OUT / 'scene.json').write_text(json.dumps(scene, indent=1) + '\n', newline='\n')
print(len(meshes), 'meshes', len(objects), 'objects', len(lights), 'lights', len(MATERIALS), 'materials', len(textures), 'textures', sum(f.stat().st_size for f in OUT.rglob('*') if f.is_file()) // 10 ** 6, 'MB')
