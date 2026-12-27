// SPDX-License-Identifier: GPL-2.0-or-later
#include "face_widget.h"
#include "main_window.h"
#include "paper_font.h"
#include <cstring>
#include "host_keys.h"
#include <QEvent>
#include <QKeyEvent>
#include <QWindow>
#include <QContextMenuEvent>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QFontDatabase>
#include <QRawFont>
#include <QPainter>
#include <QScreen>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>

namespace npq {
FaceWidget::FaceWidget(QWidget *parent) : QWidget(parent) {
  setFocusPolicy(Qt::StrongFocus);
  setAttribute(Qt::WA_OpaquePaintEvent);
  setMouseTracking(true);   // the pointer is a hand over a key
  settleFit_.setSingleShot(true);
  connect(&settleFit_, &QTimer::timeout, this, [this] {
    liveResize_ = false;
    fitToWidget(true);
  });
}

FaceWidget::~FaceWidget() {
  npq_scaler_free(scaler_);
  if (app_) npq_close(app_);
  npq_band_free(band_);
}

bool FaceWidget::open(const QString &kml, QString *error) {
  npq_app *next = npq_open(kml.toUtf8().constData());
  if (!next) {
    if (error) *error = QString::fromUtf8(npq_open_error());
    return false;
  }
  if (error) error->clear();
  return adopt(next);   // false without an error: the user kept the calculator that is open
}

bool FaceWidget::adopt(npq_app *next) {
  if (app_ && mayClose && !mayClose()) {
    npq_close(next);
    return false;
  }
  if (app_) {
    emit closing();
    npq_close(app_);
  }
  app_ = next;
  down_.clear();
  designWidth_ = npq_width(app_);
  designHeight_ = npq_height(app_);
  zoom_ = 1.0;
  fitToWidget();
  emit faceChanged();
  return true;
}

void FaceWidget::grab() {
  const int w = npq_width(app_), h = npq_height(app_);
  // The core's 0xAARRGGBB words are Qt's ARGB32; copy, since the core reuses its buffer.
  image_ = QImage(reinterpret_cast<const uchar *>(npq_pixels(app_)), w, h, w * 4, QImage::Format_ARGB32).copy();
  image_.setDevicePixelRatio(ratio());
  revision_++;
}

void FaceWidget::syncDesign() {
  int w = 0, h = 0;
  if (app_ && npq_shown_design_size(app_, &w, &h)) { designWidth_ = w; designHeight_ = h; updateGeometry(); }
}

bool FaceWidget::selectSkin(const QString &kml, QString *error) {
  if (!app_) return false;
  char problem[512] = "";
  if (!npq_select_skin(app_, kml.toUtf8().constData(), problem, sizeof problem)) {
    if (error) *error = QString::fromUtf8(problem);
    return false;
  }
  down_.clear();
  designWidth_ = npq_width(app_);
  designHeight_ = npq_height(app_);
  zoom_ = 1.0;
  npq_draw(app_);
  updateGeometry();   // the window is sized from the new face's size
  fitToWidget();
  emit faceChanged();
  return true;
}

// An adaptive face is painted again at the size the widget has, in device pixels; a bitmap skin keeps its
// own pixels and is scaled when painted.
void FaceWidget::fitToWidget(bool followDesign) {
  if (!app_) return;
  settleFit_.stop();
  liveResize_ = false;
  fittedRatio_ = ratio();
  if (npq_adaptive(app_)) {
    // Keep Proportions holds the orientation now showing: the widget may be resized to the other shape for a
    // moment (the snap comes after), and that must not turn the face. Qt can resize this widget before the
    // window's own resize event, so the hold is here rather than in MainWindow::resizeEvent.
    // Maximized or full screen, the face is the one that fills the window better, as in the Windows program.
    auto *win = qobject_cast<MainWindow *>(window());
    const char heldLock = npq_orientation_lock(app_);
    if (letterbox_ && !heldLock && win && win->shapeTurnsFace() && npq_has_two_orientations(app_)) {
      // The two designs need not be quarter turns of one another (e.g. DM Style).
      const auto area = [this](int w, int h) {
        const QSizeF fit = QSizeF(w, h).scaled(size(), Qt::KeepAspectRatio);
        return fit.width() * fit.height();
      };
      int dw, dh, aw, ah;
      if (npq_shown_design_size(app_, &dw, &dh) && npq_alt_design_size(app_, &aw, &ah) && area(aw, ah) > area(dw, dh)) {
        npq_set_orientation_lock(app_, npq_shown_orientation(app_) == 'P' ? 'L' : 'P');
        npq_fit(app_, int(std::lround(width() * ratio())), int(std::lround(height() * ratio())));
        npq_set_orientation_lock(app_, 0);
      }
      if (npq_shown_design_size(app_, &dw, &dh)) { designWidth_ = dw; designHeight_ = dh; }
    }
    const bool holdShown = win && win->proportionsHeld() && !allowOrientationTurn_ && npq_has_two_orientations(app_) && !heldLock;
    if (holdShown) npq_set_orientation_lock(app_, npq_shown_orientation(app_));
    // A face that stretches freely is asked for the widget's own size (what it drew last decides nothing here).
    const QRect box = faceRect();
    const int w = int(std::lround(box.width() * ratio())), h = int(std::lround(box.height() * ratio()));
    if (w > 0 && h > 0 && (w != npq_width(app_) || h != npq_height(app_))) {
      if (letterbox_ || box != rect()) npq_fit(app_, w, h);          // kept in its proportions: the core fits the face inside the box
      else npq_fit_stretched(app_, w, h);           // stretched: the faceplate is drawn at the widget's own size, not resampled
    }
    if (holdShown) npq_set_orientation_lock(app_, 0);
    if (qEnvironmentVariableIntValue("NPQ_DEBUG_RESIZE"))
      std::fprintf(stderr, "NPQ_DEBUG_RESIZE: face asked %dx%d (widget %dx%d, ratio %.2f), the core drew %dx%d\n", w, h, width(), height(), ratio(),
                   npq_width(app_), npq_height(app_));
    // The face shown may be the other orientation's: its design size is what the proportions to keep come from.
    int dw = 0, dh = 0;
    if (followDesign && npq_shown_design_size(app_, &dw, &dh)) { designWidth_ = dw; designHeight_ = dh; }
  }
  grab();
  update();
  if (width() > 0 && height() > 0) fittedOnce_ = true;
}

void FaceWidget::setZoom(double zoom) {
  zoom_ = zoom;
  if (!app_) return;
  updateGeometry();
}

// The face at 1x, the Windows rule (aspect_sizing.h's np_one_x_scale): the longest side of the whole face is 600 logical pixels (300 for
// the HP-01), so a zoom means the same on both. Qt's logical pixels are already the screen's scale, as Windows' are at 96 dpi.
QSizeF FaceWidget::oneX() const {
  if (!app_ || designWidth_ <= 0 || designHeight_ <= 0) return QSizeF(320, 480);
  const double longest = std::max(designWidth_, designHeight_);
  const double target = std::strcmp(npq_model(app_), "01") == 0 ? 300.0 : 600.0;
  return QSizeF(designWidth_ * target / longest, designHeight_ * target / longest);
}

QSize FaceWidget::sizeHint() const {
  if (!app_) return QSize(320, 480);
  const QSizeF one = oneX();
  return QSize(int(std::lround(one.width() * zoom_)), int(std::lround(one.height() * zoom_)));
}

void FaceWidget::step(double seconds) {
  if (!app_) return;
  npq_tick(app_, seconds);
  // On a screen of another scale (the window was moved there, or the screen's scale was changed) the face is drawn again for it:
  // the widget's size in logical pixels is the same, so no resize says so.
  if (ratio() != fittedRatio_) { npq_draw(app_); fitToWidget(); }
  else if (npq_draw(app_)) { grab(); update(); }
}

void FaceWidget::refresh() {
  if (!app_) return;
  npq_draw(app_);
  fitToWidget();
}

void FaceWidget::setLetterbox(bool on) {
  if (letterbox_ == on) return;
  letterbox_ = on;
  fitToWidget(true);
}

void FaceWidget::setSizing(bool on, bool right, bool bottom) {
  if (sizing_ == on && (!on || (right_ == right && bottom_ == bottom))) return;
  const QRect was = faceRect();
  sizing_ = on;
  right_ = right;
  bottom_ = bottom;
  if (faceRect() == was) return;
  if (on) update(); else fitToWidget(true);
}

// Where the face is: the one rectangle the face is drawn in and the pointer is read in, so a key is always where it is drawn.
// The face is as large as fits the widget with its own proportions, centered, never cropped; the rest of the widget is margin.
// A face that fills the widget (an adaptive face drawn at the widget's own size) has no margin.
QRect FaceWidget::faceRect() const {
  if (!app_ || designWidth_ <= 0 || designHeight_ <= 0) return rect();
  // An adaptive face that does not keep its proportions (Keep Proportions off) fills the window, stretched if the core's layout
  // stopped short of its shape, as the Windows window paints the core's picture into the whole client area; no margin.
  if (!letterbox_ && !sizing_ && npq_adaptive(app_)) return rect();
  // The face that keeps its proportions (a bitmap face, or a boxed or kept adaptive one) is drawn as large as fits, centered.
  const double bw = designWidth_, bh = designHeight_;
  const double scale = std::min(double(width()) / bw, double(height()) / bh);
  const int w = std::max(1, int(std::lround(bw * scale))), h = std::max(1, int(std::lround(bh * scale)));
  const int slack = sizing_ ? 3 : 1;   // the window manager that holds the proportions rounds its own way: no strip that comes and goes
  if (std::abs(w - width()) <= slack && std::abs(h - height()) <= slack) return rect();
  if (sizing_) return QRect(right_ ? width() - w : 0, bottom_ ? height() - h : 0, w, h);
  return QRect((width() - w) / 2, (height() - h) / 2, w, h);
}

void FaceWidget::setTransparentMargins(bool on) {
  if (transparent_ == on) return;
  transparent_ = on;
  setAttribute(Qt::WA_OpaquePaintEvent, !on);
  update();
}

// The pixels of the face that are not fully transparent. The shape is read again only when it can have changed: another size, place or
// look (a sparse sample of the picture's alpha tells), not for every change of the display.
void FaceWidget::updateShape(const QRect &box) {
  quint64 sample = 1469598103934665603ULL;
  for (int y = 0; y < image_.height(); y += 7)
    for (int x = 0; x < image_.width(); x += 5) sample = (sample ^ qAlpha(image_.pixel(x, y))) * 1099511628211ULL;
  // The core's layout serial changes with every layout it makes (another calculator, a variant, a turn, compact, a zoom), so a shape
  // can never outlive the look it was read from, whatever the sample of the picture says.
  const QString key = QString("%1x%2 %3,%4 %5x%6 %7 %8 %9").arg(width()).arg(height()).arg(box.x()).arg(box.y()).arg(image_.width())
      .arg(image_.height()).arg(sample).arg(npq_layout_serial(app_)).arg(quintptr(app_));
  if (key == shapeKey_) return;
  shapeKey_ = key;
  // The window's shape is in logical pixels: a face drawn for a screen of a larger scale has more dots than that.
  const QImage shown = image_.size() == box.size() ? image_ : image_.scaled(box.size(), Qt::IgnoreAspectRatio, Qt::FastTransformation);
  QVector<QRect> runs;   // one rectangle for each run of covered pixels in a row
  for (int y = 0; y < shown.height(); y++) {
    const QRgb *row = reinterpret_cast<const QRgb *>(shown.constScanLine(y));
    for (int x = 0; x < shown.width();) {
      if (!qAlpha(row[x])) { x++; continue; }
      const int from = x;
      while (x < shown.width() && qAlpha(row[x])) x++;
      runs.append(QRect(from, y, x - from, 1));
    }
  }
  QRegion covered;
  covered.setRects(runs.constData(), runs.size());
  covered.translate(box.topLeft());
  emit shapeChanged(covered);
}

void FaceWidget::paintEvent(QPaintEvent *) {
  QPainter p(this);
  if (transparent_) {   // transparent where there is no face, and where the face itself is (a shaped one)
    p.setCompositionMode(QPainter::CompositionMode_Source);
    p.fillRect(rect(), Qt::transparent);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);
  } else {
    p.fillRect(rect(), Qt::black);
  }
  if (!app_ || image_.isNull()) return;
  const QRect box = faceRect();
  if (reportShape_) updateShape(box);
  if (box.size() == image_.size() / image_.devicePixelRatio()) {
    p.drawImage(box.topLeft(), image_);
  } else if (liveResize_) {
    // A live resize stretches the last raster; the sharp size is drawn once the size settles.
    p.setRenderHint(QPainter::SmoothPixmapTransform, scaling_ != 2);
    p.drawImage(QRectF(box), image_);
  } else {
    // Settings > Smooth scaling, as on Windows: a whole-number multiple is replicated exactly; Lanczos uses the core's resampler;
    // Halftone is the toolkit's smooth filter; Nearest neighbor is none.
    const QSize logical = image_.size() / image_.devicePixelRatio();
    const bool whole = box.width() >= logical.width() && box.height() >= logical.height() && box.width() % logical.width() == 0 &&
                       box.height() % logical.height() == 0;
    const qreal ratio = devicePixelRatioF();
    const int ow = int(std::lround(box.width() * ratio)), oh = int(std::lround(box.height() * ratio));
    bool done = false;
    if (scaling_ == 0 && !whole && ow > 0 && oh > 0) {
      if (!scaler_) scaler_ = npq_scaler_new();
      if (const uint32_t *scaled = npq_scale(scaler_, reinterpret_cast<const uint32_t *>(image_.constBits()), image_.width(),
                                             image_.height(), revision_, ow, oh)) {
        QImage out(reinterpret_cast<const uchar *>(scaled), ow, oh, ow * 4, QImage::Format_ARGB32);
        out.setDevicePixelRatio(ratio);
        p.drawImage(box.topLeft(), out);
        done = true;
      }
    }
    if (!done) {
      p.setRenderHint(QPainter::SmoothPixmapTransform, scaling_ == 1 && !whole);
      p.drawImage(QRectF(box), image_);
    }
  }
  paintFacePaper(p, box);
  paintCardBand(p, box);
}

