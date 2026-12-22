"""Builds the weapon models as .glb files. Run: python make_weapons.py <output folder>
Y goes to the tip, X to the edge, the origin is the middle of the right fist. The materials are only names and
preview colors here: the game gives each named material its look in ArsenalVisuals.cpp."""
import json, struct, sys
from math import cos, sin, pi, radians
from pathlib import Path
import numpy as np

PREVIEW = {
    'Steel': ([.72, .76, .82], 1, .28, 0), 'DarkSteel': ([.12, .13, .17], 1, .4, 0), 'Gold': ([.95, .66, .22], 1, .3, 0),
    'Wrap': ([.05, .06, .10], 0, .85, 0), 'Cloth': ([.55, .03, .05], 0, .9, 0), 'Wood': ([.16, .05, .04], 0, .45, 0),
    'Glow': ([.5, .8, 1.], 0, 1, 1)}


class Model:
    def __init__(self):
        self.parts = {}

    def triangles(self, material, tris):
        self.parts.setdefault(material, []).append(np.asarray(tris, float).reshape(-1, 3, 3))

    def rings(self, material, rings, cap=True):
        """Skin between closed rings of points, all with the same number of points."""
        rings = [np.asarray(r, float) for r in rings]
        out = []
        for a, b in zip(rings, rings[1:]):
            n = len(a)
            for i in range(n):
                j = (i + 1) % n
                out += [[a[i], a[j], b[j]], [a[i], b[j], b[i]]]
        if cap:
            for r, flip in ((rings[0], True), (rings[-1], False)):
                c = r.mean(0)
                for i in range(len(r)):
                    j = (i + 1) % len(r)
                    out.append([c, r[j], r[i]] if flip else [c, r[i], r[j]])
        out = np.asarray(out)
        out = out[np.linalg.norm(np.cross(out[:, 1] - out[:, 0], out[:, 2] - out[:, 0]), axis=1) > 1e-10]
        # Make the skin face outwards, whichever way the points go around
        local = out - out.reshape(-1, 3).mean(0)
        if np.einsum('ij,ij->', local[:, 0], np.cross(local[:, 1], local[:, 2])) < 0:
            out = out[:, ::-1]
        self.triangles(material, out)

    def lathe(self, material, profile, sides=16, squash=(1, 1), center=(0, 0)):
        """profile: (y, radius) from the bottom to the top"""
        self.rings(material, [[(center[0] + r * squash[0] * sin(2 * pi * i / sides), y, center[1] + r * squash[1] * cos(2 * pi * i / sides))
                               for i in range(sides)] for y, r in profile])

    def sweep(self, material, path, radius, sides=8, normal=(0, 0, 1), flat=1.0):
        """Tube along a path. radius: one number or one for each point."""
        path = np.asarray(path, float)
        radii = np.broadcast_to(radius, len(path))
        normal = np.asarray(normal, float)
        rings = []
        for i, p in enumerate(path):
            t = path[min(i + 1, len(path) - 1)] - path[max(i - 1, 0)]
            t = t / np.linalg.norm(t)
            side = np.cross(normal, t)
            side = side / np.linalg.norm(side)
            n = np.cross(t, side)
            rings.append([p + radii[i] * (side * cos(2 * pi * k / sides) + n * flat * sin(2 * pi * k / sides)) for k in range(sides)])
        self.rings(material, rings)

    def save(self, path, name, smooth_degrees=38):
        blob, views, accessors, primitives, materials = b'', [], [], [], []
        for material, parts in self.parts.items():
            tris = np.concatenate(parts)
            face = np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0])
            unit = face / np.linalg.norm(face, axis=1)[:, None]
            corners = {}
            for f, t in enumerate(tris):
                for p in t:
                    corners.setdefault(tuple(np.round(p, 5)), []).append(f)
            limit = cos(radians(smooth_degrees))
            verts, index, lookup = [], [], {}
            for f, t in enumerate(tris):
                for p in t:
                    key = tuple(np.round(p, 5))
                    n = sum(face[g] for g in corners[key] if unit[g] @ unit[f] >= limit)
                    n = n / np.linalg.norm(n)
                    v = (*p, *n, p[0] + p[2], p[1])
                    k = tuple(np.round(v, 5))
                    if k not in lookup:
                        lookup[k] = len(verts)
                        verts.append(v)
                    index.append(lookup[k])
            v = np.asarray(verts, np.float32)
            first = len(accessors)
            for data, kind, comp, target in ((v[:, :3], 'VEC3', 5126, 34962), (v[:, 3:6], 'VEC3', 5126, 34962),
                                             (v[:, 6:], 'VEC2', 5126, 34962), (np.asarray(index, np.uint32), 'SCALAR', 5125, 34963)):
                raw = data.tobytes()
                views.append({'buffer': 0, 'byteOffset': len(blob), 'byteLength': len(raw), 'target': target})
                blob += raw
                accessors.append({'bufferView': len(views) - 1, 'componentType': comp, 'count': len(data), 'type': kind})
            accessors[first].update(min=v[:, :3].min(0).tolist(), max=v[:, :3].max(0).tolist())
            primitives.append({'attributes': {'POSITION': first, 'NORMAL': first + 1, 'TEXCOORD_0': first + 2}, 'indices': first + 3,
                               'material': len(materials)})
            color, metal, rough, glow = PREVIEW[material]
            materials.append({'name': material, 'pbrMetallicRoughness': {'baseColorFactor': [*color, 1], 'metallicFactor': metal, 'roughnessFactor': rough},
                              **({'emissiveFactor': color} if glow else {})})
        gltf = {'asset': {'version': '2.0', 'generator': 'make_weapons.py'}, 'scene': 0, 'scenes': [{'nodes': [0]}],
                'nodes': [{'mesh': 0, 'name': name}], 'meshes': [{'name': name, 'primitives': primitives}], 'materials': materials,
                'accessors': accessors, 'bufferViews': views, 'buffers': [{'byteLength': len(blob)}]}
        text = json.dumps(gltf, separators=(',', ':')).encode()
        text += b' ' * (-len(text) % 4)
        Path(path).write_bytes(struct.pack('<III', 0x46546C67, 2, 28 + len(text) + len(blob)) + struct.pack('<II', len(text), 0x4E4F534A) + text
                               + struct.pack('<II', len(blob), 0x004E4942) + blob)
        print(name, sum(len(np.concatenate(p)) for p in self.parts.values()), 'triangles')


