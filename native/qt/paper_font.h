// SPDX-License-Identifier: GPL-2.0-or-later
// The HP printer font (HPprinter.ttf, third_party/hpprinter) on the paper: Settings > Printer paper "HP printer font (smooth)".
// The font is a slanted 5x7 dot design; each glyph is laid onto the paper's dot grid, drawn several times larger without
// antialiasing and box filtered to exact coverage, then matched to the ROM dots' ink, as the Windows front end does.
#pragma once
#include <QImage>
#include <QVector>
#include "qt_bridge.h"

namespace npq {
struct PaperGeometry {
  int width, height;        // the picture, in pixels
  double px, py;            // pixels of one dot, across and down
  double first;             // the roll's dot row at the top of the picture (fractional)
};

bool paperFontAvailable();   // the embedded font loaded
// The ink coverage (0..1) of a picture of the paper in geometry g: text lines in the font, anything else as ROM dots when
// withDots. False when the font did not load.
bool paperFontCover(const npq_app *a, const PaperGeometry &g, bool withDots, QVector<float> *cover);
// The face's own paper (npq_paper_font_use): coverage bytes, samples pixels to a dot.
bool paperFontBand(const npq_app *a, unsigned first, int lines, int samples, uint8_t *cover);
// A picture of the visible paper: white paper, black or blue ink, the font where the style says so.
void paperFontPicture(const npq_app *a, int width, int scroll, int height, bool blue, QImage *image);
// The paper on a faceplate: width x height pixels showing `rows` dot rows of the roll from dot row `first`; cream paper.
void paperFontFacePaper(const npq_app *a, int width, int height, int rows, double first, bool blue, QImage *image);
}  // namespace npq
