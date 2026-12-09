"""Author Solid Craft models, export runtime meshes, and render reference images."""
import argparse
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
MODELS = ROOT / "art/models"

steel, ice, amber, dark, rust = "#758a9c", "#87e8e5", "#efb76a", "#374757", "#bd624c"


class Design:
    def __init__(self, longitudinal_offset=0):
        self.steps = []
        self.longitudinal_offset = longitudinal_offset

    def step(self, command, **params):
        self.steps.append({"command": command, "params": params})

    def color(self, name, rgb):
        self.step("appearance.assign", bodies=[name], color=rgb)

    def plate(self, name, points, base, height, rgb, taper=0):
        self.step("sketch.create", name=f"{name} profile", plane="XY", offset=base)
        self.step("sketch.line", points=[(x, y + self.longitudinal_offset) for x, y in points],
                  closed=True)
        self.step("sketch.finish")
        self.step("solid.extrude", sketch=f"{name} profile", body_name=name,
                  distance=height, taper=taper)
        self.color(name, rgb)

    def box(self, name, center, size, rgb):
        x, y, z = center
        self.step("solid.box", body_name=name, center=(x, y + self.longitudinal_offset, z),
                  length=size[0], width=size[1], height=size[2])
        self.color(name, rgb)

    def tube(self, name, base, radius, length, axis, rgb):
        x, y, z = base
        self.step("solid.cylinder", body_name=name, base=(x, y + self.longitudinal_offset, z), radius=radius,
                  height=length, axis=axis)
        self.color(name, rgb)


def cutter():
    d = Design()
    d.plate("Sweep deck", [(-46,-23),(-18,10),(-13,36),(0,49),(13,36),(18,10),(46,-23),
                           (35,-32),(13,-26),(-13,-26),(-35,-32)], -3, 6, steel)
    d.plate("Spine", [(-13,-24),(-9,33),(0,48),(9,33),(13,-24)], -1, 11, dark, -8)
    d.plate("Canopy", [(-8,2),(-7,21),(0,32),(7,21),(8,2)], 9, 6, ice, -14)
    for side in (-1, 1):
        d.tube(f"Drive {side}", [side*18,-35,1], 6, 39, "Y", dark)
        d.tube(f"Exhaust {side}", [side*18,-36,1], 4, 2, "Y", ice)
        d.plate(f"Stripe {side}", [(side*x,y) for x,y in [(25,-13),(36,-23),(33,-25),(23,-17)]],
                3, 0.6, amber)
    return d


def raider():
    d = Design()
    d.plate("Split frame", [(-39,30),(-24,30),(-15,8),(15,8),(24,30),(39,30),
                            (32,-18),(16,-33),(-16,-33),(-32,-18)], -3, 6, rust)
    d.plate("Armored core", [(-17,-27),(-14,4),(0,14),(14,4),(17,-27)], 2, 11, dark, -8)
    d.plate("Sensor", [(-7,-3),(-4,7),(4,7),(7,-3)], 12, 3, amber)
    for side in (-1,1):
        d.box(f"Spur {side}", [side*30,14,4], [6,26,8], steel)
        d.tube(f"Nozzle {side}", [side*13,-36,0], 5, 10, "Y", dark)
    return d


def barge():
    d = Design()
    d.plate("Load-bearing keel", [(-55,-231),(55,-231),(49,183),(25,252),(-25,252),(-49,183)],
            -22, 38, dark)
    d.box("Fore bridge", [0,196,24], [76,53,28], steel)
    d.box("Bridge glazing", [0,223,27], [54,4,8], ice)
    d.box("Aft engineering", [0,-201,11], [118,66,45], steel)
    for side in (-1,1):
        d.box(f"Container spine {side}", [side*62,-15,2], [27,314,26], steel)
        for row in range(5):
            y = -145 + row*65
            d.box(f"Cargo block {side} {row}", [side*55,y,12], [57,55,34], amber)
            d.box(f"Clamp beam {side} {row}", [side*77,y,30], [5,55,5], steel)
        d.tube(f"Main drive {side}", [side*36,-264,0], 20, 32, "Y", dark)
        d.tube(f"Drive glazing {side}", [side*36,-267,0], 13, 4, "Y", ice)
        d.box(f"Landing lamps {side}", [side*47,204,9], [12,7,9], ice)
    return d


