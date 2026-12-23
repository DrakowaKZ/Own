"""Turns scans of Poly Haven into light models for the first zone: fewer triangles, Z up, snow baked on everything that looks to the sky.
All the sources are CC0 (https://polyhaven.com/license). The result is in the repository, so this has to run only when the list changes:
  npm install @gltf-transform/core meshoptimizer      (in the work folder)
  python bake.py <work folder> <game folder> <where the sun is> <SKY_LOW>          (downloads what is missing into <work folder>/md and tx)"""
import json, struct, subprocess, sys, urllib.request
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import numpy as np
from PIL import Image, ImageFilter

WORK, OUT = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve() / 'Zones/Zone1'
MODELS, TILES, RAW = WORK / 'md', WORK / 'tx', WORK / 'raw'

# Source: resolution, snow (0..1), grade (saturation, red, green, blue), and its pieces: name, node in the file, triangles, scale
SOURCES = {
    'namaqualand_boulder_03': ('1k', .9, (.35, 1.15, 1.10, 1.25), [('boulder_b', None, 2400, 1.0)]),
    'namaqualand_boulder_04': ('1k', .9, (.35, 1.20, 1.12, 1.28), [('boulder_c', None, 2600, 1.0)]),
    'rock_moss_set_01': ('1k', .85, (.25, 1.45, 1.40, 1.62), [(f'rock_{k}', k, 1100, 1.0) for k in range(6)]),
    'concrete_road_barrier': ('1k', .8, (.9, .95, .95, 1.0), [('barrier', None, 1500, 1.0)]),
    'covered_car': ('1k', .95, (1.0, 1.1, 1.0, 1.1), [('covered_car', None, 6000, 1.0)]),
    'dead_tree_trunk_02': ('1k', .7, (.7, 1.0, .95, .95), [('dead_trunk', None, 3600, 1.2)]),
    'tree_stump_01': ('1k', .8, (.7, 1.0, .95, .95), [('stump', None, 2600, 1.0)]),
    'metal_trash_can': ('1k', .7, (1, 1, 1, 1), [('trash_can', (0, 1, 2, 3), 2400, 1.0), ('trash_can_rusty', (4, 5, 6, 7), 2400, 1.0)]),
    'utility_box_02': ('1k', .8, (.9, .9, 1.0, 1.0), [('utility_box', None, 2600, 1.0)]),
    'trashbag': ('1k', .7, (1, 1, 1, 1), [('trash_bag', None, 1500, 1.1)]),
    'old_tyre': ('1k', .8, (1, 1, 1, 1), [('tyre', None, 1400, 1.0)]),
    'water_manhole_cover': ('1k', .15, (1, 1, 1, 1), [('manhole', None, 900, 1.0)]),
    'street_lamp_01': ('1k', .5, (1, 1.5, 1.4, 1.5), [('street_lamp', None, 9000, 1.35)])}
MATERIALS = {'street_lamp_01_glass': 'lamp_glass', 'street_lamp_01_bulb': 'lamp'}    # These come from make_zone1.py

# Surfaces that repeat: source and the material they are for
SURFACES = [('snow_02', 'snow'), ('asphalt_02', 'road'), ('withered_grass', 'grass'), ('rock_face_03', 'rock'), ('bark_willow', 'bark'),
            ('cracked_concrete_wall', 'concrete'), ('square_concrete_pavers', 'walk'), ('weathered_planks', 'wood'), ('worn_asphalt', 'dirt'),
            ('blue_metal_plate', 'container_blue'), ('rusty_painted_metal', 'container_red'), ('rusty_metal_02', 'rust'), ('damaged_plaster', 'wall_rose')]


def get(url):
    return urllib.request.urlopen(urllib.request.Request(url, headers={'User-Agent': 'Mozilla/5.0 (asset-fetch)'}), timeout=90).read()