// Where the core baked its dot paper into the face, the font's own picture goes over it (as on Windows): the same rectangle, the visible rows
// of the roll, cream paper. Kept until the roll, the size or the style changes.
void FaceWidget::paintFacePaper(QPainter &p, const QRect &box) {
  if (!app_ || !MainWindow::paperFontDrawn(app_)) return;
  int rect[4], rows = 0;
  double first = 0;
  if (!npq_face_paper(app_, rect, &rows, &first)) return;
  const double r = ratio(), sx = box.width() / double(std::max(1, npq_width(app_))), sy = box.height() / double(std::max(1, npq_height(app_)));
  const int left = box.x() + int(std::lround(rect[0] * sx)), top = box.y() + int(std::lround(rect[1] * sy));
  const int right = box.x() + int(std::lround((rect[0] + rect[2]) * sx)), bottom = box.y() + int(std::lround((rect[1] + rect[3]) * sy));
  const int pw = right - left, ph = bottom - top;
  if (pw <= 0 || ph <= 0) return;
  const int full = std::min(ph, int(std::lround(double(rows) * pw / NPQ_PAPER_COLUMNS)));   // one dot is as wide as it is tall; the last row may be cut
  const int pwD = int(std::lround(pw * r)), fullD = int(std::lround(full * r));
  const QString key = QString("%1 %2 %3 %4 %5 %6 %7").arg(pwD).arg(fullD).arg(rows).arg(first).arg(npq_paper_revision(app_)).arg(npq_paper_lines(app_)).arg(MainWindow::bluePrint());
  if (key != facePaperKey_ || facePaper_.isNull()) {
    paperFontFacePaper(app_, pwD, fullD, rows, first, MainWindow::bluePrint(), &facePaper_);
    facePaper_.setDevicePixelRatio(r);
    facePaperKey_ = key;
  }
  p.save();
  p.setClipRect(QRect(left, top, pw, ph));
  p.drawImage(left, bottom - full, facePaper_);
  p.restore();
}

