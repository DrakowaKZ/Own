"""The rich look of the first zone: firs and frosted trees, feather grass, flying islands and the place around the bus stop.
make_zone1.py calls it and lends its own tools (z). The scanned models and surfaces come from scans/bake.py."""
import json, struct
from math import atan2, cos, degrees, exp, hypot, pi, radians, sin, sqrt
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

z = None    # The module make_zone1, set by it
CATALOG = json.loads((Path(__file__).parent / 'scans/catalog.json').read_text())


# ---------------------------------------------------------------- Pictures of leaves

def cut_out(name, picture, edge, **values):
    """A picture with holes. edge: the color that hides behind the holes, so that the rims stay clean"""
    a = np.asarray(picture, float) / 255
    alpha, rgb = a[..., 3:], a[..., :3]
    wide = np.asarray(picture.filter(ImageFilter.GaussianBlur(9)), float) / 255
    behind = np.where(wide[..., 3:] > .02, wide[..., :3] / np.maximum(wide[..., 3:], .02), np.array(edge)) if values.pop('premultiplied', False) else np.array(edge)
    z.save_rgb(f'{name}_basecolor.png', rgb * alpha + behind * (1 - alpha))
    z.save_rgb(f'{name}_opacity.png', alpha.repeat(3, 2))
    z.write_material(name, {'roughness.factor': .75, 'specularF0.factor': .25, 'opacity.mode': 'Cutout', 'opacity.alphaSource': 'Split', 'opacity.factor': .62,
                            'opacity.alphaAffectsSpecular': 1.0, **values}, {'baseColor': f'{name}_basecolor.png', 'opacity': f'{name}_opacity.png',
                                                                             **({'emissive': f'{name}_basecolor.png'} if values.get('emissive.enable') else {})})


def shade(color, k):
    return tuple(int(np.clip(c * k, 0, 1) * 255) for c in color) + (255,)


def make_feather_grass():
    """The feather grass of the steppe: thin stems, silver and gold plumes"""
    n, rng = 2048, np.random.default_rng(73)
    sheet, half = Image.new('RGBA', (n, n), (0, 0, 0, 0)), n // 2
    draw = ImageDraw.Draw(sheet)
    for cell in range(4):
        x0, y0 = cell % 2 * half + half / 2, cell // 2 * half + half - 4
        for k in range(38):
            top, x = rng.uniform(300, 960), x0 + rng.normal(0, 120)
            lean = rng.normal(.10, .22) + (x - x0) / 900
            t = np.linspace(0, 1, 26)
            px, py = x + lean * top * t ** 2, y0 - top * t * (1 - .10 * abs(lean) * t)
            px = np.clip(px, cell % 2 * half + 14, cell % 2 * half + half - 14)
            color = np.array(((.62, .44, .20), (.80, .60, .28), (.90, .74, .42))[int(rng.integers(3))])
            for i in range(25):
                draw.line((px[i], py[i], px[i + 1], py[i + 1]), shade(color, .55 + .6 * t[i]), 8 if i < 8 else 5)
            if k % 5 < 3:
                plume = np.array((1.0, .88, .62))
                for i in range(14, 25):
                    size = 34 * sin(pi * (i - 13) / 12.5) + 6
                    for _ in range(7):
                        a = atan2(py[i + 1] - py[i], px[i + 1] - px[i]) + rng.choice((-1, 1)) * rng.uniform(.12, .5)
                        draw.line((px[i], py[i], px[i] + size * cos(a), py[i] + size * sin(a)), shade(plume, rng.uniform(.72, 1.0)), 4)
    cut_out('feather_grass', sheet.resize((1024, 1024), Image.LANCZOS), (.74, .57, .30), **{'emissive.enable': True, 'emissive.color': [1.0, .85, .6, 1.0], 'emissive.intensity': .1})


