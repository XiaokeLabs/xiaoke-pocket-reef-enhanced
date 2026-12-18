"""Rasterize the original reef illustration and every fish pose at its display size."""
import json
import math
import random
import subprocess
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
    # A shallow valley behind the living plants. The far shelf is
    # intentionally dark so fish and the cleaning targets stay legible.
    p.shape([(-4,189),(39,156),(77,151),(102,157),(134,152),(183,155),
             (245,174),(245,215),(-4,215)],'#1e4851')
    p.shape([(96,156),(115,156),(102,166),(146,182),(166,204),
             (76,204),(107,178),(88,166)],'#487075')
    p.shape([(96,159),(106,159),(118,173),(143,183),(144,210),
             (82,208),(118,181),(99,169)],'#74908a')
    strata=random.Random(173)
    def shelf(x,y,w,h):
        def face(points,color):
            p.shape([(x+w*a,y+h*b) for a,b in points],color,False)
        face([(-1,0),(-.84,-.55),(-.21,-1),(.1,-.96),(.71,-.6),
              (.83,-.35),(1,-.12),(.44,.08)],'#112d36')
        face([(-1,0),(-.83,-.53),(-.21,-1),(.15,-.82),(-.3,-.48),
              (-.12,-.28),(-.62,-.08)],'#335863')
        face([(-.84,-.55),(-.21,-1),(.1,-.96),(.51,-.67),(.03,-.75),
              (-.32,-.57),(-.17,-.77)],'#599085')
        for j in range(9):
            f=j/11
            u=x+w*(f*.7-.75)
            v=y-h*(.44+.49*f)
            p.line([(u,v),(u+w*.24,v-h*.15),(u+w*.36,v-h*.14)],
                   strata.choice(['#233d43','#49756c','#77ac8c']),.73)
        for j in range(114):
            f=strata.uniform(-.73,.74)
            u=x+f*w
            v=y-h*(.93-.56*abs(f+.14)+strata.uniform(-.19,.06))
            p.oval(u,v,strata.uniform(.5,2.8),strata.uniform(.42,1.61),
                   strata.choice(['#284d37','#4a8042','#629854','#9eb953','#659537','#bad975']))
    for args in [(9,173,41,56),(44,171,33,40),(67,173,27,24),(160,170,38,22),
                 (205,177,42,44),(237,178,37,57),(61,191,42,34),(184,190,33,35),
                 (91,195,21,14),(156,195,16,12)]:
        shelf(*args)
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
    p.shape([(125,184),(141,187),(155,205),(90,209),(111,196),(130,190)],'#829887')
    p.shape([(-8,202),(20,196),(45,199),(78,202),(112,197),(140,193),
             (164,198),(193,196),(224,188),(249,192),(249,217),(-8,217)], '#b79b85')
    for j in range(8):
        x=22+j*29
        y=198+3*math.sin(x*.046)
        p.line([(x-10,y+3),(x-1,y+1),(x+9,y+.4),(x+18,y+2)],
               '#848e7b',.8)
        p.line([(x-8,y+4),(x+1,y+2),(x+10,y+1.4)],'#c0ae91',.54)
    for _ in range(210):
        x=rng.randrange(240); y=rng.randrange(196,211)
        if y>=200+3*math.sin(x*.046):
            p.oval(x,y,rng.uniform(.35,1.65),rng.uniform(.35,.75),
                   rng.choice(['#ffdfaa','#5a6878','#ddaf87','#ffe9c0','#819598']))
    def rock(x,y,w,h):
        p.shape([(x-w,y),(x-w*.82,y-h*.56),(x-w*.3,y-h),(x+w*.32,y-h*.83),
                 (x+w*.79,y-h*.93),(x+w,y-h*.23),(x+w*.64,y+1)],'#414970')
        p.shape([(x-w*.86,y-h*.54),(x-w*.3,y-h),(x+w*.31,y-h*.83),
                 (x+w*.76,y-h*.91),(x+w*.45,y-h*.52),(x-w*.18,y-h*.64)],'#688ba1')
        p.line([(x-w*.85,y-h*.51),(x-w*.30,y-h*.86),(x+w*.21,y-h*.76)],
               '#7b9aa6',.6)
        p.line([(x-w*.46,y-h*.44),(x-w*.14,y-h*.49),(x+w*.07,y-h*.29),
                (x+w*.40,y-h*.32)],'#263b5d',.72)
        for _ in range(10):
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


# Keep the tiny device and the high-DPI browser on one projection model.
# Only regeneration needs Node. Firmware builds use the checked-in atlas.
VIEWS = 17


