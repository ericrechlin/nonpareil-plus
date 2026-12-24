#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Catalog bounds using synthetic metadata/padding, never program validation."""
from pathlib import Path
import sys,tempfile,unittest,xml.etree.ElementTree as ET
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from card_pac_assets import ROOT,LIMITS,runtime_files,stage
class Bounds(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory();self.addCleanup(self.tmp.cleanup);self.root=Path(self.tmp.name)/'source';self.root.mkdir()
    def collection(self,name,count,total=None):
        p=self.root/name;p.mkdir(exist_ok=True)
        xml="<library version='1'><pac id='p' name='Fixture'/>"+''.join(f"<card><pac>p</pac><id>C{i}</id><title>Metadata only</title><file>c{i}.prog</file><provenance>No execution claim</provenance></card>" for i in range(count))+"</library>"
        (p/'manifest.xml').write_text(xml);(p/'README.md').write_bytes(b'')
        remaining=(total-len(xml)) if total else 0
        for i in range(count):
            size=min(max(remaining,0),LIMITS['FILE_BYTES']);remaining-=size
            with (p/f'c{i}.prog').open('wb') as f:f.truncate(size)
        self.assertLessEqual(remaining,0)
    def test_current_catalog(self):
        files,inv=runtime_files(ROOT/'pacs')
        manifests=list((ROOT/'pacs').glob('*/manifest.xml'))
        self.assertEqual(len(inv['collections']),len(manifests));self.assertEqual(sum(len(c['cards']) for c in inv['collections']),sum(len(ET.parse(p).getroot().findall('card')) for p in manifests))
        self.assertTrue(any('stat' in c['id'] for c in inv['collections']))
    def test_library_cards_and_aggregate(self):
        for i in range(16):self.collection(f'p{i:02}',512)
        _,inv=runtime_files(self.root);self.assertEqual(sum(len(c['cards']) for c in inv['collections']),8192)
        self.collection('p16',1)
        with self.assertRaisesRegex(ValueError,'total card'):runtime_files(self.root)
        self.collection('p00',513)
        with self.assertRaisesRegex(ValueError,'oversized card collection'):runtime_files(self.root)
    def test_collections_and_failed_stage_preserves_destination(self):
        for i in range(LIMITS['CATALOG_COLLECTIONS']):self.collection(f'p{i:02}',1)
        dest=self.root.parent/'staged';stage(self.root,dest)
        before=(dest/'p00/manifest.xml').read_bytes();self.collection('q',1)
        with self.assertRaisesRegex(ValueError,'collection limit'):stage(self.root,dest)
        self.assertEqual((dest/'p00/manifest.xml').read_bytes(),before);self.assertFalse((dest/'q').exists())
    def test_native_field_utf8_boundaries(self):
        self.collection('p',1)
        path=self.root/'p/manifest.xml';original=path.read_bytes()
        for field,maximum in [('pac',31),('id',23),('title',79),('file',255),('provenance',255),('label',39)]:
            for overflow in (False,True):
                doc=ET.fromstring(original);card=doc.find('card')
                value='x'*(maximum+int(overflow))
                if field=='file':
                    # Maximum portable filename component is 255 bytes; no
                    # oversized file must be created to prove early rejection.
                    value='x'*(maximum+int(overflow)-5)+'.prog'
                    if not overflow:(self.root/'p'/value).write_bytes(b'')
                if field=='pac':doc.find('pac').set('id',value)
                node=card.find(field)
                if node is None:node=ET.SubElement(card,field,{'key':'A'})
                node.text=value;path.write_bytes(ET.tostring(doc))
                if overflow:
                    with self.assertRaisesRegex(ValueError,'Oversized card '+field):runtime_files(self.root)
                else:runtime_files(self.root)
        # Character count is insufficient: 20 two-byte letters exceed label39.
        doc=ET.fromstring(original);ET.SubElement(doc.find('card'),'label',{'key':'A'}).text='é'*20;path.write_bytes(ET.tostring(doc))
        with self.assertRaisesRegex(ValueError,'39 UTF-8 bytes'):runtime_files(self.root)
    def test_nested_metadata_leaf_rejected(self):
        self.collection('p',1)
        path=self.root/'p/manifest.xml';doc=ET.parse(path).getroot()
        ET.SubElement(doc.find('card/title'),'x').text='nested'
        path.write_bytes(ET.tostring(doc))
        with self.assertRaisesRegex(ValueError,'Nested card title'):runtime_files(self.root)
    def test_card_drawing_comes_from_the_requested_source(self):
        self.collection('fixture', 1)
        drawing = self.root / 'card-vector' / 'fixture.cards'
        drawing.parent.mkdir()
        drawing.write_text('[C0]\ntitle: LOCAL CARD\n')
        files, _ = runtime_files(self.root)
        self.assertEqual(files[Path('fixture/c0.prog.vector')], drawing.read_bytes())

    def test_opposite_tabs_follow_the_physical_card(self):
        from card_pac_assets import opposite_tabs
        library = ET.Element('library')
        files = {}
        for name, protected in [('SD-11', '0'), ('SD-12', '1'), ('SD-12-2', '0')]:
            card = ET.SubElement(library, 'card', kind='hp67-xml')
            for tag, value in [('pac', 'std'), ('id', name), ('name', name), ('file', name+'.xml')]:
                ET.SubElement(card, tag).text = value
            files[Path('std', name+'.xml')] = f'<magcard write-protect="{protected}"/>'.encode()
        self.assertEqual(opposite_tabs(library, files, 'std'), {
            'SD-12': 'track: 1\ntab-2: intact\n', 'SD-12-2': 'track: 2\n'})

    def test_byte_bounds(self):
        for i in range(8):self.collection(f'p{i:02}',17,LIMITS['LIBRARY_BYTES'])
        files,_=runtime_files(self.root);self.assertEqual(sum(map(len,files.values())),LIMITS['CATALOG_BYTES']);del files
        self.collection('p08',1)
        with self.assertRaisesRegex(ValueError,'total byte'):runtime_files(self.root)
        self.collection('p00',17,LIMITS['LIBRARY_BYTES']+1)
        with self.assertRaisesRegex(ValueError,'collection exceeds byte'):runtime_files(self.root)
if __name__=='__main__':unittest.main()
