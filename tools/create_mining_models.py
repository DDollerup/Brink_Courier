"""Author the mining models with the SolidCraft kernel and export game geometry."""
import argparse
import json
import math
from pathlib import Path
from shutil import copyfile
import subprocess
from tempfile import TemporaryDirectory

from bake_models import Design, capital_dock

ROOT = Path(__file__).resolve().parents[1]
MODELS = ROOT / "art/models/mining"
SOURCE = ROOT / "src/mining_geometry.inc"

# Rock profiles are specified in game axes. The workflow converts to SolidCraft Z-up.
ICO = [
    (-.526,.851,0),(.526,.851,0),(-.526,-.851,0),(.526,-.851,0),
    (0,-.526,.851),(0,.526,.851),(0,-.526,-.851),(0,.526,-.851),
    (.851,0,-.526),(.851,0,.526),(-.851,0,-.526),(-.851,0,.526),
]
FACES = [
    (0,11,5),(0,5,1),(0,1,7),(0,7,10),(0,10,11),(1,5,9),(5,11,4),(11,10,2),
    (10,7,6),(7,1,8),(3,9,4),(3,4,2),(3,2,6),(3,6,8),(3,8,9),(4,9,5),(2,4,11),
    (6,2,10),(8,6,7),(9,8,1),
]
ROCKS = [
    ("split_crown",(470,348,408),(1,.70,1.18,.89,1.08,.75,1.14,.78,.94,1.08,.72,.96)),
    ("blue_needle",(235,575,330),(.80,1.17,.63,.92,.86,1.18,.86,.72,.99,1,.81,1.15)),
    ("hollow_ridge",(500,250,420),(.77,.92,.77,1.14,.81,1.13,.61,1.18,1.18,.81,1.06,.62)),
    ("hammerback",(475,460,310),(1.16,1,1.13,.74,.99,.64,.88,1.08,.82,.91,1.07,.80)),
    ("long_shadow",(660,325,255),(1.02,.76,.86,1.05,.59,1.07,1.10,.85,.88,1.19,1.08,.93)),
]

# Keep the six ore-bearing parent faces planar so the vein patches sit flush.
VEIN_FACES = [
    (1,4,8,10,11,19),(0,2,7,10,13,16),(2,4,6,11,13,19),
    (1,4,6,12,14,18),(0,3,7,9,10,13),
]


def rock_surface(scales,relief,vein_faces,profile_index):
    vertices = [cad(tuple(a*b*warp for a,b in zip(scales,v))) for v,warp in zip(ICO,relief)]
    ore_edges = {tuple(sorted((a,b))) for i in vein_faces
                 for a,b in zip(FACES[i],FACES[i][1:]+FACES[i][:1])}
    edges = {}
    triangles = []
    for face in FACES:
        a,b,c = (vertices[i] for i in face)
        mids = []
        for start,end in zip(face,face[1:]+face[:1]):
            edge = tuple(sorted((start,end)))
            if edge not in edges:
                low,high = edge
                sample = (low*17+high*29+profile_index*13)%11
                split = .39+.022*sample
                midpoint = tuple(x+(y-x)*split for x,y in zip(vertices[low],vertices[high]))
                if edge not in ore_edges:
                    relief_factor = .78+.058*sample
                    midpoint = tuple(value*relief_factor for value in midpoint)
                edges[edge] = midpoint
            mids.append(edges[edge])
        ab,bc,ca = mids
        triangles.extend(((a,ab,ca),(ab,b,bc),(ca,bc,c),(ab,bc,ca)))
    return triangles


# The five strokes in each vein are five CAD-extruded facets.
PATTERNS = [
    [(18,20,32,28,5),(32,28,39,43,5),(39,43,51,41,4),(32,28,48,22,3),(39,43,30,55,3)],
    [(20,17,28,38,5),(28,38,44,37,5),(44,37,55,27,4),(28,38,20,53,3),(44,37,46,46,3)],
    [(13,29,25,48,4),(25,48,39,49,5),(39,49,45,34,4),(45,34,57,23,4),(25,48,35,35,3)],
    [(21,29,37,18,4),(37,18,47,30,5),(47,30,37,46,5),(37,46,21,39,4),(47,30,65,21,3)],
    [(20,46,34,38,5),(34,38,50,37,5),(50,37,64,23,4),(34,38,37,21,3),(50,37,47,47,4)],
    [(24,20,31,34,5),(31,34,27,48,5),(27,48,22,60,4),(31,34,48,25,4),(27,48,42,45,3)],
    [(18,33,34,28,5),(34,28,42,39,5),(42,39,54,30,5),(54,30,63,15,4),(42,39,33,53,3)],
    [(20,46,27,29,4),(27,29,39,18,5),(39,18,46,36,5),(46,36,56,30,4),(27,29,35,50,3)],
    [(19,27,36,32,5),(36,32,56,23,5),(36,32,34,51,5),(34,51,23,60,3),(34,51,46,43,4)],
    [(22,21,32,35,4),(32,35,25,51,5),(32,35,47,34,5),(47,34,58,18,4),(47,34,45,48,4)],
]


