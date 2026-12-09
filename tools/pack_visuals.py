"""Bake the sky and interface textures offline."""
from pathlib import Path
import math
import random
import struct

from PIL import Image, ImageDraw, ImageFont

BASE = Path(__file__).resolve().parents[1]
OUT = BASE / "assets"
FONT_DIR = next((path for path in (Path("/usr/share/fonts/TTF"), Path("/usr/share/fonts/truetype/dejavu"))
                 if (path / "DejaVuSansMono.ttf").is_file()), Path("/usr/share/fonts/TTF"))
FONT = FONT_DIR / "DejaVuSansMono.ttf"
BOLD = FONT_DIR / "DejaVuSansCondensed-Bold.ttf"
ICE, AMBER, PAPER, RED = "#87E8E5", "#EFB76A", "#E8EDF2", "#FA8F83"
PANEL, EDGE = "#0D1C2C", "#38566A"
images = {}


def make(name, size, background=None):
    image = Image.new("RGBA", size, background)
    images[name] = image
    return ImageDraw.Draw(image)


def panel(name, width, height, accent=ICE):
    painter = make(name, (width, height))
    outline = [(0,0),(width-15,0),(width-1,14),(width-1,height-1),
               (14,height-1),(0,height-15)]
    painter.polygon(outline, fill=PANEL, outline=EDGE)
    painter.line([(0,0),(min(width-18,62),0)], fill=accent, width=3)
    return painter


def backdrop():
    rng = random.Random(168)
    w, h = 960, 544
    image = Image.new("RGBA", (w,h))
    pixels = image.load()
    for y in range(h):
        for x in range(w):
            longitude = math.tau*x/w
            glow = math.exp(-1.6*(1-math.cos(longitude-4.8))-(y-230)**2/32800)
            band = math.exp(-(y-(260+55*math.sin(longitude+.6)))**2/3400)
            pixels[x,y] = (int(5+11*glow+3*band),int(10+25*glow+8*band),
                           int(20+37*glow+13*band),255)
    painter = ImageDraw.Draw(image)
    for _ in range(430):
        x,y = rng.randrange(w),rng.randrange(h)
        b = rng.randint(55,146)
        painter.point((x,y),fill=(b,b,min(255,b+25),255))
    for _ in range(26):
        x,y = rng.randrange(w),rng.randrange(h)
        b = rng.randint(140,224)
        painter.ellipse((x,y,x+1,y+1),fill=(b,b,min(255,b+22),255))
    images["space"] = image


