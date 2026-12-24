// SPDX-License-Identifier: GPL-2.0-or-later
#include "paper_window.h"
#include "main_window.h"
#include "face_widget.h"
#include "paper_font.h"
#include <QContextMenuEvent>
#include <QImage>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <cmath>

namespace npq {
PaperWindow::PaperWindow(FaceWidget *face, QWidget *parent) : QAbstractScrollArea(parent), face_(face) {
  setWindowFlag(Qt::Window);
  setWindowTitle(tr("Printer Paper"));
  resize(380, 600);
  viewport()->setAutoFillBackground(false);
  connect(&timer_, &QTimer::timeout, this, [this] { refresh(); });
  timer_.start(250);
}

npq_app *PaperWindow::app() const { return face_->app(); }

// The scroll range follows the roll; a window scrolled to the end stays at the end as lines arrive.
void PaperWindow::refresh() {
  npq_app *a = app();
  const int width = viewport()->width(), height = viewport()->height();
  QScrollBar *bar = verticalScrollBar();
  const int oldTotal = npq_paper_roll_pixels(seenLines_, seenWidth_ > 0 ? seenWidth_ : width);
  const bool atEnd = bar->value() >= std::max(0, oldTotal - seenHeight_);
  const unsigned lines = a ? npq_paper_lines(a) : 0, revision = a ? npq_paper_revision(a) : 0;
  const bool changed = a != seenApp_ || lines != seenLines_ || revision != seenRevision_ || width != seenWidth_ || height != seenHeight_;
  if (!changed) return;
  const int total = a ? npq_paper_roll_pixels(lines, width) : 0;
  const int max = std::max(0, total - height);
  int value = bar->value();
  if (a != seenApp_ || atEnd) value = max;
  else if (seenWidth_ > 0 && seenWidth_ != width) value = int(value * double(width) / seenWidth_ + .5);
  bar->setRange(0, max);
  bar->setPageStep(height);
  bar->setSingleStep(a ? std::max(1, npq_paper_line_pixels(width)) : 1);
  bar->setValue(std::min(value, max));
  seenApp_ = a; seenLines_ = lines; seenRevision_ = revision; seenWidth_ = width; seenHeight_ = height;
  viewport()->update();
}

// The picture is made for the screen's own pixels, as the paper on the face is: on a screen with a scale of 2 it has twice the
// dots each way (the roll's place and the scroll bar stay in logical pixels).
void PaperWindow::picture(QImage *image) {
  const double ratio = viewport()->devicePixelRatioF();
  const int width = int(std::lround(viewport()->width() * ratio)), height = int(std::lround(viewport()->height() * ratio));
  const int scroll = int(std::lround(verticalScrollBar()->value() * ratio));
  // The font's picture takes a moment to draw: it is kept until the roll, the size, the scroll or the style changes.
  npq_app *now = app();
  const bool font = now && MainWindow::paperFontDrawn(now);
  const QString key = QString("%1 %2 %3 %4 %5 %6 %7 %8").arg(width).arg(height).arg(scroll)
      .arg(now ? npq_paper_lines(now) : 0).arg(now ? npq_paper_revision(now) : 0).arg(MainWindow::bluePrint()).arg(font)
      .arg(quintptr(now));
  if (font && key == pictureKey_ && !picture_.isNull()) { *image = picture_; return; }
  struct Keep { PaperWindow *w; QImage *image; bool font; QString key; ~Keep() { if (font) { w->picture_ = *image; w->pictureKey_ = key; } else w->pictureKey_.clear(); } } keep{this, image, font, key};
  *image = QImage(width, height, QImage::Format_ARGB32);
  if (width <= 0 || height <= 0) return;
  if (npq_app *a = app()) {
    if (MainWindow::paperFontDrawn(a)) paperFontPicture(a, width, scroll, height, MainWindow::bluePrint(), image);
    else npq_paper_render(a, width, scroll, height, reinterpret_cast<uint32_t *>(image->bits()), MainWindow::bluePrint());
  }
  else image->fill(Qt::white);
  image->setDevicePixelRatio(ratio);
}

int PaperWindow::inkPixels() {
  refresh();
  QImage image;
  picture(&image);
  int ink = 0;
  for (int y = 0; y < image.height(); y++)
    for (int x = 0; x < image.width(); x++) if (image.pixel(x, y) != 0xffffffffu) ink++;
  return ink;
}

void PaperWindow::paintEvent(QPaintEvent *) {
  refresh();
  QImage image;
  picture(&image);
  QPainter p(viewport());
  p.drawImage(0, 0, image);
}

void PaperWindow::resizeEvent(QResizeEvent *e) {
  QAbstractScrollArea::resizeEvent(e);
  refresh();
}

// A click on the printed roll offers to tear it off (as on Windows).
void PaperWindow::mouseReleaseEvent(QMouseEvent *e) {
  npq_app *a = app();
  if (a && e->button() == Qt::LeftButton && npq_paper_lines(a) &&
      e->pos().y() + verticalScrollBar()->value() < npq_paper_roll_pixels(npq_paper_lines(a), viewport()->width()))
    emit tearRequested();
}

void PaperWindow::contextMenuEvent(QContextMenuEvent *e) { emit menuRequested(e->globalPos()); }
}  // namespace npq