def sub(a,b):
    return tuple(x-y for x,y in zip(a,b))


def dot(a,b):
    return sum(x*y for x,y in zip(a,b))


def cross(a,b):
    return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])


def unit(a):
    return tuple(x/math.hypot(*a) for x in a)


def cad(v):
    x,y,z = v
    return (x,z,y)


def step(command,**params):
    return {"command":command,"params":params}


def profile(name,plane,points):
    point_ids = ["l1.start",*(f"l{i}.end" for i in range(1,len(points)))]
    return [step("sketch.create",name=name,plane=plane),
            step("sketch.line",points=points,closed=True,infer=False),
            step("sketch.constraint.fix",entities=point_ids,fixed=True),
            step("sketch.solve"),step("sketch.finish")]


def build(name,steps,expected,work):
    script = work / f"{name}.json"
    report = work / f"{name}.report.json"
    target = work / name
    script.write_text(json.dumps(steps+[step("inspect.measure",summary=True)],indent=2))
    subprocess.run(["solidcraft-cli","run",str(script),"--results","--json-out",str(report),
                    "--save",str(target.with_suffix(".sc")),"--out",str(target.with_suffix(".obj")),
                    "--quiet"],check=True)
    results = json.loads(report.read_text())
    assert all(r.get("dof",0)==0 for r in results if "dof" in r), name
    bodies = results[-1]["bodies"]
    assert len(bodies)==len(expected)
    for body,volume in zip(bodies,expected):
        assert body["closed"] and math.isclose(body["volume_mm3"],volume,rel_tol=0.00005), (name,body["name"])
    for extension in (".sc",".obj",".mtl"):
        source=target.with_suffix(extension)
        if source.exists():
            copyfile(source,MODELS/source.name)
    print(f"{name}: {len(bodies)} closed bodies",flush=True)
    return target.with_suffix(".obj")


def read_obj(path):
    vertices,bodies = [],[]
    for line in path.read_text().splitlines():
        fields=line.split()
        if not fields:
            continue
        if fields[0]=="o":
            bodies.append([])
        elif fields[0]=="v":
            vertices.append(tuple(map(float,fields[1:4])))
        elif fields[0]=="f":
            bodies[-1].append(tuple(vertices[int(v.split("/")[0])-1] for v in fields[1:]))
    return bodies


def rock_model(name,triangles,work):
    steps,caps,tips,volumes = [],[],[],[]
    for number,(a,b,c) in enumerate(triangles,1):
        # A shallow, off-center fracture makes a chunk instead of a spike reaching the core.
        depth = (.51+.046*(number%7))/3
        tip = tuple((x+y+z)*depth for x,y,z in zip(a,b,c))
        tip_label = f"Fracture point {number:02d}"
        steps += [step("sketch.create",name=tip_label,plane={"origin":tip,"x_dir":(1,0,0),"y_dir":(0,1,0)}),
                  step("sketch.point",point=(0,0)),step("sketch.solve"),step("sketch.finish")]
        tips.append(tip)
        baseline,edge = sub(b,a),sub(c,a)
        normal = cross(baseline,edge)
        x_axis=unit(baseline)
        y_axis=unit(cross(normal,x_axis))
        label=f"Facet {number:02d}"
        steps += profile(label,{"origin":a,"x_dir":x_axis,"y_dir":y_axis},
                         [(0,0),(math.hypot(*baseline),0),(dot(edge,x_axis),dot(edge,y_axis))])
        steps.append(step("solid.loft",name=f"Fracture piece {number:02d}",body_name=f"Shard {number:02d}",
                          sections=[{"sketch":tip_label,"point":"p1"},{"sketch":label}],operation="new"))
        volumes.append(abs(dot(sub(a,tip),cross(sub(b,tip),sub(c,tip))))/6)
        caps.append((a,b,c))
    bodies = read_obj(build(name,steps,volumes,work))
    assert len(bodies)==len(triangles)
    # Exact SolidCraft cap vertices become the rendered surface and raycast triangles.
    exported,exported_tips=[],[]
    for body,cap,tip in zip(bodies,caps,tips):
        vertices={v for triangle in body for v in triangle}
        ordered=[min(vertices,key=lambda v:math.dist(v,corner)) for corner in cap]
        assert all(math.dist(a,b)<.001 for a,b in zip(ordered,cap))
        exported.append(tuple(cad(v) for v in ordered))
        exported_tip=min(vertices,key=lambda v:math.dist(v,tip))
        assert math.dist(exported_tip,tip)<.001
        exported_tips.append(cad(exported_tip))
    return exported,exported_tips


