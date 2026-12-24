#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Host-only staging tests. Model/shell/PE fixtures are deliberately NOT runnable.
The staged cards and their drawings (<card>.vector) are the repository's; no Windows process is started.
"""
import hashlib
import importlib.util
import json
import re
from pathlib import Path
import subprocess
import sys
import tempfile
from unittest.mock import patch
import xml.etree.ElementTree as ET

repo=Path(__file__).resolve().parents[1];sys.path.insert(0,str(repo/'tools'))
import prepare_card_visual as stage
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
real_check_output=subprocess.check_output

def fixture_git(command,**kwargs):
    if command[0]=='git':
        if 'rev-parse' in command:return 'f'*40+'\n'
        name=command[-1].split(':',1)[1]
        if name=='native/win32.c':return b'/* staging fixture, not executable */ SetStretchBltMode(dc,HALFTONE);SetBrushOrgEx(dc,0,0,NULL);np_cl_paint(dc,r,c);'
        return (repo/name).read_bytes()
    return real_check_output(command,**kwargs)

import shutil
import struct
try:
    import PIL  # noqa: F401  (contact sheets only; CTest's interpreter may lack Pillow)
    import contact_card_visual as contact
except ImportError:
    contact = None
SHELL=b'/* staging fixture, not executable */ SetStretchBltMode(dc,mode);SetBrushOrgEx(dc,0,0,NULL);np_cl_paint(dc,r,c);'
def current_git(command,**kwargs):
    if command[0]=='git' and command[-1].endswith(':native/win32.c'):return SHELL
    return fixture_git(command,**kwargs)
def harness_bmp(path,width,height,rgb):
    # Exactly tests/win32_card_visual.c write_bmp: 32bpp BI_RGB, top-down.
    pixel=bytes((rgb[2],rgb[1],rgb[0],0))
    path.write_bytes(b'BM'+struct.pack('<IHHI',54+width*height*4,0,0,54)+
                     struct.pack('<IiiHHIIiiII',40,width,-height,1,32,0,0,0,0,0,0)+pixel*(width*height))
sys.path.insert(0,str(repo/'tools'))
import card_pac_assets

with tempfile.TemporaryDirectory(prefix='np-visual-stage-test-') as t:
    root=Path(t);models=root/'models';models.mkdir();approved={}
    for model in ('65','67','97'):
        for orientation,folder in [('stock',model),('rotated',model+('-portrait' if model=='97' else '-landscape'))]:
            source=models/folder;source.mkdir()
            for suffix in ('.kml','.ncd','.png'):
                p=source/(model+suffix);p.write_bytes(b'HOST STAGING FIXTURE ONLY '+p.name.encode())
                approved[f'models/{model}-{orientation}/{p.name}']=sha(p)
            (source/'do-not-copy.state').write_bytes(b'ignored fixture')
    build_id,_=stage.build_identity();exe=root/'fixture.exe';exe.write_bytes(b'MZ_NOT_EXECUTABLE_FIXTURE_'+build_id.encode())
    pacs=repo/'pacs'
    def prepare(output,**kw):
        args=dict(cards=stage.CARDS,pacs=pacs,shell_commit='fixture',approved_assets=approved);args.update(kw)
        return stage.prepare(models,models,output,r'C:\isolated-card-review',exe,**args)
    with patch.object(stage.subprocess,'check_output',side_effect=current_git):
        out=root/'stage';report=prepare(out)
        assert report['status']=='PREPARED_NOT_EXECUTED_NO_GUI_ALLOCATION' and report['mode']=='bitmap'
        assert report['approved_model_files']==18 and report['build_id']==build_id
        # STD01B (HP-65 only) and CL01 (HP-67, HP-97) are drawn; the tax card is staged without its drawing (TEXT_ONLY; HP-67, HP-97).
        assert report['scenarios']==2*(2+4+4+4+4+2)==len(report['expected'])
        assert len(report['expected_text_only_cases'])==8 and len(report['expected_drawn_cases'])==32
        assert not list(out.rglob('*.state')) and not list((out/'isolated-temp').iterdir())
        for name,digest in report['sha256'].items(): assert sha(out/name)==digest,name
        assert set(report['sha256'])=={p.relative_to(out).as_posix() for p in out.rglob('*') if p.is_file()}-{'staging.json'}
        # run_card_visual.ps1 dot-sources the registry guard from beside itself (9276220f).
        assert report['sha256']['registry_guard.ps1']==sha(repo/'tools/windows-runtime/registry_guard.ps1')
        # No scanned art, anchors or corpus staging of any kind.
        assert not [n for n in report['sha256'] if '.art' in n or n.startswith(('art/','corpus/'))]
        lines=(out/'cases.tsv').read_text().splitlines();assert len(lines)==20
        for row in lines:
            model,orientation,kml,card,shown=row.split('\t')
            assert kml==rf'C:\isolated-card-review\models\{model}-{orientation}\{model}.kml'
            name=card.rsplit('\\',1)[1];folder=out/'cards'/card.rsplit('\\',2)[1]
            assert card==r'C:\isolated-card-review\cards'+'\\'+folder.name+'\\'+name
            assert (folder/(name+'.vector')).is_file()==(shown=='drawn')
        for pac,card in (c.split('/') for c in stage.CARDS):
            folder=out/'cards'/(pac+'--'+card);assert sha(folder/card)==sha(pacs/pac/card)
            original=next(n for n in ET.parse(pacs/pac/'manifest.xml').getroot().findall('card') if n.findtext('file')==card)
            selected=ET.parse(folder/'manifest.xml').getroot().findall('card');assert len(selected)==1
            assert [(n.tag,n.attrib,(n.text or '').strip()) for n in selected[0]]==[(n.tag,n.attrib,(n.text or '').strip()) for n in original]
            side=original.findtext('id');block=card_pac_assets.vector_blocks(pac).get(side)
            if pac+'/'+card in stage.TEXT_ONLY:assert block,'a TEXT_ONLY card should be one that has a drawing to leave out';block=None
            assert (folder/(card+'.vector')).is_file()==bool(block)
            if block:assert (folder/(card+'.vector')).read_text(encoding='utf-8')==block
        try:prepare(out)
        except FileExistsError:pass
        else:raise AssertionError('overwrote stage')
        def rejected(name,message,**kw):
            try:prepare(root/name,**kw)
            except ValueError as error:assert message in str(error),(message,error)
            else:raise AssertionError(name+' accepted')
            assert not (root/name).exists()
        rejected('unsafe','unsafe card name',cards=['../pacs/STD-01B.prog'])
        rejected('duplicate','distinct',cards=list(stage.CARDS)+list(stage.CARDS[:1]))
        # Missing source fingerprint must be caught without attempting execution.
        exe.write_bytes(b'MZ_STALE_FIXTURE');rejected('stale','fingerprint')
        exe.write_bytes(b'MZ_NOT_EXECUTABLE_FIXTURE_'+build_id.encode())
        asset=models/'65'/'65.png';saved=asset.read_bytes();asset.write_bytes(saved+b'changed')
        rejected('changed','approved frozen inventory');asset.write_bytes(saved)
        asset.unlink();asset.symlink_to(models/'65'/'65.kml')
        rejected('linked','symlink');asset.unlink();asset.write_bytes(saved)
        with patch.object(stage,'MAX_STAGE_BYTES',1),patch.object(stage.tempfile,'TemporaryDirectory',side_effect=AssertionError('mkdir before admission')):
            rejected('overbudget','budget')
        for winroot in ('relative',r'\\server\share\stage',r'C:\stage\..\escape','C:\\stage\nnext'):
            try:prepare(root/'bad-root',) if False else stage.prepare(models,models,root/'bad-root',winroot,exe,stage.CARDS,pacs,'fixture',approved)
            except ValueError as e:assert 'Windows root' in str(e)
            else:raise AssertionError('unsafe Windows root accepted')
        def different_runtime(command,**kwargs):
            if command[-1].endswith(':native/win32_cards.h'):return b'different runtime'
            return current_git(command,**kwargs)
        with patch.object(stage.subprocess,'check_output',side_effect=different_runtime):rejected('runtime-mismatch','runtime differs')
        def old_shell(command,**kwargs):
            if command[0]=='git' and command[-1].endswith(':native/win32.c'):return SHELL.replace(b'np_cl_paint(dc,r,c);',b'')
            return current_git(command,**kwargs)
        with patch.object(stage.subprocess,'check_output',side_effect=old_shell):rejected('no-default','shell renderer setup')
    # Contact sheets from a simulated returned run (harness BMP format and log lines).
    results=out/'results';results.mkdir();log=['BUILD_ID '+build_id+' PID 1'];digests={}
    for index,(name,expected) in enumerate(report['expected'].items()):
        directory=results/name;directory.mkdir();model,orientation,scale=name.split('-')[1:4]
        captures=[('text',(0,0,0)),('long-title',(0,0,0))]+([('drawn',(200,190,170)),('click-text',(0,0,0)),('drawn-surface',(90,90,90))] if expected=='drawn' else [])
        for capture,colour in captures:
            size=(344,704) if capture.endswith('surface') else (300 if scale=='100' else 225,57 if scale=='100' else 43)
            harness_bmp(directory/(capture+'.bmp'),*size,colour)
            digests['results\\'+name+'\\'+capture+'.bmp']=sha(directory/(capture+'.bmp'))
        shown='text-only' if (index==0 and expected=='drawn') else expected   # one deliberate harness disagreement
        log+=[f'CASE {model} {orientation} {scale}% card=x']
        if shown=='drawn':log+=['DRAWN x PASS','CLICK_SWITCH x PASS']
        else:log+=['NO_DRAWING_CLICK x PASS','NO_DRAWING x PASS']
        log+=['EJECT x PASS']
    (results/'acceptance.txt').write_text('\n'.join(log)+'\n')
    (out/'launch.json').write_text(json.dumps({'artifacts_sha256':digests}),encoding='utf-8-sig')
    if contact is None:
        print('SKIP the contact-sheet checks: Pillow is not installed for this interpreter')
    else:
     index=contact.build(out,root/'sheets')
     assert index['captures_hash_verified'] and len(index['sheets'])==6
     disagreements=[k for k,v in index['scenarios'].items() if v['harness']!=v['expected']]
     assert len(index['scenarios'])==40 and disagreements==[list(report['expected'])[0]],disagreements
     for name in index['sheets']:
         from PIL import Image
         with Image.open(root/'sheets'/name) as image:assert image.width>=900 and image.height>200
     first=results/list(report['expected'])[0]/'text.bmp';first.write_bytes(first.read_bytes()[:-4]+b'\1\1\1\0')
     try:contact.build(out,root/'sheets-tampered')
     except ValueError as error:assert 'launch.json' in str(error)
     else:raise AssertionError('tampered capture accepted')
    # Static launcher guard checks are NOT PowerShell execution/validation.
    launcher=(repo/'tools/run_card_visual.ps1').read_text()
    assert 'ExecutionPolicy' not in launcher and 'WaitForExit(190000)' in launcher
    assert '$StagingSha256' in launcher and '$process.Kill()' in launcher
    assert 'Stop-Process' not in launcher and 'Clipboard' not in launcher
    def hidden_enumeration_guard(script):
        # Review the entire command before its pipeline/newline, including
        # membership, reparse, empty TEMP, output hashes and TEMP evidence.
        commands=re.findall(r'\bGet-ChildItem\b[^|\r\n]*',script)
        assert len(commands)==5,'enumeration count changed: review coverage'
        assert sum('-LiteralPath $Stage' in c for c in commands)==2
        assert sum('-LiteralPath $Temp' in c for c in commands)==2
        assert sum('-LiteralPath $Output' in c for c in commands)==1
        assert all(re.search(r'(?<!\S)-Force(?=\s|[).]|$)',c) for c in commands),'hidden members omitted'
    hidden_enumeration_guard(launcher)
    # Each individual omitted switch must fail the intended static guard.
    for match in re.finditer(r'\bGet-ChildItem\b[^|\r\n]*',launcher):
        command=match.group();changed=command.replace(' -Force','',1)
        mutant=launcher[:match.start()]+changed+launcher[match.end():]
        try:hidden_enumeration_guard(mutant)
        except AssertionError as error:assert str(error)=='hidden members omitted'
        else:raise AssertionError('missing -Force escaped regression')
    print('Static launcher guard PASS: all5 enumerations require -Force; all5 single-omission negative controls rejected. PowerShell remains unexecuted.')
print('Host staging tests PASS: the staged cards and their drawings are the repository\'s bytes (no scanned art, no corpus mode), source fingerprints/runtime/assets mismatch rejection, new-only bounded staging, contact sheets. No Windows/GUI execution.')
if contact is None:sys.exit(77)
