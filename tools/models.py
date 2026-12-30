"""Write the 3D models of the firmware logos and icons as OBJ files, built from cubes.

Usage: models.py [model ...]    (default: all models)

The files in assets/models can be opened in Blender. sdk/tools/render_models.py turns them
into pictures.
"""
import math
import sys
from pathlib import Path

ROOT_DIR = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT_DIR / "sdk" / "tools"))
from objmodel import AMBER, BLUE, CREAM, Model, write  # noqa: E402

OUTPUT_DIR = ROOT_DIR / "assets" / "models"


def settings():
    m = Model()
    for x in range(17):
        for y in range(17):
            dx, dy = x - 8, y - 8
            r = math.hypot(dx, dy)
            a = math.degrees(math.atan2(dy, dx)) % 45
            if 2.6 < r <= 6.3 or (6 < r < 8.7 and (a < 14 or a > 31)):
                m.box(x, y, 0, 1, 1, 4, AMBER)
            if 2.6 < r < 4.7:
                m.box(x, y, 4, 1, 1, 1, 0xf08a28)
            if r <= 2.6:
                m.box(x, y, 0, 1, 1, 4, BLUE)
    return m


def about():
    m = Model().round(0, 0, 0, 14, 14, 4, BLUE)
    return m.art([".ww.", ".ww.", "....", "www.", ".ww.", ".ww.", ".ww.", ".ww.", "wwww"], {"w": CREAM}, 5, 2, 4, 2)


# The tiger
O, K, W, P, Y, N = 0xf5822a, 0x221820, 0xfff4e0, 0xe88a80, 0xffd42e, 0xd4485a


def tiger():
    """The logo: a head from ellipsoids, with smaller cubes than the icons"""
    m = Model()

    def e(p, c, r):
        return sum(((a - b) / s) ** 2 for a, b, s in zip(p, c, r))

    for x in range(-22, 22):
        for y in range(-17, 21):
            for z in range(-13, 19):
                u = abs(x + .5)
                p = (u, y, z)
                skull = e(p, (0, 0, 0), (15.5, 13.5, 12)) < 1
                cheek = e(p, (10.5, -5, 0), (7, 7, 8)) < 1 or e(p, (15, -7, -1), (4, 4, 4)) < 1
                muzzle = e(p, (3.8, -6.5, 10), (5.2, 4.2, 5.5)) < 1
                chin = e(p, (0, -11, 8), (4.5, 3, 5)) < 1
                bridge = e(p, (0, 0, 9), (2.8, 7.5, 5)) < 1
                nose = u < 3.2 - max(0, -3 - y) * .8 and -5 <= y <= -3 and 11 < z < 16
                ear = e(p, (10.5, 11.5, -1), (4.6, 5, 2.6)) < 1
                if not (skull or cheek or muzzle or chin or bridge or nose or ear):
                    continue
                socket = e(p, (7, 1.5, z), (4.2, 3.2, 1)) < 1
                if socket and z > 8:
                    continue  # Flat behind the eyes, so that they keep their shape
                c = O
                if cheek and y < -4 or y < -9:
                    c = W
                front = z > 3
                if front and not bridge:
                    if e(p, (6.5, 5.5, z), (3.6, 2.6, 1)) < 1 or e(p, (7.5, -1.5, z), (4, 2, 1)) < 1:
                        c = W
                    if socket:
                        c = K
                    if 5 <= u < 10 and 0 <= y < min(.5 + (u - 4) * .5, 3):
                        c = K if 7 <= u < 8 else Y
                # Stripes: arcs on the forehead, and bands around the sides
                if skull and front and y > 7 and u < 6.5 and (y - int(u * .4)) in (8, 11):
                    c = K
                if skull and y > 5 and u < 1 and front:
                    c = K
                if (skull or cheek) and not front | (y < -14) and (y + int(u * .3)) % 5 < 2:
                    c = K
                if front and u > 11 and (y + int(u * .5)) % 4 < 1.5 and y < 9:
                    c = K
                if ear and not skull:
                    c = K if y > 14 or z < -2 else P if z >= 0 and e(p, (10.5, 11.5, z), (2.6, 2.8, 1)) < 1 else O
                if muzzle or chin:
                    c = W
                if muzzle and u > 4 and (y, int(u)) in ((-6, 5), (-8, 6), (-6, 7)):
                    c = K
                if muzzle and y == -9 and u < 6 or muzzle and u < 1 and -9 < y < -5:
                    c = K
                if bridge and not muzzle and y > -4:
                    c = O
                if nose:
                    c = N
                m[x, y, z] = c
    return m


# The name
L = dict(
    G=".#####,##....,##....,##.###,##..##,##..##,.####.",
    A=".####.,##..##,##..##,######,##..##,##..##,##..##",
    M="##...##,###.###,#######,##.#.##,##...##,##...##,##...##",
    E="#####,##...,##...,####.,##...,##...,#####",
    T="######,..##..,..##..,..##..,..##..,..##..,..##..",
    I="##,##,##,##,##,##,##",
    R="#####.,##..##,##..##,#####.,##.##.,##..##,##..##",
)
CR = [0xffffff, 0xfff6e2, 0xfbead0, 0xf2dcb8, 0xe8cda0, 0xdcbc88, 0xcfa972]
AM = [0xffd84a, 0xffc53c, 0xffb12e, 0xff9c24, 0xfb861e, 0xf0701a, 0xe05c16]


def wordmark(depth=4, text="GAMETIGER"):
    m = Model()
    x = 0
    for i, ch in enumerate(text):
        rows = L[ch].split(",")
        for j, row in enumerate(rows):
            for k, c in enumerate(row):
                if c == "#":
                    col = (CR if i < 4 else AM)[j]
                    m.box(x + k, 6 - j, 0, 1, 1, depth - 1, 0xa8906c if i < 4 else 0xb8481a)
                    m[x + k, 6 - j, depth - 1] = col
        x += len(rows[0]) + 1
    return m


MODELS = {
    "settings": settings,
    "about": about,
    "wordmark": wordmark,
    "tiger": tiger,
}

if __name__ == "__main__":
    for name in sys.argv[1:] or MODELS:
        if name not in MODELS:
            sys.exit("Unknown model: " + name)
        write(OUTPUT_DIR, name, MODELS[name]())
