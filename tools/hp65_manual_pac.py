#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""HP-65 application pac programs from primary manual listings, verified on the ROM.

One path for every manual-only HP-65 pac (Stat 1, Stat 2, EE 2, ...):

  hand CODE|KEYS transcription  (pacs/verification-hp65-<pac>/transcriptions/)
    -> tools/hp65_listing_check.py  (CODE-vs-KEYS decoding, 100-step shape)
    -> all 100 printed steps keyed through a fresh HP-65 ROM (f PRGM first),
       blank virtual card written (tests/hp65_manual_card.c)
    -> capture must equal the transcription's non-NOP prefix
    -> published examples in a fresh process on the written card
       (tests/hp65_pac_examples.c), and again on the packaged card.

Subcommands (all take: PAC BUILD_DIR KML):
  trial  SPEC   key/write/run in a temporary directory; changes nothing.
  admit  SPEC   as trial, then copy the ROM captures into pacs/cards-hp65-<pac>
                and record listing/evidence/inventory/manifest entries.
  verify        re-run every admitted program from scratch, check all hashes,
                manifest/inventory/summary consistency, provenance length,
                and a scenario negative control.  --manual PDF checks the pin.
  exclude SPEC  record programs whose ROM run of the cross-checked listing does
                not reproduce the published example (negative evidence; no card).

Exclusion SPEC: [{"number": 1, "reason": "...", "evidence": ["pacs/.../x.log"]}].
  reinstate SPEC  return an excluded program to 'not-execution-verified' after the cause
                is fixed elsewhere (e.g. a core fix). The exclusion and its pinned
                evidence move to 'superseded_exclusion' and stay hash-checked by verify.
Reinstate SPEC: [{"number": 1, "reason": "...", "fix": "<commit>"}].

SPEC is JSON: [{"number": 1, "example_pages": [9], "examples": 2,
               "labels": {"Stat1-01A": {"A": "x̄"}}}, ...].
