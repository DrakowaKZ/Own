"""Builds the first zone, the outskirts of Astana and the steppe: relief, ground textures, simple buildings and the level.
Run: python make_zone1.py <game folder> [preview.png]
The world is 1024 x 1024 m, X to the east, Y to the north, the origin is in the middle. The plan of the zone is a map with
1 pixel for 1 m; at() turns a point of that map into a point of the world. All the randomness is seeded: the same script
always gives the same files."""
import binascii, hashlib, json, struct, sys, uuid
from math import atan2, ceil, cos, degrees, hypot, pi, radians, sin, sqrt
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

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
# The streets of the quarter: driveways to the entrances, and the closed way out of the town
LANES = [np.concatenate([at(*a) + (at(*b) - at(*a)) * np.linspace(0, 1, max(2, int(hypot(b[0] - a[0], b[1] - a[1]) / 2)), endpoint=False)[:, None]
                         for a, b in zip(line, line[1:])] + [at(*line[-1])[None]]) for line in (
    ((222, 361), (222, 330), (214, 308), (196, 292), (176, 284), (166, 270), (165, 255), (175, 250), (300, 250), (314, 254), (319, 266), (319, 372)),
    ((372, 372), (372, 268), (376, 258), (386, 254), (466, 254), (477, 259), (480, 270), (480, 398)),
    ((480, 332), (524, 332), (533, 327), (536, 316), (536, 270), (540, 262), (550, 258), (630, 258)),
    ((236, 362), (212, 357), (190, 356), (150, 362), (96, 366)))]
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

    for line, half in (*((line, 7 if k == 3 else 5) for k, line in enumerate(LANES)), (STREET, 7.5), (STEPPE_ROAD, 4), (POST_PATH, 2.5), (STORY, 2.5)):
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
    for line in LANES:
        street = np.maximum(street, 1 - smooth(2.8, 3.8, distance(line) + 0.8 * fbm(6, 95, 2)))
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


def make_facade(name='facade', wall=(.66, .64, .60), band=None, seed=307):
    """4 windows by 4 floors, 12 x 12 m of a panel house. band: the color of the wall between the floors"""
    n = 1024
    t = dict(size=n, extent=n, tile=True)
    dirt = fbm(300, 301, 5, **t)
    rgb = np.array(wall) * (1 + 0.09 * dirt + 0.03 * noise(2, 303, **t))[..., None]
    height, rough, glow = np.full((n, n), 1.0), np.full((n, n), 0.9), np.zeros((n, n, 3))
    rng = np.random.default_rng(seed)
    cell = n // 4
    for row in range(4):
        for col in range(4):
            x, y = col * cell, row * cell
            rgb[y:y + cell, x:x + cell] *= rng.uniform(.93, 1.05)
            for s in (slice(y, y + 5), slice(y + cell - 5, y + cell)):
                height[s, x:x + cell], rgb[s, x:x + cell] = 0.6, (.33, .32, .31)
            for s in (slice(x, x + 5), slice(x + cell - 5, x + cell)):
                height[y:y + cell, s], rgb[y:y + cell, s] = 0.6, (.33, .32, .31)
            if band:
                rgb[y + cell - 72:y + cell - 6, x:x + cell] = np.array(band) * (1 + .12 * rng.uniform(-1, 1, (66, cell, 1)))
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
    save_rgb(f'{name}_basecolor.png', rgb)
    save_rgb(f'{name}_normal.png', normal_map(blur(height, 1.2), 2.2))
    save_rgb(f'{name}_roughness.png', np.repeat(rough[..., None], 3, 2))
    save_rgb(f'{name}_emissive.png', glow)
    write_material(name, {'emissive.enable': True, 'emissive.intensity': 1.5, 'emissive.color': [1.0, 1.0, 1.0, 1.0], 'roughness.lowerBound': 0.0,
                              'roughness.upperBound': 1.0},
                   {'baseColor': f'{name}_basecolor.png', 'normal': f'{name}_normal.png', 'roughness': f'{name}_roughness.png',
                    'emissive': f'{name}_emissive.png'})


# One row of the texture for each sign: the text, its color and the color of the plate
SIGNS = [('АЗЫҚ-ТҮЛІК', (1, 1, 1), (.75, .10, .08)), ('ДӘРІХАНА', (1, 1, 1), (.04, .48, .22)), ('ДҮКЕН 24', (.12, .10, .05), (1.0, .70, .10)),
         ('ТОЙХАНА', (1.0, .84, .45), (.32, .05, .16)), ('АСТАНА', (1, 1, 1), (.05, .22, .50)), ('ЖОЛ ЖАБЫҚ', (.1, .1, .1), (1.0, .62, .06)),
         ('АРХОНТ', (.55, .97, 1.0), (.03, .07, .10)), ('КӨК БӨРІ', (1.0, .84, .45), (.05, .30, .48))]


def make_signs():
    font = next(f for f in ('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', 'C:/Windows/Fonts/arialbd.ttf') if Path(f).exists())
    sheet = Image.new('RGB', (1024, 1024))
    draw = ImageDraw.Draw(sheet)
    color = lambda c: tuple(int(255 * v) for v in c)
    for k, (text, front, back) in enumerate(SIGNS):
        draw.rectangle((0, 128 * k, 1024, 128 * k + 127), color(back))
        draw.rectangle((8, 128 * k + 8, 1015, 128 * k + 119), outline=color(front), width=4)
        draw.text((512, 128 * k + 63), text, color(front), ImageFont.truetype(font, 84), 'mm')
    sheet.save(OUT / 'signs_basecolor.png', optimize=True)
    write_material('signs', {'roughness.factor': 0.5, 'emissive.enable': True, 'emissive.intensity': 0.6, 'emissive.color': [1.0, 1.0, 1.0, 1.0]},
                   {'baseColor': 'signs_basecolor.png', 'emissive': 'signs_basecolor.png'})