def sword():
    m = Model()
    # Slightly curved blade with one edge. Cross section: spine, side ridge, edge.
    def bend(t): return -0.075 * t * t
    body, edge = [], []
    for i in range(25):
        t = i / 24
        y = 0.13 + 0.92 * t
        w = 0.027 * (1 - 0.18 * t)
        tip = max(0, (t - 0.86) / 0.14)
        front = w * (1 - tip ** 1.6 * 1.95)
        h = 0.0062 * (1 - 0.3 * t) * (1 - 0.85 * tip)
        x = bend(t)
        ridge = -w * 0.35 + (front - w) * 0.35
        cut = front - max(0.009 * (1 - tip), 0.0015)
        zc = h * max(0.12, (front - cut) / max(front - ridge, 1e-4))
        body.append([(x - w, y, 0.4 * h), (x + ridge, y, h), (x + cut, y, zc), (x + cut, y, -zc), (x + ridge, y, -h), (x - w, y, -0.4 * h)])
        edge.append([(x + cut, y, zc), (x + front, y, 0.0002), (x + front, y, -0.0002), (x + cut, y, -zc)])
    m.rings('Steel', body)
    m.rings('Glow', edge)
    # Collar, guard with petals, grip, pommel
    m.lathe('Gold', [(0.105, .020), (0.110, .030), (0.140, .029), (0.150, .024)], 12, (1, .45))
    outline = lambda y, s: [((.050 + .010 * cos(6 * a)) * s * sin(a) * 1.15, y, (.050 + .010 * cos(6 * a)) * s * cos(a) * .8) for a in np.linspace(0, 2 * pi, 48, False)]
    m.rings('DarkSteel', [outline(.090, .9), outline(.094, 1), outline(.104, 1), outline(.108, .9)])
    rim = [((.050 + .010 * cos(6 * a)) * sin(a) * 1.15, .099, (.050 + .010 * cos(6 * a)) * cos(a) * .8) for a in np.linspace(0, 2 * pi, 49)]
    m.sweep('Gold', rim, .0045, 6, (0, 1, 0))
    m.lathe('Wrap', [(-.165, .0155), (-.10, .0170), (-.02, .0160), (.05, .0170), (.092, .0185)], 12, (1.1, .8))
    for k in range(9):
        for d in (1, -1):
            y0 = -.155 + k * .027
            m.sweep('Cloth', [(.0185 * sin(d * a) * 1.1, y0 + .027 * a / pi, .0185 * cos(a) * .82) for a in np.linspace(0, pi, 9)], .0022, 5)
    m.lathe('Gold', [(-.200, .006), (-.195, .017), (-.178, .021), (-.165, .019)], 12, (1.1, .85))
    # Tassel
    m.sweep('Cloth', [(0, -.198, 0), (-.012, -.235, .006), (-.018, -.275, .004)], .003, 6)
    m.lathe('Gold', [(-.292, .008), (-.284, .011), (-.274, .006)], 10, center=(-.018, .004))
    m.lathe('Cloth', [(-.400, .002), (-.390, .013), (-.340, .012), (-.292, .006)], 10, center=(-.018, .004))
    return m