def capital_dock(d, frame, bulkhead, trim, lamp, stripe):
    # The local origin is the centre of the clear opening. CAD +Y points out.
    def box(name, center, size, color):
        scale = .15
        d.box(name, tuple(v*scale for v in center), tuple(v*scale for v in size), color)

    # Step the trim forward from the shell and keep seams on distinct planes.
    box("Dock deck", (0,-412,-185), (1090,820,80), bulkhead)
    box("Dock canopy", (0,-414,211), (1094,820,72), frame)
    box("Interior rear bulkhead", (0,-820,15), (1086,40,320), bulkhead)
    box("Approach fascia", (0,-38,220.5), (820,80,88), trim)
    box("Operations window", (0,2.5,218), (278,2,34), lamp)
    box("Launch deck nose", (0,-14,-177), (820,30,62), trim)
    for sign, side in ((-1,"Port"),(1,"Starboard")):
        box(f"{side} bay wall", (sign*480,-413,0), (138,820,352), bulkhead)
        box(f"{side} entrance jamb", (sign*480,-39,12), (140,78,446), frame)
        box(f"{side} guide light", (sign*432,1,8), (24,2,248), lamp)
        box(f"{side} service annex", (sign*613,-464,-28), (174,620,272), frame)
        box(f"{side} exterior rib", (sign*567,-114,144), (115,161,151), trim)
        box(f"{side} aft reinforcement", (sign*553,-729,119), (112,119,164), trim)
        for index, depth in enumerate((-111,-247,-383,-519,-655,-777),1):
            box(f"{side} interior rib {index}", (sign*424,depth,16), (28,35,304), frame)
            box(f"{side} deck light {index}", (sign*366,depth,-143), (12,54,4), lamp)
            box(f"{side} ceiling light {index}", (sign*322,depth,173), (56,18,4), lamp)
        for index in range(4):
            box(f"{side} threshold stripe {index+1}", (sign*(122+73*index),-27,-143),
                  (42,49,4), stripe)


def station():
    d = Design()
    capital_dock(d, steel, "#344557", "#41596d", ice, amber)
    return d


def station_core():
    d = Design()
    d.box("Transfer hub", [0,0,0], [934,1070,510], "#4d6074")
    d.box("Command deck", [0,-160,322], [748,410,142], steel)
    d.box("Operations glazing", [0,46,325], [624,12,24], ice)
    for i, z in enumerate((-133,-10,113,225)):
        d.box(f"Hub deck {i}", [0,540,z], [874,45,33], dark)
        for column, x in enumerate((-332,-202,-72,72,202,332)):
            d.box(f"Hub window {i} {column}", [x,565,z+1], [92,7,8], ice)
    d.box("Truss and utilities", [0,-20,-64], [3750,330,174], steel)
    d.box("Approach spine", [-610,1110,-120], [97,1296,46], dark)
    for i, y in enumerate((560,790,1020,1250,1480,1710)):
        d.box(f"Pier truss {i}", [-610,y,-101], [138,42,38], steel)
        d.box(f"Pier lamp {i}", [-610,y,-80], [64,12,7], ice)
    for side in (-1,1):
        x = side*1242
        d.box(f"Freight terminal {side}", [x,-55,12], [1375,685,476], dark)
        d.box(f"Habitat gallery {side}", [x,-125,318], [1270,510,139], steel)
        d.box(f"Gallery windows {side}", [x,134,323], [1100,12,24], ice)
        for line, z in enumerate((-126,104)):
            for col, dx in enumerate((-444,0,444)):
                bay = f"Bay {side} {line} {col}"
                px = x+dx
                d.box(bay+" deck", [px,382,z-81], [414,305,25], steel)
                d.box(bay+" lintel", [px,405,z+84], [410,275,28], steel)
                for post in (-1,1):
                    d.box(bay+f" pillar {post}", [px+post*188,449,z], [35,193,166], steel)
                    d.box(bay+f" lamp {post}", [px+post*142,538,z-67], [31,16,10], amber)
                d.box(bay+" back wall", [px,283,z], [346,10,153], "#1d2b3a")
        for i, dx in enumerate((-530,-318,-106,106,318,530)):
            d.box(f"Gallery section {side} {i}", [x+dx,146,323], [12,11,45], dark)
        d.tube(f"Traffic tower {side}", [side*1630,-220,350], 81, 212, "Z", dark)
        d.tube(f"Tower beacon {side}", [side*1630,-220,552], 46, 26, "Z", amber)
    return d


def cache():
    d = Design()
    d.box("Container", [0,0,0], [29,24,17], dark)
    for side in (-1,1):
        d.box(f"Clamp {side}", [side*8,0,0], [4,26,19], amber)
    d.box("Transponder", [0,-13,1], [6,3,4], ice)
    return d


def beacon():
    d = Design()
    d.tube("Survey ring", [0,-5,0], 24, 10, "Y", steel)
    d.step("solid.cylinder", base=[0,-6,0], radius=18, height=12,
           axis="Y", operation="cut", targets=["Survey ring"])
    for side in (-1, 1):
        d.box(f"Receiver {side}", [side*27,0,0], [8,16,19], dark)
        d.box(f"Guide light {side}", [side*21,-6,0], [4,3,14], amber)
    d.box("Transmitter", [0,0,28], [14,12,10], ice)
    return d


