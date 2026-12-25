"""The full scans of Poly Haven (CC0) for Unreal, where Nanite needs no light meshes. Used by export_scene.py --dense <cache folder>.
Snow is not baked here: the material M_scan puts it on everything that looks to the sky.
Everything is Z up and in O3DE's meters, like the rest of the zone."""
import json, sys, urllib.request
from concurrent.futures import ThreadPoolExecutor
from math import cos, radians, sin
from pathlib import Path
import numpy as np

FIR = 'fir_sapling_medium'
# One fir is two or three scanned young trees around the same trunk: piece, height, turn
FIRS = {'fir_0': ((0, 13.0, 0), (1, 12.0, 115), (2, 9.6, 230)), 'fir_1': ((0, 9.5, 40), (2, 7.8, 160)), 'fir_2': ((1, 6.0, 0), (2, 5.4, 100))}
FIR_GRADE = (.75, .62, .70, .66)    # Saturation and tint: the needles of the winter are darker


class Dense:
    def __init__(self, cache, size, bake):
        self.cache, self.size, self.bake, self.files, self.materials, self.pictures = Path(cache), size, bake, {}, {}, {}
        self.pieces = {f'scan_{name}': (source, node, scale) for source, (_, _, _, pieces) in bake.SOURCES.items() for name, node, _, scale in pieces}
        with ThreadPoolExecutor(8) as pool:
            list(pool.map(lambda job: job(), [j for source in [*bake.SOURCES, FIR] for j in self.downloads(source)]))

    def downloads(self, source):
        folder = self.cache / f'{source}_{self.size}'
        if (folder / f'{source}.gltf').exists() and all((folder / b).exists() for b in self.wanted(folder / f'{source}.gltf')):
            return []
        files = json.loads(self.bake.get(f'https://api.polyhaven.com/files/{source}'))['gltf'][self.size]['gltf']

        def job(path, about):
            def run():
                assert '..' not in path and about['url'].startswith('https://dl.polyhaven.org/')
                target = folder / path
                if target.exists() and target.stat().st_size == about['size']:
                    return
                target.parent.mkdir(parents=True, exist_ok=True)
                data = self.bake.get(about['url'])
                assert len(data) == about['size'], f'{path} came incomplete, run again'
                target.write_bytes(data)
            return run
        return [job(p, f) for p, f in [(f'{source}.gltf', files), *files['include'].items()]]

    @staticmethod
    def wanted(path):
        g = json.loads(path.read_text())
        return [x['uri'] for x in (*g['images'], *g['buffers'])]

    def gltf(self, source):
        if source not in self.files:
            folder = self.cache / f'{source}_{self.size}'
            g = json.loads((folder / f'{source}.gltf').read_text())
            self.files[source] = g, np.fromfile(folder / g['buffers'][0]['uri'], np.uint8)
        return self.files[source]

    def mesh(self, source, nodes=None):
        """{material: [vertices (position, normal, uv), triangles]}. nodes: numbers of the pieces in the file"""
        g, blob = self.gltf(source)

        def get(k):
            a = g['accessors'][k]
            kind, width = {5126: np.float32, 5125: np.uint32, 5123: np.uint16}[a['componentType']], {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3}[a['type']]
            view = g['bufferViews'][a['bufferView']]
            assert 'byteStride' not in view
            start = view.get('byteOffset', 0) + a.get('byteOffset', 0)
            return blob[start:start + a['count'] * width * kind().nbytes].view(kind).reshape(-1, width)
        chosen = [n for n in g['nodes'] if 'mesh' in n]
        assert not any('children' in n or 'matrix' in n for n in g['nodes']), source
        if nodes is not None:
            chosen = [chosen[k] for k in ((nodes,) if isinstance(nodes, int) else nodes)]
        parts = {}
        for node in chosen:
            x, y, z, w = node.get('rotation', (0, 0, 0, 1))
            turn = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)], [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                             [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]], np.float32)
            scale, move = np.array(node.get('scale', (1, 1, 1)), np.float32), np.array(node.get('translation', (0, 0, 0)), np.float32)
            if source == FIR:
                move = move * 0
            for p in g['meshes'][node['mesh']]['primitives']:
                m = g['materials'][p['material']]
                uv = get(p['attributes']['TEXCOORD_0'])
                shift = m['pbrMetallicRoughness']['baseColorTexture'].get('extensions', {}).get('KHR_texture_transform', {})
                assert not shift.get('rotation')
                uv = uv * np.array(shift.get('scale', (1, 1)), np.float32) + np.array(shift.get('offset', (0, 0)), np.float32)
                v = np.concatenate([(get(p['attributes']['POSITION']) * scale) @ turn.T + move, (get(p['attributes']['NORMAL']) / scale) @ turn.T, uv], 1)
                v = np.stack([v[:, 0], -v[:, 2], v[:, 1], v[:, 3], -v[:, 5], v[:, 4], v[:, 6], v[:, 7]], 1)
                parts.setdefault(self.name(source, m), []).append((v, get(p['indices']).reshape(-1, 3).astype(np.uint32)))
        return {m: join(list_) for m, list_ in parts.items()}

    def name(self, source, m):
        """Registers the material of a scan and gives its name in Unreal"""
        if m['name'] in self.bake.MATERIALS:
            return self.bake.MATERIALS[m['name']]
        name = f"dense_{m['name']}"
        if name not in self.materials:
            g, folder = self.gltf(source)[0], self.cache / f'{source}_{self.size}'
            pbr = m['pbrMetallicRoughness']
            files = {k: folder / g['images'][g['textures'][t['index']]['source']]['uri'] for k, t in
                     (('baseColor', pbr['baseColorTexture']), ('normal', m['normalTexture']), ('arm', pbr['metallicRoughnessTexture']))}
            self.pictures.update({f.name: f for f in files.values()})
            stone = 'rock' in source or 'boulder' in source
            tree, leaf = source == FIR, 'twigs' in m['name']
            snow, grade = (.95, FIR_GRADE) if tree else self.bake.SOURCES[source][1:3]
            self.materials[name] = {'mode': 'leaf' if leaf else 'scan', 'two_sided': leaf, 'shadows': True, 'saturation': grade[0], 'tint': list(grade[1:]), 'snow': snow,
                                    'low': .62 if stone else .36 if tree else .42, 'high': .85 if stone else .74 if tree else .70, 'metallic': pbr.get('metallicFactor', 1.0),
                                    'textures': {k: f.name for k, f in files.items()}}
        return name

    def scan(self, name):
        """The scan in the same place and size as its light copy from bake.py"""
        source, node, scale = self.pieces[name]
        parts = self.mesh(source, node)
        every = np.concatenate([v[:, :3] for v, _ in parts.values()])
        middle = np.array([*(every[:, :2].min(0) + every[:, :2].max(0)) / 2, every[:, 2].min()], np.float32)
        for v, _ in parts.values():
            v[:, :3] = (v[:, :3] - middle) * scale
        return parts

    def fir(self, plan):
        parts = {}
        for piece, height, turn in plan:
            young = self.mesh(FIR, piece)
            tall = max(v[:, 2].max() for v, _ in young.values())
            for m, part in moved(young, (0, 0, 0), turn, height / tall).items():
                parts.setdefault(m, []).append(part)
        return {m: join(list_) for m, list_ in parts.items()}


