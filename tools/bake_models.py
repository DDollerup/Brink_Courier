"""Author Solid Craft models, export runtime meshes, and render reference images."""
import argparse
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
MODELS = ROOT / "art/models"

steel, ice, amber, dark, rust = "#758a9c", "#87e8e5", "#efb76a", "#374757", "#bd624c"


class Design:
    def __init__(self):
        self.steps = []

    def step(self, command, **params):
        self.steps.append({"command": command, "params": params})

    def color(self, name, rgb):
        self.step("appearance.assign", bodies=[name], color=rgb)

    def plate(self, name, points, base, height, rgb, taper=0):
        self.step("sketch.create", name=f"{name} profile", plane="XY", offset=base)
        self.step("sketch.line", points=points, closed=True)
        self.step("sketch.finish")
        self.step("solid.extrude", sketch=f"{name} profile", body_name=name,
                  distance=height, taper=taper)
        self.color(name, rgb)

    def box(self, name, center, size, rgb):
        self.step("solid.box", body_name=name, center=center,
                  length=size[0], width=size[1], height=size[2])
        self.color(name, rgb)

    def tube(self, name, base, radius, length, axis, rgb):
        self.step("solid.cylinder", body_name=name, base=base, radius=radius,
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
    d.box("Keel", [0,0,0], [24,96,12], dark)
    d.box("Bridge", [0,37,8], [32,18,14], steel)
    d.box("Bridge glazing", [0,47,10], [26,3,7], ice)
    for side in (-1,1):
        for row in (-1,1):
            d.box(f"Cargo {side} {row}", [side*20,row*17,2], [17,30,19], amber)
            d.box(f"Tie rail {side} {row}", [side*22,row*17,12], [4,27,3], steel)
        d.tube(f"Drive {side}", [side*10,-55,0], 6, 23, "Y", steel)
    return d


def station():
    d = Design()
    d.tube("Outer collar", [0,-15,0], 44, 30, "Y", steel)
    d.step("solid.cylinder", base=[0,-16,0], radius=25, height=32, axis="Y",
           operation="cut", targets=["Outer collar"])
    d.box("Dorsal span", [0,2,47], [137,27,15], dark)
    d.box("Ventral counterweight", [0,3,-47], [55,42,18], amber)
    d.box("Navigation pylon", [49,1,63], [19,26,24], steel)
    for side in (-1,1):
        d.box(f"Approach light {side}", [side*32,-16,8], [5,3,16], ice)
        d.box(f"Service module {side}", [side*50,1,34], [29,42,13], steel)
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
           radius=3.3, height=4, axis="Y")
    d.step("solid.cylinder", base=[0,16,0], radius=1.6, height=3, axis="Y",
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
        d.box(f"Rail tip {side}", [side*2.7,24,0], [2.4,4,4.6], ice)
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
        d.box(f"Launch rail {side}", [side*5,12,-.5], [2.5,12,2], dark)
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


DESIGNS = {"cutter": cutter, "raider": raider, "barge": barge,
           "station": station, "cache": cache, "beacon": beacon,
           "pulse": pulse, "needle": needle, "kite": kite,
           "planet": planet, "moon": moon}
RUNTIME_CHORD = {"pulse": "4", "needle": "4", "kite": "4", "planet": "24", "moon": "48"}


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
            chord = RUNTIME_CHORD.get(name, "0.4")
            subprocess.run(
                ["solidcraft-cli", "run", "-", "--save", str(source), "--out",
                 str(MODELS / f"{name}.obj"), "--chord", chord, "--quiet"],
                input=json.dumps(DESIGNS[name]().steps), text=True, check=True,
            )
        subprocess.run(["solidcraft-cli", "snapshot", str(source), "--out",
                        str(MODELS / f"{name}.png"), "--width", "640", "--height", "400",
                        "--view", "iso", "--no-grid", "--no-axes"], check=True)


if __name__ == "__main__":
    main()
