"""Bake the directional space background into six faces of a cube."""
import math
from pathlib import Path
import random
import struct

SIZE = 192
ROOT = Path(__file__).resolve().parents[1]
FACES = (
    lambda u, v: (1, -v, -u),
    lambda u, v: (-1, -v, u),
    lambda u, v: (u, 1, v),
    lambda u, v: (u, -1, -v),
    lambda u, v: (u, -v, 1),
    lambda u, v: (-u, -v, -1),
)
def dot(a, b):
    return sum(x*y for x,y in zip(a,b))


def unit(v):
    magnitude = math.sqrt(dot(v,v))
    return tuple(axis/magnitude for axis in v)


def diffuse(ray):
    x,y,z = ray
    glow = math.exp(-3.8*(1-.55*x-.18*y-.815*z))
    dust = math.exp(-34*(y+.17*x+.24*z)**2) * (.44+.30*x+.25*z)
    return (5+int(glow*14+dust*5), 10+int(glow*27+dust*10),
            20+int(glow*38+dust*17), 255)


def bake():
    rng = random.Random(168)
    stars = []
    for _ in range(1550):
        azimuth = rng.uniform(-math.pi,math.pi)
        y = rng.uniform(-1,1)
        radius = math.sqrt(1-y*y)
        light = rng.randint(142,201) if rng.random()<.05 else rng.randint(33,113)
        stars.append(((math.sin(azimuth)*radius,y,math.cos(azimuth)*radius), light))
    with (ROOT / "assets/sky.bin").open("wb") as stream:
        stream.write(struct.pack("<4sHH",b"BCS2",SIZE,len(stars)))
        for face in FACES:
            pixels = bytearray()
            for y in range(SIZE):
                for x in range(SIZE):
                    u,v = (x+.5)*2/SIZE-1, (y+.5)*2/SIZE-1
                    pixels.extend(diffuse(unit(face(u,v))))
            stream.write(pixels)
        for ray,light in stars:
            stream.write(struct.pack("<3f4B",*ray,light,light,min(255,light+18),255))


if __name__ == "__main__":
    bake()
