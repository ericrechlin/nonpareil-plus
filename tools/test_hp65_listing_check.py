#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Controls for tools/hp65_listing_check.py (no PDF or ROM needed).

Every committed HP-65 hand transcription must pass the CODE/KEYS cross-check,
and seeded single-glyph misreads in either column must be rejected.
"""
import importlib.util
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('check', ROOT/'tools/hp65_listing_check.py')
check = importlib.util.module_from_spec(spec); spec.loader.exec_module(check)


def recorded_conflicts():
    """Printed CODE/KEYS contradictions recorded in inventories (excluded or resolved), per side."""
    import json
    allowed = {}
    for inventory in ROOT.glob('pacs/verification-hp65-*/inventory.json'):
        for program in json.loads(inventory.read_text()).get('programs', []):
            for side, messages in program.get('exclusion', {}).get('listing_conflicts', {}).items():
                assert program['verification_status'] == 'excluded-printed-listing-conflict'
                allowed[side] = messages
            for side, messages in program.get('resolved_listing_conflicts', {}).items():
                assert program.get('listing_conflict_resolution'), side   # documented, non-answer evidence
                allowed[side] = messages
            if program.get('keys_partial'):   # partly inked KEYS cell: same validator as admit/verify
                import types
                spec2 = importlib.util.spec_from_file_location('pac', ROOT/'tools/hp65_manual_pac.py')
                pac = importlib.util.module_from_spec(spec2); spec2.loader.exec_module(pac)
                for side in {r['side'] for r in program['keys_partial']}:
                    path = inventory.parent/'transcriptions'/f'{side}.transcription.txt'
                    fake = types.SimpleNamespace(transcription=lambda s, path=path: path)
                    allowed.setdefault(side, []).extend(pac.Pac.keys_partial(fake, program, side))
            for record in program.get('keys_missing', []):   # empty printed KEYS cell, CODE legible
                allowed.setdefault(record['side'], []).append(
                    f"step {record['step']}: CODE {record['code']} with {check.KEYS_MISSING}")
    return allowed


def unprinted_trailing_rows():
    """Pinned unprinted trailing rows per side (filled from the cleared ROM at admit/verify)."""
    import json
    rows = {}
    for inventory in ROOT.glob('pacs/verification-hp65-*/inventory.json'):
        data = json.loads(inventory.read_text())
        for program in data.get('programs', []):
            for record in program.get('unprinted_trailing', []):
                expected = data['column_lengths'][record['column'] - 1]
                rows[record['side']] = expected - record['last_printed_row']
    return rows


def supplied_rows():
    """A side the manual does not list has as many rows as its supplied listing (listed_steps)."""
    import json
    return {side: record['listed_steps'] for inventory in ROOT.glob('pacs/verification-hp65-*/inventory.json')
            for side, record in json.loads(inventory.read_text()).get('supplied_sides', {}).items()}


def unprinted_trailing_controls():
    """Only the last column, only after its last printed row, only with a pinned crop."""
    import types
    spec2 = importlib.util.spec_from_file_location('pac', ROOT/'tools/hp65_manual_pac.py')
    pac = importlib.util.module_from_spec(spec2); spec2.loader.exec_module(pac)
    crop = next(ROOT.glob('pacs/verification-hp65-*/logs/*.png'))
    good = dict(side='X-01A', printed_page=1, column=3, last_printed_row=29,
                crop=str(crop.relative_to(ROOT)), crop_sha256=pac.sha(crop))
    columns = lambda: [[(i, '35 01', 'g NOP') for i in range(35)], [(i, '35 01', 'g NOP') for i in range(35)],
                       [(i, '35 01', 'g NOP') for i in range(29)]]
    def fake(records):
        program = dict(side_ids=['X-01A'], manual_listing_pages=[1], unprinted_trailing=records)
        return types.SimpleNamespace(inventory=dict(column_lengths=[35, 35, 30], programs=[program]),
                                     cleared_step_code=lambda: '35 01')
    filled = pac.Pac.unprinted_trailing(fake([good]), 'X-01A', columns())
    assert [len(c) for c in filled] == [35, 35, 30] and filled[2][-1][1] == '35 01'
    # Without a record the shortfall stays a shape error.
    assert check.check(pac.Pac.unprinted_trailing(fake([]), 'X-01A', columns()), [35, 35, 30])
    for broken in (dict(good, column=2), dict(good, last_printed_row=28), dict(good, crop_sha256='0' * 64)):
        try:
            pac.Pac.unprinted_trailing(fake([broken]), 'X-01A', columns())
        except AssertionError:
            pass
        else:
            raise AssertionError(f'accepted a bad unprinted_trailing record {broken}')


def keys_partial_controls():
    """A partly inked KEYS cell is accepted only if its glyphs fit exactly the CODE's instruction."""
    import tempfile, types
    spec2 = importlib.util.spec_from_file_location('pac', ROOT/'tools/hp65_manual_pac.py')
    pac = importlib.util.module_from_spec(spec2); spec2.loader.exec_module(pac)
    fits = pac.Pac.instructions_consistent_with
    assert fits('g ≠ y') == ['g X!=Y']                 # the ChmE1-06A3 step-37 case
    assert len(fits('g = y')) > 1                      # x=y or x!=y: ambiguous, never accepted
    try:
        fits('')
    except AssertionError:
        pass
    else:
        raise AssertionError('accepted an empty visible glyph set')
    crop = next(ROOT.glob('pacs/verification-hp65-*/logs/*.png'))
    with tempfile.TemporaryDirectory() as d:
        listing = Path(d)/'X-01A.transcription.txt'
        def setup(visible):
            listing.write_text(f'23 | LBL\n11 | A\n35 21 | {visible}\n24 | RTN\n')
            return types.SimpleNamespace(transcription=lambda side: listing)
        good = dict(side='X-01A', printed_page=1, step=3, code='35 21', visible_keys='g ≠ y',
                    consistent_with='g x≠y', crop=str(crop.relative_to(ROOT)), crop_sha256=pac.sha(crop))
        program = dict(manual_listing_pages=[1], keys_partial=[good])
        allowed = pac.Pac.keys_partial(setup('g ≠ y'), program, 'X-01A')
        assert allowed == check.check(check.parse(listing), [4])   # exactly the checker's finding
        for visible, record in [('g = y', dict(good, visible_keys='g = y')),      # ambiguous
                                ('g x=y', dict(good, visible_keys='g x=y')),      # names another instruction
                                ('g ≠ y', dict(good, crop_sha256='0' * 64)),      # crop not pinned
                                ('g ≠ y', dict(good, consistent_with='g x=y'))]:  # wrong stated instruction
            try:
                pac.Pac.keys_partial(setup(visible), dict(program, keys_partial=[record]), 'X-01A')
            except AssertionError:
                pass
            else:
                raise AssertionError(f'accepted a bad keys_partial record {record}')


