#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Per-card contact sheets from a returned Win32 card visual run (the drawn card band).

Input is the stage directory copied back from Windows after
tools/run_card_visual.ps1 (staging.json, results/acceptance.txt, results/<case>/
*.bmp and, when present, launch.json). Every capture is the production
np_cl_paint WM_PAINT backing surface written by tests/win32_card_visual.c.
Nothing is executed; captures are only decoded, magnified (nearest neighbour,
integer factors) and laid out with the harness's own verdicts for review.

usage: contact_card_visual.py STAGE OUTPUT_DIRECTORY
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import sys
from PIL import Image, ImageDraw, ImageFont

BANDS=(('text','text band'),('drawn','the drawing (as loaded)'),('click-text','after a click (text)'))
SURFACE='drawn-surface'
MAX_BMP_BYTES=64*1024*1024
BACKGROUND=(246,246,244);INK=(20,20,20);MUTED=(95,95,95);GOOD=(18,110,40);BAD=(170,20,20);FRAME=(160,160,160)

def font(size):
    for path in ('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf','/usr/share/fonts/TTF/DejaVuSans.ttf'):
        if Path(path).is_file():return ImageFont.truetype(path,size)
    return ImageFont.load_default()

def scenarios(report,acceptance):
    """Harness verdicts per scenario, in run order (a CASE line starts one; the harness
    stops at the first failed check, so a scenario without its EJECT line did not finish)."""
    names=list(report['expected']);found=[];current=None
    for line in acceptance.splitlines():
        if line.startswith('CASE '):
            # The harness runs each row at 100 % then 75 %: one CASE line per scenario.
            if len(found)>=len(names):raise ValueError('more harness scenarios than staged')
            current={'name':names[len(found)],'case':line,'shown':None,'click':None,'eject':None,'failures':[],'warnings':[]}
            found.append(current)
        elif current is None:continue
        elif line.startswith('DRAWN '):current['shown']='drawn'
        elif line.startswith('NO_DRAWING '):current['shown']='text-only'
        elif line.startswith('CLICK_SWITCH ') or line.startswith('NO_DRAWING_CLICK '):
            if line.endswith(' PASS') and current['click'] is None:current['click']='PASS'
        elif line.startswith('EJECT '):current['eject']='PASS' if line.endswith(' PASS') else 'FAIL'
        elif line.startswith('FAIL') or ' FAIL' in line:current['failures'].append(line)
        elif ' WARN' in line or 'glyph-presence=WARN' in line:current['warnings'].append(line)
    return {s['name']:s for s in found}

def load_bmp(path,digests):
    raw=path.read_bytes()
    if not 54<=len(raw)<=MAX_BMP_BYTES or raw[:2]!=b'BM':raise ValueError('not a harness BMP: '+str(path))
    if digests is not None:
        key='results\\'+path.parent.name+'\\'+path.name
        if digests.get(key)!=hashlib.sha256(raw).hexdigest():raise ValueError('capture differs from launch.json: '+key)
    with Image.open(path) as image:return image.convert('RGB')

def placeholder(width,height,text):
    image=Image.new('RGB',(max(width,120),max(height,40)),(200,200,200))
    ImageDraw.Draw(image).text((6,6),text,fill=BAD,font=font(14));return image