def vein_model(number,pattern,work):
    steps,expected=[],[]
    height=.90
    for i,(ax,ay,bx,by,width) in enumerate(pattern,1):
        dx,dy=unit((ax-bx,ay-by))
        nx,ny=-dy*width*.43,dx*width*.43
        shape=[(ax-nx,ay-ny),(bx-.60*nx,by-.60*ny),(bx+.60*nx,by+.60*ny),(ax+nx,ay+ny)]
        name=f"Ore branch {i}"
        steps+=profile(name,"XY",shape)
        steps.append(step("solid.extrude",name=f"Raised {name.lower()}",body_name=name,distance=height,operation="new"))
        expected.append(height*abs(sum(a[0]*b[1]-a[1]*b[0] for a,b in zip(shape,shape[1:]+shape[:1])))/2)

    def half_hull(path):
        outline=[]
        for point in path:
            while len(outline)>1 and cross(sub(outline[-1],outline[-2]),sub(point,outline[-1]))[2]<=.00001:
                outline.pop()
            outline.append(point)
        return outline

    bodies=read_obj(build(f"vein_{number:02d}",steps,expected,work))
    facets=[]
    for body in bodies:
        # Keep the exported corner positions and simplify the planar parts of the extrusion.
        vertices={v for triangle in body for v in triangle}
        points=sorted(v for v in vertices if abs(v[2]-height)<.0001)
        top=half_hull(points)[:-1]+half_hull(reversed(points))[:-1]
        assert len(top)==4
        bottom=[min(vertices,key=lambda v:math.dist(v,(x,y,0))) for x,y,_ in top]
        assert all(math.dist(lo,(x,y,0))<.0001 for lo,(x,y,_) in zip(bottom,top))
        facets.extend((top[0],top[i],top[i+1]) for i in (1,2))
        for i,j in ((0,1),(1,2),(2,3),(3,0)):
            facets.extend(((bottom[i],bottom[j],top[j]),(bottom[i],top[j],top[i])))
    return facets


def fracture_view(name,triangles,work,previews=None):
    steps,moves = [],[]
    for i,face in enumerate(triangles,1):
        component=f"Piece {i:02d}"
        steps += [step("component.create",name=component,activate=False,grounded=False),
                  step("component.move_bodies",bodies=[f"Shard {i:02d}"],component=component)]
        direction=unit(tuple(sum(vertex[axis] for vertex in face) for axis in range(3)))
        moves.append({"occurrence":component,"translate":[x*(90+33*((i-1)%7)) for x in direction]})
    steps.append(step("explode.create",name="Mining breakup",moves=moves))
    if previews:
        steps.append(step("motion.export_animation",view="Mining breakup",
                          path=str(previews/f"{name}.gif"),samples=25,width=480,height=300,
                          fps=12,grid=False,axes=False))
    script=work/f"{name}_fractured.json"
    script.write_text(json.dumps(steps,indent=2))
    target=work/f"{name}_fractured.sc"
    report=work/f"{name}_fractured.report.json"
    subprocess.run(["solidcraft-cli","run",str(script),"--in",str(MODELS/f"{name}.sc"),
                    "--save",str(target),"--results","--json-out",str(report),"--quiet"],check=True)
    copyfile(target,MODELS/target.name)
    result=json.loads(report.read_text())[2*len(triangles)]
    return [cad(move["translate"]) for move in result["moves"]]