def keys_missing_controls():
    """KEYS-MISSING is reported, never silently accepted, and cannot mask anything else."""
    rows = [(1, '23', 'LBL'), (2, '11', 'A'), (3, '83', check.KEYS_MISSING), (4, '24', 'RTN')]
    finding = f'step 3: CODE 83 with {check.KEYS_MISSING}'
    # (1) The token alone is a finding; without a pinned record nothing allows it.
    assert check.check([rows], [4]) == [finding]
    # (2) A KEYS mismatch elsewhere is still reported next to it, so an allowance for the
    #     KEYS-MISSING step alone cannot cover it.
    bad = rows[:3] + [(4, '24', 'R/S')]
    errors = check.check([bad], [4])
    assert finding in errors and len(errors) == 2 and sorted(errors) != [finding]
    # The CODE of a KEYS-MISSING row must still decode.
    assert any('line 3' in e for e in check.check([[rows[0], rows[1], (3, '99', check.KEYS_MISSING)]], [3]))
    # (3) The runner accepts a record only with an exact code and the pinned crop hash.
    spec2 = importlib.util.spec_from_file_location('pac', ROOT/'tools/hp65_manual_pac.py')
    pac = importlib.util.module_from_spec(spec2); spec2.loader.exec_module(pac)
    crop = next(ROOT.glob('pacs/verification-hp65-*/review/*.png'), None) or next(ROOT.glob('pacs/verification-hp65-*/logs/*.png'))
    good = dict(side='X-01A', printed_page=1, step=3, code='83', crop=str(crop.relative_to(ROOT)),
                crop_sha256=pac.sha(crop))
    program = dict(manual_listing_pages=[1], keys_missing=[good])
    assert pac.Pac.keys_missing(None, program, 'X-01A') == [finding]
    for broken in (dict(good, crop_sha256='0' * 64), dict(good, printed_page=2)):
        try:
            pac.Pac.keys_missing(None, dict(program, keys_missing=[broken]), 'X-01A')
        except AssertionError:
            pass
        else:
            raise AssertionError(f'accepted a bad keys_missing record {broken}')
    wrong_code = pac.Pac.keys_missing(None, dict(program, keys_missing=[dict(good, code='84')]), 'X-01A')
    assert wrong_code != check.check([rows], [4])   # the checker's finding names CODE 83


def main():
    files = sorted(ROOT.glob('pacs/verification-hp65-*/transcriptions/*.transcription.txt'))
    assert files
    allowed = recorded_conflicts()
    trailing = unprinted_trailing_rows()
    supplied = supplied_rows()
    for path in files:
        columns = check.parse(path)
        side = path.name.split('.')[0]
        assert sorted(check.check(columns, [len(c) for c in columns])) == sorted(allowed.get(side, [])), path
        # Printed rows, including verbatim blank rows; pinned unprinted trailing rows are filled later.
        assert sum(len(c) for c in columns) == supplied.get(side, 100 - trailing.get(side, 0)), path
        # Seeded misreads: change a CODE digit, then a KEYS digit/name; both must be caught.
        flat = [(ci, ri) for ci, c in enumerate(columns) for ri, (_, code, keys) in enumerate(c)
                if code and code.startswith(('33 0', '34 0')) and code[-1] in '12345678'
                and keys != check.KEYS_MISSING]
        if flat:
            ci, ri = flat[0]
            n, code, keys = columns[ci][ri]
            bad = [list(c) for c in columns]
            bad[ci][ri] = (n, code[:-1] + str(int(code[-1]) % 8 + 1), keys)
            assert check.check(bad, [len(c) for c in bad]), path
            bad[ci][ri] = (n, code, keys[:-1] + str(int(keys[-1]) % 8 + 1))
            assert check.check(bad, [len(c) for c in bad]), path
    keys_missing_controls()
    keys_partial_controls()
    unprinted_trailing_controls()
    # Prefix context: a lone f/g step shifts the next printed step's name.
    assert check.decode('61', '31') == 'TF1' and check.decode('04', '35') == '1/X'
    assert check.decode('61', '33') == '+' and check.decode('35 07') == 'g X<>Y'
    print(f'PASS: {len(files)} HP-65 transcriptions cross-check clean ({len(allowed)} with recorded printed conflicts); '
          'seeded CODE and KEYS misreads rejected; KEYS-MISSING and unprinted-trailing controls pass')


if __name__ == '__main__':
    sys.exit(main())