// The band is a layer of the face's own size and place: the picture the core's drawing makes (card_vector.c, the same one Windows,
// the web and Android show), or the card's lettering as text when it has no drawing or was clicked over to it. Cut to the card's
// outline and the holder's opening by the core.
void FaceWidget::paintCardBand(QPainter &p, const QRect &box) {
  bandRect_ = QRect();
  if (!band_) band_ = npq_band_new();
  if (!band_ || !npq_band_revision(app_)) return;   // no card: nothing to open the cards folder for
  npq_band_info info;
  if (!npq_band_info_get(band_, app_, cards_ ? cards_() : nullptr, &info)) return;
  const double r = ratio();
  const int cx = int(std::lround(box.x() * r)), cy = int(std::lround(box.y() * r));
  const int cw = int(std::lround(box.width() * r)), ch = int(std::lround(box.height() * r));
  const double sx = cw / double(std::max(1, npq_width(app_))), sy = ch / double(std::max(1, npq_height(app_)));
  const int bx = cx + int(std::lround(info.band[0] * sx)), by = cy + int(std::lround(info.band[1] * sy));
  const int bw = cx + int(std::lround((info.band[0] + info.band[2]) * sx)) - bx, bh = cy + int(std::lround((info.band[1] + info.band[3]) * sy)) - by;
  if (bw < 2 || bh < 2) return;
  const int content[4] = {cx, cy, cw, ch}, band[4] = {bx, by, bw, bh};
  bandLabels_.clear();
  for (int i = 0; i < 5; i++) bandLabels_ << QString::fromUtf8(info.labels[i]);
  const QString key = QString("%1/%2/%3x%4+%5+%6/%7x%8/%9").arg(qulonglong(npq_band_revision(app_))).arg(info.show_text).arg(cw).arg(ch).arg(bx).arg(by).arg(bw).arg(bh).arg(r);
  if (key != bandKey_) {
    QImage img(bw, bh, QImage::Format_ARGB32_Premultiplied);
    bandText_ = !(info.has_picture && !info.show_text && npq_band_picture(band_, app_, &info, content, band, reinterpret_cast<uint32_t *>(img.bits())));
    if (bandText_) {
      img.fill(QColor::fromRgb(npq_card_stock_color()));
      paintBandText(img, info, content, band);
      if (!npq_band_text_finish(band_, app_, &info, content, band, reinterpret_cast<uint32_t *>(img.bits()))) return;
    }
    img.setDevicePixelRatio(r);
    bandImage_ = img;
    bandKey_ = key;
  }
  bandRect_ = QRect(int(std::lround(bx / r)), int(std::lround(by / r)), int(std::lround(bw / r)), int(std::lround(bh / r)));
  p.drawImage(QPointF(bx / r, by / r), bandImage_);
}