def download():
    def model(name):
        folder, size = MODELS / f'{name}_{SOURCES[name][0]}' / name, SOURCES[name][0]
        if not (folder / 'done').exists():
            files = json.loads(get(f'https://api.polyhaven.com/files/{name}'))['gltf'][size]['gltf']
            for path, url in [(f'{name}.gltf', files['url'])] + [(p, f['url']) for p, f in files['include'].items()]:
                assert '..' not in path and url.startswith('https://dl.polyhaven.org/')
                (folder / path).parent.mkdir(parents=True, exist_ok=True)
                (folder / path).write_bytes(get(url))
            (folder / 'done').touch()

    def tile(name):
        files = None
        for kind in ('Diffuse', 'nor_gl', 'arm', 'Displacement'):
            path = TILES / f'{name}_{kind}_2k.jpg'
            if not path.exists():
                files = files or json.loads(get(f'https://api.polyhaven.com/files/{name}'))
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(get(files[kind]['2k']['jpg']['url']))

    with ThreadPoolExecutor(8) as pool:
        list(pool.map(model, SOURCES))
        list(pool.map(tile, [s for s, _ in SURFACES]))


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def lumps(p):
    """A cheap noise in space, -1..1"""
    x, y, z = p[..., 0], p[..., 1], p[..., 2]
    return (np.sin(5.1 * x + 2.3 * np.sin(3.7 * y)) + np.sin(4.3 * y + 1.9 * np.sin(4.9 * z)) + np.sin(6.7 * z + 2.1 * np.sin(5.3 * x)) + .8 * np.sin(17 * x + 13 * y) * np.sin(15 * z + 11 * y)) / 3.8


def sky_view(meshes, n):
    """How much each pixel of the texture looks up, from the triangles that use it"""
    up, where = np.full((n, n), -1.0), np.zeros((n, n, 3))
    for v, index in meshes:
        for a, b, c in v[index]:
            q = np.array([a[6:], b[6:], c[6:]]) * n
            low, high = np.floor(q.min(0) - 1).astype(int), np.ceil(q.max(0) + 1).astype(int)
            d = (q[1, 0] - q[0, 0]) * (q[2, 1] - q[0, 1]) - (q[2, 0] - q[0, 0]) * (q[1, 1] - q[0, 1])
            if abs(d) < 1e-9 or (high - low).max() > n:
                continue
            x, y = np.meshgrid(np.arange(low[0], high[0] + 1) + .5, np.arange(low[1], high[1] + 1) + .5)
            s = ((x - q[0, 0]) * (q[2, 1] - q[0, 1]) - (q[2, 0] - q[0, 0]) * (y - q[0, 1])) / d
            t = ((q[1, 0] - q[0, 0]) * (y - q[0, 1]) - (x - q[0, 0]) * (q[1, 1] - q[0, 1])) / d
            grow = 1.5 / sqrt_area(d)
            inside = (s > -grow) & (t > -grow) & (s + t < 1 + grow)
            i, j, s, t = (y[inside] - .5).astype(int) % n, (x[inside] - .5).astype(int) % n, s[inside][:, None], t[inside][:, None]
            normal = a[3:6] * (1 - s - t) + b[3:6] * s + c[3:6] * t
            up[i, j] = normal[:, 2] / np.linalg.norm(normal, axis=1)
            where[i, j] = a[:3] * (1 - s - t) + b[:3] * s + c[:3] * t
    return up, where


sqrt_area = lambda d: max(1.0, abs(d) ** .5)


def grade(rgb, how):
    grey = (rgb @ np.array([.30, .59, .11]))[..., None]
    return np.clip((grey + (rgb - grey) * how[0]) * np.array(how[1:]), 0, 1)


def picture(path):
    return np.asarray(Image.open(path).convert('RGB'), float) / 255


def save(name, rgb, quality=88):
    Image.fromarray((np.clip(rgb, 0, 1) * 255 + .5).astype(np.uint8)).save(OUT / name, quality=quality, subsampling=0)


def write_material(name, values, textures):
    material = {'materialType': '@gemroot:Atom_Feature_Common@/Assets/Materials/Types/StandardPBR.materialtype', 'materialTypeVersion': 5,
                'propertyValues': {**values, **{f'{k}.textureMap': f'./{v}' for k, v in textures.items()}}}
    (OUT / f'{name}.material').write_text(json.dumps(material, indent=4) + '\n', newline='\n')