def write_contours(contours, stroke):
    lines = ['// Generated from the LAN vector paths by scripts/make_reef_art.py.',
             '#pragma once', '#include <cstdint>', 'namespace band::contours {']
    for name, paths in contours.items():
        assert name.isidentifier() and paths
        lines.append('inline constexpr int8_t '+name+'[]={')
        for ink, *xy in paths:
            assert 0 <= ink < 4 and 4 <= len(xy) <= 254 and len(xy) % 2 == 0
            assert all(isinstance(p, int) and -127 <= p <= 127 for p in xy)
            lines.append('    '+','.join(map(str, [ink, len(xy)//2, *xy]))+',')
        lines.append('};')
    assert len(stroke) >= 4
    lines.append('inline constexpr int8_t mantaStroke[][24]={')
    for row in stroke:
        assert len(row)==24 and all(isinstance(p,int) and -127<=p<=127 for p in row)
        lines.append('    {'+','.join(map(str,row))+'},')
    lines.extend(['};', '}'])
    (ROOT/'main/luminous_paths.hpp').write_text('\n'.join(lines)+'\n')


def mouth_model():
    page = (ROOT/'main/play.html').read_text()
    start = page.index('// Fish volume.')
    shader = page[start:page.index('// End fish volume.', start)]
    query = 'console.log(JSON.stringify([mouthProfiles,fishDepths,fishColors,growthWidths,waterLines,mantaStroke]));'
    profiles,depths,colors,widths,contours,stroke=json.loads(subprocess.check_output(['node', '-'], input=(shader+query).encode()))
    assert len(profiles)==10 and len(depths)==len(colors)==8  # Two procedural swimmers
    assert len(widths)==len(profiles)
    for row in widths:
        assert len(row)==4 and row==sorted(set(row)) and all(isinstance(n,int) and 0<n<=96 for n in row)
    write_contours(contours,stroke)
    return shader,profiles,depths,colors,widths


def write_mouths(profiles,depths,colors,widths):
    fields=('reach','height','curve','width','gape','fullness')
    lines=['// Generated by scripts/make_reef_art.py from the fish mesh in play.html.',
           '#pragma once', 'namespace band {', 'struct MouthProfile { float '+', '.join(fields)+'; };',
           'inline constexpr MouthProfile mouthProfiles[]={']
    for profile in profiles:
        lines.append('    {'+', '.join(f'{float(profile[k])}f' for k in fields)+'},')
    lines+=['};', 'inline constexpr int growthWidths[][4]={']
    lines+=['    {'+', '.join(map(str,row))+'},' for row in widths]
    lines+=['};',
            'inline constexpr float fishDepths[]={'+', '.join(f'{float(d)}f' for d in depths)+'};',
            'inline constexpr unsigned short fishSkin[]={'+
            ', '.join(hex(rgb565(bytes.fromhex(c[0][1:]))) for c in colors)+'};', '}']
    (ROOT/'main/mouth_profiles.hpp').write_text('\n'.join(lines)+'\n')


def surfaces(shader,widths):
    emit = f'''
    for(let species=0;species<8;species++)for(const size of {widths}[species])
      for(let angle=1;angle<{VIEWS};angle++)
        process.stdout.write(fishVolume(species,2*angle/{VIEWS-1}-1,size*{S},Math.ceil(size*2/3)*{S}));
    '''
    pixels = subprocess.check_output(['node', '-'], input=(shader+emit).encode())
    at = 0
    for kind in range(8):
        poses = []
        for width in widths[kind]:
            h = math.ceil(width*2/3)
            length = width*h*S*S*4
            poses.append(None)
            for view in range(1,VIEWS):
                im = Image.frombytes('RGBA', (width*S, h*S), pixels[at:at+length])
                at += length
                poses.append(im.resize((width,h), Image.Resampling.LANCZOS))
            # Changing the intended heading must not flash a different
            # quantized edge while the animal is still broadside.
            poses[-VIEWS]=poses[-1].transpose(Image.Transpose.FLIP_LEFT_RIGHT)
        yield poses
    assert at == len(pixels)


def rgb565(rgb):
    r,g,b=rgb[:3]
    return (r>>3)<<11 | (g>>2)<<5 | (b>>3)


def write_values(out, name, ctype, values):
    out.write(f'inline constexpr {ctype} {name}[] = {{\n')
    for i in range(0,len(values),24):
        out.write('    '+','.join(map(str,values[i:i+24]))+',\n')
    out.write('};\n')


def write_seabed(out):
    # One indexed colour and one length byte per run. Keep the final
    # 240 x 93 pixel grid and stream straight into a clipped LCD strip.
    plate=reef().convert('RGB').quantize(colors=240, dither=Image.Dither.NONE)
    table=plate.getpalette()
    palette=[rgb565(table[i:i+3]) for i in range(0,len(table),3)]
    runs=[]
    for index, pixels in groupby(plate.getdata()):
        n=sum(1 for _ in pixels)
        while n:
            count=min(n,255)
            runs.extend([count,index])
            n-=count
    assert sum(runs[::2])==240*93 and max(runs[1::2])<len(palette)
    write_values(out,'bedPalette','uint16_t',palette)
    write_values(out,'seabed','uint8_t',runs)


def main():
    # Do not truncate the checked-in resource if regeneration fails.
    from io import StringIO
    with StringIO() as out:
        out.write('// Generated by scripts/make_reef_art.py. Native RGB565 artwork.\n'
                  '#pragma once\n#include <cstdint>\nnamespace band::plates {\n')
        write_seabed(out)
        palettes,indices,columns,poses,footprints=[],[],[],[],[]
        shader,profiles,depths,skin_colors,widths=mouth_model()
        for images in surfaces(shader,widths):
            for start in range(0,len(images),VIEWS):
                boxes=[im.getchannel('A').point(lambda a:255 if round(a*3/255) else 0).getbbox()
                       for im in images[start:start+VIEWS]]
                footprints.append((min(b[0] for b in boxes),min(b[1] for b in boxes),
                                   max(b[2] for b in boxes),max(b[3] for b in boxes)))
            samples=[rgb[:3] for im in images for rgb in im.getdata() if rgb[3]>=128]
            colors=Image.new('RGB',(len(samples),1));colors.putdata(samples)
            pal=colors.quantize(colors=64,dither=Image.Dither.NONE)
            palette=pal.getpalette()[:192]
            colors64=[tuple(palette[i:i+3]) for i in range(0,len(palette),3)]
            colors64+=(64-len(colors64))*[colors64[-1]]
            palettes.extend(map(rgb565,colors64))
            cache={}
            for view,im in enumerate(images):
                # The first and last views are exact reflections. Keep both
                # in the palette sample, store the columns only once.
                if view%VIEWS==0:
                    poses.append(None)
                    continue
                base=len(indices)
                start=len(columns)
                # Sequential reads in either direction only need byte lengths.
                for x in range(im.width):
                    pixels=[im.getpixel((x,y)) for y in range(im.height)]
                    rows=[y for y,item in enumerate(pixels) if round(item[3]*3/255)]
                    columns.append(rows[-1]-rows[0]+2 if rows else 0)
                    if not rows:
                        continue
                    indices.append(rows[0])
                    for r,g,b,alpha in pixels[rows[0]:rows[-1]+1]:
                        level=round(alpha*3/255)
                        if not level:
                            indices.append(0)
                            continue
                        key=r,g,b
                        if key not in cache:
                            cache[key]=min(range(64),key=lambda j:sum((a-b)**2 for a,b in zip(key,colors64[j])))
                        indices.append(level*64+cache[key])
                poses.append((base,start,*im.size,len(indices)-base))
                if view%VIEWS==VIEWS-1:
                    poses[-VIEWS]=poses[-1]
        assert max(columns)<256 and len(columns)<65536 and max(p[-1] for p in poses)<65536
        out.write(f'inline constexpr int fishViews={VIEWS};\n')
        write_values(out,'fishPalette','uint16_t',palettes)
        write_values(out,'fishPixels','uint8_t',indices)
        write_values(out,'fishColumns','uint8_t',columns)
        out.write('struct Pose { unsigned offset; uint16_t column; uint8_t width, height; uint16_t bytes; bool mirrored; };\ninline constexpr Pose fishPoses[] = {\n')
        for i,(offset,column,w,h,length) in enumerate(poses):
            out.write(f'    {{{offset},{column},{w},{h},{length},{int(i%VIEWS==0)}}},\n')
        out.write('};\nstruct Footprint { uint8_t left, top, right, bottom; };\n'
                  'inline constexpr Footprint fishFootprints[] = {\n')
        for left,top,right,bottom in footprints:
            out.write(f'    {{{left},{top},{right},{bottom}}},\n')
        out.write('};\n}\n')
        (ROOT/'main/reef_plates.hpp').write_text(out.getvalue())
        write_mouths(profiles,depths,skin_colors,widths)


if __name__=='__main__':
    main()
