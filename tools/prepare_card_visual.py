#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Freeze reviewed assets and the drawn cards for an own-HWND GUI review.
Never executes Windows code. A prepared stage is NOT permission to launch it.

The harness (tests/win32_card_visual.c) paints the production card band
(np_cl_paint) on the frozen skins at 100 % and 75 % and checks, for each staged
card: the text band, the drawn card (the card's <card>.vector, the card the
apps draw; There is no scanned art), the click that
switches them and the eject. A card with no
drawing is staged without one (the harness expects its text and a click that
does nothing).

Skins: the frozen bitmap skins (--stock and --rotated) or, since 0.16 when the
packages ship only the adaptive skins, --adaptive DIR (build/all-calculators): the
HP-65 and HP-67 at their portrait and landscape faces and the HP-97 at its face,
each laid out at the face's size and at 75 % (np_set_render_size), not a bitmap
scaled. A first review writes the candidate skin inventory with
--candidate-inventory and stages with --approved-inventory set to it.
"""
import argparse
import copy
import hashlib
import json
import os
from pathlib import Path, PureWindowsPath
import re
import stat
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
import card_pac_assets

def read_bytes(p,cap=128*1024*1024):
    # Final-component links are not followed.
    flags=os.O_RDONLY|getattr(os,'O_NOFOLLOW',0)|getattr(os,'O_NONBLOCK',0)
    if p.is_symlink():raise ValueError('symlink source: '+str(p))
    try:fd=os.open(p,flags)
    except OSError as error:raise ValueError('unreadable source: '+str(p)) from error
    with os.fdopen(fd,'rb') as stream:
        st=os.fstat(stream.fileno())
        if not stat.S_ISREG(st.st_mode) or not 0<st.st_size<=cap:raise ValueError('unbounded source')
        data=stream.read(cap+1)
        if len(data)!=st.st_size or len(data)>cap:raise ValueError('source changed during read')
        return data

def publish_directory(stage,destination):
    """No-replace directory publication; never replace or roll back others' data."""
    if os.name=='nt':
        os.rename(stage,destination)  # Windows rename refuses an existing target.
    elif sys.platform.startswith('linux'):
        import ctypes
        libc=ctypes.CDLL(None,use_errno=True)
        rename=libc.renameat2
        rename.argtypes=[ctypes.c_int,ctypes.c_char_p,ctypes.c_int,ctypes.c_char_p,ctypes.c_uint]
        rename.restype=ctypes.c_int
        if rename(-100,os.fsencode(stage),-100,os.fsencode(destination),1):
            error=ctypes.get_errno()
            raise OSError(error,os.strerror(error),str(destination))
    elif sys.platform == 'darwin':
        import ctypes
        libc=ctypes.CDLL('/usr/lib/libSystem.B.dylib',use_errno=True)
        rename=libc.renamex_np
        rename.argtypes=[ctypes.c_char_p,ctypes.c_char_p,ctypes.c_uint]
        rename.restype=ctypes.c_int
        if rename(os.fsencode(stage),os.fsencode(destination),0x00000004):  # RENAME_EXCL
            error=ctypes.get_errno()
            raise OSError(error,os.strerror(error),str(destination))
    else:
        raise ValueError('no supported no-replace directory publication on this platform')

