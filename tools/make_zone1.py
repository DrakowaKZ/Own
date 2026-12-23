"""Builds the first zone, the outskirts of Astana and the steppe: relief, ground textures, simple buildings and the level.
Run: python make_zone1.py <game folder> [preview.png]
The world is 1024 x 1024 m, X to the east, Y to the north, the origin is in the middle. The plan of the zone is a map with
1 pixel for 1 m; at() turns a point of that map into a point of the world. All the randomness is seeded: the same script
always gives the same files."""
import binascii, hashlib, json, struct, sys, uuid
from math import atan2, ceil, cos, degrees, hypot, pi, radians, sin, sqrt
from pathlib import Path
import numpy as np
from PIL import Image, ImageFilter

SIZE = 1024
ZONE = 'Zones/Zone1'
LEVEL = 'Steppe1'
HEIGHT_RANGE = 64.0    # The height map covers -32..32 m

GAME = Path(sys.argv[1])
OUT = GAME / ZONE
OUT.mkdir(parents=True, exist_ok=True)


def at(px, py):
    return np.array([px - 600.0, 702.0 - py])


# ---------------------------------------------------------------- The map

def curve(start, *segments):
    """Cubic segments (control, control, end), as in the map's SVG paths"""
    points, p = [], np.array(start, float)
    for a, b, c in segments:
        a, b, c = (np.array(q, float) for q in (a, b, c))
        t = np.linspace(0, 1, 80, endpoint=False)[:, None]
        points.append((1 - t) ** 3 * p + 3 * (1 - t) ** 2 * t * a + 3 * (1 - t) * t * t * b + t ** 3 * c)
        p = c
    points.append(p[None])
    points = np.concatenate(points)
    return np.stack([points[:, 0] - 600, 702 - points[:, 1]], 1)


RIVER = curve((1130, 390), ((980, 430), (960, 560), (800, 610)), ((640, 660), (560, 720), (440, 800)), ((320, 880), (250, 860), (70, 904)))
STREET = curve((200, 350), ((300, 400), (420, 350), (500, 420)), ((580, 490), (560, 540), (560, 560)))
STEPPE_ROAD = curve((560, 560), ((640, 600), (660, 640), (690, 665)), ((720, 690), (790, 720), (850, 705)))
STORY = curve((190, 345), ((300, 395), (330, 280), (395, 350)), ((460, 420), (540, 440), (560, 560)), ((580, 680), (760, 700), (850, 705)),
              ((940, 710), (920, 850), (905, 950)), ((890, 1050), (740, 1020), (648, 1030)))
POST_PATH = curve((560, 575), ((500, 700), (370, 830), (270, 1010)))
HILLS = [(1085, 720, 95, 250, 21), (560, 1220, 420, 62, 17), (90, 960, 62, 230, 19), (905, 965, 105, 72, 7)]

STOP, QUARTER, BREAK, OUTPOST, BRIDGE, YURTS, CIRCLE, RIFT, POST = (
    at(190, 345), at(395, 350), at(650, 440), at(560, 560), at(690, 662), at(850, 705), at(905, 950), at(600, 1030), at(270, 1010))
BRIDGE_TOP = 4.6

X, Y = np.meshgrid(np.arange(SIZE) - 512.0, 512.0 - np.arange(SIZE))    # The first row of an image is the north


def noise(cell, seed, size=SIZE, extent=SIZE, tile=False):
    """Smooth noise from about -1 to 1. cell: the size of its lumps, extent: the size of the whole image, in the same units"""
    n = max(2, round(extent / cell))
    grid = np.random.default_rng(seed).uniform(-1, 1, (n, n))
    grid = np.pad(grid, 3, mode='wrap' if tile else 'reflect')
    big = Image.fromarray(grid.astype(np.float32)).resize((round(size * (n + 6) / n),) * 2, Image.BICUBIC)
    first = round(size * 3 / n)
    return np.asarray(big, float)[first:first + size, first:first + size] * 1.4


def fbm(cell, seed, octaves=4, **more):
    total = sum(noise(cell / 2 ** i, seed + i, **more) / 2 ** i for i in range(octaves))
    return total / sum(1 / 2 ** i for i in range(octaves))


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def blur(a, radius):
    """Gaussian blur of an array of numbers"""
    r = ceil(radius * 3)
    k = np.exp(-np.arange(-r, r + 1) ** 2 / (2 * radius ** 2))
    k /= k.sum()
    for _ in range(2):
        a = np.apply_along_axis(lambda row: np.convolve(np.pad(row, r, mode='edge'), k, 'valid'), 1, a).T
    return a


def distance(line):
    """From every point of the map to a line"""
    best = np.full(X.shape, 1e9)
    line = line[::4] if len(line) > 40 else line
    for a, b in zip(line, line[1:]):
        d = b - a
        t = np.clip(((X - a[0]) * d[0] + (Y - a[1]) * d[1]) / (d @ d), 0, 1)
        best = np.minimum(best, np.hypot(X - a[0] - t * d[0], Y - a[1] - t * d[1]))
    return best


def make_height():
    h = 4.6 + 2.4 * fbm(230, 11) + 0.7 * fbm(46, 21) + 0.10 * fbm(9, 31, 2)
    for cx, cy, rx, ry, top in HILLS:
        c = at(cx, cy)
        r = np.hypot((X - c[0]) / rx, (Y - c[1]) / ry) + 0.10 * fbm(60, 41 + cx)
        h += top * (1 - smooth(0.12, 1.15, r)) * (1 + 0.12 * fbm(40, 51 + cx))

    # The town stands on nearly flat ground
    town = smooth(205, 255, Y) * (1 - smooth(-10, 60, X))
    h += (4.6 + 0.25 * fbm(60, 61) - h) * town

    def flatten(center, radius, edge, level=None):
        nonlocal h
        d = np.hypot(X - center[0], Y - center[1])
        if level is None:
            level = float(h[d < radius].mean())
        h = level + (h - level) * smooth(radius, radius + edge, d)
        return level

    for line, half in ((STREET, 5), (STEPPE_ROAD, 4), (POST_PATH, 2.5), (STORY, 2.5)):
        d = distance(line)
        h += (blur(h, 9) - h) * (1 - smooth(half, half + 9, d))
    flatten(OUTPOST, 34, 22)
    flatten(YURTS, 34, 24)
    flatten(CIRCLE, 24, 16)
    flatten(POST, 36, 26)
    # The rift broke the ground: a flat arena with a low rim
    level = flatten(RIFT, 47, 34)
    d = np.hypot(X - RIFT[0], Y - RIFT[1])
    gate = np.maximum(smooth(0.30, 0.6, np.abs(np.arctan2(Y - RIFT[1], X - RIFT[0]))), 0)    # Open to the east, where the path comes
    h += 5.5 * np.exp(-((d - 60) / 7) ** 2) * (0.7 + 0.5 * fbm(14, 71, 2)) * gate

    # The frozen river
    d = distance(RIVER)
    h = np.where(d < 20, 0, h * (0.30 * smooth(20, 24, d) + 0.70 * smooth(22, 54, d)))
    for end in bridge_ends():
        e = np.hypot(X - end[0], Y - end[1])
        pad = BRIDGE_TOP - 0.06
        h = np.where(d < 20, h, pad + (h - pad) * smooth(9, 24, e))
    return np.clip(h, -30, 31)


def bridge_ends():
    along = np.array([cos(BRIDGE_ANGLE), sin(BRIDGE_ANGLE)])
    return BRIDGE - along * 36, BRIDGE + along * 36


i = int(np.argmin(np.hypot(*(STEPPE_ROAD - BRIDGE).T)))
way = STEPPE_ROAD[i + 12] - STEPPE_ROAD[i - 12]
BRIDGE_ANGLE = atan2(way[1], way[0])


def height_at(x, y):
    return float(HEIGHT[int(np.clip(512 - round(y), 0, SIZE - 1)), int(np.clip(round(x) + 512, 0, SIZE - 1))])


def save_rgb(name, rgb):
    Image.fromarray((np.clip(rgb, 0, 1) * 255 + .5).astype(np.uint8)).save(OUT / name, optimize=True)


def make_masks():
    slope = np.hypot(*np.gradient(HEIGHT))
    south_east = ((X + 512) / SIZE * 0.75 + (512 - Y) / SIZE) / 1.5625 * 1.25
    river = distance(RIVER)
    snow = 1 - smooth(0.44, 0.74, south_east + 0.20 * fbm(70, 81) + 0.10 * fbm(12, 85, 3))
    snow = np.maximum(snow, 0.8 * (1 - smooth(20, 27, river)))    # Snow stays longer by the river
    rift = np.hypot(X - RIFT[0], Y - RIFT[1]) + 9 * fbm(16, 91, 3)
    rock = np.maximum(smooth(0.42, 0.70, slope), 1 - smooth(48, 72, rift))
    street = 1 - smooth(4.8, 5.8, distance(STREET) + 0.8 * fbm(6, 95, 2))
    trail = 1 - smooth(2.6, 4.4, np.minimum(distance(STEPPE_ROAD), distance(POST_PATH) + 1.4) + 1.2 * fbm(7, 97, 2))
    yards = (1 - smooth(26, 34, np.hypot(X - OUTPOST[0], Y - OUTPOST[1]) + 4 * fbm(12, 99, 2)))
    street = np.maximum(street, 0.9 * yards)
    ice = (river < 20.5).astype(float)
    ice *= 1 - 0.75 * smooth(0.35, 0.7, fbm(22, 101, 3))    # Drifts of snow lie on the ice

    left = 1.0
    masks = {}
    for name, m in (('ice', ice), ('rock', rock * (1 - (river < 20.5))), ('road', street), ('dirt', trail)):
        masks[name] = m * left
        left = left - masks[name]
    snow = np.where(river < 20.5, 1, snow)
    masks['snow'] = snow * left
    masks['grass'] = (1 - snow) * left
    return masks


def big(a, size=2048):
    return np.asarray(Image.fromarray(a.astype(np.float32)).resize((size, size), Image.BICUBIC), float)


COLORS = {'snow': (.86, .90, .95), 'grass': (.69, .58, .36), 'road': (.30, .31, .34), 'dirt': (.50, .42, .31), 'ice': (.55, .72, .82),
          'rock': (.40, .37, .37)}


