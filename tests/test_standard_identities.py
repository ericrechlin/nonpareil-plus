#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Isolated host-only Standard identity acceptance; no shared harness/core edits."""
import argparse, hashlib, json, pathlib, re, shutil, subprocess, sys, zipfile
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'tools'))
from sanitized_core import core_flags
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--build',type=pathlib.Path,required=True,help='CMake build containing np-stamp-card and libnonpareil_core.a')
p.add_argument('--calculators',type=pathlib.Path,required=True)
p.add_argument('--output',type=pathlib.Path,required=True)
a=p.parse_args();root=pathlib.Path(__file__).resolve().parents[1];data=root/'pacs/standard-identities'
build=a.build.resolve();calculators=a.calculators.resolve();output=a.output.resolve();output.mkdir(parents=True,exist_ok=False)
def run(name,args):
 with (output/(name+'.log')).open('w') as log:subprocess.run(list(map(str,args)),stdout=log,stderr=subprocess.STDOUT,check=True,timeout=180)
 print('PASS '+name,flush=True)
def sha(path):return hashlib.sha256(path.read_bytes()).hexdigest()
def listing(path):
 return [[int(v) for v in x.split(':',1)[1].split('#')[0].split()] for x in path.read_text().splitlines() if re.match(r'\d+:',x)]
def dump(path):return [[int(v) for v in re.findall(r'-?\d+',x)][1:] for x in path.read_text().splitlines()]
stamp=build/'np-stamp-card';driver=output/'standard-identity'
run('build-test-driver',['cc',*core_flags(build),'-O2','-DNP_NATIVE','-DHAS_DEBUGGER','-I',root/'src','-I',root/'native','-I',build,'-I','/usr/include/libxml2',root/'tests/standard_identity.c',build/'libnonpareil_core.a','-lxml2','-lm','-o',driver])
kml={m:calculators/str(m)/f'{m}.kml' for m in (67,97)}
# Archive bytes retain their separately disclosed identity and exact conversion.
with zipfile.ZipFile(root/'pacs/sources/teenix/standard.zip') as z:
 for record in json.loads((data/'archive-diagnostic-provenance.json').read_text()):
  assert hashlib.sha256(z.read(record['member'])).hexdigest()==record['member_sha256']
  assert sha(data/record['file'])==record['sha256']
run('archive-final-oracle',[stamp,'--verify',kml[97],data/'archive-manifest.xml','DIAG-1,DIAG-2',data/'archive-diagnostic.examples'])
run('archive-sst',[stamp,'--dump',kml[97],data/'archive-manifest.xml','DIAG-1,DIAG-2'])
archive=dump(output/'archive-sst.log');assert len(archive)==224
manual97=listing(data/'hp97-diagnostic.listing');assert len(manual97)==203
aligned=archive[:201];aligned.insert(154,[36,46]);aligned.insert(162,[36,46]);assert aligned==manual97
assert all(row==[51] for row in archive[200:]),'Archive padding must stay unchanged'
print('PASS exact archive/manual alignment: missing published155/163 RCL I',flush=True)
for edition in (67,97):
 catalog=root/f'pacs/cards-hp{edition}-standard';provenance=json.loads((catalog/'provenance.json').read_text())
 assert provenance['included_program_count']==15 and provenance['included_side_count']==29 and provenance['complete_pac']
 for card in provenance['cards']:assert sha(catalog/card['file'])==card['sha256']
 triangle=data/('triangle.examples' if edition==67 else 'hp97-triangle.examples')
 for model in (67,97):
  run(f'{edition}-triangle-on-{model}',[driver,'--triangle',kml[model],catalog/'STD-07',triangle,output/f'{edition}-triangle-on-{model}'])
  run(f'{edition}-diagnostic-on-{model}',[driver,'--load',kml[model],catalog/'STD-15',edition,output/f'{edition}-diagnostic-on-{model}'])
 for program,name in [(7,'triangle'),(15,'diagnostic')]:
  if edition==67 and program==15:continue
  run(f'{edition}-{name}-sst',[stamp,'--dump',kml[97],catalog/'manifest.xml',f'STD{program:02}-1,STD{program:02}-2'])
  expected=listing(data/f'hp{edition}-{name}.listing');actual=dump(output/f'{edition}-{name}-sst.log');assert actual[:len(expected)]==expected
  run(f'{edition}-{name}-rekey',[stamp,kml[97],data/f'hp{edition}-{name}.listing',triangle.with_suffix('.status.examples') if program==7 else data/'archive-diagnostic.examples',output/f'{edition}-{name}.xml',kml[67]])
  for side in (1,2):assert (output/(f'{edition}-{name}.xml'+('.side2.xml' if side==2 else ''))).read_bytes()==(catalog/f'STD-{program:02}-{side}.xml').read_bytes(),'ROM rewrite mismatch'
# Independent physical HP67 keying and exact224-slot SST readback.
run('67-diagnostic-rekey',[driver,'--key67',kml[67],data/'hp67-diagnostic.keys',output/'67-diagnostic',output/'67-diagnostic'])
assert dump(output/'67-diagnostic-sst.txt')==json.loads((data/'hp67-diagnostic-expected-sst.json').read_text())
for side in (1,2):assert (output/f'67-diagnostic-{side}.xml').read_bytes()==(root/f'pacs/cards-hp67-standard/STD-15-{side}.xml').read_bytes()
# Same existing Vector payload: compare published example1 output contracts.
for side in (1,2):shutil.copyfile(root/('pacs/cards-hp67-97-standard/SD-08A'+('-2' if side==2 else '')+'.xml'),output/f'vector-{side}.xml')
for model in (67,97):run(f'vector-{model}',[driver,'--vector',kml[model],output/'vector',data/'vector-input.examples',output/f'vector-{model}'])
(output/'result.txt').write_text('PASS: exact manual derivative listings, ROM key/write/reload, published numeric checkpoints, model-specific paper/timed displays; partial catalogs only.\n')
print('ALL STANDARD IDENTITY CHECKS PASS')