def join(parts):
    first, vs, ids = 0, [], []
    for v, index in parts:
        vs.append(v)
        ids.append(index + first)
        first += len(v)
    return np.concatenate(vs), np.concatenate(ids).astype(np.uint32)


def moved(parts, position, angle=0.0, scale=1.0, tilt=0.0, stretch=1.0):
    """The same turn as add_scan in zone1_art.py"""
    c, s, ct, st = cos(radians(angle)), sin(radians(angle)), cos(radians(tilt)), sin(radians(tilt))
    turn = (np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]]) @ np.array([[ct, 0, st], [0, 1, 0], [-st, 0, ct]])).astype(np.float32)
    result = {}
    for m, (v, index) in parts.items():
        n = v[:, 3:6] / np.array((1, 1, stretch), np.float32)
        n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
        p = v[:, :3] * np.array((scale, scale, scale * stretch), np.float32) @ turn.T + np.array(position, np.float32)
        result[m] = np.concatenate([p, n @ turn.T, v[:, 6:]], 1), index
    return result


def models(dense, art, z):
    """Every model of the level that has a dense twin: {name: {material: (vertices, triangles)}}, made only when it is asked for"""
    cache = {}

    def scan(name):
        if name not in cache:
            cache[name] = dense.scan(name)
        return cache[name]

    def island(k):
        """The same island as in the game, but every rock and fir in it is the dense one"""
        extra, old = {}, (art.add_scan, art.fir)

        def put(parts):
            for m, part in parts.items():
                extra.setdefault(m, []).append(part)

        def fir(name, height, seed, base=(0, 0, 0), s=None, solid=True):
            put(moved(dense.fir(((2, height, seed * 47 % 360),)), base))
        art.add_scan = lambda s, name, position, angle=0.0, scale=1.0, tilt=0.0, stretch=1.0: put(moved(scan(f'scan_{name}'), position, angle, scale, tilt, stretch))
        art.fir = fir
        try:
            shape = art.flying_island(k)
        finally:
            art.add_scan, art.fir = old
        for m, (v, index) in shape.meshes.items():
            extra.setdefault(m, []).append((np.asarray(v, np.float32), np.asarray(index, np.uint32).reshape(-1, 3)))
        return {m: join(list_) for m, list_ in extra.items()}
    return {**{n: (lambda n=n: scan(n)) for n in dense.pieces}, **{n: (lambda p=p: dense.fir(p)) for n, p in FIRS.items()},
            **{f'flying_island_{k}': (lambda k=k: island(k)) for k in range(4)}}