def interface():
    panel("mission", 656, 82)
    panel("status", 288, 108)
    panel("radio", 664, 57, AMBER)
    panel("radar", 150, 150)
    panel("tray", 486, 478)
    panel("details", 410, 478, AMBER)
    panel("modal", 626, 253, AMBER)
    panel("subtitle", 884, 91)
    make("matte", (2,2), "#040810")
    row = make("row", (442,43))
    row.rectangle((0,0,441,42),fill="#142639",outline="#223C50")
    focus = make("focus", (442,43))
    focus.rectangle((0,0,441,42),fill="#204253",outline=ICE)
    focus.rectangle((0,0,4,42),fill=ICE)
    screen = make("scrim", (2,2), (3,8,15,175))
    del screen
    for name,color in [("amber",AMBER),("ice",ICE),("red",RED),("rail","#294256")]:
        make(name,(2,2),color)
    reticle = make("aim", (65,65))
    for a,b in [((3,32),(20,32)),((44,32),(61,32)),((32,3),(32,20)),((32,44),(32,61))]:
        reticle.line([a,b],fill=ICE,width=2)
    reticle.ellipse((30,30,34,34),fill=ICE)
    objective = make("mark",(33,33))
    objective.line([(16,1),(31,16),(16,31),(1,16),(16,1)], fill=AMBER, width=3)
    for name,color in [("contact",RED),("lock",ICE)]:
        lock = make(name,(53,53))
        for x,y,sx,sy in [(2,2,1,1),(50,2,-1,1),(2,50,1,-1),(50,50,-1,-1)]:
            lock.line([(x,y+sy*12),(x,y),(x+sx*12,y)],fill=color,width=3)
    arrow = make("arrow",(47,47))
    arrow.polygon([(23,2),(39,28),(23,19),(7,28)],fill=AMBER)
    grid = make("grid",(114,114))
    for radius in (21,40,55):
        grid.ellipse((57-radius,57-radius,57+radius,57+radius),outline="#355268",width=1)
    grid.line([(57,0),(57,113)],fill="#355268",width=1)
    grid.line([(0,57),(113,57)],fill="#355268",width=1)
    grid.polygon([(57,50),(62,62),(57,59),(52,62)],fill=PAPER)
    for name,color in [("pip_enemy",RED),("pip_nav",AMBER),("pip_friend",ICE)]:
        pip = make(name,(9,9))
        pip.polygon([(4,0),(8,4),(4,8),(0,4)],fill=color)
    lead = make("lead",(22,22))
    lead.line([(11,1),(20,6),(20,15),(11,20),(1,15),(1,6),(11,1)],
              fill=ICE,width=2)
    lead.point((11,11),fill=PAPER)
    bolt = make("bolt",(48,10))
    bolt.polygon([(0,5),(21,1),(43,2),(47,5),(43,7),(21,8)],fill=ICE)
    bolt.line([(12,5),(45,5)],fill=PAPER,width=2)
    # Small additive-looking halo for the Cutter's running lights.
    make("drive_glow", (40, 40))
    glow = images["drive_glow"]
    for y in range(40):
        for x in range(40):
            radius = math.hypot(x-19.5, y-19.5)
            if radius < 20:
                core = max(0, 1-radius/6)
                halo = max(0, 1-radius/20)**3
                glow.putpixel((x, y), (int(88+167*core), int(225+30*core),
                                       255, min(255, int(193*core+118*halo))))
    shot = make("flash",(34,34))
    shot.ellipse((9,9,24,24),outline=ICE,width=2)
    shot.ellipse((14,14,19,19),fill=PAPER)
    impact = make("scene_impact",(34,34))
    impact.ellipse((4,4,29,29),outline=AMBER,width=2)
    impact.polygon([(17,1),(20,13),(33,17),(20,20),(17,33),(14,20),(1,17),(14,14)],
                   fill=AMBER)
    impact.ellipse((13,13,21,21),fill=PAPER)
    font = ImageFont.truetype(str(FONT), 21)
    sheet = make("font",(16*24,6*30))
    for index in range(95):
        sheet.text(((index%16)*24,(index//16)*30+3),chr(index+32),font=font,fill="white")
    title = ImageFont.truetype(str(BOLD), 34)
    banner = make("title",(380,50))
    banner.text((0,0),"BRINK COURIER",font=title,fill=PAPER)


def portraits():
    for name in ("vale", "tamsin", "orel"):
        with Image.open(BASE / "art" / "portraits" / f"{name}.png") as image:
            images[f"portrait_{name}"] = image.convert("RGBA").resize((96, 96), Image.Resampling.LANCZOS)


def control_icons():
    # Same order as control_glyphs in main.c. Eight 80 x 32 cells per row.
    caps, rim = "#091625", "#658999"
    faces = ["cross", "circle", "square", "triangle"]
    directions = {"dpad": "", "up": "U", "down": "D", "vertical": "UD",
                  "horizontal": "LR", "left": "L", "right": "R"}
    names = faces + list(directions) + ["ls", "rs", "l", "r", "start", "select"]
    atlas = Image.new("RGBA", (640, 96))
    stick_font = ImageFont.truetype(str(BOLD), 14)
    cap_font = ImageFont.truetype(str(BOLD), 16)
    for i, name in enumerate(names):
        cell = Image.new("RGBA", (80, 32))
        d = ImageDraw.Draw(cell)
        if name in faces or name in ("ls", "rs"):
            d.ellipse((2,2,29,29), fill=caps, outline=rim, width=2)
        if name == "cross":
            for start, end in [((10,10),(21,21)), ((10,21),(21,10))]:
                d.line((start,end), fill="#A9D6FF", width=3)
        elif name == "circle":
            d.ellipse((9,9,22,22), outline="#FF9E98", width=3)
        elif name == "square":
            d.rectangle((9,9,22,22), outline="#D6BCF7", width=3)
        elif name == "triangle":
            d.line(((16,8),(23,22),(8,22),(16,8)), fill="#9EE1C1", width=3, joint="curve")
        elif name in directions:
            d.polygon(((10,2),(21,2),(21,10),(29,10),(29,21),(21,21),
                       (21,29),(10,29),(10,21),(2,21),(2,10),(10,10)), fill=caps, outline=rim, width=2)
            arrows = {"U": ((15,5),(12,10),(19,10)), "D": ((15,26),(12,21),(19,21)),
                      "L": ((5,15),(10,12),(10,19)), "R": ((26,15),(21,12),(21,19))}
            for direction, points in arrows.items():
                d.polygon(points, fill=ICE if not directions[name] or direction in directions[name] else "#446271")
        elif name in ("ls", "rs"):
            d.ellipse((7,7,24,24), outline=ICE, width=1)
            d.text((16,16), name[0].upper(), font=stick_font, fill=PAPER, anchor="mm")
        elif name in ("l", "r"):
            points = ((3,12),(11,6),(44,6),(44,25),(3,25))
            if name == "r":
                points = tuple((47-x,y) for x,y in points)
            d.polygon(points, fill=caps, outline=rim, width=2)
            d.text((24,16), name.upper(), font=cap_font, fill=PAPER, anchor="mm")
        else:
            d.rounded_rectangle((2,4,77,27), radius=11, fill=caps, outline=rim, width=2)
            d.text((40,16), name.upper(), font=cap_font, fill=PAPER, anchor="mm")
        atlas.paste(cell, (80*(i%8),32*(i//8)))
    images["controls"] = atlas


def cargo_icons():
    ores = (
        ("ore_ferrite","#cd8b52","#ffe0a5","#754d38",[(4,33),(10,15),(24,8),(41,19),(45,32),(29,41),(12,40)],(24,25)),
        ("ore_cobalt","#6b9bdf","#b9e8ff","#315286",[(8,37),(7,23),(17,14),(27,5),(38,15),(42,34),(33,42),(16,44)],(26,26)),
        ("ore_silicate","#76c3aa","#cbffe4","#355f63",[(4,35),(9,20),(26,16),(34,8),(43,21),(41,37),(25,43)],(25,28)),
        ("ore_copper","#ce755c","#ffd3ac","#7e493e",[(4,30),(15,12),(30,14),(42,8),(44,27),(34,42),(16,39)],(27,27)),
        ("ore_iridium","#ad88d1","#ecd2ff","#594873",[(5,34),(11,18),(22,18),(29,5),(43,15),(42,35),(30,43),(16,43)],(27,25)),
    )
    for name,color,light,shade,outline,center in ores:
        d=make(name,(48,48))
        d.polygon([(x,y+2) for x,y in outline], fill="#080f19")
        d.polygon(outline,fill=color,outline=shade,width=2)
        d.polygon([outline[1],outline[2],outline[3],center],fill=light)
        d.polygon([center,*outline[4:]],fill=shade)
        d.line([outline[1],center,outline[-1]],fill=color,width=2)


def site_icons():
    names=("dock","cargo","jump","relay","salvage","mining","bounty","shipyard")
    for name in names:
        d=make("site_"+name,(28,28))
        d.rounded_rectangle((1,1,26,26),radius=4,fill="#0b1826",outline="#426279")
        if name=="dock":
            d.line(((6,9),(6,20),(22,20),(22,9)),fill=ICE,width=2)
            d.line(((14,6),(14,16),(10,12)),fill=ICE,width=2)
            d.line(((14,16),(18,12)),fill=ICE,width=2)
        elif name=="cargo":
            d.rectangle((6,7,21,21),outline=ICE,width=2)
            d.line(((6,12),(21,12),(21,7)),fill=ICE,width=2)
            d.line(((13,8),(13,20)),fill=ICE,width=2)
        elif name=="jump":
            d.ellipse((6,5,21,22),outline=ICE,width=2)
            d.line(((8,14),(20,14),(16,10)),fill=ICE,width=2)
            d.line(((20,14),(16,18)),fill=ICE,width=2)
        elif name=="relay":
            d.line(((8,21),(14,8),(20,21),(8,21)),fill=ICE,width=2)
            d.arc((4,3,24,17),190,350,fill=ICE,width=2)
        elif name=="salvage":
            d.polygon(((5,12),(13,6),(21,10),(22,18),(14,22),(7,19)),outline=ICE,width=2)
            d.line(((13,6),(11,14),(22,18)),fill=ICE,width=2)
        elif name=="mining":
            d.line(((6,21),(17,10)),fill=ICE,width=3)
            d.arc((7,6,24,18),195,340,fill=ICE,width=3)
        elif name=="bounty":
            d.ellipse((6,6,21,21),outline=AMBER,width=2)
            d.line(((14,4),(14,10)),fill=AMBER,width=2)
            d.line(((14,18),(14,24)),fill=AMBER,width=2)
            d.line(((4,14),(10,14)),fill=AMBER,width=2)
            d.line(((18,14),(24,14)),fill=AMBER,width=2)
        else:
            d.line(((5,21),(5,9),(9,5),(19,5),(23,9),(23,21)),fill=ICE,width=2)
            d.polygon(((8,19),(14,9),(20,19),(14,17)),fill=ICE)


def write_pack():
    with (OUT / "visuals.bin").open("wb") as pack:
        pack.write(struct.pack("<4sI",b"BCV1",len(images)))
        for name,image in images.items():
            pack.write(struct.pack("<24sHH",name.encode("ascii"),*image.size))
            pack.write(image.tobytes())


if __name__ == "__main__":
    backdrop()
    interface()
    portraits()
    control_icons()
    cargo_icons()
    site_icons()
    with Image.open(BASE / "art" / "maps" / "breakwater-system.png") as sector:
        images["breakwater_map"] = sector.convert("RGBA").resize((320, 320), Image.Resampling.LANCZOS)
    with Image.open(BASE / "art" / "hud" / "weapons.png") as weapons:
        images["weapon_icons"] = weapons.convert("RGBA")
    write_pack()