SUFFIXES={'.kml','.png','.ncd','.obj','.raw','.mod'}
ADAPTIVE_SUFFIXES=SUFFIXES|{'.face','.ttf'}
# (model, orientation): the face a window of that shape shows (portrait
# when taller than wide); the 97 has one face.
ADAPTIVE_SKINS=(('65','portrait'),('65','landscape'),('67','portrait'),('67','landscape'),('97','adaptive'))
BUILD_SOURCES=('tests/win32_card_visual.c','native/win32_cards.h','native/card_presentation.c','native/card_presentation.h','native/card_text.c','native/card_text.h','native/win32_card_text.h','native/card_vector.c','native/card_vector.h')
MAX_STAGE_BYTES=128*1024*1024
MAX_STAGE_FILES=2048
REPO=Path(__file__).resolve().parents[1]
# The cards staged by default (collection/card file): the two reviewed samples (the HP-65
# Day-of-Week card STD01B and the HP-67/97 Clinical card CL01, both drawn) and one HP-67/97 card
# staged without its drawing (a 1979 Users' Library tax card, TEXT_ONLY), which the harness expects
# to stay text, a click doing nothing. Then SD-12B, both sides (one card with two programs; side 2 is
# the card turned 180 degrees), and a Finance card with the Pac's heavy boxes (FIN 1-16A).
CARDS=('cards-hp65-standard/STD-01B.prog','cards-hp67-97-clinical/CL-01.xml','cards-hp67-97-ul-taxes1979/taxes1979-01-1.xml',
       'cards-hp67-97-standard/SD-12A.xml','cards-hp67-97-standard/SD-12A-2.xml','cards-hp65-finance/Fin1-16A.prog')
# Staged without their <card>.vector: a card with no drawing, for the harness's text-only case. Every
# library card has a drawing now (the tax cards were the last without one), and the apps
# draw a card only when its .vector sidecar is beside it, so a real card staged without one is that case.
TEXT_ONLY=frozenset({'cards-hp67-97-ul-taxes1979/taxes1979-01-1.xml'})
CASES_MAX_ROWS=96           # harness bound (two scales per row)
SAFE_NAME=re.compile(r'[A-Za-z0-9][A-Za-z0-9._-]{0,95}')
def sha(raw): return hashlib.sha256(raw).hexdigest()
def build_identity():
    sources={name:sha(read_bytes(REPO/name,2*1024*1024)) for name in BUILD_SOURCES}
    return sha((''.join(value+':' for value in sources.values())).encode()),sources

def _windows_root(windows_root):
    winroot=PureWindowsPath(windows_root)
    if not winroot.is_absolute() or winroot.drive.startswith('\\\\') or any(c in windows_root for c in '\t\r\n"') or '..' in winroot.parts:
        raise ValueError('expected absolute local Windows root')
    return str(winroot).rstrip('\\')

def _frozen_sources(shell_commit,runtime_commit,shell_ok):
    commit=subprocess.check_output(['git','-C',str(REPO),'rev-parse','--verify',shell_commit+'^{commit}'],text=True).strip()
    runtime=subprocess.check_output(['git','-C',str(REPO),'rev-parse','--verify',(runtime_commit or shell_commit)+'^{commit}'],text=True).strip()
    shell=subprocess.check_output(['git','-C',str(REPO),'show',commit+':native/win32.c'])
    if not shell_ok(shell):
        raise ValueError('shell renderer setup changed: review before staging')
    build_id,sources=build_identity()
    for name in BUILD_SOURCES[1:]:
        if sha(subprocess.check_output(['git','-C',str(REPO),'show',runtime+':'+name]))!=sources[name]:
            raise ValueError('runtime differs from frozen combined commit: '+name)
    return commit,runtime,shell,build_id,sources

def _executable(exe,build_id):
    binary=read_bytes(exe,32*1024*1024)
    if not binary.startswith(b'MZ') or build_id.encode() not in binary:
        raise ValueError('stale/wrong harness executable source fingerprint')
    return binary

# The skins of the latest reviewed run. A new review stages a candidate
# inventory explicitly (--approved-inventory) and, once accepted, its
# staging.json becomes this default.
APPROVED_INVENTORY=REPO/'doc/native/evidence/card-visual-drawn-706feb9b/staging.json'   # the adaptive skins of the latest drawn-band review (--adaptive); earlier: card-visual-drawn-01d8e4b9, card-visual-4ab6b0ad (the 0.15-0.17 bitmap stock/rotated skins) and before