static constexpr int npq_runs_max = 8;
QStringList FaceWidget::cardTextFamilies() {
  static QStringList families;
  if (families.isEmpty()) {
    families << QFontDatabase::systemFont(QFontDatabase::GeneralFont).family();
    size_t size = 0;
    const unsigned char *data = npq_card_font_heros(&size);
    const int id = QFontDatabase::addApplicationFontFromData(QByteArray(reinterpret_cast<const char *>(data), qsizetype(size)));
    if (id >= 0) families << QFontDatabase::applicationFontFamilies(id);
  }
  return families;
}

bool FaceWidget::cardTextCovers(char32_t character) {
  for (const QString &family : cardTextFamilies()) {
    QFont font(family);
    font.setPixelSize(16);
    if (QRawFont::fromFont(font).supportsCharacter(character)) return true;
  }
  return false;
}

namespace {
struct TextFont { QFont font; };
bool measureText(void *context, const char *text, int px, npq_text_metrics *out) {
  QFont font = static_cast<TextFont *>(context)->font;
  font.setPixelSize(std::max(1, px));
  const QFontMetricsF m(font);
  const QString s = QString::fromUtf8(text);
  const double advance = m.horizontalAdvance(s);
  *out = {advance, -1.0, advance + 1.0, m.ascent(), m.descent(), m.lineSpacing()};
  return true;
}
}  // namespace

