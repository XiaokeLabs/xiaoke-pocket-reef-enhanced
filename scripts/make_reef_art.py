"""Rasterize the original reef illustration and every fish pose at its display size."""
import math
import random
from pathlib import Path
from itertools import groupby
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
S = 4  # Coverage samples per physical pixel axis.


def curve(points, closed=False):
    """Interpolate a Catmull-Rom contour through the artist's control points."""
    pts = ([points[-1]] + points + points[:2] if closed
           else [points[0]] + points + [points[-1]])
    result = []
    for a, b, c, d in zip(pts, pts[1:], pts[2:], pts[3:]):
        for j in range(8):
            t = j / 8
            result.append(tuple(.5 * (2*q + (-p+r)*t + (2*p-5*q+4*r-s)*t*t
                                      + (-p+3*q-3*r+s)*t**3)
                                for p, q, r, s in zip(a, b, c, d)))
    return result + [points[0] if closed else points[-1]]


class Plate:
    def __init__(self, w, h, scale=1, top=0):
        self.image = Image.new('RGBA', (w*S, h*S))
        self.draw = ImageDraw.Draw(self.image)
        self.scale, self.top, self.size = scale*S, top, (w, h)

    def coords(self, pts):
        return [(round(x*self.scale), round((y-self.top)*self.scale)) for x, y in pts]

    def shape(self, pts, color, smooth=True):
        self.draw.polygon(self.coords(curve(pts, True) if smooth else pts), fill=color)

    def line(self, pts, color, width=1):
        self.draw.line(self.coords(curve(pts)), fill=color,
                       width=max(1, round(width*self.scale)), joint='curve')

    def oval(self, x, y, rx, ry, color):
        self.draw.ellipse(self.coords([(x-rx, y-ry), (x+rx, y+ry)]), fill=color)

    def finish(self):
        return self.image.resize(self.size, Image.Resampling.LANCZOS)


