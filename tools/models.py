"""Write the 3D models of the logos as OBJ files, built from cubes.

Usage: models.py [model ...]    (default: all models)

Each model is a function that returns a set of cubes: x to the right, y up, z to the viewer. The files
in assets/models can be opened in Blender. tools/render_models.py turns them into pictures.
"""
import math
import sys
from pathlib import Path

OUTPUT_DIR = Path(__file__).resolve().parent.parent / "assets" / "models"

def rgb(color):
    return (color >> 16, color >> 8 & 255, color & 255)

class Model(dict):
    def box(s, x, y, z, w, h, d, c):
        for i in range(x, x + w):
            for j in range(y, y + h):
                for k in range(z, z + d): s[i, j, k] = c
        return s
    def art(s, rows, colors, x, y, z, d=1):
        """Pixel art, with the first row on top"""
        for j, row in enumerate(rows):
            for i, ch in enumerate(row):
                if ch in colors: s.box(x + i, y + len(rows) - 1 - j, z, 1, 1, d, colors[ch])
        return s
    def round(s, x, y, z, w, h, d, c):
        s.box(x, y, z, w, h, d, c)
        for i in (x, x + w - 1):
            for j in (y, y + h - 1):
                for k in range(z, z + d): s.pop((i, j, k), None)
        return s


AMBER, CREAM, INK, RED, GREEN, BLUE = 0xffbe3c, 0xf6efe0, 0x20223c, 0xe8483f, 0x4cb050, 0x3f7cf0

def python():
    m = Model().round(0, 0, 0, 17, 14, 3, 0x5a6bb0).box(1, 1, 3, 15, 9, 1, 0x17303c)
    m.round(0, 10, 3, 17, 4, 1, 0x7f92d8).box(0, 10, 3, 17, 1, 1, 0x7f92d8)
    for i, c in enumerate((RED, AMBER, GREEN)): m.box(2 + 2 * i, 11, 4, 1, 1, 1, c)
    m.art(["##...", ".##..", "..##.", ".##..", "##..."], {"#": AMBER}, 3, 3, 4)
    return m.box(9, 3, 4, 5, 1, 1, CREAM)
def doom():
    """The letters of the logo: steel in front, glowing sides, and long outer legs"""
    m = Model()
    rows = DOOM
    steel = [0xc4d4e8, 0xa9bdd8, 0x8fa6c8, 0x7890b8, 0x6680aa, 0x5c749c, 0x6680aa, 0x7890b8, 0x8fa6c8, 0xa9bdd8, 0x8fa6c8, 0x7890b8, 0x6680aa]
    fire = [0xffd84a, 0xffc83c, 0xffb42e, 0xff9c24, 0xff841e, 0xf56c1a, 0xe85818, 0xd84616, 0xc83814, 0xb42c12, 0xa42410, 0x941e10, 0x841a10]
    for j, row in enumerate(rows):
        for i, ch in enumerate(row):
            if ch == "#": m.box(i, len(rows) - 1 - j, 0, 1, 1, 4, fire[j]).box(i, len(rows) - 1 - j, 4, 1, 1, 1, steel[j])
    return m
DOOM = [a + "." + b + "." + b + "." + c for a, b, c in zip(
    ["####.", "#####", "##.##", "##.##", "##.##", "##.##", "##.##", "##.##", "#####", "####.", "##...", "#....", "#...."],
    [".###.", "#####", "##.##", "##.##", "##.##", "##.##", "##.##", "##.##", "#####", ".###.", ".....", ".....", "....."],
    ["##...##", "###.###", "#######", "#######", "##.#.##", "##...##", "##...##", "##...##", "##...##", ".#...##", ".....##", "......#", "......#"])]