// The card as lettering (a card with no drawing, or clicked over to its text): the title and its printed name, then the five key
// labels, laid out by card_text.c as on Windows.
void FaceWidget::paintBandText(QImage &img, const npq_band_info &info, const int content[4], const int band[4]) {
  QPainter q(&img);
  q.setRenderHint(QPainter::TextAntialiasing);
  const double sx = content[2] / double(std::max(1, npq_width(app_))), sy = content[3] / double(std::max(1, npq_height(app_)));
  const auto local = [&](const int rc[4]) {
    const int x0 = content[0] + int(std::lround(rc[0] * sx)) - band[0], y0 = content[1] + int(std::lround(rc[1] * sy)) - band[1];
    const int x1 = content[0] + int(std::lround((rc[0] + rc[2]) * sx)) - band[0], y1 = content[1] + int(std::lround((rc[1] + rc[3]) * sy)) - band[1];
    return QRect(x0, y0, x1 - x0, y1 - y0);
  };
  TextFont tf;
  tf.font = QFont();
  tf.font.setFamilies(cardTextFamilies());
  QRect title = local(info.title);
  const int size = title.height();
  const int pad = size >= 12 ? 1 : 0;
  title.adjust(0, pad, 0, -pad);
  const QString name = QString::fromUtf8(info.title_text).replace(QChar(0x2192), QChar(0xE108)), id = *info.name ? QString("[%1]").arg(QString::fromUtf8(info.name)) : QString();
  int px = std::max(1, size);
  for (; px > 1; px--) {   // the largest font whose line fits the title's height and the printed name in full
    QFont f = tf.font;
    f.setPixelSize(px);
    const QFontMetrics m(f);
    if (m.height() <= title.height() && m.horizontalAdvance(id) <= title.width()) break;
  }
  QFont heading = tf.font;
  heading.setPixelSize(px);
  q.setFont(heading);
  q.setPen(Qt::white);
  const QFontMetrics hm(heading);
  const int idWidth = hm.horizontalAdvance(id);
  QRect idCell = title, nameCell = title;
  idCell.setLeft(title.right() + 1 - idWidth);
  nameCell.setRight(idCell.left() - 3);
  q.drawText(idCell, Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine, id);
  if (nameCell.width() > 0)
    q.drawText(nameCell, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, hm.elidedText(name, Qt::ElideRight, nameCell.width()));
  const int labelSize = std::max(1, size * 3 / 4);
  for (int i = 0; i < 5; i++) {
    const QRect cell = local(info.label[i]);
    if (!*info.labels[i]) continue;
    npq_text_run runs[npq_runs_max];
    int fontPx = 0;
    const QByteArray label = QString::fromUtf8(info.labels[i]).replace(QChar(0x2192), QChar(0xE108)).toUtf8();   // the drawn card's arrow
    const int n = npq_card_text_runs(label.constData(), cell.x(), cell.y(), cell.width(), cell.height(), labelSize, measureText, &tf, runs, npq_runs_max, &fontPx);
    QFont f = tf.font;
    f.setPixelSize(std::max(1, fontPx));
    q.save();
    q.setClipRect(cell);
    q.setFont(f);
    for (int k = 0; k < n; k++) {
      q.setPen(runs[k].gold ? QColor::fromRgb(npq_card_gold_color()) : QColor(Qt::white));
      q.drawText(QPointF(runs[k].x, runs[k].baseline), QString::fromUtf8(runs[k].text));
    }
    q.restore();
  }
}

