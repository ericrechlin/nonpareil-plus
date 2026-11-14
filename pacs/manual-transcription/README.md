# Manual-listing transcription closed loop (HP-67/97 pacs)

The Navigation, Surveying, Clinical and Games pac manuals print their program
listings as HP-97 printer output (step number and mnemonic). Programs from
these manuals are transcribed visually, line by line, in the printer's own
mnemonics (`*.transcription`). No program words are constructed.

Files here:

- `hp97-printer-glyphs.txt` names the 64 glyphs of the stock HP-97 printer
  character generator, as dumped by `np-pac-listing-print --glyphs`.
- `hp97-mnemonics.tsv` is the mnemonic -> physical-key table. Every row is
  what the stock ROM printed (PRINT: PRGM) after one candidate key sequence
  was keyed into an empty program; `tools/pac_mnemonic_table.py` regenerates
  it. f DSZ / f ISZ alone and PRINT: PRGM record no step and are absent.

Closed loop (`tools/pac_transcription.py check`): the transcription is
compiled through the ROM-printed table, keyed into the stock HP-97 ROM, the
ROM prints its own program, the paper glyph pixels are decoded with the
calculator's character generator, and every printed step must equal the
transcription. This proves that the keyed program is exactly the transcribed
text (no keycode-mapping errors). It does **not** prove that the visual reading
of the scan is right; published examples and independent re-reading do that,
and an illegible glyph stays `?` (compilation refuses it).

Page crops for reading: `tools/pac_listing_crops.py <manual.pdf> <page> <dir>`
(extracts the 400 ppi embedded scan; produces images only).