def faceted_nozzle(ship, name, center, radius, length, color):
    profile_name=f"{name} profile"
    plane={"origin":center, "x_dir":[1,0,0], "y_dir":[0,0,1]}
    corners=[(radius*math.cos(i*math.tau/8),radius*math.sin(i*math.tau/8)) for i in range(8)]
    ship.step("sketch.create",name=profile_name,plane=plane)
    ship.step("sketch.line",points=corners,closed=True)
    ship.step("sketch.finish")
    ship.step("solid.extrude",sketch=profile_name,body_name=name,distance=length,direction="negative")
    ship.color(name,color)


def lark_prospector():
    ship = Design()
    pale, teal = "#a9beb4", "#397780"
    dark, steel = "#303f4b", "#586e77"
    canopy, glass, light = "#29495a", "#73afb9", "#a4f5dc"

    # A narrow forward cockpit, with open space between the spine and the two ore pods.
    ship.plate("Central keel", [(-5,-19),(5,-19),(8,-12),(8,5),(5,19),
                               (-5,19),(-8,5),(-8,-12)], -4, 7, dark)
    ship.plate("Painted shoulder shell", [(-8,-13),(8,-13),(10,-7),(7,5),(4,18),
                                         (-4,18),(-7,5),(-10,-7)], 1, 4, pale, 8)
    ship.plate("Cockpit frame", [(-5,-3),(5,-3),(5,7),(3.8,15.5),
                                 (-3.8,15.5),(-5,7)], 4, 4, dark, 9)
    ship.plate("Glazed canopy", [(-4.4,1),(4.4,1),(4.1,8),(3.2,15),
                                 (-3.2,15),(-4.1,8)], 6, 2.8, canopy, 12)
    ship.plate("Forward canopy glass", [(-3.8,7.8),(3.8,7.8),(3.2,14.4),(-3.2,14.4)],
               8.45, .45, glass)
    ship.box("Canopy center frame", [0,11.3,8.94], [.55,7,.25], dark)
    ship.box("Roof equipment rack", [0,-5,5.6], [7,5,1.3], steel)
    ship.box("Telemetry aerial", [2,-6,7.6], [1.1,1.1,4], pale)
    ship.plate("Starboard scanner vane", [(6,-7),(8.2,-7.5),(9,-5),(8.4,-1.7),(7.2,-1.4)],
               3.2, 4.7, steel, -5)
    ship.box("Scanner head", [7.6,-4.7,8.35], [3.4,4,1.2], glass)
    ship.box("Mining module cradle", [0,15,-2.5], [10,10,5.5], "#b58b51")
    ship.box("Cradle bumper", [0,17,-5.7], [11,5,1.2], dark)

    for label, side in (("Port", -1), ("Starboard", 1)):
        def armor(name, points, base, height, color, taper=0):
            ship.plate(f"{label} {name}", [(side*x,z) for x,z in points], base, height, color,taper)

        armor("outboard frame", [(6,-14),(13,-14),(16,-9),(13,-5),(7,-6)], -3, 5, steel)
        armor("ore pod", [(12,-18),(17,-19),(20,-15),(19.7,-2),(16.9,3.8),
                         (12.8,2),(11,-4),(11,-14)], -5, 9, teal, 6)
        armor("cargo hatch", [(12.5,-11),(17.9,-12),(18.7,-9),(18.4,-2),
                              (16,1.7),(12.8,-1.3)], 3.2, 1.5, pale, 5)
        for z in (-10,-6,-2):
            ship.box(f"{label} cargo latch {z}", [side*18.1,z,4.4], [1.8,1.25,1.2], steel)
        ship.box(f"{label} access strip", [side*14,-7,4.65], [1.1,9,.35], "#d6bb73")
        ship.box(f"{label} service cap", [side*9.7,-9,2.1], [1.7,7,1.8], dark)
        ship.box(f"{label} navigation lamp", [side*16.4,2.4,3.8], [1.8,1.8,.85], light)

        # Concentric faces read as exhaust apertures from the chase camera.
        faceted_nozzle(ship,f"{label} engine bell",[side*15.3,-20.4,-1.7],3.6,5.2,dark)
        faceted_nozzle(ship,f"{label} bell face",[side*15.3,-20.7,-1.7],2.7,.4,steel)
        faceted_nozzle(ship,f"{label} exhaust",[side*15.3,-20.9,-1.7],1.5,.25,light)
    return ship


