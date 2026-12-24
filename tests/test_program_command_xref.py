#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
import csv
import io
from pathlib import Path
import re
import subprocess
import sys

tool, path = sys.argv[1:]
generated = subprocess.check_output([tool], encoding='utf-8')
if generated != Path(path).read_text(encoding='utf-8'):
    raise SystemExit(f'{path} differs from the Program Library catalog. Regenerate with {tool}.')

table = csv.DictReader(io.StringIO(generated), delimiter='\t')
rows = {row['Command']: row for row in table}
assert len(table.fieldnames) == 22
assert rows['GSB1']['29c'] == '12 01' and rows['GSB1']['67'] == '31 22 01'
assert rows['FIX2']['55'] == '24 | 02' and rows['FIX2']['67'] == '31 23 | 23 02'
assert rows['FIX2']['15c'] == '42 7 2'
assert [rows[mode + '2']['19c'] for mode in ('FIX', 'SCI', 'ENG')] == ['16 13 02', '16 14 02', '16 15 02']
assert rows['LOG']['67'] == '31 53' and rows['LOG']['12c'] == '—'
assert rows['D<-R']['97'] == '16 46' and rows['D<-R']['15c'] == '43 3'
assert rows['H<-H.MS']['67'] == '31 74' and rows['H<-H.MS']['15c'] == '43 2'
assert rows['RCLCFJ']['12c'] == '45 43 14' and rows['CFJ']['12c'] == '43 14'
assert rows['GTO@7']['25'] == '13 07' and rows['GTO@7']['15c'] == '—'
assert rows['GRD']['67'] == '35 43' and rows['GRD']['15c'] == '43 9'
assert rows['DELTA%']['97'] == '16 55' and rows['DELTA%']['95c'] == '62 51'
assert rows['CLREG']['16c'] == '42 34' and rows['CLREG']['29c'] == '14 33'
assert rows['CLSTK']['95c'] == '62 11' and rows['CLSTK']['25'] == '14 34'
assert rows['LOG']['65'] == '31 | 08' and rows['FIX2']['65'] == '21 | 83 | 02'
assert rows['SCI3']['65'] == '21 | 03' and rows['GSBA']['65'] == '11'
assert rows['X!=Y?:SKIP2']['65'] == '35 21' and rows['X!=Y?']['65'] == '—'
assert rows['RCL9']['65'] == '34 | 09' and rows['RCL0']['65'] == '—'
for letter, code in zip('ABCDE', range(11, 16)):
    for command, key in [('STOMATRIX', 44), ('RCLMATRIX', 45)]:
        for model in ('15c', '15c-192'):
            assert rows[command + letter][model] == f'{key} 16 {code}'
for display_letter in 'AbCd':
    for digit in range(10):
        assert rows[f'JUMP{display_letter.upper()}{digit}']['95c'] == f'62 63 {display_letter}{digit}'

for digit in range(10):
    for command, key in [('FIX', 13), ('SCI', 14), ('ENG', 15)]:
        assert rows[f'{command}{digit}']['19c'] == f'16 {key} {digit:02}'
assert rows['PRTX']['19c'] == '65' and rows['PRTX']['95c'] == '14' and rows['PRTX']['97'] == '-14'
assert rows['SPACE']['67'] == '—' and rows['SPACE']['97'] == '16 -11'
assert rows['F<-C']['55'] == '31 | 06' and rows['F->C']['55'] == '32 | 06'

listing = subprocess.check_output([tool, '--listing-reference'], encoding='utf-8')
reference = list(csv.DictReader(io.StringIO(listing), delimiter='\t'))
written = {
    (row['Model'], row['Key code or bytes']): row['Listing name']
    for row in reference
}
assert written['97', '35 -55 07'] == 'STO + 7'
assert written['38e', '25 33'] == 'Rv'
assert written['15c', '44 15 u'] == 'STO E (USER)'
assert written['41', '79'] == 'X!=Y?'
assert written['67', '31 33'] == 'DSZ I' and written['67', '32 33'] == 'DSZ i'
assert len({(row['Model'], row['Listing name']) for row in reference}) == len(reference)

# Check presentation variants across the actual export catalogs. Leave
# register and label case meaningful, and identify financial simple interest
# by its code because the key label is also used for the integer instruction.
def spelling_key(row):
    name = re.sub(r'^[fgh] ', '', row['Catalog name'])
    if row['Model'] in {'38e', '38c'} and row['Key code or bytes'] == '24 12':
        return 'SIMPLEINTEREST'
    if re.search(r'\b[iI]\b|^(LBL|GTO|GSB) [A-Ea-e]$|^(DSZ|ISZ)[Ii]$', name):
        return None
    return ''.join(name.upper().split())

presentations = {}
for row in reference:
    key = spelling_key(row)
    if key:
        presentations.setdefault(key, set()).add(row['Listing name'])
for key, variants in presentations.items():
    assert len(variants) == 1, (key, variants)

for expected, alternatives in {
    'LASTX': {'LASTX', 'LSTX'},
    'ACOS': {'ACOS', 'COS-1', 'COS^-1', 'COS⁻¹'},
    'CLSIGMA': {'CLSIGMA', 'CLΣ', 'CLSIGMA', 'CLEARSIGMA'},
    'D->R': {'D->R', 'D-R', '->RAD', 'D→R', '→RAD'},
    '1/X': {'1/X'},
    'PSE': {'PSE', 'PAUSE'},
}.items():
    actual = set().union(*(presentations.get(alias, set()) for alias in alternatives))
    assert actual == {expected}, (expected, actual)
