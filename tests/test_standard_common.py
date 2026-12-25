#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bounded ROM acceptance for the common Standard manual programs (all but 07 and 15, which differ by edition)."""
import argparse, hashlib, json, pathlib, re, subprocess, sys, xml.etree.ElementTree as ET
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'tools'))
from sanitized_core import core_flags
from standard_operations import generate
p=argparse.ArgumentParser(description=__doc__)
for flag in ('build','calculators','output'):p.add_argument('--'+flag,type=pathlib.Path,required=True)
a=p.parse_args();root=pathlib.Path(__file__).resolve().parents[1];data=root/'pacs/standard-identities/common'
build=a.build.resolve();calculators=a.calculators.resolve();out=a.output.resolve();out.mkdir(parents=True,exist_ok=False)
def run(name,args):
 with (out/(name+'.log')).open('w') as log:subprocess.run(list(map(str,args)),stdout=log,stderr=subprocess.STDOUT,check=True,timeout=180)
 print('PASS '+name,flush=True)
def listing(path):return [[int(v) for v in x.split(':',1)[1].split('#')[0].split()] for x in path.read_text().splitlines() if re.match(r'\d+:',x)]
def dump(path):return [[int(v) for v in re.findall(r'-?\d+',x)][1:] for x in path.read_text().splitlines()]
stamp=build/'np-stamp-card';driver=out/'standard-outputs';kml={m:calculators/str(m)/f'{m}.kml' for m in (67,97)}
run('build',['cc',*core_flags(build),'-O2','-DNP_NATIVE','-DHAS_DEBUGGER','-I',root/'src','-I',root/'native','-I',build,'-I','/usr/include/libxml2',root/'tests/standard_outputs.c',build/'libnonpareil_core.a','-lxml2','-lm','-o',driver])
programs=(1,2,3,4,5,6,8,9,10,11,12,13,14);stems=[]
for n in programs:
 for part in ((1,2) if n==12 else (1,)):
  stem=f'STD{n:02}'+('-2' if part==2 else '');stems.append((n,part,stem))
  assert (data/(stem+'.listing')).read_text()==generate(n,part)
  run(stem+'-rekey',[stamp,kml[97],data/(stem+'.listing'),data/(stem+'.status.examples'),out/(stem+'.xml'),kml[67]])  # examples + manual SET STATUS trailer
  sides=1 if n in (12,14) else 2
  for edition in (67,97):
   catalog=root/f'pacs/cards-hp{edition}-standard'
   for side in range(1,sides+1):
    generated=out/(stem+'.xml'+('.side2.xml' if side==2 else ''))
    target=catalog/f'STD-{n:02}-{part if n==12 else side}.xml'
    assert generated.read_bytes()==target.read_bytes(),target
  # Read every active ROM instruction, including both independent conversion programs.
  manifest=ET.Element('library',version='1');ET.SubElement(manifest,'pac',id='test',name='Test')
  for side in range(1,sides+1):
   card=ET.SubElement(manifest,'card',kind='hp67-xml')
   for tag,value in [('pac','test'),('id',str(side)),('title',stem),('provenance','Test-only manual derivative'),('file',stem+'.xml'+('.side2.xml' if side==2 else '')),('steps',str(min(112,len(listing(data/(stem+'.listing')))-(side-1)*112)))]:ET.SubElement(card,tag).text=value
  mf=out/(stem+'-manifest.xml');ET.ElementTree(manifest).write(mf)
  run(stem+'-sst',[stamp,'--dump',kml[97],mf,','.join(map(str,range(1,sides+1)))])
  expected=listing(data/(stem+'.listing'));actual=dump(out/(stem+'-sst.log'));assert actual[:len(expected)]==expected,stem
for n,part,stem in stems:
 if n==14:continue
 lines=[]
 for line in (data/(stem+'.plan')).read_text().splitlines():
  if line.startswith('setup '):line='setup '+str(data/line[6:])
  if line.startswith('swap '):line='swap '+str(out/(line[5:]+'.xml'))
  lines.append(line)
 plan=out/(stem+'.plan');plan.write_text('\n'.join(lines)+'\n')
 second=out/(stem+'.xml.side2.xml')
 for m in (67,97):run(f'{stem}-outputs-{m}',[driver,kml[m],out/(stem+'.xml'),second if second.exists() else '-',plan,out/f'{stem}-{m}','-'])
for m in (67,97):
 run(f'moving-restart-{m}',[driver,kml[m],out/'STD01.xml',out/'STD01.xml.side2.xml','moving-restart',data/'STD01-six.examples',out/f'restart-{m}'])
 run(f'moon-{m}',[driver,kml[m],out/'STD14.xml','-','moon',out/f'moon-{m}-zero.txt',out/f'moon-{m}-burn.txt'])
for m in (67,97):
 catalog=root/f'pacs/cards-hp{m}-standard';prov=json.loads((catalog/'provenance.json').read_text())
 assert prov['included_program_count']==15 and prov['included_side_count']==29 and prov['complete_pac']
 assert {x['program'] for x in prov['cards']}==set(programs)|{7,15}
 for card in prov['cards']:assert hashlib.sha256((catalog/card['file']).read_bytes()).hexdigest()==card['sha256']
(out/'result.txt').write_text('PASS: 13 common programs (03, 04, 10 and 13 with their one illegible cell settled by the manual\'s examples or formula, normalized/resolved-cells.json); exact ROM SST listings and byte-identical ROM writes; both models numerical/output/lifecycle checks. Moon terminal values listing-derived.\n')
print('ALL COMMON STANDARD CHECKS PASS',flush=True)
