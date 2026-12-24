# SPDX-License-Identifier: GPL-2.0-or-later
"""Reviewed manual operation names to physical HP97 keys; never card words."""
import csv, json, pathlib, re
ROOT=pathlib.Path(__file__).resolve().parents[1]
DATA=ROOT/'pacs/standard-identities'
ALIASES={'CLRG':'CLREG','P<->S':'P<>S','RDOWN':'RDN','FRC':'FRAC','1/x':'1/X','->P':'R>P','TO_POLAR':'R>P','->R':'P>R','TO_RECT':'P>R','DSZI':'DSZ I','ISZI':'ISZ I','ST+':'STO+','ST-':'STO-'}
def canonical(op):
 op=op.replace(':',' ')
 if re.fullmatch(r'F[0-3]\?',op):op='F? '+op[1]
 parts=op.split(' ',1);parts[0]=ALIASES.get(parts[0],parts[0]);op=' '.join(parts)
 return ALIASES.get(op,op)
def resolved(number):
 """Cells no scan prints legibly, settled by the manual's examples or formulas (normalized/resolved-cells.json)."""
 return {x['slot']:x['resolved'] for x in json.loads((DATA/'normalized/resolved-cells.json').read_text())['cells'] if x['program']==number}
def source(number,part=1):
 fix=resolved(number) if part==1 else {}
 if number in (1,2,3,4,5,6):
  path=DATA/f'normalized/{number:02}-hp97-normalized.tsv'
  records=list(csv.DictReader(path.open(),delimiter='\t'))
  assert all(x['manual_status']=='visually_reviewed' or int(x['slot']) in fix for x in records)
  ops=[x['operation'] for x in records]
 else:
  name=f'program-{number:02}'+('02' if part==2 else '')+'-common.txt'
  ops=[x.split(' ',1)[1] for x in (DATA/'normalized'/name).read_text().splitlines() if x]
 for slot,op in fix.items():
  assert 'UNKNOWN' in ops[slot-1],(number,slot,ops[slot-1]);ops[slot-1]=op
 assert not any('UNKNOWN' in x for x in ops),number
 return [canonical(x) for x in ops]
def keycodes(op):
 table=json.loads((DATA/'diagnostic-keymap.json').read_text())['97']
 table.update({'CLX':[-51],'SPC':[16,-11],'PRST':[16,-14],'WDTA':[16,-61],'ABS':[16,31],'DSZ I':[16,25,46],'X<>I':[16,-41],'SUM+':[56],'SUM-':[16,56],'DEG':[16,-21],'RAD':[16,-22]})
 if op.isdigit() and len(op)==1:return [int(op)]
 if op in table:return table[op]
 cmd,arg=op.split(' ')
 operand=int(arg) if arg.isdigit() else 45 if arg in ('i','(i)') else 46 if arg=='I' else ord(arg.upper())-ord('A')+11
 assert 0<=operand<=46
 if cmd in ('LBL','GTO','GSB'):
  return [{'LBL':21,'GTO':22,'GSB':23}[cmd]]+([16] if arg in 'abcde' else [])+[operand]
 if cmd in ('STO','RCL'):return [35 if cmd=='STO' else 36,operand]
 if cmd in ('SF','CF','F?'):return [16,{'SF':21,'CF':22,'F?':23}[cmd],operand]
 if cmd=='DSP':return [-63,operand]
 if cmd.startswith('STO') and cmd[3:] in ('+','-','*','/'):
  return [35,{'+':-55,'-':-45,'*':-35,'/':-24}[cmd[3:]],operand]
 raise ValueError(op)
def generate(number,part=1):
 ops=source(number,part)
 if number==11:ops+=source(11,2)
 return '# Primary-manual normalized operations; physical HP97 keys, no card-word synthesis.\n@fix 2\n'+'\n'.join(f'{i:03}: '+ ' '.join(map(str,keycodes(op)))+' # '+op for i,op in enumerate(ops,1))+'\n'
if __name__=='__main__':
 directory=DATA/'common';directory.mkdir(exist_ok=True)
 for n in (1,2,3,4,5,6,8,9,10,11,12,13,14):
  for part in ((1,2) if n==12 else (1,)):
   path=directory/(f'STD{n:02}'+('-2' if part==2 else '')+'.listing');path.write_text(generate(n,part));print(path)
