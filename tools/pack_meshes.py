"""Pack the triangulated Solid Craft OBJ and MTL exports for the Vita renderer."""
from pathlib import Path
from math import hypot
import struct

ROOT = Path(__file__).resolve().parents[1]
MODELS = ROOT / "art/models"
MESHES = ("cutter", "raider", "barge", "station", "cache", "beacon",
          "pulse", "needle", "kite", "planet", "moon")


def material_colors(path):
    colors = {}
    for line in path.read_text().splitlines():
        fields = line.split()
        if fields and fields[0] == "newmtl":
            material = fields[1]
        if fields and fields[0] == "Kd":
            colors[material] = tuple(round(float(c)*255) for c in fields[1:4])
    return colors


def point_in_game_axes(fields):
    x, y, z = map(float, fields)
    return (x, z, y)


def flat_normal(a, b, c):
    x, y, z = (u-v for u,v in zip(b,a))
    p, q, r = (u-v for u,v in zip(c,a))
    normal = (y*r-z*q, z*p-x*r, x*q-y*p)
    magnitude = hypot(*normal)
    if magnitude <= 1e-8:
        return None
    return tuple(n/magnitude for n in normal)


def mesh(name):
    colors = material_colors(MODELS / f"{name}.mtl")
    vertices, faces = [], []
    for line in (MODELS / f"{name}.obj").read_text().splitlines():
        fields = line.split()
        if not fields:
            continue
        if fields[0] == "v":
            vertices.append(point_in_game_axes(fields[1:4]))
        elif fields[0] == "usemtl":
            color = colors[fields[1]]
        elif fields[0] == "f":
            if len(fields) != 4:
                raise ValueError(f"{name} must be triangulated")
            a, b, c = (int(field.split("/")[0])-1 for field in fields[1:])
            if not all(0 <= i < len(vertices) for i in (a,b,c)):
                raise ValueError(f"{name} contains an invalid vertex index")
            # Exchanging CAD Y and Z reverses handedness.
            normal = flat_normal(vertices[a],vertices[c],vertices[b])
            if normal is not None:
                faces.append((a,c,b,*(round(n*127) for n in normal),*color))
    if not vertices or not faces or len(vertices)>65535 or len(faces)>65535:
        raise ValueError(f"invalid mesh size for {name}")
    return vertices, faces


def main():
    with (ROOT / "assets/meshes.bin").open("wb") as stream:
        stream.write(struct.pack("<4sI",b"BCM1",len(MESHES)))
        for name in MESHES:
            vertices, faces = mesh(name)
            stream.write(struct.pack("<16sHH",name.encode(),len(vertices),len(faces)))
            for vertex in vertices:
                stream.write(struct.pack("<3f",*vertex))
            for face in faces:
                stream.write(struct.pack("<3H3b3B",*face))
            print(f"{name}: {len(faces)} triangles")


if __name__ == "__main__":
    main()