def inventory(path):
    """Model asset hashes (models/...) from a staging.json-style file."""
    return {k:v for k,v in json.loads(Path(path).read_text())['sha256'].items() if k.startswith('models/')}

def _approved(approved_assets):
    if approved_assets is None:
        approved_assets=inventory(APPROVED_INVENTORY)
    return approved_assets

def _inputs():
    files={}
    def put(name,data):
        if name in files:
            if files[name]!=data:raise ValueError('conflicting staged input: '+name)
            return
        files[name]=data
        if len(files)>MAX_STAGE_FILES or sum(map(len,files.values()))>MAX_STAGE_BYTES:raise ValueError('staging budget')
    return files,put

def _models(stock,rotated,approved_assets,put):
    """Stage the approved frozen skins; yield (model, orientation, stage KML)."""
    asset_names=set()
    for model in ('65','67','97'):
        for orientation,root,folder in [('stock',stock,model),('rotated',rotated,model+('-portrait' if model=='97' else '-landscape'))]:
            source=root/folder
            if source.is_symlink() or not (source/(model+'.kml')).is_file():raise ValueError('missing/linked prepared model')
            dest='models/'+model+'-'+orientation
            for path in sorted(source.rglob('*')):
                if path.is_symlink():raise ValueError('asset symlink: '+str(path))
                if path.is_file() and path.suffix.lower() in SUFFIXES:
                    relative=path.relative_to(source)
                    if any(':' in part or '\\' in part for part in relative.parts):raise ValueError('unsafe asset name')
                    name=dest+'/'+relative.as_posix();raw=read_bytes(path,16*1024*1024)
                    if approved_assets.get(name)!=sha(raw):raise ValueError('asset differs from approved frozen inventory: '+name)
                    put(name,raw);asset_names.add(name)
            yield model,orientation,dest+'/'+model+'.kml'
    if asset_names!=set(approved_assets):raise ValueError('incomplete approved model inventory')

def _face_sizes(source,model):
    """{orientation: (w, h)} of the faces an adaptive KML names."""
    kml=(source/(model+'.kml')).read_text(encoding='utf-8')
    faces=re.findall(r'(?m)^\s*face\s+"([^"]+)"',kml)
    if not faces:raise ValueError('not an adaptive skin: '+str(source))
    sizes=[]
    for name in faces:
        if '/' in name or '\\' in name:raise ValueError('unsafe face name: '+name)
        m=re.search(r'(?m)^size\s+(\d+)\s+(\d+)\s*$',(source/name).read_text(encoding='utf-8'))
        if not m:raise ValueError('face without a size: '+name)
        sizes.append((int(m.group(1)),int(m.group(2))))
    out={'adaptive':sizes[0]} if len(sizes)==1 else {}
    for w,h in sizes:
        if len(sizes)>1:out['portrait' if h>w else 'landscape']=(w,h)
    return out

def _adaptive_files(root):
    """{stage name: path} of the adaptive skins' files, and each skin's faces."""
    files,faces={},{}
    for model in sorted({m for m,_ in ADAPTIVE_SKINS}):
        source=Path(root)/(model+'-adaptive')
        if source.is_symlink() or not (source/(model+'.kml')).is_file():raise ValueError('missing/linked adaptive skin: '+str(source))
        for path in sorted(source.rglob('*')):
            if path.is_symlink():raise ValueError('asset symlink: '+str(path))
            if path.is_file() and path.suffix.lower() in ADAPTIVE_SUFFIXES:
                relative=path.relative_to(source)
                if any(':' in part or '\\' in part for part in relative.parts):raise ValueError('unsafe asset name')
                files['models/'+model+'-adaptive/'+relative.as_posix()]=path
        faces[model]=_face_sizes(source,model)
    return files,faces

def adaptive_inventory(root):
    """A candidate inventory (staging.json-style sha256 map) of the adaptive skins."""
    files,_=_adaptive_files(root)
    return {'sha256':{name:sha(read_bytes(path,16*1024*1024)) for name,path in files.items()}}

