// SPDX-License-Identifier: GPL-2.0-or-later
#include "paper_font.h"
#include <QFile>
#include <QFont>
#include <QFontDatabase>
#include <QPainter>
#include <QTransform>
#include <QResource>
#include <cmath>

// Outside the namespace, as Q_INIT_RESOURCE needs.
static void initResource() { Q_INIT_RESOURCE(paper_font); }

namespace npq {
namespace {
QString family() {
  static const QString name = [] {
    initResource();
    QFile file(":/hpprinter/HPprinter.ttf");
    if (!file.open(QIODevice::ReadOnly)) return QString();
    const int id = QFontDatabase::addApplicationFontFromData(file.readAll());
    const QStringList families = id >= 0 ? QFontDatabase::applicationFontFamilies(id) : QStringList();
    return families.isEmpty() ? QString() : families.first();
  }();
  return name;
}

int lineRow(unsigned line) { return NPQ_PAPER_LEAD + int(line) * NPQ_PAPER_SLOT; }
int firstLine(double first) { return first <= NPQ_PAPER_LEAD ? 0 : int(first / NPQ_PAPER_SLOT) - 1; }

// The font's dots are smaller than the dot pitch, so its text reads lighter than the ROM rendering: each font-drawn cell's coverage is
// scaled so the cell carries the ink of the ROM rendering of that character (its dots times one dot's area).
void density(const npq_app *a, QVector<float> *cover, const PaperGeometry &g) {
  const unsigned lines = std::min(npq_paper_lines(a), 1024u);
  const uint8_t *tape = npq_paper_tape(a);
  const int w = g.width, h = g.height;
  for (int line = firstLine(g.first); line < int(lines); line++) {
    const double top = (lineRow(unsigned(line)) - g.first) * g.py;
    if (top >= h) break;
    if (top + 10 * g.py < 0) continue;
    npq_paper_cell cells[24];
    const int count = npq_paper_cells(a, unsigned(line), cells, 24);
    for (int i = 0; i < count; i++) {
      if (!cells[i].glyph || cells[i].glyph == ' ') continue;
      int dots = 0;
      for (int x = 0; x < 5; x++)
        for (int y = 0; y < 8; y++) dots += (tape[size_t(line) * NPQ_PAPER_COLUMNS + size_t(cells[i].column + x)] >> y) & 1;
      int x0 = int(std::lround((cells[i].column - 2) * g.px)), x1 = int(std::lround((cells[i].column + 5) * g.px));
      int y0 = int(std::floor(top + NPQ_PAPER_FEED * g.py)), y1 = int(std::ceil(top + NPQ_PAPER_SLOT * g.py));
      const bool clipped = y0 < 0 || y1 > h;
      x0 = std::max(x0, 0); y0 = std::max(y0, 0); x1 = std::min(x1, w); y1 = std::min(y1, h);
      if (clipped || x0 >= x1 || y0 >= y1) continue;   // a cell cut by the picture's edge keeps its coverage
      double have = 0;
      for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) have += (*cover)[y * w + x];
      const double want = dots * g.px * g.py;
      if (have <= 0 || want <= have) continue;
      double lo = 1, hi = 8;
      for (int k = 0; k < 24; k++) {
        const double gain = (lo + hi) / 2;
        double sum = 0;
        for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) sum += std::min(1.0, (*cover)[y * w + x] * gain);
        if (sum < want) lo = gain; else hi = gain;
      }
      for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) { float &c = (*cover)[y * w + x]; c = std::min(1.0f, c * float(lo)); }
    }
  }
}
}  // namespace

bool paperFontAvailable() { return !family().isEmpty(); }