def reef():
    rng = random.Random(6026)
    top = 116
    p = Plate(240, 209-top, top=top)
    p.draw.rectangle((0, 0, 240*S, (209-top)*S), fill='#020912')

    # Far pinnacles and the blue shelf under the left-hand coral colony.
    p.shape([(-12,180),(0,163),(10,153),(23,162),(40,155),(54,173),(78,173),
             (98,188),(132,183),(150,169),(169,174),(189,155),(203,159),
             (224,139),(248,133),(248,216),(-12,216)], '#092337')
    p.shape([(-8,178),(12,163),(23,169),(33,164),(47,177),(65,174),(78,185),
             (110,194),(146,190),(171,173),(191,178),(218,155),(249,151),
             (249,215),(-8,215)], '#10404c')
    # Green fronds and turquoise feathery caulerpa.
    def fern(x, y, h, lean, dark, light):
        tip = (x+lean, y-h)
        p.line([(x,y),(x+lean*.22,y-h*.5),tip],dark,1.6)
        for j in range(1, 10):
            f=j/10
            mid=x+lean*f*f
            spread=math.sin(math.pi*f)**.7*h*.23
            for sign in [-1,1]:
                leaf=[(mid,y-h*f+1),(mid+sign*spread*.5,y-h*f-1),
                      (mid+sign*spread,y-h*f-5),(mid+sign*spread*.4,y-h*f-4)]
                p.shape(leaf,light if (j+sign)%3==0 else dark)
    for x,h,lean in [(4,35,-9),(17,41,-8),(65,33,-12),(60,29,6),(76,24,8),
                     (157,25,-3),(170,36,9),(206,27,-12),(237,52,-7)]:
        fern(x,199,h,lean,'#198870','#66db84')

    # Sea fans split into unequal branches; tips catch more of the light.
    def fan(x, y, length, angle, depth, colors, width):
        turn=rng.uniform(-.11,.11)
        end=(x+length*math.sin(angle+turn),y-length*math.cos(angle+turn))
        mid=(x+length*.46*math.sin(angle),y-length*.46*math.cos(angle))
        color=colors[min(len(colors)-1,depth)]
        p.line([(x,y),mid,end],color,width)
        p.oval(*end,width*.49,width*.51,color)
        if depth:
            for sign in [-1,1]:
                fan(*end,length*rng.uniform(.61,.79),angle+turn+sign*rng.uniform(.29,.67),
                    depth-1,colors,max(.95,width*.69))
    for x,y,h,angle,depth,colors,w in [
        (32,196,22,-.39,4,['#ff96b4','#ff6995','#f2437e','#b23470','#7b285f'],5.8),
        (24,192,17,.45,3,['#ffd69e','#ff9c7c','#eb5d68','#b53669'],4.8),
        (192,198,14,.12,4,['#cea0ff','#a578e9','#7754bc','#6345a2','#49367f'],4.4)]:
        fan(x,y,h,angle,depth,colors,w)

    # Sand channel, ripples, scattered grains and blue-violet live rock.
    p.shape([(-9,196),(13,188),(42,194),(78,199),(110,193),(137,190),
             (158,194),(183,192),(215,181),(249,183),(249,219),(-9,219)], '#5e7981')
    p.shape([(-8,202),(20,196),(45,199),(78,202),(112,197),(140,193),
             (164,198),(193,196),(224,188),(249,192),(249,217),(-8,217)], '#b79b85')
    for _ in range(165):
        x=rng.randrange(240); y=rng.randrange(196,211)
        if y>=200+3*math.sin(x*.046):
            p.oval(x,y,rng.uniform(.35,1.65),rng.uniform(.35,.75),
                   rng.choice(['#ffdfaa','#5a6878','#ddaf87','#ffe9c0','#819598']))
    def rock(x,y,w,h):
        p.shape([(x-w,y),(x-w*.82,y-h*.56),(x-w*.3,y-h),(x+w*.32,y-h*.83),
                 (x+w*.79,y-h*.93),(x+w,y-h*.23),(x+w*.64,y+1)],'#414970')
        p.shape([(x-w*.86,y-h*.54),(x-w*.3,y-h),(x+w*.31,y-h*.83),
                 (x+w*.76,y-h*.91),(x+w*.45,y-h*.52),(x-w*.18,y-h*.64)],'#688ba1')
        for _ in range(7):
            p.oval(x+rng.uniform(-.68,.65)*w,y-rng.uniform(.18,.51)*h,1.4,.8,'#2c485f')
    for args in [(9,203,18,16),(39,202,14,10),(71,204,11,7),(165,203,19,12),
                 (214,198,25,16),(238,197,18,29)]:
        rock(*args)

    # Fluted peach tube sponges with dark, open mouths.
    def tube(x,y,h,r,lean):
        u,v=x+lean,y-h
        p.shape([(x-r*.63,y),(u-r,v+1),(u,v-1),(u+r,v+1),(x+r*.8,y),(x,y+2)],'#e26951')
        p.line([(x-r*.25,y),(x+lean*.5-r*.49,y-h*.5),(u-r*.51,v+2)],'#ffac69',r*.48)
        p.oval(u,v,r,r*.50,'#ffd893')
        p.oval(u+.2,v-.1,r*.66,r*.26,'#893853')
    for args in [(4,199,19,4,-3),(8,199,24,4,2),(14,201,14,3,2),(177,199,12,3,2)]:
        tube(*args)

    # Open scallop: fan-shaped shell ribs and one pearl.
    x,y=152,202
    p.shape([(x-10,y-2),(x-13,y-9),(x-10,y-13),(x-6,y-12),(x-4,y-16),
             (x,y-15),(x+3,y-17),(x+6,y-14),(x+10,y-14),(x+12,y-9),(x+8,y-3)],'#e58cca')
    for dx,dy in [(-10,-11),(-5,-13),(0,-14),(5,-14),(10,-12)]:
        p.line([(x,y-1),(x+dx*.59,y+dy*.6),(x+dx,y+dy)],'#ffcdcb',1.3)
    p.oval(x,y-2,11,3.4,'#86517c');p.oval(x+.5,y-4,2.8,2.7,'#fff1cd')
    p.line([(x-11,y-2),(x,y+1),(x+10,y-3)],'#ffbf99',2)
    # Sea star and button polyps.
    def star(x,y,r):
        pts=[]
        for j in range(10):
            ang=j*math.pi/5-.89; radius=r if j%2==0 else r*.43
            pts.append((x+math.cos(ang)*radius,y+math.sin(ang)*radius*.62))
        p.shape(pts,'#ff815a')
        for end in pts[::2]:
            p.line([(x,y),((x+end[0])/2,(y+end[1])/2),end],'#ffc477',.8)
    star(92,204,9)
    for x,y,r in [(44,197,3),(49,195,2.6),(52,199,2.8),(205,196,3),(209,193,2.6)]:
        for i in range(8):
            theta=i*math.pi/4
            p.oval(x+math.cos(theta)*r*.65,y+math.sin(theta)*r*.46,1.4,1.2,'#ffb04e')
        p.oval(x,y,r*.55,r*.44,'#903f66');p.oval(x,y,.8,.6,'#ffeb81')
    # A foreground anemone has a separate lit tip on each curled tentacle.
    for j in range(13):
        angle=(j-6)*.19
        radius=6+(j*7)%6
        tip=(75+math.sin(angle)*radius,202-math.cos(angle)*radius)
        p.line([(75+(j-6)*.48,202),(76+(j-6)*.78,198),
                (tip[0]+math.sin(j)*1.3,tip[1]+2),tip],'#f16a91',1.7)
        p.oval(*tip,1.1,1.15,'#ffc399')
    # A banded cleaner shrimp perches on the far rock above the sand.
    p.line([(218,188),(222,185),(227,185),(229,188)],'#fa8966',2.5)
    for x in (222,226):
        p.line([(x,184),(x-1,186)],'#ffedb8',1)
        p.line([(x,186),(x-1,189),(x-2,190)],'#ffc8a1',.8)
    p.line([(220,186),(216,182),(212,180)],'#ffdac2',.65)
    p.line([(220,185),(217,180),(213,178)],'#ffdac2',.65)
    return p.finish()