def staff():
    m = Model()
    m.lathe('Wood', [(-.72, .0145), (-.3, .0165), (.1, .0165), (.62, .0150)], 12)
    m.lathe('Gold', [(-.80, .002), (-.77, .012), (-.735, .022), (-.715, .024), (-.70, .017)], 12)
    for y in (-.16, .16):
        m.lathe('Gold', [(y - .014, .018), (y - .008, .0235), (y + .008, .0235), (y + .014, .018)], 12)
    m.lathe('Wrap', [(-.146, .0180), (.146, .0180)], 12)
    m.lathe('Gold', [(.56, .017), (.575, .026), (.60, .020), (.63, .031), (.655, .024), (.675, .012)], 12)
    # Two horns that nearly close around the crystal, and a smaller pair turned by 90 degrees
    c = .815
    for s in (1, -1):
        a = np.linspace(-pi / 2 + .12, pi / 2 - .28, 22)
        t = np.linspace(0, 1, 22)
        m.sweep('Gold', np.stack([s * .135 * np.cos(a), c + .150 * np.sin(a), 0 * a], 1), .006 + .016 * np.sin(pi * (t * .8 + .12)) ** 1.2 * (1 - .55 * t), 8, (0, 0, 1), .55)
        b = np.linspace(-pi / 2 + .15, .15, 14)
        m.sweep('DarkSteel', np.stack([0 * b, c + .135 * np.sin(b), s * .095 * np.cos(b)], 1), np.linspace(.013, .002, 14), 6, (1, 0, 0), .6)
        # Outer spikes
        m.sweep('Gold', [(s * .128, c - .02, 0), (s * .175, c + .015, 0), (s * .205, c + .075, 0)], [.011, .008, .001], 6, (0, 0, 1), .5)
    m.lathe('Glow', [(c - .082, .001), (c - .015, .042), (c + .012, .042), (c + .100, .001)], 6)
    for s in (1, -1):
        m.sweep('Cloth', [(s * .02, .645, .01), (s * .045, .60, .014), (s * .04, .53, .016), (s * .06, .44, .012)], [.004, .010, .012, .002], 6, (0, 0, 1), .25)
    return m


def hammer():
    m = Model()
    m.lathe('Wood', [(-.40, .0175), (0, .0195), (.60, .0190)], 12)
    m.lathe('Wrap', [(-.32, .0215), (-.05, .0225), (.12, .0215)], 12)
    m.lathe('Gold', [(-.47, .003), (-.455, .022), (-.425, .032), (-.40, .026), (-.385, .020)], 12)
    for y in (-.33, .13, .50):
        m.lathe('Gold', [(y - .012, .020), (y - .006, .0275), (y + .006, .0275), (y + .012, .020)], 12)
    c, r = .72, .118
    def octagon(x, s, bevel=.36):
        k = 1 - 2 * bevel * .5
        pts = [(1, k), (k, 1), (-k, 1), (-1, k), (-1, -k), (-k, -1), (k, -1), (1, -k)]
        return [(x, c + s * p * 1.02, -s * q) for p, q in pts]
    # Head along X: waist in the middle, faces at both ends
    m.rings('DarkSteel', [octagon(x, s * r) for x, s in ((-.17, .80), (-.13, .90), (-.07, .80), (.07, .80), (.13, .90), (.17, .80))])
    for s in (1, -1):
        band = [(.140, .88), (.148, 1.06), (.180, 1.06), (.188, .98)]
        face = [(.186, .98), (.215, .98), (.250, .80)]
        for material, prof in (('Gold', band), ('Steel', face)):
            m.rings(material, [octagon(s * x, k * r) for x, k in (prof if s > 0 else prof[::-1])])
        # Glowing seam behind the face and runes on the sides
        ring = [(.128, .86), (.130, .955), (.139, .955), (.141, .86)]
        m.rings('Glow', [octagon(s * x, k * r) for x, k in (ring if s > 0 else ring[::-1])])
        z = s * r * .80
        for pts in ([(0, .055), (.032, 0), (0, -.055), (-.032, 0), (0, .055)], [(-.06, .03), (-.044, 0), (-.06, -.03)], [(.06, .03), (.044, 0), (.06, -.03)]):
            m.sweep('Glow', [(x, c + y, z) for x, y in pts], .0052, 4, (0, 0, 1))
    m.lathe('Gold', [(c - .150, .024), (c - .125, .046), (c - .092, .052), (c - .07, .040)], 12)
    m.lathe('Gold', [(c + .07, .046), (c + .098, .050), (c + .115, .034), (c + .165, .003)], 8)
    return m


