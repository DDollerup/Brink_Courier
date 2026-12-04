"""Bake the sky and interface textures offline."""
from pathlib import Path
import math
import random
import struct

from PIL import Image, ImageDraw, ImageFont

BASE = Path(__file__).resolve().parents[1]
OUT = BASE / "assets"
FONT = Path("/usr/share/fonts/TTF/DejaVuSansMono.ttf")
BOLD = Path("/usr/share/fonts/TTF/DejaVuSansCondensed-Bold.ttf")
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


def write_pack():
    with (OUT / "visuals.bin").open("wb") as pack:
        pack.write(struct.pack("<4sI",b"BCV1",len(images)))
        for name,image in images.items():
            pack.write(struct.pack("<24sHH",name.encode("ascii"),*image.size))
            pack.write(image.tobytes())


if __name__ == "__main__":
    backdrop()
    interface()
    write_pack()
