# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate keyboard experiments from the 1977 Owner's Handbook (printed pages).
The emulator only receives keys and switch changes. The expected values below do
not depend on the ROM, the step-byte map, or the simulator's register layout.
"""
from pathlib import Path
import subprocess
import sys
import tempfile


def experiments():
    # Appendix B p. 207, including both equality boundaries. An ordinary key
    # must acknowledge the error without executing; p. 42 returns the old X.
    errors = [
        ('1 ENT 0 /', '0.00'), ('0 ENT 0 YX', '0.00'),
        ('0 ENT -1 YX', '-1.00'), ('-2 ENT .5 YX', '0.50'),
        ('-4 SQRT', '-4.00'), ('0 INV', '0.00'),
        ('0 LOG', '0.00'), ('-1 LOG', '-1.00'), ('0 LN', '0.00'), ('-1 LN', '-1.00'),
        ('2 ASIN', '2.00'), ('-2 ACOS', '-2.00'), ('0 STO / 1', '0.00'),
        ('0 XBAR', '0.00'), ('0 SDEV', '0.00'), ('2 SIGMA+ SDEV', '1.00'),
        ('7 LR', '7.00'), ('7 YHAT', '7.00'),
        ('2 SIGMA+ 2 SIGMA+ LR', '2.00'), ('2 SIGMA+ 2 SIGMA+ YHAT', '2.00'),
        ('0 ENT 2 DPCT', '2.00'), ('4 PCTSIG', '4.00'),
        ('-1 FACT', '-1.00'), ('1.5 FACT', '1.50'),
    ]
    for keys, previous in errors:
        yield f'42,207 {keys}', [(keys, '5EE 5'), ('9', previous)]
    for k in ('STOi', 'RCLi'):
        yield f'179,207 {k} outside range', [(f'-16.1 STOI 8 {k}', '5EE 7'), ('9', '8.00')]

    yield '107,133,207 four partitions share exactly 200 steps', [
        (f'PRGM CLA {"1 " * 50}CLB {"2 " * 50}CLC {"3 " * 50}CLD {"4 " * 50}',
         'd-050        4'),
        ('5', '5EE 2'), ('9', 'd-050        4'),
        ('DEL 5', 'd-050        5'), ('GTO DOT A SST', 'A-001        1')]

    # One distinctive value in each addressable register, through an OFF/ON.
    addresses = [str(i) for i in range(10)] + [f'DOT {i}' for i in range(6)] + ['I']
    store = ' '.join(f'{11+i} STO {addr}' for i, addr in enumerate(addresses))
    yield '62-65,199 warm storage', [(store+' OFF ON', '0.00')] + [
        (f'RCL {addr}', f'{11+i}.00') for i, addr in enumerate(addresses)]
    for addr in range(10):
        yield f'65 register arithmetic R{addr}', [
            (f'24 STO {addr} 3 STO / {addr} RCL {addr}', '8.00'),
            (f'5 STO + {addr} RCL {addr}', '13.00'),
            (f'9 STO - {addr} RCL {addr}', '4.00'),
            (f'7 STO x {addr} RCL {addr}', '28.00')]

    # p. 145: a true comparison executes the next step, a false one skips it.
    for op, yes, no in [
        ('X=Y', 3, 4), ('X!=Y', 4, 3), ('X<=Y', 3, 4), ('X>Y', 4, 3),
        ('X=0', 0, 1), ('X!=0', 1, 0), ('X<0', -1, 0), ('X>0', 1, 0),
    ]:
        program = f'PRGM CLA {op} GTO 1 8 RS LBL 1 9 RS RUN'
        yield f'145-146 {op}', [(f'{program} 3 ENT {yes} A', '9.00'),
                                  (f'3 ENT {no} A', '8.00')]
    for op, start, end, skips in [('ISZ', '-1.28', '-0.28', True), ('ISZ', '0', '1.00', False),
                                  ('DSZ', '1.28', '0.28', True), ('DSZ', '2', '1.00', False)]:
        yield f'175-179 {op} at {start}', [
            (f'PRGM CLA {op} GTO 1 8 RS LBL 1 9 RS RUN {start} STOI A', '8.00' if skips else '9.00'),
            ('I', end)]

    # All 30 precisions; exponent/sign occupies the last three digit positions.
    for n in range(10):
        fixed = f'{1.25:.{n}f}' if n != 1 else '1.3'  # HP rounds a half up
        if not n:
            fixed += '.'
        for mode in ('FIX', 'SCI', 'ENG'):
            formatted = fixed if mode == 'FIX' else fixed.ljust(11) + ' 00'
            yield f'34-37,199 {mode} {n}', [
                (f'1.25 STO 0 {mode} {n}', formatted), ('OFF ON RCL 0', formatted)]

    # Appendix C pp. 210-212. First establish LAST X = 7. The result,
    # stack lift on the next digit, and the saved operand are independent
    # observations. RDN exposes the result underneath the new digit.
    simple = [
        ('ABS', '-2', '2.00'), ('SQRT', '4', '2.00'), ('X2', '3', '9.00'),
        ('INV', '4', '0.25'), ('LN', '1', '0.00'), ('LOG', '100', '2.00'),
        ('TENX', '2', '100.00'), ('EX', '0', '1.00'), ('FACT', '4', '24.00'),
        ('FRAC', '-2.25', '-0.25'), ('INT', '-2.25', '-2.00'),
        ('HMS', '1.5', '1.30'), ('HMSH', '1.30', '1.50'),
        ('SIN', '30', '0.50'), ('COS', '60', '0.50'), ('TAN', '45', '1.00'),
        ('ASIN', '.5', '30.00'), ('ACOS', '.5', '60.00'), ('ATAN', '1', '45.00'),
        ('+', '2', '8.00'), ('-', '2', '4.00'), ('x', '2', '12.00'),
        ('/', '2', '3.00'), ('YX', '2', '36.00'), ('%', '50', '3.00'),
        ('DPCT', '3', '-50.00'), ('HMS+', '1.30', '7.30'), ('HMS-', '1.30', '4.30'),
        ('TOP', '8', '10.00'), ('TOR', '10', '9.95'),
    ]
    for op, x, result in simple:
        yield f'209-212 {op} lift and LAST X', [
            (f'7 X2 6 ENT {x} {op}', result), ('8 RDN', result), ('LSTX', f'{float(x):.2f}')]

    # Neither compute the statistics by reusing calculator functions nor read
    # their hidden registers. (x,y) = (2,3),(4,7) defines y=2x-1.
    for op, result in [('XBAR', '3.00'), ('SDEV', '1.41'), ('LR', '-1.00'),
                       ('YHAT', '9.00'), ('PCTSIG', '83.33'), ('RCL SIGMA+', '6.00')]:
        yield f'87-100,211 {op} lift and LAST X', [
            (f'3 ENT 2 SIGMA+ 7 ENT 4 SIGMA+ 5 {op}', result),
            ('8 RDN', result), ('LSTX', '5.00')]
    for op, n in [('SIGMA+', '3.00'), ('SIGMA-', '1.00')]:
        yield f'88,95,211 {op} disables lift', [
            (f'3 ENT 2 SIGMA+ 7 ENT 4 SIGMA+ 9 ENT 5 {op}', n),
            ('8 RDN', '9.00'), ('LSTX', '5.00')]

    # Operate from BOTH previous lift states. Y=9 when lift is disabled,
    # while X=4 should be lifted when it was enabled. Use FIX 2 after
    # observing the stack with RDN so display modes can share the same oracle.
    neutral = ['RAD','DEG','GRD','FIX 4','SCI 2','ENG 2','CLR','CLSIG',
               'PRX','PRS','PRSIG','PRR','SPACE','ISZ','DSZ','RTN','BST',
               'PRA','PRB','PRC','PRD', 'GTO A', 'GTO B', 'GTO C','GTO D',
               'CLA','CLB','CLC','CLD','DEL','A','B','C','D','RS','SST','PAUSE',
               'X=Y','X!=Y','X<=Y','X>Y','X=0','X!=0','X<0','X>0']
    for op in neutral:
        yield f'209-212 {op} neutral', [
            (f'9 ENT 2 X2 {op} 8 RDN FIX 2', '4.00'),
            (f'9 ENT 2 CLX {op} 8 RDN FIX 2', '9.00')]


    # p. 109 assigns a non-digit its row and column. Digits and user keys
    # show their own legends. Exercise the physical decoder and the three
    # merged keycode fields, including aliases and all operand values.
    ordinary = {
        '11':'XY', '12':'RDN', '13':'RUP', '14':'PRX', '21':'ENT',
        '22':'CHS', '23':'EEX', '24':'/', '39':'x', '41':'SQRT', '42':'X2',
        '43':'YX', '44':'INV', '49':'-', '51':'%', '52':'I', '55':'CLX',
        '59':'+', '64':'RS', '66':'DOT', '67':'SIGMA+',
    }
    shifted = {
        '11':('PRS','CLS'), '12':('PRR','CLR'), '13':('PRSIG','CLSIG'),
        '14':('SPACE',None), '21':(None,'DEG'), '22':(None,'RAD'),
        '23':(None,'GRD'), '24':('HMS',None), '35':('STOi',None),
        '7':('SIN','ASIN'), '8':('COS','ACOS'), '9':('TAN','ATAN'),
        '39':('HMSH',None), '41':('X=Y','X=0'), '42':('X!=Y','X!=0'),
        '43':('X<=Y','X<0'), '44':('X>Y','X>0'), '45':('RCLi',None),
        '4':('LN','EX'), '5':('LOG','TENX'), '6':('TOR','TOP'),
        '49':('HMS-',None), '51':('PCTSIG','DPCT'), '52':('ISZ','DSZ'),
        '53':('RTN',None), '1':('INT','FRAC'), '2':('ABS','FACT'),
        '3':('XBAR','SDEV'), '59':('HMS+',None), '64':('PAUSE',None),
        '0':('LSTX','PI'), '66':('LR','YHAT'), '67':('SIGMA-',None),
    }
    record = [(op,code) for code,op in ordinary.items()] + [(str(n),str(n)) for n in range(10)]
    for code,pair in shifted.items():
        record.extend((op, f'{prefix} {code}') for prefix,op in zip((61,62),pair) if op)
    record.extend([('RCLI','52'),('STOI','35 52'),('RCL SIGMA+','45 67')])
    for n in range(10):
        for op,prefix in [('STO','35'),('RCL','45'),('STO +','35 59'),('STO -','35 49'),
                          ('STO x','35 39'),('STO /','35 24'),('LBL','61 63'),
                          ('GSB','53'),('GTO','63'),('FIX','61 21'),('SCI','61 22'),('ENG','61 23')]:
            record.append((f'{op} {n}', f'{prefix} {n}'))
        for letter in 'AbCd':
            record.append((f'JUMP {letter.upper()} {n}', f'62 63 {letter}{n}' if letter!='A' else f'63 {n}'))
        if n<6:
            for op,code in [('STO','35'),('RCL','45')]:
                record.append((f'{op} DOT {n}', f'{code} 66 {n}'))
    for letter in 'AbCd':
        record.extend([(letter.upper(),letter),('GSB '+letter.upper(),letter),
                       ('GTO '+letter.upper(),'63 '+letter)])
    for start in range(0,len(record),100):
        checks = [('PRGM CLA','A-000   1b1  A')]
        for i,(op,fields) in enumerate(record[start:start+100],1):
            code = ' '.join(f'{field:>2}' for field in fields.split())
            checks.append((op,f'A-{i:03d}{code:>9}'))
        yield f'108-109,187-192 keycodes group {start//100+1}',checks

    for op,x in [('XY','9.00'),('RDN','9.00'),('RUP','7.00'),('CHS','-4.00'),
                 ('PI','3.14'),('I','0.00'),('RCLI','0.00'),('LSTX','2.00'),
                 ('STO 0','4.00'),('STOI','4.00'),('STOi','4.00'),('RCL 0','0.00'),
                 ('RCLi','0.00'),('STO + 0','4.00')]:
        yield f'209-212 {op} lift and retained LAST X', [
            (f'7 ENT 7 ENT 9 ENT 2 X2 {op}', x),('8 RDN',x),('LSTX','2.00')]
    for op in ('ENT','CLX'):
        yield f'209-212 {op} disables lift',[
            (f'9 ENT 2 X2 {op} 8 RDN','4.00' if op=='ENT' else '9.00'),('LSTX','2.00')]



def main():
    with tempfile.TemporaryDirectory() as tmp:
        script = Path(tmp) / 'checks.txt'
        with script.open('w') as out:
            for name, checks in experiments():
                print('case', name, file=out)
                for keys, expected in checks:
                    print('keys', keys, file=out)
                    print('lcd', expected, file=out)
        return subprocess.run([sys.argv[1], sys.argv[2], '--display', script]).returncode


if __name__ == '__main__':
    sys.exit(main())