def make_macro_color():
    rgb = np.zeros((2048, 2048, 3))
    for name, mask in MASKS.items():
        rgb += np.clip(big(mask), 0, 1)[..., None] * np.array(COLORS[name])
    hollow = big(np.clip((blur(HEIGHT, 6) - HEIGHT) * 0.10, -0.12, 0.12))
    more = dict(size=2048)
    rgb *= (1 + 0.07 * fbm(90, 111, **more) + 0.05 * fbm(8, 121, 3, **more) - hollow)[..., None]
    x, y = big(X), big(Y)
    grass = np.clip(big(MASKS['grass']), 0, 1)
    rgb += (grass * 0.10 * fbm(35, 131, **more))[..., None] * np.array([1, .75, .2])
    rift = np.hypot(x - RIFT[0], y - RIFT[1]) + 12 * fbm(20, 141, 3, **more)
    glow = 1 - smooth(30, 85, rift)
    rgb = rgb * (1 - glow[..., None] * np.array([.35, .50, .15]))
    save_rgb('zone1_macro_color.png', rgb)


# ---------------------------------------------------------------- Tiled textures

def normal_map(height, strength):
    gx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * strength
    gy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * strength
    n = np.stack([-gx, gy, np.ones_like(gx)], -1)
    return n / np.linalg.norm(n, axis=-1, keepdims=True) * 0.5 + 0.5


def write_material(name, values, textures):
    values = dict(values)
    for key, file in textures.items():
        values[f'{key}.textureMap'] = f'./{file}'
    material = {'materialType': '@gemroot:Atom_Feature_Common@/Assets/Materials/Types/StandardPBR.materialtype', 'materialTypeVersion': 5,
                'propertyValues': values}
    (OUT / f'{name}.material').write_text(json.dumps(material, indent=4) + '\n', newline='\n')


def ground(name, height, rgb, strength, roughness, meters, lerp=0.4, **values):
    """A detail texture for the terrain. The big color map shows through it by lerp."""
    save_rgb(f'{name}_basecolor.png', rgb)
    save_rgb(f'{name}_normal.png', normal_map(height, strength))
    write_material(name, {'baseColor.factor': lerp, 'baseColor.textureBlendMode': 'Lerp', 'roughness.factor': roughness, 'uv.tileU': 1 / meters,
                          'uv.tileV': 1 / meters, **values}, {'baseColor': f'{name}_basecolor.png', 'normal': f'{name}_normal.png'})


def make_ground():
    n = 512
    t = dict(size=n, extent=n, tile=True)

    def tint(color, *layers):
        return np.array(color) * (1 + sum(layers))[..., None]

    h = 0.7 * fbm(128, 201, 4, **t) + 0.12 * noise(4, 211, **t)
    ground('snow', h, tint(COLORS['snow'], 0.05 * h, 0.02 * noise(2, 213, **t)), 5, 0.75, 5)

    # Dry grass: short strokes combed by the wind
    rng = np.random.default_rng(221)
    h = np.zeros((n, n))
    for _ in range(15000):
        x, y, a, length, top = rng.uniform(0, n), rng.uniform(0, n), rng.normal(0.6, 0.55), rng.uniform(8, 26), rng.uniform(.25, 1)
        s = np.arange(length)
        c = s * 0.018 * rng.uniform(-1, 1)
        ix, iy = (x + np.cumsum(np.cos(a + c))).astype(int) % n, (y + np.cumsum(np.sin(a + c))).astype(int) % n
        h[iy, ix] = np.maximum(h[iy, ix], top * (0.4 + 0.6 * s / length))
    soil = fbm(100, 231, 3, **t)
    rgb = np.array([.36, .28, .19]) + h[..., None] * np.array([.50, .43, .27])
    ground('grass', h + 0.3 * soil, rgb * (1 + 0.14 * soil)[..., None], 1.6, 0.95, 3, 0.35)

    grain = noise(2, 241, **t)
    cracks = np.exp(-(fbm(120, 243, 4, **t) / 0.012) ** 2)
    snow = smooth(0.25, 0.75, fbm(150, 247, 4, **t))
    rgb = tint(COLORS['road'], 0.16 * grain, -0.5 * cracks) * (1 - 0.4 * snow[..., None]) + 0.4 * snow[..., None] * np.array(COLORS['snow'])
    ground('road', 0.10 * grain - 0.5 * cracks + 0.3 * snow, rgb, 1.8, 0.85, 6, 0.25)

    h = fbm(90, 251, 5, **t)
    stones = smooth(0.45, 0.65, noise(9, 257, **t))
    ground('dirt', h + 0.5 * stones, tint(COLORS['dirt'], 0.22 * h, 0.25 * stones), 2.5, 0.95, 4, 0.35)

    lines = np.exp(-(fbm(200, 261, 3, **t) / 0.010) ** 2) + 0.7 * np.exp(-(fbm(110, 267, 3, **t) / 0.012) ** 2)
    cloudy = fbm(160, 263, 4, **t)
    rgb = tint(COLORS['ice'], 0.13 * cloudy) + 0.32 * np.clip(lines, 0, 1)[..., None]
    ground('ice', 0.3 * lines + 0.10 * cloudy, rgb, 0.8, 0.16, 9, 0.30)

    h = np.abs(fbm(150, 271, 5, **t))
    ground('rock', h, tint(COLORS['rock'], 1.1 * h - 0.25, 0.08 * grain), 6, 0.9, 5, 0.35)


def make_facade():
    """4 windows by 4 floors, 12 x 12 m of a panel house"""
    n = 1024
    t = dict(size=n, extent=n, tile=True)
    dirt = fbm(300, 301, 5, **t)
    rgb = np.array([.66, .64, .60]) * (1 + 0.09 * dirt + 0.03 * noise(2, 303, **t))[..., None]
    height, rough, glow = np.full((n, n), 1.0), np.full((n, n), 0.9), np.zeros((n, n, 3))
    rng = np.random.default_rng(307)
    cell = n // 4
    for row in range(4):
        for col in range(4):
            x, y = col * cell, row * cell
            rgb[y:y + cell, x:x + cell] *= rng.uniform(.93, 1.05)
            for s in (slice(y, y + 5), slice(y + cell - 5, y + cell)):
                height[s, x:x + cell], rgb[s, x:x + cell] = 0.6, (.33, .32, .31)
            for s in (slice(x, x + 5), slice(x + cell - 5, x + cell)):
                height[y:y + cell, s], rgb[y:y + cell, s] = 0.6, (.33, .32, .31)
            # 1.7 x 1.5 m, its bottom 0.9 m above the floor
            x0, y0, w, h = x + 55, y + 52, 146, 128
            rgb[y0 - 7:y0 + h + 7, x0 - 7:x0 + w + 7] = (.80, .80, .78)
            height[y0 - 7:y0 + h + 7, x0 - 7:x0 + w + 7] = 1.1
            kind = rng.uniform()
            glass = np.array([.07, .10, .15]) * rng.uniform(.8, 1.7)
            for a, b in ((x0, x0 + 86), (x0 + 92, x0 + w)):
                rgb[y0:y0 + h, a:b], height[y0:y0 + h, a:b], rough[y0:y0 + h, a:b] = glass, 0.7, 0.12
                if kind < 0.25:    # Boarded up
                    rgb[y0:y0 + h, a:b], rough[y0:y0 + h, a:b] = np.array([.36, .26, .17]) * rng.uniform(.8, 1.1), 0.9
                    rgb[y0:y0 + h:32, a:b] *= 0.5
                elif kind > 0.86:    # Somebody still lives here
                    glow[y0:y0 + h, a:b] = (1.0, .62, .26)
            rgb[y0 + h:y0 + h + 40, x0 + 8:x0 + w - 8] *= np.linspace(.78, 1, 40)[:, None, None]
            rgb[y0 + h + 3:y0 + h + 9, x0 - 9:x0 + w + 9] = (.88, .91, .95)    # Snow on the sill
    save_rgb('facade_basecolor.png', rgb)
    save_rgb('facade_normal.png', normal_map(blur(height, 1.2), 2.2))
    save_rgb('facade_roughness.png', np.repeat(rough[..., None], 3, 2))
    save_rgb('facade_emissive.png', glow)
    write_material('facade', {'emissive.enable': True, 'emissive.intensity': 1.5, 'emissive.color': [1.0, 1.0, 1.0, 1.0], 'roughness.lowerBound': 0.0,
                              'roughness.upperBound': 1.0},
                   {'baseColor': 'facade_basecolor.png', 'normal': 'facade_normal.png', 'roughness': 'facade_roughness.png',
                    'emissive': 'facade_emissive.png'})


def make_far_facade():
    """8 windows by 8 floors of a glass tower, 24 x 24 m"""
    n, cell = 512, 64
    rgb, glow, rng = np.full((n, n, 3), (.43, .48, .55)), np.zeros((n, n, 3)), np.random.default_rng(331)
    for y in range(0, n, cell):
        for x in range(0, n, cell):
            box = np.s_[y + 14:y + 54, x + 5:x + 59]
            rgb[box] = np.array([.13, .19, .27]) * rng.uniform(.75, 1.5)
            if rng.uniform() < .10:
                glow[box] = (1.0, .66, .32)
    save_rgb('far_facade_basecolor.png', rgb)
    save_rgb('far_facade_emissive.png', glow)
    write_material('far_facade', {'roughness.factor': 0.5, 'emissive.enable': True, 'emissive.intensity': 1.0, 'emissive.color': [1.0, 1.0, 1.0, 1.0]},
                   {'baseColor': 'far_facade_basecolor.png', 'emissive': 'far_facade_emissive.png'})