bool FaceWidget::clickCardBand(const QPoint &widgetPoint) {
  if (!app_ || !band_) return false;
  if (!npq_band_revision(app_)) return false;
  npq_band_info info;
  if (!npq_band_info_get(band_, app_, cards_ ? cards_() : nullptr, &info)) return false;
  const QPoint core = toCore(widgetPoint);
  if (!npq_band_click(band_, &info, core.x(), core.y())) return false;
  bandKey_.clear();
  update();
  return true;
}

bool FaceWidget::resizeTurnsFace() const {
  if (!app_ || !npq_has_two_orientations(app_) || npq_orientation_lock(app_) || width() < 1 || height() < 1) return false;
  auto *win = qobject_cast<MainWindow *>(window());
  if (win && win->proportionsHeld() && !allowOrientationTurn_) return false;
  const char shown = npq_shown_orientation(app_);
  const char want = width() >= height() ? 'L' : 'P';
  return shown && shown != want;
}

void FaceWidget::resizeEvent(QResizeEvent *e) {
  QWidget::resizeEvent(e);
  const bool burst = sinceResize_.isValid() && sinceResize_.elapsed() < burstMs_;
  sinceResize_.start();
  const bool held = QGuiApplication::mouseButtons() != Qt::NoButton;   // seldom under X11 or Wayland, where the window manager has the mouse in a drag
  // Re-rasterizing the vector face at every intermediate size is what made a drag sluggish, and more so as the
  // window grew. While the size is still changing, Qt scales the last raster; the core draws the settled size.
  if (app_ && npq_adaptive(app_) && fittedOnce_ && !image_.isNull() && !resizeTurnsFace() &&
      e->oldSize().width() > 0 && e->oldSize().height() > 0 && (held || burst || liveResize_)) {
    liveResize_ = true;
    settleFit_.start(120);
    update();
    return;
  }
  fitToWidget(true);
  // Counted from the end of the drawing, and longer when that was slow: the next size of a drag has waited for it.
  burstMs_ = std::max<qint64>(80, sinceResize_.restart());
}

