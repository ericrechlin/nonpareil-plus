#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the Printer tab's PNG download against the core's tape.
The Win32 export's LodePNG encoder is compiled into the WebAssembly core:
the PNG's signature, chunk CRCs and IHDR (NP_PAPER_WIDTH dots by one blank
lead line and ten rows a printed line, 1-bit greyscale),
then inflated and unfiltered here, dot by dot, against the roll the page
reads from the core and against its PBM export, on all six printing models. Real ROM printouts on the 82143A (HP-41CV in TRACE)
and on every printer model; an empty tape saves nothing; a full tape
(NP_PAPER_LINES lines, the largest export) still encodes.
    python3 tools/test_web_paper_export.py [--url URL] [--output DIR]
"""
import struct
import sys
import zlib
from pathlib import Path

from playwright.sync_api import TimeoutError as PlaywrightTimeout
from web_test_support import Checks, Printer, arguments, chromium, click_key, open_model, served

check = Checks()
WIDTH, LINES_MAX = 168, 1024   # native/app.h NP_PAPER_WIDTH, NP_PAPER_LINES
PNG_SIGNATURE = b'\x89PNG\r\n\x1a\n'


def png_chunks(data):
    """[(type, body)] after the signature; every chunk's CRC is verified."""
    if data[:8] != PNG_SIGNATURE:
        raise ValueError('not a PNG signature: ' + data[:8].hex())
    chunks, pos = [], 8
    while pos < len(data):
        length, kind = struct.unpack('>I4s', data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        crc, = struct.unpack('>I', data[pos + 8 + length:pos + 12 + length])
        if zlib.crc32(kind + body) & 0xffffffff != crc:
            raise ValueError(kind.decode() + ' chunk CRC mismatch')
        chunks.append((kind, body))
        pos += 12 + length
    if not chunks or chunks[0][0] != b'IHDR' or chunks[-1][0] != b'IEND':
        raise ValueError('chunks: ' + ' '.join(kind.decode() for kind, _ in chunks))
    return chunks


def decode_png(data):
    """(width, height, rows) of a 1-bit greyscale PNG: a byte per raster row,
    MSB first, a set bit = white as PNG defines it."""
    chunks = png_chunks(data)
    width, height, depth, color, compression, filtering, interlace = struct.unpack('>IIBBBBB', chunks[0][1])
    if (depth, color, compression, filtering, interlace) != (1, 0, 0, 0, 0):
        raise ValueError(f'IHDR: {depth}-bit colour type {color}, compression '
                         f'{compression}, filter method {filtering}, interlace {interlace}')
    stride = width // 8
    raw = zlib.decompress(b''.join(body for kind, body in chunks if kind == b'IDAT'))
    if len(raw) != height * (stride + 1):
        raise ValueError(f'inflated {len(raw)} bytes, not {height} rows of {stride + 1}')
    rows, previous = [], bytes(stride)
    for y in range(height):
        method = raw[y * (stride + 1)]
        line = raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)]
        row = bytearray(stride)
        for i in range(stride):
            left = row[i - 1] if i else 0
            up = previous[i]
            corner = previous[i - 1] if i else 0
            if method == 1:
                predictor = left
            elif method == 2:
                predictor = up
            elif method == 3:
                predictor = (left + up) // 2
            elif method == 4:
                estimate = left + up - corner
                distances = (abs(estimate - left), abs(estimate - up), abs(estimate - corner))
                predictor = (left, up, corner)[distances.index(min(distances))]
            elif method == 0:
                predictor = 0
            else:
                raise ValueError(f'row {y}: filter type {method}')
            row[i] = (line[i] + predictor) & 255
        rows.append(bytes(row))
        previous = row
    return width, height, rows


