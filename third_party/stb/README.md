# stb_truetype

`stb_truetype.h` v1.28 by Sean Barrett is used by the adaptive face
rasterizer (`native/face_raster.c`) to read TrueType fonts and rasterize glyphs.

- Source: https://github.com/nothings/stb, commit
  `9f755b604db3492df2cbeb39bf84b81e3e3932e3` ("update version numbers",
  2026-11-12). This is the last commit touching this file; it includes the
  November 2026 out-of-bounds and assert fixes.
- Upstream SHA-256 `428cfe93520f2aed5e413a220b0db5bba5b17e2ebe5a64e4a8efa9eeeb67ec5f`
- Vendored SHA-256 `1df3217d10d111695b10932f004c2f3222b95bfd47cab63c12fc7092a56280ac`
  includes the Nonpareil font bounds checks, the clipped scanline correction, and
  the edge-crossing clamp below.
- **Edge-crossing clamp** (`stbtt__fill_active_edges_new`): where an edge crosses
  more than one pixel within a scanline, its crossings with the pixel columns are
  clamped to the segment's own end in that scanline (`sy1`), where upstream clamps
  them to the scanline's bottom and leaves "@TODO: maybe test against sy1". A
  nearly vertical edge that ends on a pixel boundary (the HP-21 case's side, in a
  stretched window) otherwise puts its crossing past `sy1`: the float error in
  the edge's x, times its slope in the thousands, is more than the 0.01 that
  `STBTT_assert(sy1 > y_final-0.01f)` allows, and the last pixel's coverage came
  out slightly wrong.
- `STBTT_assert` is `native/strict_assert.h`'s: live in every test run, also in
  release-configured trees.
- Licence: public domain (Unlicense) or MIT, at the user's choice; the text is
  at the end of the header. Both are compatible with GPL-2.0.

The face rasterizer validates font data with `face_font_validate.h` before
initializing stb_truetype.