def mule_excavator():
    ship = Design()
    ochre, yellow = "#a76d34", "#ddb15c"
    dark, steel = "#303d4a", "#617177"
    glass, light = "#446977", "#99e8d8"

    # Industrial hauling bed, stepped cabin, and exposed outriggers support a wider shape.
    ship.plate("Hauling frame", [(-17,-23),(17,-23),(20,-11),(17,12),(10,22),
                                 (-10,22),(-17,12),(-20,-11)], -5, 8, dark)
    ship.plate("Service deck", [(-16,-19),(16,-19),(17,-10),(15,11),(9,20),
                                (-9,20),(-15,11),(-17,-10)], .7, 3.6, ochre, 7)
    ship.plate("Cabin armor", [(-8,-3),(8,-3),(9,8),(6.5,17),
                               (-6.5,17),(-9,8)], 3.2, 9, steel, 8)
    ship.plate("Cabin roof", [(-6,-1),(6,-1),(6.5,7),(5.4,14),
                              (-5.4,14),(-6.5,7)], 11.6, 1.45, ochre, 9)
    ship.plate("Wide forward glazing", [(-7.3,10),(7.3,10),(6.1,16.9),(5.1,18.3),
                                        (-5.1,18.3),(-6.1,16.9)], 9.3, 2.7, glass, -6)
    for x in (-2.4,2.4):
        ship.box(f"Cabin glass mullion {x}",[x,16.1,11.98],[.65,3.4,.48],dark)
    ship.box("Aft service spine", [0,-13,4.6], [12,16,3], steel)
    for z in (-19,-15,-11,-7):
        ship.box(f"Cooling fin {z}", [0,z,6.6], [12,1.2,1.3], dark)
    ship.box("Mining module saddle", [0,16.3,-2.7], [13,12,6], steel)
    ship.box("Nose bumper", [0,19,-6], [15,6,2], ochre)

    for label, side in (("Port", -1), ("Starboard", 1)):
        def armor(name, points, base, height, color,taper=0):
            ship.plate(f"{label} {name}", [(side*x,z) for x,z in points], base, height, color,taper)

        # Recess the frame above the outer cargo skins to give each underside its own plane.
        armor("lower outrigger", [(13,-18),(29,-19),(32,-9),(26,4),(14,2)], -5.7, 6.7, steel)
        armor("ore container", [(21,-21),(31,-21),(34,-16),(34,8),
                                (29,14),(22,11),(20,4),(20,-16)], -6, 13, ochre, 6)
        armor("reinforced lid", [(21.5,-17),(30.6,-18),(32.1,-13),(32.1,7),
                                  (28.3,11.5),(22.5,8)], 6.2, 1.8, yellow, 7)
        for z in (-13,-3,6):
            ship.box(f"{label} cargo band {z}", [side*27,z,7.45], [10.7,1.25,1.45], steel)
        ship.box(f"{label} lower collision rail", [side*33,-4,-1.1], [2,27,3.5], dark)
        ship.box(f"{label} forward work light", [side*24,11.7,3.2], [4,2,2.5], light)
        ship.box(f"{label} recovery point", [side*13,15.5,-1], [4,7,3.3], yellow)

        faceted_nozzle(ship,f"{label} engine shroud",[side*26,-24,-1.2],5.25,7.3,dark)
        for offset in (-2.2,2.2):
            faceted_nozzle(ship,f"{label} exhaust housing {offset}",[side*26+offset,-24.4,-1.2],
                           1.9,.8,steel)
            faceted_nozzle(ship,f"{label} exhaust lamp {offset}",[side*26+offset,-24.65,-1.2],
                           1.2,.4,light)
    return ship


def miner_ships(work, previews=None, *, mule_only=False):
    designs = (("lark_prospector", lark_prospector), ("mule_excavator", mule_excavator))
    for name, design in designs[1:] if mule_only else designs:
        script=work / f"{name}.json"
        source=work / f"{name}.sc"
        export=work / f"{name}.obj"
        report=work / f"{name}.report.json"
        steps=design().steps
        script.write_text(json.dumps(steps+[step("file.export",path=str(export),chord=1.5),
                                            step("inspect.measure",summary=True)],indent=2))
        subprocess.run(["solidcraft-cli","run",str(script),"--results","--json-out",str(report),
                        "--save",str(source),"--quiet"],check=True)
        results=json.loads(report.read_text())
        assert not results[-2].get("skipped"),name
        measured=results[-1]["bodies"]
        expected=sum(item["command"]=="appearance.assign" for item in steps)
        assert len(measured)==expected and all(body["closed"] for body in measured),name
        for path in (source,export,export.with_suffix(".mtl")):
            copyfile(path,MODELS/path.name)
        if previews:
            subprocess.run(["solidcraft-cli","snapshot",str(source),"--out",str(previews/f"{name}.png"),
                            "--width","960","--height","600","--view","iso","--no-grid","--no-axes"],check=True)
        print(f"{name}: {len(measured)} closed Solid Craft bodies",flush=True)


