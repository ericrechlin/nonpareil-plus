#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Games-specific unchanged archive and bounded real-ROM published examples."""
import argparse,hashlib,json,pathlib,subprocess,sys,zipfile,xml.etree.ElementTree as ET
p=argparse.ArgumentParser(description=__doc__)
for flag in ('build','calculators','output'):p.add_argument('--'+flag,type=pathlib.Path,required=True)
a=p.parse_args();root=pathlib.Path(__file__).resolve().parents[1];sys.path.insert(0,str(root/'tools'))
from import_teenix_card import decode,xml_bytes
from sanitized_core import core_flags
build=a.build.resolve();calcs=a.calculators.resolve();out=a.output.resolve();out.mkdir(parents=True,exist_ok=False)
data=root/'pacs/games-audit';cat=root/'pacs/cards-hp67-97-games';inv=json.loads((data/'inventory.json').read_text());prov=json.loads((cat/'provenance.json').read_text())
def sha(b):return hashlib.sha256(b).hexdigest()
def run(name,args):
 with (out/(name+'.log')).open('w') as f:subprocess.run(list(map(str,args)),stdout=f,stderr=subprocess.STDOUT,check=True,timeout=180)
 print('PASS '+name,flush=True)
assert sha((data/'games.zip').read_bytes())==inv['archive_sha256']==prov['archive_sha256']
assert (inv['member_count'],inv['hpp_side_count'],inv['program_count'],inv['program_sets'])==(78,37,19,20)
assert (prov['included_program_count'],prov['included_side_count'],prov['complete_pac'])==(11,19,False)
with zipfile.ZipFile(data/'games.zip') as z:
 assert len(z.infolist())==78 and len(set(z.namelist()))==78
 for row in inv['members']:
  raw=z.read(row['member']);assert len(raw)==row['bytes'] and sha(raw)==row['sha256']
  if 'word_count' in row:
   title,words=decode(raw);assert len(words)==34 and sha(xml_bytes(words))==row['converted_sha256']
 for card in prov['cards']:
  raw=z.read(card['archive_member']);assert sha(raw)==card['archive_member_sha256'];title,words=decode(raw)
  output=cat/card['file'];assert output.read_bytes()==xml_bytes(words) and sha(output.read_bytes())==card['sha256']
  assert [int(x.text,16) for x in ET.parse(output).getroot().findall('word')]==words
# The pac also holds the programs transcribed from the manual listings (GM ids, tools/test_manual_collections.py).
archive=[x for x in ET.parse(cat/'manifest.xml').getroot().findall('card') if x.findtext('id').startswith('GA')];assert len(archive)==19
assert {int(x.findtext('id')[2:4]) for x in archive}=={1,2,3,7,8,9,11,14,16,17,18}
print('PASS exact archive inventory and all34 source words for19 accepted sides; other18 sides unqualified',flush=True)
driver=out/'games-outputs'
run('build',['cc',*core_flags(build),'-O2','-DNP_NATIVE','-DHAS_DEBUGGER','-I',root/'src','-I',root/'native','-I',build,'-I','/usr/include/libxml2',root/'tests/games_outputs.c',build/'libnonpareil_core.a','-lxml2','-lm','-o',driver])
for n in (1,2,3,7,8,9,11,14,16,17,18):
 stem=f'GA{n:02}';sides=1 if n in (2,3,9) else 2;ids=','.join(stem+f'A-{i}' for i in range(1,sides+1))
 # Actual ROM SST dump is retained as source inspection, not manual equivalence.
 run(stem+'-source-sst',[build/'np-stamp-card','--dump',calcs/'97/97.kml',cat/'manifest.xml',ids])
 for m in (67,97):
  for suffix in ('examples','plan'):
   scenario=data/(stem+'.'+suffix)
   if not scenario.exists():continue
   name=f'{stem}-{m}-{suffix}'
   run(name,[driver,calcs/f'{m}/{m}.kml',cat/(f'GA-{n:02}A-1.xml'),cat/(f'GA-{n:02}A-2.xml') if sides==2 else '-',scenario,out/name])
(out/'result.json').write_text(json.dumps(dict(status='PASS',programs=[1,2,3,7,8,9,11,14,16,17,18],sides=19,models=[67,97],timeout_per_process=180,seeded_numeric=[1,2,3,7,8,16],deterministic=[9,11,14,17,18],timed_display=[1,2,7,8,11,14,16,17,18],actual_manual_mode_paper=[1,7,8,11,14,16,17,18],timed_key_input_qualified=False,whole_pac_qualified=False),indent=2)+'\n')
print('ALL SELECTED GAMES CHECKS PASS',flush=True)