bool paperFontCover(const npq_app *a, const PaperGeometry &g, bool withDots, QVector<float> *cover) {
  if (!a || family().isEmpty() || g.width <= 0 || g.height <= 0 || !npq_paper_tape(a)) return false;
  int S = 8;
  while (S > 2 && double(g.width) * g.height * S * S * 4 > 32e6) S--;
  QImage layer(g.width * S, g.height * S, QImage::Format_Grayscale8);
  layer.fill(255);
  const double px = S * g.px, py = S * g.py, sx = px / 107.0, sy = py / 86.0;   // the font's dot centres are 107 by 86 units apart
  const uint8_t *tape = npq_paper_tape(a);
  const unsigned lines = std::min(npq_paper_lines(a), 1024u);
  {
    QPainter p(&layer);
    p.setRenderHint(QPainter::TextAntialiasing, false);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::black);
    QFont font(family());
    font.setStyleStrategy(QFont::NoAntialias);
    font.setHintingPreference(QFont::PreferNoHinting);
    font.setPixelSize(std::max(1, int(std::lround(1024.0 * sy))));
    p.setFont(font);
    auto dot = [&](int col, int row, int lineTop) {
      p.drawRect(QRect(int(std::lround(col * px)), lineTop + int(std::lround(row * py)),
                       int(std::lround((col + 1) * px)) - int(std::lround(col * px)),
                       int(std::lround((row + 1) * py)) - int(std::lround(row * py))));
    };
    for (int line = firstLine(g.first); line < int(lines); line++) {
      const int lineTop = int(std::lround((lineRow(unsigned(line)) - g.first) * py));
      if (lineTop >= S * g.height) break;
      if (lineTop + 10 * py < 0) continue;
      const uint8_t *row = tape + size_t(line) * NPQ_PAPER_COLUMNS;
      npq_paper_cell cells[24];
      const int count = npq_paper_cells(a, unsigned(line), cells, 24);
      if (count < 0) {   // not text: the whole line as ROM dots
        if (withDots)
          for (int x = 0; x < NPQ_PAPER_COLUMNS; x++) for (int y = 0; y < 8; y++) if (row[x] & (1u << y)) dot(x, y + NPQ_PAPER_FEED, lineTop);
        continue;
      }
      p.save();
      p.setClipRect(QRect(0, lineTop + int(std::lround(NPQ_PAPER_FEED * py)), S * g.width,
                          int(std::lround(NPQ_PAPER_SLOT * py)) - int(std::lround(NPQ_PAPER_FEED * py))));
      for (int i = 0; i < count; i++) {
        const npq_paper_cell &cell = cells[i];
        if (cell.glyph == ' ') continue;
        if (!cell.glyph) {   // a pattern the font has no glyph for: its ROM dots
          if (withDots)
            for (int x = 0; x < 5; x++) for (int y = 0; y < 8; y++) if (row[cell.column + x] & (1u << y)) dot(cell.column + x, y + NPQ_PAPER_FEED, lineTop);
          continue;
        }
        const double x0 = (cell.column + 0.5) * px - 53.0 * sx;   // the font's column 0 centre on data column 0's centre
        const double baseline = lineTop + (NPQ_PAPER_FEED + 6.5) * py + 37.0 * sy;
        p.save();
        p.translate(x0, baseline);
        p.scale(sx / sy, 1.0);
        p.setPen(Qt::black);
        const char32_t glyph = cell.glyph;
        p.drawText(QPointF(0, 0), QString::fromUcs4(&glyph, 1));
        p.restore();
      }
      p.restore();
    }
  }
  cover->resize(g.width * g.height);
  for (int y = 0; y < g.height; y++)
    for (int x = 0; x < g.width; x++) {
      unsigned dark = 0;
      for (int j = 0; j < S; j++) {
        const uchar *rowBits = layer.constScanLine(y * S + j) + x * S;
        for (int i = 0; i < S; i++) dark += 255u - rowBits[i];
      }
      (*cover)[y * g.width + x] = float(dark / (255.0 * S * S));
    }
  density(a, cover, g);
  return true;
}

bool paperFontBand(const npq_app *a, unsigned first, int lines, int samples, uint8_t *out) {
  const int width = NPQ_PAPER_COLUMNS * samples, height = lines * NPQ_PAPER_SLOT * samples;
  const PaperGeometry g{width, height, double(samples), double(samples), double(lineRow(first))};
  QVector<float> cover;
  if (!paperFontCover(a, g, false, &cover)) return false;
  for (int i = 0; i < width * height; i++) out[i] = uint8_t(std::lround(std::min(1.0f, cover[i]) * 255.0f));
  return true;
}

static void mixInk(const QVector<float> &cover, int width, int height, QRgb paper, QRgb ink, QImage *image) {
  const int pr = qRed(paper), pg = qGreen(paper), pb = qBlue(paper), ir = qRed(ink), ig = qGreen(ink), ib = qBlue(ink);
  for (int y = 0; y < height; y++) {
    uint32_t *row = reinterpret_cast<uint32_t *>(image->scanLine(y));
    for (int x = 0; x < width; x++) {
      const double c = std::min(1.0f, cover[y * width + x]);
      row[x] = 0xff000000u | uint32_t(std::lround(pr + (ir - pr) * c)) << 16 | uint32_t(std::lround(pg + (ig - pg) * c)) << 8 |
               uint32_t(std::lround(pb + (ib - pb) * c));
    }
  }
}

void paperFontFacePaper(const npq_app *a, int width, int height, int rows, double first, bool blue, QImage *image) {
  *image = QImage(width, height, QImage::Format_ARGB32);
  image->fill(qRgb(255, 255, 248));
  if (width <= 0 || height <= 0 || rows <= 0) return;
  const PaperGeometry g{width, height, double(width) / NPQ_PAPER_COLUMNS, double(height) / rows, first};
  QVector<float> cover;
  if (!paperFontCover(a, g, true, &cover)) return;
  mixInk(cover, width, height, qRgb(255, 255, 248), blue ? qRgb(0x00, 0x00, 0x80) : qRgb(0x20, 0x20, 0x20), image);
}

void paperFontPicture(const npq_app *a, int width, int scroll, int height, bool blue, QImage *image) {
  *image = QImage(width, height, QImage::Format_ARGB32);
  image->fill(Qt::white);
  const double px = double(width) / NPQ_PAPER_COLUMNS;
  const PaperGeometry g{width, height, px, px, scroll / px};
  QVector<float> cover;
  if (!paperFontCover(a, g, true, &cover)) return;
  const int ir = blue ? 0x00 : 0, ig = blue ? 0x20 : 0, ib = blue ? 0xa0 : 0;
  for (int y = 0; y < height; y++) {
    uint32_t *row = reinterpret_cast<uint32_t *>(image->scanLine(y));
    for (int x = 0; x < width; x++) {
      const double c = std::min(1.0f, cover[y * width + x]);
      row[x] = 0xff000000u | uint32_t(std::lround(255 + (ir - 255) * c)) << 16 | uint32_t(std::lround(255 + (ig - 255) * c)) << 8 |
               uint32_t(std::lround(255 + (ib - 255) * c));
    }
  }
}
}  // namespace npq
