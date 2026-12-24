#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Execute actual painter control flow with deterministic host-side GDI doubles."""
from pathlib import Path
import subprocess
import sys
import tempfile

root=Path(__file__).resolve().parents[1]
header=(root/'native/win32_cards.h').read_text()
start=header.index('static HBITMAP np_cl_card_dib(')
end=header.index('static INT_PTR CALLBACK np_cl_label_dialog(',start)
with tempfile.TemporaryDirectory(prefix='np-card-font-fallback-') as tmp:
    tmp=Path(tmp)
    paint=tmp/'paint.inc';paint.write_text(header[start:end])
    binary=tmp/'font-fallback'
    subprocess.run([sys.argv[1],'-std=c11','-Wall','-Wextra','-Werror',
                    '-Wno-unused-parameter',
                    '-I'+str(root/'native'),'-I'+str(root/'src'),'-DNP_CL_PAINT_SOURCE="'+str(paint)+'"',
                    str(root/'tests/win32_card_font_fallback.c'),'-o',str(binary),'-lm'],check=True)
    subprocess.run([str(binary)],check=True)