// Widget coordinates to the core's: its pixels are device pixels of the shown face.
QPoint FaceWidget::toCore(const QPointF &p) const {
  if (!app_) return QPoint();
  const QRect box = faceRect();
  const double sx = double(npq_width(app_)) / std::max(1, box.width());
  const double sy = double(npq_height(app_)) / std::max(1, box.height());
  return QPoint(int(std::lround((p.x() - box.x()) * sx)), int(std::lround((p.y() - box.y()) * sy)));
}

// The point on the face in the core's coordinates, or (-1, -1) when it is off the face.
QPoint FaceWidget::onFace(const QPointF &pos) const {
  const QRect box = faceRect();
  if (pos.x() < box.left() || pos.y() < box.top() || pos.x() >= box.left() + box.width() || pos.y() >= box.top() + box.height())
    return QPoint(-1, -1);
  return toCore(pos);
}

// NPQ_DEBUG_MOVE=1 prints what happens when a press tries to take hold of the window.
static bool debugMove() { return qEnvironmentVariableIntValue("NPQ_DEBUG_MOVE") != 0; }

bool FaceWidget::dragStartsMove(const QPointF &pos) const {
  if (!app_) return false;
  const QPoint p = onFace(pos);
  if (p.x() < 0) return false;
  if (npq_skin_drag(app_, p.x(), p.y())) return true;
  return dragAnywhere_ && !npq_skin_control(app_, p.x(), p.y()) && !npq_hover_control(app_, p.x(), p.y());
}

void FaceWidget::setFrameless(bool on) {
  frameless_ = on;
  if (!on) unsetCursor();
}

Qt::Edges FaceWidget::edgesAt(const QPointF &p) const {
  if (!frameless_ || window()->isMaximized() || window()->isFullScreen()) return {};
  const int grip = 6;
  Qt::Edges edges;
  if (p.x() < grip) edges |= Qt::LeftEdge;
  if (p.x() >= width() - grip) edges |= Qt::RightEdge;
  if (p.y() < grip) edges |= Qt::TopEdge;
  if (p.y() >= height() - grip) edges |= Qt::BottomEdge;
  return edges;
}

void FaceWidget::mousePressEvent(QMouseEvent *e) {
  if (!app_ || e->button() != Qt::LeftButton) return;
  emit userInput();
  if (const Qt::Edges edges = edgesAt(e->position())) {   // the window's own edge: size it, as a frame would let you
    QWindow *handle = window()->windowHandle();
    if (handle && handle->startSystemResize(edges)) return;
  }
  // A window with no title bar (Wayland has none to give, and a Qt on XWayland may have none either) is moved by
  // dragging the display glass, as on Windows. The compositor takes the move only from the press, which carries the
  // serial it checks, so it is asked for here, on the press, on every platform (it works through the window manager
  // on X11 too).
  if (dragStartsMove(e->position())) {
    QWindow *handle = window()->windowHandle();
    const bool started = handle && handle->startSystemMove();
    if (debugMove())
      std::fprintf(stderr, "NPQ_DEBUG_MOVE: press on the face at (%.0f, %.0f), platform '%s', window handle %s, startSystemMove %s\n",
                   e->position().x(), e->position().y(), qPrintable(QGuiApplication::platformName()), handle ? "yes" : "no",
                   started ? "accepted" : "refused");
    if (started) return;
  } else if (debugMove()) {
    std::fprintf(stderr, "NPQ_DEBUG_MOVE: press on the face at (%.0f, %.0f), platform '%s': not on the display glass%s\n",
                 e->position().x(), e->position().y(), qPrintable(QGuiApplication::platformName()),
                 dragAnywhere_ ? " or a part of the face that is not a key" : "");
  }
  if (onFace(e->position()).x() < 0) return;   // the transparent margin of a boxed face takes no clicks
  if (clickCardBand(e->position().toPoint())) return;
  const QPoint p = toCore(e->position());
  pressing_ = true;
  npq_input_time(app_, double(e->timestamp()));
  npq_pointer(app_, p.x(), p.y(), true);
  setFocus();
}

