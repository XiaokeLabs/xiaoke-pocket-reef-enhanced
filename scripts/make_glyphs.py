"""Render each UI glyph from the original Noto Sans SC font at its final 13 px."""
from pathlib import Path
import argparse,hashlib,re
from PIL import Image,ImageDraw,ImageFont
ROOT=Path(__file__).resolve().parents[1]
p=argparse.ArgumentParser()
p.add_argument('font',type=Path)
font_path=p.parse_args().font
font=ImageFont.truetype(str(font_path),13)
if font.getname()[0]!='Noto Sans SC':
    raise ValueError('Use the original Noto Sans SC Regular font')
strings=''.join((ROOT/'main'/file).read_text() for file in ['screen.hpp','live.hpp','habitat.hpp','environment.hpp','main.cpp'])
strings += "".join(line.split("\t")[2] for line in (ROOT/"main/weather_places.tsv").read_text().splitlines()[1:])
points=sorted(set(map(chr,range(32,127)))|set(re.findall(r'[\u3000-\u9fff°·]',strings)))
lines=['// Noto Sans SC Regular, 13 physical pixels. Source SHA-256 '+hashlib.sha256(font_path.read_bytes()).hexdigest(),
       '#pragma once','#include <cstdint>','#include <iterator>','namespace band {',
       'struct Glyph { uint32_t code; uint8_t advance, ink[112]; };','inline constexpr Glyph glyphs[]={']
for c in points:
    image=Image.new('L',(14,16));ImageDraw.Draw(image).text((0,13),c,font=font,fill=255,anchor='ls')
    a=[(v+8)//17 for v in image.getdata()]
    packed=[a[i]*16+a[i+1] for i in range(0,len(a),2)]
    lines.append('{%d,%d,{%s}},'%(ord(c),round(font.getlength(c)),','.join(map(str,packed))))
lines+=['};','}']
(ROOT/'main/glyphs.hpp').write_text('\n'.join(lines)+'\n')
