#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Prepare Voyager ROM definitions and images for the native frontends.
Keeps original PNGs and KML; Pillow is needed only for --format raw.
"""
import argparse, re, struct, shutil
from pathlib import Path
import xml.etree.ElementTree as ET
import prepared_tree
ROOT=Path(__file__).resolve().parents[1]
def raw(image,path):
    image=image.convert('RGBA')
    path.write_bytes(struct.pack('<II',*image.size)+image.tobytes())
def prepare(model,dest,image_format):
    source=ROOT/'nui/voyager'/model
    dest.mkdir(parents=True,exist_ok=True)
    if image_format == 'raw':
        from PIL import Image
        def img(name):
            p=source/name
            if not p.exists(): p=source.parent/name
            return Image.open(p).convert('RGBA')
        text=(source/f'{model}.kml').read_text()
        background=img(re.search(r'^\s*image "([^"]+)"',text,re.M)[1])
        overlay=re.search(r'overlay default image "([^"]+)"',text)
        if overlay: background.alpha_composite(img(overlay[1]))
        def button(m):
            block=m[0]; name=re.search(r'image "([^"]+)"',block)
            off=re.search(r'offset\s+(\d+)\s+(\d+)',block)
            if name and off:
                key=img(name[1]); background.alpha_composite(key,(int(off[1]),int(off[2])))
                if not re.search(r'\bsize\b',block): block=block[:-3]+f' size {key.width} {key.height} end'
            return block
        text=re.sub(r'\bbutton\s+\d+\s+.*?\bend\b',button,text,flags=re.S|re.I)
        (dest/f'{model}.kml').write_text(text)
        raw(background,dest/f'{model}.rgba')
        raw(img('voyager-segments.png'),dest/'segments.rgba')
        raw(img('voyager-annunciators.png'),dest/'annunciators.rgba')
    else:
        text=(source/f'{model}.kml').read_text()
        (dest/f'{model}.kml').write_text(text)
        for name in set(re.findall(r'\bimage\s+"([^"\n]+)"',text)):
            image=source/name
            if not image.exists(): image=source.parent/name
            shutil.copyfile(image,dest/name)
        for name in [f'{model}.rgba','segments.rgba','annunciators.rgba']:
            (dest/name).unlink(missing_ok=True)
    root=ET.parse(ROOT/f'ncd/{model}/{model}.ncd.tmpl').getroot()
    rom={}
    for line in (ROOT/f'ncd/{model}/{model}.rom').read_text().splitlines():
        if not line or line.startswith('#'): continue
        addr,value=line.split(':'); rom[int(addr,16)]=int(value,16)
    for mem in root.findall('.//memory'):
        if mem.get('addr_space')!='inst': continue
        base=int(mem.get('base_addr'),0); size=int(mem.get('size'),0)
        for addr in range(base,base+size):
            if addr not in rom: raise ValueError(f'missing ROM address {addr:x}')
            ET.SubElement(mem,'loc',addr=hex(addr),data=hex(rom[addr]))
    for obj in root.findall('obj_file'): root.remove(obj)
    ET.ElementTree(root).write(dest/f'{model}.ncd',encoding='utf-8',xml_declaration=True)
    shutil.copy(ROOT/'COPYING',dest/'COPYING')
    shutil.copytree(ROOT/'LICENSES',dest/'LICENSES',dirs_exist_ok=True)
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--output',type=Path,required=True);p.add_argument('--models',nargs='+',default=['11c','12c','15c','16c']);p.add_argument('--format',choices=['png','raw'],default='png')
    p.add_argument('--stock-fixtures', action='store_true', help='prepare optional stock bitmap test fixtures')
    p.add_argument('--prune',action='store_true',help='replace the output tree with exactly this preparation, removing (and listing) files it no longer produces (tools/prepared_tree.py)');a=p.parse_args()
    out=prepared_tree.begin(a.output.resolve()) if a.prune else a.output
    try:
        if a.stock_fixtures:
            from prepare_models import stock_art_available
            models = a.models if stock_art_available() else ()
        else:
            models = a.models
        for model in models:
            prepare(model, out/model, a.format)
    except BaseException:
        if a.prune: prepared_tree.abandon(out)   # the old tree stays as it was
        raise
    if a.prune: prepared_tree.report(a.output.resolve(),prepared_tree.commit(a.output.resolve(),out))
