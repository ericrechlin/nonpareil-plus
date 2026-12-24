#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""HP-01 production assets, catalog identity and strict ROM import tests."""
import importlib.util
from pathlib import Path
import subprocess
import tempfile
import unittest
import sys
try:
    import PIL  # noqa: F401  (the skin generator and the skin checks need Pillow)
except ImportError:
    print('SKIP: Pillow is not installed for', sys.executable)
    sys.exit(77)  # CTest SKIP_RETURN_CODE: reported as skipped, never as passed
ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('hp01_import',ROOT/'tools/import_hp01.py')
imp=importlib.util.module_from_spec(spec);spec.loader.exec_module(imp)
class HP01Assets(unittest.TestCase):
    def test_rom_counts(self):
        for name,count in [('HP01.obj',2048),('HP01p.obj',2304)]:
            words=imp.load(ROOT/'roms/hp01'/name)
            self.assertEqual(set(words),set(range(count)))
            self.assertTrue(all(0<=w<1024 for w in words.values()))
    def test_invalid_words(self):
        with tempfile.TemporaryDirectory() as d:
            p=Path(d)/'bad.obj'
            for text in ['0000: 2000\n','0000: 0000\n0000: 0001\n','10000: 0000\n']:
                p.write_text(text)
                with self.assertRaises(ValueError):imp.load(p)
    def test_reproducible_skin(self):
        with tempfile.TemporaryDirectory() as d:
            subprocess.run(['python3',str(ROOT/'tools/make_hp01_skin.py'),'--output',d],check=True,capture_output=True)
            for p in Path(d).iterdir():
                self.assertEqual(p.read_bytes(),(ROOT/'nui/01'/p.name).read_bytes(),p.name)
            self.assertIn('model "01"',(Path(d)/'01.kml').read_text())
    def test_segment_chart_dots_clear_of_bars(self):
        """The point and colon dots must not touch the
        digit bars. In the 0.12 chart they sat inside them (70 contacts), so
        an unlit dot cut black holes into lit digits."""
        import re
        from PIL import Image
        kml=(ROOT/'nui/01/01.kml').read_text()
        seg={m[0]:tuple(map(int,m[1:])) for m in re.findall(r"segment '(\w)' color (\d+) (\d+) (\d+)",kml)}
        self.assertEqual(set(seg),set('abcdefgoq'))
        bars={seg[c] for c in 'abcdefg'};dots={seg['o'],seg['q']}
        chart=Image.open(ROOT/'nui/01/hp01-segments.png').convert('RGB')
        self.assertEqual({c for _,c in chart.getcolors(1<<16)},set(seg.values())|{(0,0,0)})
        w,h=chart.size;px=chart.load()
        contacts=[(x,y) for y in range(h) for x in range(w) if px[x,y] in dots
                  for X,Y in ((x+1,y),(x-1,y),(x,y+1),(x,y-1))
                  if 0<=X<w and 0<=Y<h and px[X,Y] in bars]
        self.assertEqual(contacts,[])
    def test_display_antialiased(self):
        """The HP-01 digits were blocky because the segment
        chart was the cell's own size (40x64), so every display pixel was
        either fully lit or dark. Like the other models' LED chart, it is now
        drawn larger and area-averaged to the cell (segment_coverage.c): lit
        edges get partial coverage. The digits' ink is the shared geometry's
        (tools/hp01_led.py: thin strokes from the photograph of a lit HP-01,
        0.16, which replaced the 0.13 weight; its proportions
        against the photograph: tests/test_face_rules_fonts.py hp01-display)."""
        import re
        from PIL import Image
        kml=(ROOT/'nui/01/01.kml').read_text()
        cell=tuple(map(int,re.search(r'digits 9\s+size (\d+) (\d+)',kml).groups()))
        seg_size=tuple(map(int,re.search(r'hp01-segments.png" offset 0 0 size (\d+) (\d+)',kml).groups()))
        chart=Image.open(ROOT/'nui/01/hp01-segments.png').convert('RGB')
        self.assertEqual(chart.size,seg_size)
        sx,sy=seg_size[0]//cell[0],seg_size[1]//cell[1]
        self.assertEqual((sx*cell[0],sy*cell[1]),seg_size)
        self.assertGreaterEqual(min(sx,sy),4)
        seg={m[0]:tuple(map(int,m[1:])) for m in re.findall(r"segment '(\w)' color (\d+) (\d+) (\d+)",kml)}
        bars={seg[c] for c in 'abcdefg'}
        px=chart.load();w,h=chart.size
        cov=[[0]*cell[0] for _ in range(cell[1])]
        for y in range(h):
            for x in range(w):
                if px[x,y] in bars:cov[y//sy][x//sx]+=1
        full=sx*sy;flat=[v for row in cov for v in row]
        partial=sum(0<v<full for v in flat)
        # An 8 on a 1:1 chart has no partial pixels; edges here have hundreds.
        self.assertGreater(partial,150)
        ink=sum(flat)/full
        sys.path.insert(0,str(ROOT/'tools'))
        import hp01_led
        polys=hp01_led.placed(cell[0]/hp01_led.PITCH,*cell)
        area=sum(abs(sum(p[i][0]*p[(i+1)%len(p)][1]-p[(i+1)%len(p)][0]*p[i][1] for i in range(len(p))))/2
                 for k,p in polys.items() if k in 'abcdefg')
        # the chart fills its polygons' outlines too: at most a tenth more
        self.assertLess(abs(ink-area)/area,0.10,(ink,area))
    def test_shift_legends_above_third_row(self):
        """Gold shift legends (Owner's Guide p. 7) sit in the 18 px above
        each key of the : + - x / = p row and above no other key."""
        import re
        from PIL import Image
        kml=(ROOT/'nui/01/01.kml').read_text()
        bg=Image.open(ROOT/'nui/01/hp01-background.png').convert('RGB')
        def gold(x,y):
            r,g,b=bg.getpixel((x,y));return r>180 and 120<g<200 and b<90
        third={55,31,30,28,27,25,59}
        for code,x,y in re.findall(r'button (\d+)\s+image "[^"]+"\s+offset (\d+) (\d+)',kml):
            code,x,y=int(code),int(x),int(y)
            ink=sum(gold(px,py) for px in range(x,x+46) for py in range(max(0,y-18),y))
            if code in third:self.assertGreater(ink,10,code)
            else:self.assertEqual(ink,0,code)
if __name__=='__main__':unittest.main()