def cinder_works(work, previews=None):
    station=Design(longitudinal_offset=120)
    steel, dark, rust = "#758286", "#303b46", "#ab613a"
    ochre, glass, light = "#dab16c", "#438492", "#9debd8"
    station.plate("Refinery keel", [(-420,-1710),(420,-1710),(545,-1470),(525,-700),
                  (305,-245),(-305,-245),(-525,-700),(-545,-1470)], -210, 235, dark)
    station.plate("Furnace block", [(-285,-1490),(285,-1490),(376,-1160),(306,-565),
                  (-306,-565),(-376,-1160)], 2, 245, rust, 5)
    station.box("Aft power deck", (0,-1520,92), (905,245,188), steel)
    for sign, side in ((-1,"Port"),(1,"Starboard")):
        station.plate(f"{side} conveyor wing",
                      [(sign*x,z) for x,z in [(293,-1390),(795,-1460),(1040,-1230),(991,-820),
                                               (712,-549),(330,-690)]], -112, 165, steel)
        station.box(f"{side} walk gantry", (sign*489,-700,137), (293,97,51), ochre)
        station.tube(f"{side} transfer main", (sign*467,-1170,91), 47, 470, "Y", rust)
        for i,z in enumerate((-1240,-925),1):
            x=sign*(775 if i==1 else 792)
            station.tube(f"{side} separator {i}", (x,z,8), 133, 264, "Z", rust)
            station.tube(f"{side} separator collar {i}", (x,z,221), 145, 35, "Z", steel)
            station.tube(f"{side} separator cap {i}", (x,z,272), 104, 49, "Z", ochre)
            station.tube(f"{side} exhaust crown {i}", (x,z,318), 47, 52, "Z", dark)
        for i,x in enumerate((365,425,485,545,605),1):
            station.box(f"{side} gantry light {i}", (sign*x,-688,156), (20,13,16), light)
        for i,z in enumerate((-1425,-1285,-1145,-1005),1):
            station.box(f"{side} keel radiator {i}", (sign*448,z,-245), (153,46,87), dark)
    station.tube("Furnace stack", (0,-1210,211), 136, 304, "Z", dark)
    station.tube("Furnace stack cap", (0,-1210,492), 150, 43, "Z", ochre)
    station.box("Operations bridge", (0,-746,257), (331,106,65), steel)
    station.box("Operations bridge glass", (0,-689,263), (292,15,28), glass)
    station.longitudinal_offset=0
    capital_dock(station, steel, dark, rust, light, ochre)

    script=work/"cinder_works.json"
    model=work/"cinder_works.sc"
    export=work/"cinder_works.obj"
    report=work/"cinder_works.report.json"
    script.write_text(json.dumps(station.steps+[step("file.export",path=str(export),chord=4),
                                                step("inspect.measure",summary=True)],indent=2))
    subprocess.run(["solidcraft-cli","run",str(script),"--results","--json-out",str(report),
                    "--save",str(model),"--quiet"],check=True)
    bodies=json.loads(report.read_text())[-1]["bodies"]
    expected=sum(item["command"]=="appearance.assign" for item in station.steps)
    assert len(bodies)==expected and all(body["closed"] for body in bodies)
    for path in (model,export,export.with_suffix(".mtl")):
        copyfile(path,MODELS/path.name)
    if previews:
        subprocess.run(["solidcraft-cli","snapshot",str(model),"--out",str(previews/"cinder_works.png"),
                        "--width","960","--height","600","--view","iso","--no-grid","--no-axes"],check=True)
    print(f"Cinder Works: {len(bodies)} closed Solid Craft bodies",flush=True)