def make_stop_sign():
    """The sign of the stop and under it the table of the buses that no longer come"""
    size = lambda n: ImageFont.truetype(next(f for f in ('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 'C:/Windows/Fonts/arialbd.ttf') if Path(f).exists()), n)
    sheet = Image.new('RGB', (512, 1024), (18, 62, 130))
    d, white = ImageDraw.Draw(sheet), (240, 244, 250)
    d.rounded_rectangle((14, 14, 497, 497), 36, outline=white, width=10)
    d.rounded_rectangle((126, 70, 386, 330), 34, fill=white)
    d.rounded_rectangle((150, 118, 362, 226), 12, fill=(18, 62, 130))
    d.rounded_rectangle((190, 84, 322, 106), 8, fill=(18, 62, 130))
    for x in (178, 334):
        d.ellipse((x - 18, 256, x + 18, 292), fill=(18, 62, 130))
    for x in (150, 322):
        d.rounded_rectangle((x, 326, x + 40, 356), 8, fill=white)
    d.text((256, 420), 'АЯЛДАМА', white, size(74), 'mm')
    d.rectangle((0, 512, 512, 1024), fill=(226, 228, 226))
    d.rectangle((0, 512, 512, 600), fill=(18, 62, 130))
    d.text((256, 557), 'АСТАНА', white, size(58), 'mm')
    for k, (bus, times) in enumerate((('10', '07:10  08:40'), ('12', '07:25  09:05'), ('32', '08:00  18:30'), ('46', '— — —'), ('70', '— — —'))):
        y = 648 + 76 * k
        d.rounded_rectangle((24, y - 28, 116, y + 28), 10, fill=(170, 40, 34) if k > 2 else (24, 110, 70))
        d.text((70, y), bus, white, size(40), 'mm')
        d.text((144, y), times, (40, 44, 52), size(40), 'lm')
    sheet.save(z.OUT / 'stop_sign_basecolor.png', optimize=True)
    z.write_material('stop_sign', {'roughness.factor': .35, 'emissive.enable': True, 'emissive.intensity': -1.2, 'emissive.color': [1.0, 1.0, 1.0, 1.0]},
                     {'baseColor': 'stop_sign_basecolor.png', 'emissive': 'stop_sign_basecolor.png'})


def make_pictures():
    make_feather_grass()
    make_stop_sign()
    for name, color, power in (('snowflake', [.95, .97, 1.0], .4),):
        z.write_material(name, {'baseColor.color': [*color, 1.0], 'roughness.factor': .8, 'emissive.enable': True, 'emissive.color': [*color, 1.0], 'emissive.intensity': power,
                                'general.doubleSided': True, 'general.castShadows': False}, {})
    z.write_material('lamp_glass', {'baseColor.color': [1.0, .72, .38, 1.0], 'emissive.enable': True, 'emissive.color': [1.0, .55, .20, 1.0], 'emissive.intensity': 3.4, 'roughness.factor': .3}, {})
    z.write_material('frosted_glass', {'baseColor.color': [.62, .78, .90, 1.0], 'roughness.factor': .22, 'opacity.mode': 'Blended', 'opacity.alphaSource': 'None', 'opacity.factor': .30,
                                       'general.doubleSided': True, 'general.castShadows': False}, {})
    z.write_material('icicle', {'baseColor.color': [.70, .86, .98, 1.0], 'roughness.factor': .08, 'emissive.enable': True, 'emissive.color': [.45, .70, 1.0, 1.0], 'emissive.intensity': -.6}, {})
    z.write_material('brass', {'baseColor.color': [.80, .52, .20, 1.0], 'metallic.factor': 1.0, 'roughness.factor': .32}, {})


# ---------------------------------------------------------------- Meshes with soft light

def add(s, material, points, normals, uvs, faces):
    v = s.meshes.setdefault(material, ([], []))
    first = len(v[0])
    v[0].extend((*p, *n, *t) for p, n, t in zip(np.asarray(points, float), np.asarray(normals, float), np.asarray(uvs, float)))
    v[1].extend(first + int(i) for f in faces for i in f)


def unit(v):
    v = np.asarray(v, float)
    return v / max(1e-9, np.linalg.norm(v))


def tube(s, material, path, radii, sides, wrap=1.0):
    """A bent branch. wrap: meters of the texture around it"""
    points, normals, uvs, faces, run = [], [], [], [], 0
    a = None
    for k, p in enumerate(path):
        way = unit(path[min(k + 1, len(path) - 1)] - path[max(k - 1, 0)])
        a = unit(np.cross(way, (1, 0, 0) if a is None and abs(way[0]) < .8 else (0, 1, 0))) if a is None else unit(a - way * (a @ way))
        b = np.cross(way, a)
        run += np.linalg.norm(p - path[k - 1]) if k else 0
        for j in range(sides + 1):
            out = a * cos(2 * pi * j / sides) + b * sin(2 * pi * j / sides)
            points.append(p + out * radii[k])
            normals.append(out)
            uvs.append((wrap * j / sides, -run))
    row = sides + 1
    for k in range(len(path) - 1):
        for j in range(sides):
            q = k * row + j
            faces += [(q, q + 1, q + row + 1), (q, q + row + 1, q + row)]
    add(s, material, points, normals, uvs, faces)


def card(s, material, root, up, side, size, cell, normal, bend=0.0):
    """A picture with a fold, seen from both sides. cell: which quarter of the texture"""
    u, v = cell % 2 * .5, cell // 2 * .5
    fold = np.cross(unit(side), unit(up)) * bend * size
    points = [root - side * size / 2, root + side * size / 2, root - side * size / 2 + up * size * .5 + fold, root + side * size / 2 + up * size * .5 + fold,
              root - side * size / 2 + up * size, root + side * size / 2 + up * size]
    uvs = [(u + .004, v + .496), (u + .496, v + .496), (u + .004, v + .25), (u + .496, v + .25), (u + .004, v + .004), (u + .496, v + .004)]
    faces = [(0, 1, 3), (0, 3, 2), (2, 3, 5), (2, 5, 4)]
    add(s, material, points, [unit(normal)] * 6, uvs, faces)
    add(s, material, points, [unit(normal)] * 6, uvs, [f[::-1] for f in faces])


def tree(name, leaves, height, seed, spread=1.0, density=1.0, base=(0, 0, 0), s=None, bark='bark', solid=True):
    """A crooked tree; its light goes around the crown as around a ball, so that the leaves read as one soft shape"""
    s, rng = s or z.Shape(name), np.random.default_rng(seed)
    base = np.asarray(base, float)
    tips = []

    def branch(root, way, length, radius, order):
        n = (7, 5, 4, 3)[order]
        path, p, w = [root], root, unit(way)
        for _ in range(n):
            w = unit(w + rng.normal(0, (.10, .20, .26, .3)[order], 3) + np.array([0, 0, (.05, .10, .06, -.04)[order]]))
            p = p + w * length / n
            path.append(p)
        end = (.34, .30, .25, .2)[order]
        radii = [radius * (1 + (end - 1) * k / n) for k in range(n + 1)]
        if order == 0:    # The roots
            radii[0] *= 1.7
        tube(s, bark, path, radii, (9, 6, 4, 3)[order], (1.2, .6, .3, .2)[order])
        if order >= 2:
            tips.extend((q, unit(path[k] - path[k - 1]), order) for k, q in enumerate(path) if k >= (2 if order == 2 else 1))
        if order == 3:
            return
        count = (7, 5, 3)[order]
        for j in range(count):
            t = rng.uniform(.42, 1) if order == 0 else rng.uniform(.3, 1)
            k = min(n - 1, int(t * n))
            q = path[k] + (path[k + 1] - path[k]) * (t * n - k)
            turn = 2 * pi * (j + rng.uniform(-.3, .3)) / count + order
            a = unit(np.cross(unit(path[k + 1] - path[k]), (.3, .2, 1)))
            b = np.cross(unit(path[k + 1] - path[k]), a)
            out = a * cos(turn) + b * sin(turn)
            branch(q, unit(path[k + 1] - path[k]) * rng.uniform(.35, .7) + out * rng.uniform(.7, 1.1) * spread, length * rng.uniform(.42, .60), radii[k] * .55, order + 1)

    branch(base + (0, 0, -.35), (rng.uniform(-.12, .12), rng.uniform(-.12, .12), 1), height * .62, height * .030, 0)
    center = np.mean([q for q, *_ in tips], 0)
    for q, way, order in tips:
        for _ in range(2):
            if rng.uniform() > density:
                continue
            up = unit(way * .9 + rng.normal(0, .42, 3) + (0, 0, .25))
            side = unit(np.cross(up, rng.normal(0, 1, 3)))
            card(s, leaves, q, up, side, rng.uniform(1.0, 1.7) * (height / 8) ** .5, int(rng.integers(4)), unit(q - center) + (0, 0, .35), rng.uniform(-.15, .15))
    if solid:
        s.collide(base + (0, 0, 2), (.5, .5, 5))
    return s


def fir(name, height, seed, base=(0, 0, 0), s=None, solid=True):
    """A fir under snow. A bough is a folded picture: snow above, dark needles below"""
    s, rng, base = s or z.Shape(name), np.random.default_rng(seed), np.asarray(base, float)
    lean = np.array([rng.uniform(-.02, .02), rng.uniform(-.02, .02), 1])
    path = [base + lean * h for h in np.linspace(-.3, height * .97, 8)]
    tube(s, 'bark', path, list(np.linspace(height * .019, .012, 8)), 9, .9)
    h, turn = height * .06, 0
    while h < height * .95:
        t = h / height
        reach = height * .25 * (1 - t) ** .88 + .18
        count = max(4, int(round(8 - 4 * t)))
        for j in range(count):
            turn += 2 * pi / count + rng.normal(0, .16)
            size = reach * rng.uniform(.80, 1.14)
            out, side = np.array([cos(turn), sin(turn), 0]), np.array([-sin(turn), cos(turn), 0])
            rise, sag = .12 - .42 * (1 - t) + rng.normal(0, .06), .30 - .10 * t    # Low boughs hang, high ones reach up
            u, v = int(rng.integers(2)) * .5, int(rng.integers(2)) * .5
            root = base + lean * (h + rng.uniform(-.14, .14) * height / 10)
            points, uvs, normals = [], [], []
            for k in range(4):
                f = k / 3
                spine = root + size * (out * (f - .06 * f * f) + np.array([0, 0, rise * f - sag * f * f + .16 * f ** 3]))
                for w in (-1, 0, 1):    # Folded like a roof, so that it is also seen from the side
                    points.append(spine + side * w * size * .56 - np.array([0, 0, abs(w) * size * (.20 + .06 * f)]))
                    uvs.append((u + .25 + w * .235, v + .496 - f * .490))
                    normals.append(unit(out * .55 + side * w * .5 + (0, 0, .85)))
            faces = [q for k in range(3) for i in (0, 1) for n in (k * 3 + i,) for q in ((n, n + 1, n + 4), (n, n + 4, n + 3))]
            a, b, c = (np.asarray(points[i]) for i in faces[0])
            if np.cross(b - a, c - a)[2] < 0:
                faces = [q[::-1] for q in faces]
            add(s, 'fir_snow', points, normals, uvs, faces)
            add(s, 'fir_green', [p - (0, 0, .015) for p in points], [unit(out * .8 + n * (1, 1, -.5)) for n in normals], uvs, [q[::-1] for q in faces])
        h += height * (.040 + .012 * (1 - t)) * rng.uniform(.88, 1.12)
    for a in (0, pi / 2):    # The tip
        card(s, 'fir_snow', base + lean * height * .90, unit(lean), np.array([cos(a), sin(a), 0]), height * .12, 0, (0, 0, 1))
    if solid:
        s.collide(base + (0, 0, 2), (.6, .6, 5))
    return s


def winter_trees():
    """Firs and bare trees, as around Astana"""
    return [fir('fir_0', 13.0, 1701), tree('bare_0', 'twigs_bare', 10.0, 1604, density=.55), fir('fir_1', 9.5, 1702), fir('fir_2', 6.0, 1703), tree('bare_1', 'twigs_frost', 8.5, 1605, 1.1, .55)]


def read_scan(name, material):
    data = (z.OUT / f'{name}_{material}.glb').read_bytes()
    length = struct.unpack('<I', data[12:16])[0]
    gltf, blob = json.loads(data[20:20 + length]), data[28 + length:]
    get = lambda k, kind, width: np.frombuffer(blob, kind, gltf['accessors'][k]['count'] * width, gltf['bufferViews'][k]['byteOffset']).reshape(-1, width)
    return np.concatenate([get(0, np.float32, 3), get(1, np.float32, 3), get(2, np.float32, 2)], 1).astype(float), get(3, np.uint32, 1).ravel()


def add_scan(s, name, position, angle=0.0, scale=1.0, tilt=0.0, stretch=1.0):
    """Puts a scan into a bigger model. stretch: along Z"""
    c, d, ct, st = cos(radians(angle)), sin(radians(angle)), cos(radians(tilt)), sin(radians(tilt))
    turn = np.array([[c, -d, 0], [d, c, 0], [0, 0, 1]]) @ np.array([[ct, 0, st], [0, 1, 0], [-st, 0, ct]])
    for material in CATALOG[f'scan_{name}']['materials']:
        v, index = read_scan(f'scan_{name}', material)
        n = v[:, 3:6] / (1, 1, stretch)
        add(s, material, v[:, :3] * (scale, scale, scale * stretch) @ turn.T + position, n / np.linalg.norm(n, axis=1, keepdims=True) @ turn.T, v[:, 6:], index.reshape(-1, 3))
    return s


class Scan:
    """A scanned model as it is. solid: the share of its box that one bumps into, 0 for nothing"""
    def __init__(self, name, solid=.85):
        about = CATALOG[f'scan_{name}']
        self.name, self.meshes, self.colliders = f'scan_{name}', about['materials'], []
        w, d, h = about['size']
        if solid:
            self.colliders.append(((0, 0, h * .46), (w * solid, d * solid, h * .92), 0.0, 0.0))

    def save(self):
        pass


def snowdrift(name, length, width, height, seed):
    """A soft heap of snow with a sharp crest on the side of the wind"""
    s, rng = z.Shape(name), np.random.default_rng(seed)
    nx, ny = int(length / .28), 13
    waves = [(rng.uniform(.4, 2.4), rng.uniform(0, 2 * pi), rng.uniform(.5, 3), rng.uniform(.03, .10)) for _ in range(7)]
    points = np.zeros((nx + 1, ny + 1, 3))
    for i in range(nx + 1):
        a = i / nx
        end = sin(pi * a) ** .45
        shift = .25 * width * sin(3.1 * a * length / 6 + seed)
        for j in range(ny + 1):
            b = j / ny
            crest = (b / .62) ** 1.6 if b < .62 else ((1 - b) / .38) ** 1.1
            x, y = (a - .5) * length, (b - .5) * width * (.55 + .45 * end) + shift * end
            bump = sum(h * sin(f * x + p + g * y) for f, p, g, h in waves)
            points[i, j] = x, y, -.10 + end * crest * height * (1 + bump * 2.2) + (.03 * bump if 0 < b < 1 else 0)
    gx, gy = np.gradient(points, axis=0), np.gradient(points, axis=1)
    n = np.cross(gx, gy)
    n /= np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-9)
    row = ny + 1
    faces = [f for i in range(nx) for j in range(ny) for q in (i * row + j,) for f in ((q, q + row, q + row + 1), (q, q + row + 1, q + 1))]
    add(s, 'roof_snow', points.reshape(-1, 3), n.reshape(-1, 3), points.reshape(-1, 3)[:, :2], faces)
    return s


# ---------------------------------------------------------------- Things around the stop

def bus_stop():
    """The stop as a small pavilion: brass ribs like the rays of a shanyrak, frosted glass, a thick cap of snow and warm light"""
    s, rng = z.Shape('bus_stop'), np.random.default_rng(5)
    s.box('concrete', (0, 0, -.40), (12.3, 7.3, 1.02))
    s.box('walk', (0, 0, .13), (12, 7, .05), solid=False, skip='b')
    s.collide((0, 0, -.35), (12, 7, 1.0))
    arc = [(3.75, .15), (3.80, 1.2), (3.72, 2.15), (3.40, 2.75), (2.75, 3.08), (1.9, 3.20), (1.0, 3.16), (.35, 3.02)]    # y, z from the back to the front

    def smooth_arc(n):
        t, points = np.linspace(0, len(arc) - 1, n), np.array(arc)
        k = np.arange(len(arc))
        return np.stack([np.interp(t, k, points[:, i]) for i in (0, 1)], 1)

    line = smooth_arc(22)
    for k in range(8):
        x = -4.2 + 1.2 * k
        path = [np.array([x, y, h]) for y, h in line]
        tube(s, 'brass', path, [.055] * len(path), 6)
        s.box('steel', (x, 3.78, .22), (.2, .2, .16), solid=False)
        # The curl at the end of a rib
        curl = [np.array([x, .35 - .16 * sin(a) - .02 * a, 3.02 - .16 * (1 - cos(a))]) for a in np.linspace(0, 4.4, 12)]
        tube(s, 'brass', curl, list(np.linspace(.05, .02, 12)), 5)
    for y, h in (arc[1], arc[3], arc[5], arc[7]):
        tube(s, 'brass', [np.array([-4.35, y, h]), np.array([4.35, y, h])], [.035, .035], 6)
    points, normals, uvs, faces = [], [], [], []
    for x in (-4.2, 4.2):
        for i, (y, h) in enumerate(line):
            t = line[min(i + 1, 21)] - line[max(i - 1, 0)]
            points.append((x, y, h))
            normals.append(unit((0, t[1], -t[0])))
            uvs.append((x, i * .2))
    faces = [f for i in range(21) for f in ((i, i + 22, i + 23), (i, i + 23, i + 1))]
    add(s, 'frosted_glass', points, normals, uvs, faces)
    # The snow on the roof hangs over a little
    top, base = [], line[9:]
    rows, cols = len(base), 40
    for j in range(cols + 1):
        x = -4.45 + 8.9 * j / cols
        end = min(1, min(j, cols - j) / 3) ** .5
        for i, (y, h) in enumerate(base):
            rise = sin(pi * min(1, (i + .02) / (rows - 1))) ** .5 if 0 < i < rows - 1 else 0
            top.append((x, y - (.10 if i == rows - 1 else 0), h + .05 + end * rise * (.30 + .06 * sin(1.7 * x + .8 * i) + .04 * sin(4.3 * x + i))))
    top = np.array(top).reshape(cols + 1, rows, 3)
    n = np.cross(np.gradient(top, axis=0), np.gradient(top, axis=1))
    n *= np.sign(n[..., 2:].mean())
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    quads = [(j * rows + i, (j + 1) * rows + i, (j + 1) * rows + i + 1, j * rows + i + 1) for j in range(cols) for i in range(rows - 1)]
    a, b, c = (top.reshape(-1, 3)[quads[0][k]] for k in range(3))
    flip = np.cross(b - a, c - a)[2] < 0
    faces = [f[::-1] if flip else f for q in quads for f in ((q[0], q[1], q[2]), (q[0], q[2], q[3]))]
    add(s, 'roof_snow', top.reshape(-1, 3), n.reshape(-1, 3), top.reshape(-1, 3)[:, :2], faces)
    for _ in range(46):    # Icicles along the front
        x, length, r = rng.uniform(-4.3, 4.3), rng.uniform(.10, .48), rng.uniform(.012, .030)
        tube(s, 'icicle', [np.array([x, .27, 3.02]), np.array([x, .27, 3.02 - length * .5]), np.array([x, .27, 3.02 - length])], [r, r * .7, .002], 5)
    # Side walls: glass in a frame
    for x in (-4.2, 4.2):
        s.box('frosted_glass', (x, 2.75, 1.45), (.03, 1.9, 2.3), solid=False)
        for y in (1.8, 3.7):
            s.box('brass', (x, y, 1.45), (.07, .07, 2.6), solid=False)
        for h in (.35, 1.1, 2.6):
            s.box('brass', (x, 2.75, h), (.05, 1.9, .05), solid=False)
        s.collide((x, 2.75, 1.4), (.14, 2.0, 2.6))
    s.collide((0, 3.75, 1.5), (8.5, .2, 3.0))
    s.collide((0, 2.0, 3.1), (8.6, 3.5, .2))
    s.sign('ornament', (-3.3, 3.62, 1.45), .95, 2.2)
    s.sign('ornament', (3.3, 3.62, 1.45), .95, 2.2)
    # The bench
    for k in range(4):
        s.box('wood', (0, 2.75 + .13 * k, .62), (4.6, .11, .05), solid=False)
        s.box('wood', (0, 3.24 + .03 * k, .80 + .13 * k), (4.6, .04, .11), solid=False)
    for x in (-2.1, -.7, .7, 2.1):
        tube(s, 'brass', [np.array([x, 2.72, .15]), np.array([x, 2.76, .58]), np.array([x, 3.2, .60]), np.array([x, 3.36, 1.26])], [.03] * 4, 6)
        tube(s, 'brass', [np.array([x, 3.2, .60]), np.array([x, 3.24, .15])], [.03] * 2, 6)
    s.collide((0, 2.95, .45), (4.6, .6, .5))
    s.box('lamp_glass', (0, 1.95, 3.06), (6.6, .09, .05), solid=False)
    # The sign of the stop on a brass post
    tube(s, 'brass', [np.array([5.3, -.6, .1]), np.array([5.3, -.6, 3.3])], [.06, .045], 8)
    s.box('steel', (5.3, -.6, 3.35), (.10, .82, .82), solid=False)
    for a in (-90, 90):
        s.sign('stop_sign', (5.3 + .056 * a / 90, -.6, 3.35), .78, .78, a, (0, 0, 1, .5))
        s.sign('stop_sign', (5.3 + .030 * a / 90, -.6, 2.45), .50, .75, a, (0, .5, 1, 1))
    s.box('steel', (5.3, -.6, 2.45), (.05, .55, .8), solid=False)
    s.collide((5.3, -.6, 1.7), (.2, .2, 3.4))
    return s


def flying_island(k):
    """A piece of the town that broke off and rose: rocks, a slab of the road, a fir, crystals below"""
    size, grows = ((3.6, True), (5.0, True), (2.4, None), (1.6, None))[k]
    s, rng = z.Shape(f'flying_island_{k}'), np.random.default_rng(1500 + k)
    count = (9, 13, 6, 4)[k]
    for j in range(count):    # Rocks get smaller to the bottom
        deep = (j / count) ** .8
        r, a = size * (1 - deep) * .72 * sqrt(rng.uniform(.25, 1)), 2.4 * j
        add_scan(s, ('rock_0', 'rock_3', 'boulder_c', 'rock_5', 'rock_1', 'boulder_b', 'rock_4')[j % 7], (r * cos(a), r * sin(a), -size * (.55 + 1.35 * deep)), rng.uniform(0, 360),
                 size * (.62 - .30 * deep) * rng.uniform(.8, 1.1), rng.uniform(-14, 14), 1.25)
    add_scan(s, 'boulder_b', (0, 0, -size * .72), 40 * k, size * .52, 0, .9)
    if k < 3:
        s.box('road_top', (size * .1, 0, -.05), (size * 1.25, size * .95, .22), 24 * k, 4, solid=False)
        s.box('concrete', (size * .1, 0, -.32), (size * 1.2, size * .9, .34), 24 * k, 4, solid=False)
    if grows:
        fir('', size * 1.7, 1510 + k, (-size * .15, size * .2, -.1), s, False)
        fir('', size * 1.0, 1515 + k, (size * .35, size * .3, -.1), s, False)
    for j in range((4, 5, 3, 2)[k]):
        a = 2 * pi * j / (4, 5, 3, 2)[k]
        z.spike(s, np.array([size * .30 * cos(a), size * .30 * sin(a), -size * 1.15]), (cos(a) * .45, sin(a) * .45, -1), size * rng.uniform(.5, .85), size * .075, 1520 + 9 * k + j)
    for j in range((7, 9, 5, 3)[k]):    # Crumbs that follow it
        a, r = rng.uniform(0, 2 * pi), size * rng.uniform(1.0, 1.7)
        add_scan(s, f'rock_{int(rng.integers(6))}', (r * cos(a), r * sin(a), size * rng.uniform(-1.5, .3)), rng.uniform(0, 360), rng.uniform(.10, .30) * size / 3, rng.uniform(-40, 40))
    return s


def snowfall():
    """A cloud of snowflakes; the game moves copies of it (AmbienceComponents.cpp)"""
    s, rng = z.Shape('snowflakes'), np.random.default_rng(81)
    for _ in range(420):    # Little stars
        p, a, b = rng.uniform(-6, 6, 3), unit(rng.normal(0, 1, 3)), unit(rng.normal(0, 1, 3))
        b = unit(b - a * (a @ b))
        r = rng.uniform(.005, .012)
        rim = [p + r * (a * cos(t) + b * sin(t)) * (1 if k % 2 else .6) for k, t in enumerate(np.linspace(0, 2 * pi, 12, endpoint=False))]
        add(s, 'snowflake', rim, [(0, 0, 1)] * 12, [(0, 0)] * 12, [(0, k, k + 1) for k in range(1, 11)])
    return s


def feather_field(name, center, reach, count, free, seed):
    """Feather grass in the coordinates of the world, in clumps"""
    s, rng = z.Shape(name), np.random.default_rng(seed)
    clumps = [center + reach * sqrt(rng.uniform()) * np.array([cos(a), sin(a)]) for a in rng.uniform(0, 2 * pi, 34)]
    sizes = rng.uniform(.6, 2.6, 34)
    done = 0
    for _ in range(count * 6):
        k = int(rng.integers(len(clumps)))
        p = clumps[k] + rng.normal(0, sizes[k], 2)
        if done >= count or not free(p):
            continue
        done += 1
        root = np.array([*p, z.surface(*p) - .06])
        turn, size = rng.uniform(0, pi), rng.uniform(.55, 1.15) * exp(-hypot(*(p - clumps[k])) ** 2 / (9 * sizes[k] ** 2))
        for j in range(2):
            a = turn + j * pi / 2 + rng.normal(0, .2)
            card(s, 'feather_grass', root, unit((rng.normal(.10, .06), rng.normal(.03, .06), 1)), np.array([cos(a), sin(a), 0]), size, int(rng.integers(4)), (0, 0, 1), rng.uniform(-.06, .10))
    return s


def floating(level, shape, position, angle, key, height, seconds, spin=0.0):
    """Places a model that slowly rises and sinks"""
    entity = z.place(level, shape, position, angle, key)
    kind, fields = z.wrap({'$type': 'MultiplayerSample::FloatingComponent', 'Height': height, 'Seconds': seconds, 'Spin': spin})
    n = z.number(entity, 'floating')
    level.entities[entity]['Components'][f'Component_[{n}]'] = {'$type': kind, 'Id': n, **fields}
    return entity


def dress_the_stop(level, on_ground):
    """The first hundred meters of the game"""
    stop, street, rng = z.STOP, z.STREET, np.random.default_rng(1600)
    ways = [(street, 8.4), *((line, 4.2) for line in z.LANES)]
    walls = z.solids(level)

    def free(p, margin=0.0):
        if any(np.hypot(line[:, 0] - p[0], line[:, 1] - p[1]).min() < r + margin for line, r in ways) or (abs(p[0] - stop[0]) < 6.6 + margin and abs(p[1] - stop[1]) < 4.2 + margin):
            return False
        dx, dy, c, d = p[0] - walls[:, 0], p[1] - walls[:, 1], np.cos(walls[:, 2]), np.sin(walls[:, 2])
        apart = np.hypot(np.maximum(np.abs(dx * c + dy * d) - walls[:, 3], 0), np.maximum(np.abs(-dx * d + dy * c) - walls[:, 4], 0))
        return bool((apart > .5 + margin).all())

    near = lambda x, y: stop + np.array([x, y], float)
    fixed = lambda name, x, y, a, key, solid=.85, up=0.0: z.place(level, Scan(name, solid), on_ground(*near(x, y), up), a, key)
    # What people left behind
    deck = z.height_at(*stop) + .25
    z.place(level, Scan('trash_can'), (stop[0] - 5.2, stop[1] + 2.9, deck), 30, 'stop_trash_can')
    z.place(level, Scan('trash_can_rusty'), (stop[0] + 5.0, stop[1] + 3.0, deck), 200, 'stop_trash_can_2')
    for k, (x, y, a) in enumerate(((5.6, 2.3, 10), (4.4, 3.2, 150))):
        z.place(level, Scan('trash_bag', 0), (stop[0] + x, stop[1] + y, deck), a, f'stop_bag_{k}')
    fixed('utility_box', -7.6, 3.4, 180, 'stop_box')
    fixed('covered_car', -15, 7.5, 74, 'stop_car')
    fixed('covered_car', 21, 9.0, 112, 'stop_car_2')
    for k, (x, y, a) in enumerate(((-9.5, 6.5, 20), (-8.8, 7.0, 95), (-9.1, 6.7, 160), (17.0, 8.0, 40))):
        fixed('tyre', x, y, a, f'stop_tyre_{k}', 0)

    for k, (x, y) in enumerate(((13.5, -7.6), (31, -9.2))):
        z.place(level, Scan('manhole', 0), on_ground(*near(x, y), .02), 30 * k, f'stop_manhole_{k + 1}')

    trees = winter_trees()
    taken = []

    def plant(p, kind, turn, key):
        taken.append(p)
        z.place(level, trees[kind], on_ground(*p), turn, key)

    for k, (x, y, kind) in enumerate(((-10, 10, 0), (11, 10, 2), (24, 14, 0), (-24, 12, 0), (3, 17, 1), (-14, 20, 2), (38, 8, 2), (18, 24, 0), (52, 12, 0), (33, 25, 0), (27, 18, 3), (-19, 15, 3),
                                      (16, -21, 0), (32, -24, 2), (-6, -24, 0), (48, -25, 0), (62, -22, 2), (-26, -26, 0), (76, -14, 0), (70, 8, 0), (21, -25, 3), (37, -29, 0), (10, -27, 2),
                                      (54, -30, 0), (-12, -29, 3), (44, 13, 3), (60, 17, 2))):
        q = near(x, y)
        for step in range(60):
            if free(q, 1.2) and all(hypot(*(q - o)) > 4.5 for o in taken):
                plant(q, kind, 67 * k, f'stop_tree_{k + 1}')
                break
            q = near(x, y) + step * .25 * np.array([cos(2.4 * step), sin(2.4 * step)])

    stones = [Scan(f'rock_{k}') for k in range(6)] + [Scan('boulder_b'), Scan('boulder_c')]
    count = 0
    for _ in range(500):
        p = stop + rng.uniform(-75, 75, 2)
        if count < 34 and free(p, 1.6) and all(hypot(*(p - o)) > 3.2 for o in taken):
            taken.append(p)
            z.place(level, stones[count % 8], on_ground(*p, -.18), rng.uniform(0, 360), f'stop_rock_{count + 1}')
            count += 1
    for k, (name, x, y, a) in enumerate((('dead_trunk', 13, 13.5, 25), ('stump', -12.5, 12.5, 0), ('dead_trunk', -17, -22, 140), ('stump', 27, 18, 60), ('dead_trunk', 41, -20, 70))):
        if free(near(x, y), .4):
            fixed(name, x, y, a, f'stop_wood_{k + 1}', .8, -.12)

    drifts, count = [snowdrift(f'snowdrift_{k}', *size, 90 + k) for k, size in enumerate(((9, 3.0, .75), (6, 2.4, .55), (13, 4.2, 1.0)))], 0
    for _ in range(600):
        p = stop + rng.uniform(-85, 85, 2)
        if count < 40 and free(p, 1.9) and all(hypot(*(p - o)) > 2.6 for o in taken):
            taken.append(p)
            z.place(level, drifts[count % 3], on_ground(*p), rng.normal(28, 14), f'stop_drift_{count + 1}')
            count += 1
    for k, (x, y) in enumerate(((22, -13), (-22, 13), (22, 34), (58, 2))):
        z.place(level, feather_field(f'feather_{k}', near(x, y), 30, 620, free, 1700 + k), (0, 0, 0))

    islands = [flying_island(k) for k in range(4)]
    for k, (kind, x, y, up, a, height, seconds) in enumerate(((0, 34, -30, 11, 20, .7, 11), (1, 78, -52, 21, 130, 1.0, 15), (2, 13, -27, 6.5, 200, .5, 9), (3, 24, 15, 8.0, 80, .4, 8),
                                                              (2, 58, 26, 13, 300, .6, 12), (3, 47, -14, 9.5, 10, .5, 7), (0, 112, 30, 24, 240, .8, 14), (3, -18, -30, 9, 150, .5, 9),
                                                              (1, -40, -75, 26, 60, 1.0, 16), (3, 66, -34, 15, 190, .4, 8))):
        p = near(x, y)
        floating(level, islands[kind], on_ground(*p, up), a, f'stop_island_{k + 1}', height, seconds, (.6, -.4, 1.2, 2.5)[kind])
        if kind < 3:
            z.light(level, f'Island light {k + 1}', on_ground(*p, up - (7, 10, 5)[kind]), z.VIOLET, (50, 90, 28)[kind], (18, 24, 14)[kind])
    z.light(level, 'Stop light', (stop[0], stop[1] + 1.7, deck + 2.75), [1.0, .58, .24], 55, 9)
    z.light(level, 'Stop light 2', (stop[0] - 3, stop[1] + 1.2, deck + 2.7), [1.0, .58, .24], 22, 7)

    snowfall().save()
    level.add('Falling snow', [z.wrap({'$type': 'MultiplayerSample::DriftComponent', 'Petals': 0})])