def pulse():
    d = Design()
    d.box("Mount shoe", [0,0,-4], [8,10,4], dark)
    d.plate("Receiver", [(-5,-10),(5,-10),(6,2),(4,7),(-4,7),(-6,2)],
            -3, 8, steel)
    d.tube("Barrel", [0,5,0], 2.5, 13, "Y", dark)
    d.step("solid.cylinder", base=[0,14,0], radius=1.6, height=5, axis="Y",
           operation="cut", targets=["Barrel"])
    d.step("solid.cylinder", body_name="Muzzle collar", base=[0,14,0],
           radius=3.3, height=4.4, axis="Y")
    d.step("solid.cylinder", base=[0,13.7,0], radius=2.42, height=5, axis="Y",
           operation="cut", targets=["Muzzle collar"])
    d.color("Muzzle collar", amber)
    d.box("Receiver stripe", [0,-5,5], [6,4,.8], amber)
    return d


def needle():
    d = Design()
    d.box("Mount shoe", [0,0,-4], [8,10,4], dark)
    d.plate("Tapered receiver", [(-6,-12),(6,-12),(6,4),(3,12),(-3,12),(-6,4)],
            -3, 8, dark, -7)
    for side in (-1,1):
        d.box(f"Accelerator rail {side}", [side*2.7,13,0], [1.8,26,3.8], steel)
        d.box(f"Rail tip {side}", [side*2.7,24.4,0], [2.4,4,4.6], ice)
        d.box(f"Heat sink {side}", [side*5,-4,2], [2.3,10,4], steel)
    d.box("Condenser", [0,-5,5], [5,7,1.8], ice)
    return d


def kite():
    d = Design()
    d.box("Mount shoe", [0,0,-4], [9,11,4], dark)
    d.plate("Magazine body", [(-7,-12),(7,-12),(8,-7),(8,11),(5,18),
                            (-5,18),(-8,11),(-8,-7)], -3, 11, steel)
    d.step("solid.box", center=[0,16,1], length=8, width=8, height=6,
           operation="cut", targets=["Magazine body"])
    d.box("Rear latch", [0,-13,2], [11,3,7], dark)
    d.box("Top armor", [0,0,8], [11,15,2], amber)
    for side in (-1,1):
        d.box(f"Launch rail {side}", [side*5,12.4,-.5], [2.5,12,2], dark)
        d.box(f"Index light {side}", [side*6.7,-9,4], [1.5,3,2], ice)
    return d


def planet():
    d = Design()
    d.step("solid.sphere", body_name="Cloud deck", radius=100)
    d.color("Cloud deck", "#4a687b")
    for name, inner, outer, color in (
        ("Inner ring", 132, 156, "#586c73"),
        ("Outer ring", 162, 175, "#4b5c69"),
    ):
        d.tube(name, [0,0,-.8], outer, 1.6, "Z", color)
        d.step("solid.cylinder", base=[0,0,-1.8], radius=inner, height=3.6,
               axis="Z", operation="cut", targets=[name])
    return d


def moon():
    d = Design()
    d.step("solid.sphere", body_name="Ice crust", radius=43)
    for center, radius in (([11,-38,11], 12), ([-19,-35,-9], 10), ([-7,-23,34], 9)):
        d.step("solid.sphere", center=center, radius=radius,
               operation="cut", targets=["Ice crust"])
    d.color("Ice crust", "#746f7a")
    return d