def _adaptive_models(root,approved_assets,put):
    """Stage the approved adaptive skins; yield (model, orientation, stage KML, face size)."""
    files,faces=_adaptive_files(root)
    for name,path in files.items():
        raw=read_bytes(path,16*1024*1024)
        if approved_assets.get(name)!=sha(raw):raise ValueError('asset differs from approved frozen inventory: '+name)
        put(name,raw)
    if set(files)!=set(approved_assets):raise ValueError('incomplete approved model inventory')
    for model,orientation in ADAPTIVE_SKINS:
        if orientation not in faces[model]:raise ValueError(f'{model}-adaptive has no {orientation} face')
        yield model,orientation,'models/'+model+'-adaptive/'+model+'.kml',faces[model][orientation]

def scaled(size,scale):
    """The harness's render size for a face at scale percent."""
    return ((size[0]*scale+50)//100,(size[1]*scale+50)//100)

def _selected_manifest(original,card):
    """One unchanged entry and its owning pac; never load its program."""
    root=ET.fromstring(original);entries=[node for node in root.findall('card') if node.findtext('file')==card]
    if len(entries)!=1:raise ValueError('missing/duplicate source metadata')
    selected=ET.Element('library',dict(root.attrib));pac_id=entries[0].findtext('pac')
    pacs=[node for node in root.findall('pac') if node.get('id')==pac_id]
    if len(pacs)!=1:raise ValueError('missing/duplicate source pac')
    selected.append(copy.deepcopy(pacs[0]));selected.append(copy.deepcopy(entries[0]));ET.indent(selected)
    return ET.tostring(selected,encoding='utf-8',xml_declaration=True),entries[0]

def _publish(files,report,output,before_manifest=None):
    # Review metadata itself is subsequently pinned by the required launch hash.
    with tempfile.TemporaryDirectory(prefix='.np-card-visual-stage-',dir=output.parent) as temporary:
        stage=Path(temporary)/'stage';stage.mkdir()
        for name,raw in files.items():
            target=stage/name;target.parent.mkdir(parents=True,exist_ok=True);target.write_bytes(raw)
        if before_manifest:before_manifest(stage)
        (stage/'isolated-temp').mkdir()
        (stage/'staging.json').write_text(json.dumps(report,indent=2)+'\n')
        publish_directory(stage,output)

def _legacy_shell(shell):
    return b'SetStretchBltMode(dc,HALFTONE);SetBrushOrgEx(dc,0,0,NULL);' in shell and b'np_cl_paint(dc,r,c);' in shell


def _card_model(entry,card):
    hp67=entry.get('kind')=='hp67-xml'
    if hp67!=card.endswith('.xml') or (not hp67 and not card.endswith('.prog')):raise ValueError('card kind/file mismatch: '+card)
    return ('67','97') if hp67 else ('65',)

def case_directory(number,model,orientation,scale,card):
    """Harness output directory for one scenario (see main() in the harness)."""
    return '%03d-%s-%s-%d-%s'%(number,model,orientation,scale,card)

def prepare(stock,rotated,output,windows_root,exe,cards=CARDS,pacs=REPO/'pacs',shell_commit='HEAD',approved_assets=None,
            runtime_commit=None,adaptive=None,text_only=TEXT_ONLY):
    """Stage the frozen skins (adaptive when given, else the stock/rotated bitmap skins) and the
    cards, each with its <card>.vector where the card has a drawing (not for a card in text_only);
    write cases.tsv."""
    if output.exists() or output.is_symlink():raise FileExistsError(output)
    windows_root=_windows_root(windows_root)
    # Card file names name the harness output directories: keep them distinct.
    if not cards or len({str(c).rpartition('/')[2] for c in cards})!=len(cards):raise ValueError('expected distinct cards')
    commit,runtime,shell,build_id,sources=_frozen_sources(shell_commit,runtime_commit,_current_shell)
    binary=_executable(exe,build_id)
    if adaptive is not None and approved_assets is None:raise ValueError('adaptive staging needs an approved (candidate) inventory')
    approved_assets=_approved(approved_assets)
    files,put=_inputs()
    put('shell-reference.c',shell)
    for name in BUILD_SOURCES: put('source-reference/'+name,read_bytes(REPO/name,2*1024*1024))
    # (model, orientation, stage KML, adaptive face size or None)
    skins=(list(_adaptive_models(adaptive,approved_assets,put)) if adaptive is not None else
           [(m,o,k,None) for m,o,k in _models(stock,rotated,approved_assets,put)])
    staged=[]
    for item in cards:
        collection,_,card=item.partition('/')
        if not SAFE_NAME.fullmatch(collection or '') or not SAFE_NAME.fullmatch(card or '') or '..' in card:
            raise ValueError('unsafe card name: '+item)
        source=Path(pacs)/collection
        if source.is_symlink():raise ValueError('linked collection: '+collection)
        original=read_bytes(source/'manifest.xml',1024*1024)
        selected,entry=_selected_manifest(original,card)
        directory='cards/'+collection+'--'+card+'/'
        put(directory+card,read_bytes(source/card,1024*1024))
        put(directory+'manifest.xml',selected)
        put('source-reference/'+collection+'-manifest.xml',original)
        # The drawing the apps stage for this side (tools/card_pac_assets.py): its transcribed block.
        block=None if item in text_only else card_pac_assets.vector_blocks(collection).get(entry.findtext('id'))
        if block:put(directory+card+'.vector',block.encode('utf-8'))
        staged.append({'collection':collection,'card':card,'id':entry.findtext('id'),'title':entry.findtext('title'),
                       'drawing':bool(block),'models':_card_model(entry,card),'path':directory+card})
    put('np-win32-card-visual-test.exe',binary)
    put('run_card_visual.ps1',read_bytes(REPO/'tools/run_card_visual.ps1',65536))
    put('registry_guard.ps1',read_bytes(REPO/'tools/windows-runtime/registry_guard.ps1',65536))  # run_card_visual.ps1 dot-sources it (9276220f)
    win=lambda relative:windows_root+'\\'+relative.replace('/','\\')
    rows=[];expected={};number=0
    for card in staged:
        for model,orientation,kml,size in skins:
            if model not in card['models']:continue
            rows.append('\t'.join([model,orientation,win(kml),win(card['path']),'drawn' if card['drawing'] else 'text-only']+
                                  ([f'{size[0]},{size[1]}'] if size else [])))
            for scale in (100,75):
                expected[case_directory(number,model,orientation,scale,card['card'])]='drawn' if card['drawing'] else 'text-only'
            number+=1
    if not 0<number<=CASES_MAX_ROWS:raise ValueError('case row budget')
    put('cases.tsv',('\n'.join(rows)+'\n').encode())
    report={'status':'PREPARED_NOT_EXECUTED_NO_GUI_ALLOCATION','mode':'adaptive' if adaptive is not None else 'bitmap',
            'models':len(skins),'scales':[100,75],'scenarios':2*number,'expected':expected,
            'expected_drawn_cases':[k for k,v in expected.items() if v=='drawn'],
            'expected_text_only_cases':[k for k,v in expected.items() if v=='text-only'],
            'skins':[{'model':m,'orientation':o,'kml':k,'face_size':list(z) if z else None} for m,o,k,z in skins],
            'cards':[{k:v for k,v in c.items() if k!='models'} for c in staged],
            'checks':['text band identical outside the band','a click with no drawing is ignored','the drawing paints the band',
                      'a click switches drawing <-> text (identical pixels each way)','eject restores the skin'],
            'captures_per_scenario':['text.bmp (band)','drawn.bmp (band)','click-text.bmp (band)',
                                     'drawn-surface.bmp (full backing surface)','long-title.bmp (band)'],
            'windows_root':windows_root,'shell_commit':commit,'runtime_commit':runtime,'shell_source_sha256':sha(shell),
            'shell_base_setup':'legacy HALFTONE' if _legacy_shell(shell) else 'mode-selectable/Lanczos base image; harness base uses HALFTONE, band pixels are np_cl_paint only',
            'build_id':build_id,'build_sources_sha256':sources,'executable_sha256':sha(binary),
            'asset_suffix_allowlist':sorted(SUFFIXES),'approved_model_files':len(approved_assets),
            'input_bytes':sum(map(len,files.values())),'internal_seconds':180,'outer_seconds':190,'artifact_cap_bytes':512*1024*1024,
            'sha256':{name:sha(raw) for name,raw in sorted(files.items())}}
    _publish(files,report,output)
    return report

def _current_shell(shell):
    """The integrated shell: the base image is drawn (HALFTONE/COLORONCOLOR or
    Lanczos, per setting) before np_cl_paint draws the band."""
    legacy=b'SetStretchBltMode(dc,HALFTONE);SetBrushOrgEx(dc,0,0,NULL);' in shell
    selectable=b'SetStretchBltMode(dc,mode);SetBrushOrgEx(dc,0,0,NULL);' in shell
    return (legacy or selectable) and b'np_cl_paint(dc,r,c);' in shell

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter)
    for name in ('stock','rotated'):p.add_argument('--'+name,type=Path,help='Prepared stock/rotated bitmap skins (not with --adaptive)')
    for name in ('output','exe'):p.add_argument('--'+name,type=Path)
    p.add_argument('--adaptive',type=Path,help='Prepared skins root holding <model>-adaptive')
    p.add_argument('--candidate-inventory',type=Path,help='Write the adaptive skins\' candidate inventory here and exit')
    p.add_argument('--windows-root')
    p.add_argument('--shell-commit',help='Frozen shell commit (default: HEAD)')
    p.add_argument('--runtime-commit',help='Explicit reviewed renderer dependency if separate from frozen shell')
    p.add_argument('--cards',nargs='+',default=list(CARDS),metavar='COLLECTION/CARD',help='Cards (default: %(default)s)')
    p.add_argument('--pacs',type=Path,default=REPO/'pacs',help='Card collections (manifests, cards; the drawings come from pacs/card-vector)')
    p.add_argument('--approved-inventory',type=Path,help='Candidate skin inventory for a new review '
                   '(JSON with a sha256 map; default: the last accepted review)')
    a=p.parse_args()
    if a.candidate_inventory:
        if not a.adaptive:p.error('--candidate-inventory needs --adaptive')
        if a.candidate_inventory.exists():raise FileExistsError(a.candidate_inventory)
        a.candidate_inventory.write_text(json.dumps(adaptive_inventory(a.adaptive),indent=2,sort_keys=True)+'\n')
        raise SystemExit(0)
    if not (a.output and a.exe and a.windows_root):p.error('--output, --exe and --windows-root are required')
    if a.adaptive and (a.stock or a.rotated):p.error('--adaptive replaces --stock/--rotated')
    if not a.adaptive and not (a.stock and a.rotated):p.error('--stock and --rotated are required')
    approved=inventory(a.approved_inventory) if a.approved_inventory else None
    result=prepare(a.stock,a.rotated,a.output,a.windows_root,a.exe,a.cards,a.pacs,a.shell_commit or 'HEAD',
                   approved_assets=approved,runtime_commit=a.runtime_commit,adaptive=a.adaptive)
    print(json.dumps({'status':result['status'],'exe_sha256':result['executable_sha256'],'staging_sha256':sha((a.output/'staging.json').read_bytes()),'inputs':len(result['sha256'])}))