def make_building_materials():
    n = 512
    t = dict(size=n, extent=n, tile=True)
    h = fbm(170, 311, 5, **t)
    pores = noise(2.5, 313, **t)
    streaks = np.asarray(Image.fromarray(noise(6, 317, **t).astype(np.float32)).resize((n, 32), Image.BOX).resize((n, n), Image.BICUBIC), float)
    save_rgb('concrete_basecolor.png', np.array([.56, .56, .56]) * (1 + 0.16 * h + 0.05 * pores + 0.10 * streaks)[..., None])
    save_rgb('concrete_normal.png', normal_map(0.5 * h + 0.06 * pores, 2))
    write_material('concrete', {'roughness.factor': 0.9, 'uv.tileU': 0.25, 'uv.tileV': 0.25},
                   {'baseColor': 'concrete_basecolor.png', 'normal': 'concrete_normal.png'})
    write_material('stone', {'roughness.factor': 0.95, 'baseColor.color': [1.0, .95, .88, 1.0], 'uv.tileU': 0.3, 'uv.tileV': 0.3},
                   {'baseColor': 'concrete_basecolor.png', 'normal': 'rock_normal.png'})
    write_material('roof_snow', {'roughness.factor': 0.75, 'uv.tileU': 0.2, 'uv.tileV': 0.2},
                   {'baseColor': 'snow_basecolor.png', 'normal': 'snow_normal.png'})
    for name, color, metal, rough in (
            ('steel', [.10, .11, .13], 0.9, 0.45), ('rust', [.33, .13, .07], 0.3, 0.8), ('container_blue', [.06, .17, .30], 0.2, 0.6),
            ('container_red', [.38, .07, .05], 0.2, 0.6), ('panel_white', [.80, .82, .85], 0.1, 0.35), ('wood', [.26, .15, .08], 0.0, 0.8),
            ('felt', [.80, .76, .68], 0.0, 1.0), ('felt_red', [.45, .08, .06], 0.0, 1.0), ('gold', [.85, .57, .16], 1.0, 0.3), ('bark', [.17, .13, .11], 0.0, 0.95), ('straw', [.70, .56, .31], 0.0, 0.95),
            ('straw_dark', [.48, .36, .19], 0.0, 0.95),
            ('birch', [.70, .68, .64], 0.0, 0.85), ('car_paint', [.22, .27, .32], 0.3, 0.5), ('car_red', [.33, .06, .05], 0.3, 0.5), ('glass', [.04, .06, .08], 0.0, 0.15),
            ('play_yellow', [.75, .48, .06], 0.0, 0.6), ('play_blue', [.07, .25, .50], 0.0, 0.6),
            ('far_town', [.34, .40, .50], 0.0, 1.0), ('far_ground', [.62, .62, .58], 0.0, 1.0)):
        write_material(name, {'baseColor.color': [*color, 1.0], 'metallic.factor': metal, 'roughness.factor': rough}, {})
    for name, color, power in (('neon', [.10, .85, 1.0], 2.5), ('rift_crystal', [.42, .10, 1.0], 3.5), ('lamp', [1.0, .72, .40], 5.0)):
        write_material(name, {'baseColor.color': [*color, 1.0], 'emissive.enable': True, 'emissive.color': [*color, 1.0], 'emissive.intensity': power,
                              'roughness.factor': 0.4}, {})


# ---------------------------------------------------------------- Models. Z is up in the files: this game's pipeline keeps the axes

class Shape:
    """A building: one mesh for each material and boxes for the physics. Texture coordinates are in meters."""
    def __init__(self, name):
        self.name, self.meshes, self.colliders = name, {}, []

    def face(self, material, points, uv=None, light=None):
        """light: a normal for the light instead of the real one"""
        p = np.asarray(points, float)
        n = np.cross(p[1] - p[0], p[2] - p[0])
        n /= np.linalg.norm(n)
        if uv is None:
            side = np.array([-n[1], n[0], 0]) if abs(n[2]) < .9 else np.array([1., 0, 0])
            side /= np.linalg.norm(side)
            up = np.cross(n, side)
            uv = np.stack([p @ side, -(p @ up)], 1)
        if light is not None:
            n = np.asarray(light, float)
        v = self.meshes.setdefault(material, ([], []))
        first = len(v[0])
        v[0].extend((*a, *n, *b) for a, b in zip(p, np.asarray(uv, float)))
        for k in range(1, len(p) - 1):
            v[1].extend((first, first + k, first + k + 1))

    def box(self, material, center, size, angle=0.0, tilt=0.0, solid=True, skip='', uv_scale=None):
        """angle: around Z, tilt: around the box's own Y (degrees), skip: letters of the faces to leave out (b: bottom, t: top)"""
        c, s, ct, st = cos(radians(angle)), sin(radians(angle)), cos(radians(tilt)), sin(radians(tilt))
        turn = np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]]) @ np.array([[ct, 0, st], [0, 1, 0], [-st, 0, ct]])
        a, b, h = np.asarray(size, float) / 2
        q = lambda *pts: [turn @ np.array(p) + center for p in pts]
        sides = {'e': q((a, -b, -h), (a, b, -h), (a, b, h), (a, -b, h)), 'w': q((-a, b, -h), (-a, -b, -h), (-a, -b, h), (-a, b, h)),
                 'n': q((a, b, -h), (-a, b, -h), (-a, b, h), (a, b, h)), 's': q((-a, -b, -h), (a, -b, -h), (a, -b, h), (-a, -b, h)),
                 't': q((-a, -b, h), (a, -b, h), (a, b, h), (-a, b, h)), 'b': q((-a, b, -h), (a, b, -h), (a, -b, -h), (-a, -b, -h))}
        for k, points in sides.items():
            if k not in skip:
                uv = None
                if uv_scale and k in 'ensw':
                    w, z = (2 * b if k in 'ew' else 2 * a), 2 * h
                    uv = np.array([(0, z), (w, z), (w, 0), (0, 0)]) / uv_scale
                self.face(material, points, uv)
        if solid:
            self.collide(center, size, angle, tilt)
        return self

    def collide(self, center, size, angle=0.0, tilt=0.0):
        self.colliders.append((np.asarray(center, float), np.asarray(size, float), angle, tilt))

    def lathe(self, material, profile, sides=16, center=(0, 0), start=0.0):
        """profile: (z, radius) from the bottom to the top"""
        ring = lambda z, r: [(center[0] + r * cos(2 * pi * (k + start) / sides), center[1] + r * sin(2 * pi * (k + start) / sides), z) for k in range(sides)]
        for (z0, r0), (z1, r1) in zip(profile, profile[1:]):
            low, high = ring(z0, r0), ring(z1, r1)
            for k in range(sides):
                j = (k + 1) % sides
                points = [low[k], low[j], high[j], high[k]]
                if r1 < 1e-6:
                    points = points[:3]
                elif r0 < 1e-6:
                    points = [low[k], high[j], high[k]]
                self.face(material, points)
        if profile[-1][1] > 1e-6:
            self.face(material, ring(*profile[-1]))

    def crystal(self, material, base, radius, height, lean, seed, sides=6):
        rng = np.random.default_rng(seed)
        way = rng.uniform(0, 2 * pi)
        tip = np.array([base[0] + lean * cos(way), base[1] + lean * sin(way), base[2] + height])
        low = [np.array([base[0] + radius * cos(2 * pi * k / sides), base[1] + radius * sin(2 * pi * k / sides), base[2] - 1]) for k in range(sides)]
        mid = [p * .3 + tip * .7 + (p - np.array([base[0], base[1], base[2] - 1])) * .45 for p in low]
        for k in range(sides):
            j = (k + 1) % sides
            self.face(material, [low[k], low[j], mid[j], mid[k]])
            self.face(material, [mid[k], mid[j], tip])

    def save(self):
        for material, (vertices, index) in self.meshes.items():
            v = np.asarray(vertices, np.float32)
            blob, views, accessors = b'', [], []
            for data, kind, comp, target in ((v[:, :3], 'VEC3', 5126, 34962), (v[:, 3:6], 'VEC3', 5126, 34962), (v[:, 6:], 'VEC2', 5126, 34962),
                                             (np.asarray(index, np.uint32), 'SCALAR', 5125, 34963)):
                raw = data.tobytes()
                views.append({'buffer': 0, 'byteOffset': len(blob), 'byteLength': len(raw), 'target': target})
                blob += raw
                accessors.append({'bufferView': len(views) - 1, 'componentType': comp, 'count': len(data), 'type': kind})
            accessors[0].update(min=v[:, :3].min(0).tolist(), max=v[:, :3].max(0).tolist())
            name = f'{self.name}_{material}'
            gltf = {'asset': {'version': '2.0', 'generator': 'make_zone1.py'}, 'scene': 0, 'scenes': [{'nodes': [0]}], 'nodes': [{'mesh': 0, 'name': name}],
                    'meshes': [{'name': name, 'primitives': [{'attributes': {'POSITION': 0, 'NORMAL': 1, 'TEXCOORD_0': 2}, 'indices': 3, 'material': 0}]}],
                    'materials': [{'name': material}], 'accessors': accessors, 'bufferViews': views, 'buffers': [{'byteLength': len(blob)}]}
            text = json.dumps(gltf, separators=(',', ':')).encode()
            text += b' ' * (-len(text) % 4)
            (OUT / f'{name}.glb').write_bytes(struct.pack('<III', 0x46546C67, 2, 28 + len(text) + len(blob)) + struct.pack('<II', len(text), 0x4E4F534A)
                                              + text + struct.pack('<II', len(blob), 0x004E4942) + blob)


FLOOR = 3.0
PLINTH = 1.2


