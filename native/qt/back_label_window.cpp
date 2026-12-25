// SPDX-License-Identifier: GPL-2.0-or-later
#include "back_label_window.h"
#include "face_widget.h"
#include "settings.h"
#include <QGuiApplication>
#include <QPainter>
#include <QScreen>
#include <QSettings>
#include <cmath>

namespace npq {
namespace {
QSettings &store() {
  static QSettings s(npq::settingsFormat(), QSettings::UserScope, "nonpareil-plus", "nonpareil-plus");
  return s;
}
const QColor kBackground(0x1e, 0x1e, 0x1e);
}  // namespace

BackLabelWindow::BackLabelWindow(FaceWidget *face, QWidget *parent) : QWidget(parent, Qt::Window), face_(face) {
  setWindowTitle(tr("Back Label"));
  setMinimumSize(160, 120);
  setAttribute(Qt::WA_OpaquePaintEvent);
}

void BackLabelWindow::open() {
  npq_app *a = face_->app();
  if (!a || !npq_back_available(a)) return;
  model_ = npq_model(a);
  setWindowTitle(tr("Back Label"));
  const QByteArray saved = store().value(QString("backLabel/%1").arg(QString::fromUtf8(model_))).toByteArray();
  if (saved.isEmpty() || !restoreGeometry(saved)) {
    // The first time: as wide as the calculator's window for a wide label, as tall for a tall one, at the label's proportions and
    // never more than half the screen either way.
    int dw = 0, dh = 0;
    npq_back_size(a, false, &dw, &dh);
    const QSize have = parentWidget() ? parentWidget()->size() : QSize(600, 600);
    QSize size = dw >= dh ? QSize(have.width(), have.width() * dh / dw) : QSize(have.height() * dw / dh, have.height());
    if (QScreen *screen = QGuiApplication::primaryScreen()) {
      const QSize limit = screen->availableGeometry().size() / 2;
      const double shrink = qMin(1.0, qMin(double(limit.width()) / size.width(), double(limit.height()) / size.height()));
      size = QSize(int(size.width() * shrink), int(size.height() * shrink));
    }
    resize(size.expandedTo(minimumSize()));
  }
  show();
  raise();
  render();
}

void BackLabelWindow::refresh() {
  npq_app *a = face_->app();
  if (!isVisible()) return;
  if (!a || !npq_back_available(a)) { close(); return; }
  const QByteArray now = npq_model(a);
  if (now != model_) { remember(); model_ = now; shownFor_ = QSize(); }
  render();
  update();
}

void BackLabelWindow::render() {
  npq_app *a = face_->app();
  if (!a || !npq_back_available(a)) { image_ = QImage(); return; }
  // Drawn for the screen's own pixels, as the face is: on a screen with a scale of 2 the label has twice the dots each way.
  const double ratio = ratioForTest_ > 0 ? ratioForTest_ : devicePixelRatioF();
  const QSize device(int(std::lround(width() * ratio)), int(std::lround(height() * ratio)));
  if (shownFor_ == device && !image_.isNull()) return;
  int w = 0, h = 0;
  uint32_t *pixels = npq_back_render(a, device.width(), device.height(), &w, &h);
  if (!pixels) { image_ = QImage(); return; }
  image_ = QImage(reinterpret_cast<const uchar *>(pixels), w, h, w * 4, QImage::Format_ARGB32).copy();
  image_.setDevicePixelRatio(ratio);
  npq_free(pixels);
  shownFor_ = device;
}

void BackLabelWindow::paintEvent(QPaintEvent *) {
  render();
  QPainter p(this);
  p.fillRect(rect(), kBackground);
  if (!image_.isNull()) {
    const QSizeF shown = QSizeF(image_.size()) / image_.devicePixelRatio();
    p.drawImage(QPointF((width() - shown.width()) / 2, (height() - shown.height()) / 2), image_);
  }
}

int BackLabelWindow::inkPixels() const {
  int n = 0;
  for (int y = 0; y < image_.height(); y += 2)
    for (int x = 0; x < image_.width(); x += 2)
      if ((image_.pixel(x, y) & 0xffffff) != 0x1e1e1e) n++;
  return n;
}

void BackLabelWindow::showEvent(QShowEvent *e) { QWidget::showEvent(e); emit shownChanged(true); }
void BackLabelWindow::hideEvent(QHideEvent *e) { QWidget::hideEvent(e); emit shownChanged(false); }
void BackLabelWindow::resizeEvent(QResizeEvent *e) { QWidget::resizeEvent(e); render(); }
void BackLabelWindow::moveEvent(QMoveEvent *e) { QWidget::moveEvent(e); }
void BackLabelWindow::remember() {
  if (!model_.isEmpty() && isVisible()) store().setValue(QString("backLabel/%1").arg(QString::fromUtf8(model_)), saveGeometry());
}
void BackLabelWindow::closeEvent(QCloseEvent *e) { remember(); QWidget::closeEvent(e); }
}  // namespace npq