# Profiles share the same right-facing coordinate system; each design is
# rerasterized at every growth tier. Coordinates are never sampled from a sprite.
def fish(kind, width, pose):
    silhouettes = ['tang','surgeon','clown','angel','wrasse','royal','clown','angel']
    profiles = [
        ('#ffdf19','#ef9c0c','#fff67a','#ffbe13'), ('#277af7','#163888','#64c7ff','#ffe331'),
        ('#ff8b24','#ce4c22','#ffc058','#ffa33b'), ('#ffda5b','#c6892d','#fff3aa','#ffc961'),
        ('#56dfd8','#328bd0','#c6ffed','#ef8dba'), ('#bb57ff','#7130bc','#eab0ff','#ffcd28'),
        ('#ff594a','#bc3736','#ffb381','#ff7740'), ('#7cd1ef','#6551bb','#edfbff','#bb9bff')]
    body,shade,light,tail=profiles[kind]
    form=silhouettes[kind]
    p=Plate(width, math.ceil(width*36/54),width/54)
    tall= form in ('tang','surgeon','angel')
    ry=10 if tall else 6.5 if form=='wrasse' else 8
    cy=18
    # Tails have distinct forks or fans and three asymmetric stroke poses.
    neck=(16,cy); end=2+abs(pose)*2
    if form in ('surgeon','angel','wrasse'):
        p.shape([neck,(end+2,cy-7+pose),(end,cy-8+pose),(end+3.4,cy+pose),
                 (end,cy+8+pose),(end+2.5,cy+7+pose)],tail)
    else:
        p.shape([neck,(end+3,cy-6+pose),(end,cy-6.7+pose),(end-.6,cy+pose),
                 (end+1.2,cy+7+pose),(end+4,cy+6+pose)],tail)
    for j in [-3,3]:
        p.line([(end+2,cy+j+pose),(end+6,cy+j*.58),(13,cy)],light,.68)
    if form=='angel':
        p.shape([(18,14),(27,3),(33,.9),(34,10),(41,15)],light)
        p.shape([(17,23),(26,26),(33,35),(35,28),(40,23)],shade)
    else:
        p.shape([(17,cy-2),(21,cy-ry-1),(30,cy-ry-3),(38,cy-ry-2),(41,cy-ry+3)],body)
        p.line([(21,cy-ry),(30,cy-ry-2.5),(38,cy-ry-1.5)],light,1.2)
        p.shape([(19,cy+2),(24,cy+ry+1),(33,cy+ry+3),(31,cy+ry-1)],shade)
    outline=[(12,cy-1.8),(18,cy-ry*.52),(26,cy-ry),(35,cy-ry),
             (42,cy-ry*.65),(46,cy-2.1),(50,cy-.7),(49,cy+1.3),(45.5,cy+2.2),
             (41,cy+ry*.69),(34,cy+ry),(26,cy+ry),(19,cy+ry*.51),(12,cy+2)]
    p.shape(outline,body)
    p.line([(18,cy+ry*.40),(26,cy+ry-.7),(34,cy+ry-.6),(40,cy+ry*.67)],shade,1.8)
    if form=='clown' or form=='angel':
        for x,offset in [(17,2),(28,-1),(38,1)]:
            h=ry*(.45 if x==17 else .94 if x==28 else .86)
            stripe=[(x,cy-h),(x-1+offset,cy-h*.42),(x-2,cy+.5),(x+offset,cy+h)]
            p.line(stripe,'#443452',4.9 if form=='clown' else 3.5)
            if form=='clown': p.line(stripe,'#fff4d4',2.9)
    elif form=='surgeon':
        p.shape([(14,17),(23,12),(33,9),(42,12),(34,12),(29,16),(31,19),
                 (25,21),(19,18)],'#172f7b')
        p.oval(26,15,3,1.8,'#4bb6ff')
    elif form=='royal':
        p.shape([(12,16),(17,14),(23,11.5),(24,15),(22,20),(24,24.5),(17,22),(12,20)],tail)
        p.line([(34,19),(39,16),(44,15)],'#672b91',1.7)
    elif form=='wrasse':
        for k in [-2,1.4]:
            p.line([(17,cy+k),(25,cy+k-2),(35,cy+k+.2),(42,cy+k-1)],'#ef75a5',1.5)
    else:
        p.line([(22,18),(29,16),(36,17.5)],'#fff26a',1.5)
        p.line([(40,14),(38.5,18.5),(40.5,21)],shade,1)
    # Pectoral fin twists forward on the return stroke.
    p.shape([(34,18),(30,19),(26+pose,22.8),(30,23),(34,21)],light)
    p.line([(23,cy-ry+1),(29,cy-ry+.1),(34,cy-ry+.4)],light,1.1)
    p.oval(42.5,15.7,2.75,2.8,'#fff6c6')
    p.oval(43.1,15.8,1.85,2,'#162237')
    p.oval(43.5,15,.7,.65,'#ffffff')
    return p.finish()