def house(name, length, floors, seed):
    """A panel house along X, made of 12 m sections. floors: one number for each section; ruined ones are lower than their neighbours."""
    s, rng = Shape(name), np.random.default_rng(seed)
    depth, part, highest = 13.2, length / len(floors), max(floors)
    s.box('concrete', (0, 0, PLINTH / 2 - 1.5), (length + .3, depth + .3, PLINTH + 3), skip='b')
    for k, n in enumerate(floors):
        x, top = -length / 2 + part * (k + .5), PLINTH + n * FLOOR
        s.box('facade', (x, 0, (PLINTH + top) / 2), (part, depth, top - PLINTH), skip='bt', uv_scale=12)
        if n == highest:
            s.box('concrete', (x, 0, top + .1), (part, depth + .5, .3), solid=False)
            s.box('roof_snow', (x, 0, top + .36), (part, depth + .1, .25), solid=False, skip='b')
            s.box('concrete', (x, 0, top + 1.2), (4, 5, 2), solid=False, skip='b')
        else:    # The upper floors are gone: slabs, pieces of walls and bent steel
            s.box('concrete', (x, 0, top + .1), (part, depth, .3), solid=False)
            for _ in range(9):
                a, b = rng.uniform(-part / 2 + 1, part / 2 - 1), rng.choice([-1, 1]) * (depth / 2 - .2)
                h = rng.uniform(.6, 3.4)
                s.box('concrete', (x + a, b, top + h / 2), (rng.uniform(.8, 2.4), .35, h), solid=False, skip='b')
            for _ in range(5):
                s.box('concrete', (x + rng.uniform(-part / 3, part / 3), rng.uniform(-4, 4), top + .5), (*rng.uniform(1, 4, 2), .3), rng.uniform(0, 90),
                      rng.uniform(-25, 25), solid=False)
            for _ in range(7):
                s.box('rust', (x + rng.uniform(-part / 2, part / 2), rng.uniform(-6, 6), top + .9), (.07, .07, 2.2), rng.uniform(0, 360), rng.uniform(-40, 40),
                      solid=False)
        # The entrance, on the south side
        s.box('concrete', (x, -depth / 2 - 1.1, PLINTH + 2.7), (3.4, 2.4, .25))
        s.box('roof_snow', (x, -depth / 2 - 1.1, PLINTH + 2.9), (3.2, 2.2, .16), solid=False, skip='b')
        s.box('concrete', (x, -depth / 2 - 1.1, PLINTH / 2 - .5), (3.4, 2.4, PLINTH + 1))
        for step in range(4):
            s.box('concrete', (x, -depth / 2 - 2.45 - step * .3, PLINTH * (4 - step) / 5 / 2 - .5), (3.4, .3, PLINTH * (4 - step) / 5 + 1), solid=False)
        s.collide((x, -depth / 2 - 2.9, PLINTH / 2 - .32), (3.4, 2.0, .3), 90, -40)
        s.box('steel', (x, -depth / 2 - .06, PLINTH + 1.15), (1.6, .12, 2.3), solid=False)
        # Balconies
        for floor in range(1, n):
            for a in (-3.9, 3.9):
                if rng.uniform() < .82:
                    z = PLINTH + floor * FLOOR
                    s.box('concrete', (x + a, -depth / 2 - .55, z + .02), (2.8, 1.1, .16), solid=False)
                    s.box('panel_white' if rng.uniform() < .4 else 'concrete', (x + a, -depth / 2 - 1.06, z + .58), (2.8, .08, 1.0), solid=False)
        s.collide((x, 0, top / 2), (part, depth, top))
    return s


def viaduct(name, length, broken, ramp=False):
    """A road on pillars from x = 0 to x = length. broken: the ends (0, 1) where the deck hangs in pieces"""
    s, rng = Shape(name), np.random.default_rng(len(name))
    top, width = 9.0, 14.0
    s.box('concrete', (length / 2, 0, -.6), (length, width, 1.2))
    s.box('concrete', (length / 2, 0, -1.7), (length, 7, 1.0), solid=False, skip='t')
    for side in (-1, 1):
        s.box('concrete', (length / 2, side * (width / 2 - .2), .5), (length, .4, 1.0), skip='b')
        s.box('neon', (length / 2, side * (width / 2 + .03), .35), (length, .08, .18), solid=False)
    s.box('roof_snow', (length / 2, 0, .04), (length, width - 1, .08), solid=False, skip='b')
    count = max(2, round(length / 29))
    for k in range(count):
        x = length * (k + .5) / count
        for y in (-3.6, 3.6):
            s.box('concrete', (x, y, -(top + 6) / 2 - 1.2), (1.8, 1.8, top + 3.6), skip='tb')
        s.box('concrete', (x, 0, -2.4), (2.2, 11, 1.2), solid=False)
    for end in broken:
        x, way = (length, 1) if end else (0, -1)
        for k in range(12):
            y = -6.3 + k * 1.15
            size = rng.uniform(.6, 3.8)
            s.box('concrete', (x + way * size / 2, y, -.6 - rng.uniform(0, .25)), (size, 1.16, rng.uniform(.5, 1.1)), solid=False)
            s.box('rust', (x + way * (size + .7), y, -.7), (2.2, .07, .07), rng.uniform(-14, 14), rng.uniform(5, 35) * way, solid=False)
    if ramp:
        run = 42.0
        tilt = degrees(atan2(top, run))
        s.box('concrete', (length + run / 2, 0, -top / 2 - .6), (hypot(run, top) + .5, width, 1.2), 0, tilt)
        for side in (-1, 1):
            s.box('concrete', (length + run / 2, side * (width / 2 - .2), -top / 2 + .3), (hypot(run, top), .4, .9), 0, tilt)
        s.box('concrete', (length + run / 4, 0, -top / 2 - 3), (run / 2, width - 1, top - 1.6), solid=False, skip='b')
    return s