def gameboy():
    m = Model().round(0, 0, 0, 12, 18, 4, 0xe4e2dc).round(1, 9, 4, 10, 8, 1, 0x6c7088)
    m.box(3, 10, 5, 6, 6, 1, 0x8fce3c).art(["l.....", "ll...."], {"l": 0xc4ee78}, 3, 14, 5)
    m.box(1, 14, 5, 1, 1, 1, RED)
    m.box(2, 4, 4, 1, 3, 1, INK).box(1, 5, 4, 3, 1, 1, INK)
    m.box(9, 6, 4, 2, 2, 1, 0xd03468).box(6, 4, 4, 2, 2, 1, 0xd03468)
    return m.box(3, 1, 4, 2, 1, 1, 0x9a9cac).box(6, 1, 4, 2, 1, 1, 0x9a9cac)
def nes():
    m = Model().round(4, 5, 0, 12, 13, 3, 0x9a9cb0).box(6, 8, 3, 8, 9, 1, RED).box(7, 14, 4, 6, 1, 1, CREAM)
    m.box(7, 12, 4, 4, 1, 1, CREAM)
    m.round(0, 0, 5, 19, 9, 3, 0xdcdce4).box(1, 1, 8, 17, 6, 1, 0x2e3048)
    m.box(3, 2, 9, 1, 3, 1, CREAM).box(2, 3, 9, 3, 1, 1, CREAM)
    m.box(7, 3, 9, 1, 1, 1, 0x9a9cb0).box(9, 3, 9, 1, 1, 1, 0x9a9cb0)
    return m.box(11, 2, 9, 2, 2, 1, RED).box(14, 2, 9, 2, 2, 1, RED)
def settings():
    m = Model()
    for x in range(17):
        for y in range(17):
            dx, dy = x - 8, y - 8; r = math.hypot(dx, dy); a = math.degrees(math.atan2(dy, dx)) % 45
            if 2.6 < r <= 6.3 or (6 < r < 8.7 and (a < 14 or a > 31)): m.box(x, y, 0, 1, 1, 4, AMBER)
            if 2.6 < r < 4.7: m.box(x, y, 4, 1, 1, 1, 0xf08a28)
            if r <= 2.6: m.box(x, y, 0, 1, 1, 4, BLUE)
    return m
def about():
    m = Model().round(0, 0, 0, 14, 14, 4, BLUE)
    return m.art([".ww.", ".ww.", "....", "www.", ".ww.", ".ww.", ".ww.", ".ww.", "wwww"], {"w": CREAM}, 5, 2, 4, 2)