def rgb565(rgb):
    r,g,b=rgb[:3]
    return (r>>3)<<11 | (g>>2)<<5 | (b>>3)


def write_values(out, name, ctype, values):
    out.write(f'inline constexpr {ctype} {name}[] = {{\n')
    for i in range(0,len(values),24):
        out.write('    '+','.join(map(str,values[i:i+24]))+',\n')
    out.write('};\n')


def main():
    with (ROOT/'main/reef_plates.hpp').open('w') as out:
        out.write('// Generated by scripts/make_reef_art.py. Native RGB565 artwork.\n'
                  '#pragma once\n#include <cstdint>\nnamespace band::plates {\n')
        runs=[]
        for shade, grouped in groupby(map(rgb565,reef().getdata())):
            runs.extend([sum(1 for _ in grouped),shade])
        write_values(out,'seabed','uint16_t',runs)
        palettes,indices,poses=[],[],[]
        for kind in range(8):
            images=[fish(kind,width,pose) for width in (40,46,51,55) for pose in (-1,0,1)]
            # Learn each species' palette from fully covered pixels only. The
            # upper two bits independently store edge coverage over moving scenery.
            samples=[rgb[:3] for im in images for rgb in im.getdata() if rgb[3]>=245]
            colors=Image.new('RGB',(len(samples),1));colors.putdata(samples)
            pal=colors.quantize(colors=64,dither=Image.Dither.NONE)
            palette=pal.getpalette()[:192]
            colors64=[tuple(palette[i:i+3]) for i in range(0,len(palette),3)]
            colors64+=(64-len(colors64))*[colors64[-1]]
            palettes.extend(map(rgb565,colors64))
            cache={}
            for im in images:
                poses.append((len(indices),*im.size))
                for r,g,b,alpha in im.getdata():
                    level=round(alpha*3/255)
                    if not level:
                        indices.append(0)
                        continue
                    key=(r,g,b)
                    if key not in cache:
                        cache[key]=min(range(64),key=lambda j:sum((a-b)**2 for a,b in zip(key,colors64[j])))
                    indices.append(level*64+cache[key])
        write_values(out,'fishPalette','uint16_t',palettes)
        write_values(out,'fishPixels','uint8_t',indices)
        out.write('struct Pose { unsigned offset; uint8_t width, height; };\ninline constexpr Pose fishPoses[] = {\n')
        for offset,w,h in poses:
            out.write(f'    {{{offset},{w},{h}}},\n')
        out.write('};\n}\n')


if __name__=='__main__':
    main()