def card_sheet(card,cases,results,digests):
    title,small,body=font(22),font(14),font(15)
    rows=[]
    for name,expected,verdict in cases:
        directory=results/name;images=[];shown=[]
        for capture,label in BANDS:
            path=directory/(capture+'.bmp')
            if not path.is_file() and expected=='text-only' and capture!='text':continue   # a card without a drawing has only its text
            images.append(load_bmp(path,digests) if path.is_file() else None);shown.append((capture,label))
        band_width=max([i.width for i in images if i] or [300])
        factor=max(1,min(4,640//band_width))
        images=[i.resize((i.width*factor,i.height*factor),Image.NEAREST) if i else placeholder(band_width*factor,60,'missing capture') for i in images]
        surface=directory/(SURFACE+'.bmp')
        thumb=load_bmp(surface,digests) if surface.is_file() else placeholder(200,60,'no drawing' if expected=='text-only' else 'missing surface')
        thumb.thumbnail((360,300),Image.LANCZOS)
        rows.append((name,expected,verdict,factor,images,thumb,shown))
    width=max([60+max(i.width for i in images)+40+max(thumb.width,190)+20 for *_,images,thumb,_s in rows]+[1120])
    height=120+sum(70+sum(i.height+28 for i in images) for *_,images,_t,_s in rows)
    sheet=Image.new('RGB',(width,height),BACKGROUND);draw=ImageDraw.Draw(sheet)
    draw.text((20,16),'%s  %s'%(card['id'],card['title']),fill=INK,font=title)
    draw.text((20,50),'%s/%s   %s'%(card['collection'],card['card'],'has a drawing' if card['drawing'] else 'no drawing: the text stays, a click does nothing'),fill=MUTED,font=small)
    draw.text((20,72),'Production Win32 np_cl_paint captures (own-HWND GDI backing surface). Bands magnified by the integer factor shown, nearest neighbour.',fill=MUTED,font=small)
    y=110
    for name,expected,verdict,factor,images,thumb,shown in rows:
        draw.line((20,y,width-20,y),fill=FRAME);y+=8
        model,orientation,scale=name.split('-')[1:4]
        actual=verdict.get('shown') if verdict else None
        steps=('click','eject')
        ok=verdict is not None and actual==expected and all(verdict[k]=='PASS' for k in steps) and not verdict['failures']
        status='PASS' if ok else 'NOT RUN' if verdict is None else 'FAIL'
        draw.text((20,y),'%s %s %s%%   expects %s, harness showed %s   click: %s   eject: %s   [%s]'%(
            model,orientation,scale,expected,actual or '-',(verdict or {}).get('click') or '-',(verdict or {}).get('eject') or '-',status),
            fill=GOOD if ok else BAD,font=body)
        notes=(verdict or {}).get('failures',[])+(verdict or {}).get('warnings',[])
        if notes:draw.text((20,y+20),'; '.join(notes)[:220],fill=BAD if verdict['failures'] else MUTED,font=small)
        y+=44;top=y
        for (capture,label),image in zip(shown,images):
            draw.text((60,y),'%s  (x%d)'%(label,factor),fill=MUTED,font=small);y+=18
            sheet.paste(image,(60,y));draw.rectangle((59,y-1,60+image.width,y+image.height),outline=FRAME);y+=image.height+10
        x=width-20-thumb.width
        draw.text((x,top),'full surface (thumbnail)',fill=MUTED,font=small);sheet.paste(thumb,(x,top+18))
        y=max(y,top+18+thumb.height)+18
    return sheet.crop((0,0,width,y+10))

def build(stage,output):
    stage=Path(stage);output=Path(output)
    report=json.loads((stage/'staging.json').read_text())
    if report.get('mode') not in ('bitmap','adaptive') or 'cards' not in report:raise ValueError('not a drawn-card stage')
    results=stage/'results'
    acceptance=(results/'acceptance.txt').read_text(errors='replace') if (results/'acceptance.txt').is_file() else ''
    digests=None
    if (stage/'launch.json').is_file():
        launch=json.loads((stage/'launch.json').read_text(encoding='utf-8-sig'))
        digests=launch.get('artifacts_sha256')
    verdicts=scenarios(report,acceptance)
    output.mkdir(parents=True,exist_ok=False)
    index={'stage_staging_sha256':hashlib.sha256((stage/'staging.json').read_bytes()).hexdigest(),
           'captures_hash_verified':digests is not None,'sheets':[],'scenarios':{}}
    for card in report['cards']:
        cases=[(name,expected,verdicts.get(name)) for name,expected in report['expected'].items() if name.endswith('-'+card['card'])]
        sheet=card_sheet(card,cases,results,digests)
        name=card['collection']+'--'+card['card']+'.png';sheet.save(output/name,optimize=True)
        index['sheets'].append(name)
        for case,expected,verdict in cases:
            index['scenarios'][case]={'expected':expected,'harness':(verdict or {}).get('shown'),
                                      'click':(verdict or {}).get('click'),'eject':(verdict or {}).get('eject'),
                                      'failures':len((verdict or {}).get('failures',[])),'warnings':len((verdict or {}).get('warnings',[]))}
    (output/'index.json').write_text(json.dumps(index,indent=2)+'\n')
    return index

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('stage',type=Path);p.add_argument('output',type=Path)
    a=p.parse_args();index=build(a.stage,a.output)
    bad=[k for k,v in index['scenarios'].items() if v['harness']!=v['expected'] or v['click']!='PASS' or v['eject']!='PASS' or v['failures']]
    print(json.dumps({'sheets':len(index['sheets']),'scenarios':len(index['scenarios']),'not_passing':bad,
                      'captures_hash_verified':index['captures_hash_verified']}))
    sys.exit(1 if bad else 0)