def machines(work):
    def make(name,parts):
        steps,volumes=[],[]
        for label,center,size,color in parts:
            width,length,height=cad(size)
            steps.append(step("solid.box",center=cad(center),length=width,width=length,height=height,
                              operation="new",body_name=label,name=label))
            steps.append(step("appearance.assign",bodies=[label],color=color))
            volumes.append(width*length*height)
        build(name,steps,volumes,work)

    cinder_works(work)
    miner_ships(work)
    make("survey_laser",[("Housing",(0,0,0),(8,8,20),"#466d73"),
                         ("Emitter",(0,0,11),(5,4,4),"#9bf2cc")])
    make("deep_cut_laser",[("Housing",(0,0,0),(10,9,23),"#725945"),
                           ("Thermal shroud",(0,0,8),(12,11,5),"#f3bf78"),
                           ("Focused emitter",(0,0,13),(6,5,4),"#c3fcaa")])


def vec_literal(v):
    return "{"+",".join(f"{n:.6f}f" for n in v)+"}"


def vein_code(veins):
    code=["static const PatternStroke patterns[MINING_PATTERNS][MINING_STROKES]={"]
    for pattern in PATTERNS:
        code.append("    {"+",".join("{"+",".join(map(str,stroke))+"}" for stroke in pattern)+"},")
    code+=["};","static const VeinFacet cad_vein_facets[]={"]
    counts=[0]
    for vein in veins:
        assert vein and all(len(f)==3 for f in vein)
        code+=["    {"+",".join(vec_literal(p) for p in face)+"}," for face in vein]
        counts.append(counts[-1]+len(vein))
    return code+["};","static const unsigned vein_offsets[]={"+",".join(map(str,counts))+"};"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    models=parser.add_mutually_exclusive_group()
    models.add_argument("--geology-only",action="store_true")
    models.add_argument("--veins-only",action="store_true")
    models.add_argument("--ships-only",action="store_true")
    models.add_argument("--mule-only",action="store_true")
    models.add_argument("--station-only",action="store_true")
    parser.add_argument("--previews",type=Path)
    args = parser.parse_args()
    if args.previews:
        args.previews = args.previews.resolve()
        args.previews.mkdir(parents=True,exist_ok=True)
    MODELS.mkdir(parents=True,exist_ok=True)
    if args.ships_only or args.mule_only or args.station_only:
        with TemporaryDirectory(prefix="brink-miner-cad-") as temp:
            if args.station_only:
                cinder_works(Path(temp),args.previews)
            else:
                miner_ships(Path(temp),args.previews,mule_only=args.mule_only)
        return
    surfaces = [rock_surface(scales,relief,VEIN_FACES[i],i)
                for i,(_,scales,relief) in enumerate(ROCKS)]
    with TemporaryDirectory(prefix="brink-mining-cad-") as temp:
        work=Path(temp)
        veins=[vein_model(i,pattern,work) for i,pattern in enumerate(PATTERNS,1)]
        if args.veins_only:
            prefix=SOURCE.read_text().split("static const PatternStroke",1)[0]
            SOURCE.write_text(prefix+"\n".join(vein_code(veins))+"\n")
            return
        rocks=[rock_model(rock[0],surface,work) for rock,surface in zip(ROCKS,surfaces)]
        offsets=[fracture_view(rock[0],surface,work,args.previews) for rock,surface in zip(ROCKS,surfaces)]
        if not args.geology_only:
            machines(work)
    code=["/* SolidCraft export data. Regenerate with tools/create_mining_models.py. */",
          "static const Vec rock_caps[MINING_ROCKS][MINING_FACES][3]={"]
    for rock,_ in rocks:
        code+=["    {",*["        {"+",".join(map(vec_literal,face))+"}," for face in rock],"    },"]
    code+=["};","static const unsigned vein_faces[MINING_ROCKS][MINING_VEINS]={"]
    for faces in VEIN_FACES:
        code.append("    {"+",".join(map(str,faces))+"},")
    code+=["};","static const Vec cad_shard_tips[MINING_ROCKS][MINING_FACES]={"]
    for _,tips in rocks:
        code+=["    {",*["        "+vec_literal(tip)+"," for tip in tips],"    },"]
    code+=["};","static const Vec cad_shard_offsets[MINING_ROCKS][MINING_FACES]={"]
    for rock in offsets:
        code+=["    {",*["        "+vec_literal(offset)+"," for offset in rock],"    },"]
    SOURCE.write_text("\n".join(code+["};",*vein_code(veins)])+"\n")


if __name__=="__main__":
    main()
