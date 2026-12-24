# SPDX-License-Identifier: GPL-2.0-or-later
"""Fixed stock bank-zero words; expectations come from nut-dialect-audit.md.
Only PC/decoder state is positioned in paused snapshots. ROM is never edited.
"""
import re
import xml.etree.ElementTree as ET
CASES = {
 '41cv': [(0x94,0x330),(0x233,0x1a0),(0xa,0x284),(0xbd0,0x30)],
 '16c': [(0xac,0x330),(0x383,0x1a0),(0x91,0x284),(0x34b,0x30)],
}
LABELS=['Nonpareil (default)','HP factory (VASM) mnemonics','HP-41 MCODE (Jacobs/De Arras)','ZENCODE / ZENROM (Zengrange)']
def expected(model,word,dialect):
 if word==0x30:return 'disp blink' if model=='16c' else ('romblk' if dialect==0 else 'ROMBLK')
 return {0x330:['cxisa','CXISA','FETCHS&X','RDROM'],0x1a0:['clr abc','CLRABC','A=B=C=0','ABC=0'],0x284:['s=0 7','S7=0','CLRF 7','CF 7']}[word][dialect]
def validate_rom(path,model):
 root=ET.parse(path)
 words={int(n.get('addr'),0):int(n.get('data'),0) for mem in root.findall('.//memory') if mem.get('addr_space')=='inst' and mem.get('banks','0')=='0' for n in mem.findall('loc')}
 for address,word in CASES[model]:assert words.get(address)==word,(model,hex(address),words.get(address),word)
def position_state(text,address):
 root=ET.fromstring(text)
 cpu=next(c for c in root.iter('chip') if any(r.get('name')=='pc' for r in c.findall('./registers/reg')))
 found=set()
 for r in cpu.findall('./registers/reg'):
  name=r.get('name')
  if name=='pc':r.set('data',f'{address:x}');found.add('pc')
  elif name in ('inst_state','active_bank'):r.set('data','0')
 assert found=={'pc'}
 return ET.tostring(root,encoding='unicode')
def check_listing(text,model,address,word,dialect):
 row=next((line.strip() for line in text.splitlines() if line.strip().startswith('=>')),None)
 assert row is not None,text
 match=re.fullmatch(r'=>\s+0x([0-9a-fA-F]+)\s+(?:[0-9a-fA-F]+:\s+)?([0-9a-fA-F]{3})\s+(.+)',row)
 assert match,(model,row)
 assert int(match[1],16)==address and int(match[2],16)==word,(model,row,address,word)
 assert ' '.join(match[3].split())==expected(model,word,dialect),(model,dialect,row,expected(model,word,dialect))
 return row