def video():
    """The board that is clapped in front of a camera, with a button to play"""
    m = Model().round(0, 0, 0, 17, 11, 3, 0x3a3f66).box(0, 9, 0, 17, 3, 3, INK)
    for x in range(17):
        for y in range(3):
            if (x + y) % 6 < 3: m.box(x, 9 + y, 0, 1, 1, 3, CREAM)
            if (x - y) % 6 < 3: m.box(x, 13 + y + x // 6, 0, 1, 1, 3, CREAM)
            else: m.box(x, 13 + y + x // 6, 0, 1, 1, 3, INK)
    m.box(0, 12, 0, 2, 1, 3, 0x9a9cb0)
    return m.art(["##.....", "####...", "######.", "#######", "######.", "####...", "##....."], {"#": AMBER}, 5, 1, 3)
def pc():
    """A desktop computer with a prompt on its screen, on top of its case with two drives"""
    case, dark = 0xe4dcc4, 0xa8a088
    m = Model().round(0, 0, 0, 19, 5, 7, case).box(1, 3, 7, 8, 1, 1, INK).box(1, 1, 7, 8, 1, 1, INK)
    m.box(11, 1, 7, 1, 3, 1, dark).box(13, 1, 7, 1, 3, 1, dark).box(16, 3, 7, 1, 1, 1, GREEN).box(16, 1, 7, 1, 1, 1, RED)
    m.box(6, 5, 1, 7, 1, 4, dark)
    m.round(1, 6, 0, 17, 13, 6, case).box(3, 8, 6, 13, 9, 1, 0x14283c)
    return m.art(["#......", ".#.....", "..#....", ".#.....", "#...###"], {"#": 0x7ef08c}, 5, 10, 7)
def snake():
    m = Model()
    g, l = 0x3fae48, 0x7ed45c
    path = [(x, 1) for x in range(13, 1, -1)] + [(1, 2), (1, 3), (1, 4)] + [(x, 5) for x in range(2, 12)] + [(12, 6), (12, 7), (12, 8)]
    for i, (x, y) in enumerate(path): m.box(x, y - 1, 0, 2, 2, 4, l if i // 2 % 3 == 0 else g)
    m.round(5, 9, -1, 9, 6, 6, g).box(6, 13, 5, 2, 2, 1, CREAM).box(11, 13, 5, 2, 2, 1, CREAM)
    m.box(7, 13, 6, 1, 1, 1, INK).box(11, 13, 6, 1, 1, 1, INK).box(9, 9, 5, 1, 1, 3, RED)
    m.round(0, 8, 0, 4, 4, 4, RED).box(1, 12, 1, 1, 1, 1, 0x7a4a2a).box(2, 12, 1, 2, 1, 1, l)
    return m
def g2048():
    m = Model().round(0, 0, 0, 17, 17, 2, 0x4a5494)
    D = {"2": ["##.", "..#", ".#.", "#..", "###"], "0": ["###", "#.#", "#.#", "#.#", "###"], "4": ["#.#", "#.#", "###", "..#", "..#"], "8": ["###", "#.#", "###", "#.#", "###"]}
    for ch, x, y, c in (("2", 1, 9, 0x3a86c8), ("0", 9, 9, 0x2ba3a3), ("4", 1, 1, 0x35a862), ("8", 9, 1, 0xe8882c)):
        m.round(x, y, 2, 7, 7, 2, c).art(D[ch], {"#": 0xffffff}, x + 2, y + 1, 4)
    return m
def blocks():
    m = Model()
    for col, row, c in ((0, 0, 0xe05aa8), (1, 0, 0x4cb050), (2, 0, 0x4cb050), (0, 1, 0xe05aa8), (2, 1, BLUE), (3, 0, BLUE), (3, 1, BLUE), (1, 2, AMBER), (0, 3, AMBER), (0, 2, AMBER)):
        light = sum(int(v + (255 - v) * .4) << s for v, s in zip(rgb(c), (16, 8, 0)))
        m.box(col * 4, row * 4, 0, 4, 4, 4, c).box(col * 4, row * 4 + 3, 3, 4, 1, 1, light).box(col * 4, row * 4, 3, 1, 4, 1, light)
    return m
def mine():
    m = Model(); c = 7
    for x in range(15):
        for y in range(15):
            for z in range(15):
                p = (x - c, y - c, z - c); r = math.sqrt(sum(v * v for v in p))
                if r <= 5.4: m[x, y, z] = 0x565c86 if p[1] - p[0] + p[2] > 5 else 0x3f4468
                elif sum(abs(v) <= .5 for v in p) == 2: m[x, y, z] = RED
    for a in (-4, 4):
        for b in (-4, 4): m.box(c + a, c + b, c, 1, 1, 1, RED)
    return m.box(4, 9, 11, 2, 2, 1, CREAM)
def ttt():
    m = Model().round(0, 0, 0, 17, 17, 2, 0x2c3a6c)
    for i in (5, 11): m.box(i, 0, 2, 1, 17, 1, 0x2fc4a8).box(0, i, 2, 17, 1, 1, 0x2fc4a8)
    X, O = ["##.##", ".###.", "..#..", ".###.", "##.##"], [".###.", "#...#", "#...#", "#...#", ".###."]
    for s, x, y in ((X, 0, 2), (O, 2, 2), (O, 1, 1), (X, 2, 0)):
        m.art(s, {"#": AMBER if s is X else 0xff6a4c}, 6 * x, 6 * y, 2, 1)
    return m
def frog():
    g, l, b = 0x5fb332, 0xa8d84c, 0xe0355a
    m = Model().box(4, 2, 1, 8, 4, 6, g).box(5, 2, 7, 6, 4, 1, l)
    m.box(2, 0, 2, 4, 2, 7, g).box(10, 0, 2, 4, 2, 7, g)
    m.round(1, 6, 0, 14, 8, 8, g).box(2, 14, 3, 4, 2, 4, g).box(10, 14, 3, 4, 2, 4, g)
    m.box(1, 11, -1, 14, 2, 10, b).box(-1, 9, 0, 2, 3, 2, b)
    m.box(3, 9, 8, 4, 2, 1, CREAM).box(9, 9, 8, 4, 2, 1, CREAM).box(5, 9, 9, 1, 2, 1, INK).box(10, 9, 9, 1, 2, 1, INK)
    return m.box(4, 7, 8, 8, 1, 1, 0x2f7024)

# The tiger
O, K, W, P, Y, N = 0xf5822a, 0x221820, 0xfff4e0, 0xe88a80, 0xffd42e, 0xd4485a
def tiger():
    """The logo: a head from ellipsoids, with smaller cubes than the icons"""
    m = Model()
    def e(p, c, r): return sum(((a - b) / s) ** 2 for a, b, s in zip(p, c, r))
    for x in range(-22, 22):
        for y in range(-17, 21):
            for z in range(-13, 19):
                u = abs(x + .5); p = (u, y, z)
                skull = e(p, (0, 0, 0), (15.5, 13.5, 12)) < 1
                cheek = e(p, (10.5, -5, 0), (7, 7, 8)) < 1 or e(p, (15, -7, -1), (4, 4, 4)) < 1
                muzzle = e(p, (3.8, -6.5, 10), (5.2, 4.2, 5.5)) < 1
                chin = e(p, (0, -11, 8), (4.5, 3, 5)) < 1
                bridge = e(p, (0, 0, 9), (2.8, 7.5, 5)) < 1
                nose = u < 3.2 - max(0, -3 - y) * .8 and -5 <= y <= -3 and 11 < z < 16
                ear = e(p, (10.5, 11.5, -1), (4.6, 5, 2.6)) < 1
                if not (skull or cheek or muzzle or chin or bridge or nose or ear): continue
                socket = e(p, (7, 1.5, z), (4.2, 3.2, 1)) < 1
                if socket and z > 8: continue # Flat behind the eyes, so that they keep their shape
                c = O
                if cheek and y < -4 or y < -9: c = W
                front = z > 3
                if front and not bridge:
                    if e(p, (6.5, 5.5, z), (3.6, 2.6, 1)) < 1 or e(p, (7.5, -1.5, z), (4, 2, 1)) < 1: c = W
                    if socket: c = K
                    if 5 <= u < 10 and 0 <= y < min(.5 + (u - 4) * .5, 3): c = K if 7 <= u < 8 else Y
                # Stripes: arcs on the forehead, and bands around the sides
                if skull and front and y > 7 and u < 6.5 and (y - int(u * .4)) in (8, 11): c = K
                if skull and y > 5 and u < 1 and front: c = K
                if (skull or cheek) and not front | (y < -14) and (y + int(u * .3)) % 5 < 2: c = K
                if front and u > 11 and (y + int(u * .5)) % 4 < 1.5 and y < 9: c = K
                if ear and not skull: c = K if y > 14 or z < -2 else P if z >= 0 and e(p, (10.5, 11.5, z), (2.6, 2.8, 1)) < 1 else O
                if muzzle or chin: c = W
                if muzzle and u > 4 and (y, int(u)) in ((-6, 5), (-8, 6), (-6, 7)): c = K
                if muzzle and y == -9 and u < 6 or muzzle and u < 1 and -9 < y < -5: c = K
                if bridge and not muzzle and y > -4: c = O
                if nose: c = N
                m[x, y, z] = c
    return m

# The name

L=dict(G=".#####,##....,##....,##.###,##..##,##..##,.####.",A=".####.,##..##,##..##,######,##..##,##..##,##..##",M="##...##,###.###,#######,##.#.##,##...##,##...##,##...##",E="#####,##...,##...,####.,##...,##...,#####",T="######,..##..,..##..,..##..,..##..,..##..,..##..",I="##,##,##,##,##,##,##",R="#####.,##..##,##..##,#####.,##.##.,##..##,##..##")
CR=[0xffffff,0xfff6e2,0xfbead0,0xf2dcb8,0xe8cda0,0xdcbc88,0xcfa972]
AM=[0xffd84a,0xffc53c,0xffb12e,0xff9c24,0xfb861e,0xf0701a,0xe05c16]
def wordmark(depth=4, text="GAMETIGER"):
    m=Model();x=0
    for i,ch in enumerate(text):
        rows=L[ch].split(',')
        for j,row in enumerate(rows):
            for k,c in enumerate(row):
                if c=='#':
                    col=(CR if i<4 else AM)[j]
                    m.box(x+k,6-j,0,1,1,depth-1,0xa8906c if i<4 else 0xb8481a); m[x+k,6-j,depth-1]=col
        x+=len(rows[0])+1
    return m

MODELS = {
    "python": python, "doom": doom, "gameboy": gameboy, "nes": nes, "settings": settings, "about": about, "video": video, "pc": pc,
    "snake": snake, "g2048": g2048, "tetris": blocks, "mine": mine, "ttt": ttt, "ninjafrog": frog,
    "wordmark": wordmark, "tiger": tiger,
}

SIDES = [ # Direction, and the corners counterclockwise from outside
    ((1, 0, 0), ((1, 0, 0), (1, 1, 0), (1, 1, 1), (1, 0, 1))), ((-1, 0, 0), ((0, 0, 0), (0, 0, 1), (0, 1, 1), (0, 1, 0))),
    ((0, 1, 0), ((0, 1, 0), (0, 1, 1), (1, 1, 1), (1, 1, 0))), ((0, -1, 0), ((0, 0, 0), (1, 0, 0), (1, 0, 1), (0, 0, 1))),
    ((0, 0, 1), ((0, 0, 1), (1, 0, 1), (1, 1, 1), (0, 1, 1))), ((0, 0, -1), ((0, 0, 0), (0, 1, 0), (1, 1, 0), (1, 0, 0))),
]

def write(name, model):
    """Only the outer faces, grouped by color. Kd has the sRGB values of the color."""
    vertices, faces = {}, {}
    for (x, y, z), color in sorted(model.items()):
        for number, ((dx, dy, dz), corners) in enumerate(SIDES, 1):
            if (x + dx, y + dy, z + dz) not in model:
                points = [vertices.setdefault((x + a, y + b, z + c), len(vertices) + 1) for a, b, c in corners]
                faces.setdefault(color, []).append("f " + " ".join("%d//%d" % (point, number) for point in points))
    lines = ["# Generated by tools/models.py", "mtllib %s.mtl" % name, "o " + name]
    lines += ["v %d %d %d" % vertex for vertex in vertices] + ["vn %d %d %d" % side for side, _ in SIDES]
    for color in sorted(faces):
        lines += ["usemtl c%06x" % color] + faces[color]
    (OUTPUT_DIR / (name + ".obj")).write_text("\n".join(lines) + "\n")
    materials = ["newmtl c%06x\nKd %.4f %.4f %.4f\n" % ((color,) + tuple(v / 255 for v in rgb(color))) for color in sorted(faces)]
    (OUTPUT_DIR / (name + ".mtl")).write_text("# Generated by tools/models.py\n" + "\n".join(materials))
    print("%s: %d cubes, %d faces, %d colors" % (name, len(model), sum(map(len, faces.values())), len(faces)))

if __name__ == "__main__":
    OUTPUT_DIR.mkdir(parents=True, exist_ok=True)
    for name in sys.argv[1:] or MODELS:
        if name not in MODELS:
            sys.exit("Unknown model: " + name)
        write(name, MODELS[name]())