def make_mosaic():
    """Smalt on the blind end of a house, 9 x 12 m: a sun over the steppe and ram's horns, an old ornament"""
    w, h = 768, 1024
    sheet = Image.new('RGB', (w, h), (28, 112, 142))
    draw = ImageDraw.Draw(sheet)
    gold, cream, red = (222, 164, 56), (232, 222, 196), (164, 52, 38)
    for k in range(24):
        a = 2 * pi * k / 24
        draw.polygon([(384 + 125 * cos(a - .08), 330 + 125 * sin(a - .08)), (384 + (215 if k % 2 else 180) * cos(a), 330 + (215 if k % 2 else 180) * sin(a)),
                      (384 + 125 * cos(a + .08), 330 + 125 * sin(a + .08))], gold)
    draw.ellipse((274, 220, 494, 440), gold)
    draw.ellipse((300, 246, 468, 414), red)
    for y, c in ((600, (70, 142, 120)), (640, (196, 156, 84)), (690, (160, 112, 58))):
        draw.polygon([(0, h), (0, y), *((x, y + 22 * sin(x / 95 + y)) for x in range(0, w + 1, 16)), (w, h)], c)

    def horns(x, y, size, color):
        for side in (-1, 1):
            u = np.linspace(0, 1, 60)
            a, d = pi + 6.0 * u, .95 * size * (1 - .62 * u)
            line = [(x, y + size * 1.6)] + [(x + side * (size * .95 + r * cos(b)), y + r * sin(b)) for b, r in zip(a, d)]
            draw.line(line, color, max(4, int(size * .24)), 'curve')

    horns(384, 800, 92, cream)
    for x in range(48, w, 96):
        horns(x, 42, 21, cream)
        horns(x, 962, 21, cream)
    for box in ((0, 0, w - 1, h - 1), (0, 90, w - 1, 98), (0, 930, w - 1, 938)):
        draw.rectangle(box, outline=gold, width=8)
    rgb, rng = np.asarray(sheet, float) / 255, np.random.default_rng(353)
    tiles = rgb[4::8, 4::8] * (1 + .16 * rng.uniform(-1, 1, (h // 8, w // 8, 1)))    # Each tile has its own shade
    tiles[(fbm(40, 359, 3, size=128, extent=128)[:, :96] > .95)] = (.47, .46, .44)    # Some fell off
    rgb = np.repeat(np.repeat(tiles, 8, 0), 8, 1)
    rgb[::8], rgb[:, ::8] = rgb[::8] * .6, rgb[:, ::8] * .6
    save_rgb('mosaic_basecolor.png', rgb)
    write_material('mosaic', {'roughness.factor': 0.4}, {'baseColor': 'mosaic_basecolor.png'})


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
            ('wall_green', [.30, .42, .33], 0.0, 0.9), ('wall_rose', [.56, .38, .33], 0.0, 0.9), ('paint', [.80, .80, .76], 0.0, 0.8), ('bus_green', [.10, .42, .20], 0.2, 0.5),
            ('canvas', [.24, .28, .19], 0.0, 1.0), ('banner', [.30, .03, .05], 0.0, 0.9), ('crack_edge', [.05, .02, .09], 0.0, 1.0), ('sand', [.52, .45, .32], 0.0, 1.0), ('warning', [.85, .33, .05], 0.0, 0.6),
            ('play_yellow', [.75, .48, .06], 0.0, 0.6), ('play_blue', [.07, .25, .50], 0.0, 0.6),
            ('far_town', [.34, .40, .50], 0.0, 1.0), ('far_ground', [.62, .62, .58], 0.0, 1.0)):
        write_material(name, {'baseColor.color': [*color, 1.0], 'metallic.factor': metal, 'roughness.factor': rough}, {})
    for name, color, power in (('neon', [.10, .85, 1.0], 2.5), ('crack', [.50, .14, 1.0], 4.2), ('lamp', [1.0, .50, .17], 4.0), ('fire', [1.0, .36, .06], 5.0)):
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

    def sign(self, material, center, width, height, angle=0.0, area=(0, 0, 1, 1)):
        """A picture that looks to the south, or to the east with angle 90. area: left, top, right, bottom of the texture"""
        side, (u0, v0, u1, v1) = np.array([cos(radians(angle)), sin(radians(angle)), 0]) * width / 2, area
        up = np.array([0, 0, height / 2])
        self.face(material, [center - side - up, center + side - up, center + side + up, center - side + up], [(u0, v1), (u1, v1), (u1, v0), (u0, v0)])

    def text(self, number, center, width, height, angle=0.0):
        self.sign('signs', center, width, height, angle, (0, number / 8, 1, (number + 1) / 8))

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
            glow = material == 'rift_crystal'    # Its picture covers one facet from the ground to the tip
            self.face(material, [low[k], low[j], mid[j], mid[k]], [(0, 1), (1, 1), (.86, .36), (.14, .36)] if glow else None)
            self.face(material, [mid[k], mid[j], tip], [(.14, .36), (.86, .36), (.5, 0)] if glow else None)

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


def house(name, length, floors, seed, facade='facade', mosaic=False):
    """A panel house along X, made of 12 m sections. floors: one number for each section; ruined ones are lower than their neighbours."""
    s, rng = Shape(name), np.random.default_rng(seed)
    depth, part, highest = 13.2, length / len(floors), max(floors)
    s.box('concrete', (0, 0, PLINTH / 2 - 1.5), (length + .3, depth + .3, PLINTH + 3), skip='b')
    for k, n in enumerate(floors):
        x, top = -length / 2 + part * (k + .5), PLINTH + n * FLOOR
        open_floors = min(2, n - 1) if n < highest else 0
        whole = top - open_floors * FLOOR
        s.box(facade, (x, 0, (PLINTH + whole) / 2), (part, depth, whole - PLINTH), skip='bt', uv_scale=12)
        for floor in range(open_floors):    # The front fell off, and one looks into the rooms
            z, back = whole + floor * FLOOR, 5.2 if floor else 6.6
            s.box('concrete', (x, (depth - back) / 2 - 1.2, z + .05), (part, back + 2.4, .22), solid=False)
            s.box(facade, (x, depth / 2 - .15, z + FLOOR / 2), (part, .3, FLOOR), skip='bt', uv_scale=12)
            s.box('wall_green', (x, depth / 2 - .34, z + FLOOR / 2), (part, .08, FLOOR - .1), solid=False)
            for k2, a in enumerate((-part / 2 + .1, -part / 6, part / 6, part / 2 - .1)):
                deep = back * (1 if k2 % 3 == 0 else rng.uniform(.6, 1))
                s.box('wall_rose' if (k2 + floor) % 2 else 'wall_green', (x + a, depth / 2 - deep / 2, z + FLOOR / 2), (.16, deep, FLOOR), solid=False)
            for a in (-4, 0, 4):    # What was left behind
                s.box('wood', (x + a + rng.uniform(-.8, .8), depth / 2 - 1.1, z + .7), (rng.uniform(.8, 1.9), .7, rng.uniform(.6, 1.9)), solid=False)
                s.box('felt_red', (x + a + rng.uniform(-1, 1), depth / 2 - 3.0, z + .19), (1.6, 2.2, .05), rng.uniform(-9, 9), solid=False)
            for a in np.arange(-part / 2 + .5, part / 2, .9):
                size = rng.uniform(.2, 1.7)
                s.box('concrete', (x + a, (depth - back) / 2 - 1.2 - back / 2 - 1.2 - size / 2, z + .05), (.9, size, .2), solid=False)
        if n == highest:
            s.box('concrete', (x, 0, top + .1), (part, depth + .5, .3), solid=False)
            s.box('roof_snow', (x, 0, top + .36), (part, depth + .1, .25), solid=False, skip='b')
            s.box('concrete', (x, 0, top + 1.2), (4, 5, 2), solid=False, skip='b')
        else:    # The upper floors are gone: slabs, pieces of walls and bent steel
            for _ in range(9 if open_floors == 0 else 0):
                a, b = rng.uniform(-part / 2 + 1, part / 2 - 1), rng.choice([-1, 1]) * (depth / 2 - .2)
                h = rng.uniform(.6, 3.4)
                s.box('concrete', (x + a, b, top + h / 2), (rng.uniform(.8, 2.4), .35, h), solid=False, skip='b')
            if open_floors == 0:
                s.box('concrete', (x, 0, top + .1), (part, depth, .3), solid=False)
            for _ in range(5 if open_floors == 0 else 0):
                s.box('concrete', (x + rng.uniform(-part / 3, part / 3), rng.uniform(-4, 4), top + .5), (*rng.uniform(1, 4, 2), .3), rng.uniform(0, 90),
                      rng.uniform(-25, 25), solid=False)
            for _ in range(7):
                s.box('rust', (x + rng.uniform(-part / 2, part / 2), rng.uniform(-1.5, 1.5), whole + .9), (.07, .07, 2.2), rng.uniform(0, 360), rng.uniform(-40, 40),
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
        for floor in range(1, n - open_floors):
            for a in (-3.9, 3.9):
                if rng.uniform() < .82:
                    z = PLINTH + floor * FLOOR
                    s.box('concrete', (x + a, -depth / 2 - .55, z + .02), (2.8, 1.1, .16), solid=False)
                    s.box('panel_white' if rng.uniform() < .4 else 'concrete', (x + a, -depth / 2 - 1.06, z + .58), (2.8, .08, 1.0), solid=False)
                    if rng.uniform() < .3:    # Glazed by its owner
                        s.box('glass', (x + a, -depth / 2 - .55, z + 1.75), (2.7, 1.02, 1.3), solid=False, skip='bt')
                        s.box('panel_white', (x + a, -depth / 2 - .55, z + 2.44), (2.85, 1.15, .08), solid=False)
        s.box('lamp', (x, -depth / 2 - 1.2, PLINTH + 2.54), (.5, .25, .06), solid=False)
        for a in rng.uniform(-part / 2 + 1, part / 2 - 1, 3 if n - open_floors > 1 else 0):    # Air conditioners
            s.box('panel_white', (x + a, -depth / 2 - .2, PLINTH + (int(rng.integers(1, max(2, n - open_floors))) + .15) * FLOOR), (.85, .36, .6), solid=False)
        if n == highest:
            for a in (-4.2, 4.4):
                s.box('steel', (x + a, 2, top + 1.4), (.05, .05, 2.4), solid=False)
                for b in (.2, .6, 1.0):
                    s.box('steel', (x + a, 2, top + 1.5 + b), (1.1 - b * .5, .04, .04), 30, solid=False)
        s.collide((x, 0, whole / 2), (part, depth, whole))
    for end, n in ((-1, floors[0]), (1, floors[-1])):
        if mosaic and n == highest:
            s.box('concrete', (end * (length / 2 + .04), 0, PLINTH + n * FLOOR / 2), (.08, depth, n * FLOOR), solid=False)
            s.sign('mosaic', (end * (length / 2 + .10), 0, PLINTH + n * FLOOR / 2), 9, 12, 90 * end)
    return s


def surface(x, y):
    """The height of the ground between the points of the height map"""
    a, b = np.clip(x + 512, 0, SIZE - 1.01), np.clip(512 - y, 0, SIZE - 1.01)
    i, j = int(a), int(b)
    u, v = a - i, b - j
    return float((HEIGHT[j, i] * (1 - u) + HEIGHT[j, i + 1] * u) * (1 - v) + (HEIGHT[j + 1, i] * (1 - u) + HEIGHT[j + 1, i + 1] * u) * v)


def road(name, line, half, others=(), walk=0.0, marks=True):
    """Asphalt that follows the ground, in the coordinates of the world. walk: the width of the pavements"""
    s, rng = Shape(name), np.random.default_rng(len(line))
    steps = np.cumsum(np.r_[0, np.hypot(*np.diff(line, axis=0).T)])
    spots = np.stack([np.interp(np.linspace(0, steps[-1], int(steps[-1] / 3) + 1), steps, line[:, k]) for k in (0, 1)], 1)
    ways = np.gradient(spots, axis=0)
    ways /= np.hypot(*ways.T)[:, None]
    across = np.stack([-ways[:, 1], ways[:, 0]], 1)
    height = np.array([max(surface(*(p + a * k)) for k in np.linspace(-half - walk, half + walk, 7)) for p, a in zip(spots, across)]) + .05

    def strip(material, k, a, b, up, up2=None):
        at_side = lambda n, d, z: (*(spots[n] + across[n] * d), height[n] + z)
        z = up if up2 is None else up2
        s.face(material, [at_side(k, a, up), at_side(k + 1, a, up), at_side(k + 1, b, z), at_side(k, b, z)])

    for k in range(len(spots) - 1):
        middle = (spots[k] + spots[k + 1]) / 2
        crossing = any(np.hypot(*(o - middle).T).min() < half + walk + 4.5 for o in others)
        strip('road_top', k, -half, 0, 0)
        strip('road_top', k, 0, half, 0)
        if marks and k % 3 and not crossing:
            strip('paint', k, -.08, .08, .015)
        for side in (-1, 1):
            low, high = sorted((side * half, side * (half + .22)))
            outer = half + .22
            if not crossing:
                strip('concrete', k, low, high, .14)
                strip('concrete', k, *((half, half, 0, .14) if side > 0 else (-half, -half, .14, 0)))
                if walk:
                    strip('road_top', k, *sorted((side * outer, side * (outer + walk))), .13)
                    outer += walk
            # Snow lies against the edge, so that nobody sees under the road
            edge = 0 if crossing else .14
            strip('roof_snow', k, *((outer, outer + 1.0, edge, -.35) if side > 0 else (-outer - 1.0, -outer, -.35, edge)))
        if k % 2 == 0:
            n = min(k + 2, len(spots) - 1)
            run, angle = hypot(*(spots[n] - spots[k])), degrees(atan2(*(spots[n] - spots[k])[::-1]))
            tilt = -degrees(atan2(height[n] - height[k], run))
            center = (*((spots[n] + spots[k]) / 2), (height[n] + height[k]) / 2)
            s.collide((*center[:2], center[2] - .25), (run + .3, 2 * half + .6, .5), angle, tilt)
            if walk and not crossing:
                for side in (-1, 1):
                    p = np.array(center[:2]) + across[k] * side * (half + .11 + walk / 2)
                    s.collide((*p, center[2] - .12), (run + .1, walk + .22, .5), angle, tilt)
    return s


def shop(name, length, sign, wall='panel_white'):
    """One floor with a glass front"""
    s, depth = Shape(name), 10.0
    s.box('concrete', (0, 0, -.3), (length + 1, depth + 1, 1.0), solid=False)
    s.box(wall, (0, .2, 2.3), (length, depth - .4, 4.2), solid=False)
    s.box('concrete', (0, 0, 4.5), (length + .5, depth + .5, .3), solid=False)
    s.box('roof_snow', (0, 0, 4.72), (length + .3, depth + .3, .2), solid=False, skip='b')
    count = int(length // 3)
    for k in range(count):
        x = (k - (count - 1) / 2) * length / count
        door = k == count // 2
        s.box('glass' if k % 4 != 3 else 'wood', (x, -depth / 2 + .12, 1.75), (length / count - .25, .12, 2.7), solid=False)
        s.box('steel', (x + length / count / 2, -depth / 2 + .08, 1.75), (.14, .2, 2.9), solid=False)
        if door:
            for a in (-.75, 0, .75):
                s.box('steel', (x + a, -depth / 2 + .02, 1.5), (.08, .1, 2.2), solid=False)
    s.box('steel', (0, -depth / 2 - .6, 3.25), (length, 1.6, .12), solid=False)
    s.box('roof_snow', (0, -depth / 2 - .6, 3.36), (length - .1, 1.5, .12), solid=False, skip='b')
    s.box('steel', (0, -depth / 2 - .1, 3.98), (8.2, .22, 1.1), solid=False)
    s.text(sign, (0, -depth / 2 - .23, 3.98), 8, 1.0)
    for x in (-length / 3, length / 4):
        s.box('panel_white', (x, 1, 5.2), (1.6, 1.1, .9), solid=False)
    s.collide((0, 0, 2.2), (length, depth, 5))
    return s


def kiosk(k):
    s = Shape(f'kiosk_{k}')
    s.box(('container_blue', 'wood')[k], (0, 0, 1.3), (3.2, 2.4, 2.8), solid=False)
    s.box('glass', (0, -1.2, 1.7), (2.6, .08, 1.1), solid=False)
    s.box('steel', (0, -1.45, 1.1), (2.8, .5, .06), solid=False)
    s.box('steel', (0, -.3, 2.75), (3.7, 3.3, .12), solid=False)
    s.box('roof_snow', (0, -.3, 2.87), (3.6, 3.2, .14), solid=False, skip='b')
    s.text((2, 0)[k], (0, -1.98, 2.55), 3.4, .42)
    s.collide((0, 0, 1.4), (3.2, 2.4, 3))
    return s


def bus():
    """A town bus that never reached its last stop, 11 m long"""
    s = Shape('bus')
    s.box('bus_green', (0, 0, .95), (11, 2.5, 1.1), solid=False)
    s.box('glass', (0, 0, 2.0), (10.9, 2.42, 1.05), solid=False, skip='bt')
    s.box('panel_white', (0, 0, 2.72), (11, 2.5, .42), solid=False)
    s.box('roof_snow', (0, 0, 3.0), (10.7, 2.3, .16), solid=False, skip='b')
    for x in np.arange(-5.4, 5.5, 1.35):
        s.box('panel_white', (x, 0, 2.0), (.12, 2.52, 1.1), solid=False)
    for x in (-3.4, .6, 4.4):
        s.box('steel', (x, -1.24, 1.5), (1.2, .08, 2.1), solid=False)
    for x in (-3.4, 3.2):
        for y in (-1.12, 1.12):
            for a in (0, 45):
                s.box('steel', (x, y, .48), (.95, .3, .95), 0, a, solid=False)
    s.text(4, (5.53, 0, 2.72), 2.2, .32, 90)
    s.collide((0, 0, 1.6), (11, 2.5, 3.1))
    return s


def truck():
    s = Shape('truck')
    s.box('steel', (0, 0, .85), (7.4, 1.1, .3), solid=False)
    s.box('canvas', (-1.1, 0, 2.0), (5, 2.4, 1.9), solid=False)
    s.box('roof_snow', (-1.1, 0, 3.0), (4.8, 2.2, .14), solid=False, skip='b')
    s.box('canvas', (2.75, 0, 1.75), (1.9, 2.3, 1.7), solid=False)
    s.box('glass', (3.0, 0, 2.15), (1.5, 2.34, .65), solid=False, skip='bt')
    s.box('canvas', (3.95, 0, 1.2), (.7, 2.1, .8), solid=False)
    for x in (-2.7, -1.5, 2.9):
        for y in (-1.02, 1.02):
            for a in (0, 45):
                s.box('steel', (x, y, .5), (1.0, .32, 1.0), 0, a, solid=False)
    s.collide((.2, 0, 1.5), (8, 2.4, 3))
    return s


def fence():
    """Five plates of the concrete fence that stands around everything in these towns, 20 m"""
    s = Shape('fence')
    for k in range(5):
        x = -8 + 4 * k
        s.box('concrete', (x, 0, 1.2), (3.8, .14, 2.8), solid=False)
        s.box('concrete', (x - 2, 0, 1.3), (.24, .3, 3.0), solid=False)
        for i in range(5):
            for j in range(3):
                s.box('concrete', (x - 1.44 + .72 * i, -.08, .55 + .8 * j), (.42, .1, .42), 0, 45, solid=False)
        s.box('roof_snow', (x, 0, 2.63), (3.8, .2, .08), solid=False)
    s.collide((0, 0, 1.5), (20, .4, 4))
    return s


def barrier():
    s = Shape('barrier')
    s.box('concrete', (0, 0, .15), (2.6, .7, .5), solid=False)
    s.box('concrete', (0, 0, .65), (2.6, .32, .6), solid=False)
    s.box('warning', (0, 0, .82), (2.62, .34, .12), solid=False)
    s.collide((0, 0, .4), (2.6, .7, 1.2))
    return s


def road_closed():
    s = Shape('road_closed')
    for x in (-1.6, 1.6):
        s.box('steel', (x, 0, 1.2), (.1, .1, 2.8), solid=False)
    s.box('steel', (0, .04, 2.1), (4.1, .06, .62), solid=False)
    s.text(5, (0, 0, 2.1), 4, .5)
    s.box('warning', (0, -.02, 1.1), (4.4, .08, .22), solid=False)
    s.collide((0, 0, 1.2), (4.2, .3, 2.6))
    return s


def transformer_booth():
    s = Shape('booth')
    s.box('stone', (0, 0, 1.6), (4.4, 3.4, 4.2))
    s.box('roof_snow', (0, 0, 3.82), (4.7, 3.7, .24), solid=False, skip='b')
    s.box('steel', (-.9, -1.72, 1.2), (1.3, .08, 2.2), solid=False)
    s.box('rust', (.9, -1.72, 1.2), (1.3, .08, 2.2), solid=False)
    s.box('warning', (-.9, -1.78, 1.7), (.4, .03, .4), solid=False)
    return s


def trash():
    s = Shape('trash')
    for side, size in ((0, 6), ):
        s.box('concrete', (0, 1.1, .7), (6, .12, 1.8), solid=False)
        for x in (-3, 3):
            s.box('concrete', (x, 0, .7), (.12, 2.2, 1.8), solid=False)
    for k, x in enumerate((-1.9, 0, 1.9)):
        s.box(('container_blue', 'rust', 'container_blue')[k], (x, .1, .7), (1.4, 1.1, 1.15), 4 * k - 4, solid=False)
        s.box('roof_snow', (x, .1, 1.32), (1.3, 1.0, .12), 4 * k - 4, solid=False, skip='b')
    s.collide((0, .1, .8), (6, 2.2, 1.8))
    return s


def billboard(k):
    s = Shape(f'billboard_{k}')
    s.box('steel', (0, 0, 2.6), (.4, .4, 6.2))
    s.box('steel', (0, 0, 7.2), (8.3, .5, 3.3), solid=False)
    s.box('panel_white', (0, -.27, 7.2), (8, .04, 3), solid=False)
    if k == 0:
        s.box('steel', (0, -.31, 7.2), (7.8, .04, 2.8), solid=False)
        s.text(6, (0, -.36, 7.5), 7.4, 1.6)
        s.box('neon', (0, -.36, 6.2), (6.4, .05, .1), solid=False)
    else:
        s.sign('mosaic', (-2.6, -.32, 7.2), 2.2, 2.8)
        s.text(4, (1.3, -.32, 7.2), 5, 1.2)
    s.box('roof_snow', (0, 0, 8.92), (8.3, .5, .14), solid=False, skip='b')
    return s


def tent():
    """An army tent, 7 m long"""
    s = Shape('tent')
    p = lambda x, y, z: (3.5 * x, 2.4 * y, z)
    for x in (-1, 1):
        points = [p(x, -1, -.2), p(x, 1, -.2), p(x, 1, 1.5), p(x, 0, 2.9), p(x, -1, 1.5)]
        s.face('canvas', points if x > 0 else points[::-1])
        s.box('steel', (3.52 * x, 0, 1.0), (.04, 1.1, 2.1), solid=False)
    for y in (-1, 1):
        wall, roof = [p(-1, y, -.2), p(1, y, -.2), p(1, y, 1.5), p(-1, y, 1.5)], [p(-1.05, y * 1.05, 1.42), p(1.05, y * 1.05, 1.42), p(1.05, 0, 2.95), p(-1.05, 0, 2.95)]
        s.face('canvas', wall if y < 0 else wall[::-1])
        s.face('canvas', roof if y < 0 else roof[::-1])
        s.face('canvas', roof[::-1] if y < 0 else roof)
        snow = [np.array(q) + (0, 0, .05) for q in (p(-1, y * .75, 1.8), p(1, y * .75, 1.8), p(1, 0, 2.95), p(-1, 0, 2.95))]
        s.face('roof_snow', snow if y < 0 else snow[::-1])
    s.collide((0, 0, 1.2), (7, 4.8, 2.8))
    return s


def camp():
    """Where the people of the outpost live: flags, sandbags, a fire in a barrel, floodlights"""
    s = Shape('camp')
    x, y = -8, -6
    s.lathe('rust', [(-.1, .34), (.85, .34)], 12, (x, y))
    s.lathe('fire', [(.86, .28), (1.1, .2), (1.5, 0)], 7, (x, y))
    s.collide((x, y, .5), (.7, .7, 1.1))
    for k in range(4):
        a = pi * k / 2 + .5
        s.box('wood', (x + 2 * cos(a), y + 2 * sin(a), .28), (.5, 1.5, .35), degrees(a), solid=False)
    # The gate looks to the north, to the street
    for x in (-5, 5):
        s.box('steel', (x, 25, 2.6), (.24, .24, 6))
    s.box('steel', (0, 25, 5.2), (10.4, .16, .2), solid=False)
    s.box('banner', (0, 25, 4.45), (7, .06, 1.3), solid=False)
    s.text(7, (0, 25.05, 4.45), 6.8, 1.1, 180)
    s.text(7, (0, 24.95, 4.45), 6.8, 1.1)
    for x in (-7.2, 7.2):
        s.box('steel', (x, 25.4, 3.2), (.09, .09, 7), solid=False)
        s.box('banner', (x + .75, 25.4, 5.6), (1.4, .04, 2.2), solid=False)
        s.box('gold', (x + .75, 25.4, 5.75), (.6, .06, .6), 0, 45, solid=False)
    for x in (-8, 8):
        for row in range(3):
            for k in range(6 - row):
                s.box('sand', (x + (k - (5 - row) / 2) * .62, 26.4, .14 + .24 * row), (.6, .4, .24), (k * 37 + row * 50) % 9 - 4, solid=False)
        s.collide((x, 26.4, .4), (3.8, .5, .9))
    for x, y in ((-17, 17), (17, 9), (-8, -20)):
        s.box('steel', (x, y, 3), (.14, .14, 7))
        for k in (-.4, .4):
            s.box('steel', (x + k, y, 6.4), (.6, .3, .45), solid=False)
            s.box('lamp', (x + k, y - .17, 6.4), (.5, .04, .35), solid=False)
    return s


def furnish_the_town(level, on_ground):
    """Shops, kiosks, wrecks, fences and road blocks"""
    p = lambda x, y, up=0.0: on_ground(*at(x, y), up)
    for name, length, sign, x, y, a, wall in (('shop_food', 30, 0, 345, 352, 0, 'panel_white'), ('shop_cafe', 24, 3, 322, 399, 180, 'wall_rose'),
                                              ('shop_chemist', 18, 1, 276, 338, 0, 'stone'), ('shop_small', 15, 2, 509, 372, 0, 'panel_white')):
        place(level, shop(name, length, sign, wall), p(x, y), a)
    kiosks = [kiosk(0), kiosk(1)]
    for k, (x, y, a) in enumerate(((236, 345, 0), (243, 345, 0), (362, 392, 180), (452, 366, -20))):
        place(level, kiosks[k % 2], p(x, y), a, f'kiosk_place_{k + 1}')
    booth, bins = transformer_booth(), trash()
    for k, (x, y, a) in enumerate(((200, 262, 90), (388, 288, 0), (556, 282, 0), (300, 270, 180))):
        place(level, booth, p(x, y), a, f'booth_{k + 1}')
    for k, (x, y, a) in enumerate(((190, 246, 180), (330, 296, 90), (440, 268, 180), (556, 270, 0), (360, 312, 90))):
        place(level, bins, p(x, y), a, f'trash_{k + 1}')
    wreck, lorry, block, closed = bus(), truck(), barrier(), road_closed()
    for k, (x, y, a) in enumerate(((299, 373.5, -14), (520, 437, 128))):
        place(level, wreck, p(x, y, .05), a, f'bus_{k + 1}')
    place(level, lorry, p(400, 383, .05), 164, 'truck_street')
    for k, (x, y, a) in enumerate(((113, 361, 84), (113, 364, 96), (114, 367, 88), (113, 370, 80), (420, 385, 40), (424, 381, 60), (550, 480, 30), (554, 474, 10),
                                   (627, 255, 90), (627, 258, 85), (627, 261, 96))):
        place(level, block, p(x, y, .05), a, f'barrier_{k + 1}')
    place(level, closed, p(117, 365, .05), 90, 'road_closed_west')
    wall = fence()
    for k, x in enumerate(range(98, 690, 20)):
        if k % 9 != 4:
            place(level, wall, p(x, 204), 0, f'fence_north_{k + 1}')
        else:
            place(level, rubble('rubble_fence', 26, 9, 4.5, 23), p(x, 204), 90 * k, f'rubble_fence_{k + 1}')
    for k, y in enumerate(range(214, 350, 20)):
        place(level, wall, p(88, y), 90, f'fence_west_{k + 1}')
    boards = [billboard(0), billboard(1)]
    for k, (x, y, a) in enumerate(((255, 386, -55), (470, 372, -35), (430, 402, 120))):
        place(level, boards[k % 2], p(x, y), a, f'billboard_place_{k + 1}')


def viaduct(name, length, broken, ramp=False):
    """A road on pillars from x = 0 to x = length. broken: the ends (0, 1) where the deck hangs in pieces"""
    s, rng = Shape(name), np.random.default_rng(len(name))
    top, width = 9.0, 14.0
    s.box('concrete', (length / 2, 0, -.6), (length, width, 1.2))
    s.box('concrete', (length / 2, 0, -1.7), (length, 7, 1.0), solid=False, skip='t')
    for side in (-1, 1):
        s.box('concrete', (length / 2, side * (width / 2 - .2), .5), (length, .4, 1.0), skip='b')
        s.box('neon', (length / 2, side * (width / 2 + .03), .35), (length, .08, .18), solid=False)
    s.box('road_top', (length / 2, 0, .03), (length, width - .8, .06), solid=False, skip='b')
    for y, w in ((-5.8, 1.5), (0, .9), (5.7, 1.7)):    # The wind left snow by the walls
        s.box('roof_snow', (length / 2, y, .07), (length, w, .12), solid=False, skip='b')
    for x in np.arange(6, length - 4, 9):
        for y in (-3, 3):
            s.box('paint', (x, y, .065), (3, .14, .02), solid=False, skip='b')
    for k, x in enumerate(np.arange(14, length - 5, 29)):
        side = 1 if k % 2 else -1
        s.box('steel', (x, side * (width / 2 - .2), 3.8), (.16, .16, 7), solid=False)
        s.box('steel', (x, side * (width / 2 - 1.2), 7.2), (.1, 2.2, .1), solid=False)
        s.box('lamp', (x, side * (width / 2 - 2.1), 7.12), (.24, .8, .07), solid=False)
    if length > 200:
        for x in (150, 380):    # Signs over the road
            for side in (-1, 1):
                s.box('steel', (x, side * (width / 2 + .3), 2.4), (.35, .35, 8), solid=False)
            s.box('steel', (x, 0, 6.3), (.3, width + 1, .4), solid=False)
            s.box('steel', (x, 0, 6.3), (.2, 8.2, 2.1), solid=False)
            s.text(4, (x - .12, 0, 6.3), 8, 1.9, -90)
            s.text(4, (x + .12, 0, 6.3), 8, 1.9, 90)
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
    for x in (-30, -10, 10, 30):
        for side in (-1, 1):
            s.box('steel', (x, side * 4.95, 2.2), (.14, .14, 4.8), solid=False)
            s.box('lamp', (x, side * 4.95, 4.7), (.36, .36, .4), solid=False)
    for x in np.arange(-34, 35, 5):
        s.box('paint', (x, 0, .06), (2.4, .14, .02), solid=False, skip='b')
    for x in (-1, 1):    # Stone banks, and a pillar with an ornament at every corner
        s.box('stone', (x * 33.5, 0, -2.6), (7, 10.6, 3.4), solid=False)
        for side in (-1, 1):
            s.box('stone', (x * 36.6, side * 5.3, .9), (1.3, 1.3, 3.4))
            s.box('roof_snow', (x * 36.6, side * 5.3, 2.66), (1.4, 1.4, .14), solid=False)
            s.box('gold', (x * 36.6, side * 5.3, 1.5), (.7, 1.36, .7), 0, 45, solid=False)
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
    s.box('steel', (-.45, 0, 5.1), (.86, .06, .06), solid=False)
    s.sign('ornament', np.array([-.5, 0, 4.0]), .84, 2.1)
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
    walls = [(*at(x + w / 2, y + h / 2), w / 2, h / 2) for x, y, w, h, *_ in houses]
    walls += [(*at(x, y), w / 2, h / 2) for x, y, w, h in ((345, 352, 32, 14), (322, 399, 26, 14), (276, 338, 20, 14), (509, 372, 17, 14), (236, 345, 4, 4), (243, 345, 4, 4),
              (362, 392, 4, 4), (452, 366, 5, 5), (200, 262, 5, 5), (388, 288, 5, 5), (556, 282, 5, 5), (300, 270, 5, 5), (190, 246, 7, 5), (330, 296, 5, 7), (440, 268, 7, 5),
              (556, 270, 7, 5), (360, 312, 5, 7), (255, 386, 4, 4), (470, 372, 4, 4), (430, 402, 4, 4), (263, 410, 52, 24), (640, 330, 8, 24))]
    from_lanes = lambda p: min(np.hypot(line[:, 0] - p[0], line[:, 1] - p[1]).min() for line in LANES)
    ways = [line[::2] for line in (STREET, STORY, *LANES)]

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
            if rng.uniform() < .62 and np.hypot(*(STREET[n] + side * 6.6 * across - STOP)) > 13 and from_lanes(STREET[n] + side * 8.6 * across) > 7:
                place(level, heap, on_ground(*(STREET[n] + side * 8.7 * across)), angle + rng.uniform(-4, 4) + 180 * (side > 0), f'snowbank_{count}')
            p = STREET[n] + side * rng.uniform(10.5, 12.5) * across
            if free(*p, 3.5, 9.5):
                place(level, trees[int(rng.integers(3))], on_ground(*p), rng.uniform(0, 360), f'street_tree_{count}')
                taken.append((*p, 3))
    for k, (x, y, a) in enumerate(((165, 252, 88), (165, 262, 93), (165, 281, 90), (300, 252, 2), (314, 253, 178), (372, 262, 90), (372, 281, 86), (478, 250, 92),
                                   (545, 262, 4), (572, 262, 176),
                                   (222, 252, 178), (252, 252, 3), (321, 300, 92), (317, 330, 88), (370, 300, 91), (410, 256, 1), (452, 256, 180), (482, 300, 88), (482, 316, 93),
                                   (538, 300, 92), (600, 260, 2), (612, 260, 178), (140, 366, 172), (350, 378, 20), (452, 390, -35))):
        p = at(x, y)
        if free(*p, 2.5, 0):
            place(level, cars[k % 2], on_ground(*p), a, f'car_{k + 1}')
            taken.append((*p, 4))
    done = 0
    for _ in range(900):
        p = at(rng.uniform(100, 660), rng.uniform(210, 425))
        if done < 95 and free(*p, 4, 9):
            done += 1
            place(level, trees[int(rng.integers(3))], on_ground(*p), rng.uniform(0, 360), f'yard_tree_{done}')
            taken.append((*p, 5))
    shrub, weeds, done = bush(), [grass_patch(k) for k in range(3)], 0
    for _ in range(3000):
        p = at(rng.uniform(95, 660), rng.uniform(212, 428))
        if done < 210 and free(*p, 2.5, 4.5) and np.hypot(STREET[:, 0] - p[0], STREET[:, 1] - p[1]).min() > 9:
            done += 1
            if done % 3 == 0:    # A short hedge that nobody cuts any more
                a = rng.uniform(0, pi)
                for k in range(4):
                    place(level, shrub, on_ground(p[0] + 1.7 * k * cos(a), p[1] + 1.7 * k * sin(a)), 90 * k, f'bush_{done}_{k}')
            else:
                place(level, weeds[done % 3 - 1 + (done % 6 > 3)], on_ground(*p), rng.uniform(0, 360), f'yard_grass_{done}')
            taken.append((*p, 4))


def bush():
    """Bare twigs, 2 m across"""
    s, rng = Shape('bush'), np.random.default_rng(811)
    for _ in range(70):
        turn, lean, h = rng.uniform(0, 2 * pi), rng.uniform(.1, .75), rng.uniform(.8, 1.7)
        root = np.array([.45 * cos(turn), .45 * sin(turn), -.1]) * (rng.uniform(.1, 1), rng.uniform(.1, 1), 1)
        tip, side = root + h * np.array([lean * cos(turn), lean * sin(turn), 1]), np.array([-sin(turn), cos(turn), 0]) * .014
        s.face('bark', [root - side, root + side, tip], light=(0, 0, 1))
        s.face('bark', [root + side, root - side, tip], light=(0, 0, 1))
    return s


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
    ways = [line[::2] for line in (STREET, STORY, STEPPE_ROAD, POST_PATH, *LANES)]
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
    for x, y, a, color, up in ((-22, 8, 90, 'container_blue', 0), (-22, -8, 90, 'container_red', 0), (-22, 0, 90, 'container_blue', 2.6), (14, 21, 8, 'container_red', 0),
                               (-15, 22, -4, 'container_blue', 0), (24, 14, 70, 'container_blue', 0), (22, -20, 40, 'container_red', 0)):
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
    belt = [np.array([1.7 * cos(pi * k / 3), 1.7 * sin(pi * k / 3), 17]) for k in range(6)]
    for k in range(6):
        s.face('rift_crystal', [belt[k], belt[(k + 1) % 6], np.array([0, 0, 24])], [(0, 1), (1, 1), (.5, 0)])
        s.face('rift_crystal', [belt[(k + 1) % 6], belt[k], np.array([0, 0, 7])], [(0, 1), (1, 1), (.5, 0)])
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

# ---------------------------------------------------------------- Magic: the sky, the rift and what came out of it

SUN = (-15, 0, 38)    # The angles of the sun's entity: a low sun in the south-east
TO_SUN = np.array([sin(radians(SUN[2])) * cos(radians(SUN[0])), -cos(radians(SUN[2])) * cos(radians(SUN[0])), -sin(radians(SUN[0]))])
SKY_LOW = -20.0       # The sky's picture goes from this many degrees below the horizon up to the zenith
RIFT_HEIGHT, RIFT_SIZE, RIFT_TILT = 235, 560, 42.0


def sample(tile, x, y):
    """A tiled picture between its points; x and y in tiles"""
    n = len(tile)
    a, b = (x % 1) * n, (y % 1) * n
    i, j = np.floor(a).astype(int) % n, np.floor(b).astype(int) % n
    u, v = a - np.floor(a), b - np.floor(b)
    i1, j1 = (i + 1) % n, (j + 1) % n
    return (tile[j, i] * (1 - u) + tile[j, i1] * u) * (1 - v) + (tile[j1, i] * (1 - u) + tile[j1, i1] * u) * v


def ramp(x, stops):
    """stops: (place, color)"""
    places, colors = [s[0] for s in stops], np.array([s[1] for s in stops], float)
    return np.stack([np.interp(x, places, colors[:, k]) for k in range(3)], -1)


def paint_sky(way):
    """The color of the sky in a direction: dusk, violet clouds with lit edges, stars, a northern light"""
    x, y, z = way[..., 0], way[..., 1], way[..., 2]
    up = np.degrees(np.arcsin(np.clip(z, -1, 1)))
    flat = np.maximum(np.hypot(x, y), 1e-6)
    near = (x * TO_SUN[0] + y * TO_SUN[1]) / flat / hypot(*TO_SUN[:2]) * .5 + .5    # 1 on the side of the sun
    warm = ramp(up, [(-8, (.80, .47, .46)), (0, (1.0, .66, .47)), (7, (.98, .56, .52)), (17, (.76, .40, .62)), (34, (.42, .27, .60)), (58, (.20, .16, .43)), (90, (.10, .09, .29))])
    cold = ramp(up, [(-8, (.42, .37, .58)), (0, (.62, .50, .72)), (7, (.54, .42, .70)), (17, (.39, .31, .63)), (34, (.24, .21, .52)), (58, (.14, .13, .39)), (90, (.09, .08, .28))])
    side = smooth(.25, 1.0, near)[..., None]
    rgb = cold * (1 - side) + warm * side
    # The glow around the sun
    sun = np.clip(way @ TO_SUN, -1, 1)
    rgb += np.exp((sun - 1) * 26)[..., None] * np.array([.42, .24, .04]) + np.exp((sun - 1) * 900)[..., None] * np.array([1.0, .9, .6])

    # The northern light: curtains with soft folds
    angle = np.arctan2(x, y)
    fold = 5 * np.sin(angle * 3.1 + .6) + 3 * np.sin(angle * 7.3 + 2) + 1.4 * np.sin(angle * 17)
    for low, height, power in ((19, 17, .36), (31, 21, .22)):
        lift = up - low - fold
        curtain = smooth(-1.5, 1.5, lift) * np.exp(-np.maximum(lift, 0) / height * 2.2) * (.72 + .28 * np.sin(angle * 61 + 4 * np.sin(angle * 9)))
        curtain *= smooth(.62, .2, near) * power
        rgb += curtain[..., None] * ramp(lift, [(0, (.15, 1.0, .72)), (9, (.20, .70, .85)), (20, (.55, .30, .95))])

    # Clouds lie on a flat layer; their edges on the side of the sun are lit
    t = dict(size=1024, extent=1024, tile=True)
    if not CLOUDS:
        CLOUDS.extend((fbm(300, 901, 6, **t), fbm(420, 911, 4, **t), fbm(420, 917, 4, **t)))
    lumps, wx, wy = CLOUDS
    px, py = x / (np.maximum(z, 0) + .13) * .16, y / (np.maximum(z, 0) + .13) * .16
    bend = .06
    qx, qy = px + bend * sample(wx, px * .7, py * .7), py + bend * sample(wy, px * .7, py * .7)
    thick = lambda dx, dy: sample(lumps, qx + dx, qy + dy) + .45 * sample(lumps, (qx + dx) * 2.7 + .3, (qy + dy) * 2.7)
    here = thick(0, 0)
    lit = np.clip((here - thick(TO_SUN[0] * .022, TO_SUN[1] * .022)) * 1.5 + .38, 0, 1)
    lit = .45 * lit + .55 * np.clip(np.round(lit * 4) / 4 + .12 * (lit * 4 - np.round(lit * 4)), 0, 1)    # Strokes of a brush
    cover = smooth(.02, .30, here) * smooth(-1, 5, up) * (1 - .55 * smooth(45, 85, up))
    shade = cold * .62 * (1 - side) + ramp(up, [(0, (.62, .32, .50)), (15, (.44, .22, .50)), (40, (.24, .15, .44)), (90, (.13, .10, .33))]) * side
    light = ramp(near, [(0, (.56, .47, .84)), (.5, (.86, .50, .80)), (.8, (1.0, .60, .60)), (1, (1.0, .78, .52))])
    light = light * (1 - .35 * smooth(20, 70, up)[..., None])
    cloud = shade * (1 - lit[..., None]) + light * lit[..., None]
    a = cover[..., None] * .93
    return np.clip(rgb * (1 - a) + cloud * a, 0, 1), cover


CLOUDS = []


def make_sky():
    w, h = 4096, 1536
    turn = (np.arange(w) + .5) / w * 2 * pi
    up = np.radians(90 - (np.arange(h) + .5) / h * (90 - SKY_LOW))
    turn, up = np.meshgrid(turn, up)
    way = np.stack([np.sin(turn) * np.cos(up), np.cos(turn) * np.cos(up), np.sin(up)], -1)
    rgb, cover = paint_sky(way)
    rng = np.random.default_rng(921)
    stars = np.zeros((h, w))
    z = rng.uniform(.25, 1, 2600)
    for a, b, p in zip(rng.uniform(0, w, 2600), (90 - np.degrees(np.arcsin(z))) / (90 - SKY_LOW) * h, rng.uniform(0, 1, 2600) ** 5):
        i, j, wide = int(a), int(min(b, h - 3)), max(1, round(1 / max(.12, cos(radians(90 - b / h * (90 - SKY_LOW))))))
        stars[j:j + (2 if p > .4 else 1), max(0, i - wide // 2):i + wide // 2 + 1] = .25 + .75 * p
    rgb += (stars * (1 - cover) * smooth(12, 40, np.degrees(up)))[..., None] * np.array([.85, .88, 1.0])
    rgb += rng.uniform(-1, 1, (h, w, 1)) / 255    # Against bands in the smooth parts
    Image.fromarray((np.clip(rgb, 0, 1) * 255 + .5).astype(np.uint8)).save(OUT / 'sky_dome_emissive.jpg', quality=91, subsampling=0)
    write_material('sky_dome', {'baseColor.color': [0.0, 0.0, 0.0, 1.0], 'specularF0.factor': 0.0, 'roughness.factor': 1.0, 'emissive.enable': True,
                                'emissive.color': [1.0, 1.0, 1.0, 1.0], 'emissive.intensity': 3.0, 'general.castShadows': False, 'general.enableShadows': False,
                                'general.enableDirectionalLights': False, 'general.enablePunctualLights': False, 'general.enableAreaLights': False,
                                'general.enableIBL': False}, {'emissive': 'sky_dome_emissive.jpg'})

    # The light of this sky on everything. Its picture holds linear values, and snow lights from below
    w, h = 512, 256
    turn = (.5 - (np.arange(w) + .5) / w) * 2 * pi
    up = np.radians(90 - (np.arange(h) + .5) / h * 180)
    turn, up = np.meshgrid(turn, up)
    rgb, _ = paint_sky(np.stack([np.sin(turn) * np.cos(up), np.cos(turn) * np.cos(up), np.sin(up)], -1))
    rgb = rgb ** 2.2
    rgb = rgb * .5 + (rgb @ np.array([.30, .59, .11]))[..., None] * .5  # Shadows on the snow stay calm
    below = smooth(0, -6, np.degrees(up))[..., None]
    save_rgb('sky_iblglobalcm.png', rgb * (1 - below) + np.array([.21, .18, .24]) * below)


def sky_dome():
    s, sides, r = Shape('sky'), 64, 3300.0
    ups = np.linspace(SKY_LOW, 90, 23)
    point = lambda k, e: np.array([sin(2 * pi * k / sides) * cos(radians(e)), cos(2 * pi * k / sides) * cos(radians(e)), sin(radians(e))]) * r
    v = lambda e: (90 - e) / (90 - SKY_LOW)
    for e0, e1 in zip(ups, ups[1:]):
        for k in range(sides):
            points, uv = [point(k, e0), point(k + 1, e0), point(k + 1, e1), point(k, e1)], [(k / sides, v(e0)), ((k + 1) / sides, v(e0)), ((k + 1) / sides, v(e1)), (k / sides, v(e1))]
            if e1 == 90:
                points, uv = points[:3], [uv[0], uv[1], ((k + .5) / sides, 0)]
            s.face('sky_dome', points, uv)
    return s


# Strokes in the manner of the old Turkic letters cut into the stones of the steppe: from x, y to x, y in a box of 4 x 10
RUNES = (((0, 10, 4, 5), (4, 5, 0, 0)), ((1, 0, 1, 10), (1, 10, 4, 7)), ((4, 10, 0, 7), (0, 7, 4, 3), (4, 3, 0, 0)), ((0, 0, 2, 6), (4, 0, 2, 6), (2, 6, 2, 10)),
         ((2, 0, 2, 5), (2, 5, 0, 10), (2, 5, 4, 10)), ((0, 0, 0, 10), (4, 0, 4, 10), (0, 8, 4, 4)), ((0, 0, 4, 10), (0, 10, 4, 0), (0, 10, 0, 6)),
         ((1, 0, 1, 10), (3, 0, 3, 10), (0, 6, 4, 8), (0, 2, 4, 4)), ((2, 0, 2, 10), (2, 6, 0, 10), (2, 6, 4, 10)),
         ((0, 0, 0, 5), (4, 0, 4, 5), (0, 5, 2, 10), (4, 5, 2, 10), (0, 5, 4, 5)))


def make_rift():
    """The wound in the sky: a torn opening with stars inside, a burning edge, lightning and a ring of runes"""
    n = 1536
    v, u = np.meshgrid(*[(np.arange(n) + .5) / n * 2 - 1] * 2, indexing='ij')
    r, a = np.hypot(u, v), np.arctan2(v, u)
    t = dict(size=1024, extent=1024, tile=True)
    lumps = fbm(260, 931, 6, **t)
    ring = lambda q, reach, seed: sample(lumps, .5 + reach * np.cos(a + q) + seed, .5 + reach * np.sin(a + q))
    edge = .235 + .055 * ring(0, .22, .1) + .045 * np.abs(ring(0, .9, .4)) + .05 * np.cos(2 * (a - 1.15))
    d = r - edge
    swirl = sample(lumps, .5 + .5 * r * np.cos(a + 3.2 * r), .5 + .5 * r * np.sin(a + 3.2 * r))
    wisps = sample(lumps, a / (2 * pi) * 2 + .55 * r, r * .55)
    color = lambda *c: np.array(c, float)
    inside = smooth(.012, -.012, d)
    deep = np.clip(.5 + .9 * swirl, 0, 1) * smooth(.02, .24, r)
    light = inside[..., None] * (color(.05, .02, .14) + deep[..., None] * color(.30, .12, .78) + (np.clip(swirl - .25, 0, 1) * 1.1)[..., None] * color(.15, .65, 1.0))
    solid = inside * .97
    hot = np.exp(-np.abs(d) / .010)
    warm = np.exp(-np.maximum(d, 0) / .05) * smooth(-.05, 0, d)
    far = np.exp(-np.maximum(d, 0) / .20) * smooth(-.02, .02, d) * np.clip(.62 + .75 * wisps, 0, 1.3)
    light = light + hot[..., None] * color(.75, .90, 1.0) + warm[..., None] * color(.36, .32, 1.0) + far[..., None] * color(.52, .14, .92)

    # Lightning runs from the edge
    rng, sheet = np.random.default_rng(937), Image.new('L', (n, n))
    draw = ImageDraw.Draw(sheet)

    def bolt(x, y, way, length, width):
        points = [(x, y)]
        while length > 0 and width > .8:
            step = rng.uniform(14, 34)
            way += rng.normal(0, .42)
            x, y = x + step * cos(way), y + step * sin(way)
            points.append((x, y))
            length -= step
            if rng.uniform() < .16:
                bolt(x, y, way + rng.choice((-1, 1)) * rng.uniform(.5, 1.0), length * .55, width * .6)
        for k, (p, q) in enumerate(zip(points, points[1:])):
            draw.line((*p, *q), 255, max(1, round(width * (1 - k / len(points)))))

    for k in range(15):
        way = 2 * pi * (k + rng.uniform(-.35, .35)) / 15
        at_edge = float(edge[int(n / 2 + .2 * n / 2 * sin(way)), int(n / 2 + .2 * n / 2 * cos(way))]) * n / 2
        bolt(n / 2 + at_edge * cos(way), n / 2 + at_edge * sin(way), way, rng.uniform(150, 420), rng.uniform(4, 8))
    # Two circles with runes between them
    runes = Image.new('L', (n, n))
    pen = ImageDraw.Draw(runes)
    for q, wide in ((.62, 4), (.735, 4), (.752, 2)):
        pen.ellipse([n / 2 * (1 - q), n / 2 * (1 - q), n / 2 * (1 + q), n / 2 * (1 + q)], outline=255, width=wide)
    for k in range(40):
        b = 2 * pi * k / 40
        for x0, y0, x1, y1 in RUNES[int(rng.integers(len(RUNES)))]:
            ends = [(n / 2 * (1 + (.64 + .0076 * y) * cos(b + (x - 2) * .0125)), n / 2 * (1 + (.64 + .0076 * y) * sin(b + (x - 2) * .0125))) for x, y in ((x0, y0), (x1, y1))]
            pen.line([*ends[0], *ends[1]], 255, 6)
    worn = np.clip(.75 + .8 * sample(lumps, u * .8, v * .8), .12, 1)    # Parts of the ring have faded
    for picture, core, glow, wear in ((sheet, color(.85, .92, 1.0), color(.45, .28, 1.0), 1), (runes, color(.55, .95, 1.0), color(.10, .55, 1.0), worn)):
        thin = np.asarray(picture, float) / 255 * wear
        soft = np.asarray(picture.filter(ImageFilter.GaussianBlur(9)), float) / 255 * wear
        light = light + thin[..., None] * core + (soft * 1.5)[..., None] * glow
    light *= smooth(1.0, .80, r)[..., None]
    alpha = np.clip(np.maximum(solid, light.max(-1)), 0, 1)
    # The picture gets divided by its own opacity, so that the soft parts stay bright
    save_rgb('rift_sky_emissive.png', light / np.maximum(np.maximum(alpha, light.max(-1)), .02)[..., None])
    save_rgb('rift_sky_opacity.png', alpha)
    write_material('rift_sky', {'baseColor.color': [0.0, 0.0, 0.0, 1.0], 'specularF0.factor': 0.0, 'roughness.factor': 1.0, 'emissive.enable': True,
                                'emissive.color': [1.0, 1.0, 1.0, 1.0], 'emissive.intensity': 4.6, 'emissive.affectedByAlpha': 1.0, 'opacity.mode': 'Blended',
                                'opacity.alphaSource': 'Split', 'opacity.factor': 1.0, 'general.doubleSided': True, 'general.castShadows': False,
                                'general.enableIBL': False, 'general.enableDirectionalLights': False}, {'emissive': 'rift_sky_emissive.png', 'opacity': 'rift_sky_opacity.png'})


def make_crystal():
    """One facet: dark at the ground, light inside, bright ribs"""
    v, u = np.meshgrid(*[(np.arange(256) + .5) / 256] * 2, indexing='ij')
    rib = np.abs(u - .5) - (.5 * np.clip(v / .36, 0, 1) * .72 + np.clip((v - .36) / .64, 0, 1) * .14)    # 0 on the edges of the facet
    veins = np.exp(-np.abs(noise(70, 971, size=256, extent=256) + .5 * noise(30, 973, size=256, extent=256)) / .07)
    glow = (1 - .80 * smooth(.05, 1, v))[..., None]
    rgb = ramp(v, [(0, (.86, .62, 1.0)), (.3, (.60, .28, 1.0)), (.7, (.34, .10, .84)), (1, (.14, .04, .42))]) * (.55 + .45 * glow)
    rgb = rgb * (.80 + .28 * noise(90, 977, size=256, extent=256))[..., None] + (veins * .30)[..., None] * np.array([.7, .6, 1.0]) * glow
    rgb += (np.exp(-np.abs(rib) / .018) * .5)[..., None] * np.array([.75, .75, 1.0]) * (.35 + .65 * glow)
    save_rgb('rift_crystal_emissive.png', rgb)
    write_material('rift_crystal', {'baseColor.color': [.22, .06, .42, 1.0], 'roughness.factor': 0.18, 'emissive.enable': True, 'emissive.color': [1.0, 1.0, 1.0, 1.0],
                                    'emissive.intensity': 3.4}, {'emissive': 'rift_crystal_emissive.png'})


def make_banner():
    """Dark red cloth with ram's horns in gold thread, 1 x 2.5"""
    w, h = 256, 640
    sheet = Image.new('RGB', (w, h), (104, 14, 24))
    draw = ImageDraw.Draw(sheet)
    gold = (226, 168, 62)
    for box in ((10, 10, w - 11, h - 11), (20, 20, w - 21, h - 21)):
        draw.rectangle(box, outline=gold, width=4)

    def horns(x, y, size, turn=1):
        for side in (-1, 1):
            u = np.linspace(0, 1, 60)
            a, d = pi + 6.0 * u, .95 * size * (1 - .62 * u)
            draw.line([(x, y + turn * size * 1.6)] + [(x + side * (size * .95 + r * cos(b)), y + turn * r * sin(b)) for b, r in zip(a, d)], gold, max(3, int(size * .24)), 'curve')

    horns(128, 130, 46)
    horns(128, 330, 46, -1)
    draw.polygon([(128, 196), (150, 230), (128, 264), (106, 230)], gold)
    draw.ellipse((84, 420, 172, 508), outline=gold, width=8)
    for k in range(8):
        b = 2 * pi * k / 8
        draw.line((128 + 20 * cos(b), 464 + 20 * sin(b), 128 + 66 * cos(b), 464 + 66 * sin(b)), gold, 6)
    for x in range(36, w - 20, 37):
        horns(x, 566, 11)
    weave = 1 + .05 * noise(2.2, 941, size=640, extent=640)[:, :w] + .10 * noise(90, 943, size=640, extent=640)[:, :w]
    save_rgb('ornament_basecolor.png', np.asarray(sheet, float) / 255 * weave[..., None])
    write_material('ornament', {'roughness.factor': 0.85, 'general.doubleSided': True}, {'baseColor': 'ornament_basecolor.png'})


def rock(s, center, size, seed, material='stone', deep=1.6):
    """A piece of ground that hangs in the air: flat above, a point below"""
    rng = np.random.default_rng(seed)
    n, center = 9, np.asarray(center, float)
    rings = [[center + size * np.array([w * cos(2 * pi * j / n) * rng.uniform(.68, 1.2), w * sin(2 * pi * j / n) * rng.uniform(.68, 1.2), z + rng.uniform(-.10, .06)])
              for j in range(n)] for z, w in ((-.74 * deep, .36), (-.34 * deep, .84), (-.02, 1.0), (.16, .84))]
    tip, top = center + size * np.array([rng.uniform(-.1, .1), rng.uniform(-.1, .1), -deep]), center + size * np.array([0, 0, .22])
    for j in range(n):
        i = (j + 1) % n
        s.face(material, [tip, rings[0][i], rings[0][j]])
        for low, high in zip(rings, rings[1:]):
            s.face(material, [low[j], low[i], high[i]])
            s.face(material, [low[j], high[i], high[j]])
        s.face('roof_snow', [rings[3][j], rings[3][i], top])


def rift_sky():
    """Everything above the arena of the rift: the picture of the wound and the islands around it"""
    s, rng = Shape('rift_sky'), np.random.default_rng(951)
    # The picture looks to the north and down, so that it can be seen from the town, from the steppe and from the arena
    side, up = np.array([-1.0, 0, 0]), np.array([0, sin(radians(RIFT_TILT)), cos(radians(RIFT_TILT))])
    c, h = np.array([0, 0, RIFT_HEIGHT]), RIFT_SIZE / 2
    s.face('rift_sky', [c - side * h - up * h, c + side * h - up * h, c + side * h + up * h, c - side * h + up * h], [(0, 1), (1, 1), (1, 0), (0, 0)])
    front = np.cross(side, up)
    for k in range(34):
        a, d = 2 * pi * (k + rng.uniform(-.4, .4)) / 34, h * rng.uniform(.36, .95)
        p = c + d * (cos(a) * side + sin(a) * up) + front * rng.uniform(12, 60)
        size = rng.uniform(3, 9) * (1.7 if k % 7 == 0 else 1)
        rock(s, p, size, 960 + k)
        if k % 3 == 0:
            s.crystal('rift_crystal', (p[0], p[1], p[2] + size * .1), size * .16, size * 1.1, size * .2, k)
    return s


def rift_growth(k):
    """Crystals that broke through the ground, with cracks that glow around them"""
    s, rng = Shape(f'rift_growth_{k}'), np.random.default_rng(980 + k)
    count, tall = ((5, 1.5), (8, 2.6), (12, 4.4))[k]
    for j in range(count):
        a, d = rng.uniform(0, 2 * pi), tall * .42 * rng.uniform() ** .7 if j else 0
        height = tall * (1 if j == 0 else rng.uniform(.3, .75))
        s.crystal('rift_crystal', (d * cos(a), d * sin(a), .25), height * .12, height, height * rng.uniform(.15, .55), 990 + 20 * k + j)
    for j in range(count + 2):
        a, d = 2 * pi * (j + rng.uniform(-.3, .3)) / (count + 2), tall * rng.uniform(.35, .6)
        s.crystal('stone', (d * cos(a), d * sin(a), .3), tall * rng.uniform(.10, .2), tall * rng.uniform(.18, .4), .2, 1090 + 20 * k + j, 5)
    s.collide((0, 0, tall * .3), (tall * .6, tall * .6, tall * .9))
    return s


def ground_cracks(name, spots):
    """Glowing cracks that lie on the ground, in the coordinates of the world. spots: x, y, size"""
    s, rng = Shape(name), np.random.default_rng(len(spots))

    def crack(x, y, way, length, width):
        points, total = [np.array([x, y])], length
        while length > 0:
            step = rng.uniform(.5, 1.1)
            way += rng.normal(0, .5)
            points.append(points[-1] + step * np.array([cos(way), sin(way)]))
            length -= step
            if rng.uniform() < .22 and width > .07 and length > 1:
                crack(*points[-1], way + rng.choice((-1, 1)) * rng.uniform(.5, 1.1), length * .6, width * .6)
        for material, wide, up in (('crack_edge', 2.6, .075), ('crack', 1, .085)):
            line = []
            for j, p in enumerate(points):
                ahead = points[min(j + 1, len(points) - 1)] - points[max(j - 1, 0)]
                across = np.array([-ahead[1], ahead[0]]) / max(1e-6, hypot(*ahead)) * width * wide * (1 - j / (len(points) - 1)) * (.7 + .5 * rng.uniform())
                z = max(surface(*p), surface(*(p + across)), surface(*(p - across))) + up
                line.append((np.array([*(p + across), z]), np.array([*(p - across), z])))
            for (a, b), (c, d) in zip(line, line[1:]):
                for face in ([b, d, c], [b, c, a]):
                    if np.linalg.norm(np.cross(face[1] - face[0], face[2] - face[0])) > 1e-7:
                        s.face(material, face, light=(0, 0, 1))

    for x, y, size in spots:
        first = rng.uniform(0, 2 * pi)
        for j in range(5):
            crack(x, y, first + 2 * pi * j / 5 + rng.uniform(-.4, .4), size * rng.uniform(.6, 1), .05 + .012 * size)
    return s


def rune_stone(k):
    """An old standing stone whose signs woke up when the sky broke"""
    s, rng = Shape(f'rune_stone_{k}'), np.random.default_rng(1200 + k)
    tall, wide, deep = ((2.6, 1.0, .5), (3.4, 1.2, .6), (2.0, 1.1, .5))[k]
    low = [np.array([x * wide / 2, y * deep / 2, -.6]) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
    high = [np.array([p[0] * .78, p[1] * .7, tall * rng.uniform(.88, 1.0)]) for p in low]
    for j in range(4):
        i = (j + 1) % 4
        s.face('stone', [low[j], low[i], high[i]])
        s.face('stone', [low[j], high[i], high[j]])
    s.face('stone', [high[0], high[1], high[2]])
    s.face('stone', [high[0], high[2], high[3]])
    for row in range(int(tall / .62) - 1):
        z, sign = .55 + row * .58, RUNES[(3 * k + row * 7) % len(RUNES)]
        for face in (-1, 1):
            y = face * (deep / 2 * (1 - .3 * (z + .3) / tall) + .015)
            for x0, y0, x1, y1 in sign:
                a, b = np.array([(x0 - 2) * .07 * -face, y, z + y0 * .04]), np.array([(x1 - 2) * .07 * -face, y, z + y1 * .04])
                across = np.cross(b - a, [0, -face, 0])
                across *= .026 / np.linalg.norm(across)
                points = [a - across, b - across, b + across, a + across]
                if np.cross(points[1] - points[0], points[2] - points[0])[1] * face < 0:
                    points.reverse()
                s.face('neon', points)
    s.collide((0, 0, tall * .45), (wide, deep, tall + .4))
    return s


def floating_rocks(k):
    """Pieces of the ground that forgot how to fall"""
    s, rng = Shape(f'floating_rocks_{k}'), np.random.default_rng(1300 + k)
    for j in range((5, 8)[k]):
        a, d, size = 2 * pi * (j + rng.uniform(-.3, .3)) / (5, 8)[k], (4, 9)[k] * rng.uniform(.3, 1), (1.0, 2.0)[k] * rng.uniform(.45, 1.2)
        p = (d * cos(a), d * sin(a), rng.uniform(0, (5, 11)[k]))
        rock(s, p, size, 1310 + 20 * k + j)
        if j % 2 == 0:
            s.crystal('rift_crystal', (p[0], p[1], p[2] + .1 * size), size * .15, size * .9, size * .2, 1350 + j)
    return s


def flag():
    """A tall banner on a pole; the cloth looks both ways"""
    s = Shape('flag')
    s.box('wood', (0, 0, 2.6), (.12, .12, 6.4))
    s.box('wood', (.62, 0, 5.55), (1.36, .07, .07), solid=False)
    s.box('gold', (0, 0, 5.95), (.2, .2, .34), 45, solid=False)
    s.sign('ornament', np.array([.72, 0, 4.05]), 1.14, 2.85)
    return s


def blob(s, material, center, size, seed, turn=0.0, lean=0.0):
    """A chipped stone; size: its half axes"""
    rng, center, size = np.random.default_rng(seed), np.asarray(center, float), np.asarray(size, float)
    c, d, ct, st = cos(radians(turn)), sin(radians(turn)), cos(radians(lean)), sin(radians(lean))
    spin = np.array([[c, -d, 0], [d, c, 0], [0, 0, 1]]) @ np.array([[ct, 0, st], [0, 1, 0], [-st, 0, ct]])
    n, rows = 7, (-.72, -.05, .66)
    rings = []
    for z in rows:
        shift = rng.uniform(0, 2 * pi / n)
        w = sqrt(1 - z * z) * 1.12
        rings.append([center + spin @ (size * np.array([w * cos(2 * pi * j / n + shift), w * sin(2 * pi * j / n + shift), z + rng.uniform(-.10, .10)]) * rng.uniform(.84, 1.10)) for j in range(n)])
    low, high = center + spin @ (size * [0, 0, -.97]), center + spin @ (size * [0, 0, .97])
    for j in range(n):
        i = (j + 1) % n
        s.face(material, [low, rings[0][i], rings[0][j]])
        s.face(material, [high, rings[2][j], rings[2][i]])
        for a, b in zip(rings, rings[1:]):
            s.face(material, [a[j], a[i], b[i]])
            s.face(material, [a[j], b[i], b[j]])


def spike(s, base, way, length, radius, seed, material='rift_crystal'):
    """A crystal or a splinter that grows from base in any direction"""
    rng = np.random.default_rng(seed)
    base, way = np.asarray(base, float), np.asarray(way, float) / np.linalg.norm(way)
    side = np.cross(way, [0, 1, 0] if abs(way[1]) < .8 else [1, 0, 0])
    side /= np.linalg.norm(side)
    other = np.cross(way, side)
    ring = [side * cos(2 * pi * k / 5) + other * sin(2 * pi * k / 5) for k in range(5)]
    low = [base + r * radius * .8 for r in ring]
    mid = [base + way * length * rng.uniform(.52, .68) + r * radius for r in ring]
    tip = base + way * length
    for k in range(5):
        j = (k + 1) % 5
        s.face(material, [low[k], low[j], mid[j], mid[k]], [(0, 1), (1, 1), (.86, .36), (.14, .36)])
        s.face(material, [mid[k], mid[j], tip], [(.14, .36), (.86, .36), (.5, 0)])


def make_shard():
    """The first enemy: stones around a crystal heart. One model for each piece of its body; EnemyRig.cpp puts them together.
    The joint of a piece is its origin, it looks to the north"""
    n = 512
    t = dict(size=n, extent=n, tile=True)
    h = fbm(150, 1401, 5, **t)
    web = np.abs(noise(120, 1403, **t) + .45 * noise(50, 1407, **t))
    veins = np.exp(-web / .020) * smooth(-.15, .5, noise(200, 1409, **t))
    save_rgb('shard_stone_basecolor.png', np.array([.30, .27, .33]) * (1 + .30 * h + .10 * noise(4, 1411, **t))[..., None] * (1 - .6 * np.exp(-web / .06))[..., None])
    save_rgb('shard_stone_normal.png', normal_map(h - .5 * np.exp(-web / .05), 2.4))
    save_rgb('shard_stone_emissive.png', veins[..., None] * np.array([.62, .22, 1.0]) + (np.exp(-web / .05) * .14 * (veins > .02))[..., None] * np.array([.4, .1, 1.0]))
    write_material('shard_stone', {'roughness.factor': .82, 'uv.tileU': .8, 'uv.tileV': .8, 'emissive.enable': True, 'emissive.color': [1.0, 1.0, 1.0, 1.0],
                                   'emissive.intensity': 3.6},
                   {'baseColor': 'shard_stone_basecolor.png', 'normal': 'shard_stone_normal.png', 'emissive': 'shard_stone_emissive.png'})
    m = 'shard_stone'
    parts = {name: Shape(f'shard_{name}') for name in ('pelvis', 'chest', 'head', 'arm_l', 'fist_l', 'arm_r', 'fist_r', 'thigh_l', 'shin_l', 'thigh_r', 'shin_r')}
    s = parts['pelvis']
    blob(s, m, (0, 0, .02), (.36, .25, .17), 1)
    blob(s, m, (0, .16, -.10), (.17, .13, .20), 2)
    s = parts['chest']
    blob(s, m, (0, -.03, .18), (.30, .22, .19), 3)                # The belly
    blob(s, m, (0, -.26, .62), (.52, .27, .42), 4, 0, 4)          # The back
    for side in (-1, 1):
        blob(s, m, (side * .36, .12, .74), (.27, .28, .27), 5 + side, 14 * side, 12 * side)
        blob(s, m, (side * .27, .13, .40), (.19, .22, .18), 8 + side, -20 * side)
        blob(s, m, (side * .52, -.10, 1.00), (.27, .27, .20), 11 + side, 0, 18 * side)
        spike(s, (side * .40, -.34, .88), (side * .5, -.7, 1.0), .62, .085, 20 + side)
        spike(s, (side * .20, -.42, .66), (side * .25, -1.0, .75), .50, .075, 23 + side)
    blob(s, m, (0, .10, .98), (.26, .20, .12), 14)
    spike(s, (0, -.36, .98), (0, -.62, 1.0), .82, .10, 26)
    # The heart between the stones
    for way in ((0, 0, 1), (0, 0, -1)):
        spike(s, (0, .22, .60), way, .30, .145, 28)
    s = parts['head']
    blob(s, m, (0, .03, .14), (.20, .21, .20), 31)
    blob(s, m, (0, .17, .02), (.15, .11, .10), 32)
    blob(s, m, (0, .17, .22), (.19, .10, .06), 33)
    for side in (-1, 1):
        spike(s, (side * .085, .205, .135), (side * .35, .25, .05), .10, .030, 34)
        spike(s, (side * .13, -.05, .26), (side * .6, -.5, 1.0), .26, .042, 36)
    for side, k in (('l', -1), ('r', 1)):
        s = parts[f'arm_{side}']
        blob(s, m, (k * .04, 0, .0), (.25, .24, .23), 41 + k, 10 * k)
        blob(s, m, (0, 0, -.34), (.15, .16, .27), 44 + k)
        spike(s, (k * .16, -.02, .12), (k * .8, -.2, .9), .34, .06, 47 + k)
        s = parts[f'fist_{side}']
        blob(s, m, (0, 0, -.18), (.18, .19, .26), 51 + k)
        blob(s, m, (0, .05, -.58), (.27, .27, .25), 54 + k, 25 * k)
        blob(s, m, (k * -.10, .22, -.66), (.15, .13, .14), 57 + k)
        blob(s, m, (k * .14, .18, -.68), (.13, .13, .13), 60 + k)
        spike(s, (k * .15, -.10, -.32), (k * .9, -.5, .7), .30, .055, 63 + k)
        s = parts[f'thigh_{side}']
        blob(s, m, (0, 0, -.18), (.18, .19, .28), 71 + k)
        s = parts[f'shin_{side}']
        blob(s, m, (0, .01, -.16), (.16, .17, .24), 81 + k)
        blob(s, m, (0, .10, -.38), (.19, .28, .10), 84 + k)
        spike(s, (0, .13, -.06), (0, .8, .7), .20, .045, 87 + k)
    for s in parts.values():
        s.save()


PIECES = ('pelvis', 'chest', 'head', 'arm_l', 'fist_l', 'arm_r', 'fist_r', 'thigh_l', 'shin_l', 'thigh_r', 'shin_r')
SIDES = (('l', -1), ('r', 1))


def make_shadow():
    """A wolf of dark splinters. The skeletons of all enemies are in EnemyRig.cpp"""
    n = 512
    t = dict(size=n, extent=n, tile=True)
    h, web = fbm(90, 1501, 5, **t), np.abs(noise(70, 1503, **t) + .5 * noise(30, 1505, **t))
    smoke = np.exp(-web / .05) * smooth(-.1, .5, noise(180, 1507, **t))
    save_rgb('shadow_hide_basecolor.png', np.array([.135, .11, .19]) * (1 + .45 * h + .15 * noise(4, 1509, **t))[..., None])
    save_rgb('shadow_hide_normal.png', normal_map(h, 2.6))
    save_rgb('shadow_hide_emissive.png', smoke[..., None] * np.array([.42, .10, .85]))
    write_material('shadow_hide', {'roughness.factor': .6, 'uv.tileU': 1.2, 'uv.tileV': 1.2, 'emissive.enable': True, 'emissive.color': [1.0, 1.0, 1.0, 1.0],
                                   'emissive.intensity': 2.2},
                   {'baseColor': 'shadow_hide_basecolor.png', 'normal': 'shadow_hide_normal.png', 'emissive': 'shadow_hide_emissive.png'})
    m = 'shadow_hide'
    parts = {name: Shape(f'shadow_{name}') for name in PIECES}
    s = parts['pelvis']
    blob(s, m, (0, .02, -.03), (.29, .165, .185), 101, 90)
    for k, (y, z, size, lean) in enumerate(((-.36, -.02, .17, -28), (-.58, -.14, .19, -32), (-.80, -.25, .14, -20))):    # The tail
        blob(s, m, (0, y, z), (size, .075 - .012 * k, .075 - .008 * k), 103 + k, 90, lean)
    spike(s, (0, -.88, -.28), (0, -1, -.25), .20, .035, 107)
    s = parts['chest']
    blob(s, m, (0, .02, -.05), (.30, .135, .155), 111, 90)
    blob(s, m, (0, .33, -.05), (.31, .19, .245), 112, 90, 4)
    blob(s, m, (0, .56, .10), (.24, .13, .165), 113, 90, -34)
    for k, (y, z, long) in enumerate(((.62, .24, .26), (.46, .20, .30), (.28, .17, .30), (.08, .11, .24), (-.12, .09, .20))):    # The mane
        for side in (-1, 0, 1):
            spike(s, (side * .075, y - .03 * abs(side), z - .05 * abs(side)), (side * .55, -1.0, .75), long * (1 - .2 * abs(side)), .050, 115 + 3 * k + side, m)
    for side in (-1, 1):
        spike(s, (side * .10, .36, .15), (side * .7, -.8, .9), .24, .034, 131 + side)
    spike(s, (0, .18, .15), (0, -.9, 1.0), .26, .036, 134)
    s = parts['head']
    blob(s, m, (0, .07, .02), (.16, .125, .12), 141, 90)
    blob(s, m, (0, .25, -.025), (.15, .068, .058), 142, 90, 8)
    blob(s, m, (0, .21, -.105), (.13, .050, .030), 143, 90, 14)
    for side in (-1, 1):
        spike(s, (side * .075, .02, .10), (side * .25, -.25, 1.0), .20, .045, 145, m)
        spike(s, (side * .105, -.02, -.02), (side * .7, -1.0, .1), .20, .045, 147, m)    # Its cheeks
        spike(s, (side * .066, .165, .048), (side * .45, .55, .12), .060, .024, 149)     # Its eyes
        for k in range(3):
            spike(s, (side * (.052 - .006 * k), .24 + .045 * k, -.055), (0, .1, -1), .042, .009, 151)
    for side, k in SIDES:
        s = parts[f'arm_{side}']
        blob(s, m, (0, .0, -.13), (.080, .125, .23), 161 + k)
        s = parts[f'fist_{side}']
        blob(s, m, (0, 0, -.17), (.050, .062, .22), 164 + k)
        blob(s, m, (0, .055, -.385), (.066, .11, .046), 167 + k)
        spike(s, (0, -.05, -.05), (k * .2, -1, -.5), .15, .028, 170 + k, m)
        s = parts[f'thigh_{side}']
        blob(s, m, (0, .01, -.13), (.092, .175, .25), 173 + k)
        s = parts[f'shin_{side}']
        blob(s, m, (0, -.01, -.16), (.050, .068, .21), 176 + k)
        blob(s, m, (0, .055, -.375), (.064, .11, .046), 179 + k)
        spike(s, (0, -.06, -.04), (k * .2, -1, -.4), .16, .028, 182 + k, m)
    for s in parts.values():
        s.save()


def make_thrower():
    """Tall and thin, with one arm that is much too long"""
    n = 512
    t = dict(size=n, extent=n, tile=True)
    h, web = fbm(130, 1601, 5, **t), np.abs(noise(110, 1603, **t) + .45 * noise(45, 1607, **t))
    layers = np.sin((np.arange(n)[:, None] / n * 2 * pi) * 9 + 2.2 * noise(170, 1605, **t))
    veins = np.exp(-web / .018) * smooth(0, .5, noise(190, 1609, **t))
    save_rgb('thrower_stone_basecolor.png', (np.array([.47, .42, .39]) + .022 * layers[..., None]) * (1 + .30 * h)[..., None] * (1 - .55 * np.exp(-web / .05))[..., None])
    save_rgb('thrower_stone_normal.png', normal_map(h + .05 * layers - .5 * np.exp(-web / .05), 2.2))
    save_rgb('thrower_stone_emissive.png', veins[..., None] * np.array([.80, .16, .72]))
    write_material('thrower_stone', {'roughness.factor': .86, 'uv.tileU': .9, 'uv.tileV': .9, 'emissive.enable': True, 'emissive.color': [1.0, 1.0, 1.0, 1.0],
                                     'emissive.intensity': 3.2},
                   {'baseColor': 'thrower_stone_basecolor.png', 'normal': 'thrower_stone_normal.png', 'emissive': 'thrower_stone_emissive.png'})
    m = 'thrower_stone'
    parts = {name: Shape(f'thrower_{name}') for name in PIECES}
    s = parts['pelvis']
    blob(s, m, (0, 0, .02), (.27, .20, .15), 201)
    blob(s, m, (0, .10, -.12), (.12, .10, .20), 202)
    s = parts['chest']
    blob(s, m, (0, 0, .20), (.21, .17, .22), 203)
    blob(s, m, (.03, -.09, .72), (.37, .24, .40), 204, 0, 5)
    blob(s, m, (.02, .12, .62), (.20, .12, .24), 205)
    blob(s, m, (.44, -.04, 1.06), (.30, .27, .23), 206, 0, 14)
    blob(s, m, (-.40, -.02, 1.02), (.19, .19, .16), 207, 0, -12)
    for k, (x, y, z, long) in enumerate(((.46, -.10, 1.18, .52), (.28, -.24, 1.02, .46), (.56, .04, 1.14, .30), (-.02, -.28, .84, .36), (.18, -.30, .74, .32))):
        spike(s, (x, y, z), (x * .5, -.55, 1.0), long, .065, 208 + k)
    spike(s, (0, .19, .66), (0, .4, 1), .24, .06, 214)
    spike(s, (0, .19, .66), (0, .3, -1), .22, .06, 214)
    s = parts['head']
    blob(s, m, (0, .02, .14), (.15, .19, .21), 221)
    blob(s, m, (0, .10, .32), (.12, .20, .07), 222, 0, 0)
    blob(s, m, (0, .16, .02), (.09, .10, .11), 223)
    spike(s, (0, .185, .20), (0, .5, .05), .09, .055, 224)    # One eye
    for k in SIDES:
        spike(s, (k[1] * .10, -.08, .24), (k[1] * .5, -1, .4), .24, .04, 225, m)
    for side, k in SIDES:
        big = 1.35 if k > 0 else .92
        s = parts[f'arm_{side}']
        blob(s, m, (0, 0, -.02), (.16 * big, .16 * big, .16), 231 + k)
        blob(s, m, (0, 0, -.38), (.105 * big, .11 * big, .31), 234 + k)
        s = parts[f'fist_{side}']
        blob(s, m, (0, 0, -.26), (.115 * big, .12 * big, .33), 237 + k)
        blob(s, m, (0, .02, -.64), (.13 * big, .12 * big, .15), 240 + k)
        for f, x in enumerate((-.11, 0, .11)):    # Its fingers
            blob(s, m, (x * big, .02 - .03 * (f == 1), -.82), (.042 * big, .05 * big, .14), 243 + 3 * f + k)
        blob(s, m, (-k * .12 * big, .10, -.70), (.045 * big, .05 * big, .12), 253 + k)
        if k > 0:
            spike(s, (.13, -.06, -.16), (.8, -.5, .7), .34, .055, 256)
            spike(s, (.13, -.04, -.36), (.8, -.5, .6), .26, .045, 257)
        s = parts[f'thigh_{side}']
        blob(s, m, (0, 0, -.19), (.13, .15, .28), 261 + k)
        s = parts[f'shin_{side}']
        blob(s, m, (0, .01, -.17), (.11, .12, .25), 264 + k)
        blob(s, m, (0, .09, -.39), (.14, .23, .09), 267 + k)
    for s in parts.values():
        s.save()
    s = Shape('thrower_rock')
    blob(s, m, (0, 0, 0), (.29, .27, .25), 271)
    s.save()


def slab(s, material, center, right, up, half, depth, rim=.045):
    """A cut stone plate with sloped edges. right, up: its directions, half: half sizes, it looks to right x up"""
    center, right, up = (np.asarray(v, float) for v in (center, right, up))
    right, up = right / np.linalg.norm(right), up / np.linalg.norm(up)
    out = np.cross(right, up)
    a, b = half
    c = min(a, b) * .42
    outline = [(-a + c, -b), (a - c, -b), (a, -b + c), (a, b - c), (a - c, b), (-a + c, b), (-a, b - c), (-a, -b + c)]
    ring = lambda k, d: [center + right * x * k[0] + up * y * k[1] + out * d for x, y in outline]
    low, high, top = ring((1, 1), 0), ring((1, 1), depth * .55), ring((1 - rim / a, 1 - rim / b), depth)
    flat = lambda pts: [((p - center) @ right / (2 * a) + .5, .5 - (p - center) @ up / (2 * b)) for p in pts]
    s.face(material, top, flat(top))
    s.face(material, low[::-1], flat(low[::-1]))
    for k in range(8):
        j = (k + 1) % 8
        s.face(material, [low[k], low[j], high[j], high[k]], flat([low[k], low[j], high[j], high[k]]))
        s.face(material, [high[k], high[j], top[j], top[k]], flat([high[k], high[j], top[j], top[k]]))


def make_armored():
    """A heavy one behind stone plates with an old ornament. The plates are models of their own, because they break off"""
    n = 512
    t = dict(size=n, extent=n, tile=True)
    h, web = fbm(120, 1701, 5, **t), np.abs(noise(100, 1703, **t) + .5 * noise(40, 1705, **t))
    x, y = np.meshgrid((np.arange(n) + .5) / n * 2 - 1, (np.arange(n) + .5) / n * 2 - 1)
    u, v = np.abs(x), np.abs(y)
    line = lambda d, w: np.exp(-(d / w) ** 4)
    # A border and four pairs of ram's horns around a diamond
    mark = np.maximum(line(np.maximum(u, v) - .84, .022), line(u + v - .30, .024))
    for cx, cy, turn in ((.30, .56, 1), (.56, .30, -1)):
        a, d = np.arctan2(v - cy, u - cx) * turn, np.hypot(u - cx, v - cy)
        mark = np.maximum(mark, line(d - (.10 + .045 * np.mod(a / pi + (0 if turn > 0 else .5), 2)), .020))
    mark *= smooth(-.55, -.1, noise(60, 1707, **t))    # Worn off here and there
    save_rgb('armor_plate_basecolor.png', (np.array([.30, .29, .33]) * (1 + .26 * h)[..., None] * (1 - .5 * np.exp(-web / .03))[..., None]) * (1 - mark[..., None]) + mark[..., None] * np.array([.78, .55, .22]))
    save_rgb('armor_plate_normal.png', normal_map(h - .5 * np.exp(-web / .03) - .7 * mark, 2.0))
    write_material('armor_plate', {'roughness.factor': .52, 'metallic.factor': .35}, {'baseColor': 'armor_plate_basecolor.png', 'normal': 'armor_plate_normal.png'})
    m, p = 'shard_stone', 'armor_plate'
    parts = {name: Shape(f'armored_{name}') for name in PIECES}
    s = parts['pelvis']
    blob(s, m, (0, 0, .02), (.44, .30, .19), 301)
    slab(s, p, (0, .27, -.10), (-1, 0, 0), (0, .10, 1), (.19, .25), .09)
    s = parts['chest']
    blob(s, m, (0, -.03, .20), (.40, .29, .22), 303)
    blob(s, m, (0, -.24, .66), (.66, .34, .44), 304)
    for side in (-1, 1):
        blob(s, m, (side * .42, .14, .76), (.33, .30, .30), 305 + side)
        spike(s, (side * .30, -.44, .92), (side * .4, -.8, 1.0), .46, .08, 309 + side)
        slab(s, p, (side * .27, .40, .62), (-1, -side * .30, 0), (0, -.16, 1), (.24, .32), .10)
        slab(s, p, (side * .62, .02, 1.10), (0, side, 0), (-side * .80, 0, .60), (.30, .25), .10)    # On the shoulders
    blob(s, m, (0, -.02, 1.0), (.34, .26, .14), 314)
    spike(s, (0, -.50, .74), (0, -.9, .8), .50, .09, 316)
    slab(s, p, (0, .33, .22), (-1, 0, 0), (0, .12, 1), (.26, .17), .09)
    s = parts['head']
    blob(s, m, (0, .03, .12), (.21, .21, .19), 321)
    for side in (-1, 1):
        spike(s, (side * .085, .215, .10), (side * .25, .3, .05), .09, .030, 322)
    slab(s, p, (0, .10, .24), (-1, 0, 0), (0, -.62, .78), (.21, .17), .07)
    slab(s, p, (0, .20, -.05), (-1, 0, 0), (0, .25, 1), (.15, .10), .06)
    for side, k in SIDES:
        s = parts[f'arm_{side}']
        blob(s, m, (k * .03, 0, 0), (.28, .27, .25), 331 + k)
        blob(s, m, (0, 0, -.33), (.19, .20, .27), 334 + k)
        s = parts[f'fist_{side}']
        blob(s, m, (0, 0, -.20), (.21, .21, .28), 337 + k)
        blob(s, m, (0, .02, -.60), (.28, .27, .25), 340 + k, 20 * k)
        # The shield on the back of the forearm looks forward when the arm is up
        slab(s, p, (-k * .04, -.20, -.34), (1, 0, 0), (0, 0, 1), (.36, .52), .13)
        s = parts[f'thigh_{side}']
        blob(s, m, (0, 0, -.18), (.22, .22, .29), 343 + k)
        slab(s, p, (k * .03, .19, -.18), (-1, 0, 0), (0, .10, 1), (.15, .20), .07)
        s = parts[f'shin_{side}']
        blob(s, m, (0, .01, -.16), (.19, .20, .25), 346 + k)
        blob(s, m, (0, .10, -.38), (.22, .31, .10), 349 + k)
        slab(s, p, (0, .18, -.14), (-1, 0, 0), (0, .05, 1), (.14, .19), .07)
    for s in parts.values():
        s.save()


def make_drone():
    """A machine of the consortium: four rotors around a flat hull, one red eye with a barrel"""
    n = 512
    t = dict(size=n, extent=n, tile=True)
    grid = np.arange(n) / n
    seam = np.minimum.reduce([np.abs(np.mod(grid * 3, 1) - .5)[None, :] + 0 * grid[:, None], np.abs(np.mod(grid * 2, 1) - .5)[:, None] + 0 * grid[None, :]])
    seam = np.exp(-(seam / .018) ** 2)
    h = fbm(60, 1801, 4, **t)
    save_rgb('drone_metal_basecolor.png', np.array([.62, .65, .70]) * (1 + .10 * h + .04 * noise(3, 1803, **t))[..., None] * (1 - .7 * seam)[..., None])
    save_rgb('drone_metal_normal.png', normal_map(.15 * h - seam, 1.4))
    write_material('drone_metal', {'roughness.factor': .38, 'metallic.factor': .55, 'uv.tileU': 2.0, 'uv.tileV': 2.0},
                   {'baseColor': 'drone_metal_basecolor.png', 'normal': 'drone_metal_normal.png'})
    write_material('drone_light', {'baseColor.color': [.50, .05, .02, 1.0], 'roughness.factor': .3, 'emissive.enable': True, 'emissive.color': [1.0, .10, .03, 1.0],
                                   'emissive.intensity': 5.5}, {})
    m, g = 'drone_metal', 'drone_light'
    parts = {name: Shape(f'drone_{name}') for name in PIECES}

    def hull(s, material, outline, levels):
        """levels: height and scale of the outline"""
        rings = [[np.array([x * k, y * k, z]) for x, y in outline] for z, k in levels]
        s.face(material, rings[-1])
        s.face(material, rings[0][::-1])
        for low, high in zip(rings, rings[1:]):
            for k in range(len(outline)):
                j = (k + 1) % len(outline)
                s.face(material, [low[k], low[j], high[j], high[k]])

    s = parts['pelvis']
    body = [(-.16, -.44), (.16, -.44), (.27, -.16), (.23, .22), (.11, .42), (-.11, .42), (-.23, .22), (-.27, -.16)]
    hull(s, m, body, ((-.13, .62), (-.07, .96), (.05, 1), (.10, .86)))
    s.box(m, (0, -.46, .0), (.10, .16, .08), solid=False)
    for side in (-1, 1):
        s.box(g, (side * .09, -.455, .01), (.05, .03, .03), solid=False)
        s.box(m, (side * .15, .0, -.20), (.03, .46, .03), solid=False)    # It stands on them
        for y in (-.15, .15):
            s.box(m, (side * .15, y, -.15), (.02, .03, .10), solid=False)
    s = parts['chest']
    hull(s, m, [(x * .74, y * .80 - .03) for x, y in body], ((-.02, 1), (.06, .82), (.09, .52)))
    s.box(g, (0, .02, .092), (.035, .26, .012), solid=False)
    spike(s, (0, -.26, .05), (0, -.8, 1), .26, .022, 401, m)
    s = parts['head']
    ball = [(.115 * cos(2 * pi * k / 10), .115 * sin(2 * pi * k / 10)) for k in range(10)]
    hull(s, m, ball, ((-.10, .45), (-.06, .86), (.0, 1), (.06, .86), (.09, .5)))
    s.box(g, (0, .108, .012), (.10, .035, .055), solid=False)
    s.box(m, (0, .20, -.065), (.05, .34, .05), solid=False)
    s.box(m, (0, .36, -.065), (.075, .08, .075), solid=False)
    s.box(g, (0, .402, -.065), (.035, .012, .035), solid=False)
    for name, front in (('arm', 1), ('thigh', -1)):
        rotor = 'fist' if name == 'arm' else 'shin'
        for side, k in SIDES:
            s = parts[f'{name}_{side}']
            end = np.array([k * .42, front * .34, .10])
            long, angle = hypot(end[0], end[1]), degrees(atan2(end[1], end[0]))
            s.box(m, end / 2 - [0, 0, .035], (long + .06, .075, .045), angle, -degrees(atan2(end[2], long)), solid=False)
            hull(s, m, [(end[0] + .055 * cos(2 * pi * q / 8), end[1] + .055 * sin(2 * pi * q / 8)) for q in range(8)], ((-.02, 1), (end[2] - .015, 1)))
            for q in range(12):    # The ring around the rotor
                a = 2 * pi * (q + .5) / 12
                s.box(m, end + [.30 * cos(a), .30 * sin(a), .0], (.026, .158, .055), degrees(a), solid=False)
            s.box(m, end - [0, 0, .035], (.60, .022, .016), angle, solid=False)
            tip = end + .315 * np.array([cos(radians(angle)), sin(radians(angle)), 0])
            s.box(g, tip, (.014, .06, .03), angle, solid=False)
            s = parts[f'{rotor}_{side}']
            hull(s, m, [(.035 * cos(2 * pi * q / 8), .035 * sin(2 * pi * q / 8)) for q in range(8)], ((-.02, 1), (.03, .7)))
            for q in range(3):
                a = 2 * pi * q / 3
                s.box(m, (.15 * cos(a), .15 * sin(a), .008), (.25, .040, .008), degrees(a), solid=False)
    for s in parts.values():
        s.save()


def solids(level):
    """All the boxes of the level that something can bump into: middle, axes, half sizes"""
    found = []
    for e in level.entities.values():
        parts = list(e['Components'].values())
        data = parts[0].get('Transform Data', {})
        place, turn = np.array(data.get('Translate', [0, 0, 0])), radians(data.get('Rotate', [0, 0, 0])[2])
        for c in parts:
            if c['$type'] == 'EditorColliderComponent':
                p, q = np.array(c['ColliderConfiguration'].get('Position', [0, 0, 0])), c['ColliderConfiguration'].get('Rotation', [0, 0, 0, 1])
                own = 2 * atan2(q[2], q[3])
                middle = place[:2] + [p[0] * cos(turn) - p[1] * sin(turn), p[0] * sin(turn) + p[1] * cos(turn)]
                size = c['ShapeConfiguration']['Box']['Configuration']
                found.append((*middle, turn + own, size[0] / 2, size[1] / 2, place[2] + p[2] - size[2] / 2, place[2] + p[2] + size[2] / 2))
    return np.array(found)


# EnemyKind, MaxHealth, height and radius of the body, and for each one: x, y on the map, the way it looks. Up to eight should wake up at once.
ENEMIES = {
    'Shard': (0, 110, 2.2, .6, [(248, 366, 90), (352, 384, 90), (432, 384, 60), (515, 408, 120), (628, 466, 60), (650, 632, 90), (744, 684, 100), (826, 1022, -60),
                                (768, 1014, -80), (700, 1024, -90), (628, 1046, -90)]),
    'Shadow': (1, 42, 1.2, .5, [(772, 716, 110), (780, 708, 120), (778, 726, 100), (884, 902, 20), (893, 896, 0), (902, 898, -10), (890, 909, 10)]),
    'Thrower': (2, 75, 2.2, .55, [(458, 366, 70), (756, 664, 80), (926, 944, 30)]),
    'Armored': (3, 130, 2.3, .75, [(896, 958, 0), (664, 1004, -90), (662, 1062, -90)]),
    'Drone': (4, 55, 0, .5, [(252, 996, -30), (292, 1000, 30), (258, 1026, -40), (288, 1028, 40)])}


def place_enemies(level):
    walls = solids(level)

    def room(x, y):
        z = height_at(x, y)
        near = walls[(walls[:, 5] < z + 2.4) & (walls[:, 6] > z + .4)]
        dx, dy, c, s = x - near[:, 0], y - near[:, 1], np.cos(near[:, 2]), np.sin(near[:, 2])
        return np.hypot(np.maximum(np.abs(dx * c + dy * s) - near[:, 3], 0), np.maximum(np.abs(-dx * s + dy * c) - near[:, 4], 0)).min()

    for name, (kind, health, height, radius, places) in ENEMIES.items():
        # A capsule stands on the ground, a ball is the body of something that flies
        shape = {'ShapeType': 2, 'Capsule': {'Height': height, 'Radius': radius}} if height else {'ShapeType': 0, 'Sphere': {'Radius': radius}}
        for k, (x, y, angle) in enumerate(places):
            spot = at(x, y)
            tries = [spot + r * np.array([cos(a), sin(a)]) for r in np.arange(0, 12, .5) for a in np.linspace(0, 2 * pi, 12, endpoint=False)]
            found = next(p for p in tries if room(*p) > 1.9)
            if hypot(*(found - spot)) > 5:
                print(f'{name} {k + 1} moved by {hypot(*(found - spot)):.1f} m')
            level.add(f'{name} {k + 1}', [
                wrap({'$type': 'NetBindComponent'}), wrap({'$type': 'Multiplayer::NetworkTransformComponent'}),
                wrap({'$type': 'MultiplayerSample::NetworkHealthComponent', 'MaxHealth': float(health)}), wrap({'$type': 'MultiplayerSample::EnemyComponent', 'Kind': kind}),
                ('EditorColliderComponent', {'ColliderConfiguration': {'Position': [0.0, 0.0, height / 2 or .3], 'MaterialSlots': {'Slots': [{'Name': 'Entire object'}]}},
                                             'ShapeConfiguration': shape, 'DebugDrawSettings': {'LocallyEnabled': False}}),
                ('EditorRigidBodyComponent', {'Configuration': {'entityId': '', 'Gravity Enabled': False, 'Kinematic': True, 'Compute Mass': False, 'Mass': 400.0}})],
                (*found, surface(*found) + .02), (0, 0, angle))


def light(level, name, position, color, candela, reach):
    level.add(name, [('AZ::Render::EditorAreaLightComponent', {'Controller': {'Configuration': {
        'LightType': 6, 'Color': color, 'IntensityMode': 1, 'Intensity': float(candela), 'AttenuationRadiusMode': 0, 'AttenuationRadius': float(reach)}}})], position)


VIOLET, WARM, CYAN = [.52, .22, 1.0], [1.0, .55, .22], [.20, .80, 1.0]


def furnish_with_magic(level, on_ground):
    level.add('Mood', [
        ('AZ::Render::EditorPostFxLayerComponent', {}),
        ('AZ::Render::EditorDeferredFogComponent', {'Controller': {'Configuration': {
            'Enabled': True, 'FogColor': [.40, .24, .47], 'FogStartDistance': 25.0, 'FogEndDistance': 800.0, 'FogDensityClamp': .34, 'FogMode': 0,
            'UseNoiseTextureShaderOption': False, 'EnableFogLayerShaderOption': False}}}),
        ('AZ::Render::EditorHDRColorGradingComponent', {'Controller': {'Configuration': {
            'Enabled': True, 'ColorGradingContrast': 8.0, 'ColorGradingPreSaturation': 6.0, 'ColorGradingFilterIntensity': 1.0, 'ColorGradingFilterMultiply': 0.0,
            'SplitToneWeight': .30, 'SplitToneShadowsColor': [.44, .40, .60], 'SplitToneHighlightsColor': [.58, .51, .43]}}})])
    place(level, sky_dome(), (0, 0, 0))
    place(level, rift_sky(), on_ground(*RIFT))
    for k, (x, y, up) in enumerate(((0, 0, 14), (32, 20, 6), (-34, 14, 6), (8, -36, 6))):
        light(level, f'Rift light {k + 1}', on_ground(RIFT[0] + x, RIFT[1] + y, up), VIOLET, 900 if k == 0 else 260, 60 if k == 0 else 34)

    ways = [line[::2] for line in (STREET, STORY, STEPPE_ROAD, POST_PATH, *LANES)]
    from_way = lambda p: min(np.hypot(line[:, 0] - p[0], line[:, 1] - p[1]).min() for line in ways)
    p = lambda x, y: at(x, y)
    growths, spots = [rift_growth(k) for k in range(3)], []

    def clear(q, margin):
        """Next to the ways, never on them"""
        while from_way(q) < margin:
            q = max((q + .5 * np.array([cos(a), sin(a)]) for a in np.linspace(0, 2 * pi, 24, endpoint=False)), key=from_way)
        return q

    for k, (x, y, size) in enumerate(GROWTHS):
        q = clear(p(x, y), (3.6, 4.4, 5.6)[size])
        spots.append((*q, (3.4, 5.5, 9)[size]))
        place(level, growths[size], on_ground(*q), 77 * k, f'growth_{k + 1}')
        light(level, f'Growth light {k + 1}', on_ground(*q, (1.8, 2.6, 4)[size]), VIOLET, (26, 60, 130)[size], (9, 13, 19)[size])
    place(level, ground_cracks('cracks', spots), (0, 0, 0))
    ring = [(RIFT[0] + r * cos(a), RIFT[1] + r * sin(a), 13) for r, a in ((9, .5), (24, 2.2), (27, 3.9), (22, 5.6), (41, 1.3), (42, 4.8))]
    place(level, ground_cracks('cracks_rift', ring), (0, 0, 0))

    stones, steps = [rune_stone(k) for k in range(3)], np.cumsum(np.r_[0, np.hypot(*np.diff(STORY, axis=0).T)])
    first = steps[int(np.argmin(np.hypot(*(STORY - OUTPOST).T)))] + 60
    count = 0
    for d in np.arange(first, steps[-1] - 70, 46):
        n = int(np.searchsorted(steps, d))
        way = STORY[n + 1] - STORY[n]
        way /= hypot(*way)
        side = 1 if count % 2 else -1
        q = STORY[n] + side * 5.4 * np.array([-way[1], way[0]])
        if any(hypot(*(q - c)) < r for c, r in ((BRIDGE, 45), (YURTS, 26), (CIRCLE, 24), (RIFT, 50))) or from_way(q) < 4.6:
            continue
        count += 1
        place(level, stones[count % 3], on_ground(*q), degrees(atan2(way[1], way[0])) + 90 - 25 * side, f'rune_stone_place_{count}')
        light(level, f'Rune light {count}', on_ground(*(q - side * 1.0 * np.array([-way[1], way[0]])), 1.5), CYAN, 9, 7)

    for k in range(8):
        q = CIRCLE + 11.5 * np.array([cos(pi * k / 4 + .3), sin(pi * k / 4 + .3)])
        if from_way(q) > 2.8:
            place(level, stones[k % 3], on_ground(*q), 45 * k + degrees(.3) + 90, f'rune_stone_circle_{k + 1}')

    rocks = [floating_rocks(k) for k in range(2)]
    for k, (x, y, size, up) in enumerate(((650, 452, 1, 17), (560, 492, 1, 19), (300, 440, 1, 26), (436, 300, 0, 12), (240, 300, 0, 17), (905, 950, 1, 13), (820, 830, 1, 10),
                                          (740, 610, 0, 9), (690, 1010, 1, 11), (520, 1060, 1, 15), (610, 960, 1, 14), (760, 985, 0, 6), (505, 395, 0, 24))):
        place(level, rocks[size], on_ground(*p(x, y), up), 50 * k, f'floating_{k + 1}')

    cloth = flag()
    for k, (dx, dy) in enumerate(((-7.5, 34), (7.5, 34), (-7.5, 42), (7.5, 42))):
        place(level, cloth, on_ground(OUTPOST[0] + dx, OUTPOST[1] + dy), 0, f'flag_outpost_{k + 1}')
    for k in range(5):
        a = radians(72 * k + 56)
        place(level, cloth, on_ground(YURTS[0] + 21 * cos(a), YURTS[1] + 21 * sin(a)), degrees(a) + 90, f'flag_yurt_{k + 1}')
        light(level, f'Yurt light {k + 1}', on_ground(YURTS[0] + 12.5 * cos(a - .63), YURTS[1] + 12.5 * sin(a - .63), 2.2), WARM, 18, 10)
    light(level, 'Fire light', on_ground(OUTPOST[0] - 8, OUTPOST[1] - 6, 2.0), [1.0, .45, .14], 45, 16)
    light(level, 'Circle light', on_ground(*CIRCLE, 3.2), CYAN, 70, 24)


# x, y on the map and the size
GROWTHS = [(262, 366, 0), (330, 361, 0), (346, 386, 1), (412, 362, 0), (447, 394, 1), (478, 424, 0), (505, 398, 1), (541, 462, 1), (536, 500, 0), (640, 452, 2), (590, 540, 0),
           (150, 300, 1), (300, 315, 1), (440, 290, 0), (640, 625, 1), (735, 672, 0), (795, 690, 1), (892, 742, 0), (915, 800, 1), (900, 860, 0), (935, 905, 1), (880, 985, 1),
           (820, 1012, 2), (770, 1004, 1), (735, 1030, 2), (690, 1008, 1), (500, 760, 1), (420, 830, 0), (350, 905, 1)]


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

    # Light: a low sun of the dusk in the south-east and the violet sky, which is painted on a dome
    sky = level.add('Sky', [('AZ::Render::EditorImageBasedLightComponent', SKY_LIGHT)], (0, 0, -50))
    level.add('Sun', [
        ('AZ::Render::EditorDirectionalLightComponent', {'Controller': {'Configuration': {
            'Color': [1.0, .66, .44], 'Intensity': 2.1, 'CameraEntityId': '', 'ShadowFarClipDistance': 200.0, 'ShadowmapSize': 'Size2048', 'SplitRatio': .95,
            'ShadowFilterMethod': 1}}})], (0, 0, 0), SUN, parent=sky)

    # The player starts by the bus stop, on its solid floor, and looks at the town
    floor = height_at(*STOP) + .25
    spawn = [level.add(f'Spawn {k + 1}', [], (STOP[0] + 1.6 * k - 2.4, STOP[1] - 1.8, floor + .15), (0, 0, -90)) for k in range(4)]
    place(level, bus_stop(), (STOP[0], STOP[1], floor - .15))

    on_ground = lambda x, y, up=0.0: (x, y, height_at(x, y) + up)
    # x, y, width and height on the map, floors, the way its entrances look, walls
    houses = [(120, 215, 70, 28, (9, 9, 9, 9, 9), 0, 'facade'), (120, 262, 28, 70, (5, 5, 5, 5, 5), 90, 'facade_ochre'),
              (215, 215, 80, 28, (9, 9, 9, 6, 4, 9), 0, 'facade_blue'), (330, 215, 28, 70, (5, 5, 3, 5, 5), 90, 'facade'),
              (385, 222, 76, 28, (9, 9, 9, 9, 7, 9), 0, 'facade_ochre'), (400, 300, 62, 28, (5, 2, 5, 5, 5), 0, 'facade_blue'),
              (495, 215, 28, 66, (9, 9, 9, 9, 9), 90, 'facade'), (560, 225, 70, 28, (5, 5, 5, 3, 2), 0, 'facade_ochre'),
              (363, 398, 64, 22, (5, 5, 3, 5, 5), 180, 'facade_ochre'), (580, 304, 22, 76, (9, 9, 9, 6, 9, 9), -90, 'facade_blue'),
              (536, 392, 64, 20, (5, 5, 5, 5, 4), 0, 'facade'), (266, 296, 38, 20, (2, 2, 2), 0, 'facade_blue')]
    for k, (x, y, w, h, floors, angle, walls) in enumerate(houses):
        length = 12.0 * len(floors)
        c = at(x + w / 2, y + h / 2)
        place(level, house(f'house_{k + 1}', length, floors, 400 + k, walls, k % 2 == 0), on_ground(*c), angle)
        if min(floors) < max(floors):
            a, turn = -length / 2 + 12 * (int(np.argmin(floors)) + .5), radians(angle)
            spot = c + np.array([a * cos(turn) + 13 * sin(turn), a * sin(turn) - 13 * cos(turn)])
            place(level, rubble('rubble_house', 18, 6, 2.6, 21), on_ground(*spot), 40 * k, f'rubble_{k + 1}')

    place(level, road('street', STREET, 5, LANES, 2.0), (0, 0, 0))
    for k, line in enumerate(LANES):
        place(level, road(f'lane_{k + 1}', line, 4.5 if k == 3 else 3.0, [STREET, *(o for o in LANES if o is not line)], marks=k == 3), (0, 0, -.02 - .01 * k))
    furnish_the_town(level, on_ground)
    furnish_the_yards(level, on_ground, houses)
    furnish_the_land(level, on_ground)
    furnish_with_magic(level, on_ground)

    top = 4.6 + 9
    place(level, viaduct('viaduct_west', 522, (1,)), (*at(88, 440), top))
    place(level, viaduct('viaduct_east', 110, (0,), True), (*at(690, 440), height_at(*at(842, 440)) + 9))
    on_deck = lambda x, y=0.0: (at(88 + x, 440)[0], at(0, 440)[1] + y, top + .06)
    wrecks = car('car_paint'), car('car_red')
    for k, (x, y, a) in enumerate(((60, 3, 5), (190, -3.4, 172), (215, 3, 24), (330, -3, 180), (402, 2.6, 8), (440, 3.2, -14), (468, -2.8, 200), (488, 1.2, 60))):
        place(level, wrecks[k % 2], on_deck(x, y), a, f'car_deck_{k + 1}')
    place(level, bus(), on_deck(500, -3), 12, 'bus_deck')
    place(level, rubble('rubble_break', 34, 17, 7.5, 22), on_ground(*BREAK))
    place(level, bridge(), (BRIDGE[0], BRIDGE[1], BRIDGE_TOP), degrees(BRIDGE_ANGLE))
    place(level, outpost(), on_ground(*OUTPOST))
    place(level, camp(), on_ground(*OUTPOST))
    for k, (x, y, a) in enumerate(((-12, 11, 10), (-13, 3, -6), (11, 12, 80))):
        place(level, tent(), on_ground(OUTPOST[0] + x, OUTPOST[1] + y), a, f'tent_{k + 1}')
    along, over = np.array([cos(BRIDGE_ANGLE), sin(BRIDGE_ANGLE)]), np.array([-sin(BRIDGE_ANGLE), cos(BRIDGE_ANGLE)])
    on_bridge = lambda x, y: (*(BRIDGE + along * x + over * y), BRIDGE_TOP + .05)
    place(level, truck(), on_bridge(6, 2.7), degrees(BRIDGE_ANGLE) + 7, 'truck_bridge')
    place(level, wrecks[1], on_bridge(-14, -2.9), degrees(BRIDGE_ANGLE) - 12, 'car_bridge')
    for k, (x, y, a) in enumerate(((-22, 2.8, 84), (-1, -3, 96), (18, -2.6, 80), (26, 2.9, 95))):
        place(level, barrier(), on_bridge(x, y), degrees(BRIDGE_ANGLE) + a, f'barrier_bridge_{k + 1}')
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
        p = STREET[n] + side * 7.7 * np.array([-way[1], way[0]])
        place(level, post, on_ground(*p), degrees(atan2(way[1], way[0])) - 90 * side, f'lamp_{k + 1}')
        light(level, f'Lamp light {k + 1}', on_ground(*(p - side * 1.6 * np.array([-way[1], way[0]])), 6.1), WARM, 220, 18)

    place_enemies(level)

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


SKY_IMAGES = {f'{kind}ImageAsset': asset(f'{ZONE}/sky_iblglobalcm.png', sub_id, f'{ZONE}/sky_ibl{kind}.png.streamingimage')
              for kind, sub_id in (('specular', 2000), ('diffuse', 3000))}
SKY_LIGHT = {'Controller': {'Configuration': {**SKY_IMAGES, 'exposure': .6}}, **SKY_IMAGES, 'exposure': .6}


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
    make_facade('facade_ochre', (.62, .42, .29), (.74, .66, .54), 311)
    make_facade('facade_blue', (.70, .70, .67), (.24, .45, .56), 313)
    make_signs()
    make_mosaic()
    make_building_materials()
    make_far_facade()
    make_sky()
    make_rift()
    make_banner()
    make_crystal()
    make_shard()
    make_shadow()
    make_thrower()
    make_armored()
    make_drone()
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