Optional "input_cards": {"EE2-20A1": {"title": "...", "labels": {...}}} ships a single
independently verified side of another (excluded) program as this program's input card;
it is ROM-written, packaged and recorded under this program's evidence.
No register or program memory is injected; expected answers never feed back
into instructions.
"""
import argparse
import hashlib
import importlib.util
import json
import re
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

from sanitized_core import core_flags

ROOT = Path(__file__).resolve().parents[1]
# A program folder of its own for each run: CTest runs several of these at once.
SCRATCH = tempfile.TemporaryDirectory(prefix='np-hp65-')
DIGIT_KEYS = [82, 72, 73, 74, 62, 63, 64, 52, 53, 54]
_spec = importlib.util.spec_from_file_location('hp65_listing_check', ROOT/'tools/hp65_listing_check.py')
check = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(check)


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def run_bounded(command, *, timeout=120, **kwargs):
    try:
        return subprocess.run(command, timeout=timeout, **kwargs)
    except subprocess.TimeoutExpired as error:
        print(f'TIMEOUT after {timeout}s: {command!r}', file=sys.stderr)
        for label, output in [('stdout', error.stdout), ('stderr', error.stderr)]:
            if output:
                print(f'{label}:\n{output if isinstance(output, str) else output.decode(errors="replace")}',
                      file=sys.stderr)
        raise


# Since November 15, 2026: a printed CODE/KEYS conflict that no published example runs may be
# settled by the manual's own formula or note, proved on a constructed case worked independently,
# under this distinct status; the two-run rule stays the standard for 'verified'.
FORMULA_STATUS = 'settled-manual-formula'


def compile_binary(build, source, name):
    binary = Path(SCRATCH.name)/name
    run_bounded(['cc', *core_flags(build), '-Wall', '-Wextra', '-Werror', '-DNP_NATIVE', '-DHAS_DEBUGGER',
                 '-I'+str(ROOT/'src'), '-I'+str(ROOT/'native'), '-I'+str(build),
                 '-I/usr/include/libxml2', str(ROOT/'tests'/source),
                 str(build/'libnonpareil_core.a'), '-lxml2', '-lm', '-o', str(binary)], check=True)
    return binary


class Pac:
    def __init__(self, key, build, kml):
        self.key = key
        self.folder = ROOT/f'pacs/verification-hp65-{key}'
        self.library = ROOT/f'pacs/cards-hp65-{key}'
        self.inventory = json.loads((self.folder/'inventory.json').read_text())
        self.build, self.kml = build.resolve(), kml.resolve()
        self.writer = compile_binary(self.build, 'hp65_manual_card.c', 'np-hp65-manual-card')
        self.runner = compile_binary(self.build, 'hp65_pac_examples.c', 'np-hp65-pac-examples')
        self.tracer = compile_binary(self.build, 'hp65_step_trace.c', 'np-hp65-step-trace')
        self.prefix = self.inventory['side_prefix']

    def item(self, number):
        item = self.inventory['programs'][number-1]
        assert item['number'] == number
        return item

    def transcription(self, side_id):
        return self.folder/'transcriptions'/f'{side_id}.transcription.txt'

    def recorded_conflicts(self, side_id):
        """Printed CODE/KEYS contradictions recorded in the inventory for this side.

        'resolved_listing_conflicts' (admitted programs): resolved by the two-run rule, with
        'listing_conflict_resolutions' choosing the reading and conflict_evidence() re-proving
        on every admit/verify that the published example executes the step, the chosen reading
        passes and the other reading fails a printed output. Prose notes are supporting only.
        'exclusion.listing_conflicts' (excluded programs): kept verbatim, unresolved.
        """
        for program in self.inventory['programs']:
            if side_id in program['side_ids']:
                resolved = program.get('resolved_listing_conflicts', {})
                if resolved:
                    assert program.get('listing_conflict_resolution'), side_id
                return (list(resolved.get(side_id) or
                             program.get('exclusion', {}).get('listing_conflicts', {}).get(side_id) or []) +
                        self.keys_missing(program, side_id) + self.keys_partial(program, side_id))
        return []

    @staticmethod
    def instructions_consistent_with(visible):
        """Every HP-65 instruction whose KEYS text contains the visible glyphs in order.

        Candidates come from the checker's own decode tables: every single code, every merged
        two-key code (prefix + key) and every prefix-shifted code. Spaces are ignored; the
        visible glyphs must appear as an in-order subsequence of the canonical KEYS text.
        """
        want = check.canonical_keys(visible).replace(' ', '')
        assert want, 'keys_partial needs at least one visible glyph'
        candidates = set()
        codes = [f'{i:02}' for i in range(100)]
        tries = [(c, None) for c in codes] + [(f'{p} {c}', None) for p in codes for c in codes]
        tries += [(c, p) for p in ('31', '32', '35') for c in codes]
        for code, previous in tries:
            try:
                candidates.add(check.decode(code, previous))
            except (ValueError, KeyError):
                continue
        def contains(text):
            it = iter(text.replace(' ', ''))
            return all(ch in it for ch in want)
        return sorted(m for m in candidates if contains(m))

    def keys_partial(self, program, side_id):
        """Checker findings allowed by pinned 'keys_partial' records for this side.

        A record {side, printed_page, step, code, visible_keys, consistent_with, crop, crop_sha256}
        states that the printed KEYS cell of that step is only partly inked: the visible glyphs
        are transcribed verbatim and must be consistent with exactly ONE HP-65 instruction, which
        must equal the CODE decoding. If the visible glyphs name another instruction, that is a
        CODE/KEYS conflict (two-run rule), never this record. The crop is re-hashed on every run;
        only the checker's exact mismatch message for that step is allowed. Every use is printed.
        """
        allowed = []
        for record in program.get('keys_partial', []):
            if record['side'] != side_id:
                continue
            assert set(record) == {'side', 'printed_page', 'step', 'code', 'visible_keys',
                                   'consistent_with', 'crop', 'crop_sha256'}, record
            crop = ROOT/record['crop']
            assert crop.is_file() and sha(crop) == record['crop_sha256'], f'{side_id}: keys_partial crop {record}'
            assert record['printed_page'] in program['manual_listing_pages'], record
            rows = [(n, code, keys) for column in check.parse(self.transcription(side_id))
                    for n, code, keys in column if code is not None]
            n, code, keys = rows[record['step'] - 1]
            previous = rows[record['step'] - 2][1] if record['step'] > 1 else None
            assert code == record['code'] and keys == record['visible_keys'], (side_id, record, code, keys)
            decoded = check.decode(code, previous)
            matches = Pac.instructions_consistent_with(record["visible_keys"])
            assert matches == [decoded], f'{side_id}: visible {record["visible_keys"]!r} fits {matches}, CODE is {decoded!r}'
            assert check.canonical_keys(record['consistent_with']) == decoded, (record, decoded)
            allowed.append(f'line {n}: CODE {code} = {decoded!r} but KEYS read {keys!r} '
                           f'({check.canonical_keys(keys)!r})')
            print(f"KEYS-PARTIAL accepted: {side_id} p{record['printed_page']} step {record['step']} CODE {code} "
                  f"visible {keys!r} -> {decoded} only (crop {record['crop']} sha256 {record['crop_sha256'][:16]})",
                  flush=True)
        return allowed

    def keys_missing(self, program, side_id):
        """Checker findings allowed by pinned 'keys_missing' records for this side.

        A record {side, printed_page, step, code, crop, crop_sha256} states that the printed
        KEYS cell of that step is empty on the scan while its CODE is legible. CODE alone is
        then the instruction; it must still decode, and the program still needs the ROM write
        and published examples. Accepted only for an exact (side, step, code) finding, with the
        in-repo crop re-hashed on every run; never for a CODE/KEYS conflict. Every use is printed.
        """
        allowed = []
        for record in program.get('keys_missing', []):
            if record['side'] != side_id:
                continue
            assert set(record) == {'side', 'printed_page', 'step', 'code', 'crop', 'crop_sha256'}, record
            crop = ROOT/record['crop']
            assert crop.is_file() and sha(crop) == record['crop_sha256'], f'{side_id}: keys_missing crop {record}'
            assert record['printed_page'] in program['manual_listing_pages'], record
            allowed.append(f"step {record['step']}: CODE {record['code']} with {check.KEYS_MISSING}")
            print(f"KEYS-MISSING accepted: {side_id} p{record['printed_page']} step {record['step']} "
                  f"CODE {record['code']} (crop {record['crop']} sha256 {record['crop_sha256'][:16]})", flush=True)
        return allowed

    def resolutions(self, side_id):
        """Resolved printed CODE/KEYS conflicts for a side (admitted programs only).

        The rule: a conflict may be resolved only when a published example executes that
        step and the chosen reading passes while the other reading fails a printed output.
        Each record: {line, step, printed_code, printed_keys_code, use: 'code'|'keys'}.
        conflict_evidence() re-proves the rule on every admit and verify.
        """
        for program in self.inventory['programs']:
            if side_id in program['side_ids']:
                found = program.get('listing_conflict_resolutions', {}).get(side_id, [])
                if found:
                    assert set(program.get('resolved_listing_conflicts', {}).get(side_id, [])), side_id
                    assert all(r['use'] in ('code', 'keys') for r in found), side_id
                    # The second basis (November 15, 2026): no published example runs the
                    # step, so the manual's printed formula or note decides, proved on a
                    # constructed case worked independently. Never 'verified' (FORMULA_STATUS).
                    for r in found:
                        assert r.get('basis', 'published-example') in ('published-example', 'formula'), side_id
                        if r.get('basis') == 'formula':
                            assert r['formula'] and r['constructed_scenario'] and r['rejected'], side_id
                return found
        return []

    def cleared_step_code(self):
        """The code a cleared HP-65 program memory holds, read from the ROM (never assumed).

        tests/hp65_cleared_memory.c: fresh ROM, W/PRGM, f PRGM, then SST through all 100
        steps reading the program-mode display. Every step must show the same code (the
        last is framed by the end-of-memory dashes); that code is returned.
        """
        if getattr(self, '_cleared', None) is None:
            probe = compile_binary(self.build, 'hp65_cleared_memory.c', 'np-hp65-cleared-memory')
            out = run_bounded([str(probe), str(self.kml)], capture_output=True, text=True,
                              check=True).stdout.splitlines()
            shown = [line.split('[', 1)[1].rstrip(']').replace('-', ' ') for line in out
                     if line.startswith('step ')]
            codes = {' '.join(x.split()) for x in shown}
            assert len(shown) == 100 and len(codes) == 1, f'cleared memory not uniform: {codes}'
            self._cleared = codes.pop()
            assert re.fullmatch(r'\d\d( \d\d)?', self._cleared), self._cleared
        return self._cleared

    def unprinted_trailing(self, side_id, columns):
        """Fill pinned unprinted trailing rows of a side's last column from the cleared ROM.

        Record {side, printed_page, column, last_printed_row, crop, crop_sha256}: the printed
        listing ends early, and the box rule directly follows last_printed_row. Allowed ONLY for
        the last column and ONLY after its last printed row (never a gap inside the listing);
        the crop is re-hashed on every run. The missing rows take exactly the code a cleared
        memory holds (cleared_step_code); every use is printed.
        """
        expected = self.inventory.get('column_lengths')
        for program in self.inventory['programs']:
            if side_id not in program['side_ids']:
                continue
            for record in program.get('unprinted_trailing', []):
                if record['side'] != side_id:
                    continue
                assert set(record) == {'side', 'printed_page', 'column', 'last_printed_row',
                                       'crop', 'crop_sha256'}, record
                crop = ROOT/record['crop']
                assert crop.is_file() and sha(crop) == record['crop_sha256'], f'{side_id}: crop {record}'
                assert record['printed_page'] in program['manual_listing_pages'], record
                column = record['column']
                assert expected and column == len(expected) == len(columns), (side_id, record)
                printed = columns[column - 1]
                assert record['last_printed_row'] == len(printed) < expected[column - 1], (side_id, record)
                code = self.cleared_step_code()
                missing = expected[column - 1] - len(printed)
                first = sum(c is not None for col in columns for _, c, _ in col) + 1
                printed.extend((0, code, check.decode(code)) for _ in range(missing))
                print(f"UNPRINTED-TRAILING accepted: {side_id} p{record['printed_page']} column {column} "
                      f"rows {record['last_printed_row'] + 1}-{expected[column - 1]} (steps {first}-"
                      f"{first + missing - 1}) filled with {code} read from the cleared ROM "
                      f"(crop {record['crop']} sha256 {record['crop_sha256'][:16]})", flush=True)
        return columns

    def checked_steps(self, side_id, allowed_conflicts=None, reading='chosen'):
        """Parse and cross-check one hand transcription; return (steps, keys, column lengths).

        allowed_conflicts: exact checker messages for printed CODE/KEYS contradictions that
        are kept verbatim in an excluded program's transcription (never in an admitted one).
        """
        columns = self.unprinted_trailing(side_id, check.parse(self.transcription(side_id)))
        lengths = [len(c) for c in columns]
        errors = check.check(columns, self.inventory.get('column_lengths', lengths))
        if allowed_conflicts is None:
            allowed_conflicts = self.recorded_conflicts(side_id)
        # Exact multiset: conflict messages are per line, KEYS-MISSING findings per step.
        assert sorted(errors) == sorted(allowed_conflicts), f'{side_id}: {errors}'
        # A resolved printed CODE/KEYS conflict selects one reading of that step; the transcription
        # stays verbatim. reading='other' builds the rejected reading for the two-run evidence.
        assert reading in ('chosen', 'other')
        resolved = {r['line']: r for r in self.resolutions(side_id)}
        steps, keys = [], []
        for column in columns:
            for line, code, k in column:
                if code is None:
                    continue
                if line in resolved:
                    r = resolved[line]
                    assert r['printed_code'] == code, (side_id, line, code)
                    use = r['use'] if reading == 'chosen' else {'code': 'keys', 'keys': 'code'}[r['use']]
                    code = r['printed_code'] if use == 'code' else r['printed_keys_code']
                    assert len(steps) + 1 == r['step'], (side_id, line, r['step'])
                steps.append(code); keys.append(k)
        assert len(resolved) == sum(1 for c in columns for line, _, _ in c if line in resolved), side_id
        blanks = sum(code is None for column in columns for _, code, _ in column)
        # 100 printed rows; a verbatim blank row contributes no step (memory tail is NOP).
        assert len(steps) + blanks == 100, f'{side_id}: {len(steps)} steps, {blanks} blank rows'
        return steps, keys, lengths

    def rom_write(self, steps, out):
        keyfile = out.with_suffix('.keys')
        physical = [31, 44] + [DIGIT_KEYS[int(t)] if int(t) < 10 else int(t)
                               for step in steps for t in step.split()]
        keyfile.write_text(''.join(f'{k}\n' for k in physical))
        run_bounded([str(self.writer), str(self.kml), str(keyfile), str(out)], check=True)
        text = out.read_text()
        length = int(text.split('\n', 1)[0].split()[1])
        assert text == f'PROG {length}\n' + '\n'.join(steps[:length]) + '\n', out
        assert steps[length:] == ['35 01'] * (len(steps) - length), out
        return length

    def skeleton_programs(self):
        """Programs the manual prints only as a skeleton: loadable, with nothing to verify."""
        return sorted({s['number'] for s in self.inventory.get('skeleton_sides', {}).values()})

    def catalog_steps(self, side_id):
        """A loadable reading of a listing that still lacks verification evidence."""
        steps, _, _ = self.checked_steps(side_id)
        changes = self.inventory['catalog_only_sides'][side_id]
        for step, code in changes.items():
            steps[int(step) - 1] = code
        return steps

    def run_scenario(self, scenario, replacements, capture=False):
        text = Path(scenario).read_text()
        for packaged, written in replacements.items():
            text = text.replace(packaged, str(written))
        with tempfile.NamedTemporaryFile('w', suffix='.examples', delete=False) as handle:
            handle.write(text)
        try:
            return run_bounded([str(self.runner), str(self.kml), handle.name], cwd=ROOT,
                               capture_output=capture, text=True, check=not capture)
        finally:
            Path(handle.name).unlink()

    def owner(self, side_id):
        return next(p for p in self.inventory['programs'] if side_id in p['side_ids'])

    def scenario_path(self, number):
        return self.folder/f'{self.prefix}-{number:02}A.examples'


def conflict_evidence(pac, number, sides, written, temporary):
    """Re-prove every resolved conflict of a program (by that rule); return a path-free log.

    For each resolution: (1) the step tracer shows the resolved step executes while that side's
    card is loaded in the published scenario; (2) the chosen reading passes the scenario (the
    caller's normal run); (3) a card built with the other reading fails a printed expectation.
    """
    log = []
    for side in sides:
        for r in pac.resolutions(side):
            formula = r.get('basis') == 'formula'
            # A formula-basis resolution is proved on its constructed scenario (worked
            # independently from the manual's formula), never on the published one.
            scenario = pac.folder/r['constructed_scenario'] if formula else pac.scenario_path(number)
            kind = 'constructed' if formula else 'printed'
            card_rel = str((pac.library/f'{side}.prog').relative_to(ROOT))
            text = scenario.read_text()
            for packaged, out in written.items():
                text = text.replace(packaged, str(out))
            traced = temporary/'trace.examples'
            traced.write_text(text)
            out = run_bounded([str(pac.tracer), str(pac.kml), str(traced)], capture_output=True,
                              text=True, check=True, timeout=600).stdout
            current, executed = None, set()
            for line in out.splitlines():
                if ': card ' in line:
                    current = line.split(': card ', 1)[1].strip()
                elif 'steps:' in line and current == str(written[card_rel]):
                    executed |= {int(x) for x in line.split('steps:')[1].split()}
            assert r['step'] in executed, f'{side} step {r["step"]} not executed by {scenario.name}'
            if formula:
                pac.run_scenario(scenario, written)          # the chosen reading passes the constructed case
            steps, _, _ = pac.checked_steps(side, reading='other')
            other = temporary/f'{side}.other.prog'
            pac.rom_write(steps, other)
            result = pac.run_scenario(scenario, {**written, card_rel: other}, capture=True)
            mismatch = [l for l in result.stderr.splitlines() if 'expected' in l and 'ROM' in l][-1:]
            assert result.returncode == 1 and mismatch, f'{side} step {r["step"]}: other reading does not fail'
            exp, rom = mismatch[0].split('expected ', 1)[1].split('; ROM ')
            assert exp != rom, mismatch
            chosen = r['printed_code'] if r['use'] == 'code' else r['printed_keys_code']
            rejected = r['printed_keys_code'] if r['use'] == 'code' else r['printed_code']
            log.append(f'{side} step {r["step"]} (transcription line {r["line"]}): printed CODE {r["printed_code"]}, '
                       f'KEYS reading {r["printed_keys_code"]}; chosen {chosen} ({r["use"]})'
                       + (' on the manual\'s formula (no published example runs this step).' if formula else '.'))
            if formula:
                log.append(f'  formula: {r["formula"]}')
            log.append(f'  trace: step {r["step"]} executes on {side} in {scenario.name}')
            log.append(f'  chosen reading: scenario passes (all {kind} expectations)')
            log.append(f'  other reading {rejected}: fails {kind} expectation: {mismatch[0].split(": ", 1)[1]}')
    return '\n'.join(log) + '\n' if log else ''


def trial(pac, spec, temporary):
    written, results = {}, []
    for entry in spec:
        item = pac.item(entry['number'])
        sides = []
        unshipped = entry.get('unshipped_sides', {})
        assert set(unshipped) < set(item['side_ids']) and all(unshipped.values()), unshipped
        for side_id, page in zip(item['side_ids'], item['manual_listing_pages']):
            steps, keys, lengths = pac.checked_steps(side_id)
            if side_id in unshipped:
                # A side no published example exercises is cross-checked but not shipped.
                print(f'{side_id}: cross-checked, NOT shipped ({unshipped[side_id]})', flush=True)
                continue
            out = temporary/f'{side_id}.prog'
            length = pac.rom_write(steps, out)
            written[str((pac.library/f'{side_id}.prog').relative_to(ROOT))] = out
            sides.append(dict(id=side_id, page=page, steps=steps, keys=keys, lengths=lengths, length=length))
            print(f"{side_id}: ROM capture PROG {length}", flush=True)
        inputs = []
        for side_id in entry.get('input_cards', {}):
            owner = pac.owner(side_id)
            page = owner['manual_listing_pages'][owner['side_ids'].index(side_id)]
            steps, keys, lengths = pac.checked_steps(side_id)
            out = temporary/f'{side_id}.prog'
            length = pac.rom_write(steps, out)
            written[str((pac.library/f'{side_id}.prog').relative_to(ROOT))] = out
            inputs.append(dict(id=side_id, page=page, steps=steps, keys=keys, lengths=lengths, length=length))
            print(f"{side_id}: ROM capture PROG {length} (input card from program {owner['number']})", flush=True)
        results.append((entry, item, sides, inputs))
    # Scenarios may reference other programs' cards; every one must be ROM-written in this batch
    # or already packaged (admitted earlier and itself verified).
    for entry, item, sides, inputs in results:
        scenario = pac.scenario_path(entry['number'])
        cards = [l[5:] for l in scenario.read_text().splitlines() if l.startswith('card ')]
        assert any(c in written for c in cards), f'{scenario.name} uses none of its own sides'
        print(f"== {scenario.name}", flush=True)
        pac.run_scenario(scenario, written)
    return written, results


def admit(pac, spec, temporary):
    written, results = trial(pac, spec, temporary)
    evidence_path = pac.folder/'evidence.json'
    evidence = json.loads(evidence_path.read_text()) if evidence_path.exists() else {'programs': []}
    summary_path = pac.library/'programs.json'
    summary = json.loads(summary_path.read_text())
    manifest_path = pac.library/'manifest.xml'
    tree = ET.parse(manifest_path)
    root = tree.getroot()
    for entry, item, sides, inputs in results:
        n = entry['number']
        assert item['verification_status'] == 'not-execution-verified', n
        if entry.get('unshipped_sides'):
            item['unshipped_sides'] = entry['unshipped_sides']
        scenario = pac.scenario_path(n)
        script = scenario.read_text().splitlines()
        settled = [dict(r, side=s['id']) for s in sides for r in pac.resolutions(s['id']) if r.get('basis') == 'formula']
        record = {'id': f'{pac.prefix}-{n:02}A', 'number': n, 'title': item['title'],
                  'status': FORMULA_STATUS if settled else 'verified-selected-published-examples',
                  'source': 'Hand CODE|KEYS transcription of the primary listing (CODE-vs-KEYS and OCR '
                            'cross-checks), ROM key entry and virtual card capture',
                  'manual_listing_pages': item['manual_listing_pages'],
                  'manual_example_pages': entry['example_pages'], 'sides': []}
        files = [scenario]
        record['input_cards'] = []
        for side in sides + inputs:
            is_input = side in inputs
            listing = pac.folder/f'{side["id"]}.listing.json'
            listing.write_text(json.dumps({'id': side['id'], 'manual_printed_page': side['page'],
                                           'column_lengths': side['lengths'], 'steps': side['steps'],
                                           'keys': side['keys']}, indent=2, ensure_ascii=False) + '\n')
            card = pac.library/f'{side["id"]}.prog'
            shutil.copy(temporary/f'{side["id"]}.prog', card)
            (record['input_cards'] if is_input else record['sides']).append({'id': side['id'], 'manual_printed_page': side['page'],
                                    'card_file': str(card.relative_to(ROOT)),
                                    'listing': str(listing.relative_to(ROOT)),
                                    'transcription': str(pac.transcription(side['id']).relative_to(ROOT)),
                                    'manual_step_count': 100, 'exported_step_count': side['length'],
                                    'trailing_nops_omitted': 100 - side['length']})
            files += [card, listing, pac.transcription(side['id'])]
            element = ET.SubElement(root, 'card')
            ET.SubElement(element, 'pac').text = pac.inventory['pac_id']
            ET.SubElement(element, 'id').text = side['id']
            suffix = f' (Card {side["id"][-1]})' if len(sides) > 1 else ''
            title = entry['input_cards'][side['id']]['title'] if is_input else item['title'] + suffix
            assert len(title.encode()) <= 79, f'title over the 79-byte native limit: {title}'
            ET.SubElement(element, 'title').text = title
            ET.SubElement(element, 'file').text = card.name
            source = f'{pac.inventory["pac_name"]} manual, page {side["page"]}'
            provenance = (f'Transcribed from the {source}, checking CODE against KEYS. '
                          'Keyed and written with the HP-65 ROM, then reloaded to check the published examples.')
            if any(r['side'] == side['id'] for r in settled):
                provenance = (f'Transcribed from the {source}. The printed formula resolves a conflicting '
                              'instruction. This step was not verified because no published example runs it.')
            if is_input:
                provenance = (f'Input card for program {n} from the {source}. '
                              'Keyed and written with the HP-65 ROM. Only this input card was verified.')
            assert len(provenance.encode()) <= 255, provenance
            ET.SubElement(element, 'provenance').text = provenance
            ET.SubElement(element, 'steps').text = str(side['length'])
            labels = (entry['input_cards'][side['id']].get('labels', {}) if is_input
                      else entry.get('labels', {}).get(side['id'], {}))
            for key in 'ABCDE':
                label = ET.SubElement(element, 'label', key=key)
                if labels.get(key):
                    label.text = labels[key]
        if not record['input_cards']:
            del record['input_cards']
        if settled:
            record['formula_settlement'] = [{k: r[k] for k in ('side', 'step', 'printed_code', 'printed_keys_code', 'use',
                                                               'formula', 'constructed_scenario', 'rejected')} for r in settled]
            files += [pac.folder/r['constructed_scenario'] for r in settled]
        for side in inputs:
            owner = pac.owner(side['id'])
            assert owner['verification_status'].startswith('excluded'), side['id']
            owner.setdefault('shipped_input_cards', {})[side['id']] = n
        evidence_text = conflict_evidence(pac, n, [s['id'] for s in sides], written, temporary)
        if evidence_text:
            log_path = pac.folder/'logs'/f'{pac.prefix}-{n:02}A-conflict-runs.log'
            log_path.parent.mkdir(exist_ok=True)
            log_path.write_text(evidence_text)
            record['conflict_evidence'] = str(log_path.relative_to(ROOT))
            files.append(log_path)
            print(evidence_text, end='')
        record['scenario'] = str(scenario.relative_to(ROOT))
        record['scenario_card_sequence'] = [l[5:] for l in script if l.startswith('card ')]
        record['published_example_count'] = entry['examples']
        record['display_assertion_count'] = sum(l.startswith('expect ') for l in script)
        assert record['display_assertion_count'] >= entry['examples'] >= 1
        record['sha256'] = {str(Path(f).relative_to(ROOT)): sha(f) for f in files}
        evidence['programs'].append(record)
        item['verification_status'] = record['status']
        summary['programs'].append({'id': record['id'], 'number': n, 'title': item['title'],
                                    'status': record['status'],
                                    'card_files': [f'{s["id"]}.prog' for s in sides + inputs]})
    evidence['programs'].sort(key=lambda p: p['number'])
    summary['programs'].sort(key=lambda p: p['number'])
    verified = [p for p in pac.inventory['programs'] if p['verification_status'] == 'verified-selected-published-examples']
    summary['verified_program_count'] = len(verified)
    summary['verified_side_count'] = sum(len(p['side_ids']) - len(p.get('unshipped_sides', {})) for p in verified)
    summary['remaining_programs'] = [p['number'] for p in pac.inventory['programs']
                                     if p['verification_status'] == 'not-execution-verified'
                                     and p['number'] not in pac.skeleton_programs()]
    summary['excluded_programs'] = [p['number'] for p in pac.inventory['programs']
                                    if p['verification_status'].startswith('excluded')]
    formula = [p['number'] for p in pac.inventory['programs'] if p['verification_status'] == FORMULA_STATUS]
    if formula:
        summary['formula_settled_programs'] = formula
    cards = sorted(root.findall('card'), key=lambda c: c.findtext('id'))
    for c in root.findall('card'):
        root.remove(c)
    root.extend(cards)
    ET.indent(tree, '  ')
    tree.write(manifest_path, encoding='utf-8', xml_declaration=True)
    # Keep each printed card name on its <id> line, as tools/card_names.py writes it.
    manifest_path.write_text(manifest_path.read_text().replace('</id>\n    <name>', '</id><name>'))
    for path, data in [(evidence_path, evidence), (summary_path, summary), (pac.folder/'inventory.json', pac.inventory)]:
        path.write_text(json.dumps(data, indent=2, ensure_ascii=False) + '\n')
    print(f'admitted {[e["number"] for e in spec]}')


def exclude(pac, spec):
    for entry in spec:
        item = pac.item(entry['number'])
        assert item['verification_status'] == 'not-execution-verified', entry['number']
        conflicts = entry.get('listing_conflicts', {})
        for side_id in item['side_ids']:
            # The excluded listing must cross-check, except for printed contradictions recorded here.
            pac.checked_steps(side_id, conflicts.get(side_id, ()))
        assert entry['reason'] and entry['evidence']
        evidence = {path: sha(ROOT/path) for path in entry['evidence'] +
                    [str(pac.transcription(s).relative_to(ROOT)) for s in item['side_ids']]}
        item['verification_status'] = ('excluded-printed-listing-conflict' if conflicts
                                       else 'excluded-rom-does-not-reproduce-published-example')
        item['exclusion'] = {'reason': entry['reason'], 'sha256': evidence}
        if conflicts:
            item['exclusion']['listing_conflicts'] = conflicts
    summary_path = pac.library/'programs.json'
    summary = json.loads(summary_path.read_text())
    summary['remaining_programs'] = [p['number'] for p in pac.inventory['programs']
                                     if p['verification_status'] == 'not-execution-verified'
                                     and p['number'] not in pac.skeleton_programs()]
    summary['excluded_programs'] = [p['number'] for p in pac.inventory['programs']
                                    if p['verification_status'].startswith('excluded')]
    summary_path.write_text(json.dumps(summary, indent=2, ensure_ascii=False) + '\n')
    (pac.folder/'inventory.json').write_text(json.dumps(pac.inventory, indent=2, ensure_ascii=False) + '\n')
    print(f'excluded {[e["number"] for e in spec]}')


def reinstate(pac, spec):
    for entry in spec:
        item = pac.item(entry['number'])
        assert item['verification_status'].startswith('excluded'), entry['number']
        assert entry['reason'] and entry['fix'] and not item.get('shipped_input_cards')
        old = item.pop('exclusion')
        for path, digest in old['sha256'].items():
            assert sha(ROOT/path) == digest, path
        item['superseded_exclusion'] = {'status': item['verification_status'], **old,
                                        'superseded_because': entry['reason'], 'fix': entry['fix']}
        item['verification_status'] = 'not-execution-verified'
    summary_path = pac.library/'programs.json'
    summary = json.loads(summary_path.read_text())
    summary['remaining_programs'] = [p['number'] for p in pac.inventory['programs']
                                     if p['verification_status'] == 'not-execution-verified'
                                     and p['number'] not in pac.skeleton_programs()]
    summary['excluded_programs'] = [p['number'] for p in pac.inventory['programs']
                                    if p['verification_status'].startswith('excluded')]
    summary_path.write_text(json.dumps(summary, indent=2, ensure_ascii=False) + '\n')
    (pac.folder/'inventory.json').write_text(json.dumps(pac.inventory, indent=2, ensure_ascii=False) + '\n')
    print(f'reinstated {[e["number"] for e in spec]}')


def verify(pac, manual):
    inventory = pac.inventory
    programs = inventory['programs']
    assert [p['number'] for p in programs] == list(range(1, inventory['program_count'] + 1))
    assert sum(len(p['side_ids']) for p in programs) == inventory['listing_side_count']
    if manual:
        assert sha(manual) == inventory['manual_sha256'] and manual.stat().st_size == inventory['manual_bytes']
    evidence = json.loads((pac.folder/'evidence.json').read_text())['programs']
    verified = [p for p in programs if p['verification_status'] in ('verified-selected-published-examples', FORMULA_STATUS)]
    assert [p['number'] for p in evidence] == [p['number'] for p in verified]
    assert all((e['status'] == FORMULA_STATUS) == bool(e.get('formula_settlement')) for e in evidence)
    excluded = [p for p in programs if p['verification_status'].startswith('excluded')]
    for p in excluded:
        # Negative evidence stays pinned: the cross-checked transcription and the failing probe log.
        for path, digest in p['exclusion']['sha256'].items():
            assert sha(ROOT/path) == digest, path
        for side_id in p['side_ids']:
            pac.checked_steps(side_id, p['exclusion'].get('listing_conflicts', {}).get(side_id, ()))
    assert all(p['verification_status'] in ('verified-selected-published-examples', FORMULA_STATUS, 'not-execution-verified')
               or p in excluded for p in programs)
    for p in programs:
        # Superseded exclusions keep their negative evidence pinned (failing runs are history).
        for path, digest in p.get('superseded_exclusion', {}).get('sha256', {}).items():
            if path.endswith('.transcription.txt') or path.endswith('.examples'):
                continue        # live files: re-pinned by the admission evidence
            assert sha(ROOT/path) == digest, path
    manifest = ET.parse(pac.library/'manifest.xml').getroot()
    declarations = manifest.findall('pac')
    assert len(declarations) == 1 and declarations[0].get('id') == inventory['pac_id']
    assert declarations[0].get('name') == inventory.get('catalog_name', inventory['pac_name'])
    cards = {c.findtext('id'): c for c in manifest.findall('card')}
    side_ids = [s['id'] for p in evidence for s in p['sides']]
    input_ids = [s['id'] for p in evidence for s in p.get('input_cards', [])]
    catalog_only = set(inventory.get('catalog_only_sides', {}))
    supplied = inventory.get('supplied_sides', {})
    assert not set(supplied) & set(side_ids + input_ids + list(catalog_only))
    skeletons = inventory.get('skeleton_sides', {})
    assert not set(skeletons) & set(side_ids + input_ids + list(catalog_only) + list(supplied))
    assert sorted(cards) == sorted(side_ids + input_ids + list(catalog_only) + list(supplied) + list(skeletons))
    assert {q.name for q in pac.library.glob('*.prog')} == {c.findtext('file') for c in cards.values()}
    summary = json.loads((pac.library/'programs.json').read_text())
    plain = [p for p in evidence if p['status'] != FORMULA_STATUS]
    assert summary['verified_program_count'] == len(plain)
    assert summary['verified_side_count'] == sum(len(p['sides']) for p in plain)
    assert summary.get('formula_settled_programs', []) == [p['number'] for p in evidence if p['status'] == FORMULA_STATUS]
    assert summary.get('excluded_programs', []) == [p['number'] for p in excluded]
    assert summary.get('unverified_programs', []) == pac.skeleton_programs()
    # An excluded program can supply a verified input side or a catalog-only side.
    shipped = {s: p['number'] for p in evidence for s in [c['id'] for c in p.get('input_cards', [])]}
    assert {s: n for p in excluded for s, n in p.get('shipped_input_cards', {}).items()} == shipped
    excluded_sides = {s for p in excluded for s in p['side_ids']}
    unchecked_sides = {s for p in verified for s in p.get('unshipped_sides', {})}
    assert catalog_only <= (excluded_sides | unchecked_sides) - set(shipped)
    assert [p['id'] for p in summary['programs']] == [p['id'] for p in evidence]
    written = {}
    supplied_assertions = 0
    with tempfile.TemporaryDirectory() as temporary:
        temporary = Path(temporary)
        for side_id in sorted(catalog_only):
            card = cards[side_id]
            steps = pac.catalog_steps(side_id)
            out = temporary / card.findtext('file')
            assert pac.rom_write(steps, out) == int(card.findtext('steps')), side_id
            assert out.read_bytes() == (pac.library / out.name).read_bytes(), side_id
        for side_id, record in skeletons.items():
            # The printed steps only, keyed through the ROM; the rest of the memory is cleared.
            assert [check.decode(s) for s in record['steps']] == record['keys'], side_id
            steps = record['steps'] + [pac.cleared_step_code()] * (100 - len(record['steps']))
            out = temporary/f'{side_id}.prog'
            assert pac.rom_write(steps, out) == len(record['steps']) == int(cards[side_id].findtext('steps')), side_id
            assert out.read_bytes() == (pac.library/cards[side_id].findtext('file')).read_bytes(), side_id
        for side_id, record in supplied.items():
            # A listing supplied for a printing the manual does not list: one column of the
            # supplied rows, cross-checked CODE against KEYS, then keyed through the ROM.
            columns = check.parse(ROOT/record['transcription'])
            assert check.check(columns, [record['listed_steps']]) == [], side_id
            steps = [code for _, code, _ in columns[0]]
            keys = [k for _, _, k in columns[0]]
            listing = json.loads((ROOT/record['listing']).read_text())
            assert listing == {'id': side_id, 'column_lengths': [record['listed_steps']],
                               'steps': steps, 'keys': keys}, side_id
            steps += [pac.cleared_step_code()] * (100 - len(steps))
            out = temporary/f'{side_id}.prog'
            length = pac.rom_write(steps, out)
            assert length == record['exported_step_count'] == int(cards[side_id].findtext('steps')), side_id
            assert out.read_bytes() == (ROOT/record['card_file']).read_bytes(), side_id
            assert (ROOT/record['card_file']).name == cards[side_id].findtext('file')
            assert len((cards[side_id].findtext('provenance') or '').encode()) <= 255
            assert [x.get('key') for x in cards[side_id].findall('label')] == list('ABCDE')
            written[record['card_file']] = out
            script = (ROOT/record['scenario']).read_text()
            assert f'card {record["card_file"]}' in script.splitlines()
            pac.run_scenario(ROOT/record['scenario'], written)   # fresh process, ROM-written card
            pac.run_scenario(ROOT/record['scenario'], {})        # packaged card
            line = next(l for l in script.splitlines() if l.startswith('expect ') and l != 'expect 0.0008')
            bad = temporary/'negative-supplied.examples'
            bad.write_text(script.replace(line, line + '1', 1))
            result = pac.run_scenario(bad, written, capture=True)
            assert result.returncode == 1 and f'expected {line[7:]}1; ROM {line[7:]}' in result.stderr, result.stderr
            supplied_assertions += script.count('\nexpect ')
        for p in evidence:
            item = pac.item(p['number'])
            unshipped = item.get('unshipped_sides', {})
            shipped = [s for s in item['side_ids'] if s not in unshipped]
            assert [s['id'] for s in p['sides']] == shipped and all(unshipped.values())
            assert p['manual_listing_pages'] == item['manual_listing_pages']
            assert [s['manual_printed_page'] for s in p['sides']] == [
                pg for s, pg in zip(item['side_ids'], item['manual_listing_pages']) if s not in unshipped]
            for side_id in unshipped:
                pac.checked_steps(side_id)          # still cross-checked every run
                assert side_id not in cards or side_id in catalog_only, side_id
            for path, digest in p['sha256'].items():
                assert sha(ROOT/path) == digest, path
            for side in p['sides'] + p.get('input_cards', []):
                steps, keys, lengths = pac.checked_steps(side['id'])
                listing = json.loads((ROOT/side['listing']).read_text())
                assert listing['steps'] == steps and listing['keys'] == keys and listing['column_lengths'] == lengths
                out = temporary/f'{side["id"]}.prog'
                length = pac.rom_write(steps, out)
                assert length == side['exported_step_count'] == 100 - side['trailing_nops_omitted']
                assert out.read_bytes() == (ROOT/side['card_file']).read_bytes(), side['id']
                card = cards[side['id']]
                assert card.findtext('pac') == inventory['pac_id'] and card.findtext('steps') == str(length)
                assert len((card.findtext('provenance') or '').encode()) <= 255
                assert len((card.findtext('title') or '').encode()) <= 79   # native catalog field limit
                assert [x.get('key') for x in card.findall('label')] == list('ABCDE')
                written[side['card_file']] = out
        assertions = examples = 0
        for p in evidence:
            script = (ROOT/p['scenario']).read_text().splitlines()
            assert [l[5:] for l in script if l.startswith('card ')] == p['scenario_card_sequence']
            assert sum(l.startswith('expect ') for l in script) == p['display_assertion_count']
            pac.run_scenario(ROOT/p['scenario'], written)   # fresh process, ROM-written cards
            pac.run_scenario(ROOT/p['scenario'], {})        # packaged cards
            evidence_text = conflict_evidence(pac, p['number'], [s['id'] for s in p['sides']], written, temporary)
            if evidence_text or p.get('conflict_evidence'):
                assert (ROOT/p['conflict_evidence']).read_text() == evidence_text, p['id']
            assertions += 2 * p['display_assertion_count']
            examples += p['published_example_count']
        # Negative control: a wrong expected display must fail the runner.
        first = evidence[0]
        script = (ROOT/first['scenario']).read_text()
        line = next(l for l in script.splitlines() if l.startswith('expect '))
        bad = temporary/'negative.examples'
        bad.write_text(script.replace(line, line + '1', 1))
        result = pac.run_scenario(bad, written, capture=True)
        assert result.returncode == 1 and f'expected {line[7:]}1; ROM {line[7:]}' in result.stderr, result.stderr
    print(f'PASS: {inventory["pac_name"]} {len(evidence)}/{inventory["program_count"]} programs, '
          f'{len(side_ids)}/{inventory["listing_side_count"]} sides; {examples} published examples, '
          f'{assertions} exact ROM assertions (written/reloaded + packaged); negative control rejected'
          + (f'; settled by the manual\'s formula, not verified: {[p["number"] for p in evidence if p["status"] == FORMULA_STATUS]}'
             if any(p['status'] == FORMULA_STATUS for p in evidence) else '')
          + (f'; excluded from verification: {[p["number"] for p in excluded]}' if excluded else '')
          + (f'; {len(catalog_only)} catalog-only listings re-keyed and compared' if catalog_only else '')
          + (f'; {len(supplied)} supplied listings keyed and run ({supplied_assertions} ROM assertions x2)' if supplied else ''))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('command', choices=['trial', 'admit', 'verify', 'exclude', 'reinstate'])
    parser.add_argument('pac')
    parser.add_argument('build', type=Path)
    parser.add_argument('kml', type=Path)
    parser.add_argument('spec', type=Path, nargs='?')
    parser.add_argument('--manual', type=Path)
    args = parser.parse_args()
    pac = Pac(args.pac, args.build, args.kml)
    if args.command == 'verify':
        return verify(pac, args.manual)
    spec = json.loads(args.spec.read_text())
    if args.command == 'exclude':
        return exclude(pac, spec)
    if args.command == 'reinstate':
        return reinstate(pac, spec)
    with tempfile.TemporaryDirectory() as temporary:
        (trial if args.command == 'trial' else admit)(pac, spec, Path(temporary))


if __name__ == '__main__':
    sys.exit(main())
