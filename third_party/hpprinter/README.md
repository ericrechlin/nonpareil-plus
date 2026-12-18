# HPprinter.ttf

HP printer dot-matrix font by teenix (https://teenix.org/), used by the Win32
printer paper style "HP printer font (smooth)" (Settings > Style > Printer
paper). Embedded in `nonpareil.exe` as RCDATA resource 2 and loaded privately
with `AddFontMemResourceEx`; it is not installed system-wide.

- Source: https://teenix.org/HPprinter.ttf (linked from https://teenix.org/ as
  "Download HP Printer font.")
- Retrieved: 2026-11-14, 13,284 bytes
- SHA256: d8078a56b369e741af332fbfe5a465bac8761180a2f9345fe36855ecc60fb65d
- Metadata: FontForge "HPprinter" Regular, Version 001.000, 25-10-2016, 70 glyphs.

The font stores HP symbols in lowercase slots (m = ^-1, s = sqrt, r = right
arrow, q = ^2, n = not equal, l = <=, g = x-bar, w = exchange, z = Sigma,
v = divide, u = up arrow, f = down arrow, x = multiply). The printer-code
mapping is in `native/paper_text.c`.