def shipyard_bay():
    d = Design()

    def box(name, x, y, z, width, height, depth, color):
        d.box(name, [x, z, y], [width, depth, height], color)

    box("Hangar deck", 0, -42, 60, 272, 12, 340, "#283543")
    box("Aft bulkhead", 0, 27, 216, 272, 138, 12, "#1c2938")
    box("Ceiling plate", 0, 88, 98, 272, 10, 247, "#233041")
    box("Service shutter", 0, 17, 205, 102, 106, 8, "#293a4c")
    for level in range(5):
        box(f"Shutter rib {level+1}", 0, -18+16*level, 200, 101, 2, 4, "#3a4b60")

    d.plate("Lift platform",
            [(-39,-42),(39,-42),(53,-28),(53,30),(38,45),(-38,45),(-53,30),(-53,-28)],
            -37, 2.5, "#3b4e60")
    for side, sign in (("Port", -1), ("Starboard", 1)):
        box(f"{side} wall", sign*128, 27, 75, 12, 138, 284, "#253546")
        box(f"{side} structural rail", sign*96, 63, 74, 13, 16, 286, "#334457")
        box(f"{side} deck conduit", sign*89, -34, 87, 11, 5, 250, "#3c4958")
        box(f"{side} rear jamb", sign*56, 20, 198, 10, 116, 17, "#415466")
        box(f"{side} shutter marker", sign*55, 28, 186, 3, 32, 2, "#745a37")
        box(f"{side} service cabinet", sign*94, -4, 179, 32, 59, 26, "#354456")
        for index, z in enumerate((-16, 56, 125), 1):
            box(f"{side} support {index}", sign*111, 21, z, 17, 114, 13, "#3a4b5e")
            box(f"{side} beam light {index}", sign*89, 55, z, 4, 2, 28, "#66939c")
        for index, z in enumerate((-30, 0, 30), 1):
            box(f"{side} pad marker {index}", sign*46, -34, z, 4, .45, 10, "#667a7b")
    box("Aft crane crossbeam", 0, 68, 153, 199, 13, 14, "#3a4d61")
    box("Crane carriage", 39, 61, 152, 34, 13, 26, "#66543c")
    return d


def work_hull_part(design, name, center, half_size, bevel, color):
    x, y, z = center
    w, d, h = half_size
    outline = ((-w+bevel,-d), (w-bevel,-d), (w,-d+bevel), (w,d-bevel),
               (w-bevel,d), (-w+bevel,d), (-w,d-bevel), (-w,-d+bevel))
    design.plate(name, [(x+dx,y+dy) for dx,dy in outline], z-h, 2*h, color)


def tug():
    d = Design()
    work_hull_part(d, "Keel", (0,0,-2), (12,17,4), 3, "#c17c36")
    work_hull_part(d, "Cabin", (0,5,3), (8,8,4), 2, "#ae8f63")
    work_hull_part(d, "Cabin glazing", (0,9,5.25), (7,2,2), 1, "#2e5e71")
    for sign, side in ((-1,"Port"),(1,"Starboard")):
        work_hull_part(d, f"{side} drive nacelle", (sign*12,-6,-1), (4,10,4), 2, "#57646e")
        work_hull_part(d, f"{side} exhaust", (sign*12,-16.2,-1), (3,1,2), .5, "#62ced6")
    work_hull_part(d, "Tow coupling", (0,17,-1), (4,2,2), 1, "#e2be69")
    return d


def lighter():
    d = Design()
    work_hull_part(d, "Keel", (0,0,-3), (24,43,6), 6, "#506472")
    work_hull_part(d, "Freight hold", (0,0,5), (18,34,8), 4, "#9e7647")
    for offset, name in ((-12,"Aft retaining strap"),(12,"Forward retaining strap")):
        work_hull_part(d, name, (0,offset,5), (19,2,9), 1, "#5c717b")
    work_hull_part(d, "Tow plate", (0,-38,0), (19,4,6), 2, "#79523d")
    for sign, side in ((-1,"Port"),(1,"Starboard")):
        work_hull_part(d, f"{side} lamp", (sign*23,9,.25), (4,5,3), 1, "#e4b962")
    return d


DESIGNS = {"cutter": cutter, "raider": raider, "barge": barge,
           "tug": tug, "lighter": lighter,
           "station": station, "cache": cache, "beacon": beacon,
           "pulse": pulse, "needle": needle, "kite": kite,
           "planet": planet, "moon": moon, "station_core": station_core, "shipyard_bay": shipyard_bay}
RUNTIME_CHORD = {"pulse": 4, "needle": 4, "kite": 4, "planet": 24, "moon": 48,
                 "barge": 32, "station": 20, "station_core": 80}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--previews-only", action="store_true", help="Render the saved CAD files")
    parser.add_argument("models", nargs="*", metavar="MODEL")
    args = parser.parse_args()
    for name in args.models or DESIGNS:
        if name not in DESIGNS:
            parser.error(f"unknown model {name}")
        source = MODELS / f"{name}.sc"
        if not args.previews_only:
            with TemporaryDirectory() as work:
                script = Path(work) / f"{name}.json"
                design = DESIGNS[name]()
                design.step("file.export", path=str(MODELS / f"{name}.obj"),
                            chord=RUNTIME_CHORD.get(name, 0.4))
                script.write_text(json.dumps(design.steps))
                subprocess.run(
                    ["solidcraft-cli", "run", str(script), "--save", str(source), "--quiet"],
                    check=True,
                )
        subprocess.run(["solidcraft-cli", "snapshot", str(source), "--out",
                        str(MODELS / f"{name}.png"), "--width", "640", "--height", "400",
                        "--view", "iso", "--no-grid", "--no-axes"], check=True)


if __name__ == "__main__":
    main()