def bow():
    """The game draws the string between the limb tips: 0.17 behind the grip, 0.70 up and down."""
    m = Model()
    m.lathe('Wrap', [(-.075, .0165), (0, .0190), (.075, .0165)], 12, (1.05, .85))
    for s in (1, -1):
        m.lathe('Gold', [(s * y, r) for y, r in ((.070, .017), (.078, .0235), (.092, .0235), (.100, .017))][::s], 12, (1.05, .85))
        t = np.append(np.linspace(0, .938, 25), 1)
        # Limb: forward at first, back to the string, and curled to the front at the end
        x = .075 * np.sin(pi * np.minimum(t * 1.5, 1)) - .17 * np.clip((t - .30) / .638, 0, 1) ** 1.5
        y = .090 + .650 * t
        curl = np.clip((t - .938) / .062, 0, 1)
        limb = np.stack([x + .03 * curl, s * y, 0 * t], 1)
        m.sweep('DarkSteel', limb, .021 * (1 - .62 * t), 8, (0, 0, 1), .62)
        m.sweep('Gold', limb[2:-1] + [.012, 0, 0], .0085 * (1 - .4 * t[2:-1]), 6, (0, 0, 1), 1.0)
        for z in (1, -1):
            m.sweep('Glow', limb[5:19] + [0, 0, z * .0105], .0032, 4, (0, 0, 1))
        # Feather blades on the front of the limb
        for k, (at, size) in enumerate(((6, .105), (10, .080), (14, .055))):
            p = limb[at]
            m.sweep('Gold' if k else 'Steel', [p, p + [size * .55, s * size * .25, 0], p + [size * .85, s * size * 1.1, 0]], [.014, .011, .0008], 6, (0, 0, 1), .35)
        m.lathe('Gold', [(s * v, r) for v, r in ((.688, .006), (.694, .0125), (.706, .0125), (.712, .006))][::s], 10, center=(-.17, 0))
    m.lathe('Glow', [(-.022, .001), (0, .014), (.022, .001)], 6, center=(.036, 0))
    m.sweep('Cloth', [(-.165, -.70, 0), (-.185, -.75, .008), (-.175, -.81, .004), (-.195, -.88, .010)], [.004, .009, .010, .002], 6, (0, 0, 1), .25)
    return m


def arrow():
    """The origin is the end that sits on the string."""
    m = Model()
    m.lathe('Wood', [(0, .0050), (.70, .0050)], 8)
    m.lathe('Gold', [(-.008, .004), (0, .0075), (.025, .0060)], 8)
    m.lathe('Gold', [(.685, .0055), (.695, .0100), (.720, .0085)], 8)
    m.lathe('Glow', [(.715, .006), (.740, .0190), (.820, .0010)], 4, (1, .45))
    for k in range(3):
        a = 2 * pi * k / 3
        d = np.array([cos(a), 0, sin(a)])
        n = np.array([-sin(a), 0, cos(a)]) * .0008
        shape = [(.030, .004), (.040, .030), (.130, .022), (.165, .004)]
        m.rings('Cloth', [[d * r + [0, y, 0] + n * w for y, r in shape] for w in (-1, 1)])
    return m


if __name__ == '__main__':
    out = Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    for make in (sword, staff, hammer, bow, arrow):
        make().save(out / f'{make.__name__}.glb', make.__name__)
