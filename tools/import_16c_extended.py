#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Extract the Nut portion of the specific B7B7 CE firmware, preserving stock ROMs."""
import argparse
import hashlib
import re
import struct
import zipfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
EXPECTED = '1f900866a850d788fc22da1bfb6252939e31959f36c808c5e0332bb26f944fa4'

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('archive',type=Path)
    args=parser.parse_args()
    with zipfile.ZipFile(args.archive) as z:
        data=z.read('Voyager16-ext-path-c-trim4-show-B7B7.bin')
    if hashlib.sha256(data).hexdigest()!=EXPECTED:
        raise SystemExit('Unexpected firmware; offsets are specific to B7B7')
    words={}
    # Main ROM and directly addressed extension. Flash origin is 0x4000.
    for start,count,offset in [(0,0x1800,0x9824),(0x1a00,0x6e,0xcc24),(0x2000,0x58,0x1bc00)]:
        for i,w in enumerate(struct.unpack_from('<'+str(count)+'H',data,offset)):
            if w>1023:raise ValueError('Invalid Nut instruction')
            words[start+i]=w

    # Restore the stock HP-16C LCD control words in the key service path.
    # B7B7 has NOPs at both sites: 0x00b0 blanks the display and
    # 0x0b69 toggles it back on. Values match ncd/16c/16c.rom.
    # Arithmetic and memory-extension instructions remain untouched.
    DISPLAY_FEEDBACK_PATCH={0x00b0:0x2e0,0x0b69:0x320}
    for addr,stock_word in DISPLAY_FEEDBACK_PATCH.items():
        if words[addr]!=0x000:
            raise SystemExit(f'CE display site {addr:#06x} is not the expected NOP')
        words[addr]=stock_word

    # B7B7 substitutes 0x3ac/0x36c in its decimal conversion routine.
    # On a standard Nut these test external flags, not arithmetic.
    # Restore the stock zero shortcut and both arithmetic words; none of
    # these sites implements the extended register/program-memory pool.
    # (address: (expected B7B7 word, stock HP-16C word))
    CONVERSION_PATCH = {
        0x06ef: (0x000, 0x346),  # ? a#0 x
        0x06f0: (0x000, 0x1cb),  # no carry -> 0x0729 (zero shortcut)
        0x0718: (0x3ac, 0x17a),  # a=a+1 m
        0x074d: (0x36c, 0x226),  # c=c+1 x
    }
    for addr, (ce_word, stock_word) in CONVERSION_PATCH.items():
        if words[addr] != ce_word:
            raise SystemExit(f'CE conversion site {addr:#06x} has changed')
        words[addr] = stock_word

    dest=ROOT/'ncd/16c-extended';dest.mkdir(exist_ok=True)
    rom=''.join(f'{a:04x}:{w:03x}\n' for a,w in sorted(words.items()))
    (dest/'16c-extended.rom').write_text(rom)
    digest=hashlib.sha256(b''.join(struct.pack('<HH',a,w) for a,w in sorted(words.items()))).hexdigest()
    text=(ROOT/'ncd/16c/16c.ncd.tmpl').read_text().replace('model="16C"','model="16C-extended" arch_variant="256"')
    text=text.replace('16c.rom','16c-extended.rom')
    # The ROM checksum word is a separate, checked-in
    # object layered after the ROM, so 16c-extended.rom stays the original
    # import: ncd/16c-extended/16c-extended-checksum.patch documents the word.
    text=text.replace('    16c-extended.rom\n  </obj_file>\n', '    16c-extended.rom\n  </obj_file>\n\n'
        '  <!-- ROM checksum word, so the self-test passes; see the file\'s comments. -->\n'
        '  <obj_file addr_space="inst">\n    16c-extended-checksum.patch\n  </obj_file>\n')
    text=re.sub(r'hash="[0-9a-f]+"',f'hash="{digest}"',text)
    text=text.replace('  <keyboard>', '''  <!-- Logical pool 0x4d..0xfc; physical CE image maps it to 0x20..0xcf.
       Nonpareil directly addresses the logical registers, so ARM remapping is unnecessary. -->
  <chip type="nut_ram">
    <memory addr_space="data" base_addr="0x4d" size="0x93"/>
  </chip>
  <chip type="nut_rom">
    <memory addr_space="inst" banks="0" base_addr="0x1a00" size="0x6e"/>
    <memory addr_space="inst" banks="0" base_addr="0x2000" size="0x58"/>
  </chip>
  <keyboard>''')
    (dest/'16c-extended.ncd.tmpl').write_text(text)
    skin=ROOT/'nui/voyager/16c/16c.kml'
    (skin.parent/'16c-extended.kml').write_text(skin.read_text().replace('model "16c"','model "16c-extended"').replace('16C Computer Scientist Calculator','16C Extended Memory (experimental B7B7)'))

if __name__=='__main__':main()