def rubble(name, count, spread, size, seed):
    s, rng = Shape(name), np.random.default_rng(seed)
    for _ in range(count):
        d, a = spread * rng.uniform() ** .6, rng.uniform(0, 2 * pi)
        b = np.array([rng.uniform(.4, 1), rng.uniform(.3, .8), rng.uniform(.15, .4)]) * size * rng.uniform(.4, 1)
        s.box('concrete', (d * cos(a), d * sin(a), b[2] * .3), b, rng.uniform(0, 180), rng.uniform(-28, 28), solid=b[0] > 1.2)
    for _ in range(count // 2):
        s.box('rust', (*rng.uniform(-spread, spread, 2) * .7, .5), (.08, .08, 2.6), rng.uniform(0, 360), rng.uniform(30, 80), solid=False)
    return s


def bridge():
    s = Shape('bridge')
    s.box('concrete', (0, 0, -.5), (74, 10, 1.0))
    s.box('road_top', (0, 0, .02), (74, 8.4, .05), solid=False, skip='b')
    for side in (-1, 1):
        s.box('steel', (0, side * 4.8, 1.1), (74, .12, .12), solid=False)
        s.box('neon', (0, side * 5.03, -.2), (74, .06, .14), solid=False)
        s.collide((0, side * 4.8, .6), (74, .2, 1.2))
        for x in range(-36, 37, 3):
            s.box('steel', (x, side * 4.8, .55), (.1, .1, 1.1), solid=False)
    for x in (-11, 11):
        s.box('concrete', (x, 0, -4), (1.8, 8, 6.2), skip='tb')
    return s


def bus_stop():
    s = Shape('bus_stop')
    s.box('concrete', (0, 0, -.35), (12, 7, 1.0))
    s.box('steel', (0, 2.2, 2.9), (7, 3.2, .16))
    s.box('roof_snow', (0, 2.2, 3.06), (6.9, 3.1, .18), solid=False, skip='b')
    s.box('panel_white', (0, 3.6, 1.4), (6.8, .1, 2.6))
    for x in (-3.3, 3.3):
        s.box('steel', (x, 2.2, 1.5), (.12, 2.8, 2.8))
    s.box('wood', (0, 3.0, .6), (4.5, .5, .1), solid=False)
    s.box('neon', (0, .62, 2.9), (7, .05, .1), solid=False)
    s.box('steel', (4.8, .2, 1.7), (.1, .1, 3.2), solid=False)
    s.box('neon', (4.8, .1, 3.0), (.7, .08, .7), solid=False)
    return s


def lamp_post():
    s = Shape('lamp_post')
    s.box('steel', (0, 0, 3), (.16, .16, 7))
    s.box('steel', (.9, 0, 6.5), (1.8, .1, .1), solid=False)
    s.box('lamp', (1.6, 0, 6.42), (.8, .22, .07), solid=False)
    return s


def bare_tree(k):
    """A winter tree: a trunk and three orders of branches, each a thin prism"""
    s, rng = Shape(f'tree_{k}'), np.random.default_rng(700 + k)
    bark = 'birch' if k == 2 else 'bark'

    def branch(base, way, length, radius, order):
        tip = base + way * length
        a = np.cross(way, (0, 0, 1) if abs(way[2]) < .9 else (1, 0, 0))
        a /= np.linalg.norm(a)
        b, sides = np.cross(way, a), 6 if order == 0 else 3
        ring = lambda p, r: [p + r * (a * cos(2 * pi * j / sides) + b * sin(2 * pi * j / sides)) for j in range(sides)]
        low, high = ring(base, radius), ring(tip, radius * (.35 if order else .12))
        for j in range(sides):
            i = (j + 1) % sides
            s.face(bark if order == 0 else 'bark', [low[j], low[i], high[i], high[j]])
        if order == 3:
            return
        for j in range((9, 4, 3)[order]):
            along = rng.uniform(.35, .98) if order == 0 else rng.uniform(.3, 1)
            turn = rng.uniform(0, 2 * pi)
            new = way * rng.uniform(.6, 1.1) + (a * cos(turn) + b * sin(turn)) * rng.uniform(.55, .95) + np.array([0, 0, .25])
            branch(base + way * length * along, new / np.linalg.norm(new), length * rng.uniform(.30, .48) * (1.25 - along * .5), radius * .42, order + 1)

    height = (7.5, 9.0, 8.5)[k]
    branch(np.array([0, 0, -.4]), np.array([.03, .02, 1.0]), height, .20, 0)
    s.collide((0, 0, 2), (.4, .4, 5))
    return s


def car(color):
    """An old sedan under the snow, 4.3 m long"""
    s = Shape(f'car_{color}')
    s.box(color, (0, 0, .62), (4.3, 1.7, .58), solid=False)
    s.box('glass', (-.15, 0, 1.12), (2.0, 1.5, .46), solid=False, skip='bt')
    s.box(color, (-.15, 0, 1.37), (1.9, 1.52, .06), solid=False)
    for x, z, length, width in ((-.15, 1.47, 1.85, 1.45), (1.5, .97, 1.2, 1.55), (-1.68, .97, .9, 1.55)):
        s.box('roof_snow', (x, 0, z), (length, width, .14), solid=False, skip='b')
    for x in (-1.35, 1.35):
        for y in (-.8, .8):
            s.box('steel', (x, y, .31), (.62, .2, .62), solid=False)
            s.box('steel', (x, y, .31), (.62, .19, .62), 0, 45, solid=False)
    s.collide((0, 0, .75), (4.3, 1.7, 1.5))
    return s


def playground():
    s = Shape('playground')
    for x in (-5.5, -2.5):    # Swings
        for y in (-1.1, 1.1):
            s.box('play_blue', (x, y / 2, 1.2), (.1, .1, 2.6), 90, 25 if y < 0 else -25, solid=False)
    s.box('play_blue', (-4, 0, 2.35), (3.2, .1, .1), solid=False)
    for x in (-4.7, -3.3):
        for a in (-.22, .22):
            s.box('steel', (x + a, 0, 1.45), (.03, .03, 1.8), solid=False)
        s.box('wood', (x, 0, .55), (.55, .25, .06), solid=False)
    s.collide((-4, 0, 1.2), (3.3, .5, 2.4))
    for x in (2.2, 3.6):    # A slide with a roof
        for y in (-.7, .7):
            s.box('play_yellow', (x, y, 1.4), (.12, .12, 3.4), solid=False)
    s.box('wood', (2.9, 0, 1.5), (1.5, 1.5, .1))
    s.box('play_blue', (2.9, -.4, 3.15), (1.7, 1.05, .08), 90, 0, solid=False)
    s.box('roof_snow', (2.9, 0, 3.22), (1.8, 1.7, .12), solid=False)
    s.box('steel', (4.9, 0, .8), (3.0, .7, .06), 0, 30)
    for k in range(5):
        s.box('play_yellow', (1.95 - (4 - k) * .12, 0, .25 + k * .28), (.08, .7, .06), solid=False)
    for a in range(4):    # A sandbox full of snow
        s.box('wood', (0 + 1.5 * cos(pi * a / 2), -5 + 1.5 * sin(pi * a / 2), .15), (.12, 3.1, .5), 90 * a, solid=False)
    s.box('roof_snow', (0, -5, .12), (2.9, 2.9, .4), solid=False, skip='b')
    return s


def bench():
    s = Shape('bench')
    s.box('wood', (0, 0, .48), (1.8, .45, .07), solid=False)
    s.box('wood', (0, .24, .85), (1.8, .06, .4), solid=False)
    s.box('roof_snow', (0, 0, .55), (1.7, .4, .08), solid=False, skip='b')
    for x in (-.7, .7):
        s.box('concrete', (x, .02, .2), (.12, .45, .6), solid=False)
    s.collide((0, .05, .4), (1.8, .5, .9))
    return s


def snowbank():
    """What the last snow plough pushed off the road, 9 m long"""
    s, rng = Shape('snowbank'), np.random.default_rng(61)
    points = np.zeros((13, 6, 3))
    for i in range(13):
        end = sin(pi * i / 12) ** .5
        top = end * rng.uniform(.45, .8)
        for j in range(6):
            points[i, j] = (-4.5 + .75 * i, (-1.1 + .44 * j) * (.5 + .5 * end) + rng.uniform(-.06, .06), -.15 + top * sin(pi * j / 5) ** 1.3)
    for i in range(12):
        for j in range(5):
            s.face('roof_snow', [points[i, j], points[i + 1, j], points[i + 1, j + 1], points[i, j + 1]])
    return s


def furnish_the_yards(level, on_ground, houses):
    """Trees, cars, benches, a playground and heaps of snow between the houses and along the street"""
    rng = np.random.default_rng(77)
    trees, cars, seat, heap = [bare_tree(k) for k in range(3)], [car('car_paint'), car('car_red')], bench(), snowbank()
    taken = [(*STOP, 9), (*at(250, 300), 11)]
    walls = [(*at(x + w / 2, y + h / 2), w / 2, h / 2) for x, y, w, h, _ in houses]
    ways = [line[::2] for line in (STREET, STORY)]

    def free(x, y, margin, from_way):
        return (all(abs(x - a) > w + margin or abs(y - b) > h + margin for a, b, w, h in walls)
                and all(np.hypot(line[:, 0] - x, line[:, 1] - y).min() > from_way for line in ways)
                and all(hypot(x - a, y - b) > r + margin / 2 for a, b, r in taken))

    place(level, playground(), on_ground(*at(250, 300)), 20)
    for k in range(4):
        x, y = at(250, 300) + 9.5 * np.array([cos(1.57 * k + .6), sin(1.57 * k + .6)])
        place(level, seat, on_ground(x, y), degrees(1.57 * k + .6) - 90, f'bench_{k + 1}')
    steps, side, count = np.cumsum(np.r_[0, np.hypot(*np.diff(STREET, axis=0).T)]), 1, 0
    for d in np.arange(8, steps[-1] - 45, 9.5):
        n = int(np.searchsorted(steps, d))
        way = STREET[n + 1] - STREET[n]
        way /= np.hypot(*way)
        across, angle = np.array([-way[1], way[0]]), degrees(atan2(way[1], way[0]))
        for side in (-1, 1):
            count += 1
            if rng.uniform() < .62 and np.hypot(*(STREET[n] + side * 6.6 * across - STOP)) > 13:
                place(level, heap, on_ground(*(STREET[n] + side * 6.3 * across)), angle + rng.uniform(-4, 4) + 180 * (side > 0), f'snowbank_{count}')
            p = STREET[n] + side * rng.uniform(10.5, 12.5) * across
            if free(*p, 3.5, 9.5):
                place(level, trees[int(rng.integers(3))], on_ground(*p), rng.uniform(0, 360), f'street_tree_{count}')
                taken.append((*p, 3))
    for k, (x, y, a) in enumerate(((165, 252, 88), (165, 262, 93), (165, 281, 90), (300, 252, 2), (314, 253, 178), (372, 262, 90), (372, 281, 86), (478, 250, 92),
                                   (545, 262, 4), (572, 262, 176))):
        p = at(x, y)
        if free(*p, 2.5, 7):
            place(level, cars[k % 2], on_ground(*p), a, f'car_{k + 1}')
            taken.append((*p, 4))
    done = 0
    for _ in range(900):
        p = at(rng.uniform(100, 660), rng.uniform(190, 420))
        if done < 60 and free(*p, 4, 9):
            done += 1
            place(level, trees[int(rng.integers(3))], on_ground(*p), rng.uniform(0, 360), f'yard_tree_{done}')
            taken.append((*p, 5))


def grass_patch(k):
    """Tall dry grass, about 7 m across. A blade is two triangles, seen from both sides"""
    s, rng = Shape(f'grass_{k}'), np.random.default_rng(800 + k)
    for _ in range(230):
        r, a = 3.6 * rng.uniform() ** .6, rng.uniform(0, 2 * pi)
        root, turn, h = np.array([r * cos(a), r * sin(a), -.05]), rng.uniform(0, pi), rng.uniform(.35, .95) * (1.15 - r / 6)
        side = np.array([cos(turn), sin(turn), 0]) * .028
        tip = root + np.array([rng.normal(.18, .12), rng.normal(.12, .12), 1.0]) * h
        color = 'straw' if rng.uniform() < .7 else 'straw_dark'
        s.face(color, [root - side, root + side, tip], light=(0, 0, 1))
        s.face(color, [root + side, root - side, tip], light=(0, 0, 1))
    return s


def reeds():
    s, rng = Shape('reeds'), np.random.default_rng(821)
    for _ in range(90):
        r, a = 2.6 * rng.uniform() ** .5, rng.uniform(0, 2 * pi)
        x, y, h = r * cos(a), .55 * r * sin(a), rng.uniform(1.3, 2.4)
        lean = rng.uniform(-9, 9)
        s.box('straw', (x, y, h / 2 - .1), (.025, .025, h), degrees(a), lean, solid=False, skip='bt')
        if rng.uniform() < .5:
            top = h * np.array([sin(radians(lean)) * cos(a), sin(radians(lean)) * sin(a), cos(radians(lean))]) * .5
            s.box('bark', (x + top[0], y + top[1], h / 2 - .1 + top[2]), (.06, .06, .22), degrees(a), lean, solid=False)
    return s


def boulder(k):
    s, rng = Shape(f'boulder_{k}'), np.random.default_rng(840 + k)
    size = np.array([(1.5, 1.1, .9), (2.4, 1.7, 1.5), (.8, .7, .5)][k])
    rows, n = [-.5, 0, .45, .8, 1.0], 9
    rings = [[np.array([size[0] * sqrt(1 - z * abs(z)) * cos(2 * pi * j / n) if z < 1 else 0, size[1] * sqrt(1 - z * abs(z)) * sin(2 * pi * j / n) if z < 1 else 0,
                        size[2] * z]) * (rng.uniform(.82, 1.12) if z < 1 else 1) for j in range(n)] for z in rows]
    for low, high in zip(rings, rings[1:]):
        for j in range(n):
            i = (j + 1) % n
            s.face('stone', [low[j], low[i], high[i]])
            if np.linalg.norm(high[i] - high[j]) > 1e-6:
                s.face('stone', [low[j], high[i], high[j]])
    s.collide((0, 0, size[2] * .3), (size[0] * 1.5, size[1] * 1.5, size[2] * 1.2))
    return s


def pylon():
    """A wooden pole of an old power line; its wires go 40 m along X"""
    s = Shape('pylon')
    s.box('wood', (0, 0, 3.8), (.24, .24, 8.6))
    s.box('wood', (0, 0, 7.3), (.12, 2.2, .14), solid=False)
    for y in (-.95, 0, .95):
        s.box('panel_white', (0, y, 7.46 + .5 * (y == 0)), (.1, .1, .18), solid=False)
        for k in range(8):    # The wires hang down between the poles
            u = [(k + j) / 8 for j in (0, 1)]
            (x0, z0), (x1, z1) = [(40 * a, 7.5 + .5 * (y == 0) - 4 * 1.1 * a * (1 - a)) for a in u]
            s.box('steel', ((x0 + x1) / 2, y, (z0 + z1) / 2), (hypot(x1 - x0, z1 - z0), .03, .03), 0, -degrees(atan2(z1 - z0, x1 - x0)), solid=False)
    return s


def garage_row():
    """Six garages of an old cooperative"""
    s = Shape('garages')
    s.box('concrete', (0, 0, 1.2), (21.6, 6, 2.9))
    s.box('roof_snow', (0, 0, 2.75), (21.8, 6.2, .24), solid=False, skip='b')
    for k in range(6):
        x = -9 + 3.6 * k
        s.box(('rust', 'container_blue', 'steel')[k * 5 % 3], (x, -3.03, 1.15), (2.7, .1, 2.3), solid=False)
        s.box('steel', (x, -3.1, 1.15), (.05, .06, 2.3), solid=False)
    return s


def furnish_the_land(level, on_ground):
    """Groves, bushes of dry grass, reeds, stones and a power line fill the ground between the places"""
    rng = np.random.default_rng(91)
    trees, stones, patches, reed = [bare_tree(k) for k in range(3)], [boulder(k) for k in range(3)], [grass_patch(k) for k in range(3)], reeds()
    ways = [line[::2] for line in (STREET, STORY, STEPPE_ROAD, POST_PATH)]
    from_way = lambda p: min(np.hypot(line[:, 0] - p[0], line[:, 1] - p[1]).min() for line in ways)
    from_river = lambda p: np.hypot(RIVER[:, 0] - p[0], RIVER[:, 1] - p[1]).min()
    places = [(*OUTPOST, 32), (*YURTS, 30), (*CIRCLE, 26), (*RIFT, 56), (*POST, 34), (*BREAK, 24), (*BRIDGE, 26)]
    in_place = lambda p, more=0: any(hypot(p[0] - x, p[1] - y) < r + more for x, y, r in places)
    under_viaduct = lambda p: abs(p[1] - at(0, 440)[1]) < 10
    snowy = lambda p: MASKS['snow'][int(np.clip(512 - round(p[1]), 0, SIZE - 1)), int(np.clip(round(p[0]) + 512, 0, SIZE - 1))] > .5
    inside = lambda p: max(abs(p[0]), abs(p[1])) < 495

    # Garages and the power line between the houses and the outpost
    row = garage_row()
    for k, (x, y, a) in enumerate(((250, 402, 180), (276, 402, 180), (250, 418, 0), (276, 418, 0), (640, 330, 90))):
        place(level, row, on_ground(*at(x, y)), a, f'garages_{k + 1}')
        places.append((*at(x, y), 13))
    pole, start, end = pylon(), at(110, 505), at(520, 625)
    way = (end - start) / hypot(*(end - start))
    for k in range(11):
        p = start + 40 * k * way
        if from_way(p) > 4 and not in_place(p):
            place(level, pole, on_ground(*p), degrees(atan2(way[1], way[0])), f'pylon_{k + 1}')

    groves = [at(*p) for p in ((180, 480), (300, 500), (420, 480), (430, 560), (330, 610), (190, 600), (110, 700), (250, 720), (400, 690), (660, 540), (740, 500), (800, 400),
                               (900, 330), (700, 330), (800, 250), (960, 260), (640, 600), (480, 640), (920, 620), (1010, 560), (430, 900), (180, 860), (780, 800), (1000, 800))]
    trees_done, taken = 0, []
    for g in groves:
        for _ in range(int(rng.integers(5, 10))):
            p = g + rng.normal(0, 13, 2)
            if inside(p) and from_way(p) > 6 and from_river(p) > 26 and not in_place(p) and not under_viaduct(p) and all(hypot(*(p - q)) > 4 for q in taken):
                trees_done += 1
                taken.append(p)
                place(level, trees[int(rng.integers(3))], on_ground(*p), rng.uniform(0, 360), f'grove_tree_{trees_done}')

    stone = 0
    for k in range(2000):
        p = np.array(rng.uniform(-490, 490, 2))
        if stone < 70 and p[1] < at(0, 450)[1] and 4.5 < from_way(p) < 70 and from_river(p) > 24 and not in_place(p, -8 if k % 3 == 0 else 0):
            stone += 1
            place(level, stones[int(rng.choice(3, p=(.4, .2, .4)))], on_ground(*p), rng.uniform(0, 360), f'boulder_{stone}')

    grass = 0
    for _ in range(6000):
        p = np.array(rng.uniform(-490, 490, 2))
        near = from_way(p)
        if grass < 260 and 4.6 < near < 75 and from_river(p) > 24 and not in_place(p, -10) and not under_viaduct(p) and p[1] < at(0, 370)[1]:
            if snowy(p) and rng.uniform() > .3 or near > 35 and rng.uniform() > .5:
                continue
            grass += 1
            place(level, patches[int(rng.integers(3))], on_ground(*p), rng.uniform(0, 360), f'grass_{grass}')

    for k in range(6, len(RIVER) - 6, 3):
        way = RIVER[k + 3] - RIVER[k - 3]
        way /= hypot(*way)
        for side in (-1, 1):
            p = RIVER[k] + side * rng.uniform(20.5, 23) * np.array([-way[1], way[0]])
            if rng.uniform() < .55 and inside(p) and from_way(p) > 6 and hypot(*(p - BRIDGE)) > 14:
                place(level, reed, on_ground(*p), degrees(atan2(way[1], way[0])) + rng.uniform(-15, 15), f'reeds_{k}_{side}')


def outpost():
    s, rng = Shape('outpost'), np.random.default_rng(5)
    for x, y, a, color, up in ((-22, 8, 90, 'container_blue', 0), (-22, -8, 90, 'container_red', 0), (-22, 0, 90, 'container_blue', 2.6), (4, 21, 8, 'container_red', 0),
                               (-10, 22, -4, 'container_blue', 0), (24, 14, 70, 'container_blue', 0), (22, -20, 40, 'container_red', 0)):
        s.box(color, (x, y, 1.3 + up), (12.2 if up == 0 else 6.1, 2.44, 2.6), a)
        s.box('roof_snow', (x, y, 2.66 + up), (12 if up == 0 else 6, 2.3, .14), a, solid=False, skip='b')
        if up == 0:
            for k in range(-5, 6):
                c = np.array([cos(radians(a)), sin(radians(a))]) * k * 1.1
                s.box('steel', (x + c[0], y + c[1], 1.3), (.08, 2.52, 2.4), a, solid=False)
    # The watchtower
    for x in (-1.7, 1.7):
        for y in (-1.7, 1.7):
            s.box('steel', (12 + x, -10 + y, 4), (.25, .25, 9))
    s.box('wood', (12, -10, 7.6), (4.6, 4.6, .2))
    s.box('steel', (12, -10, 10.4), (5.2, 5.2, .15), solid=False)
    s.box('roof_snow', (12, -10, 10.55), (5.1, 5.1, .16), solid=False, skip='b')
    for a in range(4):
        w = radians(90 * a)
        s.box('wood', (12 + 2.25 * cos(w), -10 + 2.25 * sin(w), 8.2), (.1, 4.6, 1.1), 90 * a, solid=False)
        s.box('steel', (12 + 2.2 * cos(w + pi / 4) * 1.41, -10 + 2.2 * sin(w + pi / 4) * 1.41, 9), (.15, .15, 2.8), solid=False)
    s.box('lamp', (12, -10, 10.2), (1, 1, .1), solid=False)
    for x, y, a in ((-6, -24, 0), (-1.5, -25, 10), (6, -24, -6), (28, 0, 88), (28, 5, 95), (-30, 18, 60), (-9, 29, 0), (9, 29, 5)):
        s.box('concrete', (x, y, .5), (3.6, .7, 1.2), a)
    for x, y in ((-3, 4), (-1.6, 4.6), (3, -4), (-12, -14), (-13, -12.6)):
        s.box('wood', (x, y, .6), (1.2, 1.2, 1.2), rng.uniform(0, 90))
    return s


def yurt():
    s = Shape('yurt')
    s.lathe('felt', [(-.5, 3.3), (1.7, 3.3), (2.6, 2.1), (3.15, .75)], 24)
    s.lathe('wood', [(3.1, .78), (3.32, .74), (3.42, .35)], 16)
    s.lathe('felt_red', [(1.42, 3.335), (1.66, 3.335)], 24)
    s.lathe('felt_red', [(.12, 3.325), (.3, 3.325)], 24)
    s.box('wood', (0, -3.25, .95), (1.2, .25, 1.9), solid=False)
    s.box('felt_red', (0, -3.4, .95), (.9, .05, 1.6), solid=False)
    for a in (0, 45, 90, 135):
        s.collide((0, 0, .8), (6.4, 2.6, 2.6), a)
    s.collide((0, 0, 2.5), (3.6, 3.6, 1.2), 22)
    return s


def stone_circle():
    s, rng = Shape('stone_circle'), np.random.default_rng(9)
    for k in range(12):
        a = 30 * k + 15
        r, h = 17 + rng.uniform(-.6, .6), rng.uniform(3.2, 5.4) * (.45 if k in (4, 9) else 1)
        s.box('stone', (r * cos(radians(a)), r * sin(radians(a)), h / 2 - .6), (1.0, rng.uniform(1.5, 2.2), h + 1.2), a, rng.uniform(-7, 7))
    s.lathe('stone', [(-.5, 4.2), (.25, 4.1), (.25, 3.2), (.6, 3.1)], 14)
    s.box('stone', (0, 0, 1.1), (2.2, 1.2, 1.4), 20)
    s.box('neon', (0, 0, 1.83), (1.3, .5, .05), 20, solid=False)
    s.collide((0, 0, .3), (5.6, 5.6, .6), 0)
    return s


def rift_crystals():
    s, rng = Shape('rift_crystals'), np.random.default_rng(12)
    for k in range(26):
        a = 2 * pi * (k + rng.uniform(-.3, .3)) / 26
        if abs((a + pi) % (2 * pi) - pi) < .42:
            continue
        r, h = rng.uniform(52, 62), rng.uniform(4, 13)
        base = (r * cos(a), r * sin(a), 1.0)
        s.crystal('rift_crystal' if k % 3 else 'stone', base, h * .14, h, h * .28, k)
        s.collide((base[0], base[1], h * .35), (h * .26, h * .26, h * .7 + 2))
    # The rift itself hangs over the arena
    s.crystal('rift_crystal', (0, 0, 17), 1.2, 9, 0, 99, 4)
    s.crystal('rift_crystal', (0, 0, 17), 1.2, -9, 0, 99, 4)
    return s


def archon_post():
    s = Shape('archon_post')
    for x, y, a, w in ((-14, 10, 0, 16), (12, 14, -25, 13), (0, -14, 5, 14)):
        s.box('panel_white', (x, y, 1.9), (w, 7, 4.2), a)
        s.box('steel', (x, y, 4.1), (w + .5, 7.5, .3), a, solid=False)
        s.box('steel', (x, y, .2), (w + .4, 7.4, .6), a, solid=False)
        s.box('neon', (x, y, 3.1), (w + .06, 7.06, .14), a, solid=False)
        c, d = cos(radians(a)), sin(radians(a))
        s.box('steel', (x + d * 3.52, y - c * 3.52, 1.4), (1.6, .12, 2.5), a, solid=False)
    s.box('steel', (2, 2, 9), (.5, .5, 18.5))
    for z, w in ((9, 3.4), (12.5, 2.6), (16, 1.8)):
        s.box('steel', (2, 2, z), (w, .14, .14), 30, solid=False)
        s.box('steel', (2, 2, z), (w, .14, .14), 120, solid=False)
    s.box('neon', (2, 2, 18.6), (.7, .7, .7), solid=False)
    for k in range(16):
        a = 2 * pi * k / 16
        if k not in (1, 2):
            s.box('steel', (31 * cos(a), 31 * sin(a), .9), (.18, 11.8, 2.2), degrees(a))
            s.box('neon', (31 * cos(a), 31 * sin(a), 2.05), (.2, 11.8, .06), degrees(a), solid=False)
    return s


def far_town():
    """What stands behind the northern edge of the world, only to look at"""
    s, rng = Shape('far_town'), np.random.default_rng(15)
    for x in range(-620, 640, 38):
        if abs(x + 330) < 50 or abs(x - 245) < 110:
            continue
        h = rng.uniform(30, 125)
        spot, size, a = np.array([x + rng.uniform(-9, 9), rng.uniform(0, 240)]), (rng.uniform(18, 32), rng.uniform(16, 26), h), rng.uniform(-8, 8)
        s.box('far_facade', (*spot, h / 2), size, a, solid=False, skip='bt', uv_scale=24)
        s.box('far_town', (*spot, h + .3), (size[0] + .8, size[1] + .8, .6), a, solid=False)
        s.box('far_town', (*spot, h + 2), (size[0] * .4, size[1] * .4, 4), a, solid=False, skip='b')
        if rng.uniform() < .4:    # A bright strip on the wall that looks at the zone
            front = spot + size[1] / 2 * np.array([sin(radians(a)), -cos(radians(a))])
            s.box('neon', (*front, h * .75), (1.2, .5, h * .4), a, solid=False)
    # A tower with a golden ball and a big tent: our own towers, only close in spirit to the real ones
    s.lathe('panel_white', [(0, 16), (30, 5), (70, 4), (92, 13), (100, 15)], 14, (-330, 40))
    s.lathe('gold', [(92, 4), (96, 9), (104, 12.5), (112, 9), (117, 0)], 18, (-330, 40))
    s.lathe('panel_white', [(0, 82), (14, 66), (45, 30), (85, 10), (125, 0)], 20, (245, 90))
    s.box('steel', (245, 90, 133), (1.2, 1.2, 18), solid=False)
    s.box('far_ground', (0, -560, -2.0), (9000, 9000, 1), solid=False, skip='bewns')
    return s


# ---------------------------------------------------------------- The level

TRANSFORM = '{27F1E1A1-8D9D-4C3B-BD3A-AFB9762449C0} TransformComponent'


def number(*key):
    """The same name gives the same id every time"""
    return int.from_bytes(hashlib.sha1('/'.join(map(str, key)).encode()).digest()[:8], 'big') >> 1


def asset(path, sub_id=None, product=None):
    h = bytearray(hashlib.sha1(path.lower().encode()).digest()[:16])
    h[8] = h[8] & 0xBF | 0x80
    h[6] = h[6] & 0x5F | 0x50
    guid = '{' + str(uuid.UUID(bytes=bytes(h))).upper() + '}'
    REFERENCES.append({'source': path, 'guid': guid, 'subId': sub_id or 0, 'product': (product or path).lower()})
    return {'assetId': {'guid': guid, **({'subId': sub_id} if sub_id else {})}, 'assetHint': (product or path).lower()}


REFERENCES = []
crc = lambda text: binascii.crc32(text.lower().encode())
image = lambda name: asset(f'{ZONE}/{name}', 1000, f'{ZONE}/{name}.streamingimage')
material_asset = lambda name: asset(f'{ZONE}/{name}.material', None, f'{ZONE}/{name}.azmaterial')
model = lambda name: asset(f'{ZONE}/{name}.glb', 0x10000000 | crc(name) & 0xFFFFFF, f'{ZONE}/{name}.glb.azmodel')
wrap = lambda template: ('GenericComponentWrapper', {'m_template': template})


class Level:
    def __init__(self):
        self.entities, self.children = {}, {}
        self.instances = {}

    def components(self, entity, parent, items, position=(0, 0, 0), rotation=(0, 0, 0)):
        transform = {'Parent Entity': parent}
        data = {**({'Translate': [round(float(v), 4) for v in position]} if any(position) else {}),
                **({'Rotate': [round(float(v), 4) for v in rotation]} if any(rotation) else {})}
        if data:
            transform['Transform Data'] = data
        items = [(TRANSFORM, transform)] + items + [(f'Editor{n}Component', {}) for n in
                                                    ('DisabledComposition', 'EntityIcon', 'EntitySort', 'Inspector', 'Lock', 'OnlyEntity',
                                                     'PendingComposition', 'Visibility')]
        result = {}
        for k, (kind, fields) in enumerate(items):
            n = number(entity, kind, k)
            result[f'Component_[{n}]'] = {'$type': kind, 'Id': n, **fields}
        return result

    def add(self, name, items=(), position=(0, 0, 0), rotation=(0, 0, 0), parent='Entity_[1146574390643]', key=None):
        entity = f'Entity_[{number("entity", key or name) >> 16}]'
        assert entity not in self.entities, name
        self.entities[entity] = {'Id': entity, 'Name': name, 'Components': self.components(entity, parent, list(items), position, rotation)}
        self.children.setdefault(parent, []).append(entity)
        return entity

    def save(self, path, root_items):
        root = 'Entity_[1146574390643]'
        for entity in self.entities.values():
            for c in entity['Components'].values():
                if c['$type'] == 'EditorEntitySortComponent' and entity['Id'] in self.children:
                    c['Child Entity Order'] = self.children[entity['Id']]
        container = self.components(root, '', root_items)
        for c in container.values():
            if c['$type'] == 'EditorEntitySortComponent':
                c['Child Entity Order'] = self.children[root]
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(json.dumps({'ContainerEntity': {'Id': root, 'Name': 'Level', 'Components': container}, 'Entities': self.entities,
                                    'Instances': self.instances}, indent=4) + '\n', newline='\n')


def quaternion(angle, tilt):
    a, b = radians(angle) / 2, radians(tilt) / 2
    # Around Z after around Y
    return [round(v, 6) for v in (-sin(a) * sin(b), cos(a) * sin(b), sin(a) * cos(b), cos(a) * cos(b))]


SAVED = set()


def place(level, shape, position, angle=0.0, key=None):
    if shape.name not in SAVED:
        SAVED.add(shape.name)
        shape.save()
    solids = []
    for center, size, turn, tilt in shape.colliders:
        config = {'Position': [round(float(v), 4) for v in center]}
        if turn or tilt:
            config['Rotation'] = quaternion(turn, tilt)
        config['MaterialSlots'] = {'Slots': [{'Name': 'Entire object'}]}
        solids.append(('EditorColliderComponent', {'ColliderConfiguration': config, 'ShapeConfiguration': {
            'ShapeType': 1, 'Box': {'Configuration': [round(float(v), 4) for v in size]}}, 'DebugDrawSettings': {'LocallyEnabled': False}}))
    if solids:
        solids.append(('EditorStaticRigidBodyComponent', {}))
    key = key or shape.name
    parent = level.add(key, solids, position, (0, 0, angle))
    for name in shape.meshes:
        level.add(name, [('AZ::Render::EditorMeshComponent', {'Controller': {'Configuration': {'ModelAsset': model(f'{shape.name}_{name}')}}}),
                         ('EditorMaterialComponent', {'Controller': {'Configuration': {'materials': {'{}': {'MaterialAsset': material_asset(name)}}}}})],
                  parent=parent, key=f'{key}/{name}')
    return parent


def make_level():
    level = Level()
    root = 'Entity_[1146574390643]'
    ground_id = f'Entity_[{number("entity", "Ground") >> 16}]'

    def gradient(name, file):
        return level.add(name, [
            ('EditorImageGradientComponent', {'Previewer': {'BoundsEntity': ''}, 'Configuration': {'StreamingImageAsset': image(file)}}),
            ('EditorGradientTransformComponent', {'Configuration': {'ShapeReference': '', 'Bounds': [1024.0, 1024.0, HEIGHT_RANGE]}}),
            ('EditorReferenceShapeComponent', {'Configuration': {'ShapeEntityId': ground_id}})], parent=ground_id)

    height = gradient('Height', 'zone1_height_gsi16.tif')
    masks = {name: gradient(f'Mask {name}', f'zone1_{name}_gsi8.png') for name in MASKS}
    tag = lambda name: {'SurfaceTagCrc': crc(f'zone_{name}')}
    assert level.add('Ground', [
        ('EditorAxisAlignedBoxShapeComponent', {'AxisAlignedBoxShape': {'Configuration': {'Dimensions': [1024.0, 1024.0, HEIGHT_RANGE]}}}),
        ('EditorTerrainLayerSpawnerComponent', {}),
        ('EditorTerrainHeightGradientListComponent', {'Configuration': {'GradientEntities': [height]}}),
        ('EditorTerrainSurfaceGradientListComponent', {'Configuration': {'Mappings': [{'Gradient Entity': e, 'Surface Tag': tag(n)} for n, e in masks.items()]}}),
        ('EditorTerrainMacroMaterialComponent', {'Configuration': {'MacroColor': image('zone1_macro_color.png')}}),
        ('EditorTerrainSurfaceMaterialsListComponent', {'Configuration': {
            'DefaultMaterial': {'Surface': {'SurfaceTagCrc': 0}, 'MaterialAsset': material_asset('grass')},
            'Mappings': [{'Surface': tag(n), 'MaterialAsset': material_asset(n)} for n in masks]}}),
        ('EditorTerrainPhysicsColliderComponent', {}),
        ('EditorHeightfieldColliderComponent', {})]) == ground_id

    # Light: a low winter sun in the south-east
    sky = level.add('Sky', [('AZ::Render::EditorImageBasedLightComponent', SKY_LIGHT)], (0, 0, -50))
    sun = f'Entity_[{number("entity", "Sun") >> 16}]'
    level.add('Sun', [
        ('AZ::Render::EditorDirectionalLightComponent', {'Controller': {'Configuration': {
            'Color': [1.0, .93, .82], 'Intensity': 1.6, 'CameraEntityId': '', 'ShadowFarClipDistance': 200.0, 'ShadowmapSize': 'Size2048', 'SplitRatio': .95,
            'ShadowFilterMethod': 1}}}),
        ('AZ::Render::EditorSkyAtmosphereComponent', {'Controller': {'Configuration': {
            'OriginMode': 1, 'SunColor': [1.0, .95, .86], 'SunLuminanceFactor': 1.5, 'SunLimbColor': [1.0, .6, .3], 'SunOrientation': sun,
            'SunRadiusFactor': 4.0, 'SunFalloffFactor': 18.0}}})], (0, 0, 0), (-27, 0, 38), parent=sky)

    # The player starts by the bus stop, on its solid floor, and looks at the town
    floor = height_at(*STOP) + .25
    spawn = [level.add(f'Spawn {k + 1}', [], (STOP[0] + 1.6 * k - 2.4, STOP[1] - 1.8, floor + .15), (0, 0, -90)) for k in range(4)]
    place(level, bus_stop(), (STOP[0], STOP[1], floor - .15))

    on_ground = lambda x, y, up=0.0: (x, y, height_at(x, y) + up)
    houses = [(120, 215, 70, 28, (9, 9, 9, 9, 9, 9)), (120, 262, 28, 70, (5, 5, 5, 5, 5, 5)), (215, 215, 80, 28, (9, 9, 9, 6, 4, 9)), (330, 215, 28, 70, (5, 5, 3, 5, 5, 5)),
              (385, 222, 76, 28, (9, 9, 9, 9, 7, 9)), (400, 300, 62, 28, (5, 2, 5, 5, 5)), (495, 215, 28, 66, (9, 9, 9, 9, 9)), (560, 225, 70, 28, (5, 5, 5, 3, 2, 5))]
    for k, (x, y, w, h, floors) in enumerate(houses):
        length = 12.0 * len(floors) if max(w, h) >= 12 * len(floors) else 12.0 * (max(w, h) // 12)
        c = at(x + w / 2, y + h / 2)
        place(level, house(f'house_{k + 1}', length, floors[:int(length // 12)], 400 + k), on_ground(*c), 0 if w > h else 90)
        if min(floors) < max(floors):
            low = int(np.argmin(floors[:int(length // 12)]))
            a = -length / 2 + 12 * (low + .5)
            spot = c + (np.array([a, -13]) if w > h else np.array([13, a]))
            place(level, rubble('rubble_house', 18, 6, 2.6, 21), on_ground(*spot), 40 * k, f'rubble_{k + 1}')

    furnish_the_yards(level, on_ground, houses)
    furnish_the_land(level, on_ground)

    top = 4.6 + 9
    place(level, viaduct('viaduct_west', 522, (1,)), (*at(88, 440), top))
    place(level, viaduct('viaduct_east', 110, (0,), True), (*at(690, 440), height_at(*at(842, 440)) + 9))
    place(level, rubble('rubble_break', 34, 17, 7.5, 22), on_ground(*BREAK))
    place(level, bridge(), (BRIDGE[0], BRIDGE[1], BRIDGE_TOP), degrees(BRIDGE_ANGLE))
    place(level, outpost(), on_ground(*OUTPOST))
    felt = yurt()
    for k in range(5):
        a = radians(72 * k + 20)
        x, y = YURTS[0] + 17 * cos(a), YURTS[1] + 17 * sin(a)
        place(level, felt, on_ground(x, y), degrees(a) - 90, f'yurt_{k + 1}')
    place(level, stone_circle(), on_ground(*CIRCLE))
    place(level, rift_crystals(), on_ground(*RIFT))
    place(level, archon_post(), on_ground(*POST))
    place(level, far_town(), (0, 600, 1.0))
    post = lamp_post()
    steps = np.cumsum(np.r_[0, np.hypot(*np.diff(STREET, axis=0).T)])
    for k, d in enumerate(np.arange(20, steps[-1] - 40, 32)):
        n = int(np.searchsorted(steps, d))
        way = STREET[n + 1] - STREET[n]
        way /= np.hypot(*way)
        side = 1 if k % 2 else -1
        p = STREET[n] + side * 7.4 * np.array([-way[1], way[0]])
        place(level, post, on_ground(*p), degrees(atan2(way[1], way[0])) - 90 * side, f'lamp_{k + 1}')

    # Nobody walks off the edge of the world
    for name, x, y, w, h in (('east', 509, 0, 2, 1024), ('west', -509, 0, 2, 1024), ('north', 0, 509, 1024, 2), ('south', 0, -509, 1024, 2)):
        level.add(f'World edge {name}', [
            ('EditorColliderComponent', {'ColliderConfiguration': {'MaterialSlots': {'Slots': [{'Name': 'Entire object'}]}}, 'ShapeConfiguration': {
                'ShapeType': 1, 'Box': {'Configuration': [float(w), float(h), 200.0]}}, 'DebugDrawSettings': {'LocallyEnabled': False}}),
            ('EditorStaticRigidBodyComponent', {})], (x, y, 50))

    level.instances['Instance_[244590891542927]'] = {'Source': 'Prefabs/Player_Camera.prefab', 'Patches': [
        {'op': 'replace', 'path': '/ContainerEntity/Components/Component_[17846312542567411904]/Parent Entity', 'value': f'../{root}'},
        *({'op': 'replace', 'path': f'/ContainerEntity/Components/Component_[17846312542567411904]/Transform Data/Translate/{k}', 'value': float(v)}
          for k, v in enumerate((STOP[0], STOP[1] - 6, floor + 3))),
        # The angle of the sample's own level, and far enough to see the towers beyond the edge
        *({'op': 'add', 'path': f'/Entities/Entity_[49600613090343]/Components/Component_[7092071161962745685]/Controller/Configuration/{name}', 'value': v}
          for name, v in (('Field of View', 55.0), ('Far Clip Plane Distance', 4096.0)))]}
    level.save(GAME / 'Levels' / LEVEL / f'{LEVEL}.prefab', [
        ('EditorPrefabComponent', {}),
        ('EditorTerrainWorldComponent', {'Configuration': {'MinHeight': -64.0, 'MaxHeight': 256.0}}),
        ('EditorTerrainWorldRendererComponent', {}),
        wrap({'$type': 'Multiplayer::SimplePlayerSpawnerComponent', 'PlayerSpawnable': {'Spawnable': {
            'assetId': {'guid': '{13BAFCBF-6669-5E4E-B3B0-8610349B2C01}', 'subId': 738868766}, 'assetHint': 'prefabs/player.network.spawnable'}}, 'SpawnPoints': spawn})])


def sky_image(guid, sub_id, name):
    return {'assetId': {'guid': guid, 'subId': sub_id}, 'assetHint': f'cubemapcaptures/{name}.dds.streamingimage'}


# The same sky light as in the sample's SkyDay.prefab
SKY_IMAGES = {'diffuseImageAsset': sky_image('{45BD8F02-294E-556E-B908-904CF311674C}', 3000, 'sky__174d5ace-48f1-43b4-aa31-2df505406223__ibldiffusecm'),
              'specularImageAsset': sky_image('{3555993A-D588-59A6-8EEF-C068FE74EC30}', 2000, 'sky__fa829e8c-be90-45e1-a213-f6968fcdd599__iblspecularcm256')}
SKY_LIGHT = {'Controller': {'Configuration': SKY_IMAGES}, **SKY_IMAGES}


def check_way():
    """The story path must be walkable: no step steeper than the hero can climb"""
    for name, line in (('story', STORY), ('post', POST_PATH), ('street', STREET), ('steppe road', STEPPE_ROAD)):
        steps = np.cumsum(np.r_[0, np.hypot(*np.diff(line, axis=0).T)])
        spots = np.stack([np.interp(np.arange(0, steps[-1], 3), steps, line[:, k]) for k in (0, 1)], 1)
        heights = np.array([height_at(*p) for p in spots])
        slope = np.degrees(np.arctan(np.abs(np.diff(heights)) / 3))
        print(f'{name}: {steps[-1]:.0f} m, heights {heights.min():.1f}..{heights.max():.1f} m, steepest {slope.max():.0f} degrees')


HEIGHT = make_height()
MASKS = make_masks()
if __name__ == '__main__':
    check_way()
    Image.fromarray(np.round((HEIGHT + 32) / HEIGHT_RANGE * 65535).astype(np.uint16)).save(OUT / 'zone1_height_gsi16.tif')
    for name, mask in MASKS.items():
        Image.fromarray((np.clip(mask, 0, 1) * 255 + .5).astype(np.uint8)).save(OUT / f'zone1_{name}_gsi8.png', optimize=True)
    make_macro_color()
    make_ground()
    make_facade()
    make_building_materials()
    make_far_facade()
    write_material('road_top', {'roughness.factor': 0.85, 'uv.tileU': 1 / 6, 'uv.tileV': 1 / 6}, {'baseColor': 'road_basecolor.png', 'normal': 'road_normal.png'})
    make_level()
    unique = sorted({json.dumps(r) for r in REFERENCES})
    (OUT / 'references.json').write_text('[\n' + ',\n'.join(unique) + '\n]\n', newline='\n')
    print(len(list(OUT.iterdir())), 'files,', round(sum(f.stat().st_size for f in OUT.iterdir()) / 1e6, 1), 'MB,', len(unique), 'assets in the level')
    if len(sys.argv) > 2:
        light = np.gradient(HEIGHT)
        shade = np.clip(0.75 + 0.5 * light[1] + 0.5 * light[0], .3, 1.3)
        rgb = np.asarray(Image.open(OUT / 'zone1_macro_color.png').resize((SIZE, SIZE)), float) * shade[..., None]
        Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8)).save(sys.argv[2])