def decode_pbm(data):
    """(width, height, rows) of the ASCII PBM (P1) export, a set bit = ink."""
    tokens = data.split()
    if tokens[:1] != [b'P1']:
        raise ValueError('not an ASCII PBM: ' + data[:12].decode('latin-1'))
    width, height = int(tokens[1]), int(tokens[2])
    bits = tokens[3:]
    if len(bits) != width * height or not set(bits) <= {b'0', b'1'}:
        raise ValueError(f'{len(bits)} pixels for {width}x{height}, or a token that is not 0 or 1')
    rows = []
    for y in range(height):
        row = bytearray(width // 8)
        for x in range(width):
            if bits[y * width + x] == b'1':
                row[x // 8] |= 0x80 >> (x % 8)
        rows.append(bytes(row))
    return width, height, rows


def tape_rows(tape, lines):
    """The roll as both exports draw it: one blank line,
    then per printed line two feed rows followed by eight dot rows (bit
    y - 2 of a column set = ink)."""
    blank = bytes(WIDTH // 8)
    rows = [blank] * 10
    for line in range(lines):
        for y in range(10):
            row = bytearray(WIDTH // 8)
            for x in range(WIDTH):
                if y >= 2 and tape[line * WIDTH + x] >> (y - 2) & 1:
                    row[x // 8] |= 0x80 >> (x % 8)
            rows.append(bytes(row))
    return rows


TAPE = """() => { const M = window.nonpareilTest.module();
  return [M._npw_paper_lines(), Array.from(new Uint8Array(M.HEAPU8.buffer, M._npw_paper_data(),
    M._npw_paper_lines() * M._npw_paper_width()))]; }"""


def tape(page):
    """(lines, bytes) of the core's tape, as the page's paper view reads it."""
    lines, tape_bytes = page.evaluate(TAPE)
    return lines, bytes(tape_bytes)


def download(page, button, timeout=30000):
    with page.expect_download(timeout=timeout) as saved:
        page.click(button)
    # This Playwright build exposes suggested_filename as a property and path
    # as a method; accept either shape so the test is not tied to the build.
    def value(item):
        return item() if callable(item) else item
    return value(saved.value.suggested_filename), Path(value(saved.value.path)).read_bytes()


def note_after(page, button):
    """(download offered, status notes seen) around one click of BUTTON.
    The status line is rewritten every 200 ms, so the note is recorded by a
    MutationObserver instead of being read afterwards."""
    page.evaluate("""() => { window.__notes = [];
      new MutationObserver((records) => { for (const r of records) window.__notes.push(r.target.textContent); })
        .observe(document.getElementById('status'), {childList: true, characterData: true, subtree: true}); }""")
    try:
        download(page, button, timeout=1500)
        offered = True
    except PlaywrightTimeout:
        offered = False
    notes = page.evaluate('window.__notes')
    return offered, notes


def export_core_pbm(page):
    # P1 is ASCII. Send text across Playwright, including for a full roll.
    pbm = page.evaluate("""() => {
        const bytes = stagedResult('paper-test.pbm', path => cStr(path, p => cCall('paper_save', p)));
        return bytes ? new TextDecoder().decode(bytes) : null;
    }""")
    return pbm.encode('ascii') if pbm is not None else None


def canvas_tape(page, width, height):
    """Read the Printer tab at one pixel per dot, scrolling through its bands."""
    return page.locator('#paper').evaluate("""(canvas, [width, height]) => {
      const holder = document.getElementById('paper-holder');
      const roll = document.getElementById('paper-roll');
      drawPaper();
      const size = [canvas.width, roll.offsetHeight];
      if (size[0] !== width || size[1] !== height || !holder.clientHeight)
        return [...size, []];
      const ink = new Uint8Array(width * height / 8);
      const context = canvas.getContext('2d');
      const oldScroll = holder.scrollTop;
      try {
        for (let row = 0; row < height; row += holder.clientHeight) {
          holder.scrollTop = row;
          drawPaper();
          const y = row - canvas.offsetTop;
          const rows = Math.min(holder.clientHeight, height - row);
          if (y < 0 || y + rows > canvas.height) return [...size, []];
          const rgba = context.getImageData(0, y, width, rows).data;
          for (let i = 0; i < width * rows; i++) {
            const dot = row * width + i;
            if (rgba[i * 4] === 0 && rgba[i * 4 + 3] === 255)
              ink[dot >> 3] |= 0x80 >> (dot % 8);
          }
        }
        return [...size, Array.from(ink)];
      } finally {
        holder.scrollTop = oldScroll;
        drawPaper();
      }
    }""", [width, height])


def check_exports(page, label, model, output):
    """Check the PNG download and the core's PBM export against the tape."""
    lines, tape_bytes = tape(page)
    check(label + '-tape-has-printout', 0 < lines <= LINES_MAX, lines)
    expected = tape_rows(tape_bytes, lines)

    name, png = download(page, '#paper-save-png')
    check(label + '-png-file-name', name == model + '-paper.png', name)
    check(label + '-png-signature', png[:8] == PNG_SIGNATURE, png[:8].hex())
    try:
        width, height, rows = decode_png(png)
        check(label + '-png-decodes', True)
    except (ValueError, zlib.error) as error:
        check(label + '-png-decodes', False, str(error))
        return
    check(label + '-png-dimensions', (width, height) == (WIDTH, (lines + 1) * 10), (width, height, lines))
    png_ink = [bytes(255 ^ b for b in row) for row in rows]   # PNG's white bit is 1; the tape's ink bit is 1
    dots = sum(bin(b).count('1') for row in expected for b in row)
    check(label + '-png-is-the-tape', png_ink == expected and dots > 0,
          {'rows_that_differ': sum(a != b for a, b in zip(png_ink, expected)), 'ink_dots': dots})

    pbm = export_core_pbm(page)
    check(label + '-core-exports-pbm', pbm is not None)
    if pbm is None:
        return
    try:
        pw, ph, prows = decode_pbm(pbm)
    except (ValueError, IndexError) as error:
        check(label + '-pbm-decodes', False, str(error))
        return
    check(label + '-pbm-is-the-tape', (pw, ph) == (WIDTH, (lines + 1) * 10) and prows == expected, (pw, ph))

    canvas = canvas_tape(page, WIDTH, len(expected))
    check(label + '-canvas-matches-pbm',
          tuple(canvas[:2]) == (pw, ph) and bytes(canvas[2]) == b''.join(prows),
          {'canvas': canvas[:2], 'pbm': [pw, ph]})

    (output / (label + '-paper.png')).write_bytes(png)
    print(f'  {label}: {lines} lines, PNG {len(png)} bytes, PBM {len(pbm)} bytes', flush=True)


def trace_tape(page, wanted):
    """Lines on the HP-41CV's 82143A tape in TRACE (every key prints): a
    short tape in real time, the full tape with the core's clock run by hand."""
    return page.evaluate("""async (wanted) => {
      const M = window.nonpareilTest.module();
      M._npw_paper_clear();
      if (wanted < 1000) {
        const press = async (code) => { M._npw_key(code, 1);
          await new Promise(r => setTimeout(() => { M._npw_release(); setTimeout(r, 150); }, 80)); };
        for (let i = 0; i < 120 && M._npw_paper_lines() < wanted; i++) await press(13);
      } else {
        const step = (down) => { M._npw_key(13, down); for (let i = 0; i < 3; i++) M._npw_tick(0.05); };
        for (let i = 0; i < 1300 && M._npw_paper_lines() < wanted; i++) { step(1); step(0); }
      }
      return M._npw_paper_lines();
    }""", wanted)


def main():
    args = arguments(__doc__)
    with served(args.url) as base, chromium() as browser:
        # The HP-97's landscape face fills this viewport in Fit.
        context = browser.new_context(viewport={'width': 1800, 'height': 1700},
                                      device_scale_factor=1, accept_downloads=True)
        # An earlier change made the HP printer font the default; the tape
        # here is the dot matrix these checks read (the font style is
        # tools/test_web_paper_font.py).
        context.add_init_script(f"""try {{
          localStorage.setItem('paper-font', '0');
          localStorage.setItem('paper-font-41', '0');
          localStorage.setItem('paper-view-size', '{WIDTH},480');
        }} catch (e) {{}}""")
        page = context.new_page()
        errors = []
        page.on('pageerror', lambda error: errors.append(str(error)))
        page.goto(base + '/index.html')
        # Keep the roll at its configured width even when the tape scrolls.
        page.add_style_tag(content='#paper-holder { scrollbar-width: none; }')
        page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)

        # An empty tape saves nothing in the interface or in the core.
        open_model(page, '97')
        page.click('#tabs button[data-tab="printer"]')
        check('97-has-the-printer-tab', page.locator('#tab-printer').is_visible())
        offered, notes = note_after(page, '#paper-save-png')
        check('empty-tape-save-png-saves-nothing',
              not offered and 'Paper save failed.' in notes, (offered, notes))
        check('empty-tape-core-pbm-saves-nothing', export_core_pbm(page) is None)
        check('printer-omits-save-pbm', page.locator('#paper-save').count() == 0)

        # A Topcat printer: PRINT x, the first key of the top row, on the HP-97.
        for _ in range(3):
            click_key(page, base, '97', -14)
        page.wait_for_timeout(500)
        check_exports(page, '97', '97', args.output)
        # The other five printing models: three lines each.
        for model in ('19c', '91', '92', '95c', '10'):
            printer = Printer(page, base, model)
            printer.ready()
            page.click('#tabs button[data-tab="printer"]')
            for _ in range(3):
                printer.print_line()
            check_exports(page, model, model, args.output)
        # The 82143A: a short TRACE tape, then the full tape.
        open_model(page, '41cv')
        page.click('#tabs button[data-tab="stack"]')
        page.select_option('#module-select', '82143a.mod')
        page.click('#module-load')
        page.wait_for_function('window.nonpareilTest.module()._npw_has_printer() === 1', timeout=30000)
        page.click('#tabs button[data-tab="printer"]')
        page.select_option('#printer-mode', '1')
        check('41cv-trace-printed', trace_tape(page, 9) >= 8)
        check_exports(page, '41cv', '41cv', args.output)

        check('41cv-full-tape', trace_tape(page, LINES_MAX) == LINES_MAX)
        check_exports(page, '41cv-full', '41cv', args.output)
        check('no-page-errors', not errors, errors)
        context.close()
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