def write_glb(name, v, index):
    v, blob, views, accessors = v.astype(np.float32), b'', [], []
    for data, kind, comp, target in ((v[:, :3], 'VEC3', 5126, 34962), (v[:, 3:6], 'VEC3', 5126, 34962), (v[:, 6:], 'VEC2', 5126, 34962), (index.astype(np.uint32).ravel(), 'SCALAR', 5125, 34963)):
        raw = data.tobytes()
        views.append({'buffer': 0, 'byteOffset': len(blob), 'byteLength': len(raw), 'target': target})
        blob += raw
        accessors.append({'bufferView': len(views) - 1, 'componentType': comp, 'count': len(data), 'type': kind})
    accessors[0].update(min=v[:, :3].min(0).tolist(), max=v[:, :3].max(0).tolist())
    gltf = {'asset': {'version': '2.0', 'generator': 'bake.py'}, 'scene': 0, 'scenes': [{'nodes': [0]}], 'nodes': [{'mesh': 0, 'name': name}],
            'meshes': [{'name': name, 'primitives': [{'attributes': {'POSITION': 0, 'NORMAL': 1, 'TEXCOORD_0': 2}, 'indices': 3, 'material': 0}]}],
            'materials': [{'name': name}], 'accessors': accessors, 'bufferViews': views, 'buffers': [{'byteLength': len(blob)}]}
    text = json.dumps(gltf, separators=(',', ':')).encode()
    text += b' ' * (-len(text) % 4)
    (OUT / f'{name}.glb').write_bytes(struct.pack('<III', 0x46546C67, 2, 28 + len(text) + len(blob)) + struct.pack('<II', len(text), 0x4E4F534A) + text
                                      + struct.pack('<II', len(blob), 0x004E4942) + blob)


def bake_model(source):
    size, snow, how, pieces = SOURCES[source]
    folder, found, catalog = MODELS / f'{source}_{size}' / source, {}, {}
    for name, _, _, scale in pieces:
        parts = {}
        for part in json.loads((RAW / f'{name}.json').read_text()):
            v = np.frombuffer((RAW / f"{part['file']}.v").read_bytes(), np.float32).reshape(-1, 8).astype(float)
            index = np.frombuffer((RAW / f"{part['file']}.i").read_bytes(), np.uint32).reshape(-1, 3)
            v = np.concatenate([v[:, [0]], -v[:, [2]], v[:, [1]], v[:, [3]], -v[:, [5]], v[:, [4]], v[:, 6:]], 1)
            v[:, 3:6] /= np.maximum(np.linalg.norm(v[:, 3:6], axis=1, keepdims=True), 1e-9)
            parts.setdefault(part['material'], []).append((v, index))
        every = np.concatenate([v[:, :3] for p in parts.values() for v, _ in p])
        middle = np.array([*(every[:, :2].min(0) + every[:, :2].max(0)) / 2, every[:, 2].min()])
        size3 = (every.max(0) - every.min(0)) * scale
        catalog[f'scan_{name}'] = {'size': [round(float(x), 3) for x in size3], 'materials': [], 'triangles': 0}
        for material, list_ in parts.items():
            first, vs, ids = 0, [], []
            for v, index in list_:
                v[:, :3] = (v[:, :3] - middle) * scale
                vs.append(v)
                ids.append(index + first)
                first += len(v)
            v, index = np.concatenate(vs), np.concatenate(ids)
            short = MATERIALS.get(material, f'scan_{material}')
            write_glb(f'scan_{name}_{short}', v, index)
            catalog[f'scan_{name}']['materials'].append(short)
            catalog[f'scan_{name}']['triangles'] += len(index)
            if material not in MATERIALS:
                found.setdefault(material, []).append((v, index))
    gltf = json.loads((folder / f'{source}.gltf').read_text())
    for material, meshes in found.items():
        m = next(m for m in gltf['materials'] if m['name'] == material)
        file = lambda t: folder / gltf['images'][gltf['textures'][t['index']]['source']]['uri']
        rgb, normal, arm = picture(file(m['pbrMetallicRoughness']['baseColorTexture'])), picture(file(m['normalTexture'])), picture(file(m['pbrMetallicRoughness']['metallicRoughnessTexture']))
        rgb = grade(rgb, how)
        up, where = sky_view(meshes, len(rgb))
        light = rgb.mean(-1)
        cover = smooth(*((.62, .85) if 'rock' in source or 'boulder' in source else (.42, .70)), up + .22 * lumps(where) + .5 * (light - light.mean())) * snow
        cover = np.asarray(Image.fromarray((cover * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.2)), float)[..., None] / 255
        name = f'scan_{material}'
        save(f'{name}_basecolor.jpg', rgb * (1 - cover) + cover * np.array([.87, .90, .95]) * (.95 + .07 * lumps(where * 2)[..., None]))
        save(f'{name}_normal.jpg', normal * (1 - .75 * cover) + .75 * cover * np.array([.5, .5, 1.0]), 92)
        save(f'{name}_roughness.jpg', arm[..., [1]].repeat(3, 2) * (1 - cover) + .7 * cover)
        maps = {'baseColor': f'{name}_basecolor.jpg', 'normal': f'{name}_normal.jpg', 'roughness': f'{name}_roughness.jpg'}
        if (arm[..., 2] * (1 - cover[..., 0])).max() > .6 and source != 'rock_moss_set_01':
            save(f'{name}_metallic.jpg', arm[..., [2]].repeat(3, 2) * (1 - cover))
            maps['metallic'] = f'{name}_metallic.jpg'
        write_material(name, {'roughness.lowerBound': 0.0, 'roughness.upperBound': 1.0}, maps)
    return catalog


