#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the source envelope, independent card-word oracle, and execution."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
import zipfile
from import_teenix_card import decode, xml_bytes


def main():
    binary, hp97, hp67 = map(str, map(Path, sys.argv[1:]))
    root = Path(__file__).resolve().parents[1]
    source = root / 'pacs/sources/teenix'
    cards = root / 'pacs/cards-hp67-97-business'
    inventory = json.loads((source / 'inventory.json').read_text())
    digest = next(x['sha256'] for x in inventory if x['archive_name'] == 'Business Decisions Pac.zip')
    archive = source / 'business.zip'
    assert hashlib.sha256(archive.read_bytes()).hexdigest() == digest
    comparisons = json.loads((source / 'business-oracle-comparison.json').read_text())
    instructions = json.loads((source / 'business-instruction-comparison.json').read_text())
    with tempfile.TemporaryDirectory(prefix='np-teenix-test-') as temporary:
        temp = Path(temporary)
        library = ET.Element('library', {'version': '1'})
        ET.SubElement(library, 'pac', {'id': 'business', 'name': 'Business Decisions'})
        with zipfile.ZipFile(archive) as z:
            for comparison in comparisons:
                data = z.read(comparison['member'])
                assert hashlib.sha256(data).hexdigest() == comparison['member_sha256']
                _, words = decode(data)
                expected = [int(x.text, 16) for x in ET.parse(cards / comparison['reference']).getroot()]
                assert [i for i in range(34) if words[i] != expected[i]] == comparison['different_words']
                assert f'{words[0]:07x}' == comparison['header_source']
            for name in z.namelist():
                if not name.endswith('.hpp'):
                    continue
                data = z.read(name)
                _, words = decode(data)
                number = int(name[4:6])
                side = int(name[8])
                ident = f'BD{number:02d}A' + ('-2' if side == 2 else '')
                filename = ident + '.xml'
                (temp / filename).write_bytes(xml_bytes(words))
                entry = ET.SubElement(library, 'card', {'kind': 'hp67-xml'})
                for key, value in [('pac','business'), ('id',ident), ('title',ident),
                                   ('file',filename), ('steps','112'), ('provenance',name)]:
                    ET.SubElement(entry, key).text = value
            good = z.read('BD1-19A_1 Break-Even Analysis.hpp')
            text = bytes(x ^ 85 for x in good).decode('ascii')
            bad_samples = [good[:-1], good + b'X', bytes(x ^ 85 for x in text.replace('NeWe','Oops',1).encode())]
            # Same-length invalid nibble and mismatched duplicate checksum.
            lines = text.splitlines(keepends=True)
            for index, value in [(5, '99\r\n'), (-1, '5\r\n')]:
                changed = lines.copy(); changed[index] = value
                bad_samples.append(bytes(x ^ 85 for x in ''.join(changed).encode()))
            for bad in bad_samples:
                try:
                    decode(bad)
                except (ValueError, UnicodeError):
                    pass
                else:
                    raise AssertionError('malformed HPP accepted')
        # Exercise the CLI's source pin and no-overwrite contract as well.
        output = temp / 'cli.xml'
        command = [sys.executable, str(root / 'tools/import_teenix_card.py'),
                   str(archive), 'BD1-19A_1 Break-Even Analysis.hpp', str(output),
                   '--sha256', digest]
        result = subprocess.run(command, capture_output=True, text=True)
        assert result.returncode == 0, result.stderr
        saved = output.read_bytes()
        result = subprocess.run(command, capture_output=True, text=True)
        assert result.returncode != 0 and output.read_bytes() == saved
        output.unlink()
        command[-1] = '0' * 64
        result = subprocess.run(command, capture_output=True, text=True)
        assert result.returncode != 0 and not output.exists()
        manifest = temp / 'manifest.xml' 
        ET.ElementTree(library).write(manifest)
        for comparison in instructions:
            ident = comparison['id']
            two = any(c.findtext('id') == ident + '-2' for c in ET.parse(cards / 'manifest.xml').findall('card'))
            ids = ident + (',' + ident + '-2' if two else '')
            dumps = []
            for library_path in [manifest, cards / 'manifest.xml']:
                result = subprocess.run([binary, '--dump', hp97, str(library_path), ids],
                                        cwd=temp, capture_output=True, text=True, check=True)
                dumps.append([' '.join(line.split()) for line in result.stdout.splitlines()])
            assert all(len(x) == 224 for x in dumps)
            differences = [{'step':i+1, 'archive':a, 'reference':b}
                           for i,(a,b) in enumerate(zip(*dumps)) if a != b]
            assert differences == comparison['differences'], ident
            for model in [hp67, hp97]:
                result = subprocess.run([binary, '--verify', model, str(manifest), ids,
                                         str(cards / (ident + '.examples'))],
                                        cwd=temp, capture_output=True, text=True)
                if ident == 'BD12A':
                    assert result.returncode != 0 and 'observed 64.29: FAIL' in result.stderr
                else:
                    assert result.returncode == 0, result.stderr
    print('HPP envelope/word/instruction comparisons and independent manual scenarios passed; source BD12 rejected.')


if __name__ == '__main__':
    main()
