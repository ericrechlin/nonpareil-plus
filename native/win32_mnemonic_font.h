/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_WIN32_MNEMONIC_FONT_H
#define NP_WIN32_MNEMONIC_FONT_H
/* A localized Windows message font may be a bitmap face (including under
 * Wine). Use it whenever it has the operation's glyphs. */
typedef struct {
  HFONT editor, fallback[3];
} np_mnemonic_fonts;
static void np_mnemonic_fonts_open(np_mnemonic_fonts *fonts, HFONT editor) {
  fonts->editor = editor;
  LOGFONTW spec = {0};
  GetObjectW(editor, sizeof spec, &spec);
  static const WCHAR *const faces[] = {L"Segoe UI Symbol", L"DejaVu Sans", L"Cambria Math"};
  spec.lfCharSet = DEFAULT_CHARSET;
  spec.lfOutPrecision = OUT_TT_ONLY_PRECIS;
  for (unsigned i = 0; i < 3; i++) {
    lstrcpynW(spec.lfFaceName, faces[i], LF_FACESIZE);
    fonts->fallback[i] = CreateFontIndirectW(&spec);
  }
}
static bool np_mnemonic_covers(HDC dc, const WCHAR *text, int count) {
  WORD glyphs[256];
  if (count > 256 || GetGlyphIndicesW(dc, text, count, glyphs, GGI_MARK_NONEXISTING_GLYPHS) == GDI_ERROR)
    return false;
  bool raster = GetFontData(dc, 0, 0, NULL, 0) == GDI_ERROR;
  for (int i = 0; i < count; i++)
    if (!glyphs[i] || glyphs[i] == 0xffff || (raster && (text[i] > 255 || glyphs[i] == 0x1f)))
      return false;
  return true;
}
static void np_mnemonic_select(HDC dc, const np_mnemonic_fonts *fonts, const WCHAR *text, int count) {
  SelectObject(dc, fonts->editor);
  if (np_mnemonic_covers(dc, text, count))
    return;
  for (unsigned i = 0; i < 3; i++) {
    if (!fonts->fallback[i])
      continue;
    SelectObject(dc, fonts->fallback[i]);
    if (np_mnemonic_covers(dc, text, count))
      return;
  }
  SelectObject(dc, fonts->editor);
}
static void np_mnemonic_fonts_close(np_mnemonic_fonts *fonts) {
  for (unsigned i = 0; i < 3; i++)
    DeleteObject(fonts->fallback[i]);
}
#endif