def cloud(n, size, seed, octaves=5, rough=.55):
    """Noise that repeats, about -1..1. size: the biggest lumps, in pixels"""
    rng, f = np.random.default_rng(seed), np.hypot(*np.meshgrid(np.fft.fftfreq(n) * n, np.fft.rfftfreq(n) * n, indexing='ij'))
    total = np.zeros((n, n))
    for k in range(octaves):
        band = n / size * 2 ** k
        wave = np.fft.irfft2(np.fft.rfft2(rng.normal(size=(n, n))) * np.exp(-((f - band) / (band * .5)) ** 2), (n, n))
        total += wave / wave.std() * rough ** k
    return total / total.std() * .5


def tile(name, kind, n=2048, times=1):
    """A surface of Poly Haven, repeated so many times"""
    side = n // times
    a = np.asarray(Image.open(TILES / f'{name}_{kind}_2k.jpg').convert('RGB').resize((side, side), Image.LANCZOS), float) / 255
    return np.tile(a, (times, times, 1))


def slope(height, strength):
    gx, gy = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * strength, (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * strength
    n = np.stack([-gx, gy, np.ones_like(gx)], -1)
    return n / np.linalg.norm(n, axis=-1, keepdims=True) * .5 + .5


def join(a, b):
    """Two normal maps in one"""
    a, b = a * 2 - 1, b * 2 - 1
    n = np.stack([a[..., 0] + b[..., 0], a[..., 1] + b[..., 1], a[..., 2] * b[..., 2]], -1)
    return n / np.linalg.norm(n, axis=-1, keepdims=True) * .5 + .5


def write_surface(name, rgb, normal, rough, meters, **values):
    save(f'scan_{name}_basecolor.jpg', rgb, 90)
    save(f'scan_{name}_normal.jpg', normal, 90)
    save(f'scan_{name}_roughness.jpg', np.repeat(rough[..., None], 3, 2), 85)
    write_material(name, {'uv.tileU': 1 / meters, 'uv.tileV': 1 / meters, 'roughness.lowerBound': 0.0, 'roughness.upperBound': 1.0, **values},
                   {'baseColor': f'scan_{name}_basecolor.jpg', 'normal': f'scan_{name}_normal.jpg', 'roughness': f'scan_{name}_roughness.jpg'})


SNOW = np.array([.86, .89, .95])


def bake_surfaces():
    n = 2048
    terrain = lambda lerp: {'baseColor.factor': lerp, 'baseColor.textureBlendMode': 'Lerp'}    # The map of the whole zone shows through
    drift = cloud(n, 900, 1, 6)
    ripples = np.sin(2 * np.pi * (6 * np.arange(n)[:, None] / n + .16 * cloud(n, 700, 2, 3))) * .5
    grain = tile('snow_02', 'Diffuse', n, 2).mean(-1)
    snow = SNOW * (1 + .05 * drift + .30 * np.clip(grain - np.median(grain), -.12, .1))[..., None]
    snow_normal = join(tile('snow_02', 'nor_gl', n, 2), slope(9 * drift + 5 * ripples, 1.0))
    sparkle = np.random.default_rng(3).uniform(size=(n, n)) > .9985
    write_surface('snow', snow, snow_normal, np.where(sparkle, .12, .62 + .08 * drift), 6, **terrain(.55))
    write_material('roof_snow', {'uv.tileU': 1 / 4, 'uv.tileV': 1 / 4, 'roughness.factor': .7}, {'baseColor': 'scan_snow_basecolor.jpg', 'normal': 'scan_snow_normal.jpg'})

    # Asphalt after a thaw: wet and icy in the low places, old snow in the others
    base, bump, rough = tile('asphalt_02', 'Diffuse', n, 4), tile('asphalt_02', 'nor_gl', n, 4), tile('asphalt_02', 'arm', n, 4)[..., 1]
    low = cloud(n, 1000, 11, 5) + .25 * (rough - rough.mean())
    ice = smooth(-.05, .55, low)    # A soft edge, and the grain of the asphalt stays visible in the wet
    old = smooth(.45, .78, -low + .35 * cloud(n, 160, 12, 5))
    rgb = grade(base, (.5, .80, .82, .95)) * (1 - .50 * ice)[..., None]
    rgb = rgb * (1 - old[..., None]) + old[..., None] * SNOW * .93
    flat = np.clip(ice * .70, 0, 1)[..., None]
    normal = bump * (1 - flat) + flat * slope(cloud(n, 260, 13, 3), .5)
    normal = normal * (1 - old[..., None]) + old[..., None] * snow_normal
    road = rgb, normal, np.clip(rough * .9 * (1 - ice) + .20 * ice, 0, 1) * (1 - old) + .7 * old
    write_surface('road', *road, 11, **terrain(.75))
    write_material('road_top', {'uv.tileU': 1 / 11, 'uv.tileV': 1 / 11, 'roughness.lowerBound': 0.0, 'roughness.upperBound': 1.0},
                   {k: f'scan_road_{k.lower()}.jpg' for k in ('baseColor', 'normal', 'roughness')})

    # Slabs of the pavements with snow in the joints
    base, bump, arm = tile('square_concrete_pavers', 'Diffuse', n, 1), tile('square_concrete_pavers', 'nor_gl', n, 1), tile('square_concrete_pavers', 'arm', n, 1)
    old = smooth(.05, .55, cloud(n, 800, 21, 6) * .9 + .5 * (.75 - arm[..., 0]) - .12)[..., None]
    wet = smooth(.15, .5, cloud(n, 700, 22, 4))
    write_surface('walk', grade(base, (.35, .82, .82, .92)) * (1 - .35 * wet)[..., None] * (1 - old) + old * SNOW * .95, bump * (1 - old) + old * snow_normal,
                  (arm[..., 1] * (1 - .7 * wet)) * (1 - old[..., 0]) + .7 * old[..., 0], 3.2)

    base, bump, arm = tile('withered_grass', 'Diffuse', n, 2), tile('withered_grass', 'nor_gl', n, 2), tile('withered_grass', 'arm', n, 2)
    old = smooth(.25, .7, cloud(n, 700, 31, 6) + .8 * (.5 - base.mean(-1)))[..., None]
    write_surface('grass', grade(base, (1.1, .95, .84, .68)) * (1 - old) + old * SNOW * .95, bump * (1 - old) + old * snow_normal, arm[..., 1] * (1 - old[..., 0]) + .7 * old[..., 0], 5, **terrain(.6))
    for source, name, how, meters, lerp in (('worn_asphalt', 'dirt', (.6, 1.25, 1.1, 1.0), 4, .6), ('rock_face_03', 'rock', (.35, .72, .68, .78), 5, .6), ('bark_willow', 'bark', (.55, 1.05, 1.0, 1.05), 1.6, None),
                                            ('cracked_concrete_wall', 'concrete', (.25, .80, .79, .82), 4, None), ('rock_face_03', 'stone', (.25, .80, .77, .85), 3, None),
                                            ('weathered_planks', 'wood', (.8, 1.25, 1.1, .95), 2, None),
                                            ('blue_metal_plate', 'container_blue', (1.1, 1.5, 1.35, 1.25), 2.5, None), ('rusty_painted_metal', 'container_red', (1.0, 1.1, .9, .9), 2.5, None),
                                            ('rusty_metal_02', 'rust', (.9, 1.0, 1.0, 1.0), 2, None),
                                            ('blue_metal_plate', 'panel_white', (.12, 3.0, 2.95, 2.9), 2.5, None), ('damaged_plaster', 'wall_rose', (1.0, 1.05, .95, .9), 4, None)):
        base, arm, half = tile(source, 'Diffuse', 1024), tile(source, 'arm', 1024), cloud(1024, 500, 41, 4)
        rgb, normal = grade(base, how) * (.75 + .25 * arm[..., [0]]), tile(source, 'nor_gl', 1024)
        if name in ('rock', 'stone', 'dirt'):
            old = smooth(.35, .7, half)[..., None] * .8
            rgb, normal = rgb * (1 - old) + old * SNOW * .95, normal * (1 - old) + old * np.array([.5, .5, 1])
        write_surface(name, rgb, normal, arm[..., 1], meters, **(terrain(lerp) if lerp else {}))


def bake_sky(turn_to_sun, low):
    """A real evening sky for the dome and for the light of the sky. turn_to_sun: degrees from the north to the east, low: the lower edge of the dome"""
    import cv2
    path = WORK / 'hd' / f'{SKY}_8k.hdr'
    if not path.exists():
        path.parent.mkdir(exist_ok=True)
        path.write_bytes(get(json.loads(get(f'https://api.polyhaven.com/files/{SKY}'))['hdri']['8k']['hdr']['url']))
    sky = cv2.imread(str(path), cv2.IMREAD_UNCHANGED)[..., ::-1].astype(np.float32)
    h, w = sky.shape[:2]
    small = cv2.resize(sky[:h // 2], (512, 128), interpolation=cv2.INTER_AREA).sum(-1)
    sun = (np.unravel_index(small.argmax(), small.shape)[1] + .5) / 512
    sky = np.roll(sky, round((turn_to_sun / 360 - sun) * w), 1)

    def paint(rgb, up):
        t = smooth(0, 1, np.clip(up / 55, 0, 1))[..., None]
        rgb = np.maximum(rgb, 0) * (np.array([1.12, .91, .84]) * (1 - t) + np.array([.82, .86, 1.06]) * t)
        grey = (rgb @ np.array([.30, .59, .11]))[..., None]
        return np.maximum(grey + (rgb - grey) * 1.6, 0)

    rows, cols = round(8192 * (90 - low) / 360), 8192
    up = 90 - (np.arange(rows) + .5) / rows * (90 - low)
    rgb = paint(sky[:rows].copy(), np.repeat(up[:, None], cols, 1))
    middle = np.median(rgb[(up > 5) & (up < 50)].mean(-1))
    x = rgb / middle * .20
    bright = x.max(-1, keepdims=True)    # Only the brightest parts get softer, and then paler, but they keep their hue
    soft = np.where(bright < .4, bright, .4 + .6 * (1 - np.exp(-(bright - .4) / .9)))
    rgb = x / np.maximum(bright, 1e-6) * soft
    rgb += (soft - rgb) * smooth(.75, 1.0, soft) * np.array([1, .72, .45])
    rgb = np.where(rgb <= .0031, rgb * 12.92, 1.055 * np.maximum(rgb, 1e-6) ** (1 / 2.4) - .055)
    rgb = cv2.resize(rgb.astype(np.float32), (8192, 3072), interpolation=cv2.INTER_AREA)
    save('sky_dome_emissive.jpg', rgb + np.random.default_rng(9).uniform(-.5, .5, (*rgb.shape[:2], 1)) / 255, 90)

    # The light: linear values, without the sun, which has a light of its own; snow lights from below
    small = cv2.resize(sky, (512, 256), interpolation=cv2.INTER_AREA)
    up = np.repeat((90 - (np.arange(256) + .5) / 256 * 180)[:, None], 512, 1)
    light = np.minimum(paint(small, up) / middle * .30, .95)
    light = light * .7 + light.mean(-1, keepdims=True) * .3
    below = smooth(0, -6, up)[..., None]
    light = light * (1 - below) + np.array([.17, .155, .20]) * below
    turned = np.roll(light[:, ::-1], 256, 1)    # The engine counts the other way around, and its middle is the north
    Image.fromarray((np.clip(turned, 0, 1) * 255 + .5).astype(np.uint8)).save(OUT / 'sky_iblglobalcm.png')


SKY = 'belfast_sunset_puresky'


if __name__ == '__main__':
    download()
    RAW.mkdir(exist_ok=True)
    here, jobs = Path(__file__).resolve().parent, {}
    for source, (size, _, _, pieces) in SOURCES.items():
        jobs.setdefault(size, []).extend({'name': n, 'source': source, 'triangles': t, **({'node': node} if node is not None else {})} for n, node, t, _ in pieces)
    for size, list_ in jobs.items():    # simplify.mjs wants <folder>/<source>/<source>.gltf
        (RAW / f'jobs_{size}.json').write_text(json.dumps([{**j, 'folder': f"{j['source']}_{size}"} for j in list_]))
        subprocess.run(['node', here / 'simplify.mjs', MODELS, RAW, RAW / f'jobs_{size}.json'], cwd=WORK, check=True)
    bake_surfaces()
    bake_sky(float(sys.argv[3]), float(sys.argv[4]))
    catalog = {}
    with ThreadPoolExecutor(4) as pool:
        for part in pool.map(bake_model, SOURCES):
            catalog.update(part)
    (here / 'catalog.json').write_text(json.dumps(catalog, indent=1) + '\n', newline='\n')
    for name, c in catalog.items():
        print(name, c['size'], c['triangles'], c['materials'])
