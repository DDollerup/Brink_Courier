"""Pack the triangulated Solid Craft OBJ and MTL exports for the Vita renderer."""
from pathlib import Path
from itertools import product
from math import hypot
import struct

ROOT = Path(__file__).resolve().parents[1]
MODELS = ROOT / "art/models"
MESHES = ("cutter", "raider", "barge", "station", "cache", "beacon",
          "pulse", "needle", "kite", "planet", "moon", "station_core", "tug", "lighter",
          "cruise_gate", "jump_gate")
MINING_MESHES = ("cinder_works", "lark_prospector", "mule_excavator", "survey_laser", "deep_cut_laser")
TRAFFIC_MESHES = ("line_freighter", "ore_shuttle", "dock_tender")
MESHES += MINING_MESHES + ("shipyard_bay",) + TRAFFIC_MESHES + ("bellwether_array", "kiln_depot")
FREIGHT_MESHES = ("yard_lorry", "freight_trailer", "pod_rivet", "pod_halcyon", "pod_thread")
MESHES += FREIGHT_MESHES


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


def pack_face(vertices, indices, color):
    normal = flat_normal(*(vertices[i] for i in indices))
    if normal is not None:
        return (*indices, *(round(n*127) for n in normal), *color)


def compact_box(vertices, faces):
    """Keep the original corners of an axis-aligned rectangular CAD body."""
    if not faces or len({face[6:] for face in faces}) != 1:
        return faces
    points = {vertices[i]: i for face in faces for i in face[:3]}
    extents = [(min(axis), max(axis)) for axis in zip(*points)]
    corners = list(product(*extents))
    if len(set(corners)) != 8 or not all(corner in points for corner in corners):
        return faces
    for face in faces:
        p, q, r = (vertices[i] for i in face[:3])
        if not any(p[a] == q[a] == r[a] and p[a] in extents[a] for a in range(3)):
            return faces
    quads = ((0,1,3,2), (4,6,7,5), (0,4,5,1), (2,3,7,6), (0,2,6,4), (1,5,7,3))
    color = faces[0][6:]
    simplified = []
    for quad in quads:
        a, b, c, d = (points[corners[i]] for i in quad)
        simplified.extend((pack_face(vertices, (a,b,c), color), pack_face(vertices, (a,c,d), color)))
    return simplified


def mesh(name):
    folder = MODELS / "mining" if name in MINING_MESHES else MODELS
    colors = material_colors(folder / f"{name}.mtl")
    vertices, faces, body = [], [], []
    compact = name in MINING_MESHES + TRAFFIC_MESHES + FREIGHT_MESHES or name in ("station", "station_core", "barge", "cruise_gate", "jump_gate", "shipyard_bay")
    for line in (folder / f"{name}.obj").read_text().splitlines():
        fields = line.split()
        if not fields:
            continue
        if compact and fields[0] == "o":
            faces.extend(compact_box(vertices, body))
            body = []
        elif fields[0] == "v":
            point = point_in_game_axes(fields[1:4])
            # CAD tessellation can put coplanar box points a few ulps off the face.
            if name in FREIGHT_MESHES:
                point = tuple(round(axis, 6) for axis in point)
            vertices.append(point)
        elif fields[0] == "usemtl":
            color = colors[fields[1]]
        elif fields[0] == "f":
            if len(fields) != 4:
                raise ValueError(f"{name} must be triangulated")
            a, b, c = (int(field.split("/")[0])-1 for field in fields[1:])
            if not all(0 <= i < len(vertices) for i in (a,b,c)):
                raise ValueError(f"{name} contains an invalid vertex index")
            # Exchanging CAD Y and Z reverses handedness.
            face = pack_face(vertices, (a,c,b), color)
            if face is not None:
                body.append(face)
    if compact:
        faces.extend(compact_box(vertices, body))
        used = sorted({i for face in faces for i in face[:3]})
        remap = {i: new for new, i in enumerate(used)}
        vertices = [vertices[i] for i in used]
        faces = [(*(remap[i] for i in face[:3]), *face[3:]) for face in faces]
    else:
        faces = body
    if not vertices or not faces or len(vertices)>8192 or len(faces)>16384:
        raise ValueError(f"invalid mesh size for {name}")
    return vertices, faces


def beveled_box(vertices, faces, center, half_size, bevel, color):
    x, y, z = center
    w, h, d = half_size
    rim = ((-w+bevel, -d), (w-bevel, -d), (w, -d+bevel), (w, d-bevel),
           (w-bevel, d), (-w+bevel, d), (-w, d-bevel), (-w, -d+bevel))
    base = len(vertices)
    vertices.extend((x+dx, y+dy, z+dz) for dy in (-h, h) for dx, dz in rim)

    def face(a, b, c):
        faces.append(pack_face(vertices, (base+a, base+b, base+c), color))

    for i in range(1, 7):
        face(0, i, i+1)
        face(8, i+9, i+8)
    for i in range(8):
        j = (i+1) % 8
        face(i, j+8, j)
        face(i, i+8, j+8)


def repair_panel(vertices, faces):
    # Vale's mismatched service panel behind the canopy on the port side of the spine.
    beveled_box(vertices, faces, (-4.2, 10.36, -12), (4.4, .58, 8.5), 1.5, (184, 96, 65))
    beveled_box(vertices, faces, (-4.2, 10.99, -16), (3.15, .08, .9), .25, (231, 173, 100))
    for x, z in product((-7.1, -1.3), (-18.7, -5.3)):
        beveled_box(vertices, faces, (x, 11.02, z), (.48, .18, .48), .12, (193, 205, 211))


def main():
    with (ROOT / "assets/meshes.bin").open("wb") as stream:
        stream.write(struct.pack("<4sI",b"BCM1",len(MESHES)))
        for name in MESHES:
            vertices, faces = mesh(name)
            if name == "cutter":
                repair_panel(vertices, faces)
            stream.write(struct.pack("<16sHH",name.encode(),len(vertices),len(faces)))
            for vertex in vertices:
                stream.write(struct.pack("<3f",*vertex))
            for face in faces:
                stream.write(struct.pack("<3H3b3B",*face))
            print(f"{name}: {len(faces)} triangles")


if __name__ == "__main__":
    main()