// Held and moved: a switch slides (the core decides how far counts), a key dragged off stays down.
void FaceWidget::mouseMoveEvent(QMouseEvent *e) {
  if (!app_) return;
  const QPoint p = toCore(e->position());
  const Qt::Edges edges = pressing_ ? Qt::Edges() : edgesAt(e->position());
  if (edges) {   // a frameless window's edge: the pointer says it can be sized from here
    const bool diagonal = (edges & (Qt::LeftEdge | Qt::RightEdge)) && (edges & (Qt::TopEdge | Qt::BottomEdge));
    setCursor(diagonal ? ((edges.testFlag(Qt::LeftEdge) == edges.testFlag(Qt::TopEdge)) ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor)
                       : (edges & (Qt::LeftEdge | Qt::RightEdge)) ? Qt::SizeHorCursor : Qt::SizeVerCursor);
  } else {
    setCursor(onFace(e->position()).x() >= 0 && npq_hover_control(app_, p.x(), p.y()) ? Qt::PointingHandCursor : Qt::ArrowCursor);
  }
  if (pressing_ && (e->buttons() & Qt::LeftButton)) {
    const QPoint at = onFace(e->position());
    npq_pointer_move(app_, at.x(), at.y());
  }
}

void FaceWidget::mouseReleaseEvent(QMouseEvent *e) {
  if (!app_ || e->button() != Qt::LeftButton || !pressing_) return;
  pressing_ = false;
  npq_pointer_release(app_);
}

// Right-click anywhere on the face but a key opens the menus, so a hidden menu bar is never a dead end.
void FaceWidget::contextMenuEvent(QContextMenuEvent *e) {
  if (!app_) return;
  const QPoint p = onFace(e->pos());
  if (p.x() >= 0 && npq_skin_control(app_, p.x(), p.y())) return;
  emit contextMenuAt(e->globalPos());
}

// The speed hold, as on Windows (the View menu names it): F12 runs the calculator at 16 times its speed while it is held.
// True when the key was the hold's and is no key of the calculator.
bool FaceWidget::speedHoldKey(const QKeyEvent *e, bool down) {
  if (e->key() != Qt::Key_F12) return false;
  if (holdF12_ != down) emit speedHold(holdF12_ = down);
  return true;
}

#ifdef Q_OS_MACOS
bool FaceWidget::event(QEvent *e) {
  // Qt takes Tab for moving the focus unless the widget handles it here. The calculator uses Tab as shift.
  if (e->type() == QEvent::KeyPress || e->type() == QEvent::KeyRelease) {
    auto *key = static_cast<QKeyEvent *>(e);
    if (key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab) {
      if (e->type() == QEvent::KeyPress) keyPressEvent(key);
      else keyReleaseEvent(key);
      return true;
    }
  }
  return QWidget::event(e);
}
#endif

void FaceWidget::keyPressEvent(QKeyEvent *e) {
  if (!app_ || e->isAutoRepeat()) { e->accept(); return; }
  if (speedHoldKey(e, true)) { e->accept(); return; }
  const int host = hostKey(e, npq_is_hp75(app_));
  if (!host) { QWidget::keyPressEvent(e); return; }
  emit userInput();
  const int source = keySource(e);
  down_.insert(source, host);
  npq_input_time(app_, double(e->timestamp()));
  npq_key(app_, source, host, true);
  e->accept();
}

void FaceWidget::keyReleaseEvent(QKeyEvent *e) {
  if (!app_ || e->isAutoRepeat()) { e->accept(); return; }
  if (speedHoldKey(e, false)) { e->accept(); return; }
  const int source = keySource(e);
#ifdef Q_OS_MACOS
  if (e->key() == Qt::Key_CapsLock && npq_is_hp75(app_)) {
    // A release is the second toggle on macOS. Send LOCK as a separate stroke.
    if (down_.remove(source)) npq_key_release(app_, source);
    npq_key(app_, source, hostKey(e, true), true);
    npq_key_release(app_, source);
    e->accept();
    return;
  }
#endif
  if (down_.remove(source)) npq_key_release(app_, source);
  else QWidget::keyReleaseEvent(e);
}

// A key released while another window has the focus never reaches us: let go of all of them.
void FaceWidget::focusOutEvent(QFocusEvent *e) {
  if (app_) {
    for (auto it = down_.cbegin(); it != down_.cend(); ++it) npq_key_release(app_, it.key());
    if (e->reason() == Qt::ActiveWindowFocusReason) { npq_release(app_); pressing_ = false; }   // the mouse's too
  }
  down_.clear();
  if (holdF12_) emit speedHold(false);
  holdF12_ = false;
  QWidget::focusOutEvent(e);
}
}  // namespace npq
