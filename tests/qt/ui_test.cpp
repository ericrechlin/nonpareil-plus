// SPDX-License-Identifier: GPL-2.0-or-later
// Headless tests of the Qt front end (QT_QPA_PLATFORM=offscreen): the catalog, a calculator opened from it,
// keys and the mouse reaching the core, the face render at two device pixel ratios, the menu bar, and the
// state file. Usage: npq-ui-test <folder of prepared calculators>
extern "C" {
#include "file_claim.h"
}
#include "face_widget.h"
extern "C" {   // running_41.c
void ui_startup_key(npq_app *a, int key);
bool ui_startup_stack(npq_app *a, uint64_t stack[4]);
bool ui_running_41_start(npq_app *a);
double ui_running_41_count(npq_app *a);
double ui_running_41_saved(const char *kml, const char *file);
bool ui_running_41_goes_on(double before, double saved, double back, double later);
}
#include "host_keys.h"
#include "settings.h"
#include "instance.h"
#include "main_window.h"
#include "back_label_window.h"
#include "debugger_window.h"
#include "program_memory_window.h"
#include "stack_window.h"
#include <QScrollBar>
#include "settings.h"
#include <functional>
#include <QHeaderView>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QLayout>
#include <QScreen>
#include "../wand_programs.h"
#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QMenuBar>
#include <QMap>
#include <QMenu>
#include <QMenuBar>
#include <QElapsedTimer>
#include <QLabel>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QGuiApplication>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileOpenEvent>
#include <QMessageBox>
#include <QPushButton>
#include <csignal>
#include <sys/resource.h>
#include <unistd.h>
#include <cstring>
#include <memory>
#include <QMimeData>
#include <QTimer>
#include <QSettings>
#include <QThread>
#include <QDialog>
#include <QFile>
#include <QListWidget>
#include <QSpinBox>
#include <QRegularExpression>
#include <QProcess>
#include <QWindow>
#include <algorithm>
#include <cstdio>
#include <cstdlib>

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { std::fprintf(stderr, "FAIL %s:%d: %s: ", __FILE__, __LINE__, #cond); \
  std::fprintf(stderr, __VA_ARGS__); std::fputc('\n', stderr); failures++; } } while (0)

// Calculator Ctrl: Qt::ControlModifier on Linux, the physical Control key (MetaModifier) on macOS.
static Qt::KeyboardModifier ctrlMod() {
#ifdef Q_OS_MACOS
  return Qt::MetaModifier;
#else
  return Qt::ControlModifier;
#endif
}
static int ctrlKey() {
#ifdef Q_OS_MACOS
  return Qt::Key_Meta;
#else
  return Qt::Key_Control;
#endif
}
static void press(QWidget *w, int key, const QString &text, int scan) {
  QKeyEvent down(QEvent::KeyPress, key, Qt::NoModifier, scan, 0, 0, text);
  QApplication::sendEvent(w, &down);
  QKeyEvent up(QEvent::KeyRelease, key, Qt::NoModifier, scan, 0, 0, text);
  QApplication::sendEvent(w, &up);
}
// A click on the face at a fraction of its width and height (the ON key of the HP-15C, for one).
static void tapOn(npq::FaceWidget *face);   // ON: the slide switch, or the ON key wherever this orientation put it
static QPointF widgetOfCore(npq::FaceWidget *face, double cx, double cy) {
  npq_app *a = face->app();
  const QRect box = face->faceRect();
  const int fw = std::max(1, npq_width(a)), fh = std::max(1, npq_height(a));
  return QPointF(box.x() + cx * box.width() / double(fw), box.y() + cy * box.height() / double(fh));
}
static void tapAt(npq::FaceWidget *face, const QPointF &at) {
  QMouseEvent down(QEvent::MouseButtonPress, at, face->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
  QApplication::sendEvent(face, &down);
  for (int i = 0; i < 10; i++) face->step(0.02);
  QMouseEvent up(QEvent::MouseButtonRelease, at, face->mapToGlobal(at), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
  QApplication::sendEvent(face, &up);
  for (int i = 0; i < 25; i++) face->step(0.02);
}
static void tap(npq::FaceWidget *face, double fx, double fy) {
  tapAt(face, QPointF(face->width() * fx, face->height() * fy));
}
static bool displayLit(npq::FaceWidget *face) {
  const char *t = face && face->app() ? npq_display_text(face->app()) : "";
  while (*t == ' ') t++;
  return *t != 0;
}
static void tapOn(npq::FaceWidget *face) {
  npq_app *a = face ? face->app() : nullptr;
  if (!a) { tap(face, 0.07, 0.875); return; }
  int found = -1;
  for (int y = 0; y < npq_height(a) && found < 0; y += 3)
    for (int x = 0; x < npq_width(a) && found < 0; x += 3)
      found = npq_power_switch_at(a, x, y);
  if (found >= 0) {
    int rx = 0, ry = 0, rw = 0, rh = 0;
    if (!npq_switch_rect(a, found, &rx, &ry, &rw, &rh)) return;
    const bool across = rw >= rh;
    const QPointF from = widgetOfCore(face, across ? rx + rw * 0.2 : rx + rw / 2.0, across ? ry + rh / 2.0 : ry + rh * 0.2);
    const QPointF to = widgetOfCore(face, across ? rx + rw * 0.8 : rx + rw / 2.0, across ? ry + rh / 2.0 : ry + rh * 0.8);
    auto send = [&](QEvent::Type type, const QPointF &p, Qt::MouseButton button, Qt::MouseButtons buttons) {
      QMouseEvent e(type, p, face->mapToGlobal(p), button, buttons, Qt::NoModifier);
      QApplication::sendEvent(face, &e);
    };
    send(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
    for (int i = 1; i <= 8; i++)
      send(QEvent::MouseMove, from + (to - from) * (i / 8.0), Qt::NoButton, Qt::LeftButton);
    send(QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
    for (int i = 0; i < 25; i++) face->step(0.02);
    return;
  }
  // Voyager ON is a key, and tapping it while the calculator is already on turns it off.
  if (displayLit(face)) return;
  tap(face, 0.07, 0.875);
  if (displayLit(face)) return;
  int xs[256], ys[256];
  const int n = npq_key_centers(a, xs, ys, 256);
  for (int i = 0; i < n; i++) {
    tapAt(face, widgetOfCore(face, xs[i], ys[i]));
    if (displayLit(face)) return;
  }
}
static void run(npq::FaceWidget *face, double seconds) {
  for (int i = 0; i < int(seconds * 50); i++) face->step(0.02);
}
// A menu item by its label; a missing one is a failure, not a crash.
static QAction *item(npq::MainWindow &w, const char *text) {
  QAction *a = w.action(text);
  CHECK(a != nullptr, "menu item '%s' is missing", text);
  return a;
}
static QString display(npq::FaceWidget *face) { return QString::fromUtf8(npq_display_text(face->app())); }
static int lit(const QImage &image) {   // pixels that are not the background's most common colour: a face has many
  int n = 0;
  for (int y = 0; y < image.height(); y += 3)
    for (int x = 0; x < image.width(); x += 3)
      if (qAlpha(image.pixel(x, y)) && (image.pixel(x, y) & 0xffffff) != (image.pixel(0, 0) & 0xffffff)) n++;
  return n;
}

// The window takes the face's proportions once it stands still, and never while the user resizes it.
// NPQ_UI_ONLY=proportions runs just this, on any platform plugin.
// Program Memory and the Program Debugger list the program alike: the header row, the text of each step and the font.
static void checkProgramWindows(npq::MainWindow &m, const QString &name, bool hp41) {
  m.showProgramMemory();
  m.showDebugger(true);
  npq::ProgramMemoryWindow *memory = m.programMemory();
  npq::DebuggerWindow *debugger = m.debugger(true);
  CHECK(memory && debugger, "%s: a program window is missing", qPrintable(name));
  if (!memory || !debugger) return;
  memory->refresh();
  debugger->refresh();
  auto *left = memory->findChild<QTreeWidget *>(), *right = debugger->findChild<QTreeWidget *>();
  const QStringList want = {"Step", hp41 ? "Opcode (hex)" : "Key code", "Mnemonic"};
  for (int c = 0; c < 3; c++)
    CHECK(left->headerItem()->text(c) == want[c] && right->headerItem()->text(c + 1) == want[c], "%s: the headers are '%s' and '%s', not '%s'",
          qPrintable(name), qPrintable(left->headerItem()->text(c)), qPrintable(right->headerItem()->text(c + 1)), qPrintable(want[c]));
  CHECK(left->topLevelItemCount() == right->topLevelItemCount() && left->topLevelItemCount() > 0, "%s: %d and %d steps", qPrintable(name),
        left->topLevelItemCount(), right->topLevelItemCount());
  for (int i = 0; i < qMin(left->topLevelItemCount(), right->topLevelItemCount()); i++)
    for (int c = 0; c < 3; c++) {   // the debugger shows an HP-41's bytes with the links and distances in memory
      const QString a = left->topLevelItem(i)->text(c), b = right->topLevelItem(i)->text(c + 1);
      CHECK(a == b || (c == 1 && hp41), "%s: step %d reads '%s' and '%s'", qPrintable(name), i + 1, qPrintable(a), qPrintable(b));
    }
  if (left->topLevelItemCount() > 1 && right->topLevelItemCount() > 1) {   // a row's height, its place under the header, and the header's height
    QApplication::processEvents();
    const QRect a = left->visualItemRect(left->topLevelItem(1)), b = right->visualItemRect(right->topLevelItem(1));
    CHECK(a.height() == b.height() && a.height() > 0, "%s: rows of %d and %d px", qPrintable(name), a.height(), b.height());
    CHECK(left->header()->height() == right->header()->height() && left->frameWidth() == right->frameWidth() &&
          left->viewport()->y() == right->viewport()->y(), "%s: headers of %d and %d px, frames %d and %d", qPrintable(name),
          left->header()->height(), right->header()->height(), left->frameWidth(), right->frameWidth());
  }
  CHECK(left->font().family() == right->font().family() && left->font().pointSizeF() == right->font().pointSizeF(), "%s: the fonts are %s and %s",
        qPrintable(name), qPrintable(left->font().toString()), qPrintable(right->font().toString()));
  if (const char *shots = std::getenv("NPQ_UI_SHOTS")) {   // to look at, also dark and narrow
    const QPalette light = qApp->palette();
    const QSize size = debugger->size();
    for (int pass = 0; pass < 3; pass++) {
      if (pass == 1) {
        QPalette dark(QColor(48, 48, 48));
        qApp->setPalette(dark);
      } else if (pass == 2) {
        qApp->setPalette(light);
        debugger->resize(debugger->minimumSizeHint());
      }
      QApplication::processEvents();
      const char *kind = pass == 1 ? "-dark" : pass == 2 ? "-narrow" : "";
      memory->grab().save(QString("%1/lin-program-memory-%2%3.png").arg(shots, name, kind));
      debugger->grab().save(QString("%1/lin-program-debugger-%2%3.png").arg(shots, name, kind));
    }
    debugger->resize(size);
  }
  memory->hide();
}
static QString pathOf(size_t count, const char *id) {
  const QString part = QString("/%1/").arg(id);
  for (size_t i = 0; i < count; i++) {
    const QString path = QString::fromUtf8(npq_catalog_item(i)->path);
    if (path.contains(part)) return path;
  }
  return QString();
}
static bool thirty5Face(const QString &path) {
  return path.endsWith("/35/35.kml") || path.endsWith("/35-adaptive/35.kml");
}
static QString thirty5Path(size_t count) {
  for (size_t i = 0; i < count; i++) {
    const QString path = QString::fromUtf8(npq_catalog_item(i)->path);
#ifdef Q_OS_MACOS
    if (thirty5Face(path)) return path;
#else   // an adaptive face with two orientations may turn while its window is resized, and then has other proportions
    if (path.endsWith("/35/35.kml")) return path;
#endif
  }
  return QString();
}
static void checkProportions(const QString &root, const QString &thirty5) {
  std::printf("proportions on the '%s' platform\n", qPrintable(QGuiApplication::platformName()));
  npq::settings().setValue("proportions", true);
  {
    npq::MainWindow rw(root);
    rw.show();
    rw.openDocument(thirty5);
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < 400) { QApplication::processEvents(); QThread::msleep(10); }
    rw.resize(rw.width() + 170, rw.height() + 9);   // not proportional
    t.restart();
    while (t.elapsed() < 800) { QApplication::processEvents(); QThread::msleep(10); }
    const QSize design = rw.face()->designSize();
    const double want = double(design.width()) / design.height(), got = double(rw.face()->width()) / rw.face()->height();
    CHECK(std::abs(want - got) < 0.02, "the face is %dx%d, not the design's proportions %.3f",
          rw.face()->width(), rw.face()->height(), want);
    // A drag is a burst of sizes, and the compositor may hand back a size after ours (the Wayland drag: sizes arrive between the snap
    // and the end of the drag): whatever the last one is, the window ends in the face's proportions with the face filling it.
    const QList<QSize> burst = {QSize(530, 390), QSize(410, 700), QSize(700, 420)};
    for (int gap : {0, 249, 260}) {   // the wait between sizes, around the 250 ms after which a window counts as still
      for (const QSize &last : burst) {
        for (const QSize &first : burst) {
          rw.resize(first);
          t.restart();
          while (t.elapsed() < gap) { QApplication::processEvents(); QThread::msleep(1); }
          rw.resize(last);
          t.restart();
          while (t.elapsed() < 600) { QApplication::processEvents(); QThread::msleep(5); }
          const double now = double(rw.face()->width()) / rw.face()->height();
          CHECK(std::abs(want - now) < 0.02, "sizes %dx%d then %dx%d, %d ms apart: the face ends %dx%d, not the proportions %.3f",
                first.width(), first.height(), last.width(), last.height(), gap, rw.face()->width(), rw.face()->height(), want);
        }
      }
    }
    // A drag of one edge, 10 sizes a second as over a remote desktop: the window keeps each size, and the face its proportions inside it.
    const QSize start(520, 700);
    for (int i = 1; i <= 8; i++) {
      const QSize size(start.width() + 25 * i, start.height());
      rw.windowHandle()->resize(size);   // as the window system does it
      t.restart();
      while (t.elapsed() < 100) { QApplication::processEvents(); QThread::msleep(5); }
      const QRect box = rw.face()->faceRect();
      CHECK(rw.size() == size, "in a drag the window was changed from %dx%d to %dx%d", size.width(), size.height(), rw.width(), rw.height());
      CHECK(box.topLeft() == QPoint(0, 0) && std::abs(want - double(box.width()) / box.height()) < 0.02, "in a drag the face is %dx%d at %d,%d", box.width(), box.height(), box.x(), box.y());
    }
    t.restart();
    while (t.elapsed() < 600) { QApplication::processEvents(); QThread::msleep(5); }
    CHECK(rw.face()->faceRect() == rw.face()->rect() && std::abs(want - double(rw.face()->width()) / rw.face()->height()) < 0.02, "after the drag the face is %dx%d", rw.face()->width(), rw.face()->height());
    // Corrected in a pause of the drag, the window gets the size of the mouse once more at its end: it is corrected to the same size again.
    const QSize narrower = rw.size() - QSize(80, 0);   // the first drag can already reach the screen height
    QSize ended[2];
    for (QSize &end : ended) {
      rw.windowHandle()->resize(narrower);
      t.restart();
      while (t.elapsed() < 600) { QApplication::processEvents(); QThread::msleep(5); }
      end = rw.size();
    }
    CHECK(ended[0] == ended[1] && ended[0].width() == narrower.width(), "corrected to %dx%d, then to %dx%d", ended[0].width(), ended[0].height(), ended[1].width(), ended[1].height());
    // The left and the top edge are dragged: the face stays at the right and the bottom one, and so does the corrected window.
    QWindow *handle = rw.windowHandle();
    handle->setGeometry(400, 300, rw.width(), rw.height());
    t.restart();
    while (t.elapsed() < 600) { QApplication::processEvents(); QThread::msleep(5); }
    const QRect from = handle->geometry();
    for (int i = 1; i <= 6; i++) {
      handle->setGeometry(from.adjusted(-25 * i, -5 * i, 0, 0));
      t.restart();
      while (t.elapsed() < 100) { QApplication::processEvents(); QThread::msleep(5); }
      const QRect box = rw.face()->faceRect(), all = rw.face()->rect();
      CHECK(box.bottomRight() == all.bottomRight() && box != all, "dragged at the left and the top, the face is %dx%d at %d,%d in %dx%d", box.width(), box.height(), box.x(), box.y(), all.width(), all.height());
    }
    t.restart();
    while (t.elapsed() < 600) { QApplication::processEvents(); QThread::msleep(5); }
    CHECK(handle->geometry().bottomRight() == from.bottomRight() && rw.face()->faceRect() == rw.face()->rect(), "dragged at the left and the top, the corrected window ends at %d,%d, not %d,%d",
          handle->geometry().right(), handle->geometry().bottom(), from.right(), from.bottom());
  }
}

// A window system can say that the window is restored before it gives the size: then the window still has the large size for a while.
struct LateSize : QObject {
  QWindow *window;
  bool hold = false;
  int held = 0;
  explicit LateSize(QWindow *w) : window(w) { qApp->installEventFilter(this); }
  bool eventFilter(QObject *o, QEvent *e) override {
    if (o != window || !hold || e->type() != QEvent::Resize) return false;
    held++;
    return true;
  }
  void release(const QSize &was) {
    hold = false;
    QResizeEvent late(window->size(), was);
    QCoreApplication::sendEvent(window, &late);
  }
};

static void checkLateRestore(const QString &root, const QString &adaptive) {
  npq::settings().setValue("proportions", true);
  npq::MainWindow w(root);
  w.show();
  w.openDocument(adaptive);
  w.setCtrlForTest(0);
  const auto settle = [](int ms) { QElapsedTimer t; t.start(); while (t.elapsed() < ms) { QApplication::processEvents(); QThread::msleep(5); } };
  settle(300);
  w.resize(500, 330);
  settle(500);
  LateSize late(w.windowHandle());
  for (int i = 0; i < 3; i++) {
    const QSize was = w.size();
    const char *what = i == 1 ? "full screen" : i ? "turned while maximized" : "maximized";
    if (i == 1) w.showFullScreen(); else w.showMaximized();
    settle(400);
    const QSize large = w.size();
    if (i == 2) { w.rotateOrientation(); settle(100); }
    late.held = 0;
    late.hold = true;
    w.showNormal();
    settle(300);
    CHECK(large != was && late.held > 0, "%s: the size did not come late (%dx%d, large %dx%d)", what, was.width(), was.height(), large.width(), large.height());
    late.release(large);
    settle(500);
    CHECK(w.size() == was, "%s and back, the size came late: the window was %dx%d, now %dx%d", what, was.width(), was.height(), w.width(), w.height());
    w.resize(was);
    settle(400);
    // A desktop that keeps the large size: the window stays as it is.
    if (i == 1) w.showFullScreen(); else w.showMaximized();
    settle(400);
    const QSize kept = w.size();
    late.hold = true;
    w.showNormal();
    w.windowHandle()->resize(kept);
    settle(300);
    late.release(kept);
    settle(500);
    CHECK(w.size() == kept, "%s and back, the desktop kept the size: the window was %dx%d, now %dx%d", what, kept.width(), kept.height(), w.width(), w.height());
    w.resize(was);
    settle(500);
    CHECK(w.size() == was, "resized after that to %dx%d, the window is %dx%d", was.width(), was.height(), w.width(), w.height());
  }
  // The large size chosen by hand, without Keep Proportions, stays too.
  npq::settings().setValue("proportions", false);
  w.showMaximized();
  settle(400);
  const QSize large = w.size();
  w.showNormal();
  settle(400);
  w.resize(large);
  settle(500);
  CHECK(w.size() == large, "resized by hand to the maximized size %dx%d, the window is %dx%d", large.width(), large.height(), w.width(), w.height());
}

// Free resizing (Keep Proportions off, an adaptive face): the face is drawn at the window's own size, so it stays sharp, and the
// window keeps the size it was dragged to; holding Ctrl, or Keep Proportions on without it, snaps to the face's proportions.
static void checkFreeResize(const QString &root, const QString &adaptive) {
  npq::settings().setValue("proportions", false);
  npq::MainWindow w(root);
  w.show();
  w.openDocument(adaptive);
  w.setCtrlForTest(0);
  QElapsedTimer t;
  const auto settle = [&](int ms) { t.restart(); while (t.elapsed() < ms) { QApplication::processEvents(); QThread::msleep(5); } };
  settle(300);
  for (const QSize &shape : {QSize(560, 700), QSize(700, 560), QSize(420, 760)}) {
    w.resize(shape);
    settle(400);
    CHECK(w.size() == shape, "free resize: dragged to %dx%d, the window is %dx%d", shape.width(), shape.height(), w.width(), w.height());
    const QSize face = w.face()->size();
    const double ratio = w.face()->devicePixelRatioF();
    CHECK(std::abs(npq_width(w.face()->app()) - face.width() * ratio) < 1 && std::abs(npq_height(w.face()->app()) - face.height() * ratio) < 1,
          "free resize %dx%d: the face is drawn %dx%d for a %dx%d widget (resampled, so blurry)", shape.width(), shape.height(),
          npq_width(w.face()->app()), npq_height(w.face()->app()), face.width(), face.height());
  }
  // Ctrl held with Keep Proportions off keeps the face's proportions.
  w.setCtrlForTest(1);
  w.resize(700, 560);
  settle(400);
  const QSize design = w.face()->designSize();
  const double want = double(design.width()) / design.height();
  CHECK(std::abs(double(w.face()->width()) / w.face()->height() - want) < 0.02, "Ctrl with Keep Proportions off: the face is %dx%d, not %.3f", w.face()->width(), w.face()->height(), want);
  // Keep Proportions on: proportional, and Ctrl switches it off.
  npq::settings().setValue("proportions", true);
  w.setCtrlForTest(0);
  w.resize(760, 420);
  settle(400);
  CHECK(std::abs(double(w.face()->width()) / w.face()->height() - want) < 0.02, "Keep Proportions on: the face is %dx%d, not %.3f", w.face()->width(), w.face()->height(), want);
  // Maximized or full screen the face is the one that fills the window better; restored, the window and its face are as before, also
  // when the face was turned meanwhile, and a drag then does not turn it.
  for (int turned = 0; turned < 2; turned++) {
    const char before = npq_shown_orientation(w.face()->app());
    const QSize was = w.size();
    for (int i = 0; i < 5; i++) {   // the last time turned with Rotate Orientation while it was maximized
      if (i % 2) w.showFullScreen(); else w.showMaximized();
      settle(400);
      int aw = 0, ah = 0;
      npq_alt_design_size(w.face()->app(), &aw, &ah);
      const QSizeF room = w.face()->size(), shownIn = QSizeF(w.face()->designSize()).scaled(room, Qt::KeepAspectRatio), otherIn = QSizeF(aw, ah).scaled(room, Qt::KeepAspectRatio);
      CHECK(shownIn.width() * shownIn.height() >= otherIn.width() * otherIn.height() * .99, "%s %.0fx%.0f: the face fills %.0fx%.0f, turned it would fill %.0fx%.0f",
            i % 2 ? "full screen" : "maximized", room.width(), room.height(), shownIn.width(), shownIn.height(), otherIn.width(), otherIn.height());
      if (i == 4) { w.rotateOrientation(); settle(100); }
      w.showNormal();
      settle(400);
      CHECK(npq_shown_orientation(w.face()->app()) == before && w.size() == was, "%s and back: the face was %c in %dx%d, now %c in %dx%d", i % 2 ? "full screen" : i == 4 ? "turned while maximized" : "maximized",
            before, was.width(), was.height(), npq_shown_orientation(w.face()->app()), w.width(), w.height());
    }
    w.resize(before == 'L' ? QSize(420, 760) : QSize(760, 420));
    settle(400);
    CHECK(npq_shown_orientation(w.face()->app()) == before, "dragged after that, the face turned to %c", npq_shown_orientation(w.face()->app()));
    w.rotateOrientation();
    settle(400);
    CHECK(npq_shown_orientation(w.face()->app()) != before, "Rotate Orientation did not turn the face");
  }
  w.setCtrlForTest(1);
  w.resize(560, 700);
  settle(400);
  CHECK(w.size() == QSize(560, 700), "Keep Proportions on with Ctrl: dragged to 560x700, the window is %dx%d", w.width(), w.height());
  npq::settings().setValue("proportions", false);
}

// While the size changes the last picture is stretched, and the keys are where it shows them; then the face is drawn for the size it ended
// with. Also where one drawing takes longer than the time between two sizes of a drag (a large window on a screen of a high scale).
static void checkStretchedResize(const QString &root, const QString &adaptive) {
  npq::settings().setValue("proportions", false);
  npq::MainWindow w(root);
  w.show();
  w.openDocument(adaptive);
  w.setCtrlForTest(0);
  npq::FaceWidget *face = w.face();
  npq_app *a = face->app();
  QElapsedTimer t;
  const auto settle = [&](int ms) { t.restart(); while (t.elapsed() < ms) { QApplication::processEvents(); QThread::msleep(5); } };
  double ratio = 1;
  const auto sharp = [&] { return std::abs(npq_width(a) - face->width() * ratio) < 1 && std::abs(npq_height(a) - face->height() * ratio) < 1; };
  w.resize(700, 480);
  for (qint64 took = 0; took < 110 && ratio < 16; ) {   // until a drawing takes longer than the 80 ms that a drag's sizes are apart
    ratio *= 1.5;
    settle(400);
    face->setRatioForTest(ratio);
    t.restart();
    face->refresh();
    took = t.elapsed();
  }
  settle(400);
  w.resize(720, 490);
  CHECK(sharp(), "the first size of a drag: the face is %dx%d for %dx%d", npq_width(a), npq_height(a), face->width(), face->height());
  const int drawn = npq_width(a);
  for (int i = 1; i <= 5; i++) w.resize(720 + 20 * i, 490 + 6 * i);
  CHECK(npq_width(a) == drawn && !sharp(), "a face that is slow to draw (scale %.1f) was drawn again while the size changed", ratio);
  int xs[256], ys[256], off = 0;
  const int keys = npq_key_centers(a, xs, ys, 256);
  for (int i = 0; i < keys; i++) {
    const QPoint at = face->coreAt(QPointF((xs[i] + .5) * face->width() / npq_width(a), (ys[i] + .5) * face->height() / npq_height(a)));
    if (std::abs(at.x() - xs[i]) > 1 || std::abs(at.y() - ys[i]) > 1) off++;
  }
  CHECK(keys > 0 && !off, "stretched, %d of %d keys are not where the picture shows them", off, keys);
  settle(1500);
  CHECK(sharp(), "after a drag the face is %dx%d for %dx%d at scale %.1f", npq_width(a), npq_height(a), face->width(), face->height(), ratio);
}

// Linux test 7 feedback on the window: the Search label, Rotate offered only where the face turns, the zoom a variant keeps, the zoom list
// with a size between its steps, the menu bar hiding without stretching the face, and maximizing with Keep Proportions on.
// ---- The window's shape (where transparency cannot show, the window is cut to the face, but only when the face is the whole window) ----
static void wait(int ms) { QElapsedTimer t; t.start(); while (t.elapsed() < ms) { QApplication::processEvents(); QThread::msleep(5); } }

// Panamatik: when the board runs another calculator (its own model menu), the keys and the name under them follow at once, without any
// menu being touched (the setting used to have to be unchecked and checked again).
static void checkPanamatikKeys(const QString &root) {
  QString path;
  for (size_t i = 0; i < npq_catalog_count() && path.isEmpty(); i++) {
    const QString p = QString::fromUtf8(npq_catalog_item(i)->path);
    if (p.endsWith("/25c-adaptive/25c.kml")) path = p;
  }
  CHECK(!path.isEmpty(), "no adaptive HP-25C face to test Panamatik with");
  if (path.isEmpty()) return;
  npq::MainWindow w(root);
  w.show();
  w.openDocument(path);
  wait(200);
  npq_app *a = w.face()->app();
  if (!a || !npq_firmware_select(a, "25c-lp") || !npq_lp_present(a)) { CHECK(false, "the HP-25C Panamatik firmware did not start"); return; }
  npq_lp_set_guise(true);
  wait(300);
  const QImage plain = w.face()->image();
  CHECK(!QString(npq_lp_guise_label(a)).contains("Panamatik"), "the board's own calculator shows a name: %s", npq_lp_guise_label(a));
  CHECK(npq_lp_switch_for_test(a, "HP-27E LP", false), "could not pick the HP-27E in the firmware's menu");
  wait(600);   // nothing but the window's own ticks: no menu, no setting
  CHECK(QString(npq_lp_guise_label(a)) == "Panamatik HP-27E LP", "after the board switched to the HP-27E the label is '%s'", npq_lp_guise_label(a));
  CHECK(w.face()->image() != plain, "after the board switched to the HP-27E the face is still the HP-25's");
  const QImage as27 = w.face()->image();
  CHECK(npq_lp_switch_for_test(a, "HP-33E LP", false), "could not pick the HP-33E in the firmware's menu");
  wait(600);
  const QImage as33 = w.face()->image();
  CHECK(QString(npq_lp_guise_label(a)) == "Panamatik HP-33E LP" && as33 != as27, "the HP-33E's keys did not follow: '%s'", npq_lp_guise_label(a));
  CHECK(npq_lp_switch_for_test(a, "HP-25E LP", true), "could not pick the HP-25 in the firmware's menu");
  wait(600);
  CHECK(QString(npq_lp_guise_label(a)).isEmpty() && w.face()->image() != as33, "back on its own calculator the plain face did not return: '%s'", npq_lp_guise_label(a));
}

// ---- The Internal Debugger's menus (the Windows debugger's Execution, Breakpoints, Trace and Inspect) ----
static QString catalogPath(const char *suffix) {
  const auto find = [](const QString &end) {
    for (size_t i = 0; i < npq_catalog_count(); i++) {
      const QString p = QString::fromUtf8(npq_catalog_item(i)->path);
      if (p.endsWith(end)) return p;
    }
    return QString();
  };
  const QString hit = find(QString::fromUtf8(suffix));
  if (!hit.isEmpty()) return hit;
  // A source tree without stock skins still has each model's adaptive face.
  const QString s = QString::fromUtf8(suffix);
  if (s.startsWith('/') && s.count('/') == 2) {
    const QString folder = s.section('/', 1, 1), file = s.section('/', 2, 2);
    if (folder + ".kml" == file && !folder.endsWith("-adaptive"))
      return find("/" + folder + "-adaptive/" + file);
  }
  return QString();
}
static QAction *menuItem(npq::DebuggerWindow *d, const char *menu, const char *text) {
  for (QAction *top : d->menus()->actions())
    if (top->menu() && top->text().remove('&') == menu)
      for (QAction *a : top->menu()->actions())
        if (a->text().remove('&').section('\t', 0, 0) == text) return a;
  return nullptr;
}
static void checkDebuggerMenus(const QString &root) {
  const QString path = catalogPath("/35/35.kml");
  CHECK(!path.isEmpty(), "no HP-35 to test the debugger with");
  if (path.isEmpty()) return;
  npq::MainWindow w(root);
  w.show();
  w.openDocument(path);
  wait(300);
  w.showDebugger(false);
  npq::DebuggerWindow *d = w.debugger(false);
  CHECK(d && d->menus(), "the Internal Debugger has no menus");
  if (!d || !d->menus()) return;
  for (const char *m : {"Execution", "Breakpoints", "Trace", "Inspect"}) {
    bool found = false;
    for (QAction *a : d->menus()->actions()) found = found || a->text().remove('&') == m;
    CHECK(found, "the debugger has no %s menu", m);
  }
  for (auto [menu, text] : {std::pair<const char *, const char *>{"Execution", "Step multiple..."}, {"Breakpoints", "Manage breakpoints..."},
        {"Trace", "Instruction trace..."}, {"Trace", "Start new profile"}, {"Trace", "View profile..."}, {"Inspect", "Show program counter"},
        {"Inspect", "Set PC at cursor"}, {"Inspect", "Show all CPU register fields"}})
    CHECK(menuItem(d, menu, text), "%s > %s is missing", menu, text);
  d->refresh();
  if (d->commandEnabled(NPQ_DB_BREAK)) d->command(NPQ_DB_BREAK);
  d->refresh();

  // Step multiple: the dialog asks for a count, runs that many instructions and pauses.
  const quint64 before = d->state(7).toULongLong();
  QDialog *step = d->stepMultipleDialog();
  CHECK(step && step->isVisible(), "Step multiple... shows no window");
  if (step) {
    step->findChild<QSpinBox *>("stepCount")->setValue(25);
    step->findChild<QPushButton *>("stepGo")->click();
    d->refresh();
    CHECK(step->findChild<QLabel *>("stepResult")->text().contains("Stepped 25"), "the step window says '%s'", qPrintable(step->findChild<QLabel *>("stepResult")->text()));
    CHECK(d->state(7).toULongLong() > before, "25 steps did not advance the machine (%s then %s)", qPrintable(QString::number(before)), qPrintable(d->state(7)));
    CHECK(d->state(5) != "1", "the machine runs after Step multiple");
  }
  CHECK(d->stepMultiple(0) == 0 && d->stepMultiple(100001) == 0, "a step count outside 1..100000 ran");

  // Set PC at cursor: the listing starts at the new PC.
  d->refresh();
  if (d->rowCount() > 6 && d->selectRow(5)) {
    const QString there = d->rowText(5, 1);
    CHECK(d->setPcAtCursor(), "Set PC at cursor was refused");
    d->refresh();
    CHECK(d->rowText(0, 1) == there, "after Set PC the listing starts at '%s', not '%s'", qPrintable(d->rowText(0, 1)), qPrintable(there));
  } else {
    CHECK(false, "no row to set the PC at");
  }

  // Manage breakpoints: set, disable, remove, the master switch.
  QDialog *bp = d->manageBreakpoints();
  CHECK(bp && bp->isVisible(), "Manage breakpoints... shows no window");
  if (bp) {
    npq_app *a = w.face()->app();
    const int had = npq_bp_count(a);
    bp->findChild<QLineEdit *>("bpAddress")->setText("0042");
    bp->findChild<QPushButton *>("bpSet")->click();
    CHECK(npq_bp_count(a) == had + 1 && bp->findChild<QListWidget *>("bpList")->count() == had + 1, "Set added no breakpoint (%d)", npq_bp_count(a));
    CHECK(bp->findChild<QLabel *>("bpNote")->text().contains("updated"), "the note says '%s'", qPrintable(bp->findChild<QLabel *>("bpNote")->text()));
    auto *list = bp->findChild<QListWidget *>("bpList");
    list->setCurrentRow(list->count() - 1);
    CHECK(list->currentItem()->text().startsWith("[x]"), "a new breakpoint is not enabled: %s", qPrintable(list->currentItem()->text()));
    bp->findChild<QPushButton *>("bpToggle")->click();
    CHECK(list->item(list->count() - 1)->text().startsWith("[ ]"), "Enable / disable did not disable it: %s", qPrintable(list->item(list->count() - 1)->text()));
    bp->findChild<QPushButton *>("bpRemove")->click();
    CHECK(npq_bp_count(a) == had, "Remove selected left %d breakpoints", npq_bp_count(a));
    bp->findChild<QPushButton *>("bpSet")->click();
    bp->findChild<QPushButton *>("bpClear")->click();
    CHECK(npq_bp_count(a) == had, "Clear address left %d breakpoints", npq_bp_count(a));
    bp->findChild<QLineEdit *>("bpAddress")->setText("zzzz");
    bp->findChild<QPushButton *>("bpSet")->click();
    CHECK(bp->findChild<QLabel *>("bpNote")->text().contains("Invalid"), "a bad address says '%s'", qPrintable(bp->findChild<QLabel *>("bpNote")->text()));
    const bool master = npq_bp_enabled(a);
    d->setMaster(!master);
    CHECK(npq_bp_enabled(a) == !master, "the master switch did not change");
    d->setMaster(master);
  }

  // The instruction trace goes to a file, from the instructions that run while it is on.
  QTemporaryDir dir;
  const QString file = dir.path() + "/trace.txt";
  QDialog *trace = d->instructionTrace();
  CHECK(trace && trace->isVisible(), "Instruction trace... shows no window");
  CHECK(!d->startTrace(file, NPQ_TRACE_CPU, false, -1, 0x1000, 0x0000), "a trace with an empty address range started");
  CHECK(d->startTrace(file, NPQ_TRACE_CPU | NPQ_TRACE_OPCODE, false, -1, 0, 0xFFFF), "the trace did not start");
  CHECK(!d->startTrace(dir.path() + "/second.txt", NPQ_TRACE_CPU, false, -1, 0, 0xFFFF), "a second trace started while one is running");
  d->stepMultiple(40);
  d->stopTrace();
  const QFileInfo info(file);
  CHECK(info.exists() && info.size() > 200, "the trace file is %lld bytes", info.size());
  QFile f(file);
  CHECK(f.open(QIODevice::ReadOnly) && f.readAll().count('\n') >= 30, "the trace has fewer than 30 lines for 40 instructions");
  CHECK(QString::fromUtf8(npq_trace_status(w.face()->app())).contains("inactive", Qt::CaseInsensitive) || !QString::fromUtf8(npq_trace_status(w.face()->app())).isEmpty(),
        "no trace status");

  // The profile counts the instructions that run while it is on.
  CHECK(!d->profiling(), "profiling before it was started");
  CHECK(d->toggleProfile() && d->profiling(), "Start new profile did not start one");
  d->stepMultiple(200);
  CHECK(!d->toggleProfile() && !d->profiling(), "Stop profile did not stop it");
  CHECK(d->profileText().trimmed().size() > 20, "the profile is empty: '%s'", qPrintable(d->profileText().left(60)));
  CHECK(d->viewProfile() && d->viewProfile()->isVisible(), "View profile... shows no window");

  // Show all CPU register fields follows the same box as the register view's own.
  QAction *all = menuItem(d, "Inspect", "Show all CPU register fields");
  if (all) {
    all->setChecked(true);
    d->refresh();
    const int few = d->tabText(1).count('\n');
    all->setChecked(false);
    d->refresh();
    CHECK(d->tabText(1).count('\n') <= few, "Show all CPU register fields shows fewer rows than hiding them");
  }

  // Write a register and a RAM word from the debugger (the machine stopped).
  d->refresh();
  if (d->commandEnabled(NPQ_DB_BREAK)) d->command(NPQ_DB_BREAK);
  {
    auto *tree = d->findChild<QTreeWidget *>();
    int row = -1;
    for (int r = 0; r < d->registerRows(); r++) if (d->registerName(r) == "m") row = r;
    CHECK(row >= 0, "no M register in the HP-35's register list");
    if (row >= 0) {
      d->selectRegister(row);
      auto *value = d->findChild<QLineEdit *>("regEdit");
      CHECK(value && value->isEnabled() && !value->text().isEmpty(), "a selected register is not offered for editing");
      CHECK(d->writeRegister(row, "0123456789ABCD"), "writing M was refused: %s", qPrintable(d->editNote()));
      d->refresh();
      CHECK(d->registerValue(row).contains("0123456789ABCD", Qt::CaseInsensitive), "M reads '%s' after writing", qPrintable(d->registerValue(row)));
      CHECK(!d->writeRegister(row, "xyz"), "a bad hex value was written to M");
      CHECK(d->editNote().contains("rejected"), "the note says '%s'", qPrintable(d->editNote()));
      // a timed refresh keeps the edit box as typed
      value->setText("FEDCBA98765432");
      d->refresh();
      CHECK(value->text() == "FEDCBA98765432", "a refresh replaced the text being typed: %s", qPrintable(value->text()));
    }
    Q_UNUSED(tree);
  }
  // The HP-41's clock events (the Phineas clock): a stop on the interval timer and the alarm.
  const QString p41 = catalogPath("/41cx/41cx.kml");
  if (!p41.isEmpty()) {
    w.openDocument(p41);
    wait(600);
    w.showDebugger(false);
    d = w.debugger(false);
    d->refresh();
    CHECK(d->eventAvailable(1) && d->eventAvailable(2), "the HP-41's clock events are not offered");
    CHECK(!d->eventStops(2) && d->setEventStops(2, true) && d->eventStops(2), "Stop on 41 clock alarm did not take");
    CHECK(d->setEventStops(2, false) && !d->eventStops(2), "Stop on 41 clock alarm did not clear");
    CHECK(!d->setEventStops(4, true), "a watch event was accepted by an HP-41");
    if (d->commandEnabled(NPQ_DB_BREAK)) d->command(NPQ_DB_BREAK);
    d->refresh();
    unsigned word = 0;
    bool wrote = false;
    for (unsigned at : {0x020u, 0x040u, 0x010u, 0x000u, 0x0C0u, 0x100u}) {   // which words exist depends on the memory modules
      if (d->writeRam(at, "00112233445566")) { word = at; wrote = true; break; }
    }
    CHECK(wrote, "no RAM word of the HP-41CX took a write: %s", qPrintable(d->editNote()));
    d->refresh();
    auto *ramAddress = d->findChild<QLineEdit *>("ramAddress");
    auto *ramValue = d->findChild<QLineEdit *>("ramEdit");
    ramAddress->setText(QString("%1").arg(word, 3, 16, QChar('0')));
    emit ramAddress->editingFinished();
    CHECK(ramValue->text().contains("00112233445566"), "RAM %03X reads '%s' after writing", word, qPrintable(ramValue->text()));
    CHECK(!d->writeRam(word, "nothex"), "bad hex was written to RAM");
  }
  // The HP-75's write watches and names (its debugger only).
  const QString p75 = catalogPath("/75c-adaptive/75c.kml");
  if (!p75.isEmpty()) {
    w.openDocument(p75);
    wait(600);
    w.showDebugger(false);
    d = w.debugger(false);
    d->refresh();
    CHECK(npq_debug_capricorn(w.face()->app()), "the HP-75 has no Capricorn debugger");
    QAction *watch = menuItem(d, "Inspect", "Watch writes...");
    CHECK(watch, "the HP-75 debugger has no Watch writes...");
    const QString armed = d->watchWrites("EDFILE");
    CHECK(armed.contains("EDFILE", Qt::CaseInsensitive) || armed.contains("watched", Qt::CaseInsensitive) && !armed.contains("none"), "arming a watch says '%s'", qPrintable(armed));
    CHECK(d->watchWrites("nosuchname").contains("none") || d->watchWrites("nosuchname").size() > 5, "a bad watch said nothing");
    CHECK(d->browse("EDFILE"), "the HP-75's code browse does not take a name");
    d->watchWrites("clear");
  }
}

// ---- Stack and Registers: the HP-15C's complex mode shows the imaginary stack, and Copy to Clipboard takes it along ----
// Settings that Windows has: Auto Save Files, Choose Calculator (ask, resume, new) and Smooth scaling.
static bool g_expectAsk = false;
// "Save Changes" is answered with Don't Save as soon as it shows, wherever another calculator takes the place of a changed one, but
// in the sections that test the question itself.
static bool g_answerChanges = true;
class ChangesAnswer : public QObject {
  bool eventFilter(QObject *o, QEvent *e) override {
    if (e->type() == QEvent::Show && g_answerChanges && o->objectName() == "changesAsk")
      if (auto *box = qobject_cast<QMessageBox *>(o))
        QTimer::singleShot(0, box, [box] {
          for (QAbstractButton *b : box->buttons()) if (b->text().remove('&') == "Don't Save") b->click();
        });
    return false;
  }
};
static void answerWhenAsked(QMessageBox::StandardButton button, bool *asked) {
  auto *poll = new QTimer(QApplication::instance());
  QObject::connect(poll, &QTimer::timeout, poll, [poll, button, asked] {
    if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
      if (asked) *asked = box->objectName() == "resumeAsk" || box->objectName() == "recentGone";
      box->button(button)->click();
      poll->stop();
      poll->deleteLater();
    }
  });
  g_expectAsk = true;
  poll->start(50);
}

#ifdef Q_OS_LINUX
static int audioStarts;
extern "C" bool __real_npq_audio_start();
extern "C" bool __wrap_npq_audio_start() {
  ++audioStarts;
  return __real_npq_audio_start();
}
#endif
static bool g_expectSettings = false;
// File > Settings offers Allow Beep for a calculator with a beeper only, under that name (as on Windows).
static void checkSettingsDialog(const QString &root) {
  const QString p35 = catalogPath("/35/35.kml"), p41 = catalogPath("/41cx/41cx.kml");
  CHECK(!p35.isEmpty() && !p41.isEmpty(), "the HP-35 and HP-41CX faces are needed");
  if (p35.isEmpty() || p41.isEmpty()) return;
  npq::MainWindow w(root);
  w.show();
  QAction *open = nullptr;
  for (QAction *a : w.findChildren<QAction *>())
    if (a->text() == "Settin&gs...") open = a;
  CHECK(open, "File > Settings is missing");
  if (!open) return;
  const auto look = [&](const QString &path, bool beeper, const char *shot) {
    w.openDocument(path);
    run(w.face(), 0.2);
    bool seen = false;
    QTimer::singleShot(100, &w, [&] {
      auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
      if (!dialog) return;
      seen = true;
      QCheckBox *beep = nullptr;
      for (QCheckBox *box : dialog->findChildren<QCheckBox *>()) {
        CHECK(box->text() != "Sound", "Settings still has a box called Sound");
        if (box->text() == "Allow Beep") beep = box;
      }
      CHECK(beep && beep->isHidden() == !beeper, "Allow Beep is %s for %s", beep ? (beep->isHidden() ? "hidden" : "shown") : "missing", qPrintable(path));
      bool model = false;
      for (QComboBox *combo : dialog->findChildren<QComboBox *>())
        if (combo->findText("Always resume the model's latest saved state") >= 0) model = true;
      CHECK(model, "the start-up choices do not say \"the model's latest saved state\"");
      if (const char *shots = std::getenv("NPQ_UI_SHOTS")) dialog->grab().save(QString("%1/%2").arg(shots, shot));   // to look at
      dialog->reject();
    });
    g_expectSettings = true;
    open->trigger();
    g_expectSettings = false;
    CHECK(seen, "File > Settings opened no dialog");
  };
  look(p35, false, "settings-35.png");
  look(p41, true, "settings-41cx.png");
#ifdef Q_OS_LINUX
  // --no-sound still applies after OK, including while Allow Beep is hidden.
  const bool saved = npq::settings().value("sound", true).toBool();
  npq::settings().setValue("sound", true);
  const int before = audioStarts;
  w.setSoundEnabled(false);
  for (const QString &path : {catalogPath("/15c/15c.kml"), p41}) {
    w.openDocument(path);
    bool accepted = false;
    QTimer::singleShot(0, &w, [&] {
      if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget())) { accepted = true; dialog->accept(); }
    });
    open->trigger();
    CHECK(accepted && audioStarts == before && npq::settings().value("sound").toBool(), "Settings cancelled --no-sound");
  }
  npq::settings().setValue("sound", saved);
#endif
}

static void checkSettings(const QString &root) {
  const QString p35 = catalogPath("/35/35.kml"), p15 = catalogPath("/15c-adaptive/15c.kml");
  CHECK(!p35.isEmpty() && !p15.isEmpty(), "the HP-35 and HP-15C faces are needed");
  if (p35.isEmpty() || p15.isEmpty()) return;
  npq::MainWindow w(root);
  w.show();
  w.setAutosaveInterval(600000);
  w.setOption(NPQ_OPT_AUTOSAVE, true);
  // One calculator with something on its display and its Auto Save file written, then another calculator on screen.
  auto prepare = [&] {
    w.openDocument(p35);
    run(w.face(), 0.3);
    press(w.face(), Qt::Key_9, "9", 14);
    run(w.face(), 0.3);
    const QString shown = display(w.face());
    CHECK(shown.contains("9"), "the HP-35 shows '%s' after 9", qPrintable(shown));
    CHECK(w.autosaveNow() && QFileInfo::exists(w.autosavePath("35")), "Auto Save wrote no file");
    w.openDocument(p15);
    run(w.face(), 0.3);
    return shown;
  };

  // The 60-second timer: with the option off nothing is written; on, the file appears and follows the display.
  QFile::remove(w.autosavePath("35"));
  w.setOption(NPQ_OPT_AUTOSAVE, false);
  w.openDocument(p35);
  run(w.face(), 0.3);
  press(w.face(), Qt::Key_9, "9", 14);   // one that no one used is not saved
  w.setAutosaveInterval(150);
  wait(600);
  CHECK(!QFileInfo::exists(w.autosavePath("35")), "Auto Save wrote a file with the option off");
  w.setOption(NPQ_OPT_AUTOSAVE, true);
  wait(600);
  CHECK(QFileInfo::exists(w.autosavePath("35")), "the Auto Save timer wrote no file");
  w.setAutosaveInterval(600000);

  // Choose Calculator: resume.
  QString shown = prepare();
  w.setOption(NPQ_OPT_KNOWN_RESUME, true);
  w.chooseCalculator(p35);
  run(w.face(), 0.3);
  CHECK(display(w.face()) == shown, "always resume: '%s', saved '%s'", qPrintable(display(w.face())), qPrintable(shown));
  // Choose Calculator: always new.
  shown = prepare();
  w.setOption(NPQ_OPT_KNOWN_RESUME, false);
  w.setOption(NPQ_OPT_KNOWN_FRESH, true);
  w.chooseCalculator(p35);
  run(w.face(), 0.3);
  CHECK(display(w.face()) != shown && !display(w.face()).contains("9"), "always new: the saved state came back ('%s')", qPrintable(display(w.face())));
  // Choose Calculator: ask, three answers.
  w.setOption(NPQ_OPT_KNOWN_FRESH, false);
  bool asked = false;
  shown = prepare();
  answerWhenAsked(QMessageBox::Yes, &asked);
  w.chooseCalculator(p35);
  run(w.face(), 0.3);
  CHECK(asked, "Choose Calculator did not ask");
  CHECK(display(w.face()) == shown, "ask, Yes: '%s', saved '%s'", qPrintable(display(w.face())), qPrintable(shown));
  shown = prepare();
  answerWhenAsked(QMessageBox::No, &asked);
  w.chooseCalculator(p35);
  run(w.face(), 0.3);
  CHECK(display(w.face()) != shown, "ask, No: the saved state came back");
  shown = prepare();
  answerWhenAsked(QMessageBox::Cancel, &asked);
  w.chooseCalculator(p35);
  run(w.face(), 0.3);
  CHECK(!qstrcmp(npq_model(w.face()->app()), "15c"), "ask, Cancel: the calculator changed to %s", npq_model(w.face()->app()));
  // Recent Calculators does the same, with the entry's own skin.
  const auto entries = [&w] {
    for (QAction *a : w.findChildren<QAction *>()) if (a->text() == "&Recent Calculators" && a->menu()) return a->menu()->actions();
    return QList<QAction *>();
  };
  const auto recent = [&](const QString &path) {   // a click on the entry
    QAction *entry = nullptr;
    for (QAction *a : entries()) if (a->toolTip() == path) entry = a;
    CHECK(entry, "%s is not in Recent Calculators", qPrintable(path));
    if (entry) entry->trigger();
    run(w.face(), 0.3);
  };
  struct Answer { QMessageBox::StandardButton button; const char *name; };
  for (const Answer &answer : {Answer{QMessageBox::Yes, "Yes"}, Answer{QMessageBox::No, "No"}, Answer{QMessageBox::Cancel, "Cancel"}}) {
    shown = prepare();
    asked = false;
    answerWhenAsked(answer.button, &asked);
    recent(p35);
    CHECK(asked, "Recent Calculators, %s: it did not ask", answer.name);
    if (answer.button == QMessageBox::Cancel) CHECK(!qstrcmp(npq_model(w.face()->app()), "15c"), "Recent Calculators, Cancel: the %s is open", npq_model(w.face()->app()));
    else CHECK(!qstrcmp(npq_model(w.face()->app()), "35") && (display(w.face()) == shown) == (answer.button == QMessageBox::Yes),
               "Recent Calculators, %s: '%s', saved '%s'", answer.name, qPrintable(display(w.face())), qPrintable(shown));
  }
  for (QTimer *t : QApplication::instance()->findChildren<QTimer *>()) if (t->interval() == 50) t->stop();
  g_expectAsk = false;
  w.setOption(NPQ_OPT_KNOWN_RESUME, true);
  shown = prepare();
  recent(p35);
  CHECK(display(w.face()) == shown, "Recent Calculators, always resume: '%s', saved '%s'", qPrintable(display(w.face())), qPrintable(shown));
  const QString p35a = catalogPath("/35-adaptive/35.kml");
  if (!p35a.isEmpty()) {
    w.openDocument(p35a);
    shown = prepare();
    recent(p35a);
    const QString newest = entries().isEmpty() ? QString() : entries().first()->toolTip();
    CHECK(display(w.face()) == shown && newest == p35a, "Recent Calculators, the other skin: '%s' on %s", qPrintable(display(w.face())), qPrintable(newest));
  }
  w.setOption(NPQ_OPT_KNOWN_RESUME, false);
  w.setOption(NPQ_OPT_KNOWN_FRESH, true);
  shown = prepare();
  recent(p35);
  CHECK(!qstrcmp(npq_model(w.face()->app()), "35") && display(w.face()) != shown, "Recent Calculators, always new: the saved state came back");
  // A state file in the list opens as it is, whatever the setting.
  QTemporaryDir files;
  const QString stateFile = files.path() + "/nine.nst";
  shown = prepare();
  QFile::remove(w.autosavePath("35"));   // a new one: the saved one would come back
  QFile::remove(w.savedStatePath("35"));
  CHECK(w.openDocument(p35), "no HP-35");
  run(w.face(), 0.3);
  press(w.face(), Qt::Key_8, "8", 14);
  run(w.face(), 0.3);
  const QString eight = display(w.face());
  CHECK(npq_state_save(w.face()->app(), stateFile.toUtf8().constData()) && w.openDocument(p15) && w.openDocument(stateFile) && w.openDocument(p15), "no state file");
  recent(stateFile);
  CHECK(eight.contains("8") && display(w.face()) == eight, "Recent Calculators, a state file: '%s', saved '%s'", qPrintable(display(w.face())), qPrintable(eight));
  w.setOption(NPQ_OPT_KNOWN_FRESH, false);
  w.openDocument(p15);   // the HP-35 in front would be saved first
  // A model with no saved state is opened without asking.
  QFile::remove(w.autosavePath("35"));
  QFile::remove(w.savedStatePath("35"));
  asked = false;
  answerWhenAsked(QMessageBox::Cancel, &asked);
  w.chooseCalculator(p35);
  run(w.face(), 0.3);
  CHECK(!asked && !qstrcmp(npq_model(w.face()->app()), "35"), "a model with no saved state asked or did not open");
  for (QTimer *t : QApplication::instance()->findChildren<QTimer *>()) if (t->interval() == 50) { t->stop(); }
  g_expectAsk = false;
  w.setOption(NPQ_OPT_KNOWN_FRESH, false);
  w.setOption(NPQ_OPT_KNOWN_RESUME, true);   // the other sections expect a saved state to come back without a question

  // Smooth scaling: three different pictures at a size that is no whole multiple, kept for the next start.
  w.openDocument(p35);
  w.resize(w.width() + 37, w.height() + 53);
  QApplication::processEvents();
  QImage pictures[3];
  for (int mode = 0; mode < 3; mode++) {
    w.setScaling(mode);
    QApplication::processEvents();
    pictures[mode] = w.face()->QWidget::grab().toImage();
    CHECK(w.scaling() == mode && w.face()->scaling() == mode, "scaling %d was not applied", mode);
  }
  if (npq_adaptive(w.face()->app())) {
    // An adaptive face is painted at the widget's size, so the three scalers have the same picture to show.
    std::printf("note: an adaptive HP-35 is painted at the window size; Smooth scaling's pictures were not compared\n");
  } else {
    CHECK(pictures[0] != pictures[2], "Lanczos and Nearest neighbor look the same");
    CHECK(pictures[0] != pictures[1], "Lanczos and Halftone look the same");
    CHECK(pictures[1] != pictures[2], "Halftone and Nearest neighbor look the same");
  }
  npq::MainWindow again(root);
  CHECK(again.scaling() == 2 && again.face()->scaling() == 2, "the scaling choice was not kept");
}

// Printed paper that cannot be written: said once, and tried again when something is printed or the calculator is closed.
static void checkPaperFolder(const QString &root) {
  const QString p97 = catalogPath("/97/97.kml"), p35 = catalogPath("/35/35.kml");
  npq::MainWindow w(root);
  w.show();
  w.openDocument(p97);
  const QString path = w.paperPath("97"), folder = QFileInfo(path).absolutePath();
  QTemporaryDir files;
  const QString roll = files.path() + "/roll.paper";
  const auto print = [&](int lines) {   // the roll as after a print of so many lines
    QFile f(roll);
    CHECK(f.open(QIODevice::WriteOnly) && f.write(QByteArray(168 * lines, '\x15')) == 168 * lines, "cannot prepare the roll");
    f.close();
    CHECK(npq_paper_file(w.face()->app(), roll.toUtf8().constData(), false), "the roll was not loaded");
  };
  const auto pass = [](int ms) { QElapsedTimer t; t.start(); while (t.elapsed() < ms) QApplication::processEvents(QEventLoop::AllEvents, 20); };
  const auto said = [&] { return w.findChildren<QMessageBox *>(); };
  const QString shots = qEnvironmentVariable("NPQ_UI_SHOTS");
  print(2);
  CHECK(w.autosaveNow() && QFileInfo(path).size() == 2 * 168, "the recovery save left the last print on the timer");
  QDir(folder).removeRecursively();
  QFile block(folder);   // a file where the folder belongs: nothing can be written there
  CHECK(block.open(QIODevice::WriteOnly), "cannot block the paper's folder");
  block.close();
  print(6);
  pass(2800);
  CHECK(said().size() == 1 && said().value(0)->text().contains(QDir::toNativeSeparators(folder)), "%d messages about the paper", int(said().size()));
  if (!shots.isEmpty() && said().size() == 1) said()[0]->QWidget::grab().save(shots + "/lin-paper-message.png");
  for (QMessageBox *box : said()) delete box;
  CHECK(npq_paper_lines(w.face()->app()) == 6, "the paper is gone from the window");
  QFile::remove(folder);
  pass(4800);
  CHECK(!QFileInfo::exists(path), "written again although nothing was printed");
  print(8);
  pass(2800);
  CHECK(QFileInfo(path).size() == 168 * 8 && said().isEmpty(), "not written after the next print (%lld bytes)", (long long)QFileInfo(path).size());
  QDir(folder).removeRecursively();   // blocked again: a new fault is said again; closing the calculator tries once more
  CHECK(block.open(QIODevice::WriteOnly), "cannot block the paper's folder");
  block.close();
  print(9);
  pass(2800);
  CHECK(said().size() == 1, "%d messages about the second fault", int(said().size()));
  for (QMessageBox *box : said()) delete box;
  QFile::remove(folder);
  w.openDocument(p35);
  CHECK(QFileInfo(path).size() == 168 * 9, "not written when the calculator closed (%lld bytes)", (long long)QFileInfo(path).size());
  QFile::remove(path);
}

// Closing the window or changing the calculator while the paper cannot be written: a question before anything happens.
// With NP_PAPER_FULL, a folder on a small file system of its own, that one is filled up instead of blocking the folder.
static void checkPaperQuestion(const QString &root) {
  const QString p97 = catalogPath("/97/97.kml"), p35 = catalogPath("/35/35.kml"), shots = qEnvironmentVariable("NPQ_UI_SHOTS");
  const QString full = qEnvironmentVariable("NP_PAPER_FULL");
  auto *w = new npq::MainWindow(root);
  w->show();
  w->openDocument(p97);
  const QString path = w->paperPath("97"), folder = QFileInfo(path).absolutePath();
  QTemporaryDir files;
  const QString elsewhere = files.path() + "/elsewhere.png";
  const auto model = [&] { return QString::fromUtf8(npq_model(w->face()->app())); };
  const auto print = [&](int lines) {
    const QString roll = files.path() + "/roll.paper";
    QFile f(roll);
    CHECK(f.open(QIODevice::WriteOnly) && f.write(QByteArray(168 * lines, '\x15')) == 168 * lines, "cannot prepare the roll");
    f.close();
    CHECK(npq_paper_file(w->face()->app(), roll.toUtf8().constData(), false), "the roll was not loaded");
  };
  const auto block = [&] {
    QFile::remove(path);
    if (full.isEmpty()) {
      QDir(folder).removeRecursively();
      QFile f(folder);
      CHECK(f.open(QIODevice::WriteOnly), "cannot block the paper's folder");
      return;
    }
    QFile f(full + "/filler");
    CHECK(f.open(QIODevice::WriteOnly | QIODevice::Unbuffered), "cannot fill the disk");
    for (int size = 1 << 20; size; size /= 2) while (f.write(QByteArray(size, 'x')) == size) {}
  };
  const auto unblock = [&] { QFile::remove(full.isEmpty() ? folder : full + "/filler"); };
  if (!full.isEmpty()) {
    QDir(folder).removeRecursively();
    CHECK(QFile::link(full, folder), "cannot put the paper on the small disk");
  }
  QStringList answers;
  int asked = 0;
  QTimer poll;
  QObject::connect(&poll, &QTimer::timeout, [&] {
    QWidget *modal = QApplication::activeModalWidget();
    if (auto *dialog = qobject_cast<QFileDialog *>(modal)) {
      auto *name = dialog->findChild<QLineEdit *>("fileNameEdit");   // as typed: selectFile waits for the folder to be read
      CHECK(name != nullptr, "the save dialog has no field for the name");
      if (name) name->setText(elsewhere);
      QMetaObject::invokeMethod(dialog, "accept");
      return;
    }
    auto *box = qobject_cast<QMessageBox *>(modal);
    if (!box || box->objectName() != "paperAsk") return;
    if (!asked++ && !shots.isEmpty()) box->QWidget::grab().save(shots + (full.isEmpty() ? "/lin-paper-question.png" : "/lin-paper-question-full.png"));
    CHECK(box->defaultButton() == box->button(QMessageBox::Cancel), "Cancel is not the default");
    const QString answer = answers.isEmpty() ? QString("Cancel") : answers.takeFirst();
    if (answer == "Escape") { press(box, Qt::Key_Escape, QString(), 0); return; }
    if (answer == "Try Again") unblock();
    for (QAbstractButton *b : box->buttons()) if (b->text().remove('&') == answer) { b->click(); return; }
    CHECK(false, "the question has no button '%s'", qPrintable(answer));
    box->reject();
  });
  g_expectAsk = true;
  poll.start(30);
  const auto expect = [&](const QStringList &a) { answers = a; asked = 0; };
  block();
  expect({});
  CHECK(w->openDocument(p35) && !asked, "asked although nothing was printed");
  CHECK(w->openDocument(p97), "the HP-97 did not open");
  print(6);
  for (const char *stay : {"Cancel", "Escape"}) {
    expect({stay});
    CHECK(!w->openDocument(p35) && asked == 1 && model() == "97" && npq_paper_lines(w->face()->app()) == 6, "%s did not stay (%d questions)", stay, asked);
    expect({stay});
    w->action("Exit")->trigger();
    CHECK(asked == 1 && w->isVisible() && model() == "97", "%s closed the window (%d questions)", stay, asked);
  }
  expect({"Try Again"});
  CHECK(w->openDocument(p35) && asked == 1 && QFileInfo(path).size() == 168 * 6, "Try Again: %d questions, %lld bytes", asked, (long long)QFileInfo(path).size());
  CHECK(w->openDocument(p97) && npq_paper_lines(w->face()->app()) == 6, "the paper did not come back");
  block();
  print(7);
  expect({"Save As..."});
  CHECK(w->openDocument(p35) && asked == 1 && !QImage(elsewhere).isNull(), "Save As: %d questions, no picture; the folder has %s", asked,
        qPrintable(QDir(files.path()).entryList(QDir::Files).join(", ")));
  CHECK(w->openDocument(p97), "the HP-97 did not open");
  print(8);
  expect({"Continue Without Paper"});
  CHECK(w->openDocument(p35) && asked == 1 && model() == "35", "Continue Without Paper did not go on");
  CHECK(w->openDocument(p97), "the HP-97 did not open");
  unblock();
  print(9);
  expect({});
  w->action("Exit")->trigger();
  CHECK(!asked && !w->isVisible() && QFileInfo(path).size() == 168 * 9, "closing the window: %d questions, %lld bytes", asked, (long long)QFileInfo(path).size());
  delete w;
  w = new npq::MainWindow(root);   // the end of the session, and a close soon after it
  w->show();
  w->openDocument(p97);
  block();
  print(10);
  expect({});
  w->sessionEnds();
  w->action("Exit")->trigger();
  CHECK(!asked && !w->isVisible(), "asked at the end of the session");
  delete w;
  unblock();
  g_expectAsk = false;
  if (!full.isEmpty()) QFile::remove(folder);
  QFile::remove(path);
}

static bool dropFiles(npq::MainWindow &w, const QList<QUrl> &urls) {
  QMimeData data;
  data.setUrls(urls);
#if QT_VERSION >= QT_VERSION_CHECK(6, 12, 0)
  const QPointF at(40, 40);
#else
  const QPoint at(40, 40);   // before Qt 6.12 the event takes only a QPoint
#endif
  QDragEnterEvent enter(at, Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
  QApplication::sendEvent(&w, &enter);
  if (!enter.isAccepted()) return false;
  QDropEvent drop(QPointF(40, 40), Qt::CopyAction, &data, Qt::LeftButton, Qt::NoModifier);
  QApplication::sendEvent(&w, &drop);
  CHECK(drop.isAccepted(), "the drag was accepted but the drop was not");
  return true;
}

// Closing the window after a change, with Auto Save On Exit off: Save, Don't Save or Cancel, as on Windows.
static void checkCloseQuestion(const QString &root) {
  const QString p25 = catalogPath("/25/25.kml"), shots = qEnvironmentVariable("NPQ_UI_SHOTS");
  auto *w = new npq::MainWindow(root);
  const bool autosaveWas = w->option(NPQ_OPT_AUTOSAVE), exitSaveWas = w->option(NPQ_OPT_EXIT_SAVE);
  w->setOption(NPQ_OPT_AUTOSAVE, false);
  w->setOption(NPQ_OPT_EXIT_SAVE, false);
  QTemporaryDir files;
  const QString file = files.path() + "/close.nst";
  QString answer, name, shot = "/lin-close-question.png";
  int asked = 0;
  QTimer poll;
  QObject::connect(&poll, &QTimer::timeout, [&] {
    QWidget *modal = QApplication::activeModalWidget();
    if (auto *dialog = qobject_cast<QFileDialog *>(modal)) {
      if (name.isEmpty()) { dialog->reject(); return; }
      auto *field = dialog->findChild<QLineEdit *>("fileNameEdit");
      CHECK(field != nullptr, "the save dialog has no field for the name");
      if (field) field->setText(name);
      QMetaObject::invokeMethod(dialog, "accept");
      return;
    }
    auto *box = qobject_cast<QMessageBox *>(modal);
    if (!box || box->objectName() != "changesAsk") return;
    if (!asked++ && !shots.isEmpty()) box->QWidget::grab().save(shots + shot);
    CHECK(box->defaultButton() && box->defaultButton()->text().remove('&') == "Save...", "Save is not the default");
    w->autosaveDue();   // a timer tick while the user is deciding must leave the previous snapshot alone
    if (answer == "Escape") { press(box, Qt::Key_Escape, QString(), 0); return; }
    for (QAbstractButton *b : box->buttons()) if (b->text().remove('&') == answer) { b->click(); return; }
    CHECK(false, "the question has no button '%s'", qPrintable(answer));
    box->reject();
  });
  g_expectAsk = true;
  g_answerChanges = false;
  poll.start(30);
  const auto exitWith = [&](const char *a) { answer = a; asked = 0; w->action("Exit")->trigger(); return asked; };
  const auto again = [&] {
    answer = "Don't Save";   // to the question of the calculator before, which gives no picture
    asked = 1;
    w->show();
    w->openDocument(p25);
    run(w->face(), 0.5);
  };
  again();
  CHECK(!exitWith("Cancel") && !w->isVisible(), "asked about a calculator just opened");
  again();
  press(w->face(), Qt::Key_7, "7", 16);
  run(w->face(), 0.3);
  for (const char *stay : {"Cancel", "Escape", "Save..."})   // Save: and Cancel in the file dialog
    CHECK(exitWith(stay) == 1 && w->isVisible(), "%s closed the window (%d questions)", stay, asked);
  const QString shown = display(w->face());
  name = file;
  CHECK(shown.contains("7") && exitWith("Save...") == 1 && !w->isVisible() && QFileInfo(file).size() > 0, "Save: %d questions, %lld bytes", asked, (long long)QFileInfo(file).size());
  again();
  CHECK(display(w->face()) != shown && w->openDocument(file), "the saved file does not open");
  run(w->face(), 0.3);
  CHECK(display(w->face()) == shown, "the saved file shows '%s', not '%s'", qPrintable(display(w->face())), qPrintable(shown));
  CHECK(!exitWith("Cancel") && !w->isVisible(), "asked about a state just opened");
  again();
  press(w->face(), Qt::Key_7, "7", 16);
  w->setOption(NPQ_OPT_AUTOSAVE, true);
  run(w->face(), 0.3);
  CHECK(w->autosaveNow(), "no recovery file before Don't Save");
  const auto recovery = [&] { QFile f(w->autosavePath("25")); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
  const QByteArray saved = recovery();
  press(w->face(), Qt::Key_4, "4", 16);
  run(w->face(), 0.3);
  CHECK(exitWith("Don't Save") == 1 && !w->isVisible(), "Don't Save: %d questions", asked);
  CHECK(!saved.isEmpty() && recovery() == saved, "Don't Save replaced the last recovery file");
  w->setOption(NPQ_OPT_AUTOSAVE, false);
  QFile::remove(w->autosavePath("25"));
  again();
  press(w->face(), Qt::Key_7, "7", 16);
  w->setOption(NPQ_OPT_EXIT_SAVE, true);
  CHECK(!exitWith("Cancel") && !w->isVisible() && QFileInfo::exists(w->savedStatePath("25")), "asked with Auto Save On Exit on");
  w->setOption(NPQ_OPT_EXIT_SAVE, false);
  again();
  press(w->face(), Qt::Key_7, "7", 16);
  w->sessionEnds();
  CHECK(!exitWith("Cancel") && !w->isVisible(), "asked at the end of the session");
  delete w;

  // No calculator key between the save and a change to the card on the band.
  w = new npq::MainWindow(root);
  w->show();
  CHECK(w->openFresh(catalogPath("/67/67.kml")), "no HP-67");
  run(w->face(), 1.0);
  CHECK(w->cardInsertBlank(), "no blank card");
  run(w->face(), 3.0);
  npq_app *card = w->face()->app();
  const QString cardState = files.filePath("card.nst");
  CHECK(npq_state_save(card, cardState.toUtf8().constData()), "cannot save the HP-67");
  npq_set_saved(card);
  CHECK(!npq_changed(card) && w->cardLabel("Only edit", {"A", "B", "C", "D", "E"}), "cannot label the saved card");
  CHECK(npq_changed(card) && exitWith("Cancel") == 1 && w->isVisible(), "no save question after Label Card");
  CHECK(npq_state_save(card, cardState.toUtf8().constData()) && npq_state_restore(card, cardState.toUtf8().constData()) &&
        QString::fromUtf8(npq_card_field(card, 0)) == "Only edit", "the label was not restored");
  CHECK(!npq_changed(card) && npq_card_remove(card), "could not remove the saved card");
  CHECK(npq_changed(card) && exitWith("Cancel") == 1 && w->isVisible(), "no save question after Remove Card");
  delete w;

  // Another calculator or a state file in its place, with Auto Save Files off.
  w = new npq::MainWindow(root);
  shot = "/lin-change-question.png";
  const QString p35 = catalogPath("/35/35.kml"), own = files.path() + "/own.nst", other = files.path() + "/other.nst";
  const auto model = [&] { return QString::fromUtf8(npq_model(w->face()->app())); };
  const auto open = [&](const char *a, const QString &path) { answer = a; asked = 0; const bool ok = w->openDocument(path); run(w->face(), 0.3); return ok; };
  w->show();
  w->openDocument(p35);
  run(w->face(), 2);   // it has started
  CHECK(npq_state_save(w->face()->app(), other.toUtf8().constData()), "no state of the HP-35");
  CHECK(open("Cancel", p25) && !asked, "asked about an HP-35 just opened");
  press(w->face(), Qt::Key_7, "7", 16);
  run(w->face(), 0.3);
  const QString seven = display(w->face());
  CHECK(npq_state_save(w->face()->app(), own.toUtf8().constData()), "no state of the HP-25");
  press(w->face(), Qt::Key_4, "4", 12);
  run(w->face(), 0.3);
  const QString both = display(w->face());
  CHECK(both.contains("74"), "7 and 4 show '%s'", qPrintable(both));
  for (const QString &path : {p35, own, other})
    CHECK(!open("Cancel", path) && asked == 1 && model() == "25" && display(w->face()) == both, "Cancel, %s: %d questions, the %s is open", qPrintable(path), asked, qPrintable(model()));
  asked = 0;
  CHECK(dropFiles(*w, {QUrl::fromLocalFile(own)}) && asked == 1 && model() == "25" && display(w->face()) == both,
        "Cancel on drop: %d questions, the HP-25 should still show 74", asked);
  CHECK(open("Don't Save", own) && asked == 1 && display(w->face()) == seven, "Don't Save, its own state: %d questions, '%s'", asked, qPrintable(display(w->face())));
  press(w->face(), Qt::Key_4, "4", 12);
  name = files.path() + "/kept.nst";
  CHECK(open("Save...", other) && asked == 1 && model() == "35", "Save, then the HP-35: %d questions, the %s is open", asked, qPrintable(model()));
  CHECK(open("Cancel", name) && !asked && model() == "25" && display(w->face()) == both, "the saved file: %d questions, '%s'", asked, qPrintable(display(w->face())));
  press(w->face(), Qt::Key_1, "1", 14);
  w->setOption(NPQ_OPT_EXIT_SAVE, true);
  CHECK(!open("Cancel", p35) && asked == 1 && model() == "25", "Auto Save On Exit saves only at the end: %d questions", asked);
  w->setOption(NPQ_OPT_EXIT_SAVE, false);
  w->setOption(NPQ_OPT_AUTOSAVE, true);
  CHECK(open("Cancel", p35) && !asked && model() == "35" && QFileInfo::exists(w->autosavePath("25")), "Auto Save Files: %d questions", asked);
  w->setOption(NPQ_OPT_AUTOSAVE, false);
  QFile::remove(w->autosavePath("25"));
  const QString mixed = files.filePath("saved state.NsT");
  CHECK(QFile::copy(own, mixed), "cannot copy the HP-25 state");
  for (const QString &path : {catalogPath("/15c-adaptive/15c.kml"), catalogPath("/75c-adaptive/75c.kml")}) {
    CHECK(open("Don't Save", path), "cannot open %s", qPrintable(path));
    CHECK(!dropFiles(*w, {QUrl("https://example.invalid/state.nst")}), "a remote URL was accepted");
    CHECK(dropFiles(*w, {QUrl::fromLocalFile(mixed), QUrl::fromLocalFile(other)}) && model() == "25" && display(w->face()) == seven,
          "dropping a state on %s should restore the first file, HP-25 showing 7", qPrintable(path));
  }
  poll.stop();
  g_answerChanges = true;
  g_expectAsk = false;
  QFile::remove(w->savedStatePath("25"));
  w->setOption(NPQ_OPT_AUTOSAVE, autosaveWas);
  w->setOption(NPQ_OPT_EXIT_SAVE, exitSaveWas);
  delete w;
}

// A program in PAUSE shows a steady value even though it is still executing.
static void checkStartupPause(const QString &root) {
  QTemporaryDir dir;
  for (const QString id : {"25", "67"}) {
    npq::MainWindow w(root);
    w.setOption(NPQ_OPT_AUTOSAVE, false);
    w.setOption(NPQ_OPT_EXIT_SAVE, false);
    CHECK(w.openDocument(catalogPath(qPrintable("/" + id + "/" + id + ".kml"))), "open %s", qPrintable(id));
    npq_app *a = w.face()->app();
    if (!a) continue;
    run(w.face(), 2);
    QFile file(dir.filePath("loop.txt"));
    const QByteArray loop = id == "25" ? "model: 25\n01 1 01\n02 f PAUSE 14 74\n03 GTO 01 13 01\n"
                                       : "HP67\nPROGRAM\nLBL 1\n1\nPAUSE\nGTO 1\nEND\n";
    CHECK(file.open(QIODevice::WriteOnly) && file.write(loop) == loop.size(), "write loop");
    file.close();
    CHECK(w.loadStartup({}, {file.fileName()}), "load loop on %s", qPrintable(id));
    ui_startup_key(a, id == "25" ? 74 : 84);
    const QByteArray path = dir.filePath(id + ".nst").toUtf8();
    CHECK(npq_state_save(a, path.constData()) && npq_state_restore(a, path.constData()), "restore %s", qPrintable(id));
    const QString before = display(w.face());
    CHECK(before.contains("1.00"), "expected a pause on %s, got '%s'", qPrintable(id), qPrintable(before));
    const QByteArray other = "model: " + id.toUtf8() + "\n001 2 2\n";
    CHECK(file.open(QIODevice::WriteOnly) && file.write(other) == other.size(), "write replacement");
    file.close();
    CHECK(!w.loadStartup({}, {file.fileName()}) && before == display(w.face()), "interrupted %s", qPrintable(id));
  }
}

// Startup files must not type on a restored calculator, even to clear an error or turn it on.
static void checkStartupKeys(const QString &root) {
  QTemporaryDir dir;
  for (const QString id : {"15c", "12c", "41cx", "41cv"}) {
    npq::MainWindow w(root);
    w.setOption(NPQ_OPT_AUTOSAVE, false);
    CHECK(w.openDocument(catalogPath(qPrintable("/" + id + "/" + id + ".kml"))), "open %s", qPrintable(id));
    npq_app *a = w.face()->app();
    if (!a) continue;
    run(w.face(), 2);
    if (id == "15c") {
      if (!displayLit(w.face())) ui_startup_key(a, 41);
      for (int key : {35, 37, 36, 47, 10}) ui_startup_key(a, key);
      CHECK(display(w.face()).contains("Error"), "expected Error, got %s", qPrintable(display(w.face())));
    } else if (id == "12c") {
      if (displayLit(w.face())) ui_startup_key(a, 41);
      CHECK(!displayLit(w.face()), "the 12C is still on");
    } else if (id == "41cx") {
      for (int key : {44, 72, 41, 73, 41, 74, 41, 62, 41, 82, 81}) ui_startup_key(a, key);
    } else {
      CHECK(ui_running_41_start(a), "the counting program did not start");
    }
    const QByteArray path = dir.filePath(id + ".nst").toUtf8();
    CHECK(npq_state_save(a, path.constData()) && npq_state_restore(a, path.constData()), "restore %s", qPrintable(id));
    const QString before = display(w.face());
    uint64_t stack[4], after[4];
    if (id.startsWith("41")) CHECK(ui_startup_stack(a, stack), "read stack");
    QElapsedTimer timer;
    timer.start();
    if (id.startsWith("41")) {
      CHECK(w.loadStartup({"MATH.MOD"}, {}), "plug MATH");
    } else {
      QFile file(dir.filePath("program.txt"));
      const QByteArray data = "model: " + id.toUtf8() + "\n001 1 1\n";
      CHECK(file.open(QIODevice::WriteOnly) && file.write(data) == data.size(), "write program");
      file.close();
      CHECK(!w.loadStartup({}, {file.fileName()}), "loaded on a dark or error display");
    }
    CHECK(timer.elapsed() < 1000, "startup waited %lld ms on %s", (long long)timer.elapsed(), qPrintable(id));
    CHECK(display(w.face()) == before, "%s startup changed '%s' to '%s'", qPrintable(id), qPrintable(before), qPrintable(display(w.face())));
    if (id.startsWith("41"))
      CHECK(ui_startup_stack(a, after) && !memcmp(stack, after, sizeof stack), "%s startup changed the stack", qPrintable(id));
  }
}

// A second launch can replace a saved program, or append another copy on an HP-41.
static void checkStartupPrograms(const QString &root) {
  const auto bytes = [](const QString &name) { QFile f(name); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
  const auto listing = [](npq_app *a) {
    npq_pm *p = npq_pm_create();
    char *s = npq_pm_open(p, a, 0) ? npq_pm_export_file(p) : nullptr;
    QByteArray data(s ? s : "");
    npq_free(s);
    npq_pm_destroy(p);
    return data;
  };
  QTemporaryDir dir;
  for (bool automatic : {false, true}) for (const QString id : {"15c", "67", "41cx"}) {
    class Start : public npq::MainWindow {
    public:
      using MainWindow::MainWindow;
      QString stamp = "20260101-000000001";
      QString backupStamp() const override { return stamp; }
    } w(root);
    w.setOption(NPQ_OPT_AUTOSAVE, automatic);
    w.setOption(NPQ_OPT_EXIT_SAVE, true);
    const QString saved = automatic ? w.autosavePath(id) : w.savedStatePath(id);
    const QDir folder = QFileInfo(w.autosavePath(id)).dir();
    const auto copies = [&] { return folder.entryList({id + "-saved-*.nst"}, QDir::Files); };
    QDir().mkpath(folder.path());
    QDir().mkpath(QFileInfo(saved).absolutePath());
    const bool hp41 = id == "41cx";
    const QString path = dir.filePath(id + (hp41 ? ".raw" : ".txt"));
    const auto write = [&](int digit) {
      QByteArray data;
      if (hp41) {
        data = QByteArray::fromHex("c000f400434e5411c0000d");
        data[7] = char(0x10 + digit);
      } else data = QString("model: %1\n001 %2 %2\n").arg(id).arg(digit).toUtf8();
      QFile f(path);
      CHECK(f.open(QIODevice::WriteOnly) && f.write(data) == data.size(), "write program");
    };
    const QString kml = catalogPath(qPrintable("/" + id + "/" + id + ".kml"));
    CHECK(w.openDocument(kml), "open %s", qPrintable(id));
    npq_app *a = w.face()->app();
    if (!a) continue;
    run(w.face(), 2);
    write(1);
    CHECK(w.loadStartup({}, {path}), "first program on %s", qPrintable(id));
    CHECK(npq_state_save(a, qPrintable(saved)), "save original");
    const QByteArray original = bytes(saved), first = listing(a);
    CHECK(!original.isEmpty() && !first.isEmpty(), "empty original on %s", qPrintable(id));
    CHECK(npq_state_restore(a, qPrintable(saved)), "resume original");
    const QString copy = folder.filePath(id + "-saved-" + w.stamp + ".nst");
    write(2);
    QFile blocker(copy);
    CHECK(blocker.open(QIODevice::WriteOnly) && blocker.write("held") == 4, "block backup");
    blocker.close();
    CHECK(!w.loadStartup({}, {path}) && bytes(copy) == "held" && listing(a) == first, "loaded without a backup on %s", qPrintable(id));
    QFile::remove(copy);
    CHECK(npq_state_restore(a, qPrintable(saved)), "resume after blocked backup");
    CHECK(!w.loadStartup({}, {dir.filePath("missing")}) && copies().isEmpty() && listing(a) == first, "failed import changed %s", qPrintable(id));
    const QByteArray header = "model: " + id.toUtf8() + "\n";
    for (const QByteArray &bad : {QByteArray(), header, QByteArray::fromHex("c000f7004e"), QByteArray(262145, 'A')}) {
      QFile damaged(dir.filePath(hp41 ? "bad.raw" : "bad.txt"));
      CHECK(damaged.open(QIODevice::WriteOnly) && damaged.write(bad) == bad.size(), "write damaged file");
      damaged.close();
      CHECK(!w.loadStartup({}, {damaged.fileName()}), "accepted %d bytes on %s", int(bad.size()), qPrintable(id));
      CHECK(copies().isEmpty() && listing(a) == first && bytes(saved) == original,
            "damaged input (%d bytes) changed %s", int(bad.size()), qPrintable(id));
      QFile::remove(copy);
      CHECK(npq_state_restore(a, qPrintable(saved)), "resume original on %s", qPrintable(id));
    }
    CHECK(w.loadStartup({}, {path}) && bytes(copy) == original, "no exact backup on %s", qPrintable(id));
    const auto code = [&] {
      if (!hp41) return listing(a);
      unsigned char buf[8192];
      size_t n = npq_hp41_all_program_bytes(a, buf, sizeof buf);
      return QByteArray((const char *)buf, n);
    };
    const QByteArray second = code();
    CHECK(hp41 ? second.count("CNT") == 2 : second != first, "changed program was ignored on %s", qPrintable(id));
    CHECK(npq_state_save(a, qPrintable(saved)) && npq_state_restore(a, qPrintable(saved)), "resume replacement");
    w.stamp = "20260101-000000002";
    CHECK(w.loadStartup({}, {path}), "repeat refused on %s", qPrintable(id));
    CHECK(code() == second, "repeat changed the program on %s", qPrintable(id));
    CHECK(copies().size() == 1, "extra backup on %s", qPrintable(id));
    const auto messages = [&] { return w.findChildren<QMessageBox *>("Command line"); };
    CHECK(messages().isEmpty(), "startup notice shown before calculator on %s", qPrintable(id));
    w.show();
    QApplication::processEvents();
    int backups = 0, warnings = 0;
    for (auto *box : messages()) {
      if (box->isVisible() && box->icon() == QMessageBox::Warning) ++warnings;
      if (box->isVisible() && box->icon() == QMessageBox::Information && box->text().contains(copy)) ++backups;
      delete box;
    }
    CHECK(backups == 1 && warnings > 0, "missing startup notices on %s", qPrintable(id));
    w.setOption(NPQ_OPT_EXIT_SAVE, false);
    w.setOption(NPQ_OPT_AUTOSAVE, false);
    for (const QString &name : copies()) QFile::remove(folder.filePath(name));
    QFile::remove(saved);
  }
}

// A program that is running when another calculator comes, with Auto Save Files on: the save made for the change is of that moment.
static void checkRunningChange(const QString &root) {
  auto *w = new npq::MainWindow(root);
  const bool autosaveWas = w->option(NPQ_OPT_AUTOSAVE);
  w->setOption(NPQ_OPT_AUTOSAVE, true);
  w->show();
  const QString p41 = catalogPath("/41cv/41cv.kml"), path = w->autosavePath("41cv");
  CHECK(w->openDocument(p41), "no HP-41CV");
  run(w->face(), 1);   // it drops a key while it starts
  CHECK(ui_running_41_start(w->face()->app()), "no program runs on the HP-41CV");
  CHECK(w->autosaveNow(), "no save while it counts");
  run(w->face(), 15);
  const double before = ui_running_41_count(w->face()->app());
  CHECK(w->openDocument(catalogPath("/35/35.kml")), "the HP-35 does not open");
  const double saved = ui_running_41_saved(p41.toUtf8().constData(), path.toUtf8().constData());
  CHECK(w->openDocument(path) && QString::fromUtf8(npq_model(w->face()->app())) == "41cv", "the running HP-41CV does not come back");
  const double back = ui_running_41_count(w->face()->app());
  run(w->face(), 3);
  CHECK(ui_running_41_goes_on(before, saved, back, ui_running_41_count(w->face()->app())), "the running HP-41CV did not come back as it was");
  // Even after the last save, Qt can deliver timers before destroying the window.
  const bool exitSaveWas = w->option(NPQ_OPT_EXIT_SAVE);
  w->setOption(NPQ_OPT_EXIT_SAVE, false);   // keep just the Auto Save file under test
  CHECK(w->close(), "the window did not close");
  const double closed = ui_running_41_count(w->face()->app());
  QElapsedTimer elapsed;
  elapsed.start();
  while (elapsed.elapsed() < 500) {
    QThread::msleep(20);
    QCoreApplication::processEvents();
  }
  CHECK(ui_running_41_count(w->face()->app()) == closed, "the calculator kept running after close");
  w->setOption(NPQ_OPT_EXIT_SAVE, exitSaveWas);
  w->setOption(NPQ_OPT_AUTOSAVE, false);
  QFile::remove(path);
  w->setOption(NPQ_OPT_AUTOSAVE, autosaveWas);
  delete w;
}

// A signal ends the program while the question about the paper or the changes is open, or its Save As dialog: in a process of its own, since the
// program really quits. `how`: exit, saveas (both File > Exit) or change (another calculator); changes, changes-saveas (File > Exit).
static int signalDuringQuestion(const QString &root, const QString &how) {
  npq::MainWindow w(root);
  w.show();
  w.setOption(NPQ_OPT_AUTOSAVE, true);
  w.openDocument(catalogPath("/97/97.kml"));
  run(w.face(), 0.3);
  press(w.face(), Qt::Key_7, "7", 16);
  const QString folder = QFileInfo(w.paperPath("97")).absolutePath(), state = w.autosavePath("97"), roll = QDir::tempPath() + QString("/np-roll-%1").arg(QCoreApplication::applicationPid());
  QFile f(roll);
  CHECK(f.open(QIODevice::WriteOnly) && f.write(QByteArray(168 * 5, '\x15')) == 168 * 5, "cannot prepare the roll");
  f.close();
  CHECK(npq_paper_file(w.face()->app(), roll.toUtf8().constData(), false), "the roll was not loaded");
  QFile::remove(roll);
  const bool changes = how.startsWith("changes");
  if (!changes) {
    npq_set_unchanged(w.face()->app());
    QDir(folder).removeRecursively();
    QFile block(folder);
    CHECK(block.open(QIODevice::WriteOnly), "cannot block the paper's folder");
  }
  g_expectAsk = true;
  g_answerChanges = false;   // this process ends with it
  bool sent = false;
  QTimer poll;
  QObject::connect(&poll, &QTimer::timeout, [&] {
    QWidget *modal = QApplication::activeModalWidget();
    auto *box = qobject_cast<QMessageBox *>(modal);
    if (sent || !modal) return;
    if (box) CHECK(box->objectName() == (changes ? "changesAsk" : "paperAsk"), "%s: another question", qPrintable(how));
    if (how.endsWith("saveas") && box) {
      for (QAbstractButton *b : box->buttons()) if (b->text().remove('&') == (changes ? "Save..." : "Save As...")) { b->click(); return; }
    }
    sent = true;
    QFile::remove(state);
    w.endNow();   // as main.cpp does it for a signal
    QApplication::quit();
  });
  poll.start(50);
  QTimer::singleShot(0, &w, [&] {
    if (how == "change") w.openDocument(catalogPath("/35/35.kml")); else w.action("Exit")->trigger();
  });
  QApplication::exec();
  CHECK(sent, "%s: no question", qPrintable(how));
  CHECK(QFileInfo(state).size() > 0, "%s: the calculator's state was not saved", qPrintable(how));
  CHECK(!w.isVisible() && QString::fromUtf8(npq_model(w.face()->app())) == "97", "%s: the window did not close with its calculator", qPrintable(how));
  return failures ? 1 : 0;
}
static void checkSignalDuringQuestion(const QString &root) {
  for (const char *how : {"exit", "saveas", "change", "changes", "changes-saveas"}) {
    QProcess child;
    child.setProcessChannelMode(QProcess::ForwardedChannels);
    child.start(QCoreApplication::applicationFilePath(), {root, "--signal-during-question", how});
    const bool ended = child.waitForFinished(20000);
    if (!ended) { child.kill(); child.waitForFinished(); }
    CHECK(ended && child.exitStatus() == QProcess::NormalExit && !child.exitCode(), "a signal during the question, %s: %s", how, ended ? "failed" : "the program did not end");
  }
}

// The same calculator in two windows. The other window is another process (claims are shared inside one): it holds the
// claim as a keeper does, while this window saves everything it keeps.
static void checkTakeOver(const QString &root, bool printed) {
  const QString p97 = catalogPath("/97/97.kml");
  CHECK(!p97.isEmpty(), "the HP-97 face is needed");
  if (p97.isEmpty()) return;
  QProcess other;
  other.start(QCoreApplication::applicationFilePath(), {"--keep", "keeper:97"});
  CHECK(other.waitForStarted() && other.waitForReadyRead(20000) && other.readLine().startsWith("held"), "the other window did not take the HP-97");
  npq::MainWindow w(root);
  w.show();
  w.setAutosaveInterval(600000);
  const bool autosaveWas = w.option(NPQ_OPT_AUTOSAVE), exitSaveWas = w.option(NPQ_OPT_EXIT_SAVE);
  w.setOption(NPQ_OPT_AUTOSAVE, false);
  w.setOption(NPQ_OPT_EXIT_SAVE, false);
  const QStringList kept = {w.autosavePath("97"), w.savedStatePath("97"), w.paperPath("97")};
  const QDir autosaves(QFileInfo(kept[0]).absolutePath());
  for (const QString &old : autosaves.entryList({"*-97.companion.nst"})) QFile::remove(autosaves.filePath(old));
  const QByteArray theirs("the other window's");
  for (const QString &path : kept) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    CHECK(f.open(QIODevice::WriteOnly) && f.write(theirs) == theirs.size(), "cannot prepare %s", qPrintable(path));
  }
  const auto read = [](const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
  w.openDocument(p97);
  auto *notice = w.findChild<QMessageBox *>("Also open in another window");
  CHECK(notice && notice->text().contains("paper"), "the HP-97 notice should mention its printer paper");
  run(w.face(), 1);
  press(w.face(), Qt::Key_9, "9", 14);
  w.setOption(NPQ_OPT_AUTOSAVE, true);
  w.setOption(NPQ_OPT_EXIT_SAVE, true);
  CHECK(w.autosaveNow(), "the second window could not save its own autosave");
  w.saveOnExit();
  w.keepPaper();
  const char *names[] = {"Auto Save file", "exit state", "printed paper"};
  for (int i = 0; i < 3; i++) CHECK(read(kept[i]) == theirs, "a second window replaced the %s of the first", names[i]);
  CHECK(autosaves.entryList({"*-97.companion.nst"}).size() == 1, "expected one companion state");
  {   // Its own file is one its next save replaces: opened when it cannot be restored, it is set aside like the others.
    const QString own = autosaves.filePath(autosaves.entryList({"*-97.companion.nst"}).value(0));
    const QByteArray junk(printed ? "not a saved state after printing" : "not a saved state");
    QFile f(own);
    CHECK(f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(junk) == junk.size(), "cannot damage %s", qPrintable(own));
    f.close();
    CHECK(!w.openDocument(own), "a damaged state was opened");
    bool keptAside = false;
    for (const QFileInfo &i : autosaves.entryInfoList(QDir::Files)) keptAside = keptAside || (i.filePath() != own && read(i.filePath()) == junk);
    CHECK(!QFileInfo::exists(own) && keptAside, "the second window's own damaged state was not set aside");
    for (QMessageBox *box : w.findChildren<QMessageBox *>()) delete box;
  }
  const QByteArray roll(168, 'R');
  {
    QFile f(kept[2]);
    CHECK(f.open(QIODevice::WriteOnly) && f.write(roll) == roll.size(), "the other window could not print");
  }
  const QByteArray mine(336, 'M');
  if (printed) {
    QTemporaryFile local;
    CHECK(local.open() && local.write(mine) == mine.size() && local.flush() &&
          npq_paper_file(w.face()->app(), local.fileName().toUtf8().constData(), false), "the second window could not print");
    CHECK(w.keepPaper() && read(kept[2]) == roll, "the companion wrote over the first roll");
  }
  other.closeWriteChannel();   // the first window goes
  CHECK(other.waitForFinished(20000), "the other window did not end");
  QElapsedTimer t;
  t.start();
  while (t.elapsed() < 6500) QCoreApplication::processEvents(QEventLoop::AllEvents, 100);
  CHECK(w.autosaveNow() && read(kept[0]) != theirs, "the remaining window did not take the Auto Save file over");
  w.saveOnExit();
  w.keepPaper();
  CHECK(read(kept[1]) != theirs, "the remaining window did not take the exit state over");
  if (printed) {
    const QDir folder(QFileInfo(kept[2]).absolutePath());
    const QStringList copies = folder.entryList({"97-other-window-*.paper"});
    CHECK(read(kept[2]) == mine && copies.size() == 1 && read(folder.filePath(copies.value(0))) == roll,
          "the two windows printed independently but both rolls did not survive");
    for (const QString &copy : copies) QFile::remove(folder.filePath(copy));
  } else {
    CHECK(npq_paper_lines(w.face()->app()) == 1 && read(kept[2]) == roll, "the idle window lost the first window's printout");
  }
  for (int i = 0; i < 2; i++) {   // what the first window left is still there, under a name of its own
    const QDir folder(QFileInfo(kept[i]).absolutePath());
    const QStringList copies = folder.entryList({"97-other-window-*.nst"});
    CHECK(copies.size() == 1 && read(folder.filePath(copies.value(0))) == theirs, "the first window's %s was not kept at the takeover", names[i]);
    for (const QString &copy : copies) QFile::remove(folder.filePath(copy));
  }
  if (!printed) {   // The first window goes and this one loads its calculator again before the 5 s are over: what the first one saved comes
      // back, not the calculator that has just been opened.
    const QString p35 = catalogPath("/35/35.kml");
    for (const QString &path : kept) QFile::remove(path);
    w.setOption(NPQ_OPT_AUTOSAVE, true);
    w.setOption(NPQ_OPT_EXIT_SAVE, false);
    w.openDocument(p35);
    w.openDocument(p97);   // the keeper, on a new calculator: it saves what the first window is taken to have left
    run(w.face(), 0.3);
    press(w.face(), Qt::Key_7, "7", 16);
    run(w.face(), 0.3);
    const QString left = display(w.face());
    CHECK(left.contains("7") && w.autosaveNow(), "the HP-97 shows '%s' after 7", qPrintable(left));
    w.openDocument(p35);
    QProcess first;
    first.start(QCoreApplication::applicationFilePath(), {"--keep", "keeper:97"});
    CHECK(first.waitForStarted() && first.waitForReadyRead(20000) && first.readLine().startsWith("held"), "the first window did not take the HP-97");
    w.openDocument(p97);
    run(w.face(), 0.3);
    CHECK(display(w.face()) != left, "a second window's new calculator already shows '%s'", qPrintable(left));
    first.closeWriteChannel();
    CHECK(first.waitForFinished(20000), "the first window did not end");
    w.setOption(NPQ_OPT_EXIT_SAVE, true);
    w.openDocument(p97);
    run(w.face(), 0.3);
    CHECK(display(w.face()) == left, "loaded again after the first window had gone: '%s', not its '%s'", qPrintable(display(w.face())), qPrintable(left));
    const QDir folder(QFileInfo(kept[0]).absolutePath());
    for (const QString &copy : folder.entryList({"97-other-window-*.nst"})) QFile::remove(folder.filePath(copy));
    for (QMessageBox *box : w.findChildren<QMessageBox *>()) delete box;
  }
  w.setOption(NPQ_OPT_AUTOSAVE, autosaveWas);
  w.setOption(NPQ_OPT_EXIT_SAVE, exitSaveWas);
  for (const QString &path : kept) QFile::remove(path);
}

static void checkTwoWindows(const QString &root) {
  checkTakeOver(root, false);
  checkTakeOver(root, true);
}

// What the Windows front end does and keeps, item by item.
// The release of a key never comes: the Auto Save timer waits ten seconds for it and then saves, without the key.
static void checkLostKey(const QString &root) {
  const QString p25 = catalogPath("/25/25.kml");
  CHECK(!p25.isEmpty(), "the HP-25 face is needed");
  if (p25.isEmpty()) return;
  npq::MainWindow w(root);
  w.show();
  w.openDocument(p25);
  run(w.face(), 0.3);
  const bool was = w.option(NPQ_OPT_AUTOSAVE);
  w.setOption(NPQ_OPT_AUTOSAVE, true);
  const QString file = w.autosavePath("25");
  QFile::remove(file);
  auto idle = [&] { return npq_save_free(w.face()->app(), 1); };
  auto focusLost = [&] { QFocusEvent out(QEvent::FocusOut, Qt::ActiveWindowFocusReason); QApplication::sendEvent(w.face(), &out); };
  QKeyEvent down(QEvent::KeyPress, Qt::Key_2, Qt::NoModifier, "2");
  QApplication::sendEvent(w.face(), &down);
  run(w.face(), 0.1);
  w.setAutosaveInterval(150);
  QElapsedTimer t;
  t.start();
  while (t.elapsed() < 14000 && !QFileInfo::exists(file)) { QApplication::processEvents(); QThread::msleep(10); }
  const qint64 after = t.elapsed();
  w.setAutosaveInterval(600000);
  CHECK(QFileInfo::exists(file) && after >= 9500, "with a key down the Auto Save file %s after %lld ms",
        QFileInfo::exists(file) ? "came" : "was missing", static_cast<long long>(after));
  QFile f(file);
  const QByteArray text = f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
  const int flag = text.indexOf("\"key_flag\""), data = flag < 0 ? -1 : text.indexOf("data=\"", flag);
  CHECK(data > 0 && text.at(data + 6) == '0', "the Auto Save file has the key down");
  CHECK(!idle(), "the save let go of the key");
  focusLost();
  CHECK(idle(), "the key stays down when the window loses the focus");
  npq_key(w.face()->app(), 9999, '3', true);   // held by something else than the window's keyboard, such as the mouse
  run(w.face(), 0.1);
  CHECK(!idle(), "no key down");
  focusLost();
  CHECK(idle(), "a key not held by the keyboard stays down when the window loses the focus");
  QFile::remove(file);
  w.setOption(NPQ_OPT_AUTOSAVE, was);
}

static void checkKept(const QString &root) {
  const QString p15 = catalogPath("/15c-adaptive/15c.kml"), p35 = catalogPath("/35/35.kml"), p97 = catalogPath("/97/97.kml"),
                p41 = catalogPath("/41cv/41cv.kml");
  CHECK(!p15.isEmpty() && !p35.isEmpty() && !p97.isEmpty() && !p41.isEmpty(), "the HP-15C, HP-35, HP-97 and HP-41CV faces are needed");
  if (p15.isEmpty() || p35.isEmpty() || p97.isEmpty() || p41.isEmpty()) return;
  QTemporaryDir files;
  {
    QSettings &prefs = npq::settings();
    for (const char *key : {"shownOrientation/15c", "orientationLock/15c", "compact/15c", "variant/15c", "keymapLabels/15c", "magnify/15c L",
                            "magnify/15c P", "recent"}) prefs.remove(key);
  }
  {
    npq::MainWindow w(root);
    w.show();
    QFile::remove(w.savedStatePath("15c"));
    QFile::remove(w.autosavePath("15c"));
    w.openDocument(p15);
    run(w.face(), 0.3);
    tapOn(w.face());   // ON
    run(w.face(), 0.5);
    for (int i = 0; i < 3; i++) press(w.face(), Qt::Key_Return, "\r", 36);   // the first key after a start can be lost
    run(w.face(), 0.3);

    // Copy Display as Value: 1,234.5000 on the display is the number 1234.5000, without the digit grouping.
    const struct { int key; const char *text; int scan; } keys[] = {{Qt::Key_1, "1", 10}, {Qt::Key_2, "2", 11}, {Qt::Key_3, "3", 12},
                                                                   {Qt::Key_4, "4", 13}, {Qt::Key_Period, ".", 60}, {Qt::Key_5, "5", 14}};
    for (const auto &k : keys) { press(w.face(), k.key, k.text, k.scan); run(w.face(), 0.3); }
    press(w.face(), Qt::Key_Return, "\r", 36);
    run(w.face(), 0.5);
    CHECK(display(w.face()).contains("1,234.5"), "the HP-15C shows '%s' after 1234.5 ENTER", qPrintable(display(w.face())));
    QGuiApplication::clipboard()->setText("nothing");
    if (QAction *copy = item(w, "Copy Display as Value")) copy->trigger();
    CHECK(QGuiApplication::clipboard()->text() == "1234.5000", "Copy Display as Value gave '%s' for the display '%s'",
          qPrintable(QGuiApplication::clipboard()->text()), qPrintable(display(w.face())));

    // Recent Calculators names the calculator, not its file (every face of every model is a "<model>.kml").
    {
      QAction *recent = item(w, "Recent Calculators");
      const QList<QAction *> entries = recent && recent->menu() ? recent->menu()->actions() : QList<QAction *>();
      CHECK(!entries.isEmpty() && entries.first()->text().startsWith("HP-15C"), "the newest Recent Calculators entry reads '%s'",
            entries.isEmpty() ? "" : qPrintable(entries.first()->text()));
    }

    // Magnify Display: its mark is the open calculator's, and the choice comes back with the calculator.
    QAction *magnify = item(w, "Magnify Display");
    if (magnify) {
      CHECK(!npq_magnify(w.face()->app()) && !magnify->isChecked(), "the HP-15C opened magnified");
      magnify->trigger();
      CHECK(npq_magnify(w.face()->app()) && magnify->isChecked(), "Magnify Display did not turn on");
    }
    // Compact Mode and Show Keyboard Mappings likewise.
    const bool compact = npq_has_compact(w.face()->app()), labels = npq_keymap_labels_available(w.face()->app());
    CHECK(compact && labels, "the adaptive HP-15C offers Compact Mode (%d) and Show Keyboard Mappings (%d)", compact, labels);
    if (compact && !npq_compact(w.face()->app())) w.toggleCompact();
    if (QAction *show = item(w, "Show Keyboard Mappings")) if (labels && !npq_keymap_labels(w.face()->app())) show->trigger();
    CHECK(npq_compact(w.face()->app()) && npq_keymap_labels(w.face()->app()), "Compact Mode or Show Keyboard Mappings did not turn on");
    w.openDocument(p35);
    run(w.face(), 0.2);
    if (magnify) CHECK(magnify->isChecked() == npq_magnify(w.face()->app()), "Magnify Display is %s for the HP-35 but its mark is %s",
                       npq_magnify(w.face()->app()) ? "on" : "off", magnify->isChecked() ? "set" : "clear");
    w.openDocument(p15);
    run(w.face(), 0.2);
    CHECK(npq_magnify(w.face()->app()), "the HP-15C came back without its Magnify Display");
    if (magnify) CHECK(magnify->isChecked(), "the HP-15C came back without the Magnify Display mark");
    CHECK(npq_compact(w.face()->app()), "the HP-15C came back without its Compact Mode");
    CHECK(npq_keymap_labels(w.face()->app()), "the HP-15C came back without its keyboard mappings");
  }
  {   // the next session
    npq::MainWindow w(root);
    w.show();
    w.openDocument(p15);
    run(w.face(), 0.2);
    CHECK(npq_magnify(w.face()->app()) && npq_compact(w.face()->app()) && npq_keymap_labels(w.face()->app()),
          "the next session's HP-15C: Magnify Display %d, Compact Mode %d, keyboard mappings %d", npq_magnify(w.face()->app()),
          npq_compact(w.face()->app()), npq_keymap_labels(w.face()->app()));
    if (npq_magnify(w.face()->app())) if (QAction *magnify = item(w, "Magnify Display")) magnify->trigger();   // as a new user has it, for the other sections
    if (npq_compact(w.face()->app())) w.toggleCompact();
    if (npq_keymap_labels(w.face()->app())) if (QAction *show = item(w, "Show Keyboard Mappings")) show->trigger();
    CHECK(!npq_magnify(w.face()->app()) && !npq_compact(w.face()->app()) && !npq_keymap_labels(w.face()->app()), "the three choices did not turn off");

    // File > New Window with Single Instance on would only bring this window forward: grayed, as on Windows.
    QAction *fresh = item(w, "New Window");
    if (fresh) {
      CHECK(fresh->isEnabled(), "New Window is grayed without Single Instance");
      w.setOption(NPQ_OPT_SINGLE, true);
      CHECK(!fresh->isEnabled(), "New Window is offered with Single Instance on, where it opens no window");
      w.setOption(NPQ_OPT_SINGLE, false);
      CHECK(fresh->isEnabled(), "New Window stayed grayed after Single Instance was turned off");
    }
  }
  {   // The printed paper is the calculator's, kept while another calculator is open and for the next session.
    npq::MainWindow w(root);
    w.show();
    w.openDocument(p97);
    run(w.face(), 0.3);
    const QString roll = files.path() + "/roll.paper";
    {
      QFile f(roll);
      CHECK(f.open(QIODevice::WriteOnly), "cannot prepare the roll");
      for (int line = 0; line < 6; line++) {
        QByteArray columns(168, 0);
        for (int x = 0; x < 168; x++) columns[x] = char((x + line) % 3 == 0 ? 0x7e : 0x00);
        f.write(columns);
      }
    }
    CHECK(npq_paper_file(w.face()->app(), roll.toUtf8().constData(), false) && npq_paper_lines(w.face()->app()) == 6, "the paper roll was not loaded");
    w.openDocument(p35);
    run(w.face(), 0.2);
    w.openDocument(p97);
    run(w.face(), 0.2);
    CHECK(npq_paper_lines(w.face()->app()) == 6, "the HP-97 came back with %u lines of paper, not the 6 it had printed", npq_paper_lines(w.face()->app()));
    w.close();
  }
  {
    npq::MainWindow w(root);
    w.show();
    w.openDocument(p97);
    run(w.face(), 0.2);
    CHECK(npq_paper_lines(w.face()->app()) == 6, "the next session's HP-97 has %u lines of paper, not 6", npq_paper_lines(w.face()->app()));
    CHECK(w.tearPaper(false) && npq_paper_lines(w.face()->app()) == 0, "the paper was not torn off");
    w.openDocument(p35);
    w.openDocument(p97);
    CHECK(npq_paper_lines(w.face()->app()) == 0, "torn-off paper came back (%u lines)", npq_paper_lines(w.face()->app()));
  }
  {   // Auto Save Files keeps a calculator when another takes its place by any way (here File > Open), and after a crash the
      // recovery autosave, newer than the state of the last proper exit, is what comes back.
    npq::MainWindow w(root);
    w.show();
    w.setOption(NPQ_OPT_AUTOSAVE, true);
    w.openDocument(p15);
    run(w.face(), 0.3);
    tapOn(w.face());   // a fresh HP-15C starts off; ON is wherever this orientation put it
    run(w.face(), 0.3);
    QFile::remove(w.autosavePath("15c"));
    press(w.face(), Qt::Key_4, "4", 13);
    run(w.face(), 0.3);
    const QString four = display(w.face());
    w.openDocument(p35);
    CHECK(QFileInfo::exists(w.autosavePath("15c")), "Auto Save Files kept nothing of the HP-15C that the HP-35 replaced");
    w.setOption(NPQ_OPT_EXIT_SAVE, true);
    w.openDocument(p15);
    run(w.face(), 0.3);
    CHECK(display(w.face()) == four, "the HP-15C came back as '%s', left as '%s'", qPrintable(display(w.face())), qPrintable(four));
    w.autosaveNow();
    w.saveOnExit();   // a proper exit ...
    press(w.face(), Qt::Key_2, "2", 11);
    run(w.face(), 0.3);
    const QString later = display(w.face());
    CHECK(later != four && w.autosaveNow(), "no later autosave to recover ('%s')", qPrintable(later));   // ... then work, a periodic save, and a crash
    QFile exitState(w.savedStatePath("15c"));
    CHECK(exitState.open(QIODevice::ReadWrite) && exitState.setFileTime(QDateTime::currentDateTime().addSecs(-30), QFileDevice::FileModificationTime), "the exit state's time could not be set");
    exitState.close();
    npq::MainWindow next(root);
    next.show();
    next.openDocument(p15);
    run(next.face(), 0.3);
    CHECK(display(next.face()) == later, "after a crash the HP-15C shows '%s', not the autosaved '%s'", qPrintable(display(next.face())), qPrintable(later));
    next.setOption(NPQ_OPT_AUTOSAVE, false);
    next.setOption(NPQ_OPT_EXIT_SAVE, false);
    QFile::remove(w.autosavePath("15c"));
    QFile::remove(w.autosavePath("35"));
    QFile::remove(w.savedStatePath("15c"));
  }
  {   // After Factory Reset the newest state of the model is the fresh one, not a state saved before the reset.
    npq::MainWindow w(root);
    w.show();
    w.openDocument(p15);
    run(w.face(), 0.3);
    CHECK(w.autosaveNow(), "no autosave to be older than the reset");
    QFile old(w.autosavePath("15c"));
    CHECK(old.open(QIODevice::ReadWrite) && old.setFileTime(QDateTime::currentDateTime().addSecs(-3600), QFileDevice::FileModificationTime), "the autosave's time could not be set");
    old.close();
    QFile::remove(w.savedStatePath("15c"));
    w.factoryReset(false);
    const QString newest = w.latestState("15c");
    CHECK(newest.contains("FactoryReset"), "after Factory Reset the state to resume is %s", qPrintable(newest));
    QFile::remove(newest);
    QFile::remove(w.autosavePath("15c"));
  }
  {   // A Recent Calculators entry whose file is gone offers to leave the list, and leaves it on Yes.
    npq::MainWindow w(root);
    w.show();
    w.openDocument(p41);
    run(w.face(), 0.3);
    const QString lod = files.path() + "/gone.lod";
    CHECK(w.exportLod(lod) && w.openDocument(lod), "no V41 configuration to list");
    QFile::remove(lod);
    auto entry = [&w]() -> QAction * {
      QAction *recent = item(w, "Recent Calculators");
      for (QAction *a : recent && recent->menu() ? recent->menu()->actions() : QList<QAction *>()) if (a->text() == "gone.lod") return a;
      return nullptr;
    };
    CHECK(entry() != nullptr, "Recent Calculators does not list the configuration that was opened");
    bool asked = false;
    if (QAction *a = entry()) {
      answerWhenAsked(QMessageBox::No, &asked);
      a->trigger();
      CHECK(asked && entry() != nullptr, "an entry whose file is gone: asked %d, still listed after No %d", asked, entry() != nullptr);
    }
    asked = false;
    if (QAction *a = entry()) {
      answerWhenAsked(QMessageBox::Yes, &asked);
      a->trigger();
      CHECK(asked && entry() == nullptr, "an entry whose file is gone: asked %d, still listed after Yes %d", asked, entry() != nullptr);
    }
    g_expectAsk = false;
  }
  {   // The program's folder is another one at each start (an AppImage): the last calculator opens again, and the recent list stays usable.
    const QString calculators = QFileInfo(root).absoluteFilePath(), name = "/" + QFileInfo(calculators).fileName() + "/";
    const auto inside = [&name](const QString &path) { return path.mid(path.lastIndexOf(name) + name.size()); };
    QStringList folders;
    for (const char *start : {"/start1", "/start2", "/start3"}) {
      const QString folder = files.path() + start + "/nonpareil-plus";
      CHECK(QDir().mkpath(folder) && QFile::link(calculators, folder + "/faceplates") && QFile::link(calculators, folder + "/calculators"),
            "the folder %s could not be made", qPrintable(folder));
      folders << folder + "/faceplates";
    }
    // The user's own files, gone too: one with the name of ours, and one in a folder of the same name.
    const QStringList own = {files.path() + "/mine/97.kml", files.path() + "/faceplates/" + inside(p97)};
    QSettings &prefs = npq::settings();
    prefs.setValue("recent", QStringList{folders[0] + "/" + inside(p35), own[0], folders[1] + "/" + inside(p97), own[1],
                                         folders[0] + "/" + inside(p97), folders[1] + "/" + inside(p35)});
    prefs.setValue("last", folders[1] + "/" + inside(p97));
    prefs.sync();
    QFile::remove(folders[0]);
    QFile::remove(folders[1]);
    npq::MainWindow w(folders[2]);
    w.show();
    const auto listed = [&w] {
      QAction *recent = item(w, "Recent Calculators");
      QStringList paths;
      for (QAction *a : recent && recent->menu() ? recent->menu()->actions() : QList<QAction *>()) paths << a->toolTip();
      return paths;
    };
    QStringList wanted = {folders[2] + "/" + inside(p35), own[0], folders[2] + "/" + inside(p97), own[1]};
    CHECK(listed() == wanted, "from another folder Recent Calculators lists %s", qPrintable(listed().join(" ")));
    CHECK(w.openLastOrDefault() && !qstrcmp(npq_model(w.face()->app()), "97"), "from another folder the HP-%s opens, not the last calculator",
          w.face()->app() ? npq_model(w.face()->app()) : "(none)");
    wanted.move(2, 0);
    CHECK(listed() == wanted, "after the last calculator opened Recent Calculators lists %s", qPrintable(listed().join(" ")));
    prefs.remove("recent");
    prefs.remove("last");
  }
  {   // On a screen of another scale the face is drawn again for that scale (the window's size in logical pixels does not change).
    npq::MainWindow w(root);
    w.show();
    w.openDocument(p15);
    w.face()->setRatioForTest(1.0);
    run(w.face(), 0.3);
    const QSize box = w.face()->faceRect().size();
    const int before = npq_width(w.face()->app());
    w.face()->setRatioForTest(2.0);
    run(w.face(), 0.2);
    const auto near = [](int a, int b) { return std::abs(a - b) <= 2; };   // the core fits the face's own proportions into the box
    CHECK(near(before, box.width()) && near(npq_width(w.face()->app()), 2 * box.width()) && near(npq_height(w.face()->app()), 2 * box.height()),
          "on a screen of scale 2 the face is %dx%d pixels for a %dx%d box (it was %d wide at scale 1)", npq_width(w.face()->app()),
          npq_height(w.face()->app()), box.width(), box.height(), before);
    CHECK(w.face()->faceRect().size() == box, "the face's place changed with the screen's scale");
  }
  {   // The HP-65's Program Library: OK on "Loading replaces its entire program memory" loads the program.
    const QString p65 = catalogPath("/65/65.kml");
    if (!p65.isEmpty()) {
      npq::MainWindow w(root);
      w.show();
      w.openDocument(p65);
      run(w.face(), 0.3);
      w.showProgramLibrary();
      npq::ProgramLibraryWindow *pl = w.programLibrary();
      if (pl && pl->hasLibrary()) {
        pl->setAllModels(true);   // the library has no listing of the HP-65's own: this one is the HP-38E's, converted
        bool picked = false;
        for (int b = 0; b < pl->bookCount() && !picked; b++) {
          pl->selectBook(b);
          for (int r = 0; r < pl->rowCount() && !picked; r++)
            picked = pl->rowText(r, 0) == "Operating Leverage" && pl->selectRow(r) && pl->planText().contains("on the HP-65?");
        }
        CHECK(picked, "the library has no Operating Leverage for the HP-65");
        if (picked) {
          const QString message = pl->loadSelected(0);   // OK: the question has no Yes and No
          CHECK(message.contains("Loaded and verified"), "after OK the HP-65's program was not loaded: %s", qPrintable(message));
        }
      }
    }
  }
  {   // macOS: each key has its own number, though Qt gives no scan code there and the Mac's code of the letter A is 0.
    const quint32 codes[] = {0x1d, 0x00, 0x17, 0x16, 0x32, 0x38, 0x3b};   // 0, A, 5, 6, the key left of 1, Shift, Control
    QSet<quint32> numbers;
    for (const quint32 code : codes) {
      const quint32 number = npq::macKeyNumber(0, code);
      CHECK(number != 0, "the Mac's key code %u has no number", code);
      numbers.insert(number);
    }
    CHECK(numbers.size() == 7, "seven keys of a Mac have %d numbers", int(numbers.size()));
    CHECK(npq::macKeyNumber(49, 0) == 49, "a scan code that is there does not count");
  }
  {   // The HP-75's Ctrl keys of its keyboard table: EDIT, FETCH, RUN, SST and CMDS, as the control codes the core knows.
    const auto host = [](int key, Qt::KeyboardModifiers mods, const QString &text, bool hp75) {
      QKeyEvent e(QEvent::KeyPress, key, mods, text);
      return npq::hostKey(&e, hp75);
    };
    CHECK(host(Qt::Key_E, ctrlMod(), QString(QChar(5)), true) == 5, "Ctrl+E on the HP-75 is %d, not EDIT's 5", host(Qt::Key_E, ctrlMod(), QString(QChar(5)), true));
    CHECK(host(Qt::Key_F, ctrlMod(), QString(), true) == 6, "Ctrl+F on the HP-75 is not FETCH's 6");
    CHECK(host(Qt::Key_R, ctrlMod(), QString(), true) == 18, "Ctrl+R on the HP-75 is not RUN's 18");
    CHECK(host(Qt::Key_T, ctrlMod(), QString(), true) == 20, "Ctrl+T on the HP-75 is not SST's 20");
    CHECK(host(Qt::Key_Return, ctrlMod(), QString("\r"), true) == 10, "Ctrl+Enter on the HP-75 is not CMDS's 10");
    CHECK(host(Qt::Key_Return, Qt::NoModifier, QString("\r"), true) == 13, "Enter on the HP-75 is not RTN");
    CHECK(host(Qt::Key_E, Qt::NoModifier, QString("e"), true) == 'e', "e on the HP-75 is not typed");
    CHECK(host(Qt::Key_E, ctrlMod(), QString(QChar(5)), false) == 0, "Ctrl+E reaches a calculator that is no HP-75");
    CHECK(host(Qt::Key_Tab, Qt::NoModifier, QString("\t"), false) == 9, "Tab is not the shift key");
    CHECK(host(Qt::Key_Tab, ctrlMod(), QString("\t"), false) == 0, "Ctrl+Tab reaches a calculator that is no HP-75");
    CHECK(host(Qt::Key_Tab, ctrlMod(), QString("\t"), true) == 9, "Ctrl+Tab on the HP-75 is not TAB");
  }
  {   // "Emulation speed (hold F12 for 16x)", the View menu says: held, 16 times the speed; let go or the focus lost, the chosen speed.
    npq::MainWindow w(root);
    w.show();
    w.openDocument(p15);
    run(w.face(), 0.2);
    npq_app *a = w.face()->app();
    const double chosen = npq_speed(a);
    const auto key = [&w](QEvent::Type type, int code, Qt::KeyboardModifiers mods, int scan) {
      QKeyEvent e(type, code, mods, scan, 0, 0, QString());
      QApplication::sendEvent(w.face(), &e);
    };
    if (chosen != 0) {
      key(QEvent::KeyPress, ctrlKey(), ctrlMod(), 37);   // Ctrl+Tab changes nothing
      key(QEvent::KeyPress, Qt::Key_Tab, ctrlMod(), 23);
      CHECK(npq_speed(a) == chosen, "with Ctrl+Tab held the speed is %gx, not the chosen %gx", npq_speed(a), chosen);
      key(QEvent::KeyRelease, ctrlKey(), Qt::NoModifier, 37);
      key(QEvent::KeyRelease, Qt::Key_Tab, Qt::NoModifier, 23);
      CHECK(npq_speed(a) == chosen, "after Ctrl+Tab the speed is %gx, not the chosen %gx", npq_speed(a), chosen);
      key(QEvent::KeyPress, Qt::Key_F12, Qt::NoModifier, 96);
      CHECK(npq_speed(a) == 16.0, "with F12 held the speed is %gx, not 16x", npq_speed(a));
      key(QEvent::KeyRelease, Qt::Key_F12, Qt::NoModifier, 96);
      CHECK(npq_speed(a) == chosen, "after F12 the speed is %gx, not the chosen %gx", npq_speed(a), chosen);
      key(QEvent::KeyPress, Qt::Key_F12, Qt::NoModifier, 96);
      CHECK(npq_speed(a) == 16.0, "with F12 held again the speed is %gx, not 16x", npq_speed(a));
      QFocusEvent out(QEvent::FocusOut, Qt::ActiveWindowFocusReason);
      QApplication::sendEvent(w.face(), &out);
      CHECK(npq_speed(a) == chosen, "with the focus lost while F12 is held the speed is %gx, not the chosen %gx", npq_speed(a), chosen);
      key(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier, 23);   // Tab alone is the calculator's shift, no hold
      CHECK(npq_speed(a) == chosen, "Tab alone changed the speed to %gx", npq_speed(a));
      key(QEvent::KeyRelease, Qt::Key_Tab, Qt::NoModifier, 23);
    }
  }
  {   // A name typed without an extension takes the chosen file type's (a paper exported as "Portable bitmap" is one, an HP-41 program is .raw).
    CHECK(npq::MainWindow::saveName("/t/roll", "Portable bitmap (*.pbm)") == "/t/roll.pbm", "no .pbm on a name without extension: %s",
          qPrintable(npq::MainWindow::saveName("/t/roll", "Portable bitmap (*.pbm)")));
    CHECK(npq::MainWindow::saveName("/t.d/PRIMES", "HP-41 program (*.raw)") == "/t.d/PRIMES.raw", "no .raw on a program without extension");
    CHECK(npq::MainWindow::saveName("/t/roll.png", "Portable bitmap (*.pbm)") == "/t/roll.png", "a typed extension was changed");
    QTemporaryDir kept;   // the completed name is another file's: the save dialog did not ask about it, so this does
    { QFile f(kept.filePath("roll.pbm")); CHECK(f.open(QIODevice::WriteOnly), "no test file"); }
    for (const auto answer : {QMessageBox::No, QMessageBox::Yes}) {
      bool asked = false;
      QTimer::singleShot(0, qApp, [&] {
        if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) { asked = true; box->button(answer)->click(); }
      });
      const QString name = npq::MainWindow::saveName(kept.filePath("roll"), "Portable bitmap (*.pbm)");
      CHECK(asked && name == (answer == QMessageBox::Yes ? kept.filePath("roll.pbm") : QString()), "a file that exists would be replaced without asking (%s)", qPrintable(name));
    }
    CHECK(npq::MainWindow::saveName("/t/roll", "All files (*)") == "/t/roll" && npq::MainWindow::saveName("", "x (*.txt)").isEmpty(), "a name was changed with no type chosen");
  }
  {   // A saved state is its calculator's: opened with no calculator on screen (from a file manager), or another model's, it brings its own.
    const QString state = files.path() + "/thirty-five.nst";
    QString shown;
    {
      npq::MainWindow w(root);
      w.show();
      w.openDocument(p35);
      run(w.face(), 0.3);
      press(w.face(), Qt::Key_7, "7", 16);
      run(w.face(), 0.3);
      shown = display(w.face());
      CHECK(shown.contains("7") && npq_state_save(w.face()->app(), state.toUtf8().constData()), "no HP-35 state to open ('%s')", qPrintable(shown));
    }
    npq::MainWindow w(root);
    w.show();
    CHECK(w.openDocument(state), "a saved state did not open in a window with no calculator");
    CHECK(w.face()->app() && !qstrcmp(npq_model(w.face()->app()), "35"), "the state's HP-35 is not open");
    if (w.face()->app()) { run(w.face(), 0.3); CHECK(display(w.face()) == shown, "the state shows '%s', saved '%s'", qPrintable(display(w.face())), qPrintable(shown)); }
    w.openDocument(p15);
    CHECK(w.openDocument(state), "an HP-35 state did not open while the HP-15C was on screen");
    CHECK(w.face()->app() && !qstrcmp(npq_model(w.face()->app()), "35"), "the HP-35 state left the %s open", w.face()->app() ? npq_model(w.face()->app()) : "nothing");
    if (w.face()->app()) { run(w.face(), 0.3); CHECK(display(w.face()) == shown, "the state shows '%s', saved '%s'", qPrintable(display(w.face())), qPrintable(shown)); }
    // A compressed state, as the original Nonpareil wrote its files, opens in the same two ways.
    const QString packed = files.path() + "/packed.nst";
    QProcess gzip;
    gzip.setStandardOutputFile(packed);
    gzip.start("gzip", {"-c", state});
    CHECK(gzip.waitForFinished() && gzip.exitCode() == 0 && QFileInfo(packed).size() > 0, "gzip did not write the compressed state");
    w.openDocument(p15);
    CHECK(w.openDocument(packed), "a compressed HP-35 state did not open while the HP-15C was on screen");
    CHECK(w.face()->app() && !qstrcmp(npq_model(w.face()->app()), "35"), "the compressed HP-35 state left the %s open", w.face()->app() ? npq_model(w.face()->app()) : "nothing");
    npq::MainWindow empty(root);
    empty.show();
    CHECK(empty.openDocument(packed), "a compressed state did not open in a window with no calculator");
    if (empty.face()->app()) { run(empty.face(), 0.3); CHECK(display(empty.face()) == shown, "the compressed state shows '%s', saved '%s'", qPrintable(display(empty.face())), qPrintable(shown)); }
  }
  {   // A V41 configuration is a document: Recent Calculators (and a file manager, and the command line) opens it.
    npq::MainWindow w(root);
    w.show();
    w.openDocument(p41);
    run(w.face(), 0.5);
    const QString lod = files.path() + "/kept.lod";
    CHECK(w.exportLod(lod), "no V41 configuration was written");
    w.openDocument(p35);
    CHECK(w.openDocument(lod), "the V41 configuration did not open as a document");
    CHECK(QString::fromUtf8(npq_model(w.face()->app())).startsWith("41"), "the configuration left the %s open", npq_model(w.face()->app()));
    w.openDocument(p35);
    QAction *recent = item(w, "Recent Calculators");
    QAction *entry = nullptr;
    for (QAction *a : recent && recent->menu() ? recent->menu()->actions() : QList<QAction *>()) if (a->text() == "kept.lod") entry = a;
    CHECK(entry != nullptr, "Recent Calculators does not list the configuration");
    if (entry) entry->trigger();
    CHECK(QString::fromUtf8(npq_model(w.face()->app())).startsWith("41"), "the recent configuration left the %s open", npq_model(w.face()->app()));
  }
}

// A saved state with two HP-41 modules that cannot be installed together opens without one of them, and a message says which: opened
// as a document (with its calculator open or not), resumed by Choose Calculator, restored when the model opens; a V41 configuration
// whose memory does not fit says so too. A state that fits says nothing.
static void checkLeftOut(const QString &root) {
  const QString p41 = catalogPath("/41cv/41cv.kml"), p35 = catalogPath("/35/35.kml");
  CHECK(!p41.isEmpty() && !p35.isEmpty(), "the HP-41CV and HP-35 faces are needed");
  if (p41.isEmpty() || p35.isEmpty()) return;
  const auto told = [](npq::MainWindow &w, const char *title, const char *part) {   // the one message shown, which is then closed
    for (int i = 0; i < 5; i++) QApplication::processEvents();
    const QList<QMessageBox *> boxes = w.findChildren<QMessageBox *>();
    const QString shown = boxes.isEmpty() ? QString()
                          : !boxes[0]->windowTitle().isEmpty() ? boxes[0]->windowTitle() : boxes[0]->objectName();
    const bool ok = part ? boxes.size() == 1 && shown == title && boxes[0]->text().contains(part)
                         : boxes.isEmpty();
    if (!ok) std::fprintf(stderr, "%s: %d message(s) title='%s'%s%s\n", title, int(boxes.size()), boxes.isEmpty() ? "" : qPrintable(boxes[0]->windowTitle()), boxes.isEmpty() ? "" : ": ", boxes.isEmpty() ? "" : qPrintable(boxes[0]->text()));
    if (const char *shots = part ? std::getenv("NPQ_UI_SHOTS") : nullptr)
      if (!boxes.isEmpty()) boxes[0]->grab().save(QString("%1/left-out-%2.png").arg(shots, QString(title).section(' ', 0, 0).toLower()));   // to look at
    qDeleteAll(boxes);
    return ok;
  };
  const char *leftOut = "Left out the HP 82160A";
  QTemporaryDir files;
  const QString fits = files.path() + "/fits.nst", state = files.path() + "/conflict.nst";
  {
    npq::MainWindow w(root);
    w.show();
    QFile::remove(w.savedStatePath("41cv"));
    QFile::remove(w.autosavePath("41cv"));
    CHECK(w.openDocument(p41), "the HP-41CV did not open");
    char why[256] = "";
    CHECK(npq_module_install(w.face()->app(), (root + "/modules/82143a.mod").toUtf8().constData(), 2, why, sizeof why), "no printer: %s", why);
    CHECK(npq_state_save(w.face()->app(), fits.toUtf8().constData()), "no state was saved");
    QFile in(fits), out(state);
    CHECK(in.open(QIODevice::ReadOnly) && out.open(QIODevice::WriteOnly), "the state cannot be copied");
    QByteArray text = in.readAll();
    const int at = text.indexOf('\n', text.indexOf("<state "));
    CHECK(at > 0, "the state has no <state> line");
    text.insert(at + 1, QString("  <module port=\"3\" path=\"%1/modules/HPIL.MOD\"/>\n").arg(root).toUtf8());
    out.write(text);
    out.close();
    CHECK(w.openDocument(fits) && told(w, "Open State", nullptr), "a state that fits showed a message");
    CHECK(w.openDocument(state) && told(w, "Open State", leftOut), "Open State did not say what it left out");
    w.openDocument(p35);
    CHECK(w.openDocument(state) && told(w, "Open State", leftOut), "Open State from another calculator did not say what it left out");
    // Choose Calculator, set to resume, takes the saved state of the model.
    w.openDocument(p35);
    const QString saved = w.savedStatePath("41cv");
    QDir().mkpath(QFileInfo(saved).absolutePath());
    CHECK(QFile::copy(state, saved), "the saved state cannot be written");
    w.setOptionForTest(NPQ_OPT_AUTOSAVE, false);
    w.setOptionForTest(NPQ_OPT_KNOWN_FRESH, false);
    w.setOptionForTest(NPQ_OPT_KNOWN_RESUME, true);
    w.chooseCalculator(p41);
    CHECK(told(w, "Choose Calculator", leftOut), "Choose Calculator did not say what it left out");
    // Auto Save On Exit: the state comes back when the model opens.
    w.setOptionForTest(NPQ_OPT_EXIT_SAVE, true);
    w.openDocument(p35);
    told(w, "", nullptr);
    CHECK(w.openDocument(p41) && told(w, "Restore state", leftOut), "opening the calculator did not say what its saved state left out");
    w.setOptionForTest(NPQ_OPT_EXIT_SAVE, false);
    QFile::remove(saved);
    // Extended memory alone: V41 gives it addresses that no port of a real HP-41 has.
    const QString lod = files.path() + "/memory.lod";
    QFile v41(lod);
    CHECK(v41.open(QIODevice::WriteOnly) && v41.write("$MODULE NUT-C\n$MODULE EXT-MEM\n:RAM 50 00 01 23 45 67 89 ab\n") > 0, "no V41 configuration");
    v41.close();
    CHECK(w.openLod(lod), "the V41 configuration did not open: %s", npq_hp41_lod_error());
    CHECK(told(w, "V41 configuration", "not restored"), "the V41 configuration did not say what it left out");
  }
}

// A saved state that cannot be restored (here its module's file is gone) is not lost: the calculator says so, starts afresh, and
// neither the exit nor Auto Save writes over it. It is set aside in its folder, where Open State opens it once the file is back.
static void checkNotRestored(const QString &root) {
  const QString p41 = catalogPath("/41cv/41cv.kml");
  CHECK(!p41.isEmpty(), "the HP-41CV face is needed");
  if (p41.isEmpty()) return;
  QTemporaryDir files;
  const QString module = files.path() + "/own.mod", away = files.path() + "/own.away";
  CHECK(QFile::copy(root + "/modules/82143a.mod", module), "no module to copy");
  {   // A module moved with the state is beside the original, not beside the temporary copy.
    npq::MainWindow original(root);
    char why[256] = "";
    const QString state = files.filePath("session.nst"), moved = files.filePath("moved");
    CHECK(original.openFresh(p41) && npq_module_install(original.face()->app(), module.toUtf8().constData(), 2, why, sizeof why)
          && npq_state_save(original.face()->app(), state.toUtf8().constData()), "no state with own.mod: %s", why);
    CHECK(QDir().mkpath(moved) && QFile::rename(module, moved + "/own.mod") && QFile::rename(state, moved + "/session.nst"),
          "could not move state and module");
    for (bool started : {false, true}) {
      npq::MainWindow reader(root);
      if (started) reader.openFresh(catalogPath("/15c/15c.kml"));
      npq_port ports[4];
      CHECK(reader.openDocument(moved + "/session.nst") && npq_module_ports(reader.face()->app(), ports) && ports[1].present &&
            !npq_changed(reader.face()->app()), "opening the moved state %s lost its module", started ? "from another model" : "at startup");
    }
    CHECK(QFile::rename(moved + "/own.mod", module), "could not return the module");
  }
  const auto bytes = [](const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
  const auto holder = [&](const QString &folder, const QByteArray &want) {   // the file of a folder with these bytes
    for (const QFileInfo &i : QDir(folder).entryInfoList(QDir::Files)) if (bytes(i.filePath()) == want) return i.filePath();
    return QString();
  };
  const auto message = [](npq::MainWindow &w) {   // the text of the message shown, which is then closed
    for (int i = 0; i < 5; i++) QApplication::processEvents();
    QString text;
    for (QMessageBox *box : w.findChildren<QMessageBox *>()) {
      text += box->text();
      if (const char *shots = std::getenv("NPQ_UI_SHOTS")) box->grab().save(QString("%1/not-restored.png").arg(shots));   // to look at
      delete box;
    }
    return text;
  };
  QString saved, autosaved;
  {   // Auto Save On Exit writes the state, and it comes back without a word while the module is there.
    npq::MainWindow w(root);
    w.show();
    saved = w.savedStatePath("41cv");
    autosaved = w.autosavePath("41cv");
    QFile::remove(saved);
    QFile::remove(autosaved);
    w.setOptionForTest(NPQ_OPT_AUTOSAVE, false);
    w.setOptionForTest(NPQ_OPT_EXIT_SAVE, true);
    w.setOptionForTest(NPQ_OPT_KNOWN_FRESH, false);
    w.setOptionForTest(NPQ_OPT_KNOWN_RESUME, true);
    CHECK(w.openDocument(p41), "the HP-41CV did not open");
    char why[256] = "";
    CHECK(npq_module_install(w.face()->app(), module.toUtf8().constData(), 2, why, sizeof why), "the module was not installed: %s", why);
    w.close();
    CHECK(QFileInfo::exists(saved), "Auto Save On Exit wrote no state");
  }
  const QByteArray state = bytes(saved);
  {
    npq::MainWindow w(root);
    w.show();
    CHECK(w.openDocument(p41) && message(w).isEmpty() && bytes(saved) == state, "a state that can be restored was not simply restored");
  }
  CHECK(QFile::rename(module, away), "the module's file cannot be moved");
  QString kept;
  {
    npq::MainWindow w(root);
    w.show();
    CHECK(w.openDocument(p41), "the HP-41CV did not open without its module");
    const QString text = message(w);
    CHECK(text.contains("could not be restored"), "the state was not restored and the message is '%s'", qPrintable(text));
    w.close();
    kept = holder(QFileInfo(saved).path(), state);
    CHECK(!kept.isEmpty(), "the exit wrote over the state that could not be restored");
    CHECK(kept.isEmpty() || text.contains(kept), "the message does not name %s", qPrintable(kept));
  }
  {   // Choose Calculator resumes the Auto Save file: the next Auto Save leaves the state alone.
    npq::MainWindow w(root);
    w.show();
    QFile::remove(saved);
    QDir().mkpath(QFileInfo(autosaved).path());
    QFile out(autosaved);
    CHECK(out.open(QIODevice::WriteOnly) && out.write(state) == state.size(), "the Auto Save file cannot be written");
    out.close();
    w.chooseCalculator(p41);
    const QString text = message(w);
    CHECK(text.contains("could not be restored"), "Choose Calculator did not restore the state and the message is '%s'", qPrintable(text));
    run(w.face(), 0.3);
    CHECK(w.autosaveNow(), "Auto Save wrote no file");
    const QString other = holder(QFileInfo(autosaved).path(), state);
    CHECK(!other.isEmpty(), "Auto Save wrote over the state that could not be restored");
    if (!other.isEmpty()) QFile::remove(other);
    // The module is back: Open State opens what was set aside.
    CHECK(QFile::rename(away, module), "the module's file cannot be put back");
    if (!kept.isEmpty()) {
      CHECK(w.openDocument(kept), "Open State does not open the state that was set aside");
      npq_port ports[4];
      CHECK(npq_module_ports(w.face()->app(), ports) && ports[1].present, "the state came back without its module");
      message(w);
    }
    w.setOptionForTest(NPQ_OPT_EXIT_SAVE, false);
  }
  if (!kept.isEmpty()) QFile::remove(kept);
  QFile::remove(saved);
  QFile::remove(autosaved);
}

// Auto Save On Exit that cannot write its file says so, and the window stays.
static void checkExitSaveFails(const QString &root) {
  const QString p25 = catalogPath("/25/25.kml");
  npq::MainWindow w(root);
  w.show();
  const bool was = w.option(NPQ_OPT_EXIT_SAVE), autosaveWas = w.option(NPQ_OPT_AUTOSAVE);
  w.setOption(NPQ_OPT_EXIT_SAVE, false);
  w.setOption(NPQ_OPT_AUTOSAVE, false);
  CHECK(!p25.isEmpty() && w.openDocument(p25), "no HP-25");
  w.setOption(NPQ_OPT_EXIT_SAVE, true);
  const QString folder = QFileInfo(w.savedStatePath("25")).absolutePath();
  int asked = 0;
  QString text, button;
  QTimer timer;
  QObject::connect(&timer, &QTimer::timeout, [&] {
    auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
    if (!box || box->objectName() != "exitSaveAsk") return;
    asked++;
    text = box->text();
    for (QAbstractButton *b : box->buttons()) if (b->text().remove('&') == button) { b->click(); return; }
    box->close();
  });
  timer.start(20);
  const auto close = [&](const QString &choose) {   // the user's own closing: File > Exit
    button = choose;
    asked = 0;
    g_expectAsk = true;
    for (QAction *a : w.findChildren<QAction *>()) if (a->text() == "E&xit") { a->trigger(); break; }
    g_expectAsk = false;
    QApplication::processEvents();
    return asked;
  };
  QDir().mkpath(folder);
  CHECK(QDir().rename(folder, folder + "-aside"), "cannot move the folder of the exit save");
  { QFile block(folder); CHECK(block.open(QIODevice::WriteOnly), "cannot block the folder of the exit save"); }
  run(w.face(), 1);
  press(w.face(), Qt::Key_9, "9", 14);   // one that no one used is not saved
  CHECK(close("Cancel") == 1 && w.isVisible(), "the save failed: %d questions, the window is %s", asked, w.isVisible() ? "open" : "closed");
  CHECK(text.contains(QDir::toNativeSeparators(folder)), "the message does not name the folder: '%s'", qPrintable(text));
  CHECK(close("Close Without Saving") == 1 && !w.isVisible(), "Close Without Saving: %d questions, the window is %s", asked, w.isVisible() ? "open" : "closed");
  w.show();
  CHECK(QFile::remove(folder) && QDir().rename(folder + "-aside", folder), "cannot bring the folder back");
  CHECK(close("Cancel") == 0 && !w.isVisible() && QFileInfo::exists(w.savedStatePath("25")), "a question although the save works, or no save");
  QFile::remove(w.savedStatePath("25"));
  w.setOption(NPQ_OPT_EXIT_SAVE, was);
  w.setOption(NPQ_OPT_AUTOSAVE, autosaveWas);
}

// The settings are whole after a full disk, those of version 1.0 are all there, and a damaged file is said and kept.
static void checkSettingsFile() {
#ifdef Q_OS_MACOS   // there the store is QSettings' own
  std::printf("left out on macOS: a full disk and damaged settings, which the program looks after on Linux only\n");
  return;
#endif
  QSettings &s = npq::settings();
  const auto bytes = [](const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
  s.setValue("test/filler", QString(5000, 'x'));
  s.sync();
  const QByteArray good = bytes(s.fileName());
  CHECK(good.size() > 5000, "the settings are not written: %d bytes", int(good.size()));
  struct rlimit was;
  getrlimit(RLIMIT_FSIZE, &was);
  const struct rlimit small = {1000, was.rlim_max};   // enough for Qt's lock file
  const auto signalWas = std::signal(SIGXFSZ, SIG_IGN);
  setrlimit(RLIMIT_FSIZE, &small);
  s.setValue("test/more", 1);
  s.sync();
  setrlimit(RLIMIT_FSIZE, &was);
  std::signal(SIGXFSZ, signalWas);
  CHECK(bytes(s.fileName()) == good, "a full disk left %d bytes of the settings' %d", int(bytes(s.fileName()).size()), int(good.size()));
  s.setValue("test/more", 2);
  s.sync();
  CHECK(bytes(s.fileName()).contains("\nmore=2\n"), "the settings are not written once there is room again");
  s.remove("test");
  // Another process, with a configuration of its own, that changes one setting.
  QTemporaryDir home;
  const QString folder = home.path() + "/nonpareil-plus", conf = folder + "/nonpareil-plus.conf";
  QDir().mkpath(folder);
  const auto write = [&](const QByteArray &text) { QFile f(conf); return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(text) == text.size(); };
  const auto start = [&] {
    QProcess p;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert("XDG_CONFIG_HOME", home.path());
    env.insert("TMPDIR", home.path() + "/no-such-folder");   // only the folder of the settings counts
    p.setProcessEnvironment(env);
    p.start(QCoreApplication::applicationFilePath(), {"--settings"});
    p.waitForFinished(20000);
    return p.readAllStandardOutput();
  };
  const auto all = [](const QString &path) {   // as version 1.0 reads them
    const QSettings plain(path, QSettings::NativeFormat);
    QMap<QString, QVariant> map;
    for (const QString &key : plain.allKeys()) if (!key.startsWith("test/")) map[key] = plain.value(key);
    return map;
  };
  QByteArray first = start(), second = start();
  std::printf("without settings: %s%s", first.constData(), second.constData());
  CHECK(first == "start 1\n" && second == "start 2, read true 0.5 one a|b -\n", "without settings");
  CHECK(QDir(folder).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot) == QStringList{"nonpareil-plus.conf"}, "something is left beside the settings");
  const QString fixture = QString(NP_SOURCE_DIR) + "/tests/fixtures/settings-1.0.conf";   // written by the released version 1.0
  const QByteArray released = bytes(fixture);
  const auto expected = all(fixture);
  CHECK(expected.size() == 36 && expected["window/geometry"].toByteArray().size() == 66 && expected["recent"].toStringList().size() == 4 &&
        expected["hp75/HpilDisc1"].toString() == "/home/user/a disc, one;two.dat", "the settings of version 1.0: %d", int(expected.size()));
  CHECK(write(released), "not written");
  for (int i = 1; i <= 2; i++) {
    const QByteArray said = start();
    CHECK(said == (i == 1 ? first : second), "start %d with the settings of version 1.0: '%s'", i, said.constData());
    const auto now = all(conf);
    for (auto k = expected.begin(); k != expected.end(); ++k)
      CHECK(now.contains(k.key()) && now[k.key()] == k.value(), "start %d changed the setting %s", i, qPrintable(k.key()));
    CHECK(now.size() == expected.size(), "start %d: %d settings, not %d", i, int(now.size()), int(expected.size()));
  }
  const QByteArray bad = "no settings\n";
  if (geteuid()) {   // a folder that cannot be written: the damaged file stays as it is
    CHECK(write(bad) && QFile::setPermissions(folder, QFile::ReadOwner | QFile::ExeOwner), "no folder without writing");
    const QByteArray said = start();
    CHECK(said.contains("NOTICE") && said.contains("not saved as long as") && bytes(conf) == bad, "damaged and not renamed: '%s'", said.constData());
    QFile::setPermissions(folder, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
  } else std::printf("not run, as root every folder can be written: damaged settings that cannot be renamed\n");
  CHECK(write(bad), "not written");
  QByteArray said = start();
  const QStringList aside = QDir(folder).entryList({"nonpareil-plus-damaged-*.conf"}, QDir::Files);
  CHECK(said.contains("NOTICE") && said.endsWith("start 1\n") && aside.size() == 1 && bytes(folder + "/" + aside.value(0)) == bad, "damaged: '%s'", said.constData());
  CHECK(start() == second, "said again, or not written after a damaged file");
  CHECK(write(QByteArray()), "not written");
  said = start();
  CHECK(said.contains("NOTICE") && said.contains("empty") && said.endsWith("start 1\n"), "settings that version 1.0 left empty: '%s'", said.constData());
  CHECK(start() == second, "said again, or not written after an empty file");
}

// Without a setting, Auto Save On Exit and Keep Proportions are on. A choice made with 1.0 stays, also off.
static void checkDefaults(const QString &root) {
  const QString exitSave = QString("options/%1").arg(NPQ_OPT_EXIT_SAVE);
  QSettings &s = npq::settings();
  const QVariant exitSaveWas = s.value(exitSave), proportionsWas = s.value("proportions");
  const auto both = [&](bool on, const char *what) {
    npq::MainWindow w(root);
    QAction *keep = w.action("Keep Proportions (adaptive faces; hold Ctrl to switch)");
    CHECK(w.option(NPQ_OPT_EXIT_SAVE) == on, "%s: Auto Save On Exit", what);
    CHECK(keep && keep->isChecked() == on, "%s: Keep Proportions", what);
  };
  s.remove(exitSave);
  s.remove("proportions");
  both(true, "without settings");
  s.setValue(exitSave, false);
  s.setValue("proportions", false);
  both(false, "switched off");
  s.setValue(exitSave, true);
  s.setValue("proportions", true);
  both(true, "switched on");
  s.setValue(exitSave, exitSaveWas);
  s.setValue("proportions", proportionsWas);
}

// A calculator that is started new never replaces what was saved before: that is renamed, and stays.
static void checkFreshStart(const QString &root) {
  const QString p25 = catalogPath("/25/25.kml"), p35 = catalogPath("/35/35.kml");
  CHECK(!p25.isEmpty() && !p35.isEmpty(), "the HP-25 and HP-35 faces are needed");
  if (p25.isEmpty() || p35.isEmpty()) return;
  const auto bytes = [](const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
  npq::MainWindow was(root);
  QSettings &conf = npq::settings();
  const unsigned bits[] = {NPQ_OPT_AUTOSAVE, NPQ_OPT_EXIT_SAVE, NPQ_OPT_KNOWN_FRESH, NPQ_OPT_KNOWN_RESUME};
  bool before[4];
  for (int i = 0; i < 4; i++) before[i] = was.option(bits[i]);
  const QString files[] = {was.autosavePath("25"), was.savedStatePath("25")};
  const auto states = [&] {   // every state of the HP-25 in both folders
    QMap<QString, QByteArray> all;
    for (const QString &file : files)
      for (const QFileInfo &f : QFileInfo(file).dir().entryInfoList({"25*.nst"}, QDir::Files)) all[f.filePath()] = bytes(f.filePath());
    return all;
  };
  const auto clear = [&] { for (const QString &path : states().keys()) QFile::remove(path); };
  const auto kept25 = [&] {
    int count = 0;
    for (const QString &path : states().keys()) count += path.contains("-kept-");
    return count;
  };
  bool asked = false;
  const auto answer = [&asked](QMessageBox::StandardButton button) {
    auto *timer = new QTimer(qApp);
    asked = false;
    QObject::connect(timer, &QTimer::timeout, [timer, button, &asked] {
      auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
      if (box && box->objectName() == "resumeAsk") { asked = true; timer->stop(); timer->deleteLater(); box->button(button)->click(); }
    });
    timer->start(20);
  };
  enum { No, AlwaysNew, FromHP35 };
  for (const int way : {No, AlwaysNew, FromHP35})
    for (const int saves : {1, 2, 3}) {   // Auto Save Files, Auto Save On Exit, both
      const QByteArray name = QByteArray(way == No ? "No" : way == AlwaysNew ? "always new" : "No, from the HP-35") +
                              (saves == 1 ? ", Auto Save Files" : saves == 2 ? ", Auto Save On Exit" : ", both");
      clear();
      was.setOption(NPQ_OPT_AUTOSAVE, saves & 1);
      was.setOption(NPQ_OPT_EXIT_SAVE, saves & 2);
      was.setOption(NPQ_OPT_KNOWN_RESUME, false);
      was.setOption(NPQ_OPT_KNOWN_FRESH, way == AlwaysNew);
      QString shown;
      {
        npq::MainWindow w(root);
        w.show();
        CHECK(w.openDocument(p25), "no HP-25");
        run(w.face(), 0.3);
        for (const int key : {Qt::Key_1, Qt::Key_2, Qt::Key_3}) { press(w.face(), key, QString(QChar(key)), 11); run(w.face(), 0.2); }
        shown = display(w.face());
        w.close();
      }
      conf.remove("kept/25");
      const QMap<QString, QByteArray> good = states();
      for (const bool used : {false, true}) {
      CHECK(shown.contains("123") && good.size() == (saves == 3 ? 2 : 1), "%s: '%s' and %d files after the first session", name.constData(), qPrintable(shown), int(good.size()));
      npq::MainWindow w(root);
      w.show();
      if (way == FromHP35) CHECK(w.openDocument(p35), "no HP-35");
      if (way != AlwaysNew) answer(QMessageBox::No);
      g_expectAsk = true;
      w.chooseCalculator(p25);
      g_expectAsk = false;
      CHECK(asked || way == AlwaysNew, "%s: no question", name.constData());
      run(w.face(), 0.3);
      CHECK(!display(w.face()).contains("123"), "%s: not a new calculator", name.constData());
      if (used) { press(w.face(), Qt::Key_4, "4", 13); run(w.face(), 0.2); }
      if (saves & 1) { w.autosaveNow(); QThread::msleep(5); w.autosaveNow(); }   // the save of every minute
      QCoreApplication::processEvents();
      CHECK(w.findChildren<QMessageBox *>().isEmpty(), "%s: a message during the work", name.constData());
      w.close();
      const QMap<QString, QByteArray> now = states();
      if (!used) {
        CHECK(now == good, "%s: a new calculator without a key was saved, %d files", name.constData(), int(now.size()));
        continue;
      }
      QString kept;
      for (const QByteArray &state : good) {
        CHECK(now.values().contains(state), "%s: what was saved before is gone", name.constData());
        kept = now.key(state);
      }
      const int contents = int(QSet<QByteArray>(good.begin(), good.end()).size());   // one copy of the same contents is enough
      CHECK(now.size() == good.size() + contents && kept25() == contents, "%s: %d files where %d were", name.constData(), int(now.size()), int(good.size()));
      npq::MainWindow next(root);
      next.show();
      QCoreApplication::processEvents();
      CHECK(!kept.isEmpty() && next.openDocument(kept), "%s: Open State does not open it", name.constData());
      run(next.face(), 0.3);
      CHECK(display(next.face()).contains("123"), "%s: opened, it shows '%s'", name.constData(), qPrintable(display(next.face())));
      QString told;
      for (auto *box : next.findChildren<QMessageBox *>()) { told += box->text(); box->grab().save("kept-message.png"); box->close(); }
      CHECK(told.contains("HP-25") && told.contains(QDir::toNativeSeparators(QFileInfo(kept).absolutePath())) && told.contains("File > Open State"),
            "%s: the next start says '%s'", name.constData(), qPrintable(told));
      next.close();
      CHECK(bytes(kept) == good.last(), "%s: the kept file changed", name.constData());
      {
        npq::MainWindow third(root);
        third.show();
        QCoreApplication::processEvents();
        CHECK(third.findChildren<QMessageBox *>().isEmpty(), "%s: said again", name.constData());
        third.close();
      }
      // The same contents once more: there is a copy already.
      const QString own = files[saves == 1 ? 0 : 1];
      for (const QString &file : files) QFile::remove(file);
      CHECK(QFile::copy(kept, own), "no copy");
      const int before = kept25();
      npq::MainWindow w4(root);
      w4.show();
      was.setOption(NPQ_OPT_KNOWN_FRESH, true);
      w4.chooseCalculator(p25);
      run(w4.face(), 0.3);
      press(w4.face(), Qt::Key_5, "5", 14);
      run(w4.face(), 0.2);
      w4.autosaveNow();
      w4.close();
      was.setOption(NPQ_OPT_KNOWN_FRESH, way == AlwaysNew);
      int copies = 0;
      for (const QByteArray &state : states()) copies += state == good.last();
      int keptFiles = kept25();
      CHECK(copies == 1 && keptFiles == before, "%s: %d copies of the same state, %d kept files, %d before", name.constData(), copies, keptFiles, before);
      // Other contents: one more is kept, and nothing is said, by what the file of the settings has.
      conf.sync();
      CHECK(bytes(conf.fileName()).contains("\n25=told\n"), "%s: the file does not say that it was told", name.constData());
      npq::MainWindow w5(root);
      w5.show();
      was.setOption(NPQ_OPT_KNOWN_FRESH, true);
      w5.chooseCalculator(p25);
      run(w5.face(), 0.3);
      press(w5.face(), Qt::Key_6, "6", 15);
      run(w5.face(), 0.2);
      w5.autosaveNow();
      w5.close();
      was.setOption(NPQ_OPT_KNOWN_FRESH, way == AlwaysNew);
      keptFiles = kept25();
      npq::MainWindow w6(root);
      w6.show();
      QCoreApplication::processEvents();
      CHECK(keptFiles == before + 1 && w6.findChildren<QMessageBox *>().isEmpty(), "%s: %d kept files, not %d, or said again", name.constData(), keptFiles, before + 1);
      w6.close();
      }
    }
  // One that was resumed is replaced by its own next save, and nothing is put aside.
  clear();
  was.setOption(NPQ_OPT_AUTOSAVE, true);
  was.setOption(NPQ_OPT_EXIT_SAVE, true);
  was.setOption(NPQ_OPT_KNOWN_FRESH, false);
  for (int i = 0; i < 4; i++) {
    npq::MainWindow w(root);
    w.show();
    CHECK(w.openDocument(p25), "no HP-25");
    run(w.face(), 0.2);
    if (i == 2) { w.setOption(NPQ_OPT_KNOWN_RESUME, true); w.chooseCalculator(p25); run(w.face(), 0.2); w.setOption(NPQ_OPT_KNOWN_RESUME, false); }
    if (i == 0) { press(w.face(), Qt::Key_7, "7", 11); run(w.face(), 0.2); }
    CHECK(display(w.face()).contains("7"), "resumed %d times it shows '%s'", i, qPrintable(display(w.face())));
    w.autosaveNow();
    w.close();
    CHECK(states().size() == 2, "%d files after %d ordinary starts", int(states().size()), i + 1);
  }
  // Saved while it starts and runs by itself: it is unused all the same.
  was.setOption(NPQ_OPT_EXIT_SAVE, false);
  for (const QString &id : {QString("41cx"), QString("75c")}) {
    const QString kml = catalogPath(id == "75c" ? "/75c-adaptive/75c.kml" : "/41cx/41cx.kml"), file = was.autosavePath(id);
    const auto count = [&] { return int(QFileInfo(file).dir().entryList({id + "*.nst"}, QDir::Files).size()); };
    CHECK(!kml.isEmpty(), "no HP-%s", qPrintable(id));
    was.setOption(NPQ_OPT_KNOWN_FRESH, true);
    {
      npq::MainWindow w(root);
      w.show();
      CHECK(w.openDocument(kml), "the HP-%s does not open", qPrintable(id));
      run(w.face(), 3);
      press(w.face(), Qt::Key_7, "7", 11);
      run(w.face(), 0.3);
      CHECK(w.autosaveNow(), "the HP-%s is not saved", qPrintable(id));
      w.close();
    }
    const QByteArray good = bytes(file);
    const int files = count();
    npq::MainWindow w(root);
    w.show();
    w.chooseCalculator(kml);
    bool changed = false;
    for (int i = 0; i < 10; i++) { w.autosaveNow(); changed = changed || npq_changed(w.face()->app()); run(w.face(), 0.05); }
    w.close();
    CHECK(!good.isEmpty() && !changed, "a new HP-%s that is starting counts as changed", qPrintable(id));
    CHECK(bytes(file) == good && count() == files, "a new HP-%s that is starting was saved, %d files where %d were", qPrintable(id), count(), files);
    QFile::remove(file);
  }
  clear();
  for (int i = 0; i < 4; i++) was.setOption(bits[i], before[i]);
}

// A resumed calculator replaces the state it was resumed from and older ones, never another one: what a second window wrote while
// this one asked, or a newer state beside one whose time lies in the future.
static void checkOtherState(const QString &root) {
  const QString p25 = catalogPath("/25/25.kml"), p35 = catalogPath("/35/35.kml");
  CHECK(!p25.isEmpty() && !p35.isEmpty(), "the HP-25 and HP-35 faces are needed");
  if (p25.isEmpty() || p35.isEmpty()) return;
  const auto bytes = [](const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
  npq::MainWindow was(root);
  QSettings &conf = npq::settings();
  const unsigned bits[] = {NPQ_OPT_AUTOSAVE, NPQ_OPT_EXIT_SAVE, NPQ_OPT_KNOWN_FRESH, NPQ_OPT_KNOWN_RESUME};
  bool before[4];
  for (int i = 0; i < 4; i++) before[i] = was.option(bits[i]);
  const QVariant told = conf.value("kept/25");
  conf.setValue("kept/25", "told");   // a new calculator was mentioned long ago
  const QString own = was.autosavePath("25"), state = was.savedStatePath("25");
  const auto files = [&](const QString &pattern) {
    QStringList all;
    for (const QString &file : {own, state})
      for (const QFileInfo &f : QFileInfo(file).dir().entryInfoList({pattern}, QDir::Files)) all << f.filePath();
    return all;
  };
  const auto clear = [&] { for (const QString &path : files("25*.nst")) QFile::remove(path); };
  const auto type = [](npq::MainWindow &w, int key) { press(w.face(), key, QString(QChar(key)), key - Qt::Key_1 + 10); run(w.face(), 0.3); };
  const auto session = [&](int key) {   // one proper session, with this key
    npq::MainWindow w(root);
    w.show();
    CHECK(w.openDocument(p25), "no HP-25");
    run(w.face(), 0.3);
    type(w, key);
    CHECK(w.autosaveNow() && w.close(), "the session with %c is not saved", key);
  };
  // Whether the state is kept under another name, and the next start says so, once.
  const auto keptAndTold = [&](const QByteArray &content, const char *name) {
    QString kept;
    for (const QString &path : files("25-kept-*.nst")) if (bytes(path) == content) kept = path;
    CHECK(!kept.isEmpty(), "%s: the other state is gone", name);
    for (const bool again : {false, true}) {
      npq::MainWindow w(root);
      w.show();
      QCoreApplication::processEvents();
      QString text;
      for (auto *box : w.findChildren<QMessageBox *>()) { text += box->text(); box->close(); }
      CHECK(again ? text.isEmpty() : text.contains("HP-25") && text.contains("-kept-") && text.contains(QDir::toNativeSeparators(QFileInfo(kept).absolutePath())),
            "%s: start %d after it says '%s'", name, again + 1, qPrintable(text));
      w.close();
    }
  };
  was.setOption(NPQ_OPT_KNOWN_FRESH, false);
  was.setOption(NPQ_OPT_KNOWN_RESUME, false);

  // Auto Save On Exit alone. A has the HP-25. B, on a changed HP-35, chooses it too and answers Yes; A is closed before B answers
  // the question about the HP-35.
  for (const bool used : {false, true}) {
    const char *name = used ? "closed in between, then a key" : "closed in between";
    clear();
    was.setOption(NPQ_OPT_AUTOSAVE, true);
    was.setOption(NPQ_OPT_EXIT_SAVE, true);
    session(Qt::Key_1);
    QFile::remove(own);
    was.setOption(NPQ_OPT_AUTOSAVE, false);
    const QByteArray first = bytes(state);
    auto a = std::make_unique<npq::MainWindow>(root);
    a->show();
    CHECK(a->openDocument(p25), "no HP-25");
    run(a->face(), 0.3);
    const QString one = display(a->face());
    type(*a, Qt::Key_2);
    CHECK(one.contains("1") && display(a->face()) != one, "the first window shows '%s', then '%s'", qPrintable(one), qPrintable(display(a->face())));
    npq::MainWindow b(root);
    b.show();
    CHECK(b.openDocument(p35), "no HP-35");
    run(b.face(), 0.3);
    type(b, Qt::Key_5);
    QByteArray second;
    int questions = 0;
    QTimer answers;
    QObject::connect(&answers, &QTimer::timeout, [&] {
      auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
      if (!box) return;
      if (box->objectName() == "resumeAsk") { questions |= 1; box->button(QMessageBox::Yes)->click(); }
      else if (box->objectName() == "changesAsk") {
        questions |= 2;
        if (a) { a->close(); a.reset(); second = bytes(state); }
        for (QAbstractButton *button : box->buttons()) if (button->text().remove('&') == "Don't Save") button->click();
      }
    });
    answers.start(20);
    g_expectAsk = true;
    g_answerChanges = false;
    b.chooseCalculator(p25);
    g_answerChanges = true;
    g_expectAsk = false;
    answers.stop();
    run(b.face(), 0.3);
    CHECK(questions == 3 && !second.isEmpty() && second != first, "%s: questions %d, the first window wrote %d bytes", name, questions, int(second.size()));
    CHECK(display(b.face()) == one, "%s: the second window shows '%s', not '%s'", name, qPrintable(display(b.face())), qPrintable(one));
    if (used) type(b, Qt::Key_3);
    for (auto *box : b.findChildren<QMessageBox *>()) box->close();
    b.close();
    if (used) {
      CHECK(bytes(state) != second && bytes(state) != first, "%s: the second window is not saved", name);
      keptAndTold(second, name);
    } else if (bytes(state) != second) keptAndTold(second, name);
  }

  // Both switches: a proper exit, work, the save of every minute, a crash. The clock was set back, so the exit state has the later
  // date, in the future or by now past as well; or all is in order. The order of the saves tells which is newer. Without it (the
  // files of version 1.0, or a file someone put there) the dates only decide which one opens, and the other is kept.
  was.setOption(NPQ_OPT_AUTOSAVE, true);
  was.setOption(NPQ_OPT_EXIT_SAVE, true);
  const struct { const char *name; int exit, autosave; } dates[] = {
    {"the exit is in the future", 3600, 0}, {"both are in the past", -3600, -7200}, {"in order", -7200, -3600}};
  QTemporaryDir elsewhere;
  const QString external = elsewhere.path() + "/33.nst";
  {
    clear();
    was.setOption(NPQ_OPT_AUTOSAVE, false);
    was.setOption(NPQ_OPT_EXIT_SAVE, false);
    npq::MainWindow w(root);
    w.show();
    CHECK(w.openDocument(p25), "no HP-25");
    run(w.face(), 0.3);
    type(w, Qt::Key_9);
    CHECK(npq_state_save(w.face()->app(), external.toUtf8().constData()), "no state elsewhere");
    npq_set_saved(w.face()->app());
    was.setOption(NPQ_OPT_AUTOSAVE, true);
    was.setOption(NPQ_OPT_EXIT_SAVE, true);
  }
  enum { AtStart, Chosen, OpenState };   // OpenState: a state from elsewhere, with an HP-35 in front
  for (const bool ordered : {true, false})
    for (const int way : {AtStart, Chosen, OpenState})
      for (const auto &date : dates) {
        const QByteArray name = QByteArray(date.name) + (ordered ? "" : ", no list") + (way == Chosen ? ", chosen" : way == OpenState ? ", Open State" : "");
        clear();
        QFile::remove(QFileInfo(own).absolutePath() + "/25-order.list");
        session(Qt::Key_1);
        {
          npq::MainWindow w(root);   // ends without its exit save
          w.show();
          CHECK(w.openDocument(p25), "no HP-25");
          run(w.face(), 0.3);
          type(w, Qt::Key_2);
          CHECK(w.autosaveNow(), "%s: no recovery", name.constData());
        }
        const QByteArray older = bytes(state), newer = bytes(own);
        CHECK(!older.isEmpty() && !newer.isEmpty() && older != newer, "%s: no two states", name.constData());
        for (const auto &[path, seconds] : {std::pair(state, date.exit), std::pair(own, date.autosave)}) {
          QFile f(path);
          CHECK(f.open(QIODevice::ReadWrite) && f.setFileTime(QDateTime::currentDateTime().addSecs(seconds), QFileDevice::FileModificationTime), "%s: no date", name.constData());
        }
        if (!ordered) QFile::remove(QFileInfo(own).absolutePath() + "/25-order.list");
        const bool newest = ordered || date.exit < date.autosave;
        {
          npq::MainWindow w(root);
          w.show();
          if (way != AtStart) CHECK(w.openDocument(p35), "no HP-35");
          if (way == OpenState) CHECK(w.openDocument(external), "%s: the state does not open", name.constData());
          else if (way == Chosen) {
            w.setOption(NPQ_OPT_KNOWN_RESUME, true);
            w.chooseCalculator(p25);
            w.setOption(NPQ_OPT_KNOWN_RESUME, false);
          } else CHECK(w.openDocument(p25), "no HP-25");
          run(w.face(), 0.3);
          CHECK(way == OpenState ? display(w.face()).contains("9") : display(w.face()).contains("2") == newest, "%s: it shows '%s'", name.constData(), qPrintable(display(w.face())));
          type(w, Qt::Key_3);
          CHECK(w.autosaveNow() && w.close(), "%s: not saved", name.constData());
        }
        if (way == OpenState) {
          QList<QByteArray> all;
          for (const QString &path : files("25-*.nst")) all << bytes(path);
          CHECK(all.contains(newer) && (ordered || all.contains(older)), "%s: what was saved is gone: older %d, newer %d", name.constData(), int(all.contains(older)), int(all.contains(newer)));
        }
        if (ordered) CHECK(files("25-kept-*.nst").isEmpty(), "%s: an older state was put aside", name.constData());
        else keptAndTold(newest ? older : newer, name.constData());
      }
  // Two windows went on from the same state: A was saved by the minute and crashed, B exited later. A is older, but it is not in B.
  // First as it comes; then with A's file and its line of the list in place, as a program that did not put it aside leaves them.
  for (const bool inPlace : {false, true}) {
    const char *name = inPlace ? "a line that split, both files there" : "a line that split";
    const QString list = QFileInfo(own).absolutePath() + "/25-order.list";
    const auto entry = [&](const char *which) {
      for (const QByteArray &line : bytes(list).split('\n')) if (line.startsWith(which)) return line + "\n";
      return QByteArray();
    };
    clear();
    QFile::remove(list);
    session(Qt::Key_1);
    QByteArray a, entryA;
    {
      npq::MainWindow w(root);
      w.show();
      CHECK(w.openDocument(p25), "no HP-25");
      run(w.face(), 0.3);
      type(w, Qt::Key_2);
      CHECK(w.autosaveNow(), "%s: A is not saved", name);
      a = bytes(own);
      entryA = entry("autosave");
    }
    was.setOption(NPQ_OPT_AUTOSAVE, false);
    {
      npq::MainWindow w(root);
      w.show();
      CHECK(w.openDocument(p25) && !display(w.face()).contains("2"), "%s: B shows '%s'", name, qPrintable(display(w.face())));
      run(w.face(), 0.3);
      type(w, Qt::Key_3);
      w.close();
    }
    was.setOption(NPQ_OPT_AUTOSAVE, true);
    const QByteArray b = bytes(state);
    CHECK(!a.isEmpty() && !b.isEmpty() && a != b, "%s: no two states", name);
    if (inPlace) {
      for (const QString &path : files("25-kept-*.nst")) QFile::remove(path);
      conf.remove("keptOther/25");
      QFile f(own), l(list);
      CHECK(f.open(QIODevice::WriteOnly) && f.write(a) == a.size() && f.flush() &&
            f.setFileTime(QDateTime::currentDateTime().addSecs(-60), QFileDevice::FileModificationTime), "%s: A is not in place", name);
      const QByteArray text = entryA + entry("state");
      if (!entryA.isEmpty()) CHECK(l.open(QIODevice::WriteOnly) && l.write(text) == text.size(), "%s: no list", name);
    }
    {
      npq::MainWindow w(root);
      w.show();
      CHECK(w.openDocument(p25) && display(w.face()).contains("3"), "%s: C shows '%s'", name, qPrintable(display(w.face())));
      run(w.face(), 0.3);
      type(w, Qt::Key_4);
      CHECK(w.autosaveNow() && w.close(), "%s: C is not saved", name);
    }
    if (inPlace) keptAndTold(a, name);
    else {
      bool there = false;
      for (const QString &path : files("25*.nst")) there = there || bytes(path) == a;
      CHECK(there, "%s: A is gone", name);
      conf.remove("keptOther/25");
    }
  }

  // Between two saves of one session another program puts a state in place of the calculator's file, or a new one beside it.
  for (const bool beside : {false, true}) {
    const char *name = beside ? "a file beside it from outside" : "a file in its place from outside";
    clear();
    const QByteArray outside = bytes(external);
    {
      npq::MainWindow w(root);
      w.show();
      CHECK(w.openDocument(p25), "no HP-25");
      run(w.face(), 0.3);
      type(w, Qt::Key_1);
      CHECK(w.autosaveNow(), "%s: not saved", name);
      QFile f(beside ? state : own);
      CHECK(QDir().mkpath(QFileInfo(f).absolutePath()) && f.open(QIODevice::WriteOnly) && f.write(outside) == outside.size(), "%s: not there", name);
      f.close();
      type(w, Qt::Key_2);
      CHECK(w.autosaveNow() && bytes(own) != outside, "%s: not saved again", name);
      type(w, Qt::Key_3);
      CHECK(w.autosaveNow() && w.close() && files("25-kept-*.nst").size() == 1, "%s: %d files are kept", name, int(files("25-kept-*.nst").size()));
    }
    keptAndTold(outside, name);
  }

  // A calculator that is resumed in its own window while its program runs: what it saved itself in between is not another state.
  const QString p41 = catalogPath("/41cv/41cv.kml");
  CHECK(!p41.isEmpty(), "the HP-41CV face is needed");
  if (!p41.isEmpty()) {
    npq::MainWindow w(root);
    w.show();
    CHECK(w.openDocument(p41), "no HP-41CV");
    const auto kept41 = [&] {
      int count = 0;
      for (const QString &file : {w.autosavePath("41cv"), w.savedStatePath("41cv")})
        count += int(QFileInfo(file).dir().entryList({"41cv-kept-*.nst"}, QDir::Files).size());
      return count;
    };
    run(w.face(), 1);
    CHECK(ui_running_41_start(w.face()->app()), "the counting program did not start");
    w.autosaveNow();
    const int earlier = kept41();
    w.setOption(NPQ_OPT_KNOWN_RESUME, true);
    for (int i = 0; i < 3; i++) { w.chooseCalculator(p41); run(w.face(), 0.3); CHECK(w.autosaveNow(), "the running HP-41CV is not saved"); }
    w.setOption(NPQ_OPT_KNOWN_RESUME, false);
    CHECK(kept41() == earlier, "%d of its own states were put aside", kept41() - earlier);
    w.close();
    QFile::remove(w.autosavePath("41cv"));
    QFile::remove(w.savedStatePath("41cv"));
  }
  clear();
  if (told.isValid()) conf.setValue("kept/25", told);
  else conf.remove("kept/25");
  for (int i = 0; i < 4; i++) was.setOption(bits[i], before[i]);
}

// The same for a state file of the calculator that is open already, with each of the two switches and both.
static void checkReplacedInFront(const QString &root) {
  const QString p25 = catalogPath("/25/25.kml");
  const auto bytes = [](const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
  QTemporaryDir files;
  const QString other = files.path() + "/123.nst";
  const auto type = [](npq::MainWindow &w, std::initializer_list<std::pair<int, const char *>> keys) {
    for (const auto &k : keys) { press(w.face(), k.first, k.second, k.first - Qt::Key_1 + 10); run(w.face(), 0.3); }
  };
  bool autosaveWas, exitSaveWas;
  {
    npq::MainWindow w(root);
    w.show();
    autosaveWas = w.option(NPQ_OPT_AUTOSAVE);
    exitSaveWas = w.option(NPQ_OPT_EXIT_SAVE);
    w.setOption(NPQ_OPT_EXIT_SAVE, false);
    w.setOption(NPQ_OPT_AUTOSAVE, false);
    CHECK(w.openDocument(p25), "no HP-25");
    run(w.face(), 1);
    type(w, {{Qt::Key_1, "1"}, {Qt::Key_2, "2"}, {Qt::Key_3, "3"}});
    CHECK(display(w.face()).contains("123") && npq_state_save(w.face()->app(), other.toUtf8().constData()), "no state with 123");
    npq_set_saved(w.face()->app());
  }
  for (const auto &[exitSave, autosave] : {std::pair(true, false), std::pair(false, true), std::pair(true, true)}) {
    const QString how = QString(exitSave ? autosave ? "both" : "Auto Save On Exit" : "Auto Save Files");
    QString own, state;
    QByteArray good;
    QDir folder;
    {
      npq::MainWindow w(root);
      w.show();
      own = w.autosavePath("25");
      state = w.savedStatePath("25");
      folder = QFileInfo(own).dir();
      for (const QFileInfo &old : folder.entryInfoList({"25-*.nst"}, QDir::Files)) QFile::remove(old.filePath());
      QFile::remove(own);
      QFile::remove(state);
      w.setOption(NPQ_OPT_EXIT_SAVE, exitSave);
      w.setOption(NPQ_OPT_AUTOSAVE, autosave);
      CHECK(w.openDocument(p25), "no HP-25");
      run(w.face(), 1);
      type(w, {{Qt::Key_7, "7"}, {Qt::Key_8, "8"}, {Qt::Key_9, "9"}});
      CHECK(w.close(), "%s: the window does not close", qPrintable(how));
      good = bytes(exitSave ? state : own);
      CHECK(!good.isEmpty(), "%s: 789 is not saved", qPrintable(how));
    }
    // Copies of a clock that was ahead, and one put aside for the question whether to resume: neither pushes the new copy out.
    CHECK(QDir().mkpath(folder.path()), "no folder");   // without Auto Save Files there is none yet
    for (int i = 0; i < 5; i++) CHECK(QFile::copy(other, folder.filePath(QString("25-saved-2999010%1-000000000.nst").arg(i + 1))), "no older copy");
    const QString aside = QFileInfo(exitSave ? state : own).dir().filePath("25-kept-20260101-000000000.nst");
    CHECK(QFile::copy(other, aside), "nothing put aside");
    {
      npq::MainWindow w(root);
      w.show();
      CHECK(w.openDocument(exitSave ? state : own) && display(w.face()).contains("789"), "%s: 789 does not come back", qPrintable(how));
      // The older of the two files, when both are there, was replaced by the newer in its own session: only the newer is copied.
      for (int i = 0; i < 7; i++) CHECK(w.openDocument(other) && display(w.face()).contains("123"), "%s: 123 does not open", qPrintable(how));
      CHECK(w.close(), "%s: the window does not close", qPrintable(how));
    }
    int copies = 0;
    for (const QFileInfo &f : folder.entryInfoList({"25-saved-*.nst"}, QDir::Files)) {   // not in a window: that would make copies too
      npq_app *a = npq_open(p25.toUtf8().constData());
      if (a && npq_state_restore(a, f.filePath().toUtf8().constData()) && QString::fromUtf8(npq_display_text(a)).contains("789")) copies++;
      if (a) npq_close(a);
    }
    CHECK(copies == 1, "%s: 789 is in %d copies, not in one", qPrintable(how), copies);
    // The five are in no list of what the program wrote: they stay.
    CHECK(folder.entryList({"25-saved-*.nst"}, QDir::Files).size() == 6 && folder.entryList({"25-saved-2999*.nst"}, QDir::Files).size() == 5, "%s: %d copies, not 6", qPrintable(how), int(folder.entryList({"25-saved-*.nst"}, QDir::Files).size()));
    CHECK(bytes(aside) == bytes(other) && QFile::remove(aside), "%s: what was put aside is gone or changed", qPrintable(how));
  }
  // The import of a DM41 dump replaces the memory too. One that cannot be read changes nothing and leaves no copy.
  {
    class SameTime : public npq::MainWindow {
    public:
      using MainWindow::MainWindow;
      QString stamp = "20261201-123456789";
      QString backupStamp() const override { return stamp; }
    } w(root);
    w.show();
    const QString p41 = catalogPath("/41cv/41cv.kml"), dump = files.path() + "/other.d41", bad = files.path() + "/bad.d41";
    const QDir folder = QFileInfo(w.autosavePath("41cv")).dir();
    const auto copies = [&] { return folder.entryList({"41cv-saved-*.nst"}, QDir::Files); };
    w.setOption(NPQ_OPT_EXIT_SAVE, false);
    w.setOption(NPQ_OPT_AUTOSAVE, true);
    for (const QString &old : copies()) QFile::remove(folder.filePath(old));
    QFile::remove(w.autosavePath("41cv"));
    QFile::remove(w.savedStatePath("41cv"));
    CHECK(w.openDocument(p41), "no HP-41CV");
    run(w.face(), 1);
    CHECK(npq_hp41_export_dump(w.face()->app(), dump.toUtf8().constData()), "no dump");
    type(w, {{Qt::Key_7, "7"}, {Qt::Key_8, "8"}, {Qt::Key_9, "9"}});
    QFile half(bad);
    CHECK(display(w.face()).contains("789") && w.autosaveNow() && half.open(QIODevice::WriteOnly) && half.write("no dump") == 7, "no 789, or no bad dump");
    half.close();
    g_expectSettings = true;   // the modal guard leaves the messages to this section
    QTimer closer;
    QObject::connect(&closer, &QTimer::timeout, [] { if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) box->close(); });
    closer.start(20);
    // Another backup already has this millisecond's name, e.g. after a clock change.
    const QString old = folder.filePath("41cv-saved-" + w.backupStamp() + ".nst");
    const QString state = files.filePath("session.nst");
    CHECK(QFile::copy(w.autosavePath("41cv"), state), "no second state");
    for (bool dm41 : {false, true}) {
      CHECK(QFile::copy(other, old), "could not prepare the earlier backup");
      const bool opened = dm41 ? w.importDumpFile(bad) : w.openDocument(state);
      CHECK(!opened && bytes(old) == bytes(other), "%s removed or replaced an earlier backup", dm41 ? "DM41 import" : "Open State");
      QFile::remove(old);
    }
    CHECK(!w.importDumpFile(bad) && display(w.face()).contains("789") && copies().isEmpty(), "a bad dump: '%s', %d copies", qPrintable(display(w.face())), int(copies().size()));
    CHECK(w.importDumpFile(dump) && copies().size() == 1, "%d copies after the import", int(copies().size()));
    closer.stop();
    g_expectSettings = false;
    for (QMessageBox *box : w.findChildren<QMessageBox *>()) delete box;
    w.stamp = "20261201-123456790";   // opening the copy keeps a new backup of its own
    CHECK(w.openDocument(folder.filePath(copies().value(0))) && display(w.face()).contains("789"), "the copy shows '%s'", qPrintable(display(w.face())));
    npq_set_saved(w.face()->app());
    for (const QString &old : copies()) QFile::remove(folder.filePath(old));
    w.setOption(NPQ_OPT_AUTOSAVE, false);
    QFile::remove(w.autosavePath("41cv"));
  }
  // A new calculator with nothing saved makes no copy.
  npq::MainWindow w(root);
  w.show();
  QFile::remove(w.autosavePath("25"));
  QFile::remove(w.savedStatePath("25"));
  for (const QFileInfo &old : QFileInfo(w.autosavePath("25")).dir().entryInfoList({"25-saved-*.nst"}, QDir::Files)) QFile::remove(old.filePath());
  CHECK(w.openDocument(p25) && w.openDocument(other) && QFileInfo(w.autosavePath("25")).dir().entryList({"25-saved-*.nst"}, QDir::Files).isEmpty(), "a copy of a new calculator");
  const QString p35 = catalogPath("/35/35.kml");
  // Nor does one that was saved, unused, before another calculator and by the save of every minute.
  npq_set_saved(w.face()->app());
  CHECK(w.openDocument(p35), "the HP-35 does not open");
  for (const QFileInfo &old : QFileInfo(w.autosavePath("25")).dir().entryInfoList({"25*.nst"}, QDir::Files)) QFile::remove(old.filePath());
  QFile::remove(w.savedStatePath("25"));
  w.setOption(NPQ_OPT_AUTOSAVE, true);
  CHECK(w.openDocument(p25), "the HP-25 does not open");
  w.autosaveDue();
  CHECK(w.openDocument(p35) && w.openDocument(p25), "the HP-25 does not open again");
  w.autosaveDue();
  CHECK(!QFileInfo::exists(w.autosavePath("25")), "a new calculator no one used was saved");
  CHECK(w.openDocument(other) && QFileInfo(w.autosavePath("25")).dir().entryList({"25-saved-*.nst"}, QDir::Files).isEmpty(), "an empty copy of a new calculator that was saved");
  npq_set_saved(w.face()->app());
  w.setOption(NPQ_OPT_AUTOSAVE, false);
  CHECK(w.openDocument(p35), "the HP-35 does not open");
  for (const QFileInfo &old : QFileInfo(w.autosavePath("25")).dir().entryInfoList({"25*.nst"}, QDir::Files)) QFile::remove(old.filePath());
  w.setOption(NPQ_OPT_AUTOSAVE, true);
  CHECK(w.openDocument(p25) && w.openDocument(p35) && w.openDocument(other) &&
          QFileInfo(w.autosavePath("25")).dir().entryList({"25-saved-*.nst"}, QDir::Files).isEmpty(), "an empty copy when the state opens its calculator");
  for (const QFileInfo &old : QFileInfo(w.autosavePath("25")).dir().entryInfoList({"25-*.nst"}, QDir::Files)) QFile::remove(old.filePath());
  QFile::remove(w.autosavePath("25"));
  QFile::remove(w.savedStatePath("25"));
  w.setOption(NPQ_OPT_AUTOSAVE, autosaveWas);
  w.setOption(NPQ_OPT_EXIT_SAVE, exitSaveWas);
}

// The same calculator opened again has a window of the same size, also when that is taller than two thirds of the screen.
static void checkSizeOpenedAgain(const QString &root) {
  const QString p41 = catalogPath("/41cx-adaptive/41cx.kml");
  const auto settle = [] { QElapsedTimer t; t.start(); while (t.elapsed() < 700) { QApplication::processEvents(); QThread::msleep(5); } };
  {   // DM Style has two different aspect ratios. A tall window can still fit more in landscape.
    npq::settings().setValue("proportions", true);
    npq::MainWindow w(root);
    w.show();
    CHECK(w.openFresh(root + "/41cx-dmstyle/41cx.kml"), "open DM Style");
    w.showMaximized();
    settle();
    w.face()->resize(512, 600);
    w.face()->refresh();
    CHECK(npq_shown_orientation(w.face()->app()) == 'L', "the larger DM Style layout is landscape at 512x600");
    w.face()->resize(400, 600);
    w.face()->refresh();
    CHECK(npq_shown_orientation(w.face()->app()) == 'P', "the larger DM Style layout is portrait at 400x600");
  }
  for (bool hold : {true, false}) {
    npq::settings().setValue("proportions", hold);
    npq::MainWindow w(root);
    CHECK(w.openDocument(p41), "no HP-41CX");
    w.zoomTo(w.screen()->availableGeometry().height() * .72 / (w.face()->sizeHint().height() / w.face()->zoom()));
    w.show();
    settle();
    const QSize first = w.size(), face = w.face()->size();
    CHECK(first.height() > w.screen()->availableGeometry().height() * 2 / 3, "the window is only %d tall: nothing is tested", first.height());
    CHECK(face == w.face()->sizeHint(), "the face is %dx%d, not %dx%d", face.width(), face.height(), w.face()->sizeHint().width(), w.face()->sizeHint().height());
    for (int i = 0; i < 2; i++) {
      npq_set_saved(w.face()->app());
      CHECK(w.openDocument(p41), "the HP-41CX does not open again");
      settle();
      CHECK(w.size() == first, "opened again, the window is %dx%d, not %dx%d", w.width(), w.height(), first.width(), first.height());
    }
    const auto g = w.zoomGeometry();
    CHECK(g.frameH == w.frameGeometry().height() - w.face()->height(), "zoom ignored window decorations");
    if (!hold) {   // The previous screen had more room. Notify Qt without changing the test desktop.
      w.resize(w.width(), int(g.workH + 100));
      w.windowHandle()->screenChanged(w.screen());
      settle();
      CHECK(w.frameGeometry().height() <= g.workH, "the frame is too tall for the new screen");
    }
  }
  {   // A drag between zoom steps, followed by a reopen and Zoom In.
    const QString path = catalogPath("/15c-adaptive/15c.kml");
    npq::settings().setValue("proportions", true);
    npq::MainWindow w(root);
    w.show();
    CHECK(w.openFresh(path), "open HP-15C");
    const bool small = w.screen()->availableGeometry().width() < 610;
    const int drag = small ? 255 : 510;
    w.zoomTo(small ? .25 : .5);
    settle();
    w.windowHandle()->resize(drag, w.height());
    settle();
    CHECK(w.width() == drag && std::abs(w.zoom() * 600 - drag) <= 1, "dragged to %d wide, zoom %g", w.width(), w.zoom());
    npq::MainWindow next(root);
    next.show();
    CHECK(next.openFresh(path), "reopen HP-15C");
    settle();
    CHECK(next.width() == drag, "reopened at %d instead of %d", next.width(), drag);
    w.zoomBy(1);
    CHECK(w.width() == (small ? 300 : 600), "Zoom In after dragging to %d gave %d", drag, w.width());
    npq::settings().setValue("proportions", false);
    w.windowHandle()->resize(330, 240);
    settle();
    CHECK(next.openFresh(path) && next.size() == w.size(), "freely resized window changed on reopen");
    w.rotateOrientation();
    settle();
    npq::MainWindow turned(root);
    turned.show();
    CHECK(turned.openFresh(path), "reopen after Rotate");
    settle();
    CHECK(w.height() > w.width() && turned.size() == w.size(), "Rotate left %dx%d, reopened %dx%d",
          w.width(), w.height(), turned.width(), turned.height());
    w.windowHandle()->resize(320, 500);
    settle();
    w.toggleCompact();
    settle();
    npq::MainWindow compact(root);
    compact.show();
    CHECK(compact.openFresh(path), "reopen after Compact");
    settle();
    CHECK(npq_compact(compact.face()->app()) && compact.size() == w.size(), "Compact left %dx%d, reopened %dx%d",
          w.width(), w.height(), compact.width(), compact.height());
    for (const char *key : {"zoom/15c", "freeSize/15c", "shownOrientation/15c", "compact/15c"}) npq::settings().remove(key);
  }
  npq::settings().remove("proportions");
  npq::settings().remove("zoom/41cx");
}

// Alt+F and a letter opens an entry at once only when no other entry of that menu has the same letter.
static void checkMenuLetters(const QString &root) {
  npq::MainWindow w(root);
  w.show();
  for (const char *name : {"/41cx-adaptive/41cx.kml", "/15c-adaptive/15c.kml", "/75c-adaptive/75c.kml"}) {
    CHECK(w.openDocument(catalogPath(name)), "%s does not open", name);
    for (QAction *top : w.menuBar()->actions()) {
      if (!top->menu() || !top->isVisible()) continue;
      const bool file = top->text() == "&File";
      QMap<QChar, QString> seen;
      for (QAction *a : top->menu()->actions()) {
        if (a->isSeparator() || !a->isVisible()) continue;
        const QString text = a->text();
        const int at = QString(text).replace("&&", "  ").indexOf('&');
        if (at < 0) { CHECK(!file, "%s: File > %s has no letter", name, qPrintable(text)); continue; }
        const QChar letter = text.at(at + 1).toUpper();
        CHECK(!seen.contains(letter), "%s: %s: %s and %s have the same letter", name, qPrintable(top->text()), qPrintable(seen.value(letter)), qPrintable(text));
        seen[letter] = text;
      }
    }
  }
}

// A file opened in the macOS Finder arrives as an event: the window opens it, whatever has the focus.
static void checkFileOpenEvent(const QString &root) {
  const QString p35 = catalogPath("/35/35.kml"), p25 = catalogPath("/25/25.kml");
  QTemporaryDir files;
  const QString state = files.path() + "/from the finder.nst";
  npq::MainWindow w(root);
  w.show();
  const bool autosaveWas = w.option(NPQ_OPT_AUTOSAVE), exitSaveWas = w.option(NPQ_OPT_EXIT_SAVE);
  w.setOption(NPQ_OPT_AUTOSAVE, false);
  w.setOption(NPQ_OPT_EXIT_SAVE, false);
  CHECK(w.openDocument(p35), "no HP-35");
  run(w.face(), 1);
  press(w.face(), Qt::Key_9, "9", 14);
  run(w.face(), 1);
  CHECK(npq_state_save(w.face()->app(), state.toUtf8().constData()), "no state");
  npq_set_saved(w.face()->app());
  CHECK(w.openDocument(p25), "no HP-25");
  npq::FileOpener opener(&w);
  qApp->installEventFilter(&opener);
  QFileOpenEvent event(state);
  QApplication::sendEvent(qApp, &event);
  for (int i = 0; i < 5; i++) QApplication::processEvents();
  CHECK(!qstrcmp(npq_model(w.face()->app()), "35") && display(w.face()).contains("9"), "the file of the event is not open: '%s'", qPrintable(display(w.face())));
  npq_set_saved(w.face()->app());
  w.setOption(NPQ_OPT_AUTOSAVE, autosaveWas);
  w.setOption(NPQ_OPT_EXIT_SAVE, exitSaveWas);
}

// What a calculator held is kept beside its Auto Save when a state file opens it: the newest five, never resumed by themselves.
static void checkReplacedState(const QString &root) {
  const QString p25 = catalogPath("/25/25.kml"), p35 = catalogPath("/35/35.kml");
  CHECK(!p25.isEmpty() && !p35.isEmpty(), "the HP-25 and HP-35 faces are needed");
  if (p25.isEmpty() || p35.isEmpty()) return;
  QTemporaryDir files;
  const QString carried = files.path() + "/carried.nst", half = files.path() + "/half.nst";
  const auto bytes = [](const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
  npq::MainWindow w(root);
  w.show();
  w.setAutosaveInterval(600000);
  const bool autosaveWas = w.option(NPQ_OPT_AUTOSAVE), exitSaveWas = w.option(NPQ_OPT_EXIT_SAVE);
  w.setOption(NPQ_OPT_EXIT_SAVE, false);
  w.setOption(NPQ_OPT_AUTOSAVE, false);
  const QString own = w.autosavePath("25");
  const QDir folder = QFileInfo(own).dir();
  const auto copies = [&] { return folder.entryList({"25-saved-*.nst"}, QDir::Files, QDir::Name); };
  for (const QString &old : copies()) QFile::remove(folder.filePath(old));
  QFile::remove(own);
  QFile::remove(w.savedStatePath("25"));
  CHECK(w.openDocument(p25) && npq_state_save(w.face()->app(), carried.toUtf8().constData()), "no state of an HP-25");
  CHECK(w.openDocument(p35) && w.openDocument(carried) && copies().isEmpty(), "a copy although the HP-25 held nothing");
  w.setOption(NPQ_OPT_AUTOSAVE, true);
  QByteArray held;
  for (int i = 0; i < 7; i++) {
    run(w.face(), 0.3);
    CHECK(w.openDocument(p35), "no HP-35");
    CHECK(w.openDocument(p25) && w.autosaveNow(), "no Auto Save of the HP-25");
    held = bytes(own);
    CHECK(w.openDocument(p35) && w.openDocument(carried), "the state file did not open its HP-25");
    CHECK(!copies().isEmpty() && bytes(folder.filePath(copies().last())) == held, "opening %d: what the HP-25 held is not kept", i + 1);
    QThread::msleep(5);
  }
  CHECK(copies().size() == 5, "%d copies instead of 5", int(copies().size()));
  const QStringList kept = copies();
  CHECK(!kept.isEmpty() && w.openDocument(p35) && w.openDocument(own) && copies() == kept, "opening the Auto Save itself made a copy of it");
  CHECK(!kept.isEmpty() && w.openDocument(folder.filePath(kept.last())), "Open State does not open the copy");
  // The user's own files under such names, new, in place of a copy or a changed copy, survive twenty openings; the program's own
  // copies stay five. Without a readable list nothing is deleted.
  {
    const QString mine = folder.filePath("25-saved-mine.nst"), dated = folder.filePath("25-saved-20200101-000000000.nst"),
                  copy = folder.filePath(kept.value(4)), list = folder.filePath("25-saved.list");
    CHECK(QFile::copy(carried, mine) && QFile::copy(carried, dated), "no files of the user");
    QFile changed(copy);   // the same size and time, other content
    const QDateTime time = QFileInfo(copy).lastModified();
    QByteArray other = bytes(copy);
    CHECK(!other.isEmpty(), "no copy to change");
    if (!other.isEmpty()) other[other.size() - 1] = ' ';
    CHECK(changed.open(QIODevice::WriteOnly) && changed.write(other) == other.size() && changed.flush() && changed.setFileTime(time, QFileDevice::FileModificationTime), "not changed");
    changed.close();
    const auto round = [&](int i) {
      CHECK(w.openDocument(p35) && w.openDocument(p25), "no HP-25");
      press(w.face(), Qt::Key_1 + i % 9, QString(QChar(Qt::Key_1 + i % 9)), 10 + i % 9);
      run(w.face(), 0.1);
      CHECK(w.autosaveNow() && w.openDocument(p35) && w.openDocument(carried), "round %d", i);
      QThread::msleep(5);
    };
    for (int i = 0; i < 20; i++) round(i);
    CHECK(bytes(mine) == bytes(carried) && bytes(dated) == bytes(carried) && bytes(copy) == other, "a file of the user was deleted: %d %d %d",
          QFileInfo::exists(mine), QFileInfo::exists(dated), QFileInfo::exists(copy));
    CHECK(copies().size() == 8, "%d files instead of the user's 3 and 5 copies", int(copies().size()));
    const QStringList then = copies();
    for (const QByteArray &text : {QByteArray("25-saved-mine.nst 1 2 3\n"), QByteArray()}) {   // damaged, then gone
      if (text.isEmpty()) QFile::remove(list);
      else {
        QFile f(list);
        CHECK(f.open(QIODevice::WriteOnly) && f.write(text) == text.size(), "the list was not damaged");
        f.close();
      }
      round(3);
    }
    for (const QString &name : then) CHECK(QFileInfo::exists(folder.filePath(name)), "%s was deleted without a list", qPrintable(name));
    for (const QString &name : copies()) QFile::remove(folder.filePath(name));
    for (int i = 0; i < 6; i++) round(i);
    CHECK(copies().size() == 5, "%d copies instead of 5 in a new list", int(copies().size()));
    // A state that is cut off, and while its message is up the user saves another one over the copy just made: that stays.
    CHECK(w.openDocument(p35), "no HP-35");
    QFile cut(half);
    CHECK(cut.open(QIODevice::WriteOnly) && cut.write(bytes(carried).left(QFileInfo(carried).size() / 2)) > 0, "no half state");
    cut.close();
    QString swapped;
    QStringList earlier;
    QTimer swap;
    QObject::connect(&swap, &QTimer::timeout, [&] {
      if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
        if (swapped.isEmpty()) {
          for (const QString &name : copies()) if (!earlier.contains(name)) swapped = folder.filePath(name);   // made for this opening
          QFile f(swapped);
          const QByteArray users = bytes(carried) + "\n";
          CHECK(!swapped.isEmpty() && f.open(QIODevice::WriteOnly) && f.write(users) == users.size(), "not saved over the copy");
        }
        box->close();
      }
    });
    swap.start(20);
    g_expectSettings = true;
    CHECK(QFile::copy(carried, mine), "no file of the user");
    earlier = copies();
    CHECK(!w.openDocument(half) && !swapped.isEmpty(), "half a state opened, or without a message");
    swap.stop();
    g_expectSettings = false;
    for (int i = 0; i < 7; i++) round(i);
    CHECK(!swapped.isEmpty() && bytes(swapped) == bytes(carried) + "\n", "the state saved over the copy during the message was deleted: %s, %d of %d bytes",
          qPrintable(QFileInfo(swapped).fileName()), int(bytes(swapped).size()), int(bytes(carried).size()) + 1);
    for (const QString &name : copies()) QFile::remove(folder.filePath(name));
    for (int i = 0; i < 5; i++) round(i);
  }
  // Its calculator cannot be told: nothing opens, the copies stay.
  QFile out(half);
  CHECK(out.open(QIODevice::WriteOnly) && out.write("no state") == 8, "not written");
  out.close();
  CHECK(w.openDocument(p35), "no HP-35");
  const QStringList before = copies();
  QTimer closer;
  QObject::connect(&closer, &QTimer::timeout, [] {
    if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) box->close();
  });
  closer.start(20);
  g_expectSettings = true;   // the modal guard leaves the message to this section
  CHECK(!w.openDocument(half) && copies() == before, "a file that is no state changed the copies");
  // The disk is full: the copy cannot be written, and the calculator in front stays. A limit on the size of a file stands for it.
  QFile big(own);
  CHECK(big.open(QIODevice::Append) && big.write(QByteArray(1 << 20, '\n')) == 1 << 20, "the Auto Save was not made large");
  big.close();
  struct rlimit was;
  getrlimit(RLIMIT_FSIZE, &was);
  const struct rlimit small = {1 << 19, was.rlim_max};
  const auto signalWas = std::signal(SIGXFSZ, SIG_IGN);
  setrlimit(RLIMIT_FSIZE, &small);
  const bool openedFull = w.openDocument(carried);
  setrlimit(RLIMIT_FSIZE, &was);
  std::signal(SIGXFSZ, signalWas);
  CHECK(!openedFull && !qstrcmp(npq_model(w.face()->app()), "35"), "a full disk: the %s is in front", npq_model(w.face()->app()));
  CHECK(copies() == before && folder.entryList(QDir::Files).filter("qt_temp").isEmpty(), "a full disk left a file or took a copy away");
  // The oldest copy, opened itself, is not the one that goes. The next opening takes it.
  const QString oldest = folder.filePath(before.value(0));
  const QByteArray oldestHeld = bytes(oldest);
  CHECK(w.openDocument(oldest) && copies().size() == 6 && !oldestHeld.isEmpty() && bytes(oldest) == oldestHeld, "the oldest copy was opened and deleted, %d are left", int(copies().size()));
  QThread::msleep(5);
  CHECK(w.openDocument(p35) && w.openDocument(carried) && copies().size() == 5 && !QFileInfo::exists(oldest), "%d copies after the next opening", int(copies().size()));
  // Another window keeps the HP-25: this one's own file is kept, not the other's.
  CHECK(w.openDocument(p35), "no HP-35");
  QProcess first;
  first.start(QCoreApplication::applicationFilePath(), {"--keep", "keeper:25"});
  CHECK(first.waitForStarted() && first.waitForReadyRead(20000) && first.readLine().startsWith("held"), "the first window did not take the HP-25");
  const QStringList files25 = folder.entryList({"*-25.companion.nst"}, QDir::Files);
  CHECK(w.openDocument(p25), "no HP-25 in the second window");
  auto *notice = w.findChild<QMessageBox *>("Also open in another window");
  CHECK(notice && notice->text().contains("autosave") && !notice->text().contains("paper"), "the HP-25 has no printer paper");
  // Held apart from the keeper's HP-25, whose Auto Save is 25.nst. The first key after a start can be lost.
  run(w.face(), 0.5);
  const struct { int key; const char *text; int scan; } number[] = {{Qt::Key_7, "7", 16}, {Qt::Key_Period, ".", 60}, {Qt::Key_8, "8", 17}, {Qt::Key_9, "9", 18}};
  for (const auto &k : number) { press(w.face(), k.key, k.text, k.scan); run(w.face(), 0.3); }
  CHECK(display(w.face()).contains("7.89"), "the second window's HP-25 shows '%s' after 7.89", qPrintable(display(w.face())));
  CHECK(w.autosaveNow(), "no save of the second window");
  QString second;
  for (const QString &f : folder.entryList({"*-25.companion.nst"}, QDir::Files)) if (!files25.contains(f)) second = folder.filePath(f);
  CHECK(!bytes(second).isEmpty() && bytes(second) != bytes(own) && w.openDocument(p35), "the second window did not save");
  const QByteArray secondHeld = bytes(second);   // read here: choosing the HP-35 saved the HP-25 once more
  const QStringList earlier = copies();
  CHECK(secondHeld != bytes(own) && w.openDocument(carried), "the second window did not open the state");
  CHECK(!copies().isEmpty() && copies() != earlier && bytes(folder.filePath(copies().last())) == secondHeld, "what the second window's HP-25 held is not kept");
  CHECK(!display(w.face()).contains("7.89"), "the state did not replace the 7.89");
  const bool copyOpens = !copies().isEmpty() && w.openDocument(folder.filePath(copies().last()));
  run(w.face(), 0.3);
  CHECK(copyOpens && display(w.face()).contains("7.89"), "the copy shows '%s', not the second window's 7.89", qPrintable(display(w.face())));
  for (int i = 0; i < 5; i++) QApplication::processEvents();
  for (QMessageBox *box : w.findChildren<QMessageBox *>()) delete box;
  CHECK(w.openDocument(p35), "no HP-35");
  first.closeWriteChannel();
  CHECK(first.waitForFinished(20000), "the first window did not end");
  QFile::remove(second);
  // The calculator opens but the state does not (its module is gone): a new calculator is in front, and what the old one held stays.
  const QString p41 = catalogPath("/41cv/41cv.kml"), module = files.path() + "/gone.mod", without = files.path() + "/without.nst";
  const QString own41 = w.autosavePath("41cv");
  // Other Open State cases can leave a copy in this test profile, just as for the HP-25 above.
  for (const QString &old : folder.entryList({"41cv-saved-*.nst"}, QDir::Files)) QFile::remove(folder.filePath(old));
  char why[256] = "";
  QFile::remove(w.savedStatePath("41cv"));
  CHECK(QFile::copy(root + "/modules/82143a.mod", module) && w.openDocument(p41), "no HP-41CV or no module");
  run(w.face(), 1);
  press(w.face(), Qt::Key_9, "9", 14);
  CHECK(w.autosaveNow() && QFileInfo::exists(own41), "the HP-41CV is not saved");
  const QByteArray held41 = bytes(own41);
  w.setOption(NPQ_OPT_AUTOSAVE, false);
  CHECK(npq_module_install(w.face()->app(), module.toUtf8().constData(), 2, why, sizeof why) &&
        npq_state_save(w.face()->app(), without.toUtf8().constData()) && QFile::remove(module) && w.openDocument(p35), "no state without its module");
  CHECK(!w.openDocument(without) && !qstrcmp(npq_model(w.face()->app()), "41cv"), "a state without its module opened, or no HP-41CV");
  run(w.face(), 0.3);
  CHECK(w.autosaveNow() && bytes(own41) != held41, "the next save did not replace the old one");
  const QStringList kept41 = folder.entryList({"41cv-saved-*.nst"}, QDir::Files);
  CHECK(kept41.size() == 1 && bytes(folder.filePath(kept41.value(0))) == held41, "%d copies of what the HP-41CV held", int(kept41.size()));
  for (const QString &old : kept41) QFile::remove(folder.filePath(old));
  QFile::remove(own41);
  for (int i = 0; i < 5; i++) QApplication::processEvents();
  g_expectSettings = false;
  for (QMessageBox *box : w.findChildren<QMessageBox *>()) delete box;
  for (const QString &old : copies()) QFile::remove(folder.filePath(old));
  QFile::remove(own);
  w.setOption(NPQ_OPT_AUTOSAVE, autosaveWas);
  w.setOption(NPQ_OPT_EXIT_SAVE, exitSaveWas);
}

// File > Open State on the program's own Auto Save or exit file: when that state cannot be restored, the next save must not replace it,
// whichever calculator was open. A file of the user's own is never moved or renamed.
static void checkOpenOwnState(const QString &root) {
  const QString p41 = catalogPath("/41cv/41cv.kml"), p35 = catalogPath("/35/35.kml");
  CHECK(!p41.isEmpty() && !p35.isEmpty(), "the HP-41CV and HP-35 faces are needed");
  if (p41.isEmpty() || p35.isEmpty()) return;
  QTemporaryDir files;
  const QString module = files.path() + "/own.mod", users = files.path() + "/mine.nst";
  const auto bytes = [](const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
  const auto open = [](npq::MainWindow &w, const QString &path, bool *opened) {   // File > Open State, and the text of its message
    QString text;
    QTimer closer;
    QObject::connect(&closer, &QTimer::timeout, [&] {
      if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) { text += box->text(); box->close(); }
    });
    closer.start(20);
    g_expectSettings = true;   // the modal guard leaves the message to this section
    *opened = w.openDocument(path);
    for (int i = 0; i < 5; i++) QApplication::processEvents();
    g_expectSettings = false;
    for (QMessageBox *box : w.findChildren<QMessageBox *>()) {
      text += box->text();
      if (const char *shots = std::getenv("NPQ_UI_SHOTS"))
        box->grab().save(QString("%1/open-state-%2.png").arg(shots, box->text().contains("open calculator") ? "same" : "other"));   // to look at
      delete box;
    }
    return text;
  };
  npq::MainWindow w(root);
  w.show();
  w.setAutosaveInterval(600000);
  const bool autosaveWas = w.option(NPQ_OPT_AUTOSAVE), exitSaveWas = w.option(NPQ_OPT_EXIT_SAVE);
  w.setOption(NPQ_OPT_AUTOSAVE, false);
  w.setOption(NPQ_OPT_EXIT_SAVE, false);
  // A state whose module is gone cannot be restored.
  CHECK(QFile::copy(root + "/modules/82143a.mod", module) && w.openDocument(p41), "no HP-41CV or no module");
  char why[256] = "";
  CHECK(npq_module_install(w.face()->app(), module.toUtf8().constData(), 2, why, sizeof why), "the module was not installed: %s", why);
  CHECK(npq_state_save(w.face()->app(), users.toUtf8().constData()) && QFile::remove(module), "no state without its module");
  const QByteArray state = bytes(users);
  w.setOption(NPQ_OPT_EXIT_SAVE, true);
  for (const bool exitFile : {true, false})
    for (const bool same : {true, false}) {
      const QString own = exitFile ? w.savedStatePath("41cv") : w.autosavePath("41cv");
      const QString name = QString("the %1 file, %2 open").arg(exitFile ? "exit" : "Auto Save", same ? "HP-41CV" : "HP-35");
      const QDir folder = QFileInfo(own).dir();
      QFile::remove(own);
      w.openDocument(same ? p41 : p35);
      QDir().mkpath(folder.path());
      const QStringList before = folder.entryList(QDir::Files);
      QFile out(own);
      CHECK(out.open(QIODevice::WriteOnly) && out.write(state) == state.size(), "%s: not written", qPrintable(name));
      out.close();
      bool opened = true;
      const QString text = open(w, own, &opened);
      CHECK(!opened && !text.isEmpty(), "%s: a state without its module opened, or without a message", qPrintable(name));
      CHECK(!qstrcmp(npq_model(w.face()->app()), "41cv"), "%s: the %s is open", qPrintable(name), npq_model(w.face()->app()));
      run(w.face(), 0.3);
      if (exitFile) w.saveOnExit();   // the next save
      else CHECK(w.autosaveNow(), "%s: no Auto Save", qPrintable(name));
      QString kept;
      for (const QString &f : folder.entryList(QDir::Files)) if (!before.contains(f) && bytes(folder.filePath(f)) == state) kept = folder.filePath(f);
      CHECK(!kept.isEmpty(), "%s: the next save wrote over the state that could not be restored", qPrintable(name));
      CHECK(kept.isEmpty() || text.contains(kept), "%s: the message does not name %s", qPrintable(name), qPrintable(kept));
      CHECK(kept.isEmpty() || text.contains("A new calculator was started") == !same, "%s: the message is '%s'", qPrintable(name), qPrintable(text));
      if (!kept.isEmpty()) QFile::remove(kept);
      QFile::remove(own);
      // The same state in a file of the user's own stays where it is.
      w.openDocument(same ? p41 : p35);
      open(w, users, &opened);
      CHECK(!opened && bytes(users) == state && QDir(files.path()).entryList(QDir::Files) == QStringList{"mine.nst"}, "%s: the user's own file was touched", qPrintable(name));
    }
  w.setOption(NPQ_OPT_AUTOSAVE, autosaveWas);
  w.setOption(NPQ_OPT_EXIT_SAVE, exitSaveWas);
  QFile::remove(w.savedStatePath("41cv"));
  QFile::remove(w.autosavePath("41cv"));
}

// A program file dropped on the HP-75 is loaded into it (and ignored by the others); --console starts paused with the debugger open;
// --debug-pacs adds the faceplate pack report to About.
static void checkLaunchExtras(const QString &root) {
  {   // Export completes the suffix after the picker checked the name as typed.
    npq::MainWindow w(root);
    w.show();
    CHECK(w.openFresh(catalogPath("/41cv/41cv.kml")), "no HP-41CV for export");
    QTemporaryDir dir;
    const QString typed = dir.filePath("work.v1");
    for (const QString &suffix : {QString(".lod"), QString(".d41")}) {
      QFile old(typed + suffix);
      CHECK(old.open(QIODevice::WriteOnly) && old.write("keep") == 4, "could not prepare the existing export");
      old.close();
      bool asked = false;
      QTimer answer;
      QObject::connect(&answer, &QTimer::timeout, [&] {
        if (auto *dialog = qobject_cast<QFileDialog *>(QApplication::activeModalWidget())) {
          auto *field = dialog->findChild<QLineEdit *>("fileNameEdit");
          if (!field) { dialog->reject(); return; }
          field->setText(typed);
          QMetaObject::invokeMethod(dialog, "accept");
        } else if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
          asked = box->text().contains(old.fileName().section('/', -1)) && box->button(QMessageBox::No);
          if (asked) box->button(QMessageBox::No)->click(); else box->reject();
        }
      });
      answer.start(20);
      g_expectSettings = true;   // the timer here answers both the picker and the question
      w.action(suffix == ".lod" ? "Export V41 Configuration..." : "Export HP-41 DM41 Dump...")->trigger();
      g_expectSettings = false;
      CHECK(asked && old.open(QIODevice::ReadOnly) && old.readAll() == "keep", "unconfirmed replacement of %s", qPrintable(old.fileName()));
    }
  }
  const QString p75 = catalogPath("/75c-adaptive/75c.kml"), p15 = catalogPath("/15c-adaptive/15c.kml"), p41 = catalogPath("/41cv/41cv.kml");
  CHECK(!p75.isEmpty() && !p15.isEmpty(), "the HP-75 and HP-15C faces are needed");
  if (p75.isEmpty() || p15.isEmpty()) return;
  QTemporaryDir dir;
  QFile prog(dir.filePath("npqdrop.bas"));
  CHECK(prog.open(QIODevice::WriteOnly), "no scratch file");
  prog.write("10 DISP \"NPQ DROP\"\n20 END\n");
  prog.close();
  const QUrl program = QUrl::fromLocalFile(prog.fileName());
  {
    npq::MainWindow w(root);
    w.show();
    w.openDocument(p75);
    run(w.face(), 1.0);
    CHECK(dropFiles(w, {program}), "the HP-75 did not accept a dragged file");
    npq::Hp75LoadWindow again(w.face(), prog.fileName());
    int asked = 0, loaded = 0;
    if (again.ok()) again.loadChecked([&](const QString &) { asked++; return false; }, &loaded);
    CHECK(asked == 1, "the dropped program is not in the HP-75's memory (asked %d)", asked);
  }
  {
    npq::MainWindow w(root);
    w.show();
    w.openDocument(p15);
    CHECK(!dropFiles(w, {program}), "the HP-15C accepted a dragged program file");
  }
  if (!p41.isEmpty()) {
    npq::MainWindow w(root);
    w.show();
    w.openDocument(p41);
    run(w.face(), 0.3);
    CHECK(!npq_paused(w.face()->app()), "the HP-41CV started paused");
    w.startInDebugger();
    QApplication::processEvents();
    CHECK(npq_paused(w.face()->app()), "--console did not pause the calculator");
    bool visible = false;
    for (auto *d : w.findChildren<npq::DebuggerWindow *>()) visible = visible || d->isVisible();
    CHECK(visible, "--console did not open the Internal Debugger");
    CHECK(!w.aboutText().contains("Faceplate pacs searched"), "About names the pack search without --debug-pacs");
    w.setDebugPacs(true);
    CHECK(w.aboutText().contains("Faceplate pacs searched beside faceplates in"), "--debug-pacs added nothing to About: %s", qPrintable(w.aboutText().right(200)));
  }
}

// Tools > HP-75 HP-IL Devices: the drives, the printer and DOSLINK, applied at once to the open HP-75 and kept for the next.
static void checkHpilDevices(const QString &root) {
  QKeyEvent upper(QEvent::KeyPress, Qt::Key_A, Qt::ShiftModifier, "A");
  QKeyEvent lower(QEvent::KeyPress, Qt::Key_A, Qt::NoModifier, "a");
  CHECK(npq::hostKey(&upper, true) == 'A' && npq::hostKey(&lower, true) == 'a', "the HP-75 lost the case of Aa");
  CHECK(npq::hostKey(&upper, false) == 'a', "other calculators still need their lowercase key codes");
#ifdef Q_OS_MACOS
  QKeyEvent on(QEvent::KeyPress, Qt::Key_CapsLock, Qt::NoModifier, 0, 57, 0x10000);
  QKeyEvent off(QEvent::KeyRelease, Qt::Key_CapsLock, Qt::NoModifier, 0, 57, 0);
#else
  QKeyEvent on(QEvent::KeyPress, Qt::Key_CapsLock, Qt::NoModifier, 66, 0, 0);
  QKeyEvent off(QEvent::KeyPress, Qt::Key_CapsLock, Qt::NoModifier, 66, 0, 2);
#endif
  CHECK(npq::hostKey(&on, true) == 0x1302 && npq::hostKey(&off, true) == 0x1303, "Caps Lock did not send both LOCK commands");
  const QString p75 = catalogPath("/75c-adaptive/75c.kml"), p15 = catalogPath("/15c-adaptive/15c.kml");
  CHECK(!p75.isEmpty() && !p15.isEmpty(), "the HP-75 and HP-15C faces are needed");
  if (p75.isEmpty() || p15.isEmpty()) return;
  QTemporaryDir dir;
  npq::MainWindow w(root);
  w.show();
  w.openDocument(p15);
  CHECK(w.action("HP-75 HP-IL Devices...") && !w.action("HP-75 HP-IL Devices...")->isVisible(), "the HP-IL Devices entry shows for the HP-15C");
  w.openDocument(p75);
  run(w.face(), 0.5);
  QAction *entry = w.action("HP-75 HP-IL Devices...");
  CHECK(entry && entry->isVisible() && entry->isEnabled(), "Tools > HP-75 HP-IL Devices is missing for the HP-75");
  if (!entry) return;
  entry->trigger();
  npq::Hp75HpilWindow *h = w.hp75Hpil();
  CHECK(h && h->isVisible(), "the HP-IL Devices window did not open");
  if (!h) return;
  CHECK(h->onLoop(NPQ_HPIL_PRINTER) && h->onLoop(NPQ_HPIL_DISC) && h->onLoop(NPQ_HPIL_DOSLINK), "the default devices are not on the loop");
  CHECK(h->imagePath(0).endsWith("HDRIVE1.DAT") && h->dosIn().endsWith("EMU_IN.DAT") && h->dosOut().endsWith("EMU_OUT.DAT"), "default files: %s, %s, %s",
        qPrintable(h->imagePath(0)), qPrintable(h->dosIn()), qPrintable(h->dosOut()));
  CHECK(h->setOnLoop(NPQ_HPIL_PRINTER, false).isEmpty() && !h->onLoop(NPQ_HPIL_PRINTER) && h->status().contains("The printer is off the loop"),
        "the printer did not leave the loop: %s", qPrintable(h->status()));
  npq_hpil_devices core;
  npq_hpil_devices_get(w.face()->app(), &core);
  CHECK(!(core.devices & NPQ_HPIL_PRINTER), "the open HP-75 still has the printer on its loop");
  h->setOnLoop(NPQ_HPIL_PRINTER, true);
  // A file that is no disc image is refused with the reason; a new image goes into a drive, and only into one at a time.
  QFile junk(dir.filePath("junk.dat"));
  CHECK(junk.open(QIODevice::WriteOnly), "no scratch file");
  junk.write(QByteArray(700, 'x'));
  junk.close();
  CHECK(!h->chooseImage(0, junk.fileName()).isEmpty(), "a file that is not a LIF image went into HDRIVE1");
  const QString image = dir.filePath("new.dat");
  CHECK(h->newImage(0, 6, image).isEmpty() && QFileInfo(image).size() > 0 && h->imagePath(0) == image && h->status().contains("holds a new, empty"),
        "a new image did not go into HDRIVE1: %s", qPrintable(h->status()));
  CHECK(!h->imageNote(0).isEmpty() && !h->imageNote(0).contains("Not a LIF"), "the image note is '%s'", qPrintable(h->imageNote(0)));
  wait(50);
  QWidget *focus = QApplication::focusWidget();
  for (const char *line : {"ASSIGN IO ':D1,:PR,:DL'\r", "10 DISP 1\r", "NAME 'ONE'\r", "COPY 'ONE' TO 'ONE:D1'\r"}) {
    for (; *line; line++) {
      npq_key(w.face()->app(), 1, *line, true);
      npq_key_release(w.face()->app(), 1);
    }
    for (int i = 0; i < 70; i++) npq_tick(w.face()->app(), .05);
  }
  char note[200];
  CHECK(npq_hpil_check_image(qPrintable(image), note, sizeof note) && strstr(note, "1 file"), "COPY to HDRIVE1: %s", note);
  wait(600);
  CHECK(h->imageNote(0).contains("1 file"), "the open drive after COPY: %s", qPrintable(h->imageNote(0)));
  CHECK(QApplication::focusWidget() == focus, "COPY took focus");
  h->setOnLoop(NPQ_HPIL_DISC2, true);
  CHECK(h->newImage(1, 6, image).contains("already"), "the same image went into both drives");
  CHECK(h->setWriteProtected(0, true).isEmpty() && h->status().contains("write protected"), "write protect: %s", qPrintable(h->status()));
  npq_hpil_devices_get(w.face()->app(), &core);
  CHECK(core.read_only[0] && QString::fromUtf8(core.disc[0]) == image, "the open HP-75 did not get the write protected image");
  // DOSLINK: a file it reads cannot also be the output, a drive's image cannot be written by it.
  const QString in = dir.filePath("in.txt"), out = dir.filePath("out.txt");
  CHECK(QFile(in).open(QIODevice::WriteOnly), "cannot prepare DOSLINK input");
  CHECK(h->chooseDosIn(in).isEmpty() && h->dosIn() == in, "DOSLINK input: %s", qPrintable(h->status()));
  CHECK(!h->chooseDosOut(in).isEmpty() && !h->chooseDosOut(image).isEmpty(), "DOSLINK was allowed to write a file it reads or a drive's image");
  CHECK(h->chooseDosOut(out).isEmpty() && h->dosOut() == out, "DOSLINK output: %s", qPrintable(h->status()));
  // Output first, even when the file does not exist yet. New must refuse before writing.
  CHECK(!h->newImage(1, 0, out).isEmpty() && !QFileInfo::exists(out), "New used DOSLINK's output as a drive");
  CHECK(QFile::copy(image, out), "could not prepare an existing image");
  CHECK(!h->chooseImage(1, out).isEmpty(), "Choose mounted DOSLINK's output");
  CHECK(!h->chooseDosIn(out).isEmpty(), "DOSLINK can read its own output");
  const QString alias = dir.filePath("alias.dat");
  CHECK(QFile::link(image, alias) && !h->chooseDosOut(alias).isEmpty(), "a link to a protected drive became DOSLINK output");
  npq_hpil_devices conflict = core;
  std::strcpy(conflict.dos_out, conflict.disc[0]);
  npq_hpil_devices_set(w.face()->app(), &conflict);
  CHECK(npq_hpil_devices_refused(w.face()->app()) == NPQ_HPIL_DOSLINK, "restored DOSLINK writes to the protected image");
  npq_hpil_devices_set(w.face()->app(), &core);
  h->chooseDosOut(out);
  h->clearPointer();
  CHECK(h->status().contains("Clear pointer"), "Clear pointer: %s", qPrintable(h->status()));
  CHECK(h->chooseDosIn(QString()).isEmpty() && h->dosIn().startsWith("None"), "DOSLINK input None: %s", qPrintable(h->dosIn()));
  CHECK(h->eject(0).isEmpty() && h->imagePath(0) == "No medium", "Eject left '%s'", qPrintable(h->imagePath(0)));
  // What was chosen is what the next HP-75 gets.
  h->chooseImage(0, image);
  npq_hpil_devices later;
  npq::Hp75HpilWindow::loadSettings(&later);
  CHECK(QString::fromUtf8(later.disc[0]) == image && QString::fromUtf8(later.dos_out) == out && (later.devices & NPQ_HPIL_DISC2), "the choices were not kept");
  npq::MainWindow again(root);
  again.openDocument(p75);
  npq_hpil_devices fresh;
  npq_hpil_devices_get(again.face()->app(), &fresh);
  CHECK(QString::fromUtf8(fresh.disc[0]) == image && QString::fromUtf8(fresh.dos_out) == out, "a new HP-75 did not get the chosen files");
}

// Choosing a skin with another shape takes the window with it (a window that is shown, its calculator open, no section before it).
static void checkSkinShape(const QString &root, const QString &fifteen) {
  npq::MainWindow vm(root);
  vm.show();
  vm.openDocument(fifteen);
  QApplication::processEvents();
  QString other;
  for (size_t i = 0, n = npq_catalog_count(); i < n && other.isEmpty(); i++) {
    const QString path = QString::fromUtf8(npq_catalog_item(i)->path);
    if (path != fifteen && path.contains("/15c") && path.endsWith("/15c.kml") && !path.contains("-landscape")) other = path;
  }
  CHECK(!other.isEmpty(), "no other 15C skin");
  if (other.isEmpty()) return;
  vm.chooseSkinForTest(other);
  wait(600);
  const QSize d = vm.face()->designSize();
  const double have = double(vm.face()->width()) / vm.face()->height(), want = double(d.width()) / d.height();
  CHECK(std::abs(have - want) / want < 0.05, "after choosing another skin the face is %.3f wide for its height, not %.3f", have, want);
}

static void checkComplexRegisters(const QString &root) {
  const QString path = catalogPath("/15c-adaptive/15c.kml");
  CHECK(!path.isEmpty(), "no adaptive HP-15C face to test complex mode with");
  if (path.isEmpty()) return;
  npq::MainWindow w(root);
  w.show();
  QFile::remove(w.savedStatePath("15c"));   // a state left by an earlier section would come back mid-entry
  QFile::remove(w.autosavePath("15c"));
  {   // the face as a new user sees it: an earlier section may have left it rotated or compact, and the ON key is where the portrait face has it
    QSettings &prefs = npq::settings();
    for (const char *key : {"shownOrientation/15c", "orientationLock/15c", "compact/15c", "variant/15c"}) prefs.remove(key);
  }
  w.openDocument(path);
  run(w.face(), 0.3);
  tapOn(w.face());   // ON
  run(w.face(), 0.5);
  for (int i = 0; i < 3; i++) press(w.face(), Qt::Key_Return, "\r", 36);   // the first key after a start can be lost
  run(w.face(), 0.3);
  w.showStack();
  npq::StackWindow *sw = w.stackWindow();
  CHECK(sw && sw->isVisible(), "Stack and Registers did not open for the HP-15C");
  if (!sw) return;
  sw->refresh();
  CHECK(!sw->stackLabels().contains("Im X") && !sw->clipboardText().contains("Im X"), "imaginary rows show outside complex mode");
  sw->setEditMode(true);
  QString flagMessage;
  for (int attempt = 0; attempt < 3; attempt++) {   // the first key after a start can be lost, as the core's own test allows for
    flagMessage = sw->setFlag("8", true);
    if (flagMessage.isEmpty()) break;
    run(w.face(), 0.3);
  }
  CHECK(flagMessage.isEmpty(), "complex mode (flag 8) could not be set: %s", qPrintable(flagMessage));
  sw->refresh();
  const QStringList labels = sw->stackLabels();
  for (const char *name : {"Im X", "Im Y", "Im Z", "Im T", "Im Last X"})
    CHECK(labels.contains(name), "the stack window has no %s in complex mode (%s)", name, qPrintable(labels.join(", ")));
  CHECK(sw->setStack("Im X", "3.5").isEmpty(), "the imaginary part of X could not be set");
  sw->refresh();
  CHECK(sw->stackValue("Im X").startsWith("3.5"), "Im X reads '%s' after setting 3.5", qPrintable(sw->stackValue("Im X")));
  CHECK(sw->clipboardText().contains("Im X") && sw->clipboardText().contains("3.5"), "Copy to Clipboard lacks the imaginary X: %s", qPrintable(sw->clipboardText().left(200)));
  sw->setFlag("8", false);
  sw->refresh();
  CHECK(!sw->stackLabels().contains("Im X"), "the imaginary rows stay after complex mode ends");
}

// What the window system holds as the window's shape: on X11 what the server says (xwininfo -shape), elsewhere what the window was given.
// A null rectangle means no shape: the whole rectangle.
static QRect shapeOf(npq::MainWindow &w) {
  if (QGuiApplication::platformName() != "xcb") return w.mask().isEmpty() ? QRect() : w.mask().boundingRect();
  QProcess p;
  p.start("xwininfo", {"-id", QString::number(qulonglong(w.winId())), "-shape"});
  p.waitForFinished(8000);
  const QString out = QString::fromUtf8(p.readAllStandardOutput());
  const QRegularExpression extents("Window shape extents:\\s+(\\d+)x(\\d+)\\+(-?\\d+)\\+(-?\\d+)");
  const QRegularExpressionMatch m = extents.match(out);
  if (!m.hasMatch()) {
    CHECK(out.contains("No window shape defined"), "xwininfo said something unexpected: %s", qPrintable(out.left(300)));
    return QRect();
  }
  const double r = w.devicePixelRatioF();   // the server counts the screen's dots
  return QRect(int(m.captured(3).toInt() / r), int(m.captured(4).toInt() / r), int(m.captured(1).toInt() / r), int(m.captured(2).toInt() / r));
}

// The bounds of the face's own outline (its pixels with any alpha), in window coordinates, from the picture the core made.
static QRect faceOutline(npq::MainWindow &w) {
  const QImage image = w.face()->image();
  const QRect box = w.face()->faceRect();
  if (image.isNull()) return QRect();
  const QImage shown = image.size() == box.size() ? image : image.scaled(box.size(), Qt::IgnoreAspectRatio, Qt::FastTransformation);
  int x0 = shown.width(), y0 = shown.height(), x1 = -1, y1 = -1;
  for (int y = 0; y < shown.height(); y++)
    for (int x = 0; x < shown.width(); x++)
      if (qAlpha(shown.pixel(x, y))) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
  if (x1 < 0) return QRect();
  return QRect(QPoint(x0, y0) + box.topLeft() + w.face()->mapTo(&w, QPoint(0, 0)), QPoint(x1, y1) + box.topLeft() + w.face()->mapTo(&w, QPoint(0, 0)));
}

static bool near(const QRect &a, const QRect &b) {
  return std::abs(a.left() - b.left()) <= 2 && std::abs(a.top() - b.top()) <= 2 && std::abs(a.right() - b.right()) <= 2 && std::abs(a.bottom() - b.bottom()) <= 2;
}

// Frameless with no menu bar the shape is the face's outline; with either shown there is none; and it follows every change.
static void checkShape(const QString &root, const QString &fifteen, const QString &adaptive, const QString &thirty5) {
  std::printf("shape test on the '%s' platform\n", qPrintable(QGuiApplication::platformName()));
  npq::MainWindow w(root);
  w.setWindowShape(true);
  w.show();
  w.openDocument(adaptive);
  wait(300);
  const auto expectNone = [&](const char *when) {
    wait(150);
    const QRect s = shapeOf(w);
    CHECK(s.isNull(), "%s: the window has a shape (%dx%d at %d,%d) with the title or menu bar shown", when, s.width(), s.height(), s.x(), s.y());
    CHECK(w.mask().isEmpty(), "%s: the window keeps a mask", when);
  };
  const auto expectFace = [&](const char *when) {
    wait(250);
    const QRect s = shapeOf(w), face = faceOutline(w);
    CHECK(!s.isNull(), "%s: the window has no shape although it is frameless with no menu bar", when);
    CHECK(w.rect().adjusted(-2, -2, 2, 2).contains(s), "%s: the shape (%dx%d at %d,%d) reaches outside the window (%dx%d)", when, s.width(), s.height(), s.x(), s.y(), w.width(), w.height());
    CHECK(near(s, face), "%s: the shape is %dx%d at %d,%d, the face's outline %dx%d at %d,%d", when, s.width(), s.height(), s.x(), s.y(),
          face.width(), face.height(), face.x(), face.y());
  };
  // The default: title and menu bar shown, no shape.
  expectNone("the default");
  // Maximizing with both bars shown (the usual window): the face grows to the window, centered, and nothing cuts the window.
  {
    const QSize normal = w.size();
    w.showMaximized();
    wait(900);
    if (w.isMaximized()) {
      expectNone("maximized with the bars shown");
      const QRect box = w.face()->faceRect();
      CHECK(w.face()->width() > normal.width() && w.face()->height() > normal.height() - 40,
            "maximized, the face widget is %dx%d, no larger than the window was (%dx%d)", w.face()->width(), w.face()->height(), normal.width(), normal.height());
      CHECK(box.width() > normal.width() * 0.9 || box.height() > normal.height() * 0.9, "maximized, the face is still %dx%d", box.width(), box.height());
      CHECK(std::abs(box.center().x() - w.face()->width() / 2) <= 3 && std::abs(box.center().y() - w.face()->height() / 2) <= 3,
            "maximized, the face is at %d,%d, not centered in %dx%d", box.center().x(), box.center().y(), w.face()->width(), w.face()->height());
      w.showNormal();
      wait(900);
      expectNone("restored from maximized");
    }
  }
  w.setOptionForTest(NPQ_OPT_MENU, false);
  expectNone("menu bar hidden, title bar shown");
  w.setOptionForTest(NPQ_OPT_TITLE, false);
  expectFace("frameless, no menu bar");
  // Calculator, variant, zoom, rotate, compact: each reads the shape again, and none leaves the last one's.
  w.openDocument(thirty5);
  expectFace("another calculator");
  const QRect first = shapeOf(w);
  w.openDocument(fifteen);
  expectFace("and another");
  CHECK(!near(first, shapeOf(w)) || w.face()->designSize() == QSize(), "the shape did not change from one calculator to another (%dx%d)", first.width(), first.height());
  w.openDocument(adaptive);
  expectFace("the adaptive face");
  // On a screen of a larger scale the face has more dots than the window has logical pixels, which the shape is in.
  w.face()->setRatioForTest(2.0);
  w.zoomTo(0.8);
  expectFace("on a screen of scale 2");
  w.face()->setRatioForTest(0);
  w.zoomTo(0.6);
  expectFace("a smaller zoom");
  w.zoomTo(1.0);
  expectFace("the zoom back");
  if (QAction *rotate = w.action("Rotate Orientation"); rotate && rotate->isVisible()) {
    rotate->trigger();
    expectFace("turned");
    rotate->trigger();
    expectFace("turned back");
  }
  for (int i = 0; i < 20; i++) {   // a calculator with a compact face
    if (!w.face()->app()) break;
    if (QAction *compact = w.action("Compact Mode"); compact && compact->isVisible()) {
      compact->trigger();
      expectFace("compact");
      compact->trigger();
      expectFace("compact off");
      break;
    }
    const npq_known *k = npq_catalog_item(size_t(i) % npq_catalog_count());
    w.openDocument(QString::fromUtf8(k->path));
    wait(100);
  }
  w.openDocument(adaptive);
  expectFace("the adaptive face again");
  // Sizing the window (a drag, or the window system's maximize) reads the shape again for the new size, and the face fills the new size.
  const QSize normal = w.size();
  w.resize(normal.width() + 140, normal.height() + 220);
  wait(400);
  expectFace("a larger window");
  w.resize(normal);
  wait(400);
  expectFace("the window back");
  w.showMaximized();
  wait(900);
  if (w.isMaximized()) {
    expectFace("maximized");
    const QRect box = w.face()->faceRect();
    CHECK(w.face()->width() > normal.width() && w.face()->height() > normal.height(), "maximized, the face widget is %dx%d, no larger than the window was (%dx%d)",
          w.face()->width(), w.face()->height(), normal.width(), normal.height());
    CHECK(box.width() > normal.width() || box.height() > normal.height(), "maximized, the face is still %dx%d", box.width(), box.height());
    CHECK(std::abs(box.center().x() - w.face()->width() / 2) <= 3 && std::abs(box.center().y() - w.face()->height() / 2) <= 3,
          "maximized, the face is not centered (%d,%d in %dx%d)", box.center().x(), box.center().y(), w.face()->width(), w.face()->height());
    w.showNormal();
    wait(900);
    expectFace("restored from maximized");
  } else {
    std::printf("note: the window system did not maximize the window (%s); that part was not exercised\n", qPrintable(QGuiApplication::platformName()));
  }
  w.showBackLabel();
  expectFace("with the back label open");
  if (w.backLabelWindow()) w.backLabelWindow()->close();
  // Either bar shown takes the shape away; hiding it again brings it back, for the face now open.
  w.setOptionForTest(NPQ_OPT_MENU, true);
  expectNone("menu bar shown, title bar hidden");
  w.setOptionForTest(NPQ_OPT_MENU, false);
  expectFace("menu bar hidden again");
  w.setOptionForTest(NPQ_OPT_TITLE, true);
  expectNone("title bar shown, menu bar hidden");
  w.openDocument(thirty5);
  expectNone("another calculator, title bar shown");
  w.setOptionForTest(NPQ_OPT_TITLE, false);
  expectFace("title bar hidden again, on the other calculator");
  w.setWindowShape(false);
  expectNone("the shape turned off");
}

// Work that a skin change, File > Open after a Factory Reset, or a firmware switch must not lose or bring back.
static void checkSkinKeepsEdits(const QString &root) {
  const QString p25 = catalogPath("/25/25.kml"), other = catalogPath("/25-adaptive/25.kml"), p67 = catalogPath("/67/67.kml");
  CHECK(!p25.isEmpty() && !other.isEmpty() && !p67.isEmpty(), "two HP-25 faces and the HP-67 are needed");
  if (p25.isEmpty() || other.isEmpty() || p67.isEmpty()) return;
  npq::MainWindow m(root);
  m.show();
  m.openDocument(p25);
  run(m.face(), 0.5);
  m.showProgramMemory();
  const int rows = m.programMemory()->rowCount();
  CHECK(m.programMemory()->removeRow(0) && m.programMemory()->rowCount() == rows - 1, "no step to remove");
  m.chooseSkinForTest(other);
  CHECK(m.programMemory()->isVisible() && m.programMemory()->rowCount() == rows - 1 && m.programMemory()->undo(), "a skin change dropped the unapplied edits");
  m.openDocument(p67);
  run(m.face(), 0.3);
  CHECK(m.programMemory()->rowCount() != rows, "Program Memory still shows the HP-25's program for the HP-67");
}

static bool holds(npq::MainWindow &m, const char *text) {
  char *fields = npq_reg_fields(m.face()->app());
  const bool found = fields && std::strstr(fields, text);
  npq_free(fields);
  return found;
}
static bool setR1(npq::MainWindow &m, const char *text) {
  char why[256] = "";
  const bool ok = npq_reg_set(m.face()->app(), 'R', "R1", text, why, sizeof why);
  CHECK(ok && holds(m, text), "R1 could not be set to %s: %s", text, why);
  return ok;
}

static void checkResetStays(const QString &root) {
  const QString p25 = catalogPath("/25/25.kml");
  npq::MainWindow m(root);
  const bool autosave = m.option(NPQ_OPT_AUTOSAVE), exitSave = m.option(NPQ_OPT_EXIT_SAVE);
  m.setOption(NPQ_OPT_AUTOSAVE, false);
  m.setOption(NPQ_OPT_EXIT_SAVE, false);
  m.show();
  m.openDocument(p25);
  run(m.face(), 0.5);
  m.setOption(NPQ_OPT_EXIT_SAVE, true);
  setR1(m, "7.25");
  m.saveOnExit();
  QFile old(m.savedStatePath("25"));
  CHECK(old.open(QIODevice::ReadWrite) && old.setFileTime(QDateTime::currentDateTime().addSecs(-60), QFileDevice::FileModificationTime), "no exit state");
  old.close();
  m.factoryReset(false);
  run(m.face(), 0.3);
  CHECK(!holds(m, "7.25"), "Factory Reset kept R1");
  m.openDocument(p25);
  run(m.face(), 0.3);
  CHECK(!holds(m, "7.25"), "opening the calculator again brought back the state from before the Factory Reset");
  setR1(m, "3.75");
  m.saveOnExit();   // newer than the reset: this is the one to resume
  QFile reset(m.factoryResetFolder() + "/25.nst");
  CHECK(reset.open(QIODevice::ReadWrite) && reset.setFileTime(QDateTime::currentDateTime().addSecs(-30), QFileDevice::FileModificationTime), "no reset state");
  reset.close();
  m.openDocument(p25);
  run(m.face(), 0.3);
  CHECK(holds(m, "3.75"), "the exit state after the reset did not come back");
  QFile::remove(m.savedStatePath("25"));
  QFile::remove(m.factoryResetFolder() + "/25.nst");
  m.setOption(NPQ_OPT_AUTOSAVE, autosave);
  m.setOption(NPQ_OPT_EXIT_SAVE, exitSave);
}

static void checkFirmwareAcrossFaces(const QString &root) {
  // The installed layout shares one calculator folder between both faces.
  QTemporaryDir tree;
  if (!tree.isValid()) { CHECK(false, "temporary faceplate tree"); return; }
  const QString faces = tree.filePath("faceplates"), rom = tree.filePath("calculators/10c");
  CHECK(QDir().mkpath(rom), "calculator folder");
  for (const QString skin : {"10c-adaptive", "10c-dmstyle"}) {
    QDir source(root + "/" + skin), target(faces + "/" + skin);
    CHECK(QDir().mkpath(target.path()), "faceplate folder");
    for (const QString &name : source.entryList(QDir::Files))
      if (!name.endsWith(".ncd"))
        CHECK(QFile::copy(source.filePath(name), target.filePath(name)), "copy %s", qPrintable(name));
  }
  const QString copy = faces + "/10c-adaptive/10c-test.ncd", state = tree.filePath("dm.nst");
  CHECK(QFile::copy(root + "/10c-adaptive/10c.ncd", rom + "/10c.ncd") &&
        QFile::copy(rom + "/10c.ncd", copy), "install 10C firmware");
  const auto listed = [](npq::MainWindow &w) {
    emit w.menu("File")->aboutToShow();
    QAction *item = w.action("Firmware");
    emit item->menu()->aboutToShow();
    return item->isEnabled() && w.action("10c-test") && w.action("10c-test")->isChecked();
  };
  const auto read = [&] { QFile f(state); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
  QSettings &prefs = npq::settings();
  const QVariant old = prefs.value("variant/10c");
  npq::MainWindow w(faces);
  w.show();
  if (!w.openFresh(faces + "/10c-adaptive/10c.kml")) { CHECK(false, "open 10C"); return; }
  w.chooseFirmware("10c-test", false);
  if (QAction *dm = w.action("DM Style")) dm->trigger();
  CHECK(prefs.value("variant/10c").toString() == "10c-dmstyle" && listed(w), "DM Style lost the running firmware");
  run(w.face(), 0.5);
  tapOn(w.face());
  run(w.face(), 0.5);
  press(w.face(), Qt::Key_Backspace, QString(), 22);
  run(w.face(), 0.3);
  setR1(w, "42.75");
  CHECK(npq_state_save(w.face()->app(), state.toUtf8().constData()), "save on DM Style");
  const QByteArray original = read();
  CHECK(!original.isEmpty() && npq_state_restore(w.face()->app(), state.toUtf8().constData()),
        "in-place restore after changing face");
  npq::MainWindow again(faces);
  // Dismiss the error on a failing build so the test can report the refusal.
  QTimer::singleShot(0, &again, [] {
    if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) box->accept();
  });
  CHECK(again.openDocument(state) && again.action("DM Style") && again.action("DM Style")->isChecked() &&
        listed(again) && holds(again, "42.75"), "new window did not restore the remembered face and firmware");
  CHECK(QFile::remove(copy) && !npq_state_restore(w.face()->app(), state.toUtf8().constData()),
        "missing firmware accepted");
  const QString why = QString::fromUtf8(npq_state_notice());
  CHECK(why.contains("10c-test.ncd") && why.contains(rom) && read() == original,
        "missing firmware location or state changed: %s", qPrintable(why));
  if (old.isValid()) prefs.setValue("variant/10c", old); else prefs.remove("variant/10c");
  npq_catalog_scan(root.toUtf8().constData());
}

static void checkFirmwareMenu(const QString &root) {
  checkFirmwareAcrossFaces(root);
  QTemporaryDir folder;
  CHECK(folder.isValid(), "temporary firmware folder");
  if (!folder.isValid()) return;
  for (const QString model : {"10c", "25c"}) {
    QDir source(root + "/" + model + "-adaptive");
    for (const QString &name : source.entryList(QDir::Files))
      CHECK(QFile::copy(source.filePath(name), folder.filePath(name)), "copy %s", qPrintable(name));
    npq::MainWindow w(root);
    w.show();
    if (!w.openDocument(folder.filePath(model + ".kml"))) { CHECK(false, "open firmware fixture"); return; }
    QMenu *file = w.menu("File");
    QAction *item = w.action("Firmware");
    if (!file || !item || !item->menu()) { CHECK(false, "missing File > Firmware"); return; }
    auto open = [&] {
      emit file->aboutToShow();
      return item->isEnabled();
    };
    if (model == "10c") {
      CHECK(!open(), "Firmware enabled without an alternative");
      QString copy = folder.filePath("10c-test.ncd");
      CHECK(QFile::copy(folder.filePath("10c.ncd"), copy), "copy 10C firmware");
      CHECK(open(), "File missed an added 10C firmware");
      CHECK(QFile::remove(copy), "remove firmware while File is open");
      emit item->menu()->aboutToShow();
      CHECK(item->menu()->actions().size() == 2 && item->menu()->actions().last()->text() == "10c-test",
            "own firmware missing from submenu");
      CHECK(!open(), "File missed a removed 10C firmware");
      CHECK(QFile::copy(folder.filePath("10c.ncd"), copy) && open(), "restore own firmware");
      CHECK(npq_firmware_select(w.face()->app(), "10c-test"), "run own firmware");
      CHECK(QFile::remove(copy) && open(), "cannot return to the original firmware");
      emit item->menu()->aboutToShow();
      CHECK(item->menu()->actions().size() == 1 && item->menu()->actions().first()->text() == "10c",
            "original firmware missing");
      w.chooseFirmware("10c", false);
      CHECK(!open(), "Firmware enabled after switching back");
    } else {
      CHECK(npq_firmware_select(w.face()->app(), "25c-lp"), "start LP board");
      CHECK(QFile::remove(folder.filePath("25c.ncd")), "remove alternate firmware");
      CHECK(open(), "Firmware disabled while Low Power settings apply");
      emit item->menu()->aboutToShow();
      CHECK(w.action("Disable Sleep Mode") && w.action("Show Panamatik Calculator's Keys"), "missing LP settings");
    }
    for (const QString &name : QDir(folder.path()).entryList(QDir::Files)) QFile::remove(folder.filePath(name));
  }
}

static void checkFirmwareSaves(const QString &root) {
  const auto read = [](const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); };
  {   // The LP board can run an HP-25 or an HP-27. Its files still belong to the HP-25C.
    npq::MainWindow w(root);
    const bool automatic = w.option(NPQ_OPT_AUTOSAVE), exit = w.option(NPQ_OPT_EXIT_SAVE);
    w.setOption(NPQ_OPT_AUTOSAVE, false);
    w.setOption(NPQ_OPT_EXIT_SAVE, true);
    const QString host = catalogPath("/25c-adaptive/25c.kml");
    const QString plain = catalogPath("/25-adaptive/25.kml");
    w.show();
    CHECK(w.openFresh(plain), "no HP-25");
    run(w.face(), 0.5);
    setR1(w, "7.25");
    CHECK(w.saveOnExit(), "HP-25 did not save");
    const QByteArray first = read(w.savedStatePath("25")), other = read(w.autosavePath("27"));
    CHECK(!first.isEmpty() && w.openFresh(host), "no HP-25C");
    w.chooseFirmware("25c-lp", false);
    run(w.face(), 0.5);
    press(w.face(), Qt::Key_4, "4", 16);
    run(w.face(), 0.3);
    CHECK(w.saveOnExit() && !read(w.savedStatePath("25c")).isEmpty() && read(w.savedStatePath("25")) == first,
          "the HP-25C LP exit state replaced the HP-25's");
    CHECK(npq_lp_switch_for_test(w.face()->app(), "HP-27E LP", false), "cannot switch to the HP-27E");
    run(w.face(), 0.5);
    CHECK(w.autosaveNow() && !read(w.autosavePath("25c")).isEmpty() && read(w.autosavePath("27")) == other,
          "the HP-25C LP recovery file followed its guest calculator");
    CHECK(w.openDocument(plain) && holds(w, "7.25"), "the HP-25's R1 was lost");
    CHECK(w.openDocument(host) && QString::fromUtf8(npq_firmware_current(w.face()->app())) == "25c-lp",
          "the HP-25C did not resume its LP firmware");
    for (const QString &path : {w.savedStatePath("25"), w.savedStatePath("25c"), w.autosavePath("25c")}) QFile::remove(path);
    w.setOption(NPQ_OPT_AUTOSAVE, automatic);
    w.setOption(NPQ_OPT_EXIT_SAVE, exit);
  }
  const QString p15 = catalogPath("/15c/15c.kml");
  npq::MainWindow m(root);
  const bool autosave = m.option(NPQ_OPT_AUTOSAVE), exitSave = m.option(NPQ_OPT_EXIT_SAVE);
  m.setOption(NPQ_OPT_AUTOSAVE, false);
  m.setOption(NPQ_OPT_EXIT_SAVE, false);
  m.show();
  QFile::remove(m.autosavePath("15c"));
  QFile::remove(m.savedStatePath("15c"));
  m.openDocument(p15);
  run(m.face(), 0.5);
  m.factoryReset(false);   // earlier sections may have left FIX 0, which shows 7.25 as 7.
  CHECK(QFileInfo(m.factoryResetFolder() + "/15c.nst").size() > 0, "Factory Reset of the HP-15C did not write a recovery state");
  run(m.face(), 0.3);
  tapOn(m.face());   // ON
  run(m.face(), 0.5);
  press(m.face(), Qt::Key_Backspace, QString(), 22);
  run(m.face(), 0.3);
  setR1(m, "7.25");
  QFile::remove(m.autosavePath("15c"));
  m.setOption(NPQ_OPT_AUTOSAVE, true);
  const QString before = QString::fromUtf8(npq_firmware_current(m.face()->app()));
  const QString state = m.autosavePath("15c");
  m.chooseFirmware(before == "15c-ce" ? "15c" : "15c-ce", false);
  CHECK(QString::fromUtf8(npq_firmware_current(m.face()->app())) != before, "the firmware did not change");
  CHECK(QFileInfo(state).size() > 0, "the firmware switch cleared the memory without an Auto Save");
  if (QFileInfo(state).size() > 0) CHECK(npq_state_restore(m.face()->app(), state.toUtf8().constData()) && holds(m, "7.25"), "the Auto Save lacks what the switch cleared");
  // With a save that fails nothing is cleared.
  const QString now = QString::fromUtf8(npq_firmware_current(m.face()->app())), folder = QFileInfo(state).absolutePath();
  QFile::remove(state);
  CHECK(QDir().rename(folder, folder + ".away"), "the autosave folder could not be moved");
  QFile block(folder);
  CHECK(block.open(QIODevice::WriteOnly), "the autosave folder could not be blocked");
  block.close();
  bool asked = false;
  g_expectSettings = true;   // the message is answered here
  answerWhenAsked(QMessageBox::Ok, &asked);
  m.chooseFirmware(now == "15c-ce" ? "15c" : "15c-ce", false);
  g_expectSettings = false;
  CHECK(QString::fromUtf8(npq_firmware_current(m.face()->app())) == now, "the firmware changed though the Auto Save failed");
  const QString saved35 = m.savedStatePath("35");
  const QByteArray previous = read(saved35);
  for (int i = 0; i < 2; i++) {
    m.autosaveDue();
    m.autosaveDue();
    const auto warnings = m.findChildren<QMessageBox *>("Autosave");
    CHECK(warnings.size() == 1, "two failed periodic saves gave %d warnings", int(warnings.size()));
    for (auto *box : warnings) delete box;
    if (i) {
      m.setOption(NPQ_OPT_AUTOSAVE, false);
      CHECK(m.openFresh(catalogPath("/35/35.kml")), "cannot open a different calculator");
      // An unused fresh calculator leaves an earlier session alone and has nothing to save.
      run(m.face(), 0.5);
      press(m.face(), Qt::Key_4, "4", 13);
      run(m.face(), 0.3);
      CHECK(npq_used(m.face()->app()), "the HP-35 missed the key");
      m.setOption(NPQ_OPT_AUTOSAVE, true);
      m.autosaveDue();
      const auto other = m.findChildren<QMessageBox *>("Autosave");
      CHECK(other.size() == 1, "the other calculator's first failed save was silent");
      for (auto *box : other) delete box;
    }
    CHECK(QFile::remove(folder) && QDir().rename(folder + ".away", folder), "could not restore the autosave folder");
    m.autosaveDue();
    CHECK(QFileInfo(m.autosavePath(i ? "35" : "15c")).size() > 0, "periodic saving did not resume");
    if (i && !previous.isEmpty()) {
      const QDir dir = QFileInfo(saved35).dir();
      bool kept = false;
      for (const QString &name : dir.entryList({"35-kept-*.nst"}, QDir::Files))
        if (read(dir.filePath(name)) == previous) kept = true;
      CHECK(kept, "the earlier HP-35 session was lost");
    }
    if (!i) {
      CHECK(QDir().rename(folder, folder + ".away") && block.open(QIODevice::WriteOnly), "could not block autosave again");
      block.close();
    }
  }
  m.setOption(NPQ_OPT_AUTOSAVE, autosave);
  m.setOption(NPQ_OPT_EXIT_SAVE, exitSave);
}

// Paste over text typed in Edit as Text asks first, and No keeps the text; text nobody touched is replaced without a question.
static void checkTypedTextKept(const QString &root) {
  const QString p25 = catalogPath("/25/25.kml");
  CHECK(!p25.isEmpty(), "the HP-25 face is needed");
  if (p25.isEmpty()) return;
  npq::MainWindow m(root);
  m.show();
  m.openDocument(p25);
  run(m.face(), 0.5);
  m.showProgramMemory();
  npq::ProgramMemoryWindow *pm = m.programMemory();
  auto *text = pm->findChild<QPlainTextEdit *>();
  QPushButton *paste = nullptr, *edit = nullptr;
  for (QPushButton *b : pm->findChildren<QPushButton *>()) {
    if (b->text().remove('&') == "Paste") paste = b;
    if (b->text().remove('&') == "Edit as Text") edit = b;
  }
  CHECK(text && paste && edit, "Program Memory lacks its text, Paste or Edit as Text");
  const int start = pm->rowCount();
  CHECK(pm->insertChoice(5) && pm->insertChoice(9) && pm->insertChoice(12), "could not draft three steps");
  const QString draft = pm->listing();
  m.action("Program Memory...")->trigger();
  CHECK(pm->rowCount() == start + 3 && pm->listing() == draft, "raising Program Memory lost the draft");
  CHECK(pm->undo() && pm->rowCount() == start + 2 && pm->undo() && pm->undo(), "raising Program Memory lost Undo");
  if (!text || !paste || !edit) return;
  QApplication::clipboard()->setText(pm->listing());
  g_expectSettings = true;   // the questions are answered here
  const auto box = [](QMessageBox::StandardButton button) {   // the number of questions one Paste asks
    auto asked = std::make_shared<int>(0);
    auto *poll = new QTimer(QApplication::instance());
    QObject::connect(poll, &QTimer::timeout, poll, [button, asked] {
      if (auto *b = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
        ++*asked;
        CHECK(b->defaultButton() == b->button(QMessageBox::No), "No is not the default");
        b->button(button)->click();
      }
    });
    poll->start(20);
    return std::make_pair(asked, poll);
  };
  edit->click();
  auto none = box(QMessageBox::No);
  paste->click();
  CHECK(!*none.first && !pm->textMode(), "untouched text asked %d time(s)", *none.first);
  delete none.second;
  edit->click();
  text->insertPlainText("; typed\n");
  auto no = box(QMessageBox::No);
  paste->click();
  CHECK(*no.first == 1 && pm->textMode() && text->toPlainText().startsWith("; typed"), "Paste replaced the typed text (%d question(s))", *no.first);
  delete no.second;
  if (!pm->textMode()) { g_expectSettings = false; return; }
  auto yes = box(QMessageBox::Yes);
  paste->click();
  CHECK(*yes.first == 1 && !pm->textMode(), "Yes did not paste the listing");
  delete yes.second;
  g_expectSettings = false;
}

static void checkReadCard(const QString &root) {
  npq::MainWindow w(root);
  w.show();
  CHECK(w.openFresh(catalogPath("/41cx/41cx.kml")), "no HP-41CX");
  run(w.face(), 1.0);
  QTemporaryDir dir;
  QFile file(dir.filePath("first.raw"));
  CHECK(file.open(QIODevice::WriteOnly), "cannot create program card");
  file.write(QByteArray::fromHex("c000f2005011c0000d"));
  file.close();
  int asked = 0, picked = 0;
  QTimer poll;
  QObject::connect(&poll, &QTimer::timeout, [&] {
    QWidget *modal = QApplication::activeModalWidget();
    if (auto *dialog = qobject_cast<QFileDialog *>(modal)) {
      ++picked;
      static_cast<QDialog *>(dialog)->reject();
    } else if (auto *box = qobject_cast<QMessageBox *>(modal)) {
      ++asked;
      CHECK(box->text().contains("no END") && box->text().contains("GTO . .") &&
            box->text().contains("replace"), "missing Read Card warning");
      CHECK(box->defaultButton() == box->button(QMessageBox::Cancel), "Read Card default is not Cancel");
      const QString shots = qEnvironmentVariable("NPQ_UI_SHOTS");
      if (!shots.isEmpty()) box->QWidget::grab().save(shots + "/read-card.png");
      box->reject();
    }
  });
  g_expectAsk = true;
  poll.start(30);
  QAction *read = w.action("Read Card...");
  CHECK(read && read->isVisible(), "Read Card is not offered");
  if (read) read->trigger();
  CHECK(!asked && picked == 1, "asked before reading into empty memory");
  bool ok = false;
  w.readCard41(file.fileName(), &ok);
  CHECK(ok, "cannot seed open HP-41 program");
  if (read) read->trigger();
  CHECK(asked == 1 && picked == 1, "Read Card must ask before replacing an open program");
  g_expectAsk = false;
  poll.stop();
  w.showProgramMemory();
  auto *pm = w.programMemory();
  CHECK(pm->listing().contains("\"P\""), "initial card listing");
  CHECK(file.open(QIODevice::WriteOnly), "cannot create replacement card");
  file.write(QByteArray::fromHex("c000f2005112c0000d"));
  file.close();
  w.readCard41(file.fileName(), &ok);
  CHECK(ok && pm->listing().contains("\"Q\"") && !pm->listing().contains("\"P\""), "stale program after Q");
  QMetaObject::invokeMethod(pm, "showText");
  auto *listing = pm->findChild<QPlainTextEdit *>();
  listing->insertPlainText("UNFINISHED");
  w.readCard41(file.fileName(), &ok);
  CHECK(ok && listing->isVisible() && listing->toPlainText().contains("UNFINISHED") && pm->status().contains("Reload"),
        "Read Card must keep and mark the draft");
}

static void checkBlankCard(const QString &root) {
  npq::MainWindow w(root);
  w.show();
  CHECK(w.openFresh(catalogPath("/65/65.kml")), "no HP-65");
  run(w.face(), 1.0);
  QTemporaryDir dir;
  QFile program(dir.filePath("program.prog"));
  CHECK(program.open(QIODevice::WriteOnly), "cannot create program card");
  program.write("PROG 2\n84\n24\n");
  program.close();
  const QString blank = dir.filePath("blank.prog");
  int asked = 0;
  auto answer = QMessageBox::Cancel;
  QTimer poll;
  QObject::connect(&poll, &QTimer::timeout, [&] {
    auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
    if (!box) return;
    ++asked;
    CHECK(box->defaultButton() == box->button(QMessageBox::Cancel), "Cancel is not the default");
    CHECK(box->text().contains("RUN") && box->text().contains("erase") && box->text().contains("W/PRGM") &&
          box->text().contains("record"), "missing warning: %s", qPrintable(box->text()));
    const QString shots = qEnvironmentVariable("NPQ_UI_SHOTS");
    if (asked == 1 && !shots.isEmpty()) box->QWidget::grab().save(shots + "/blank-card.png");
    if (auto *button = box->button(answer)) button->click(); else box->reject();
  });
  g_expectAsk = true;
  poll.start(30);
  CHECK(w.cardInsertBlank() && w.cardSave(blank) && w.cardInsertBlank(), "read and remove on the power-on program");
  CHECK(w.cardInsert(program.fileName()) && !asked, "read a real program without asking");
  w.showProgramMemory();
  const QString before = w.programMemory()->listing();
  CHECK(!w.cardInsert(blank) && asked == 1 && npq_card_present(w.face()->app()), "Cancel must keep the inserted program card");
  CHECK(w.cardInsertBlank() && asked == 1, "Remove Card must not ask");
  CHECK(!w.cardInsertBlank() && asked == 2 && !npq_card_present(w.face()->app()), "Insert Blank Card must ask before erasing the program");
  answer = QMessageBox::Ok;
  CHECK(w.cardInsertBlank() && asked == 3 && npq_card_present(w.face()->app()), "OK must insert the card");
  CHECK(w.programMemory()->listing() != before, "Insert Blank Card must refresh Program Memory");
  CHECK(w.cardInsert(blank) && asked == 3, "no question once empty");
  g_expectAsk = false;
}

static void checkWand(const QString &root) {
  npq::MainWindow m(root);
  m.show();
  m.openDocument(root + "/41cx-adaptive/41cx.kml");
  run(m.face(), 3);
  ui_startup_key(m.face()->app(), 44);
  QAction *wand = item(m, "82153A Barcode Wand...");
  if (!wand) return;
  CHECK(!wand->isVisible(), "wand without module");
  m.showModules();
  auto *modules = m.modulesWindow();
  if (!modules) { CHECK(false, "no module window"); return; }
  const QString path = root + "/modules/WAND.MOD";
  QString why = modules->load(1, path);
  CHECK(why.isEmpty() && wand->isVisible(), "wand install: %s", qPrintable(why));
  if (!wand->isVisible()) return;
  CHECK(modules->load(3, root + "/modules/MATH.MOD").isEmpty(), "load Math");
  CHECK(modules->load(4, root + "/modules/CARD-RDR.MOD").isEmpty(), "load card reader");
  modules->hide();
  run(m.face(), 3);
  ui_startup_key(m.face()->app(), 44);
  char whyRaw[512] = "";
  wand->trigger();
  QApplication::processEvents();
  auto *window = m.findChild<npq::WandWindow *>();
  CHECK(window && window->isVisible() && window->windowTitle() == "82153A Barcode Wand", "no Wand");
  if (!window) return;
  auto *entry = window->findChild<QLineEdit *>();
  auto *tree = window->findChild<QTreeWidget *>();
  const char *shots = std::getenv("NPQ_UI_SHOTS");
  if (shots) {
    m.resize(440, 760);
    m.move(40, 50);
    QApplication::processEvents();
    window->resize(650, m.height());
    window->move(m.frameGeometry().right() + 15, 50);
    QApplication::processEvents();
  }
  auto picture = [&](const QString &name) {
    if (!shots) return;
    m.face()->refresh();
    m.repaint();
    window->repaint();
    QApplication::processEvents();
    QGuiApplication::sync();
    QRect r = m.frameGeometry().united(window->frameGeometry());
    m.screen()->grabWindow(0, r.x(), r.y(), r.width(), r.height()).save(QString("%1/%2.png").arg(shots, name));
    window->grab().save(QString("%1/%2-window.png").arg(shots, name));
    m.grab().save(QString("%1/%2-face.png").arg(shots, name));
  };
  auto *cat = tree->topLevelItem(0);
  CHECK(cat && cat->text(0) == "My programs" && cat->text(1) == "CAT 1" && cat->childCount() == 1 &&
        cat->child(0)->isDisabled() && cat->child(0)->text(0) == "No programs in memory", "missing empty CAT 1");
  for (QTreeWidgetItemIterator it(tree); *it; ++it)
    CHECK(!(*it)->isExpanded(), "start collapsed");
  picture("qt-wand-closed");
  cat->setExpanded(true);
  picture("qt-wand-empty");
  CHECK(npq_hp41_import_raw(m.face()->app(), wand_programs, sizeof wand_programs, whyRaw, sizeof whyRaw),
        "wand program import: %s", whyRaw);
  window->refresh();
  CHECK(tree->topLevelItem(0)->isExpanded() && tree->topLevelItem(0)->childCount() == 4, "live CAT 1");
  const auto programs = tree->findItems("XEQ \"ANSWER\"", Qt::MatchExactly | Qt::MatchRecursive);
  CHECK(!programs.isEmpty(), "missing XEQ program");
  if (!programs.isEmpty()) {
    tree->setCurrentItem(programs.first());
    emit tree->itemClicked(programs.first(), 0);
    run(m.face(), 2);
  }
  picture("qt-wand");
  CHECK(display(m.face()).trimmed().startsWith("42"), "XEQ gave [%s]", qPrintable(display(m.face())));
  const QRect treeBefore = tree->geometry();
  const auto buttons = window->findChildren<QPushButton *>();
  CHECK(buttons.size() == 3 && !buttons[0]->isVisible() && !buttons[1]->isVisible() &&
        !buttons[2]->isVisible(), "empty Wand field hides scan buttons");
  CHECK(entry->accessibleName() == "Search, or type your own data", "Wand input label");
  if (buttons.size() != 3) return;
  entry->setText("answer");
  QApplication::processEvents();
  CHECK(tree->y() > treeBefore.y() && tree->height() < treeBefore.height(), "empty field gives the tree more space");
  CHECK(buttons[0]->text() == "Number" && !buttons[0]->isEnabled() &&
        buttons[1]->text() == "ALPHA text" && buttons[2]->text() == "Append to ALPHA", "Wand text choices");
  for (auto *b : buttons) CHECK(b->isVisible() && !b->autoDefault(), "typing must not pick a default action");
  picture("qt-wand-search");
  entry->setText("-1.25e3");
  CHECK(buttons[0]->isEnabled(), "valid number disabled");
  press(entry, Qt::Key_Return, "\r", 0);
  run(m.face(), 1);
  CHECK(window->isVisible() && display(m.face()).trimmed().startsWith("42"), "Enter sent an unwanted scan");
  entry->setText("-1.25e");
  CHECK(!buttons[0]->isEnabled(), "unfinished exponent enabled");
  entry->clear();
  QApplication::processEvents();
  CHECK(!buttons[1]->isVisible() && tree->geometry() == treeBefore, "clearing must restore the full height");
  CHECK(tree->currentItem() && tree->currentItem()->text(0) == "XEQ \"ANSWER\"", "lost the selected program");
  auto characters = [tree] { return tree->findItems("Characters", Qt::MatchExactly).value(0); };
  auto *chars = characters();
  if (!chars) { CHECK(false, "missing Characters"); return; }
  chars->setExpanded(true);
  tree->setCurrentItem(chars->child(40));
  tree->scrollToItem(tree->currentItem(), QAbstractItemView::PositionAtCenter);
  QApplication::processEvents();
  const int scroll = tree->verticalScrollBar()->value();
  entry->setText("character");
  QApplication::processEvents();
  CHECK(tree->verticalScrollBar()->value() == 0, "start a search at the top");
  tree->verticalScrollBar()->setValue(25);
  CHECK(tree->verticalScrollBar()->value() > 0, "scroll through matches");
  entry->setText("CHARACTER");
  QApplication::processEvents();
  CHECK(tree->verticalScrollBar()->value() == 0, "edited search starts at the top");
  entry->clear();
  QApplication::processEvents();
  CHECK(scroll > 0 && tree->verticalScrollBar()->value() == scroll &&
        characters() && tree->currentItem() == characters()->child(40), "clearing must restore scroll and selected character");
  entry->setText("physical constants");
  const auto constants = tree->findItems("Avogadro constant", Qt::MatchExactly | Qt::MatchRecursive);
  CHECK(constants.size() == 1, "missing Avogadro constant");
  if (!constants.isEmpty()) {
    auto *row = constants.first();
    QApplication::processEvents();
    int top = tree->y();
    CHECK(row->text(1) == "6.02214076E23 mol⁻¹" || row->text(1) == "6.02214076E23 mol^-1",
          "wrong Avogadro value");
    tree->setCurrentItem(row);
    emit tree->itemClicked(row, 0);
    run(m.face(), 1);
    CHECK(tree->y() == top && tree->currentItem() == row, "scan moved the selected constant");
    CHECK(display(m.face()).trimmed().startsWith("6.022"), "constant gave [%s]", qPrintable(display(m.face())));
    picture("qt-wand-constants");
  }
  entry->setText("Y");
  CHECK(tree->findItems("Numbers and keys", Qt::MatchExactly).isEmpty() &&
        !tree->findItems("Y", Qt::MatchExactly | Qt::MatchRecursive).isEmpty(), "Y matches visible rows");
  picture("qt-wand-y");
  entry->setText("Character 00");
  CHECK(tree->findItems("Character 002  LCD star", Qt::MatchExactly | Qt::MatchRecursive, 1).size() == 1,
        "character LCD note");
  picture("qt-wand-characters");
  entry->setText("wndd");
  CHECK(tree->findItems("WNDDTA", Qt::MatchExactly | Qt::MatchRecursive).size() == 1, "missing live WNDDTA");
  entry->setText("7");
  ui_startup_key(m.face()->app(), 44);
  const auto rows = tree->findItems("7", Qt::MatchExactly | Qt::MatchRecursive);
  CHECK(!rows.isEmpty(), "missing 7");
  if (!rows.isEmpty()) emit tree->itemClicked(rows.first(), 0);
  run(m.face(), 1);
  CHECK(display(m.face()).trimmed().startsWith('7'), "scan 7 gave [%s]", qPrintable(display(m.face())));
  auto feedback = [window](const QString &text) {
    for (auto *label : window->findChildren<QLabel *>())
      if (label->isVisible() && label->text() == text) return true;
    return false;
  };
  QApplication::processEvents();
  const QRect scanned = tree->geometry();
  const int bottom = window->rect().bottom() - scanned.bottom();
  CHECK(bottom == window->layout()->contentsMargins().bottom(), "Wand footer leaves %d pixels", bottom);
  CHECK(feedback("Scanned 7"), "scan not announced");
  const int top = tree->verticalScrollBar()->value();
  for (int i = 0; i < 90 && feedback("Scanned 7"); ++i) wait(50);
  CHECK(!feedback("Scanned 7") && tree->geometry() == scanned && tree->verticalScrollBar()->value() == top,
        "feedback must clear in place");
  entry->setText("123456789012345");
  buttons[1]->click();
  CHECK(feedback("Enter 1 to 14 HP-41 characters."), "missing Wand error");
  entry->setText("7");
  CHECK(!feedback("Enter 1 to 14 HP-41 characters."), "editing clears an error");
  const auto geometry = window->geometry();
  why = modules->move(1, 2);
  CHECK(why.isEmpty() && window->isVisible() && window->geometry() == geometry && entry->text() == "7",
        "wand did not follow module: %s", qPrintable(why));
  window->close();
  wand->trigger();
  CHECK(entry->text() == "7" && tree->topLevelItemCount() && !tree->topLevelItem(0)->isExpanded(),
        "reopen with draft and collapsed results");
  entry->setText("6.02214076E+23");
  why = modules->remove(2);
  CHECK(why.isEmpty() && !window->isVisible() && !wand->isVisible(), "unplug: %s", qPrintable(why));
  QTemporaryDir folder;
  const QString bare = folder.filePath("bare.nst"), cv = folder.filePath("cv.nst");
  CHECK(npq_state_save(m.face()->app(), qPrintable(bare)), "save CX without Wand");
  {
    npq::MainWindow other(root);
    CHECK(other.openFresh(catalogPath("/41cv/41cv.kml")), "open CV");
    other.showModules();
    CHECK(other.modulesWindow()->load(1, path).isEmpty() && npq_state_save(other.face()->app(), qPrintable(cv)),
          "save CV with Wand");
  }
  modules->load(1, path);
  CHECK(wand->isVisible() && !window->isVisible(), "reinstall reopened the window");
  wand->trigger();
  CHECK(entry->text() == "6.02214076E+23", "unscanned number lost");
  const bool autosave = m.option(NPQ_OPT_AUTOSAVE);
  m.setOption(NPQ_OPT_AUTOSAVE, true);
  const QRect before = window->geometry();
  CHECK(m.openDocument(cv) && window->isVisible() && window->geometry() == before && entry->text() == "6.02214076E+23",
        "Wand must stay open across CX to CV restore");
  CHECK(m.openDocument(bare) && !window->isVisible(), "Wand must close after restore without module");
  m.setOption(NPQ_OPT_AUTOSAVE, autosave);
}

static void checkModuleDraft(const QString &root) {
  npq::MainWindow w(root);
  w.show();
  CHECK(w.openFresh(catalogPath("/41cx-adaptive/41cx.kml")), "open HP-41CX for module load");
  run(w.face(), 1);
  w.showMemoryTool(3);
  w.showProgramMemory();
  QLineEdit *alpha = nullptr;
  for (auto *field : w.memoryTool(3)->findChildren<QLineEdit *>())
    if (field->maxLength() == 24) alpha = field;
  if (!alpha) { CHECK(false, "missing ALPHA field"); return; }
  alpha->insert("BENCH NOTES");
  QMetaObject::invokeMethod(w.programMemory(), "showText");
  auto *listing = w.programMemory()->findChild<QPlainTextEdit *>();
  listing->insertPlainText("UNFINISHED");
  w.showDebugger(false);
  QComboBox *chips = nullptr;
  for (auto *box : w.debugger(false)->findChildren<QComboBox *>())
    if (box->findText("CPU") >= 0) chips = box;
  if (!chips) { CHECK(false, "missing chip list"); return; }
  chips->setCurrentText("LCD");
  w.showModules();
  const QString why = w.modulesWindow()->load(1, root + "/modules/82143a.mod");
  CHECK(why.isEmpty(), "cannot load printer into port 1: %s", qPrintable(why));
  wait(500);
  CHECK(alpha->text() == "BENCH NOTES" && alpha->isModified(), "module refresh erased ALPHA");
  CHECK(listing->isVisible() && listing->toPlainText().contains("UNFINISHED"), "module refresh erased Program Memory");
  CHECK(chips->findText("Printer") >= 0, "printer missing after a rebuild");
  CHECK(chips->currentText() == "LCD", "module refresh lost the selected chip");
  chips->setCurrentText("Printer");
  CHECK(w.modulesWindow()->remove(1).isEmpty() && chips->findText("Printer") < 0 && chips->currentIndex() == 0,
        "removed printer still selected");
  // Startup uses the same in-place install as an import with memory outside the ports.
  const auto sim = npq_debug_sim_id(w.face()->app());
  CHECK(w.loadStartup({"82143a.mod"}, {}), "cannot plug in printer in place");
  w.debugger(false)->refresh();
  CHECK(sim == npq_debug_sim_id(w.face()->app()), "the simulator changed");
  CHECK(chips->findText("Printer") >= 0, "printer missing after an in-place install");
}

static void checkBoardDraft(const QString &root) {
  npq::MainWindow w(root);
  w.show();
  CHECK(w.openFresh(catalogPath("/25c-adaptive/25c.kml")), "open the HP-25C");
  w.chooseFirmware("25c-lp", false);
  wait(300);
  w.showProgramMemory();
  auto *pm = w.programMemory();
  if (!pm) { CHECK(false, "missing Program Memory on HP-25C LP"); return; }
  QMetaObject::invokeMethod(pm, "showText");
  auto *text = pm->findChild<QPlainTextEdit *>();
  text->insertPlainText("UNFINISHED");
  CHECK(npq_lp_switch_for_test(w.face()->app(), "HP-27E LP", false), "cannot switch to the HP-27E");
  wait(600);
  CHECK(text->isVisible() && text->toPlainText().contains("UNFINISHED") &&
        (text->isReadOnly() || !text->isEnabled()) && pm->windowTitle().contains("HP-25"),
        "HP-25C draft must stay visible and read only after the board switches to HP-27E");
}

static void checkStorageDraft(const QString &root) {
  npq::MainWindow w(root);
  w.show();
  CHECK(w.openFresh(catalogPath("/15c-adaptive/15c.kml")), "open the HP-15C");
  w.showStack();
  auto *stack = w.stackWindow();
  stack->setEditMode(true);
  stack->applyReport("S\tX\t0\nR\tR0\t1\nR\tR1\t2\n", "111");
  auto *tree = stack->findChild<QTreeWidget *>();
  QLineEdit *value = nullptr;
  for (auto *field : stack->findChildren<QLineEdit *>())
    if (field->placeholderText().contains("Select a register")) value = field;
  if (!tree || !value) { CHECK(false, "missing register editor"); return; }
  tree->setCurrentItem(tree->topLevelItem(0));
  value->selectAll();
  value->insert("123");
  stack->applyReport("S\tX\t0\nR\tR0\t1\nR\tR1\t4\n", "111");
  CHECK(stack->registerValue("R1") == "4" && tree->currentItem() == tree->topLevelItem(0) &&
        value->text() == "123", "storage refresh changed the draft or its target");
  stack->setEditMode(false);
}

static void checkToolDrafts(const QString &root, bool closed = false) {
  npq::MainWindow w(root);
  w.show();
  CHECK(w.openFresh(catalogPath("/41cx-adaptive/41cx.kml")), "open the HP-41CX");
  run(w.face(), 1);
  QTemporaryDir folder;
  const QString path = folder.filePath("drafts.nst");
  CHECK(npq_state_save(w.face()->app(), path.toUtf8().constData()), "save HP-41 state");
  w.showMemoryTool(3);
  QLineEdit *alpha = nullptr;
  for (auto *field : w.memoryTool(3)->findChildren<QLineEdit *>())
    if (field->maxLength() == 24) alpha = field;
  CHECK(alpha, "ALPHA field not found");
  if (!alpha) return;
  alpha->insert("BENCH NOTES");
  w.showProgramMemory();
  QMetaObject::invokeMethod(w.programMemory(), "showText");
  auto *text = w.programMemory()->findChild<QPlainTextEdit *>();
  text->insertPlainText("UNFINISHED");
  w.showStack();
  auto *stack = w.stackWindow()->findChild<QLineEdit *>();
  if (!stack) { CHECK(false, "no stack fields"); return; }
  stack->setText("123");
  QMetaObject::invokeMethod(stack, "textEdited", Q_ARG(QString, QString("123")));
  w.showDebugger(false);
  auto *ram = w.debugger(false)->findChild<QLineEdit *>("ramEdit");
  auto *address = w.debugger(false)->findChild<QLineEdit *>("ramAddress");
  address->insert("002A");
  auto *step = w.debugger(false)->stepMultipleDialog()->findChild<QSpinBox *>("stepCount");
  step->setValue(22);
  auto *trace = w.debugger(false)->instructionTrace()->findChild<QLineEdit *>("traceFrom");
  trace->selectAll();
  trace->insert("0042");
  ram->insert("42");
  auto *bp = w.debugger(false)->manageBreakpoints()->findChild<QLineEdit *>("bpAddress");
  bp->selectAll();
  bp->insert("0042");
  w.memoryTool(3)->findChild<QCheckBox *>()->click();
  for (auto *field : w.memoryTool(3)->findChildren<QLineEdit *>())
    if (field->placeholderText().contains("14 hexadecimal")) field->insert("1");
  if (closed) {
    auto closeTools = [&] {
      w.programMemory()->close();
      w.stackWindow()->close();
      w.memoryTool(3)->close();
      w.debugger(false)->close();
    };
    closeTools();
    w.showProgramMemory();
    w.showStack();
    w.showMemoryTool(3);
    w.showDebugger(false);
    CHECK(text->toPlainText().contains("UNFINISHED") && stack->text() == "123" && alpha->text() == "BENCH NOTES" &&
          address->text() == "002A" && ram->text() == "42", "closing and reopening a tool lost its draft");
    closeTools();
  }
  const QStringList names = {"Program Memory", "Memory Editor ALPHA", "Memory Editor RAM", "Memory Editor flags",
                             "Stack and Registers", "Internal Debugger"};
  for (const bool accept : {false, true}) {
    int asked = 0;
    g_expectAsk = true;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, [&] {
      auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
      if (!box) return;
      ++asked;
      CHECK(!box->text().contains("Step Multiple") && !box->text().contains("trace") && !box->text().contains("Breakpoints"),
            "navigation was counted as a draft");
      for (const QString &name : names)
        CHECK(box->text().contains(name), "question omitted %s: %s", qPrintable(name), qPrintable(box->text()));
      box->button(accept ? QMessageBox::Yes : QMessageBox::No)->click();
    });
    poll.start(10);
    CHECK(w.openDocument(path) == accept, "Open State ignored answer");
    poll.stop();
    g_expectAsk = false;
    CHECK(asked == 1, "%d questions about %s tools", asked, closed ? "hidden" : "open");
    if (!asked && closed) return;  // an unguarded replacement can destroy the original fields
    if (accept && closed) {
      CHECK(!w.programMemory()->hasEdits() && !w.stackWindow()->hasEdits() && !w.debugger(false)->hasEdits(),
            "confirmed restore did not release hidden drafts");
    }
    if (!accept) CHECK(address->text() == "002A" && step->value() == 22 && trace->text() == "0042" &&
                       stack->text() == "123" && ram->text() == "42" && bp->text() == "0042",
                       "Cancel must keep stack and debugger drafts");
    CHECK((alpha->text() == "BENCH NOTES") == !accept && text->toPlainText().contains("UNFINISHED") == !accept,
          "Cancel must keep both drafts, and approval must release both");
  }
}

static void checkToolWindows(const QString &root) {
  npq::MainWindow w(root);
  w.show();
  QRect before;
  QDialog *bp = nullptr;
  int index = 0;
  for (const QString id : {"15c", "41cx", "35", "12c"}) {
    CHECK(w.openFresh(catalogPath(qPrintable("/" + id + "-adaptive/" + id + ".kml"))), "open %s", qPrintable(id));
    if (!index) {
      w.showProgramMemory();
      w.showDebugger(true);
      w.showDebugger(false);
      bp = w.debugger(false)->manageBreakpoints();
      bp->findChild<QLineEdit *>("bpAddress")->setText("0042");
      bp->findChild<QPushButton *>("bpSet")->click();
      CHECK(npq_bp_count(w.face()->app()) == 1, "test breakpoint not set");
      w.showStack();
      w.programMemory()->setGeometry(40, 50, 810, 530);
      before = w.programMemory()->geometry();
    }
    if (index) {
      CHECK(bp->isVisible() && bp->findChild<QListWidget *>("bpList")->count() == npq_bp_count(w.face()->app()),
            "breakpoints from a different calculator");
      CHECK(bp->findChild<QLineEdit *>("bpAddress")->text() == "0000", "breakpoint address leaked");
    }
    CHECK(w.programMemory()->isVisible() == (index < 2), "%s Program Memory visibility", qPrintable(id));
    CHECK(w.debugger(true)->isVisible() == (index < 2), "%s Program Debugger visibility", qPrintable(id));
    CHECK(w.stackWindow()->isVisible(), "%s Stack and Registers closed", qPrintable(id));
    if (index < 2) CHECK(w.programMemory()->geometry() == before, "Program Memory moved");
    if (const char *shots = std::getenv("NPQ_UI_SHOTS")) {
      const QString prefix = QString("%1/%2-").arg(shots, id);
      w.grab().save(prefix + "face.png");
      if (w.programMemory()->isVisible()) w.programMemory()->grab().save(prefix + "memory.png");
      if (w.debugger(true)->isVisible()) w.debugger(true)->grab().save(prefix + "debug.png");
      w.stackWindow()->grab().save(prefix + "stack.png");
    }
    ++index;
  }
}

// An open Program Memory window follows the program that replaces its own: from the Program Library, a restored state or a card.
static void checkProgramMemoryFollows(const QString &root) {
  const QString p25 = catalogPath("/25/25.kml"), p35 = catalogPath("/35/35.kml"), p67 = catalogPath("/67/67.kml");
  CHECK(!p25.isEmpty() && !p35.isEmpty() && !p67.isEmpty(), "the HP-25, HP-35 and HP-67 faces are needed");
  if (p25.isEmpty() || p35.isEmpty() || p67.isEmpty()) return;
  const auto live = [](npq::MainWindow &m) {
    QStringList codes;
    npq_pm *p = npq_pm_create();
    if (npq_pm_open(p, m.face()->app(), 0)) for (int i = 0; i < npq_pm_rows(p); i++) codes << QString::fromUtf8(npq_pm_row_codes(p, i));
    npq_pm_destroy(p);
    return codes;
  };
  const auto shown = [](npq::MainWindow &m) {
    QStringList codes;
    if (auto *list = m.programMemory()->findChild<QTreeWidget *>())
      for (int i = 0; i < list->topLevelItemCount(); i++) codes << list->topLevelItem(i)->text(1);
    return codes;
  };
  const auto look = [](npq::MainWindow &m, const char *name) {
    QApplication::processEvents();
    if (const char *shots = std::getenv("NPQ_UI_SHOTS")) m.programMemory()->grab().save(QString("%1/%2").arg(shots, name));   // to look at
  };
  QTemporaryDir folder;
  {
    npq::MainWindow m(root);
    m.show();
    m.openDocument(p25);
    run(m.face(), 0.5);
    const QStringList empty = live(m);
    const QString state = folder.filePath("empty.nst");
    CHECK(!empty.isEmpty() && npq_state_save(m.face()->app(), state.toUtf8().constData()), "the state without a program was not saved");
    m.showProgramMemory();
    m.showProgramLibrary();
    npq::ProgramLibraryWindow *pl = m.programLibrary();
    if (!pl || !pl->hasLibrary()) std::printf("note: no programs/library.xml beside the faces; Program Memory after a load was not exercised\n");
    else {
      int picked = -1;
      for (int r = 0; r < pl->rowCount() && picked < 0; r++) if (pl->selectRow(r) && pl->planKind() == 1 /* NPQ_PROGRAM_CLEAR */) picked = r;
      CHECK(picked >= 0, "no program for the HP-25 can be keyed in");
      const QString message = pl->loadSelected(1);
      const QStringList loaded = live(m);
      CHECK(loaded != empty, "no program was loaded: %s", qPrintable(message));
      CHECK(shown(m) == loaded, "Program Memory shows the old program after a Program Library load");
      look(m, "program-memory-library.png");
      CHECK(m.programMemory()->apply() && live(m) == loaded, "Apply put the old program back after a Program Library load");
      CHECK(m.programMemory()->removeRow(0), "no step to remove");
      const QStringList edited = shown(m);
      answerWhenAsked(QMessageBox::No, nullptr);
      CHECK(!m.openDocument(state) && shown(m) == edited && live(m) == loaded, "Cancel lost an unapplied edit");
      answerWhenAsked(QMessageBox::Yes, nullptr);
      CHECK(m.openDocument(state) && live(m) == empty, "Open State did not bring the state's program memory back");
      g_expectAsk = false;
      CHECK(shown(m) == empty, "Program Memory shows the old program after Open State");
      CHECK(m.programMemory()->status().contains("unapplied edits were discarded"), "the discarded edits are not named: %s", qPrintable(m.programMemory()->status()));
      look(m, "program-memory-state.png");
      // The state of another calculator than the one shown opens that calculator, then restores it.
      const QString program = folder.filePath("program.nst");
      pl->loadSelected(1);
      CHECK(npq_state_save(m.face()->app(), program.toUtf8().constData()), "the state with a program was not saved");
      const QString p15 = catalogPath("/15c/15c.kml");
      m.openDocument(p15);
      m.showProgramMemory();
      CHECK(m.openDocument(program) && live(m) == loaded, "the HP-25's state did not open with its program");
      CHECK(m.programMemory()->isVisible() && shown(m) == loaded, "Program Memory does not show the program of the state that opened its calculator");
      CHECK(!m.programMemory()->status().contains("discarded"), "edits are said to be discarded where there were none");
    }
  }
  const QString card = NP_SOURCE_DIR "/pacs/cards-hp67-97-business/BD-03A.xml";
  CHECK(QFileInfo::exists(card), "the card %s is needed", qPrintable(card));
  if (!QFileInfo::exists(card)) return;
  const QString data = folder.filePath("data-card.xml");
  {   // the same track marked as data: it leaves the program alone
    QFile in(card), out(data);
    CHECK(in.open(QIODevice::ReadOnly) && out.open(QIODevice::WriteOnly), "the data card was not written");
    QByteArray text = in.readAll();
    text.replace(text.indexOf("<word>3"), 7, "<word>1");
    out.write(text);
  }
  npq::MainWindow m(root);
  m.show();
  m.openDocument(p67);
  run(m.face(), 0.5);
  m.showProgramMemory();
  const QStringList empty = live(m);
  const auto through = [&](const QString &path) {
    CHECK(m.cardInsert(path), "the card was not taken");
    QElapsedTimer t;
    for (t.start(); t.elapsed() < 6000 && !npq_save_ready(m.face()->app());) { run(m.face(), 0.1); QApplication::processEvents(); }
    CHECK(npq_save_ready(m.face()->app()), "the card did not leave the reader");
    for (t.start(); t.elapsed() < 800;) { QApplication::processEvents(); QThread::msleep(5); }
  };
  CHECK(m.programMemory()->removeRow(0), "no step to remove");
  const QStringList draft = shown(m);
  through(card);
  const QStringList read = live(m);
  CHECK(!read.isEmpty() && read != empty, "the card brought no program");
  CHECK(shown(m) == draft && m.programMemory()->hasEdits(), "a program card discarded the draft");
  CHECK(m.programMemory()->status().contains("Reload"), "no warning about changed memory: %s", qPrintable(m.programMemory()->status()));
  QPushButton *apply = nullptr, *reload = nullptr;
  for (auto *button : m.programMemory()->findChildren<QPushButton *>()) {
    if (button->text() == "&Apply") apply = button;
    if (button->text() == "&Reload") reload = button;
  }
  CHECK(apply && !apply->isEnabled() && reload && reload->isEnabled(), "only Reload can replace the draft");
  m.programMemory()->apply();
  CHECK(live(m) == read && shown(m) == draft, "Apply overwrote a program after a card read");
  look(m, "program-memory-card.png");
  if (reload) reload->click();
  CHECK(shown(m) == read && !m.programMemory()->hasEdits(), "Reload did not read the card's program");
  CHECK(m.programMemory()->removeRow(0), "no step to remove");
  const int edited = m.programMemory()->rowCount();
  through(data);
  CHECK(m.programMemory()->rowCount() == edited && m.programMemory()->undo() && shown(m) == read, "a data card discarded the unapplied edits");
  // The HP-65 reads its cards without the CRC reader of the others.
  const QString p65 = catalogPath("/65/65.kml"), card65 = NP_SOURCE_DIR "/pacs/cards-hp65-aviation/AV1-01A.prog";
  CHECK(!p65.isEmpty() && QFileInfo::exists(card65), "the HP-65 face and the card %s are needed", qPrintable(card65));
  if (p65.isEmpty() || !QFileInfo::exists(card65)) return;
  m.openDocument(p65);
  run(m.face(), 0.5);
  m.showProgramMemory();
  const QStringList none = live(m);
  through(card65);
  CHECK(live(m) != none, "the HP-65 card brought no program");
  CHECK(shown(m) == live(m), "Program Memory shows the old program after an HP-65 card was read");
}

static void checkWindowItems(const QString &root, const QString &fifteen, const QString &adaptive, const QString &thirty5) {
  QSettings &settings = npq::settings();
  QElapsedTimer t;
  const auto settle = [&](int ms) { t.restart(); while (t.elapsed() < ms) { QApplication::processEvents(); QThread::msleep(5); } };
  {   // The Card Library's search label has no stray ampersand.
    npq::MainWindow w(root);
    w.show();
    w.openDocument(fifteen);
    w.showCardLibrary();
    if (w.cardLibrary())
      for (QLabel *label : w.cardLibrary()->findChildren<QLabel *>())
        CHECK(!label->text().contains('&'), "a label of the Card Library reads '%s'", qPrintable(label->text()));
  }
  {   // Rotate Orientation is offered only for a face that turns (two orientations, or a bitmap skin with a paired one).
    npq::MainWindow w(root);
    w.show();
    QString turning, fixed;
    for (size_t i = 0, n = npq_catalog_count(); i < n && (turning.isEmpty() || fixed.isEmpty()); i++) {
      const QString path = QString::fromUtf8(npq_catalog_item(i)->path);
      w.openDocument(path);
      settle(30);
      const bool can = npq_has_two_orientations(w.face()->app());
      if (can) CHECK(w.rotateVisible(), "Rotate Orientation is hidden for %s, whose face has two orientations", qPrintable(path));
      if (w.rotateVisible() && turning.isEmpty()) turning = path;
      if (!w.rotateVisible() && fixed.isEmpty()) fixed = path;
    }
    CHECK(!turning.isEmpty(), "no face offers Rotate Orientation");
    CHECK(!fixed.isEmpty(), "every face offers Rotate Orientation, even those that cannot turn");
    if (!turning.isEmpty() && !fixed.isEmpty()) {   // and it follows the calculator that is open
      w.openDocument(turning);
      settle(30);
      CHECK(w.rotateVisible(), "Rotate Orientation is hidden again for %s", qPrintable(turning));
      w.openDocument(fixed);
      settle(30);
      CHECK(!w.rotateVisible(), "Rotate Orientation stayed offered after going to %s", qPrintable(fixed));
    }
  }
  {   // A variant keeps the zoom the calculator was left at (not 1x).
    settings.remove("zoom/15c");
    npq::MainWindow w(root);
    w.show();
    w.openDocument(fifteen);
    settle(100);
    w.zoomTo(0.5);
    QString other;
    for (size_t i = 0, n = npq_catalog_count(); i < n && other.isEmpty(); i++) {
      const QString path = QString::fromUtf8(npq_catalog_item(i)->path);
      if (path != fifteen && path.contains("/15c") && path.endsWith("/15c.kml") && !path.contains("-landscape")) other = path;
    }
    CHECK(!other.isEmpty(), "no other 15C skin to choose");
    if (!other.isEmpty()) {
      w.chooseSkinForTest(other);
      settle(100);
      CHECK(std::fabs(w.zoom() - 0.5) < 1e-6, "choosing another variant left the zoom at %g, not the 0.5 the calculator was left at", w.zoom());
    }
    settings.remove("zoom/15c");
    if (!other.isEmpty()) {
      w.zoomTo(0.5);
      settings.remove("zoom/15c");   // nothing saved: a new variant opens at the default size
      w.chooseSkinForTest(fifteen);
      settle(100);
      CHECK(std::fabs(w.zoom() - w.defaultZoom()) < 1e-6, "a variant with no saved zoom opened at %g, not the default size %g", w.zoom(), w.defaultZoom());
    }
  }
  {   // The zoom list shows a size between its steps, checked, at its place.
    npq::MainWindow w(root);
    w.show();
    w.openDocument(fifteen);
    settle(100);
    w.face()->setZoom(1.37);
    QList<bool> fits;
    int checked = -1;
    QStringList labels = w.zoomMenuLabels(&fits, &checked);
    CHECK(checked >= 0 && checked < labels.size() && labels[checked] == "1.37x", "the zoom list does not show the 1.37x the window is at: %s", qPrintable(labels.join(' ')));
    CHECK(checked > 0 && labels[checked - 1] == "1x" && checked + 1 < labels.size() && labels[checked + 1] == "1.5x", "1.37x is not listed between 1x and 1.5x: %s", qPrintable(labels.join(' ')));
    w.face()->setZoom(1.5);
    labels = w.zoomMenuLabels(&fits, &checked);
    CHECK(checked >= 0 && labels[checked] == "1.5x" && labels.count("1.5x") == 1, "a standard size is listed once and checked: %s", qPrintable(labels.join(' ')));
  }
  {   // View > Back Label and View > Overlay.
    npq::MainWindow w(root);
    w.show();
    w.openDocument(fifteen);
    settle(100);
    QAction *back = w.action("Back Label");
    CHECK(back && back->isEnabled(), "Back Label is not offered for the HP-15C");
    w.showBackLabel();
    npq::BackLabelWindow *label = w.backLabelWindow();
    CHECK(label && label->isVisible() && label->width() > 100, "the back label window did not open");
    if (label) {
      QApplication::processEvents();
      CHECK(label->labelSize().width() > 100 && label->inkPixels() > 500, "the back label is blank (%dx%d, %d dots)", label->labelSize().width(), label->labelSize().height(), label->inkPixels());
      const QSize before = label->labelSize();
      label->resize(label->width() * 3 / 2, label->height() * 3 / 2);
      QApplication::processEvents();
      CHECK(label->labelSize().width() > before.width() * 1.2, "the back label did not redraw at the new size (%d -> %d)", before.width(), label->labelSize().width());
      // On a screen with a scale of 2 the label is drawn with twice the dots each way, not stretched from the size in logical pixels.
      label->setRatioForTest(1.0);
      const QSize one = label->labelSize();
      label->setRatioForTest(2.0);
      CHECK(label->labelSize().width() > one.width() * 1.8 && label->labelSize().height() > one.height() * 1.8,
            "on a screen of scale 2 the back label is drawn %dx%d, as at scale 1 (%dx%d)", label->labelSize().width(), label->labelSize().height(), one.width(), one.height());
      label->setRatioForTest(0);
      CHECK(back->isChecked(), "Back Label is not ticked while its window is open");
      w.showBackLabel();
      QApplication::processEvents();
      CHECK(!label->isVisible(), "Back Label did not close the window");
      CHECK(!back->isChecked(), "Back Label is still ticked after the menu closed its window");
      // Closed by the window itself (its close button): the tick must follow.
      w.showBackLabel();
      QApplication::processEvents();
      CHECK(label->isVisible() && back->isChecked(), "Back Label did not reopen ticked");
      label->close();
      QApplication::processEvents();
      CHECK(!label->isVisible() && !back->isChecked(), "Back Label is still ticked after its window was closed (%d)", back->isChecked());
    }
    // View > Overlay: shown for a calculator with overlays, with Default, library entries and Browse...; a choice sticks.
    QMenu *overlay = w.overlayMenu();
    CHECK(overlay && overlay->menuAction()->isVisible(), "View > Overlay is not offered for the HP-15C (%s)", qPrintable(w.overlayError()));
    if (overlay) {
      emit overlay->aboutToShow();
      QStringList names;
      for (QAction *a : overlay->actions()) names << a->text();
      CHECK(names.contains("&Default") && names.contains("&Browse..."), "the Overlay menu lacks Default or Browse...: %s", qPrintable(names.join("|")));
      CHECK(overlay->actions().size() >= 5, "the Overlay menu lists only %d entries", int(overlay->actions().size()));
      int pick = -1;
      for (size_t i = 0; i < npq_overlay_count() && pick < 0; i++) if (npq_overlay_fits(w.face()->app(), i)) pick = int(i);
      CHECK(pick >= 0, "no overlay fits the HP-15C");
      if (pick >= 0) {
        CHECK(w.chooseOverlay(pick).isEmpty() && npq_overlay_choice(w.face()->app()) == pick, "the overlay %d was not chosen", pick);
        emit overlay->aboutToShow();
        int ticked = 0;
        for (QAction *a : overlay->actions()) ticked += a->isChecked();
        CHECK(ticked == 1, "%d entries ticked in the Overlay menu", ticked);
        CHECK(w.chooseOverlay(-1).isEmpty() && npq_overlay_choice(w.face()->app()) == -1, "Default did not restore the faceplate");
      }
    }
    // The window follows another calculator, and a calculator with no back label closes it.
    w.showBackLabel();
    if (label && label->isVisible()) {
      w.openDocument(thirty5);
      settle(100);
      CHECK(!label->isVisible() || npq_back_available(w.face()->app()), "the back label stayed open for a calculator without one");
      label->close();
    }
  }
  {   // Settings the core holds: the computer's clock, the keyboard map, the disassembler's mnemonics, the paper's ink.
    npq::MainWindow w(root);
    w.show();
    w.openDocument(fifteen);
    settle(100);
    const bool clock = npq_host_clock();
    w.setHostClock(!clock);
    CHECK(npq_host_clock() == !clock && settings.value("settings/hostClock").toBool() == !clock, "Clock from the computer did not take (%d)", npq_host_clock());
    w.setHostClock(clock);
    const bool alpha = npq_keymap_alphabetic();
    w.setKeyboardAlphabetic(!alpha);
    CHECK(npq_keymap_alphabetic() == !alpha && settings.value("settings/alphaKeys").toBool() == !alpha, "the keyboard map did not change");
    w.setKeyboardAlphabetic(alpha);
    CHECK(npq_dialect_count() >= 4, "the disassembler lists %d styles", npq_dialect_count());
    for (int i = 0; i < npq_dialect_count(); i++) CHECK(*npq_dialect_description(i), "dialect %d has no description", i);
    const int dialect = npq_dialect_get();
    for (int i = 0; i < npq_dialect_count(); i++)
      if (npq_dialect_supported(w.face()->app(), i)) {
        w.setDialect(i);
        CHECK(npq_dialect_get() == i && settings.value("settings/dialect").toInt() == i, "dialect %d did not take", i);
      }
    w.setDialect(dialect);
    CHECK(!npq::MainWindow::bluePrint(), "blue print is on by default");
    w.setBluePrint(true);
    CHECK(npq::MainWindow::bluePrint(), "blue print did not take");
    w.setBluePrint(false);
    // They survive: a new window starts with the stored choices.
    settings.setValue("settings/hostClock", !clock);
    settings.setValue("settings/alphaKeys", !alpha);
    npq::MainWindow again(root);
    CHECK(npq_host_clock() == !clock && npq_keymap_alphabetic() == !alpha, "a new window did not start with the stored settings");
    settings.setValue("settings/hostClock", clock);
    settings.setValue("settings/alphaKeys", alpha);
    npq_set_host_clock(clock);
    npq_set_keymap_scheme(nullptr, alpha);
  }
  {   // Hiding and showing the menu bar changes the window, not the face.
    settings.setValue("options/" + QString::number(NPQ_OPT_MENU), true);
    npq::MainWindow w(root);
    w.show();
    w.openDocument(adaptive);
    settle(300);
    const QSize face = w.face()->size(), window = w.size();
    w.setOptionForTest(NPQ_OPT_MENU, false);
    settle(300);
    CHECK(std::abs(w.face()->width() - face.width()) <= 2 && std::abs(w.face()->height() - face.height()) <= 2,
          "hiding the menu bar changed the face from %dx%d to %dx%d", face.width(), face.height(), w.face()->width(), w.face()->height());
    CHECK(w.height() < window.height(), "hiding the menu bar did not make the window shorter (%d, was %d)", w.height(), window.height());
    w.setOptionForTest(NPQ_OPT_MENU, true);
    settle(300);
    CHECK(std::abs(w.face()->width() - face.width()) <= 2 && std::abs(w.face()->height() - face.height()) <= 2,
          "showing the menu bar again changed the face from %dx%d to %dx%d", face.width(), face.height(), w.face()->width(), w.face()->height());
  }
  {   // Maximized with Keep Proportions on: the face keeps its proportions (a margin, not a stretch).
    settings.setValue("proportions", true);
    for (const QString &path : {adaptive, thirty5}) {
      npq::MainWindow w(root);
      w.showMaximized();
      w.openDocument(path);
      settle(500);
      if (!w.isMaximized()) { std::printf("note: this platform did not maximize the window; Keep Proportions while maximized was not exercised\n"); continue; }
      const QSize design = w.face()->designSize();
      const QRect box = w.face()->faceRect();
      CHECK(!design.isEmpty() && std::abs(double(box.width()) / box.height() - double(design.width()) / design.height()) < 0.03,
            "maximized with Keep Proportions on, the face is %dx%d, not in its proportions %dx%d (%s)", box.width(), box.height(), design.width(), design.height(), qPrintable(path));
    }
    settings.setValue("proportions", false);
  }
}

int main(int argc, char **argv) {
  if (argc == 2 && QString(argv[1]) == "--settings") {   // checkSettingsFile's other process
    const QString notice = npq::settingsNotice();
    QSettings &s = npq::settings();
    if (!notice.isEmpty()) std::printf("NOTICE %s\n", qPrintable(notice));
    s.setValue("test/starts", s.value("test/starts", 0).toInt() + 1);
    std::printf("start %d", s.value("test/starts").toInt());
    if (s.contains("test/switch"))
      std::printf(", read %s %s %s %s %s", qPrintable(s.value("test/switch").toString()), qPrintable(s.value("test/number").toString()),
                  qPrintable(s.value("test/one").toStringList().join('|')), qPrintable(s.value("test/two").toStringList().join('|')),
                  s.contains("test/none") && s.value("test/none").toStringList().isEmpty() ? "-" : "?");
    std::printf("\n");
    s.setValue("test/switch", true);
    s.setValue("test/number", 0.5);
    s.setValue("test/one", QStringList{"one"});
    s.setValue("test/two", QStringList{"a", "b"});
    s.setValue("test/none", QStringList());
    s.sync();
    return 0;
  }
  QTemporaryDir home;   // the settings and the state file go here, never into the user's own configuration
  qputenv("HOME", home.path().toUtf8());
  qputenv("CFFIXED_USER_HOME", home.path().toUtf8());
  qputenv("XDG_CONFIG_HOME", home.path().toUtf8());
  qputenv("XDG_DATA_HOME", (home.path() + "/data").toUtf8());
  if (argc == 3 && QString(argv[1]) == "--keep") {   // checkTwoWindows' other process: holds a claim until its input ends
    np_claim *claim = np_claim_name(argv[2]);
    std::printf(claim ? "held\n" : "refused\n");
    std::fflush(stdout);
    while (std::getchar() != EOF) {}
    np_claim_release(claim);
    return 0;
  }
  qputenv("XDG_RUNTIME_DIR", home.path().toUtf8());   // this run's claims are its own
  QApplication app(argc, argv);
  if (argc < 2) { std::fprintf(stderr, "usage: npq-ui-test <calculators folder>\n"); return 2; }
  ChangesAnswer changesAnswer;
  app.installEventFilter(&changesAnswer);
  // A message box that nobody answers would hold the test up for ever: close it and count it as a failure.
  QTimer modalGuard;
  QObject::connect(&modalGuard, &QTimer::timeout, [] {
    if (QWidget *m = QApplication::activeModalWidget()) {
      if ((m->objectName() == "resumeAsk" || m->objectName() == "recentGone" || m->objectName() == "paperAsk" || m->objectName() == "cardAsk" || m->objectName() == "exitSaveAsk" || m->objectName() == "changesAsk" || m->objectName() == "toolEditsAsk" || qobject_cast<QFileDialog *>(m)) && g_expectAsk) return;   // a question its test answers
      if (g_expectSettings) return;   // File > Settings: its test closes it
      QString text;
      if (auto *box = qobject_cast<QMessageBox *>(m)) text = box->windowTitle() + ": " + box->text();
      CHECK(false, "an unexpected message box: %s", qPrintable(text));
      m->close();
    }
  });
  modalGuard.start(200);
  const QString root = QDir(argv[1]).absolutePath();
  {   // Choose Calculator resumes a saved state without asking, unless a section says otherwise (the default is to ask, as on Windows)
    QSettings &prefs = npq::settings();
    prefs.setValue(QString("options/%1").arg(NPQ_OPT_KNOWN_RESUME), true);
    // The sections were written with these two off; checkDefaults has what holds without a setting.
    prefs.setValue(QString("options/%1").arg(NPQ_OPT_EXIT_SAVE), false);
    prefs.setValue("proportions", false);
  }
  if (!QFileInfo::exists(root + "/models.json")) {   // the prepared calculators are a build product (prepared-assets)
    std::printf("skipped: no prepared calculators in %s\n", qPrintable(root));
    return 77;
  }

  // The catalog lists the installed calculators.
  const size_t count = npq_catalog_scan(root.toUtf8().constData());
  CHECK(count > 0, "no calculators under %s", qPrintable(root));
  if (argc == 2 || QString(argv[2]) == "--only-storage-draft") {
    checkStorageDraft(root);
    if (argc > 2) return failures ? 1 : 0;
  }
  if (argc == 2 || QString(argv[2]) == "--only-module-draft") {
    checkModuleDraft(root);
    if (argc > 2) return failures ? 1 : 0;
  }
  if (argc == 2 || QString(argv[2]) == "--only-close-drafts") {
    checkToolDrafts(root, true);
    if (argc > 2) return failures ? 1 : 0;
  }
  if (argc == 2 || QString(argv[2]) == "--only-drafts") {
    checkToolDrafts(root);
    checkBoardDraft(root);
    if (argc > 2) return failures ? 1 : 0;
  }
  if (argc == 2 || QString(argv[2]) == "--only-tools") {
    checkToolWindows(root);
    if (argc > 2) return failures ? 1 : 0;
  }
  if (argc > 3 && QString(argv[2]) == "--signal-during-question") return signalDuringQuestion(root, argv[3]);
  if (argc > 2 && QString(argv[2]) == "--only-read-card") {
    checkReadCard(root);
    std::printf(failures ? "FAILED: %d failure(s)\n" : "ok: %d failure(s)\n", failures);
    return failures ? 1 : 0;
  }
  if (argc > 2 && QString(argv[2]) == "--only-blank-card") {
    checkBlankCard(root);
    std::printf(failures ? "FAILED: %d failure(s)\n" : "ok: %d failure(s)\n", failures);
    return failures ? 1 : 0;
  }
  if (argc > 2 && QString(argv[2]) == "--only-wand") {
    checkWand(root);
    std::printf(failures ? "FAILED: %d failure(s)\n" : "ok: %d failure(s)\n", failures);
    return failures ? 1 : 0;
  }
  if (argc > 2 && QString(argv[2]) == "--only-paper") {
    checkPaperFolder(root);
    checkPaperQuestion(root);
    checkCloseQuestion(root);
    checkSignalDuringQuestion(root);
    std::printf(failures ? "FAILED: %d failure(s)\n" : "ok: %d failure(s)\n", failures);
    return failures ? 1 : 0;
  }
  if (argc > 2 && QString(argv[2]) == "--only-two") {
    checkTwoWindows(root);
    std::printf(failures ? "FAILED: %d failure(s)\n" : "ok: %d failure(s)\n", failures);
    return failures ? 1 : 0;
  }
  if (argc > 2 && QString(argv[2]) == "--only-settings-file") {
    checkSettingsFile();
    checkExitSaveFails(root);
    std::printf(failures ? "FAILED: %d failure(s)\n" : "ok: %d failure(s)\n", failures);
    return failures ? 1 : 0;
  }
  if (argc > 2 && QString(argv[2]) == "--only-settings") {
    checkSettings(root);
    checkSettingsDialog(root);
    std::printf(failures ? "FAILED: %d failure(s)\n" : "ok: %d failure(s)\n", failures);
    return failures ? 1 : 0;
  }
  if (argc > 2 && QString(argv[2]) == "--only-replaced") {
    checkReplacedInFront(root);
    checkReplacedState(root);
    std::printf(failures ? "FAILED: %d failure(s)\n" : "ok: %d failure(s)\n", failures);
    return failures ? 1 : 0;
  }
  if (argc > 2 && QString(argv[2]) == "--only-startup-programs") {
    checkStartupPrograms(root);
    return failures ? 1 : 0;
  }
  if (argc > 2 && QString(argv[2]) == "--only-startup") {
    checkStartupKeys(root);
    checkStartupPause(root);
    return failures ? 1 : 0;
  }
  if (argc > 2 && QString(argv[2]) == "--only-running") {
    checkRunningChange(root);
    std::printf(failures ? "FAILED: %d failure(s)\n" : "ok: %d failure(s)\n", failures);
    return failures ? 1 : 0;
  }
  if (argc > 2 && QString(argv[2]) == "--only-fresh") {
    checkDefaults(root);
    checkFreshStart(root);
    checkOtherState(root);
    std::printf(failures ? "FAILED: %d failure(s)\n" : "ok: %d failure(s)\n", failures);
    return failures ? 1 : 0;
  }
  if (argc > 2 && QString(argv[2]) == "--only-kept") {
    checkKept(root);
    std::printf(failures ? "FAILED: %d failure(s)\n" : "ok: %d failure(s)\n", failures);
    return failures ? 1 : 0;
  }
  if (argc > 2 && QString(argv[2]) == "--only-left-out") {
    checkLeftOut(root);
    checkNotRestored(root);
    checkOpenOwnState(root);
    checkReplacedState(root);
    std::printf(failures ? "FAILED: %d failure(s)\n" : "ok: %d failure(s)\n", failures);
    return failures ? 1 : 0;
  }
  if (argc > 2 && QString(argv[2]) == "--only-lost-key") {
    checkLostKey(root);
    std::printf(failures ? "FAILED: %d failure(s)\n" : "ok: %d failure(s)\n", failures);
    return failures ? 1 : 0;
  }
  if (argc > 2 && QString(argv[2]) == "--only-kept-work") {
    checkFirmwareMenu(root);
    checkSkinKeepsEdits(root);
    checkResetStays(root);
    checkFirmwareSaves(root);
    std::printf(failures ? "FAILED: %d failure(s)\n" : "ok: %d failure(s)\n", failures);
    return failures ? 1 : 0;
  }
  if (argc > 2 && QString(argv[2]) == "--only-program-memory") {
    checkTypedTextKept(root);
    checkProgramMemoryFollows(root);
    std::printf(failures ? "FAILED: %d failure(s)\n" : "ok: %d failure(s)\n", failures);
    return failures ? 1 : 0;
  }
  if (argc > 2 && QString(argv[2]) == "--only-extras") {
    checkLaunchExtras(root);
    std::printf(failures ? "FAILED: %d failure(s)\n" : "ok: %d failure(s)\n", failures);
    return failures ? 1 : 0;
  }
  if (argc > 2 && QString(argv[2]) == "--only-hpil") {
    checkHpilDevices(root);
    std::printf(failures ? "FAILED: %d failure(s)\n" : "ok: %d failure(s)\n", failures);
    return failures ? 1 : 0;
  }
  if (argc > 2 && QString(argv[2]) == "--only-skin") {
    QString f;
    for (size_t i = 0; i < count && f.isEmpty(); i++) if (QString(npq_catalog_item(i)->id) == "15c") f = QString::fromUtf8(npq_catalog_item(i)->path);
    checkSkinShape(root, f);
    std::printf(failures ? "FAILED: %d failure(s)\n" : "ok: %d failure(s)\n", failures);
    return failures ? 1 : 0;
  }
  if (argc > 2 && QString(argv[2]) == "--only-complex") {
    checkComplexRegisters(root);
    std::printf(failures ? "FAILED: %d failure(s)\n" : "ok: %d failure(s)\n", failures);
    return failures ? 1 : 0;
  }
  if (argc > 2 && QString(argv[2]) == "--only-debugger") {
    checkDebuggerMenus(root);
    std::printf(failures ? "FAILED: %d failure(s)\n" : "ok: %d failure(s)\n", failures);
    return failures ? 1 : 0;
  }
  if (argc > 2 && QString(argv[2]) == "--only-panamatik") {
    checkPanamatikKeys(root);
    std::printf(failures ? "FAILED: %d failure(s)\n" : "ok: %d failure(s)\n", failures);
    return failures ? 1 : 0;
  }
  if (argc > 2 && QString(argv[2]) == "--only-shape") {   // for an X server (tools/test_qt_x11_shape.py): just the window's shape
    QString fifteenFace, adaptiveFace;
    for (size_t i = 0; i < count; i++) {
      const QString path = QString::fromUtf8(npq_catalog_item(i)->path);
      if ((path.endsWith("/15c/15c.kml") || path.endsWith("/15c-adaptive/15c.kml")) && fifteenFace.isEmpty()) fifteenFace = path;
      if (path.endsWith("/15c-adaptive/15c.kml")) adaptiveFace = path;
    }
    CHECK(!adaptiveFace.isEmpty() && !fifteenFace.isEmpty(), "no HP-15C faces to test the shape with");
    if (!adaptiveFace.isEmpty() && !fifteenFace.isEmpty()) checkShape(root, fifteenFace, adaptiveFace, thirty5Path(count));
    std::printf(failures ? "FAILED: %d failure(s)\n" : "ok: %d failure(s)\n", failures);
    return failures ? 1 : 0;
  }
  QString kml;
  for (size_t i = 0; i < count; i++) {
    const npq_known *k = npq_catalog_item(i);
    if (QString::fromUtf8(k->id) == "35") kml = QString::fromUtf8(k->path);
  }
  CHECK(!kml.isEmpty(), "the HP-35 is not in the catalog");
  if (kml.isEmpty()) return 1;

  npq::MainWindow window(root);
  // The sections below share the settings and the files with this window, which stays open: its own 60 s Auto Save would put
  // its calculator over what they have just written (two windows of one process share a claim).
  window.setAutosaveInterval(24 * 3600 * 1000);
  window.show();

  // The menu bar has the Windows front end's menus, and Choose Calculator lists the catalog.
  const char *menus[] = {"File", "Edit", "View", "Help"};
  for (const char *m : menus) CHECK(window.menu(m) != nullptr, "menu %s is missing", m);
  for (const char *label : {"New Window", "Open Calculator...", "Open State...", "Save State As...", "Exit", "Pause",
                            "Reset...", "Copy Display as Value", "Copy Display as Text (visible digits)",
                            "Copy Display as Image (rendered calculator)", "Zoom In", "Zoom Out", "Default Zoom",
                            "Magnify Display", "Keep Proportions (adaptive faces; hold Ctrl to switch)", "Keyboard...", "About"})
    item(window, label);
  if (window.action("Save State As..."))
    CHECK(!window.action("Save State As...")->isEnabled(), "Save State must wait for a calculator");

  CHECK(window.openDocument(kml), "opening the HP-35 failed");
  npq::FaceWidget *face = window.face();
  CHECK(face->app() != nullptr, "no calculator after open");
  if (!face->app()) return 1;
  if (window.action("Save State As...")) CHECK(window.action("Save State As...")->isEnabled(), "Save State must be on with a calculator");
  CHECK(window.windowTitle().contains("35"), "title %s", qPrintable(window.windowTitle()));
  // The title is the calculator's full name, then the program's, as on Windows ("HP-35 - Nonpareil+").
  CHECK(window.windowTitle().startsWith("HP-35") && window.windowTitle().endsWith(" - Nonpareil+"), "title is '%s'", qPrintable(window.windowTitle()));

  // The face is drawn: many lit pixels, at the widget's size.
  run(face, 0.5);
  const QImage first = face->image();
  CHECK(first.width() > 100 && first.height() > 100 && lit(first) > 200, "face render is empty (%dx%d)", first.width(), first.height());

  // The window opens at the face's own proportions: no letterbox bars beside or below the faceplate.
  {
    int edge = 0;   // lit pixels in the last 3 rows
    for (int y = first.height() - 3; y < first.height(); y++)
      for (int x = 0; x < first.width(); x += 2) if (qAlpha(first.pixel(x, y)) && (first.pixel(x, y) & 0xffffff) != 0) edge++;
    CHECK(edge > first.width() / 4, "the face does not reach the bottom edge (%d lit pixels): letterboxed", edge);
  }

  // Keys from the keyboard reach the calculator: 1 2 shows 12.
  face->setFocus();
  press(face, Qt::Key_1, "1", 10);
  run(face, 0.3);
  press(face, Qt::Key_2, "2", 11);
  run(face, 0.3);
  CHECK(display(face).contains("12"), "display after 1 2 is '%s'", qPrintable(display(face)));

  // The mouse: a click on the face's key is a key press. Find the "3" by trying the face's centre column.
  const QString before = display(face);
  press(face, Qt::Key_3, "3", 12);
  run(face, 0.3);
  CHECK(display(face) != before, "typing 3 did not change the display ('%s')", qPrintable(display(face)));

  // Copy Display as Text puts the display on the clipboard.
  if (QAction *copy = item(window, "Copy Display as Text (visible digits)")) copy->trigger();
  CHECK(QApplication::clipboard()->text().contains("123"), "clipboard '%s'", qPrintable(QApplication::clipboard()->text()));

  // State: save, change, restore.
  const QString state = home.path() + "/test.nst";
  CHECK(npq_state_save(face->app(), state.toUtf8().constData()), "state save failed");
  press(face, Qt::Key_4, "4", 13);
  run(face, 0.3);
  CHECK(display(face).contains("1234"), "display after 4 is '%s'", qPrintable(display(face)));
  CHECK(window.openDocument(state), "state restore failed");
  run(face, 0.3);
  CHECK(display(face).contains("123") && !display(face).contains("1234"), "after restore display is '%s'", qPrintable(display(face)));

  // HiDPI: the face image carries the device pixel ratio the widget has, and an adaptive face is painted
  // at that many device pixels.
  CHECK(face->image().devicePixelRatio() >= 1.0, "image ratio %g", face->image().devicePixelRatio());
  if (npq_adaptive(face->app()))
    CHECK(qAbs(face->image().width() - int(face->width() * face->devicePixelRatioF())) <= 1,
          "adaptive face width %d for a widget %d at ratio %g", face->image().width(), face->width(), face->devicePixelRatioF());

  // Pause stops the calculator; the check mark follows.
  if (QAction *pause = item(window, "Pause")) {
    pause->trigger();
    CHECK(npq_paused(face->app()) && pause->isChecked(), "pause did not take");
    pause->trigger();
    CHECK(!npq_paused(face->app()), "second pause toggle did not resume");
  }

  // Settings and Auto Save On Exit: with the option on, closing keeps the model's state and opening the same
  // model again brings it back; the recent list and the chosen speed are remembered too.
  {
    window.setOption(NPQ_OPT_EXIT_SAVE, true);
    window.setOption(NPQ_OPT_TOP, true);
    CHECK(window.windowFlags() & Qt::WindowStaysOnTopHint, "Always On Top did not apply");
    window.setOption(NPQ_OPT_TOP, false);
    item(window, "4x");
    if (QAction *speed = item(window, "4x")) speed->trigger();
    press(face, Qt::Key_9, "9", 14);
    run(face, 0.3);
    const QString shown = display(face);
    CHECK(shown.contains("9"), "display before exit '%s'", qPrintable(shown));
    window.close();
    npq::MainWindow again(root);
    CHECK(again.openDocument(kml), "reopen failed");
    run(again.face(), 0.3);
    CHECK(display(again.face()) == shown, "state after reopen '%s', before exit '%s'",
          qPrintable(display(again.face())), qPrintable(shown));
    {
      // Started with no file, the program comes back to the calculator of the last session.
      npq::MainWindow bare(root);
      CHECK(bare.openLastOrDefault() && bare.face()->app() && !qstrcmp(npq_model(bare.face()->app()), "35"),
            "starting with no file did not reopen the last calculator");
    }
    if (QAction *speed = again.action("4x")) CHECK(speed->isChecked(), "speed was not remembered");
    CHECK(again.menu("File") && again.action("Recent Calculators") && again.action("Recent Calculators")->menu() &&
          !again.action("Recent Calculators")->menu()->actions().isEmpty(), "recent list is empty");
    again.setOption(NPQ_OPT_MENU, false);
    CHECK(!again.menuBar()->isVisible(), "Show Menu Bar off left the menu bar visible");
  }

  // Menu items that are not in this version are not shown at all, grayed or not: with a calculator open every
  // item is on, except the ones that depend on the model (Keyboard Mappings) or on an empty list (Recent).
  {
    // File checks Firmware when it opens. This HP-35 has two choices.
    // checkFirmwareMenu also checks that a stock HP-10C has none.
    if (QMenu *file = window.menu("File")) emit file->aboutToShow();
    QList<QAction *> all;
    std::function<void(QMenu *)> walk = [&](QMenu *m) {
      for (QAction *a : m->actions()) { if (a->isSeparator()) continue; all << a; if (a->menu()) walk(a->menu()); }
    };
    for (QAction *top : window.menuBar()->actions()) if (top->menu()) walk(top->menu());
    for (QAction *a : all) {
      if (!a->isVisible()) continue;   // hidden for this calculator: not shown, so not grayed
      const QString t = a->text().remove('&');
      if (t == "Show Keyboard Mappings" || t == "Recent Calculators") continue;
      CHECK(a->isEnabled(), "menu item '%s' is shown but grayed", qPrintable(t));
    }
    CHECK(window.menu("Tools") != nullptr, "the Tools menu is missing with a calculator open");
  }

  // Choose Calculator is the Windows list: one entry per model, named by model, no groups, no variants.
  {
    QMenu *choose = window.action("Choose Calculator")->menu();
    int models = 0;
    for (size_t i = 0; i < count; i++) {
      char label[640];
      if (npq_catalog_menu_entry(i, label, sizeof label)) models++;
    }
    CHECK(choose && choose->actions().size() == models && models > 20 && models < int(count) + 1,
          "Choose Calculator lists %d entries for %d models", choose ? int(choose->actions().size()) : -1, models);
    bool grouped = false, has35 = false;
    for (QAction *a : choose->actions()) { grouped |= a->menu() != nullptr; has35 |= a->text().contains("35"); }
    CHECK(!grouped && has35, "Choose Calculator is grouped or lacks the HP-35");
  }

  // The window's icon is the model's own face, as on Windows: not empty, and another model has another icon.
  {
    const QImage mine = window.windowIcon().pixmap(32, 32).toImage();
    CHECK(!window.windowIcon().isNull() && lit(mine) > 20, "the window has no icon");
    QString other;
    for (size_t i = 0; i < count; i++)
      if (QString::fromUtf8(npq_catalog_item(i)->id) == "15c") other = QString::fromUtf8(npq_catalog_item(i)->path);
    npq::MainWindow second(root);
#ifdef Q_OS_LINUX
    const QIcon program = second.windowIcon();
    for (int size : {16, 22, 24, 32, 36, 48, 64, 72, 96, 128, 192, 256, 512}) {
      const QImage expected(QString(NP_SOURCE_DIR "/native/icons/%1.png").arg(size));
      CHECK(!expected.isNull() && program.pixmap(QSize(size, size), 1.0).toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied)
            == expected.convertToFormat(QImage::Format_ARGB32_Premultiplied), "wrong empty window icon at %d", size);
    }
    CHECK(program.pixmap(32, 32).toImage() != mine, "HP-35 still has the application icon");
#endif
    if (!other.isEmpty() && second.openDocument(other)) {
      CHECK(second.windowIcon().pixmap(32, 32).toImage() != mine, "two models have the same window icon");
#ifdef Q_OS_LINUX
      CHECK(second.windowIcon().pixmap(32, 32).toImage() != program.pixmap(32, 32).toImage(),
            "opening the HP-15C left the application icon");
#endif
    }
  }

  // Resizing keeps the face's proportions (no black margin): drag-like sizes with a wrong aspect are corrected.
  {
    npq::MainWindow sized(root);
    sized.show();
    QStringList faces;
    for (size_t i = 0; i < count && faces.size() < 2; i++) {
      const QString id = QString::fromUtf8(npq_catalog_item(i)->id);
      if (id == "35" || id == "15c") faces << QString::fromUtf8(npq_catalog_item(i)->path);
    }
    for (const QString &path : faces) {
      sized.openDocument(path);
      QApplication::processEvents();
      if (QAction *keep = sized.action("Keep Proportions (adaptive faces; hold Ctrl to switch)"))
        if (!keep->isChecked()) keep->trigger();
      const QSize design = sized.face()->designSize();
      const QSize start = sized.size();
      sized.resize(start.width(), start.height() + 150);   // taller than the face
      QApplication::processEvents();
      sized.resize(start.width() + 200, sized.height());   // then wider
      QElapsedTimer t;
      t.start();
      while (t.elapsed() < 600) { QApplication::processEvents(); QThread::msleep(5); }   // corrected once it stands still
      const double wanted = double(design.width()) / design.height();
      const double got = double(sized.face()->width()) / sized.face()->height();
      CHECK(qAbs(got - wanted) < 0.02 * wanted, "%s: the face is %dx%d, proportions %.3f, wanted %.3f", qPrintable(path),
            sized.face()->width(), sized.face()->height(), got, wanted);
    }
  }

  // Tools > Program Memory: shown for a calculator with programs and hidden for one without; the steps are
  // edited and applied to the calculator's program memory and read back from it.
  {
    CHECK(window.action("Program Memory...") && !window.action("Program Memory...")->isVisible(),
          "the HP-35 has no program memory: its entry must be hidden");
    QString fifteen, forty;
    for (size_t i = 0; i < count; i++) {
      const QString id = QString::fromUtf8(npq_catalog_item(i)->id);
      if (id == "15c" && fifteen.isEmpty()) fifteen = QString::fromUtf8(npq_catalog_item(i)->path);   // the first is the default face
      if (id == "41cv" && forty.isEmpty()) forty = QString::fromUtf8(npq_catalog_item(i)->path);
    }
    npq::MainWindow pm(root);
    pm.show();
    CHECK(pm.openDocument(fifteen), "opening the HP-15C failed");
    QAction *open = pm.action("Program Memory...");
    CHECK(pm.menu("Tools") && open && open->isVisible() && open->isEnabled(), "Program Memory is missing for the HP-15C");
    if (open && pm.menu("Tools")) {
      run(pm.face(), 0.3);
      open->trigger();
      npq::ProgramMemoryWindow *w = pm.programMemory();
      CHECK(w && w->isVisible(), "the Program Memory window did not open");
      if (w) {
        const int start = w->rowCount();
        CHECK(w->choiceCount() > 20, "the instruction list has %d entries", w->choiceCount());
        CHECK(w->insertChoice(5) && w->insertChoice(9) && w->insertChoice(12), "inserting steps failed: %s", qPrintable(w->status()));
        CHECK(w->rowCount() == start + 3, "%d steps after three inserts from %d", w->rowCount(), start);
        const QString codes = w->rowCodes(start) + "," + w->rowCodes(start + 1) + "," + w->rowCodes(start + 2);
        CHECK(w->undo() && w->rowCount() == start + 2, "undo did not remove the last insert");
        CHECK(w->redo() && w->rowCount() == start + 3, "redo did not bring it back");
        {   // Ctrl+Z and Ctrl+Y, as on Windows, and the buttons' Alt letters
          QKeyEvent z(QEvent::KeyPress, Qt::Key_Z, Qt::ControlModifier), y(QEvent::KeyPress, Qt::Key_Y, Qt::ControlModifier);
          QApplication::sendEvent(w, &z);
          CHECK(w->rowCount() == start + 2, "Ctrl+Z did not undo (%d steps)", w->rowCount());
          QApplication::sendEvent(w, &y);
          CHECK(w->rowCount() == start + 3, "Ctrl+Y did not redo (%d steps)", w->rowCount());
          QStringList letters;
          for (QPushButton *b : w->findChildren<QPushButton *>()) if (b->text().contains('&')) letters << b->text();
          CHECK(letters.contains("&Reload") && letters.contains("&Apply") && letters.contains("Re&move Step") && letters.contains("Red&o"),
                "the Alt letters are missing: %s", qPrintable(letters.join(",")));
          CHECK(QFontInfo(w->findChild<QTreeWidget *>()->font()).family().contains("DejaVu"), "the listing is not in DejaVu Sans Mono (%s)",
                qPrintable(QFontInfo(w->findChild<QTreeWidget *>()->font()).family()));
        }
        {   // F2 edits the selected step's codes whichever column is current, as on Windows; Esc ends the cell and never drops edits
          auto *list = w->findChild<QTreeWidget *>();
          const auto press = [](QWidget *to, int key) { QKeyEvent e(QEvent::KeyPress, key, Qt::NoModifier); QApplication::sendEvent(to, &e); QApplication::processEvents(); };
          const auto editor = [&]() -> QLineEdit * {
            for (QLineEdit *cell : list->viewport()->findChildren<QLineEdit *>()) if (cell->isVisible()) return cell;
            return nullptr;
          };
          const QString first = w->rowCodes(start), second = w->rowCodes(start + 1);
          for (const int column : {0, 1}) {
            list->setCurrentItem(list->topLevelItem(start), column);
            press(list, Qt::Key_F2);
            CHECK(editor() && editor()->text() == first, "F2 in column %d edits \"%s\", not the step's codes", column, editor() ? qPrintable(editor()->text()) : "(nothing)");
            if (editor()) { editor()->setText(second); press(editor(), Qt::Key_Return); }
            CHECK(w->rowCodes(start) == second, "the codes typed after F2 in column %d were not used (%s)", column, qPrintable(w->rowCodes(start)));
            if (w->rowCodes(start) == second) w->undo();
            CHECK(w->rowCodes(start) == first, "Undo did not bring the codes back");
          }
          list->setCurrentItem(list->topLevelItem(start), 1);
          press(list, Qt::Key_F2);
          if (editor()) { editor()->setText(second); press(editor(), Qt::Key_Escape); }
          CHECK(!editor() && w->isVisible() && w->rowCodes(start) == first, "Esc in a cell did not just leave the cell");
          QKeyEvent z(QEvent::KeyPress, Qt::Key_Z, Qt::ControlModifier);
          QApplication::sendEvent(w, &z);
          CHECK(w->rowCount() == start + 2, "Ctrl+Z does nothing after a cell was left with Esc");
          w->redo();
          press(list, Qt::Key_Escape);
          CHECK(w->isVisible(), "Esc closed the window with unapplied edits");
          w->show();
        }
        CHECK(w->apply(), "apply failed: %s", qPrintable(w->status()));
        CHECK(w->isVisible(), "the window is open after Apply");
        w->refresh();   // read the calculator's program memory again
        CHECK(w->rowCount() == start + 3, "after Apply and Reload %d steps, wanted %d (%s)", w->rowCount(), start + 3, qPrintable(w->status()));
        CHECK(w->rowCodes(start) + "," + w->rowCodes(start + 1) + "," + w->rowCodes(start + 2) == codes,
              "the steps read back differ from the steps applied");
        if (const char *shots = std::getenv("NPQ_UI_SHOTS")) w->grab().save(QString("%1/program-memory.png").arg(shots));   // to look at
        {   // nothing unapplied: Esc closes the window
          QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
          QApplication::sendEvent(w, &esc);
          CHECK(!w->isVisible(), "Esc does not close the window when nothing is unapplied");
          open->trigger();
        }
        // Remove one, convert the text of the listing back into steps, and import the listing as it is.
        CHECK(w->removeRow(start + 1) && w->rowCount() == start + 2, "removing a step failed");
        const QString listing = w->listing();
        CHECK(listing.contains(w->rowCodes(start)), "the listing lacks the first step");
        CHECK(w->importListing(listing) && w->rowCount() == start + 2, "importing the listing again changed the steps (%d)", w->rowCount());
        CHECK(w->editAsText(listing) && w->rowCount() == start + 2 && !w->textMode(), "Convert Text to Steps failed: %s", qPrintable(w->status()));
        CHECK(w->apply(), "second apply failed: %s", qPrintable(w->status()));
        // Several bad lines: a dialog lists them all; the status line keeps the first.
        CHECK(!w->editAsText("model: 25\n01  99 99\n02  07\n03  98 98\n"), "a bad listing was accepted");
        auto *errors = w->findChild<QMessageBox *>();
        CHECK(errors && errors->text().contains("Line 2:") && errors->text().contains("Line 4:"),
              "the errors dialog does not list both lines: %s", errors ? qPrintable(errors->text()) : "(no dialog)");
        CHECK(w->status().startsWith("Error: Line 2:"), "status line: %s", qPrintable(w->status()));
        if (errors) {
          if (const char *shots = std::getenv("NPQ_UI_SHOTS")) errors->grab().save(QString("%1/listing-errors.png").arg(shots));
          errors->close();
        }
        CHECK(w->importListing(listing), "leaving the bad text failed: %s", qPrintable(w->status()));
        // Changing the calculator for one without programs closes the window and the menu entry goes.
        pm.openDocument(kml);
        QApplication::processEvents();
        CHECK(!w->isVisible() || w->rowCount() == 0, "the Program Memory window stayed on a calculator without programs");
        CHECK(pm.action("Program Memory...") && !pm.action("Program Memory...")->isVisible(), "Program Memory stayed for the HP-35");
      }
    }
    // Boxing the face (Wayland): it keeps its proportions inside a window of any shape, the rest is transparent and
    // takes no clicks; the window is translucent.
    {
      pm.openDocument(fifteen);
      pm.setBoxedFace(true);
      CHECK(pm.testAttribute(Qt::WA_TranslucentBackground), "the boxed window is not translucent");
      pm.resize(900, 400);        // far wider than the face
      QApplication::processEvents();
      npq::FaceWidget *f = pm.face();
      CHECK(f->letterbox(), "the face is not boxed while Keep Proportions holds for it");
      const QRect box = f->faceRect();
      const QSize design = f->designSize();
      CHECK(std::abs(double(box.width()) / box.height() - double(design.width()) / design.height()) < 0.02,
            "the boxed face is %dx%d, not the face's %dx%d proportions", box.width(), box.height(), design.width(), design.height());
      CHECK(box.width() < f->width(),
            "the face is not narrower than the window");
      QImage shot(f->size(), QImage::Format_ARGB32_Premultiplied);
      shot.fill(Qt::transparent);
      f->render(&shot);
      CHECK(qAlpha(shot.pixel(2, f->height() / 2)) == 0, "the margin beside the face is not transparent (alpha %d)", qAlpha(shot.pixel(2, f->height() / 2)));
      CHECK(qAlpha(shot.pixel(box.center().x(), box.center().y())) > 0, "the face itself is not drawn");
      CHECK(f->coreAt(QPointF(2, f->height() / 2)).x() < 0, "a point in the margin is on the face");
      CHECK(f->coreAt(box.topLeft() + QPointF(1, 1)).x() >= 0 && f->coreAt(box.topLeft() + QPointF(1, 1)).x() < 8, "the face's corner is not at the core's origin");
      const QPoint far = f->coreAt(QPointF(box.right() - 1, box.bottom() - 1));
      CHECK(far.x() > npq_width(f->app()) - 8 && far.y() > npq_height(f->app()) - 8, "the face's far corner maps to (%d, %d) of %dx%d", far.x(), far.y(), npq_width(f->app()), npq_height(f->app()));
      // A key keeps working at its place on the boxed face (ON is at 7% across and 87.5% down, as in the other tests).
      run(f, 0.3);
      tapOn(f);
      pm.setBoxedFace(false);
      CHECK(!pm.testAttribute(Qt::WA_TranslucentBackground), "the window is still translucent after boxing is off");
    }
    // The face is drawn where it is read, whatever the window's shape and whether it is boxed (Wayland) or not: the whole face
    // is inside the window (never cropped), a key's drawn image is where the pointer finds that key, and the margin and the
    // face's own rounded corners are transparent in a translucent window.
    {
      const auto facePath = [&](const char *suffix) { return catalogPath(suffix); };
      const QStringList faces = {fifteen, facePath("/19c/19c.kml"), facePath("/19c-adaptive/19c.kml")};
      const QList<QSize> shapes = {QSize(900, 400), QSize(400, 900), QSize(520, 520)};
      for (const QString &path : faces) {
        if (path.isEmpty()) continue;
        for (const bool boxed : {false, true})
          for (const QSize &shape : shapes) {
            npq::MainWindow w(root);
            w.show();
            w.openDocument(path);
            w.setBoxedFace(boxed);
            w.resize(shape);
            QApplication::processEvents();
            npq::FaceWidget *f = w.face();
            const QString what = QString("%1 %2 %3x%4").arg(QFileInfo(path).dir().dirName(), boxed ? "boxed" : "plain").arg(shape.width()).arg(shape.height());
            const QRect box = f->faceRect(), all(QPoint(0, 0), f->size());
            const QSize shown = f->image().size();
            CHECK(all.contains(box), "%s: the face (%d,%d %dx%d) is not inside the window %dx%d", qPrintable(what), box.x(), box.y(), box.width(), box.height(), f->width(), f->height());
            const bool keeps = npq::settings().value("proportions", true).toBool() && boxed;
            if (npq_adaptive(f->app()) && !keeps) {   // Keep Proportions is off here: the face fills the window, with no margin, as on Windows
              CHECK(box == all, "%s: an adaptive face with Keep Proportions off does not fill the window (%d,%d %dx%d in %dx%d)", qPrintable(what), box.x(), box.y(), box.width(), box.height(), f->width(), f->height());
            } else {   // a bitmap face, or an adaptive one kept in its proportions: as large as fits, in the design's proportions
              CHECK(std::abs(double(box.width()) / box.height() - double(f->designSize().width()) / f->designSize().height()) < 0.03,
                    "%s: the face is drawn %dx%d, not in the proportions of its design (%dx%d)", qPrintable(what), box.width(), box.height(), f->designSize().width(), f->designSize().height());
              CHECK(box.width() >= f->width() - 2 || box.height() >= f->height() - 2, "%s: the face is not as large as fits (%dx%d in %dx%d)", qPrintable(what), box.width(), box.height(), f->width(), f->height());
            };
            // A key's centre: the pointer finds the key where it is drawn.
            QPoint key(-1, -1);
            int best = 1 << 30;
            for (int y = 0; y < shown.height(); y += 3)
              for (int x = 0; x < shown.width(); x += 3) {
                const int d = (x - shown.width() / 2) * (x - shown.width() / 2) + (y - shown.height() / 2) * (y - shown.height() / 2);
                if (d < best && npq_skin_control(f->app(), x, y) && npq_skin_control(f->app(), x - 3, y) && npq_skin_control(f->app(), x + 3, y) &&
                    npq_skin_control(f->app(), x, y - 3) && npq_skin_control(f->app(), x, y + 3)) { best = d; key = QPoint(x, y); }   // inside a key, not at its edge
              }
            CHECK(key.x() >= 0, "%s: no key found on the face", qPrintable(what));
            if (key.x() >= 0) {
              const QPointF at(box.x() + (key.x() + 0.5) * box.width() / shown.width(), box.y() + (key.y() + 0.5) * box.height() / shown.height());
              const QPoint hit = f->coreAt(at);
              const double tolerance = 2.0 * shown.width() / box.width() + 1;
              CHECK(std::abs(hit.x() - key.x()) <= tolerance && std::abs(hit.y() - key.y()) <= tolerance,
                    "%s: the key drawn at (%.0f,%.0f) is read as (%d,%d), it is at (%d,%d)", qPrintable(what), at.x(), at.y(), hit.x(), hit.y(), key.x(), key.y());
              CHECK(npq_skin_control(f->app(), hit.x(), hit.y()), "%s: the pointer at a key's drawn centre finds no key", qPrintable(what));
              const double ratio = f->devicePixelRatioF();   // drawn with the dots of the screen the test runs on
              QImage shot(QSize(int(f->width() * ratio), int(f->height() * ratio)), QImage::Format_ARGB32_Premultiplied);
              shot.setDevicePixelRatio(ratio);
              shot.fill(Qt::transparent);
              f->render(&shot);
              const QImage expect = f->image().scaled(QSize(int(box.width() * ratio), int(box.height() * ratio)), Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_ARGB32_Premultiplied);
              const auto dot = [&](double x, double y) { return shot.pixel(int(x * ratio), int(y * ratio)); };
              const QRgb drawn = dot(at.x(), at.y()), wanted = expect.pixel(std::min(expect.width() - 1, int((at.x() - box.x()) * ratio)), std::min(expect.height() - 1, int((at.y() - box.y()) * ratio)));
              CHECK(std::abs(qRed(drawn) - qRed(wanted)) <= 28 && std::abs(qGreen(drawn) - qGreen(wanted)) <= 28 && std::abs(qBlue(drawn) - qBlue(wanted)) <= 28,
                    "%s: the pixel at the key is %08x, the face there is %08x", qPrintable(what), drawn, wanted);
              if (boxed) {
                if (box.left() > 4) CHECK(qAlpha(dot(1, f->height() / 2)) == 0, "%s: the margin beside the face is not transparent", qPrintable(what));
                if (box.top() > 4) CHECK(qAlpha(dot(f->width() / 2, 1)) == 0, "%s: the margin above the face is not transparent", qPrintable(what));
                if (path.contains("19c-adaptive"))
                  CHECK(qAlpha(dot(box.left() + 1, box.top() + 1)) < 255, "%s: the face's rounded corner is opaque (alpha %d)", qPrintable(what), qAlpha(dot(box.left() + 1, box.top() + 1)));
              }
            }
          }
      }
    }
    // Dragging the window by the face: the display glass always; with no menu bar any part of the face that is not a key.
    {
      pm.openDocument(fifteen);
      pm.resize(560, 400);
      QApplication::processEvents();
      npq::FaceWidget *f = pm.face();
      f->setDragAnywhere(false);
      QPointF glass, body, key;
      bool haveGlass = false, haveBody = false, haveKey = false;
      for (int y = 2; y < f->height(); y += 3)
        for (int x = 2; x < f->width(); x += 3) {
          const QPoint c = f->coreAt(QPointF(x, y));
          if (npq_skin_drag(f->app(), c.x(), c.y()) && !haveGlass) { glass = QPointF(x, y); haveGlass = true; }
          else if (npq_skin_control(f->app(), c.x(), c.y()) && !haveKey) { key = QPointF(x, y); haveKey = true; }
          else if (!npq_skin_drag(f->app(), c.x(), c.y()) && !npq_skin_control(f->app(), c.x(), c.y()) && !npq_hover_control(f->app(), c.x(), c.y()) && !haveBody) { body = QPointF(x, y); haveBody = true; }
        }
      CHECK(haveGlass && haveKey && haveBody, "the face has no display, key or body point to test (%d %d %d)", haveGlass, haveKey, haveBody);
      CHECK(f->dragStartsMove(glass), "a press on the display glass does not move the window");
      CHECK(!f->dragStartsMove(key), "a press on a key moves the window");
      CHECK(!f->dragStartsMove(body), "a press on the body moves the window while the menu bar shows");
      f->setDragAnywhere(true);
      CHECK(f->dragStartsMove(body) && f->dragStartsMove(glass) && !f->dragStartsMove(key), "with no menu bar the body does not move the window, or a key does");
      pm.setOptionForTest(NPQ_OPT_MENU, false);
      CHECK(!pm.menuBar()->isVisible() && pm.face()->dragStartsMove(body), "hiding the menu bar did not make the body hold the window");
      pm.setOptionForTest(NPQ_OPT_MENU, true);
    }
    // Item: every mark that belongs to one calculator follows the calculator that is open, read when it changes (the menu
    // is not opened here, so nothing refreshes it lazily): Compact, Select skin and Variant.
    {
      QString withCompact, without;
      for (size_t i = 0; i < count && (withCompact.isEmpty() || without.isEmpty()); i++) {
        npq_app *probe = npq_open(npq_catalog_item(i)->path);
        if (!probe) continue;
        const QString path = QString::fromUtf8(npq_catalog_item(i)->path);
        if (npq_has_compact(probe)) { if (withCompact.isEmpty()) withCompact = path; }
        else if (without.isEmpty()) without = path;
        npq_close(probe);
      }
      auto marked = [](QMenu *menu) {
        int n = 0;
        for (QAction *a : menu->actions()) if (a->isChecked()) n++;
        return n;
      };
      if (!withCompact.isEmpty() && !without.isEmpty()) {
        npq::MainWindow mm(root);
        mm.show();
        mm.openDocument(withCompact);
        QApplication::processEvents();
        QAction *compact = mm.compactAction();
        CHECK(compact && compact->isVisible() && !compact->isChecked(), "Compact is not offered, or is marked, on a calculator that is not compact");
        mm.toggleCompact();
        CHECK(compact && compact->isChecked(), "Compact is not marked after it was chosen");
        mm.openDocument(withCompact);   // the calculator is opened again: Compact is its own, and kept
        QApplication::processEvents();
        CHECK(compact && compact->isVisible() && compact->isChecked(), "Compact is not kept after the calculator was opened again");
        mm.openDocument(without);
        QApplication::processEvents();
        CHECK(compact && !compact->isVisible(), "Compact is offered for a calculator that has none");
        mm.openDocument(withCompact);
        QApplication::processEvents();
        CHECK(compact && compact->isVisible() && compact->isChecked(), "Compact is not kept after coming back to a calculator");
        mm.toggleCompact();
        CHECK(compact && !compact->isChecked(), "Compact is still marked after it was turned off");
      } else std::printf("note: no pair of calculators with and without Compact; its mark was not exercised\n");
      // A Classic in landscape and Compact fills its window: no black row or column where
      // rounding left the face a pixel short of it.
      for (const char *id : {"35", "45", "55", "65", "67"}) {
        const QString kmlOf = pathOf(count, (std::string(id) + "-adaptive").c_str());
        npq::MainWindow cw(root);
        CHECK(!kmlOf.isEmpty() && cw.openDocument(kmlOf), "HP-%s did not open", id);
        if (!cw.face()->app()) continue;
        cw.show();
        QApplication::processEvents();
        if (npq_shown_orientation(cw.face()->app()) != 'L') cw.rotateOrientation();
        QApplication::processEvents();
        if (!npq_compact(cw.face()->app())) cw.toggleCompact();
        QApplication::processEvents();
        CHECK(npq_compact(cw.face()->app()) && npq_shown_orientation(cw.face()->app()) == 'L', "HP-%s is not landscape and Compact", id);
        QApplication::processEvents();
        const QSize design = cw.face()->designSize();
        int bad = 0;
        QString first;
        for (int width = 500; width <= 760; width += 7) {
          // A pixel either side of the exact height, as a window manager may round it.
          const int height = int(design.height() * double(width) / design.width() + .5) + (width / 7) % 3 - 1;
          cw.resize(width + cw.width() - cw.face()->width(), height + cw.height() - cw.face()->height());
          QApplication::processEvents();
          const QImage shot = cw.face()->QWidget::grab().toImage();
          const char *shots = std::getenv("NPQ_UI_SHOTS");   // to look at
          if (shots && width == 521) shot.save(QString("%1/compact-%2.png").arg(shots, id));
          int bottom = 0, right = 0;
          for (int x = 0; x < shot.width(); x++) bottom += qGray(shot.pixel(x, shot.height() - 1)) < 8;
          for (int y = 0; y < shot.height(); y++) right += qGray(shot.pixel(shot.width() - 1, y)) < 8;
          if (bottom > shot.width() / 2 || right > shot.height() / 2) {
            if (!bad++) first = QString("%1x%2: %3 black along the bottom, %4 down the right").arg(shot.width()).arg(shot.height()).arg(bottom).arg(right);
          }
        }
        CHECK(!bad, "HP-%s landscape Compact shows a black line at %d window sizes (%s)", id, bad, qPrintable(first));
        cw.toggleCompact();   // leave the setting as it was
        QApplication::processEvents();
      }
      // Select skin and Variant: the mark is on what the calculator now shows, for each calculator in turn.
      QStringList firsts;
      for (const char *id : {"15c", "41cv", "67"}) {
        for (size_t i = 0; i < count; i++) {
          const QString path = QString::fromUtf8(npq_catalog_item(i)->path);
          if (path.endsWith(QString("/%1/%1.kml").arg(id))) { firsts << path; break; }
        }
      }
      if (firsts.size() == 3) {
        npq::MainWindow sm(root);
        sm.show();
        for (int round = 0; round < 2; round++)
          for (const QString &path : firsts) {
            sm.openDocument(path);
            QApplication::processEvents();
            const int skinMarks = marked(sm.skinMenuForTest()), variantMarks = marked(sm.variantMenuForTest());
            CHECK(skinMarks == 0, "Select skin has %d marks for stock %s (Default is the adaptive face)", skinMarks, qPrintable(path));
            CHECK(variantMarks <= 1, "Variant has %d marks for %s", variantMarks, qPrintable(path));
            for (QAction *a : sm.skinMenuForTest()->actions())
              if (a->isChecked()) CHECK(false, "the mark of Select skin is on '%s' for stock %s", qPrintable(a->text()), qPrintable(path));
            const QString model = path.section('/', -2, -2);
            const QString adaptive = path;
            QString defaultFace = adaptive;
            defaultFace.replace("/" + model + "/" + model + ".kml", "/" + model + "-adaptive/" + model + ".kml");
            if (QFileInfo::exists(defaultFace) && defaultFace != path) {
              sm.openDocument(defaultFace);
              QApplication::processEvents();
              const int defaultMarks = marked(sm.skinMenuForTest());
              CHECK(defaultMarks == 1, "Select skin has %d marks for %s", defaultMarks, qPrintable(defaultFace));
              for (QAction *a : sm.skinMenuForTest()->actions())
                if (a->isChecked()) CHECK(a->text().startsWith("Default"), "the mark of Select skin is on '%s' for %s", qPrintable(a->text()), qPrintable(defaultFace));
            }
          }
      }
    }
    // Compact and Variant resize the window to the new face, as Rotate does.
    {
      QString compact;
      for (size_t i = 0; i < count && compact.isEmpty(); i++) {
        npq_app *probe = npq_open(npq_catalog_item(i)->path);
        if (probe && npq_has_compact(probe)) compact = QString::fromUtf8(npq_catalog_item(i)->path);
        if (probe) npq_close(probe);
      }
      if (compact.isEmpty()) std::printf("note: no calculator here has Compact; the window's following it was not exercised\n");
      else {
        npq::MainWindow cm(root);
        cm.show();
        cm.openDocument(compact);
        QApplication::processEvents();
        const QSize before = cm.face()->designSize();
        cm.toggleCompact();
        QApplication::processEvents();
        const QSize after = cm.face()->designSize();
        CHECK(after != before, "Compact did not change the face's shape");
        if (after != before) {
          const double have = double(cm.face()->width()) / cm.face()->height(), want = double(after.width()) / after.height();
          CHECK(std::abs(have - want) / want < 0.03, "after Compact the face is %.3f wide for its height, not %.3f", have, want);
        }
        cm.toggleCompact();
        QApplication::processEvents();
        CHECK(cm.face()->designSize() == before, "Compact did not come back");
        const double back = double(cm.face()->width()) / cm.face()->height(), orig = double(before.width()) / before.height();
        CHECK(std::abs(back - orig) / orig < 0.03, "after Compact is off the face is %.3f wide for its height, not %.3f", back, orig);
      }
      // A skin with another shape (the 15C's adaptive one) takes the window with it.
      npq::MainWindow vm(root);
      vm.show();
      vm.openDocument(fifteen);
      QApplication::processEvents();
      QString other;
      for (size_t i = 0; i < count && other.isEmpty(); i++) {
        const QString path = QString::fromUtf8(npq_catalog_item(i)->path);
        if (path != fifteen && path.contains("/15c") && path.endsWith("/15c.kml") && !path.contains("-landscape")) other = path;
      }
      if (!other.isEmpty()) {
        vm.chooseSkinForTest(other);
        wait(600);   // the window follows the new shape once its resize has settled
        const QSize d = vm.face()->designSize();
        const double have = double(vm.face()->width()) / vm.face()->height(), want = double(d.width()) / d.height();
        CHECK(std::abs(have - want) / want < 0.05, "after choosing another skin the face is %.3f wide for its height, not %.3f", have, want);
      }
    }
    // Tools > Stack and Registers: the stack, flags and registers are read from the calculator and written back in Edit Mode.
    {
      pm.openDocument(fifteen);
      run(pm.face(), 0.3);
      tapOn(pm.face());   // ON
      QAction *tool = pm.action("Stack and Registers...");
      CHECK(tool && tool->isVisible() && tool->isEnabled(), "Stack and Registers is missing for the HP-15C");
      if (tool) tool->trigger();
      npq::StackWindow *sw = pm.stackWindow();
      CHECK(sw && sw->isVisible(), "the Stack and Registers window did not open");
      if (sw) {
        CHECK(sw->stackLabels().contains("X") && sw->stackLabels().contains("Y"), "no X and Y rows");
        CHECK(sw->flagCount() >= 6 && sw->registerCount() >= 20, "%d flags, %d registers", sw->flagCount(), sw->registerCount());
        CHECK(sw->registersGapRight() > -100000 && sw->registersGapRight() >= 0, "the registers are not to the right of the stack (gap %d)", sw->registersGapRight());
        CHECK(!sw->setStack("X", "42").isEmpty(), "a stack value was set with Edit Mode off");
        sw->setEditMode(true);
        { const QString m = sw->setStack("X", "42"); CHECK(m.isEmpty(), "setting X failed: %s", qPrintable(m)); }
        CHECK(sw->stackValue("X").contains("42"), "X shows '%s' after setting 42", qPrintable(sw->stackValue("X")));
        CHECK(display(pm.face()).contains("42"), "the calculator's display is '%s' after X was set to 42", qPrintable(display(pm.face())));
        CHECK(sw->setStack("X", "not a number").size() > 0, "a bad value was accepted");
        CHECK(sw->setRegister("R3", "7.5").isEmpty() && sw->registerValue("R3").contains("7.5"), "setting R3 failed: '%s'", qPrintable(sw->registerValue("R3")));
        const bool was = sw->flagChecked("1");
        CHECK(sw->setFlag("1", !was).isEmpty() && sw->flagChecked("1") == !was, "flag 1 did not change");
        CHECK(sw->setFlag("1", was).isEmpty() && sw->flagChecked("1") == was, "flag 1 did not change back");
        CHECK(sw->clipboardText().contains("R3") && sw->clipboardText().contains("7.5"), "the clipboard text lacks the register");
        if (const char *shots = std::getenv("NPQ_UI_SHOTS")) sw->grab().save(QString("%1/stack.png").arg(shots));
        // The HP-15C's matrices come as M and E records; the grid shows them and an element is written back.
        sw->applyReport("S\tX\t1\nF\t0\t0\nM\t2\tA 2x2\nE\ta1,1\t1\nE\ta1,2\t2\nE\ta2,1\t3\nE\ta2,2\t4\n", "1111111");
        if (const char *shots = std::getenv("NPQ_UI_SHOTS")) sw->grab().save(QString("%1/stack-matrix.png").arg(shots));
        CHECK(sw->matrixCount() == 1 && sw->matrixCell(0, 1, 0) == "3" && sw->matrixCell(0, 0, 1) == "2", "the matrix grid is wrong");
      }
    }
    // The pointer: a hand over a key, the power switch slides (a click does nothing), the right-click menus,
    // About's credit, and the window keeping the face's proportions.
    {
      QString thirty5;
      for (size_t i = 0; i < count; i++) {
        const QString path = QString::fromUtf8(npq_catalog_item(i)->path);
        if (thirty5Face(path) && thirty5.isEmpty()) thirty5 = path;
      }
      npq::MainWindow pw(root);
      pw.show();
      pw.openDocument(thirty5);
      QApplication::processEvents();
      npq_app *a = pw.face()->app();
      CHECK(a != nullptr, "the HP-35 did not open");
      if (a) {
        QWidget *face = pw.face();
        auto widgetPoint = [&](double cx, double cy) { return QPointF(cx * face->width() / npq_width(a), cy * face->height() / npq_height(a)); };
        auto send = [&](QEvent::Type type, const QPointF &p, Qt::MouseButton button, Qt::MouseButtons buttons) {
          QMouseEvent e(type, p, face->mapToGlobal(p), button, buttons, Qt::NoModifier);
          QApplication::sendEvent(face, &e);
        };
        int sx = -1, sy = -1, found = -1;
        for (int y = 0; y < npq_height(a) && found < 0; y += 3)
          for (int x = 0; x < npq_width(a) && found < 0; x += 3) { found = npq_power_switch_at(a, x, y); sx = x; sy = y; }
        CHECK(found >= 0, "the HP-35's power switch was not found");
        int rx = 0, ry = 0, rw = 0, rh = 0;
        if (found >= 0 && npq_switch_rect(a, found, &rx, &ry, &rw, &rh)) {
          // The hand over the switch, the arrow away from every control.
          send(QEvent::MouseMove, widgetPoint(sx, sy), Qt::NoButton, Qt::NoButton);
          CHECK(face->cursor().shape() == Qt::PointingHandCursor, "no hand over the switch");
          send(QEvent::MouseMove, widgetPoint(2, 2), Qt::NoButton, Qt::NoButton);
          CHECK(face->cursor().shape() == Qt::ArrowCursor, "no arrow away from the controls");
          int before = -1, after = -1;
          npq_switch_position(a, found, &before);
          const double cy = ry + rh / 2.0, left = rx + rw * 0.2, right = rx + rw * 0.8, mid = rx + rw / 2.0;
          // A click on one side does nothing.
          send(QEvent::MouseButtonPress, widgetPoint(left, cy), Qt::LeftButton, Qt::LeftButton);
          send(QEvent::MouseButtonRelease, widgetPoint(left, cy), Qt::LeftButton, Qt::NoButton);
          npq_switch_position(a, found, &after);
          CHECK(after == before, "a click moved the power switch (%d -> %d)", before, after);
          // A slide across the middle moves it, one way and back.
          auto slide = [&](double from, double to) {
            send(QEvent::MouseButtonPress, widgetPoint(from, cy), Qt::LeftButton, Qt::LeftButton);
            for (int i = 1; i <= 8; i++)
              send(QEvent::MouseMove, widgetPoint(from + (to - from) * i / 8.0, cy), Qt::NoButton, Qt::LeftButton);
            send(QEvent::MouseButtonRelease, widgetPoint(to, cy), Qt::LeftButton, Qt::NoButton);
            QApplication::processEvents();
          };
          slide(left, right);
          int p1 = -1;
          npq_switch_position(a, found, &p1);
          slide(right, left);
          int p2 = -1;
          npq_switch_position(a, found, &p2);
          CHECK(p1 != p2, "sliding the power switch both ways left it in the same place (%d, %d)", p1, p2);
          CHECK(p1 != before || p2 != before, "sliding the power switch changed nothing");
          (void)mid;
        }
        // Right-click: the menus away from the keys, nothing on a key.
        int menusAsked = 0;
        QObject::connect(pw.face(), &npq::FaceWidget::contextMenuAt, [&](const QPoint &) { menusAsked++; });
        QTimer::singleShot(150, [] { if (QWidget *p = QApplication::activePopupWidget()) p->close(); });
        QContextMenuEvent away(QContextMenuEvent::Mouse, QPoint(2, 2), face->mapToGlobal(QPoint(2, 2)));
        QApplication::sendEvent(face, &away);
        CHECK(menusAsked == 1, "a right-click away from the keys did not ask for the menus (%d)", menusAsked);
        const QStringList titles = pw.contextMenuTitles();
        CHECK(titles.contains("File") && titles.contains("Edit") && titles.contains("View") && titles.contains("Help"),
              "the right-click menus are %s", qPrintable(titles.join(", ")));
        QContextMenuEvent onSwitch(QContextMenuEvent::Mouse, widgetPoint(sx, sy).toPoint(), face->mapToGlobal(widgetPoint(sx, sy).toPoint()));
        QApplication::sendEvent(face, &onSwitch);
        CHECK(menusAsked == 1, "a right-click on a control opened the menus");
      }
      CHECK(pw.aboutText().contains("Qt front end") && !pw.aboutText().contains("Win32"), "About names the wrong front end: %s", qPrintable(pw.aboutText()));
      CHECK(!pw.aboutText().contains("CIAAW") && !pw.aboutText().contains("Open Government Licence") && !pw.aboutText().contains("New code of"), "About holds license notes: %s", qPrintable(pw.aboutText()));
      CHECK(pw.aboutText().contains("Eric Rechlin"), "About lacks the credit for Nonpareil+: %s", qPrintable(pw.aboutText()));
    }
    checkProportions(root, thirty5Path(count));
    {
      QString adaptive;
      for (size_t i = 0; i < count && adaptive.isEmpty(); i++) { const QString path = QString::fromUtf8(npq_catalog_item(i)->path); if (path.endsWith("/15c-adaptive/15c.kml")) adaptive = path; }
      CHECK(!adaptive.isEmpty(), "no adaptive HP-15C face to test free resizing with");
      if (!adaptive.isEmpty()) { checkLateRestore(root, adaptive); checkFreeResize(root, adaptive); checkStretchedResize(root, adaptive); }
      checkSkinKeepsEdits(root);
      checkResetStays(root);
      checkFirmwareMenu(root);
      checkFirmwareSaves(root);
      checkTypedTextKept(root);
      checkBlankCard(root);
      checkReadCard(root);
      checkWand(root);
      checkProgramMemoryFollows(root);
      if (!adaptive.isEmpty()) checkWindowItems(root, fifteen, adaptive, thirty5Path(count));
      if (!adaptive.isEmpty()) checkShape(root, fifteen, adaptive, thirty5Path(count));
      checkPanamatikKeys(root);
      checkDebuggerMenus(root);
      checkComplexRegisters(root);
      checkSettings(root);
      checkSettingsDialog(root);
    }
    // The HP-41's File entries are hidden for a calculator that is not one.
    for (const char *entry : {"New HP-41 Session...", "Import V41 Configuration...", "Export V41 Configuration...",
                              "Import HP-41 DM41 Dump...", "Export HP-41 DM41 Dump..."}) {
      QAction *a = pm.action(entry);
      CHECK(a && !a->isVisible(), "File > %s is shown for an HP-15C", entry);
    }
    // File > Select skin, View > Variant, Rotate Orientation and Lock Orientation.
    {
      QAction *skin = pm.action("Select skin");
      QAction *variant = pm.action("Variant");
      CHECK(skin && skin->menu() && variant && variant->menu(), "Select skin or Variant is missing");
      if (skin && variant) {
        emit skin->menu()->aboutToShow();
        emit variant->menu()->aboutToShow();
        auto find = [](QMenu *m, const QString &text) -> QAction * {
          for (QAction *a : m->actions()) if (a->text() == text) return a;
          return nullptr;
        };
        CHECK(find(skin->menu(), "Browse...") != nullptr, "Select skin has no Browse...");
        QAction *def = nullptr;
        for (QAction *a : skin->menu()->actions()) if (a->text().startsWith("Default")) def = a;
        CHECK(def && def->isChecked(), "the Default skin is not marked as the one shown");
        QAction *dm = find(variant->menu(), "DM Style");
        CHECK(dm && find(variant->menu(), "Default") && find(variant->menu(), "Default")->isChecked(), "the variants are not listed");
        if (dm) {
          dm->trigger();
          run(pm.face(), 0.2);
          QSettings &remembered = npq::settings();
          CHECK(remembered.value("variant/15c").toString() == "15c-dmstyle", "the variant was not remembered: '%s'",
                qPrintable(remembered.value("variant/15c").toString()));
          emit variant->menu()->aboutToShow();
          CHECK(find(variant->menu(), "DM Style")->isChecked(), "the variant shown is not marked");
          // Choosing the calculator again from the list opens the remembered variant.
          npq::MainWindow again(root);
          again.show();
          again.action("Choose Calculator")->menu();   // the list is built by the constructor
          QAction *entry = nullptr;
          for (QAction *a : again.action("Choose Calculator")->menu()->actions()) if (a->text().contains("15C")) entry = a;
          if (entry) { entry->trigger(); emit again.action("Variant")->menu()->aboutToShow();
                       CHECK(find(again.action("Variant")->menu(), "DM Style")->isChecked(), "Choose Calculator did not open the remembered variant"); }
          emit variant->menu()->aboutToShow();
          find(variant->menu(), "Default")->trigger();
          CHECK(remembered.value("variant/15c").toString().isEmpty(), "the default face did not clear the remembered variant");
        }
      }
      // Rotate turns an adaptive face in place; Lock keeps the face shown, and Rotate then moves the lock.
      pm.openDocument(fifteen);
      QApplication::processEvents();
      CHECK(npq_has_alt_face(pm.face()->app()), "the HP-15C should have two orientations");
      auto portrait = [&] { return pm.face()->height() > pm.face()->width(); };
      const bool before = portrait();
      pm.rotateOrientation();
      QApplication::processEvents();
      CHECK(portrait() != before, "Rotate did not turn the face (%dx%d)", pm.face()->width(), pm.face()->height());
      pm.rotateOrientation();
      QApplication::processEvents();
      CHECK(portrait() == before, "Rotate twice did not return the face");
      QAction *lock = pm.action("Lock Orientation");
      CHECK(lock && lock->isCheckable() && !lock->isChecked(), "Lock Orientation is missing or already on");
      if (lock) {
        lock->trigger();
        CHECK(lock->isChecked() && npq_orientation_lock(pm.face()->app()) == (before ? 'P' : 'L'), "Lock did not take the face shown");
        pm.rotateOrientation();
        QApplication::processEvents();
        CHECK(portrait() != before && npq_orientation_lock(pm.face()->app()) == (before ? 'L' : 'P'), "Rotate with the lock on did not move the lock");
        npq::MainWindow reopened(root);   // the lock is remembered for the model
        reopened.show();
        reopened.openDocument(fifteen);
        CHECK(npq_orientation_lock(reopened.face()->app()) != 0, "the orientation lock was not remembered");
        lock->trigger();
        CHECK(!lock->isChecked() && !npq_orientation_lock(pm.face()->app()), "Lock did not turn off");
      }
      // Rotate on a maximized window leaves it maximized: the face turns inside it, whole and in its own proportions.
      {
        npq::MainWindow mx(root);
        mx.showMaximized();
        mx.openDocument(fifteen);
        QElapsedTimer wait;
        wait.start();
        while (wait.elapsed() < 400) { QApplication::processEvents(); QThread::msleep(10); }
        if (!mx.isMaximized()) std::printf("note: this platform did not maximize the window; Rotate on a maximized window was not exercised\n");
        else {
          const QSize before = mx.size();
          const char shown = npq_shown_orientation(mx.face()->app());
          mx.rotateOrientation();
          wait.restart();
          while (wait.elapsed() < 400) { QApplication::processEvents(); QThread::msleep(10); }
          CHECK(mx.isMaximized() && mx.size() == before, "Rotate on a maximized window changed it (maximized %d, %dx%d, was %dx%d)", mx.isMaximized(), mx.width(), mx.height(), before.width(), before.height());
          CHECK(npq_shown_orientation(mx.face()->app()) != shown, "Rotate on a maximized window did not turn the face");
          const QSize design = mx.face()->designSize();
          const QRect box = mx.face()->faceRect(), all(QPoint(0, 0), mx.face()->size());
          CHECK(all.contains(box) && !design.isEmpty(), "the turned face (%d,%d %dx%d) is not inside the window part %dx%d", box.x(), box.y(), box.width(), box.height(), all.width(), all.height());
          CHECK(std::abs(double(box.width()) / box.height() - double(design.width()) / design.height()) < 0.03, "the turned face %dx%d is not in its proportions %dx%d", box.width(), box.height(), design.width(), design.height());
          CHECK(box.width() >= all.width() - 2 || box.height() >= all.height() - 2, "the turned face is not as large as the maximized window allows (%dx%d in %dx%d)", box.width(), box.height(), all.width(), all.height());
          mx.rotateOrientation();
          wait.restart();
          while (wait.elapsed() < 300) { QApplication::processEvents(); QThread::msleep(10); }
          CHECK(mx.isMaximized() && npq_shown_orientation(mx.face()->app()) == shown, "Rotate twice on a maximized window did not come back");
        }
      }
    }
    // The orientation last shown comes back per calculator: turned with Rotate, another calculator opened, and back.
    {
      QSettings &kept = npq::settings();
      kept.remove("shownOrientation/15c");
      kept.remove("orientationLock/15c");
      kept.sync();
      QString other35;
      for (size_t i = 0; i < count; i++) {
        const QString path = QString::fromUtf8(npq_catalog_item(i)->path);
        if (thirty5Face(path) && other35.isEmpty()) other35 = path;
      }
      auto wait = [](int ms) { QElapsedTimer t; t.start(); while (t.elapsed() < ms) { QApplication::processEvents(); QThread::msleep(10); } };
      npq::MainWindow om(root);
      om.show();
      om.openDocument(fifteen);
      wait(300);
      const char standard = npq_shown_orientation(om.face()->app());
      const char turned = standard == 'L' ? 'P' : 'L';
      om.rotateOrientation();
      wait(500);   // the resize ends, and the orientation is kept
      CHECK(npq_shown_orientation(om.face()->app()) == turned, "Rotate did not turn the HP-15C");
      CHECK(kept.value("shownOrientation/15c").toString() == QString(QChar(turned)), "the orientation shown was not remembered");
      om.openDocument(other35);
      wait(200);
      om.openDocument(fifteen);
      wait(300);
      CHECK(npq_shown_orientation(om.face()->app()) == turned, "the HP-15C did not come back as it was turned (%c)", npq_shown_orientation(om.face()->app()));
      CHECK((om.face()->height() > om.face()->width()) == (turned == 'P'), "the window is not shaped for the remembered orientation (%dx%d)", om.face()->width(), om.face()->height());
      npq::MainWindow again(root);   // and in a new window, after the first one is gone
      again.show();
      again.openDocument(fifteen);
      wait(300);
      CHECK(npq_shown_orientation(again.face()->app()) == turned, "a new window did not open the HP-15C as it was turned");
      // A saved lock wins over the orientation last shown.
      kept.setValue("orientationLock/15c", QString(QChar(standard)));
      kept.sync();
      npq::MainWindow locked(root);
      locked.show();
      locked.openDocument(fifteen);
      wait(300);
      CHECK(npq_shown_orientation(locked.face()->app()) == standard, "the lock did not win over the remembered orientation");
      kept.remove("orientationLock/15c");
      kept.remove("shownOrientation/15c");
      kept.sync();
    }
    // Tools > Printer Paper and its exports, for a calculator with a printer; hidden for one without.
    {
      for (const char *entry : {"Printer Paper", "Export Printer Paper...", "Copy Printer Paper as Text",
                                "Save Printer Paper as Text...", "Clear Printer Paper", "82143A Printer Mode"}) {
        QAction *a = pm.action(entry);
        CHECK(a && !a->isVisible(), "Tools > %s is shown for an HP-15C", entry);
      }
      QString nineteen;
      for (size_t i = 0; i < count; i++) {
        const QString path = QString::fromUtf8(npq_catalog_item(i)->path);
        if ((path.endsWith("/19c/19c.kml") || path.endsWith("/19c-adaptive/19c.kml")) && nineteen.isEmpty()) nineteen = path;
      }
      CHECK(!nineteen.isEmpty(), "no HP-19C in the catalog");
      {   // The HP-97 prints on its faceplate: its own paper is drawn in the HP printer font, or as dots when that is chosen.
        QString ninetySeven;
        for (size_t i = 0; i < count; i++) {
          const QString path = QString::fromUtf8(npq_catalog_item(i)->path);
          if ((path.endsWith("/97/97.kml") || path.endsWith("/97-adaptive/97.kml")) && ninetySeven.isEmpty()) ninetySeven = path;
        }
        CHECK(!ninetySeven.isEmpty(), "no HP-97 in the catalog");
        if (!ninetySeven.isEmpty()) {
          npq::MainWindow m97(root);
          m97.show();
          m97.openDocument(ninetySeven);
          QApplication::processEvents();
          npq_app *a97 = m97.face()->app();
          bool decodes = false;
          QTemporaryDir dir97;
          const uchar eight[5] = {0x36, 0x49, 0x49, 0x49, 0x36};
          for (int shift = 0; shift < 3 && !decodes; shift++) {
            QByteArray columns(168 * 4, 0);
            for (int line = 0; line < 4; line++)
              for (int c = 0; c < 6; c++)
                for (int k = 0; k < 5; k++) columns[line * 168 + c * 7 + 2 + k] = char(eight[k] << shift);
            QFile f(dir97.path() + "/t.paper");
            CHECK(f.open(QIODevice::WriteOnly), "cannot prepare the paper tape");
            f.write(columns);
            f.close();
            npq_paper_file(a97, (dir97.path() + "/t.paper").toUtf8().constData(), false);
            npq_paper_cell cells[24];
            const int n = npq_paper_cells(a97, 0, cells, 24);
            for (int j = 0; j < n; j++) decodes |= cells[j].glyph && cells[j].glyph != ' ';
          }
          CHECK(decodes, "no pattern the HP-97 reads as text was found");
          int rect[4], rows = 0;
          double first = 0;
          const bool facePaper = npq_face_paper(a97, rect, &rows, &first) && rows > 0;
          if (!facePaper) std::printf("note: this HP-97 face draws a moving printhead; the still paper rectangle was not compared\n");
          else CHECK(facePaper, "the HP-97's paper is not reported as on its face");
          if (decodes && facePaper) {
            auto paperPixels = [&](bool font) {
              m97.setPaperFont(font, false);
              QApplication::processEvents();
              const QImage shot = static_cast<QWidget *>(m97.face())->grab().toImage();   // what the face paints, with the font's paper over the dots
              const double sx = shot.width() / double(npq_width(a97)), sy = shot.height() / double(npq_height(a97));
              return shot.copy(int(rect[0] * sx), int(rect[1] * sy), int(rect[2] * sx), int(rect[3] * sy));
            };
            const QImage withFont = paperPixels(true), withDots = paperPixels(false);
            CHECK(withFont != withDots, "the HP-97's own paper looks the same in the font and in dots");
            int dark = 0;
            for (int y = 0; y < withFont.height(); y++) for (int x = 0; x < withFont.width(); x++) dark += qGray(withFont.pixel(x, y)) < 128;
            CHECK(dark > 20, "the HP-97's paper in the font shows no ink (%d)", dark);
            m97.setPaperFont(true, false);
          }
        }
      }
      if (!nineteen.isEmpty()) {
        npq::MainWindow pp(root);
        pp.show();
        pp.openDocument(nineteen);
        QApplication::processEvents();
        for (const char *entry : {"Printer Paper", "Export Printer Paper...", "Copy Printer Paper as Text",
                                  "Save Printer Paper as Text...", "Clear Printer Paper"}) {
          QAction *a = pp.action(entry);
          CHECK(a && a->isVisible() && a->isEnabled(), "Tools > %s is not offered for an HP-19C", entry);
        }
        npq_app *a = pp.face()->app();
        QTemporaryDir files;
        const QString roll = files.path() + "/roll.paper";
        {
          QFile f(roll);
          CHECK(f.open(QIODevice::WriteOnly), "cannot prepare the roll");
          for (int line = 0; line < 6; line++) {
            QByteArray columns(168, 0);
            for (int x = 0; x < 168; x++) columns[x] = char((x + line) % 3 == 0 ? 0x7e : 0x00);
            f.write(columns);
          }
        }
        CHECK(npq_paper_file(a, roll.toUtf8().constData(), false) && npq_paper_lines(a) == 6, "the paper roll was not loaded");
        pp.showPaper();
        npq::PaperWindow *window = pp.paperWindow();
        CHECK(window && window->isVisible(), "no Printer Paper window");
        if (window) {
          QApplication::processEvents();
          CHECK(window->inkPixels() > 0, "the Printer Paper window shows no dots");
          window->resize(420, 160);   // shorter than the roll: it scrolls, to the end
          QApplication::processEvents();
          CHECK(window->scrollMax() > 0, "a roll longer than the window has nothing to scroll");
        }
        // The HP printer font: a line the printer's character set decodes (the digit 8 as a 5x7 pattern, in one of the row alignments the
        // HP-19C's generator may use) is drawn in the font; the same paper in dot matrix is not. The font is the default for this printer.
        {
          const uchar eight[5] = {0x36, 0x49, 0x49, 0x49, 0x36};
          QByteArray text;
          for (int shift = 0; shift < 3 && text.isEmpty(); shift++) {
            QByteArray columns(168 * 3, 0);
            for (int line = 0; line < 3; line++)
              for (int c = 0; c < 3; c++)   // three cells of the digit on each line
                for (int k = 0; k < 5; k++) columns[line * 168 + c * 7 + 2 + k] = char(eight[k] << shift);
            QFile f(files.path() + "/text.paper");
            CHECK(f.open(QIODevice::WriteOnly), "cannot prepare the paper tape");
            f.write(columns);
            f.close();
            npq_paper_file(a, (files.path() + "/text.paper").toUtf8().constData(), false);
            npq_paper_cell cells[24];
            const int n = npq_paper_cells(a, 0, cells, 24);
            for (int i = 0; i < n; i++) if (cells[i].glyph && cells[i].glyph != ' ') text = "found";
          }
          CHECK(!text.isEmpty(), "no pattern the HP-19C reads as text was found, so the font could not be tested");
          if (!text.isEmpty()) {
            CHECK(npq::MainWindow::paperFontDrawn(a), "the HP printer font is not the HP-19C's paper style by default");
            npq::PaperWindow *w2 = pp.paperWindow();
            if (w2) {
              w2->resize(420, 300);
              QApplication::processEvents();
              const int fontInk = w2->inkPixels();
              CHECK(fontInk > 0, "the Printer Paper window drew no text in the font");
              pp.setPaperFont(false, false);
              QApplication::processEvents();
              const int dotInk = w2->inkPixels();
              CHECK(dotInk > 0 && dotInk != fontInk, "the paper looks the same in the font (%d) and in dots (%d)", fontInk, dotInk);
              CHECK(!npq::MainWindow::paperFontDrawn(a), "dot matrix was chosen but the font is still drawn");
              pp.setPaperFont(true, false);
              QApplication::processEvents();
              CHECK(w2->inkPixels() == fontInk, "choosing the font again did not give the same picture");
              CHECK(pp.paperExport(files.path() + "/font.png"), "the paper in the font was not exported");
            }
          }
          npq_paper_file(a, roll.toUtf8().constData(), false);
        }
        CHECK(pp.paperExport(files.path() + "/paper.png") && QImage(files.path() + "/paper.png").width() > 0, "the paper was not exported as PNG");
        CHECK(pp.paperExport(files.path() + "/paper.pbm") && QFileInfo(files.path() + "/paper.pbm").size() > 0, "the paper was not exported as PBM");
        size_t length = 0;
        if (char *text = npq_paper_text(a, &length)) {
          npq_free(text);
          CHECK(pp.paperCopyText() && !QGuiApplication::clipboard()->text().isEmpty(), "the paper's text did not reach the clipboard");
          CHECK(pp.paperSaveText(files.path() + "/paper.txt") && QFileInfo(files.path() + "/paper.txt").size() > 0, "the paper's text was not saved");
        } else std::printf("note: the crafted paper has no text; the text exports were not exercised\n");
        CHECK(pp.tearPaper(false) && npq_paper_lines(a) == 0, "tearing the paper off left lines on it");
        if (window) { QApplication::processEvents(); CHECK(window->inkPixels() == 0, "the torn-off paper still shows dots"); }
      }
      // The card reader entries, on an HP-67; hidden for an HP-15C.
      for (const char *entry : {"Insert Card...", "Insert Blank Card", "Write to Card", "Label Card...", "Save Returned Card..."}) {
        QAction *a = pm.action(entry);
        CHECK(a && !a->isVisible(), "Tools > %s is shown for an HP-15C", entry);
      }
      {
        QString sixty7;
        for (size_t i = 0; i < count; i++) {
          const QString path = QString::fromUtf8(npq_catalog_item(i)->path);
          if ((path.endsWith("/67/67.kml") || path.endsWith("/67-adaptive/67.kml")) && sixty7.isEmpty()) sixty7 = path;
        }
        CHECK(!sixty7.isEmpty(), "no HP-67 in the catalog");
        if (!sixty7.isEmpty()) {
          npq::MainWindow cw(root);
          cw.show();
          cw.openDocument(sixty7);
          QApplication::processEvents();
          for (const char *entry : {"Insert Card...", "Insert Blank Card", "Write to Card", "Label Card...", "Save Returned Card..."}) {
            QAction *a = cw.action(entry);
            CHECK(a && a->isVisible(), "Tools > %s is not offered for an HP-67", entry);
          }
          npq_app *a = cw.face()->app();
          CHECK(!npq_card_present(a), "a card is on the band at the start");
          CHECK(cw.cardInsertBlank() && npq_card_present(a), "a blank card was not inserted");
          CHECK(cw.cardLabel("My card", {"one", "two", "three", "four", "five"}) &&
                    QString::fromUtf8(npq_card_field(a, 0)) == "My card" && QString::fromUtf8(npq_card_field(a, 4)) == "three",
                "the card was not labelled (%s)", npq_card_field(a, 0) ? npq_card_field(a, 0) : "no card");
          CHECK(!cw.cardLabel(QString(80, 'x'), {"", "", "", "", ""}) && QString::fromUtf8(npq_card_field(a, 0)) == "My card",
                "a title over the limit changed the label");
          CHECK(cw.cardLabel("My card", {"one\nmore", "two", "three", "four", "five"}) && QString::fromUtf8(npq_card_field(a, 2)) == "one\nmore",
                "a key label of two lines was not kept");
          QTemporaryDir cards;
          const QString saved = cards.path() + "/card.xml";
          if (cw.cardSave(saved)) {
            CHECK(QFileInfo(saved).size() > 0, "the saved card file is empty");
            npq::MainWindow cr(root);
            cr.show();
            cr.openDocument(sixty7);
            QApplication::processEvents();
            CHECK(cr.cardInsert(saved) && QString::fromUtf8(npq_card_field(cr.face()->app(), 0)) == "My card",
                  "the saved card did not come back with its label");
          } else std::printf("note: a blank card cannot be saved; the saved-card round trip uses a bundled card instead\n");
          // A card from a file: insert it, read its title, remove it, and Save Returned Card refuses when nothing came back.
          const QString bundled = QString::fromUtf8(NP_SOURCE_DIR) + "/pacs/cards-hp67-97-ul-biology/biology-01-2.xml";
          if (QFileInfo::exists(bundled)) {
            // The reader holds the blank card until it has been run through, so a card file goes into a fresh window.
            npq::MainWindow cf(root);
            cf.show();
            cf.openDocument(sixty7);
            QApplication::processEvents();
            a = cf.face()->app();
            CHECK(cf.cardInsert(bundled) && npq_card_present(a), "a card file was not inserted");
            CHECK(cf.cardLabel("From a file", {"a", "b", "c", "d", "e"}) && QString::fromUtf8(npq_card_field(a, 0)) == "From a file",
                  "a card from a file could not be labelled");
            CHECK(!cf.cardSave(cards.path() + "/none.xml") || QFileInfo(cards.path() + "/none.xml").size() > 0, "an empty card file was written");
          } else std::printf("note: no bundled card here; inserting a card from a file was not exercised\n");
        }
      }
      // Help > HP Documentation, and the display fonts in View.
      {
        QMenu *docs = pm.docsMenu();
        CHECK(docs != nullptr, "no HP Documentation menu");
        if (docs) {
          emit docs->aboutToShow();
          CHECK(!docs->actions().isEmpty(), "HP Documentation is empty for an HP-15C");
          for (QAction *a : docs->actions())
            if (!a->isSeparator() && !a->menu()) CHECK(!a->text().isEmpty(), "a documentation entry has no title");
        }
        CHECK(!pm.hp41FontMenu()->menuAction()->isVisible() || !pm.hp41FontMenu()->actions().isEmpty(), "the HP-41 font menu is empty");
        CHECK(pm.viewMenuHas("HP-41 Display Font") == false, "the HP-41 Display Font is offered for an HP-15C");
        if (!forty.isEmpty()) {
          npq::MainWindow f41(root);
          f41.show();
          f41.openDocument(forty);
          QApplication::processEvents();
          CHECK(f41.viewMenuHas("HP-41 Display Font"), "the HP-41 Display Font is not offered for an HP-41");
          QMenu *fonts = f41.hp41FontMenu();
          CHECK(fonts->actions().size() >= 2, "the HP-41 font menu lists %d fonts", int(fonts->actions().size()));
          if (fonts->actions().size() >= 2) {
            const int before = npq_hp41_font();
            QAction *other = fonts->actions().at(before == 0 ? 1 : 0);
            other->trigger();
            CHECK(npq_hp41_font() != before && other->isChecked(), "choosing another HP-41 font did not change it");
            fonts->actions().at(before)->trigger();   // put it back for the other tests
            CHECK(npq_hp41_font() == before, "the HP-41 font was not put back");
          }
        }
        QString big;
        for (size_t i = 0; i < count; i++) {
          const QString path = QString::fromUtf8(npq_catalog_item(i)->path);
          if (path.contains("/75c-large/") && big.isEmpty()) big = path;
        }
        CHECK(!big.isEmpty(), "no HP-75 Large Screen face in the catalog");
        if (!big.isEmpty()) {
          npq::MainWindow w75(root);
          w75.show();
          w75.openDocument(big);
          QApplication::processEvents();
          CHECK(w75.viewMenuHas("HP-75 Large Screen"), "HP-75 Large Screen is not offered on its face");
          QMenu *screen = w75.hp75ScreenMenu();
          npq_app *a = w75.face()->app();
          int sizes = 0;
          for (QAction *x : screen->actions()) if (x->data().isValid() && x->data().toInt() > 0) sizes++;
          CHECK(sizes >= 2, "the HP-75 screen lists %d sizes", sizes);
          QAction *other = nullptr;
          for (QAction *x : screen->actions()) if (x->data().isValid() && x->data().toInt() > 1) { other = x; break; }
          if (other) {
            other->trigger();
            CHECK(npq_hp75_size_choice(a) == other->data().toInt() && other->isChecked(), "choosing a screen size did not change it");
          }
          bool hints = npq_hp75_key_hints(a);
          for (QAction *x : screen->actions()) if (x->text() == "Show Key Hints") x->trigger();
          CHECK(npq_hp75_key_hints(a) != hints, "Key Hints did not toggle");
          // The fonts are a Font submenu, as on Windows, with the font in use checked.
          int fonts = 0, checked = 0;
          for (QAction *x : screen->actions())
            if (x->text() == "Font" && x->menu())
              for (QAction *f : x->menu()->actions()) { fonts++; checked += f->isChecked(); }
          CHECK(fonts >= 2 && checked == 1, "the Font submenu lists %d fonts, %d checked", fonts, checked);
          CHECK(!w75.viewMenuHas("HP-41 Display Font"), "the HP-41 font is offered on an HP-75");
        }
        CHECK(!pm.viewMenuHas("HP-75 Large Screen"), "HP-75 Large Screen is offered for an HP-15C");
      }
      // The HP-41's memory tools. The nut RAM editor also serves the Voyagers; the others are for the HP-41 only.
      for (const char *entry : {"HP-41 ROM Page View...", "HP-41 Module Information...", "HP-41 Memory Editor..."}) {
        QAction *a = pm.action(entry);
        CHECK(a && !a->isVisible(), "Tools > %s is shown for an HP-15C", entry);
      }
      CHECK(pm.action("Nut RAM Editor...") && pm.action("Nut RAM Editor...")->isVisible(), "Nut RAM Editor is not offered for an HP-15C");
      if (!forty.isEmpty()) {
        npq::MainWindow mt(root);
        mt.show();
        mt.openDocument(forty);
        QApplication::processEvents();
        for (const char *entry : {"Nut RAM Editor...", "HP-41 ROM Page View...", "HP-41 Module Information...", "HP-41 Memory Editor..."})
          CHECK(mt.action(entry) && mt.action(entry)->isVisible(), "Tools > %s is not offered for an HP-41", entry);
        mt.showMemoryTool(0);
        mt.showMemoryTool(1);
        auto *pages = static_cast<npq::ReportWindow *>(mt.memoryTool(0));
        auto *info = static_cast<npq::ReportWindow *>(mt.memoryTool(1));
        CHECK(pages && pages->text().size() > 40, "the ROM page view is empty");
        CHECK(info && info->text().size() > 40 && info->text() != pages->text(), "the module information is empty or the same as the ROM pages");
        mt.showMemoryTool(2);
        auto *nut = static_cast<npq::NutRamWindow *>(mt.memoryTool(2));
        CHECK(nut && nut->registerCount() > 100, "the nut RAM tree lists %d registers", nut ? nut->registerCount() : 0);
        if (nut && nut->registerCount() > 100) {
          const unsigned reg = nut->addresses().at(nut->registerCount() / 2);
          const QString why = nut->setRegister(reg, "0123456789ABCD");
          CHECK(why.isEmpty() && nut->bytesOf(reg).remove(' ').toUpper() == "0123456789ABCD", "register %x did not take its bytes (%s | %s)",
                reg, qPrintable(why), qPrintable(nut->bytesOf(reg)));
          CHECK(!nut->setRegister(reg, "not bytes").isEmpty(), "a bad byte string was accepted");
          // Groups start open; a run of empty registers starts closed, and what the user opens stays open when the tree is read again.
          CHECK(nut->groupCount() > 0, "the nut RAM tree has no groups");
          for (int g = 0; g < nut->groupCount(); g++) CHECK(nut->groupExpanded(g), "group %d of the nut RAM tree starts closed", g);
          CHECK(nut->runCount() > 0, "a fresh HP-41 has no run of empty registers in its nut RAM");
          for (int r = 0; r < nut->runCount(); r++) CHECK(!nut->runExpanded(r), "run %d of empty registers starts open", r);
          if (nut->runCount() > 0) {
            nut->setRunExpanded(0, true);
            nut->refresh();
            CHECK(nut->runExpanded(0), "a run the user opened closed again when the tree was read");
            CHECK(nut->runCount() < 2 || !nut->runExpanded(1), "reading the tree opened another run");
          }
        }
        mt.showMemoryTool(3);
        auto *edit = static_cast<npq::MemoryEditWindow *>(mt.memoryTool(3));
        if (edit) {
          quint64 v = 0;
          CHECK(edit->writeRegister(1, 0x0123456789ABCDULL).isEmpty() && edit->readRegister(1, &v).isEmpty() && v == 0x0123456789ABCDULL,
                "register 1 did not keep its value (%llx)", (unsigned long long)v);
          bool set = false;
          CHECK(edit->writeFlag(3, true).isEmpty() && edit->readFlag(3, &set).isEmpty() && set, "flag 3 did not stay set");
          CHECK(edit->writeFlag(3, false).isEmpty() && edit->readFlag(3, &set).isEmpty() && !set, "flag 3 did not clear");
          QString alpha;
          CHECK(edit->writeAlpha("HELLO").isEmpty() && edit->readAlpha(&alpha).isEmpty() && alpha == "HELLO", "alpha was '%s'", qPrintable(alpha));
          CHECK(!edit->readRegister(0xfffff, &v).isEmpty(), "a register out of range was read");
        }
      }
      // Tools > Program Library: the HP-15C is offered its book's programs; keying one in fills program memory.
      {
        CHECK(pm.action("Program Library...") && pm.action("Program Library...")->isVisible(), "Program Library is not offered for the HP-15C");
        pm.showProgramLibrary();
        npq::ProgramLibraryWindow *pl = pm.programLibrary();
        CHECK(pl && pl->isVisible(), "no Program Library window");
        if (pl && !pl->hasLibrary()) std::printf("note: no programs/library.xml beside the faces; the Program Library was not exercised\n");
        else if (pl) {
          CHECK(pl->bookCount() > 0 && pl->rowCount() > 0, "the HP-15C is offered %d books and %d programs", pl->bookCount(), pl->rowCount());
          const int mine = pl->bookCount();
          pl->setAllModels(true);
          CHECK(pl->bookCount() >= mine, "All models shows %d books, fewer than the HP-15C's %d", pl->bookCount(), mine);
          pl->setAllModels(false);
          CHECK(pl->bookCount() == mine, "the books did not come back after All models");
          const auto stepsInMemory = [&] {
            npq_pm *m = npq_pm_create();
            int n = 0;
            if (npq_pm_open(m, pm.face()->app(), 0)) n = npq_pm_rows(m);
            npq_pm_destroy(m);
            return n;
          };
          const int before = stepsInMemory();
          int picked = -1;
          for (int r = 0; r < pl->rowCount() && picked < 0; r++)
            if (pl->selectRow(r) && pl->planKind() == 1 /* NPQ_PROGRAM_CLEAR */) picked = r;
          CHECK(picked >= 0, "no program of the HP-15C's book can be keyed in");
          if (picked >= 0) {
            CHECK(pl->planText().contains("Clear program memory"), "the question is '%s'", qPrintable(pl->planText()));
            CHECK(pl->loadSelected(-1).isEmpty(), "Cancel loaded something");
            CHECK(stepsInMemory() == before, "Cancel changed program memory");
            const QString message = pl->loadSelected(1);
            CHECK(!message.isEmpty(), "keying a program in said nothing");
            CHECK(stepsInMemory() > before, "program memory has %d steps after the load (%d before): %s", stepsInMemory(), before, qPrintable(message));
          }
        }
      }
      // Tools > Program Debugger and Internal Debugger on the HP-15C: the listing, a breakpoint's mark, stepping, the registers.
      {
        CHECK(pm.action("Program Debugger...") && pm.action("Program Debugger...")->isVisible(), "Program Debugger is not offered for the HP-15C");
        CHECK(pm.action("Internal Debugger...") && pm.action("Internal Debugger...")->isVisible(), "Internal Debugger is not offered for the HP-15C");
        pm.showDebugger(true);
        npq::DebuggerWindow *pd = pm.debugger(true);
        CHECK(pd && pd->isVisible(), "no Program Debugger window");
        if (pd) {
          pd->refresh();
          CHECK(pd->rowCount() > 0, "the Program Debugger lists %d steps for the program in memory", pd->rowCount());
          checkProgramWindows(pm, "15c", false);
          if (pd->rowCount() > 1) {
            CHECK(pd->selectRow(1), "a step cannot be selected");
            CHECK(pd->commandEnabled(NPQ_DB_BREAKPOINT), "Breakpoint is not available on a selected step");
            const QString before = pd->rowText(1, 0);
            CHECK(pd->command(NPQ_DB_BREAKPOINT), "Breakpoint was refused");
            CHECK(pd->markerWidth() >= pd->markerNeeded(), "the marker column is %d px wide, the arrow and a breakpoint circle need %d", pd->markerWidth(), pd->markerNeeded());
            CHECK(pd->rowText(1, 0).contains(QString::fromUtf8("\xe2\x97\x8f")), "a set breakpoint is not the filled circle ('%s')", qPrintable(pd->rowText(1, 0)));
            CHECK(pd->rowText(1, 0) != before && !pd->rowText(1, 0).isEmpty(), "the step has no breakpoint mark ('%s')", qPrintable(pd->rowText(1, 0)));
            for (int i = 0; i < 3 && pd->rowText(1, 0) != before; i++) pd->command(NPQ_DB_BREAKPOINT);   // set, disabled, removed
            CHECK(pd->rowText(1, 0) == before, "the breakpoint mark did not go away again ('%s')", qPrintable(pd->rowText(1, 0)));
            // Started from the calculator's own R/S key, and from the debugger's Run, the program stops at a breakpoint.
            if (pd->rowCount() > 5) {
              CHECK(pd->selectRow(4) && pd->command(NPQ_DB_BREAKPOINT), "a breakpoint on step 5 was refused");
              press(pm.face(), Qt::Key_Space, " ", 0);   // R/S
              run(pm.face(), 2.0);
              pd->refresh();
              CHECK(pd->status().contains("Breakpoint hit") && pd->rowText(4, 0).contains(QString::fromUtf8("\xe2\x96\xb6")),
                    "R/S ran past the breakpoint on step 5: '%s' (step 5 row '%s')", qPrintable(pd->status()), qPrintable(pd->rowText(4, 0)));
              press(pm.face(), Qt::Key_Space, " ", 0);   // R/S again: goes on
              run(pm.face(), 0.5);
              pd->refresh();
              CHECK(!pd->status().contains("Breakpoint hit"), "R/S did not go on from the breakpoint: '%s'", qPrintable(pd->status()));
              press(pm.face(), Qt::Key_Space, " ", 0);   // stop it again
              run(pm.face(), 0.3);
            }
          }
        }
        QString classic;   // a Classics calculator is never asleep, so it can be stepped
        for (size_t i = 0; i < count && classic.isEmpty(); i++) {
          const QString path = QString::fromUtf8(npq_catalog_item(i)->path);
          if (thirty5Face(path)) classic = path;
        }
        npq::MainWindow dm(root);
        dm.show();
        dm.openDocument(classic.isEmpty() ? fifteen : classic);
        QApplication::processEvents();
        run(dm.face(), 0.3);
        dm.showDebugger(false);
        npq::DebuggerWindow *id = dm.debugger(false);
        CHECK(id && id->isVisible(), "no Internal Debugger window");
        if (id) {
          id->refresh();
          CHECK(id->rowCount() >= 10, "the Internal Debugger lists %d instructions", id->rowCount());
          CHECK(!id->rowText(0, 1).isEmpty(), "the first instruction has no location");
          CHECK(!id->rowText(0, 2).isEmpty(), "the first instruction has no mnemonic");
          CHECK(id->status().contains("Cycle"), "the status is '%s'", qPrintable(id->status()));
          const QString cycleBefore = id->state(7);
          id->selectRow(0);
          if (id->commandEnabled(NPQ_DB_BREAK)) id->command(NPQ_DB_BREAK);   // a running machine is stopped first
          if (!id->commandEnabled(NPQ_DB_INTO) && id->commandEnabled(NPQ_DB_RUN)) {   // asleep: let it run, then stop it somewhere awake
            id->command(NPQ_DB_RUN);
            run(dm.face(), 0.3);
            if (id->commandEnabled(NPQ_DB_BREAK)) id->command(NPQ_DB_BREAK);
          }
          if (id->commandEnabled(NPQ_DB_INTO)) {
            CHECK(id->command(NPQ_DB_INTO), "Into was refused");
            CHECK(id->state(7).toULongLong() > cycleBefore.toULongLong(), "Into did not advance the machine (cycle %s then %s)", qPrintable(cycleBefore), qPrintable(id->state(7)));
          } else std::printf("note: Into is not available on the HP-15C: mask %s executing %s status %s\n", qPrintable(id->state(3)), qPrintable(id->state(5)), qPrintable(id->status()));
          // Code, Registers and Memory are on screen together, none of them behind a tab.
          CHECK(id->paneVisible(0) && id->paneVisible(1) && id->paneVisible(2), "the code, registers and memory are not all shown at once (%d%d%d)", id->paneVisible(0), id->paneVisible(1), id->paneVisible(2));
          CHECK(id->tabText(1).contains('\t') && id->tabText(2).size() > 10, "registers or memory empty while the code is shown");
          id->showTab(1);
          CHECK(id->tabText(1).contains('\t'), "the Registers tab is empty");
          id->showTab(2);
          CHECK(id->tabText(2).contains("000") || id->tabText(2).contains("No addressable"), "the Memory tab says '%s'", qPrintable(id->tabText(2).left(60)));
          id->showTab(3);
          CHECK(!id->tabText(3).isEmpty(), "the History tab is empty");
          id->showTab(0);
          CHECK(id->browse("100") && id->rowText(0, 1).contains("100", Qt::CaseInsensitive), "Browse 100 listed from '%s'", qPrintable(id->rowText(0, 1)));
          CHECK(!id->browse("zzzz"), "a non-address was accepted");
        }
      }
      // Tools > Card Library: the cards of the cards folder for the open calculator; hidden for an HP-15C.
      CHECK(pm.action("Card Library...") && !pm.action("Card Library...")->isVisible(), "Card Library is shown for an HP-15C");
      {
        QString sixty7;
        for (size_t i = 0; i < count; i++) {
          const QString path = QString::fromUtf8(npq_catalog_item(i)->path);
          if ((path.endsWith("/67/67.kml") || path.endsWith("/67-adaptive/67.kml")) && sixty7.isEmpty()) sixty7 = path;
        }
        if (!sixty7.isEmpty()) {
          npq::MainWindow lm(root);
          lm.show();
          lm.openDocument(sixty7);
          QApplication::processEvents();
          run(lm.face(), 0.3);
          tapOn(lm.face());   // ON, as the other tests
          CHECK(lm.action("Card Library...") && lm.action("Card Library...")->isVisible(), "Card Library is not offered for an HP-67");
          lm.showCardLibrary();
          npq::CardLibraryWindow *cl = lm.cardLibrary();
          CHECK(cl && cl->isVisible(), "no Card Library window");
          if (cl) {
            if (cl->collectionCount() == 0) std::printf("note: no card collections beside the faces; the Card Library was not exercised\n");
            else {
              const int mine = cl->rowCount();
              CHECK(mine > 5, "the HP-67 lists %d cards", mine);
              cl->setAllModels(true);
              const int every = cl->rowCount();
              CHECK(every > mine, "All models lists %d cards, not more than the HP-67's %d", every, mine);
              cl->setAllModels(false);
              CHECK(cl->rowCount() == mine, "the list did not come back after All models");
              const QString title = cl->rowText(0, 2), word = title.split(' ', Qt::SkipEmptyParts).value(0);
              if (!word.isEmpty()) {
                cl->search(word);
                CHECK(cl->rowCount() > 0 && cl->rowCount() <= mine, "searching '%s' left %d of %d cards", qPrintable(word), cl->rowCount(), mine);
                cl->search("zzzzzz-no-such-card");
                CHECK(cl->rowCount() == 0 && cl->status().contains("No cards match"), "a search with no match shows '%s'", qPrintable(cl->status()));
                cl->search("");
              }
              int ready = -1;
              for (int r = 0; r < cl->rowCount() && ready < 0; r++)
                if (cl->selectRow(r) && cl->actionReady() && cl->actionText() == "Load card") ready = r;
              CHECK(ready >= 0, "no card of the HP-67's list can be loaded");
              if (ready >= 0) {
                const QString message = cl->loadSelected(false);
                CHECK(!message.isEmpty(), "loading a card said nothing");
                CHECK(npq_card_present(lm.face()->app()), "the loaded card is not on the reader (%s)", qPrintable(message));
                // The card is shown on the face, in the band above the keys, as the drawing the core makes; a click switches it to its text.
                lm.face()->repaint();
                QApplication::processEvents();
                const QRect band = lm.face()->cardBandRect();
                CHECK(!band.isEmpty(), "the loaded card is not shown on the HP-67's face");
                if (!band.isEmpty()) {
                  const QImage shown = lm.face()->cardBandImage();
                  QSet<QRgb> colors;
                  for (int y = 0; y < shown.height(); y += 2)
                    for (int x = 0; x < shown.width(); x += 2) colors.insert(shown.pixel(x, y));
                  CHECK(colors.size() > 12, "the card on the face has %lld colors: it is not a drawing of a card", static_cast<long long>(colors.size()));
                  if (const char *shots = std::getenv("NPQ_UI_SHOTS")) lm.face()->QWidget::grab().save(QString("%1/card-band.png").arg(shots));
                  // The card arrow (→ on a label such as →IRR) is drawn from the card drawing's own font whatever fonts the system has.
                  CHECK(npq::FaceWidget::cardTextCovers(0xE108), "no font for the card's lettering has the card arrow");
                  CHECK(npq::FaceWidget::cardTextFamilies().size() >= 2, "the card drawing's font is not among the fonts of the card's lettering");
                  const bool text = lm.face()->cardBandIsText();
                  CHECK(lm.face()->clickCardBand(band.center()), "a click on the card did nothing");
                  lm.face()->repaint();
                  CHECK(lm.face()->cardBandIsText() != text, "a click on the card did not switch between its drawing and its text");
                  if (const char *shots = std::getenv("NPQ_UI_SHOTS")) lm.face()->QWidget::grab().save(QString("%1/card-band-other.png").arg(shots));
                  lm.face()->clickCardBand(band.center());
                  lm.face()->repaint();
                  CHECK(lm.face()->cardBandIsText() == text, "a second click did not bring the card back");
                  CHECK(!lm.face()->clickCardBand(QPoint(2, 2)), "a click away from the card switched it");
                }
                {   // A card whose lettering has the arrow (→IRR): shown as text, the arrow is drawn, not a dash or a gap.
                  int arrowRow = -1;
                  for (int r = 0; r < cl->rowCount() && arrowRow < 0; r++) {
                    if (!cl->selectRow(r) || !cl->showEnabled()) continue;
                    cl->showSelected();
                    lm.face()->repaint();
                    if (lm.face()->cardBandLabels().join('|').contains(QChar(0x2192))) arrowRow = r;
                  }
                  CHECK(arrowRow >= 0, "no card of the HP-67's list has an arrow in its lettering");
                  if (arrowRow >= 0) {
                    if (!lm.face()->cardBandIsText()) lm.face()->clickCardBand(lm.face()->cardBandRect().center());
                    lm.face()->repaint();
                    CHECK(lm.face()->cardBandIsText(), "the card with the arrow is not shown as text");
                    if (const char *shots = std::getenv("NPQ_UI_SHOTS")) lm.face()->QWidget::grab().save(QString("%1/card-band-arrow.png").arg(shots));
                    // The label with the arrow has more ink than the same label without it: compare the band with the arrow replaced by nothing.
                    const QImage with = lm.face()->cardBandImage();
                    int bright = 0;
                    for (int y = 0; y < with.height(); y++)
                      for (int x = 0; x < with.width(); x++) bright += qGray(with.pixel(x, y)) > 150;
                    CHECK(bright > 200, "the lettering of the card with the arrow has only %d bright pixels", bright);
                  }
                }
                cl->selectRow(ready);
                CHECK(cl->hasPreview(), "the library shows no picture of the selected card");
                if (const char *shots = std::getenv("NPQ_UI_SHOTS")) cl->QWidget::grab().save(QString("%1/card-library.png").arg(shots));
              }
            }
          }
        }
      }
      {   // The HP-65: its card is shown on the face as on the other calculators.
        QString sixty5;
        for (size_t i = 0; i < count && sixty5.isEmpty(); i++) { const QString path = QString::fromUtf8(npq_catalog_item(i)->path); if (path.endsWith("/65/65.kml") || path.endsWith("/65-adaptive/65.kml")) sixty5 = path; }
        if (!sixty5.isEmpty()) {
          npq::MainWindow m5(root);
          m5.show();
          m5.openDocument(sixty5);
          QApplication::processEvents();
          run(m5.face(), 0.3);
          m5.showCardLibrary();
          npq::CardLibraryWindow *c5 = m5.cardLibrary();
          CHECK(c5 && c5->rowCount() > 0, "the HP-65 lists no cards");
          if (c5 && c5->rowCount() > 0) {
            c5->selectRow(0);
            CHECK(c5->hasPreview(), "the library shows no picture of the HP-65's card");
            const QString message = c5->loadSelected(false);
            CHECK(npq_card_present(m5.face()->app()), "the HP-65 card did not load (%s)", qPrintable(message));
            m5.face()->repaint();
            QApplication::processEvents();
            CHECK(!m5.face()->cardBandRect().isEmpty(), "the loaded card is not shown on the HP-65's face");
            if (const char *shots = std::getenv("NPQ_UI_SHOTS")) m5.face()->QWidget::grab().save(QString("%1/card-band-65.png").arg(shots));
          }
        }
      }
      // The HP-41 lists every card (it can translate the HP-65's); a translation says what it will do before it does it.
      if (!forty.isEmpty()) {
        npq::MainWindow hm(root);
        hm.show();
        hm.openDocument(forty);
        QApplication::processEvents();
        hm.showCardLibrary();
        npq::CardLibraryWindow *cl = hm.cardLibrary();
        if (cl && cl->collectionCount() > 0) {
          CHECK(cl->rowCount() > 5, "the HP-41 lists %d cards", cl->rowCount());
          int translate = -1;
          for (int r = 0; r < cl->rowCount() && translate < 0; r++)
            if (cl->selectRow(r) && cl->actionText() == "Translate card" && cl->actionReady()) translate = r;
          if (translate >= 0) {
            const QString offer = cl->loadSelected(false);
            CHECK(offer.size() > 20, "the translation offer is '%s'", qPrintable(offer));
          } else {   // plug the card reader in: then the HP-65's cards can be translated
            hm.showModules();
            npq::ModulesWindow *mw = hm.modulesWindow();
            bool plugged = false;
            for (int i = 0; mw && i < mw->choiceCount(4) && !plugged; i++) {
              const QString path = mw->choicePath(4, i);
              if (path.contains("CARD-RDR", Qt::CaseInsensitive) && mw->load(4, path).isEmpty()) plugged = true;
            }
            if (!plugged) {
              QStringList names;
              for (int i = 0; mw && i < mw->choiceCount(3); i++) names << QFileInfo(mw->choicePath(3, i)).fileName();
              std::printf("note: the card reader module could not be plugged in (%s | %s); the translation offer was not exercised\n", qPrintable(mw ? mw->status() : QString()), qPrintable(names.join(' ')));
            }
            else {
              cl->refresh();
              int hp65 = -1;
              for (int r = 0; r < cl->rowCount() && hp65 < 0; r++)
                if (cl->rowText(r, 3) == "HP-65" && cl->selectRow(r) && cl->actionText() == "Translate card") hp65 = r;
              CHECK(hp65 >= 0, "no HP-65 card can be translated on an HP-41 with the card reader");
              if (hp65 >= 0) {
                CHECK(cl->actionReady() || !cl->status().isEmpty(), "the translation has no state");
                if (cl->actionReady()) CHECK(cl->loadSelected(false).size() > 20, "the translation offer has no text");
              }
            }
          }
        }
      }
      // Tools > HP-75 Modules and Load Program, on an HP-75C.
      QString face75;
      for (size_t i = 0; i < count; i++) {
        const QString path = QString::fromUtf8(npq_catalog_item(i)->path);
        if (path.contains("/75c") && face75.isEmpty()) face75 = path;
      }
      CHECK(!face75.isEmpty(), "no HP-75C face in the catalog");
      if (!face75.isEmpty()) {
        npq::MainWindow h75(root);
        h75.show();
        h75.openDocument(face75);
        run(h75.face(), 6.0);
        for (const char *name : {"HP-75 Modules...", "Load Program..."})
          CHECK(h75.action(name) && h75.action(name)->isVisible(), "%s is not offered on an HP-75", name);
        CHECK(!pm.action("HP-75 Modules...")->isVisible() && !pm.action("Load Program...")->isVisible(), "the HP-75 entries are offered on an HP-15C");
        h75.showHp75Modules();
        npq::Hp75ModulesWindow *mods = h75.hp75Modules();
        CHECK(mods && mods->portLabel(1) != "" && mods->choiceCount() >= 3, "the HP-75 Modules window lists no modules");
        if (mods) {
          CHECK(mods->memoryLabel().startsWith("Empty") || mods->memoryLabel().startsWith("In"), "the memory label is '%s'", qPrintable(mods->memoryLabel()));
          QString math;
          for (int i = 0; i < mods->choiceCount(); i++) if (mods->choiceFile(i).compare("MATH.BIN", Qt::CaseInsensitive) == 0) math = mods->choiceFile(i);
          CHECK(!math.isEmpty(), "the Math ROM is not offered");
          if (!math.isEmpty()) {
            CHECK(mods->plug(1, math).isEmpty(), "the Math ROM did not go into port 1: %s", qPrintable(mods->status()));
            CHECK(mods->portLabel(1) != "Empty", "port 1 still says Empty after the Math ROM went in");
            CHECK(mods->remove(1).isEmpty() && mods->portLabel(1) == "Empty", "port 1 was not emptied (%s)", qPrintable(mods->portLabel(1)));
          }
          CHECK(!mods->plug(2, "/nonexistent/none.bin").isEmpty(), "a ROM image that does not exist was accepted");
          if (npq_hp75_pod_available(h75.face()->app())) {
            CHECK(mods->expansionPod(32).isEmpty() && npq_hp75_pod(h75.face()->app()) == 32, "the Expansion Pod did not attach");
            CHECK(mods->podLabel().contains("32 KB"), "the Pod label is '%s'", qPrintable(mods->podLabel()));
            CHECK(mods->expansionPod(0).isEmpty() && npq_hp75_pod(h75.face()->app()) == 0, "the Expansion Pod did not go away");
          }
        }
        // Load Program: a BASIC listing, then again, which asks to replace.
        QTemporaryDir dir;
        QFile prog(dir.filePath("npqtest.bas"));
        CHECK(prog.open(QIODevice::WriteOnly), "no scratch file");
        prog.write("10 DISP \"NPQ LOAD\"\n20 END\n");
        prog.close();
        npq::Hp75LoadWindow lw(h75.face(), prog.fileName());
        CHECK(lw.ok(), "Load Program could not read a BASIC listing: %s", qPrintable(lw.error()));
        if (lw.ok()) {
          CHECK(lw.rows() == 1 && lw.isLoadable(0) && lw.isChecked(0), "the listing is not one checked, loadable row (%d rows)", lw.rows());
          int loaded = 0, asked = 0;
          const QString first = lw.loadChecked([&](const QString &) { asked++; return true; }, &loaded);
          CHECK(loaded == 1 && asked == 0, "the first load put in %d (asked %d): %s", loaded, asked, qPrintable(first));
          npq_app *a75 = h75.face()->app();
          CHECK(npq_hp75_load_count(nullptr) == 0, "a null set has files");
          int again = 0, asks = 0;
          lw.loadChecked([&](const QString &) { asks++; return false; }, &again);
          CHECK(asks == 1 && again == 0, "a file already in memory was not asked about (asked %d, loaded %d)", asks, again);
          lw.loadChecked([&](const QString &) { asks++; return true; }, &again);
          CHECK(asks == 2 && again == 1, "Replace: Yes did not load again (asked %d, loaded %d)", asks, again);
          (void)a75;
        }
        npq::Hp75LoadWindow bad(h75.face(), dir.filePath("none.lif"));
        CHECK(!bad.ok() && !bad.error().isEmpty(), "a file that does not exist was read");
        if (npq::Hp75ModulesWindow *m = h75.hp75Modules()) {
          // last: taking the module out clears the HP-75, which then waits for the time
          const bool had = npq_hp75_ram_module(h75.face()->app());
          CHECK(mods->memoryModule(!had).isEmpty() && npq_hp75_ram_module(h75.face()->app()) == !had, "the memory module did not change");
          CHECK(mods->memoryLabel().startsWith(had ? "Empty" : "In"), "the memory label did not follow ('%s')", qPrintable(mods->memoryLabel()));
          CHECK(mods->memoryModule(had).isEmpty() && npq_hp75_ram_module(h75.face()->app()) == had, "the memory module did not go back");
        }
      }
      // Zoom means what it means on Windows: 1x is the face's longest side at 600 logical pixels (the HP-01's at 300), whatever the design
      // size, and the menu lists the Windows steps with the ones that do not fit the screen grayed.
      {
        npq::MainWindow zw(root);
        zw.show();
        QString other;   // any face but the HP-01's
        for (size_t i = 0, n = npq_catalog_count(); i < n && other.isEmpty(); i++) {
          const QString path = QString::fromUtf8(npq_catalog_item(i)->path);
          if (!path.contains("/01")) other = path;
        }
        zw.openDocument(other);
        QApplication::processEvents();
        zw.face()->setZoom(1.0);   // not zoomTo: the window may not fit this small test screen, and a face that adapts would change shape
        const QSize one = zw.face()->sizeHint();
        CHECK(std::max(one.width(), one.height()) == 600, "1x is %dx%d, not 600 on the longest side", one.width(), one.height());
        zw.face()->setZoom(2.0);
        const QSize two = zw.face()->sizeHint();
        CHECK(std::abs(two.width() - 2 * one.width()) <= 2 && std::abs(two.height() - 2 * one.height()) <= 2, "2x is %dx%d, not twice 1x (%dx%d)", two.width(), two.height(), one.width(), one.height());
        QList<bool> fits;
        const QStringList labels = zw.zoomSizeLabels(&fits);
        CHECK(labels.size() >= 5 && labels[0] == "0.5x" && labels[1] == "0.75x" && labels[2] == "1x" && labels[3] == "1.5x" && labels[4] == "2x",
              "the sizes are %s", qPrintable(labels.join(' ')));
        CHECK(labels.contains("3x"), "the list stops short of 3x: %s", qPrintable(labels.join(' ')));
        bool monotonic = true, anyOff = false;
        for (int i = 1; i < fits.size(); i++) { if (fits[i] && !fits[i - 1]) monotonic = false; anyOff |= !fits[i]; }
        CHECK(monotonic, "a size fits where a smaller one does not");
        // 1x is 600 high, and the window's bars; the test's screen has 800 logical pixels at scale 1 and 400 at scale 2.
        const int room = zw.screen()->availableGeometry().height();
        CHECK(fits.size() > 2 && fits[2] == (room >= 700), "1x %s a screen %d high", fits.value(2) ? "fits" : "does not fit", room);
        const double def = zw.defaultZoom();
        CHECK(def >= 1.0 || !fits[2], "the default size is %g, under 1x", def);
        zw.zoomTo(1.0);
        const bool bigger = fits.size() > 3 && fits[3];   // 1.5x fits this screen
        zw.zoomBy(1);
        CHECK(std::fabs(zw.zoom() - (bigger ? 1.5 : 1.0)) < 1e-9, "Zoom In from 1x went to %g (1.5x %s)", zw.zoom(), bigger ? "fits" : "does not fit");
        zw.zoomBy(-1);
        // From a size that does not fit, Zoom Out goes to the next one that does, not to one that does not or nowhere.
        int below = bigger ? 2 : 1;
        while (below > 0 && !fits[below]) below--;
        CHECK(fits[below] && labels[below] == QString("%1x").arg(zw.zoom()), "Zoom Out went to %g, not %s", zw.zoom(), qPrintable(labels[below]));
        QString hp01;
        for (size_t i = 0, n = npq_catalog_count(); i < n; i++) {
          const QString path = QString::fromUtf8(npq_catalog_item(i)->path);
          if (path.contains("/01/") && hp01.isEmpty()) hp01 = path;
        }
        if (!hp01.isEmpty()) {
          npq::MainWindow w01(root);
          w01.show();
          w01.openDocument(hp01);
          w01.zoomTo(1.0);
          const QSize s01 = w01.face()->sizeHint();
          CHECK(std::max(s01.width(), s01.height()) == 300, "the HP-01 at 1x is %dx%d, not 300 on the longest side", s01.width(), s01.height());
        }
      }
      // The window's surface is translucent on Wayland and on X11 (where the margin was black, as on a KDE session that runs the program through XWayland).
      CHECK(npq::MainWindow::translucentPlatform("wayland") && npq::MainWindow::translucentPlatform("wayland-egl") && npq::MainWindow::translucentPlatform("xcb"),
            "a Wayland or X11 window is not translucent");
      CHECK(!npq::MainWindow::translucentPlatform("windows") && !npq::MainWindow::translucentPlatform("offscreen") && !npq::MainWindow::translucentPlatform("cocoa"),
            "a window on another platform is translucent");
      // Tools > Virtual HP-IL and the printer links: offered once their module is in, refused without it, connected and
      // disconnected. The HP-IL module cannot be in together with either printer module, so each has its own session.
      if (!forty.isEmpty()) {
        const QStringList linkNames = {"Virtual HP-IL...", "PIL-Box Serial Connection...", "Infrared Printer UDP...", "82143A Printer UDP...", "82143A Serial Connection..."};
        CHECK(!pm.action("Virtual HP-IL...")->isVisible(), "Virtual HP-IL is offered for an HP-15C");
        const auto session = [&](const char *module, npq::MainWindow &w) {
          w.show();
          w.openDocument(forty);
          run(w.face(), 4.0);
          for (const QString &name : linkNames) CHECK(w.action(name) && !w.action(name)->isVisible(), "%s is offered before its module is in", qPrintable(name));
          w.showModules();
          npq::ModulesWindow *mw = w.modulesWindow();
          QString why;
          bool loaded = false;
          for (int port = 1; mw && port <= 4 && !loaded; port++)
            for (int i = 0; i < mw->choiceCount(port) && !loaded; i++) {
              const QString path = mw->choicePath(port, i);
              if (QFileInfo(path).fileName().compare(module, Qt::CaseInsensitive) != 0) continue;
              why = mw->load(port, path);
              loaded = why.isEmpty();
            }
          CHECK(loaded, "%s could not be plugged in: %s", module, qPrintable(why));
          run(w.face(), 1.0);
        };
        {
          npq::MainWindow lw(root);
          lw.show();
          lw.openDocument(forty);
          run(lw.face(), 4.0);
          lw.showLink(NPQ_LINK_HPIL);
          CHECK(lw.link(NPQ_LINK_HPIL)->connectNow().contains("HP-IL module"), "Virtual HP-IL connected without its module");
        }
        {
          npq::MainWindow lw(root);
          session("HPIL.MOD", lw);
          CHECK(lw.action("Virtual HP-IL...")->isVisible() && lw.action("PIL-Box Serial Connection...")->isVisible(), "the HP-IL entries are not offered with the module in");
          lw.showLink(NPQ_LINK_HPIL);
          npq::LinkWindow *hl = lw.link(NPQ_LINK_HPIL);
          hl->setField(1, "abc");
          CHECK(hl->connectNow().contains("valid TCP ports"), "a port that is no number was accepted");
          hl->setField(1, "60001");
          hl->setField(2, "0");
          CHECK(hl->connectNow().isEmpty(), "Virtual HP-IL did not connect: %s", qPrintable(hl->connectNow()));
          CHECK(hl->status().contains("Incoming port"), "the HP-IL status is '%s'", qPrintable(hl->status()));
          const QString connected = hl->status();
          hl->disconnectNow();
          CHECK(hl->status() != connected, "the HP-IL status did not change after Disconnect ('%s')", qPrintable(hl->status()));
          hl->setAutoIdy(true);
          CHECK(hl->autoIdy(), "Automatic IDY frames did not stay on");
          lw.showLink(NPQ_LINK_PILBOX_SERIAL);
          npq::LinkWindow *sl = lw.link(NPQ_LINK_PILBOX_SERIAL);
          sl->setField(0, "/nonexistent/ttyNP0");
          CHECK(sl->connectNow().contains("Cannot open serial device"), "a serial device that does not exist was accepted");
          sl->setField(1, "9600");
          CHECK(sl->connectNow().contains("serial device and a supported baud"), "a baud rate the PIL-Box cannot use was accepted");
        }
        for (const auto &printer : {std::make_pair("IR-PRINT.MOD", NPQ_LINK_INFRARED), std::make_pair("82143a.mod", NPQ_LINK_THERMAL_UDP)}) {
          npq::MainWindow lw(root);
          session(printer.first, lw);
          CHECK(lw.action(linkNames[printer.second])->isVisible(), "%s is not offered with its module in", qPrintable(linkNames[printer.second]));
          lw.showLink(printer.second);
          npq::LinkWindow *w = lw.link(printer.second);
          w->setField(1, "70000");
          CHECK(w->connectNow().contains("UDP port"), "a UDP port over 65535 was accepted");
          w->setField(1, "5025");
          CHECK(w->connectNow().isEmpty(), "the UDP link did not connect: %s", qPrintable(w->connectNow()));
          const QString up = w->status();
          w->disconnectNow();
          CHECK(w->status() != up, "the UDP status did not change after Disconnect ('%s' both times)", qPrintable(up));
          if (printer.second == NPQ_LINK_THERMAL_UDP) {
            lw.showLink(NPQ_LINK_THERMAL_SERIAL);
            npq::LinkWindow *sl = lw.link(NPQ_LINK_THERMAL_SERIAL);
            sl->setField(0, "/nonexistent/ttyNP0");
            CHECK(sl->connectNow().contains("Cannot open serial device"), "a printer serial device that does not exist was accepted");
          }
        }
      }
      // Tools > Read Card / Write Card: an HP-41 program goes out to a card dump and into another HP-41's memory.
      if (!forty.isEmpty()) {
        npq::MainWindow w1(root), w2(root);
        w1.show();
        w2.show();
        w1.openDocument(forty);
        w2.openDocument(forty);
        run(w1.face(), 4.0);   // the HP-41 settles after power-on before memory can be written
        run(w2.face(), 4.0);
        CHECK(w1.action("Read Card...") && w1.action("Read Card...")->isVisible(), "Read Card is not offered for an HP-41");
        CHECK(w1.action("Write Card...") && w1.action("Write Card...")->isVisible(), "Write Card is not offered for an HP-41");
        CHECK(!pm.action("Read Card...")->isVisible(), "Read Card is offered for an HP-15C");
        QTemporaryDir dir;
        const QString dump = dir.filePath("program.raw");
        bool ok = true;
        CHECK(w1.writeCard41(dump, &ok).contains("no programs") && !ok, "Write Card with no program in memory");
        w1.showProgramLibrary();
        npq::ProgramLibraryWindow *pl = w1.programLibrary();
        int raw = -1;
        for (int b = 0; pl && pl->hasLibrary() && raw < 0 && b < pl->bookCount(); b++) {
          pl->selectBook(b);
          for (int r = 0; r < pl->rowCount() && raw < 0; r++)
            if (pl->selectRow(r) && pl->planKind() == 2 && pl->planText().startsWith("Import")) raw = r;
        }
        if (raw < 0) std::printf("note: no HP-41 program in the library; Read Card and Write Card were not exercised\n");
        else {
          const QString loaded = pl->loadSelected(0);
          CHECK(npq_card41_programs(w1.face()->app()) >= 1, "the library program is not in memory: %s", qPrintable(loaded));
          {   // A breakpoint stops a program started from the HP-41's own R/S key (F7 on the PC keyboard).
            w1.showDebugger(true);
            npq::DebuggerWindow *d = w1.debugger(true);
            run(w1.face(), 1.0);
            d->refresh();
            CHECK(d->rowCount() > 3 && d->selectRow(1) && d->command(NPQ_DB_BREAKPOINT), "a breakpoint on the second HP-41 step was refused");
            press(w1.face(), Qt::Key_F7, QString(), 0);
            run(w1.face(), 2.0);
            d->refresh();
            CHECK(d->status().contains("Breakpoint hit") && d->rowText(1, 0).contains(QString::fromUtf8("\xe2\x96\xb6")),
                  "R/S ran past the HP-41 breakpoint: '%s' (row '%s')", qPrintable(d->status()), qPrintable(d->rowText(1, 0)));
            press(w1.face(), Qt::Key_F7, QString(), 0);
            run(w1.face(), 2.0);
            d->refresh();
            CHECK(!d->status().contains("Breakpoint hit"), "R/S did not go on from the HP-41 breakpoint: '%s'", qPrintable(d->status()));
          }
          // The same program again: its label is already there, so the library asks (Yes replaces, No keeps both).
          CHECK(pl->selectRow(raw) && pl->planKind() == 3 /* NPQ_PROGRAM_DUPLICATE */, "loading a program twice does not ask (kind %d)", pl->planKind());
          CHECK(pl->planText().contains("already in program memory") && pl->planText().contains("replace"), "the duplicate question is '%s'", qPrintable(pl->planText()));
          const size_t one = npq_card41_programs(w1.face()->app());
          CHECK(pl->loadSelected(-1).isEmpty() && npq_card41_programs(w1.face()->app()) == one, "Cancel on the duplicate question loaded something");
          pl->loadSelected(0);
          CHECK(npq_card41_programs(w1.face()->app()) == one + 1, "No (keep both) left %zu programs, not %zu", npq_card41_programs(w1.face()->app()), one + 1);
          checkProgramWindows(w1, "41", true);
          {   // With two programs in memory the Program Debugger's list of programs chooses whose steps are shown.
            npq::DebuggerWindow *d = w1.debugger(true);
            d->refresh();
            CHECK(d->programCount() >= 2, "the Program Debugger offers %d programs with two in memory", d->programCount());
            if (d->programCount() >= 2) {
              const int other = d->programIndex() == 0 ? 1 : 0;
              d->selectProgram(other);
              CHECK(d->listedProgram() == d->programId(other), "choosing another program still lists program %d, not %d", d->listedProgram(), d->programId(other));
              d->refresh();
              CHECK(d->programIndex() == other && d->listedProgram() == d->programId(other), "the chosen program did not stay listed");
            }
          }
          pl->loadSelected(1);
          CHECK(npq_card41_programs(w1.face()->app()) == one, "Yes (replace) left %zu programs, not %zu", npq_card41_programs(w1.face()->app()), one);
          const QString written = w1.writeCard41(dump, &ok);
          CHECK(ok && QFileInfo(dump).size() > 0, "Write Card: %s", qPrintable(written));
          const QString read = w2.readCard41(dump, &ok);
          CHECK(ok && npq_card41_programs(w2.face()->app()) == 1, "Read Card: %s (%zu programs)", qPrintable(read), npq_card41_programs(w2.face()->app()));
        }
        QFile junk(dir.filePath("junk.raw"));
        CHECK(junk.open(QIODevice::WriteOnly) && junk.write("this is not a program card") > 0, "could not make a junk file");
        junk.close();
        CHECK(w2.readCard41(junk.fileName(), &ok).contains("no complete HP-41 program") && !ok, "Read Card accepted a file that is no program");
      }
      // Tools > HP-41 Modules: load a module into a port, move it, remove it.
      CHECK(pm.action("HP-41 Modules...") && !pm.action("HP-41 Modules...")->isVisible(), "HP-41 Modules is shown for an HP-15C");
      if (!forty.isEmpty()) {
        npq::MainWindow mm(root);
        mm.show();
        mm.openFresh(forty);   // not the session an earlier test left, which can hold a module
        QApplication::processEvents();
        CHECK(mm.action("HP-41 Modules...") && mm.action("HP-41 Modules...")->isVisible(), "HP-41 Modules is not offered for an HP-41");
        mm.showModules();
        npq::ModulesWindow *mw = mm.modulesWindow();
        CHECK(mw && mw->isVisible(), "no HP-41 Modules window");
        if (mw) {
          CHECK(mw->choiceCount(1) > 3, "port 1 lists %d modules", mw->choiceCount(1));
          // The drop-down is HP's modules and the most recent third-party ones, not every bundled module; Browse Modules... opens the
          // browser, which lists them all.
          {
            QSettings().remove("modules/recents");
            QSettings &store = npq::settings();
            store.remove("modules/recents");
            mw->refresh();
            const int hpOnly = mw->choiceCount(1);
            npq::ModuleBrowser *br = mw->browser(1);
            CHECK(br && br->rowCount() > hpOnly + 10, "the browser lists %d modules, the drop-down %d", br ? br->rowCount() : 0, hpOnly);
            if (br) {
              const int all = br->rowCount();
              br->setFilter(1);
              const int hp = br->rowCount();
              br->setFilter(2);
              const int third = br->rowCount();
              CHECK(hp > 0 && third > 0 && hp + third == all, "the filters list %d + %d of %d modules", hp, third, all);
              br->setFilter(0);
              br->setSearch("zzzz-no-such-module");
              CHECK(br->rowCount() == 0, "a search for nothing found %d modules", br->rowCount());
              br->setSearch(QString());
              br->setFilter(2);
              int row = -1;   // the first third-party module that can be picked
              for (int i = 0; i < br->rowCount() && row < 0; i++) {
                br->selectRow(i);
                if (br->selectEnabled()) row = i;
              }
              CHECK(row >= 0 && br->details().size() > 20, "no third-party module can be selected in the browser (row %d)", row);
              if (row >= 0) {
                const QString file = br->fileOfRow(row);
                CHECK(br->pick() && br->chosen() == file, "Select did not pick %s", qPrintable(file));
                bool listed = false;
                for (const QString &path : mw->choicePaths(1)) listed |= QFileInfo(path).fileName().compare(file, Qt::CaseInsensitive) == 0;
                CHECK(listed, "%s picked in the browser is not in port 1's list", qPrintable(file));
                CHECK(mw->recents().split('\n').first().compare(file, Qt::CaseInsensitive) == 0, "%s is not the most recent module", qPrintable(file));
                CHECK(mw->choiceCount(1) >= hpOnly + 1, "the list did not grow by the picked module");
              }
              br->close();
            }
          }
          const QString empty = mw->label(1);
          int loaded = -1;
          for (int i = 0; i < mw->choiceCount(1) && i < 12 && loaded < 0; i++)
            if (mw->load(1, mw->choicePath(1, i)).isEmpty()) loaded = i;
          CHECK(loaded >= 0, "no bundled module could be loaded into port 1: %s", qPrintable(mw->status()));
          if (loaded >= 0) {
            const QString held = mw->label(1);
            CHECK(held != empty, "port 1 still reads '%s' after a module was loaded", qPrintable(held));
            if (held.contains("82143A")) {   // the printer: its mode switch appears (and the paper entries)
              QAction *modes = mm.action("82143A Printer Mode");
              CHECK(modes && modes->isVisible() && modes->menu(), "the 82143A's mode is not offered with the printer module in");
              if (modes && modes->menu()) {
                emit modes->menu()->aboutToShow();
                for (QAction *a : modes->menu()->actions())
                  if (a->text().startsWith("TRACE")) a->trigger();
                CHECK(npq_printer_mode(mm.face()->app(), -1) == 1, "TRACE did not set the printer mode");
                emit modes->menu()->aboutToShow();
                int marked = 0;
                for (QAction *a : modes->menu()->actions()) if (a->isChecked()) { marked++; CHECK(a->text().startsWith("TRACE"), "the wrong mode is marked"); }
                CHECK(marked == 1, "one printer mode should be marked, not %d", marked);
              }
            }
            {   // The Move and Remove buttons ask first and say what the change loses, as on Windows.
              bool allowed = false;
              const QString move = mw->question(NPQ_MODULE_MOVE, 1, 3, QString(), &allowed);
              CHECK(allowed && move.startsWith("Move the module in port 1 to port 3?") && move.contains("turned off"), "the question before a move is '%s'", qPrintable(move));
              const QString remove = mw->question(NPQ_MODULE_REMOVE, 1, 0, QString(), &allowed);
              CHECK(allowed && remove.startsWith("Remove the module in port 1?") && remove.contains("lost"), "the question before a removal is '%s'", qPrintable(remove));
              const QString none = mw->question(NPQ_MODULE_REMOVE, 2, 0, QString(), &allowed);
              CHECK(!allowed && !none.isEmpty(), "removing from an empty port is not refused before the question ('%s')", qPrintable(none));
              CHECK(mw->label(1) == held, "asking changed the modules");
            }
            CHECK(mw->move(1, 3).isEmpty() && mw->label(3) == held && mw->label(1) == empty, "the module did not move from port 1 to port 3 (%s | %s)",
                  qPrintable(mw->label(1)), qPrintable(mw->label(3)));
            CHECK(mw->remove(3).isEmpty() && mw->label(3) == empty, "the module in port 3 was not removed (%s)", qPrintable(mw->label(3)));
          }
          CHECK(!mw->remove(2).isEmpty() || mw->label(2) == empty, "removing from an empty port said nothing");
        }
      }
    }
    // File > Firmware, Edit > Paste and Edit > Factory Reset.
    {
      npq::MainWindow fw(root);
      fw.show();
      fw.openDocument(fifteen);
      auto settle = [&](const std::function<bool()> &done, int milliseconds) {
        QElapsedTimer t;
        t.start();
        while (!done() && t.elapsed() < milliseconds) { QApplication::processEvents(); QThread::msleep(5); }
        return done();
      };
      settle([] { return false; }, 1500);
      fw.factoryReset(false);   // a clean machine: an earlier window left numbers in the saved state
      settle([] { return false; }, 800);
      tapOn(fw.face());   // ON: the reset machine says its memory was lost
      settle([] { return false; }, 500);
      press(fw.face(), Qt::Key_Backspace, QString(), 22);   // clears the message; CLx
      settle([] { return false; }, 400);
      // Paste types the clipboard's number with key presses; Escape-like input cancels it.
      QGuiApplication::clipboard()->setText("123.45");
      fw.paste();
      CHECK(fw.pasting(), "Paste did not start");
      CHECK(settle([&] { return !fw.pasting(); }, 20000), "Paste did not finish");
      settle([] { return false; }, 1500);
      CHECK(display(fw.face()).contains("123.45"), "the pasted number is not on the display: '%s'", qPrintable(display(fw.face())));
      press(fw.face(), Qt::Key_Backspace, QString(), 22);   // CLx: a paste wants a clear display
      settle([] { return false; }, 600);
      QGuiApplication::clipboard()->setText("987654321.5");
      fw.paste();
      CHECK(fw.pasting(), "the second Paste did not start");
      tap(fw.face(), 0.9, 0.9);   // input on the face cancels it
      CHECK(!fw.pasting(), "input did not cancel the Paste");
      // Firmware: the list, the check mark, the switch with the memory cleared.
      QAction *firmware = fw.action("Firmware");
      CHECK(firmware && firmware->menu(), "File > Firmware is missing");
      if (firmware && firmware->menu()) {
        CHECK(firmware->menu()->isEmpty(), "Firmware was filled before the submenu opened");
        emit fw.menu("File")->aboutToShow();
        CHECK(firmware->isEnabled(), "HP-15C firmware disabled");
        emit firmware->menu()->aboutToShow();
        QStringList names;
        for (QAction *a : firmware->menu()->actions()) names << a->text();
        CHECK(names.size() >= 3, "the HP-15C should list three firmwares: %s", qPrintable(names.join(" | ")));
        QAction *current = nullptr, *other = nullptr;
        for (QAction *a : firmware->menu()->actions()) { if (a->isChecked()) current = a; else if (!other) other = a; }
        CHECK(current && other, "no firmware is marked or no other is offered");
        const QString before = QString::fromUtf8(npq_firmware_current(fw.face()->app()));
        fw.chooseFirmware(before == "15c-ce" ? "15c" : "15c-ce", false);
        CHECK(QString::fromUtf8(npq_firmware_current(fw.face()->app())) != before, "the firmware did not change");
        emit fw.menu("File")->aboutToShow();
        CHECK(firmware->isEnabled(), "HP-15C firmware disabled after switch");
        emit firmware->menu()->aboutToShow();
        int marked = 0;
        for (QAction *a : firmware->menu()->actions()) if (a->isChecked()) marked++;
        CHECK(marked == 1, "exactly one firmware should be marked, not %d", marked);
        settle([] { return false; }, 800);
        CHECK(!display(fw.face()).contains("123.45"), "the memory was not cleared by the firmware switch");
      }
      // Factory Reset clears the programs and registers and keeps a recovery state.
      tapOn(fw.face());   // ON
      settle([] { return false; }, 500);
      press(fw.face(), Qt::Key_Backspace, QString(), 22);
      settle([] { return false; }, 400);
      QGuiApplication::clipboard()->setText("55");
      fw.paste();
      settle([&] { return !fw.pasting(); }, 20000);
      settle([] { return false; }, 1500);
      CHECK(display(fw.face()).contains("55"), "the number for the Factory Reset check is not on the display");
      fw.factoryReset(false);
      settle([] { return false; }, 800);
      CHECK(QFileInfo(fw.factoryResetFolder() + "/15c.nst").size() > 0, "Factory Reset kept no recovery state");
      CHECK(!display(fw.face()).contains("55"), "Factory Reset left the number on the display: '%s'", qPrintable(display(fw.face())));
    }
    // A bitmap skin rotates to the skin of its paired orientation.
    {
      QString bitmap;
      for (size_t i = 0; i < count; i++) {
        const QString path = QString::fromUtf8(npq_catalog_item(i)->path);
        if (path.endsWith("/15c-portrait/15c.kml")) bitmap = path;
      }
      if (!bitmap.isEmpty()) {
        npq::MainWindow paired(root);
        paired.show();
        paired.openDocument(bitmap);
        char other[4096];
        if (paired.face()->app() && !npq_adaptive(paired.face()->app()) &&
            npq_paired_orientation(paired.face()->app(), bitmap.toUtf8().constData(), other, sizeof other)) {
          const bool tall = paired.face()->height() > paired.face()->width();
          paired.rotateOrientation();
          QApplication::processEvents();
          CHECK((paired.face()->height() > paired.face()->width()) != tall, "Rotate did not turn the bitmap skin");
        } else {
          std::printf("note: no bitmap skin with a pair here; the paired Rotate was not exercised\n");
        }
      }
    }
    if (!forty.isEmpty()) {   // an HP-41: the programs are a catalog; a new program is created, applied and listed
      npq::MainWindow pm41(root);
      pm41.show();
      CHECK(pm41.openDocument(forty), "opening the HP-41CV failed");
      run(pm41.face(), 4.0);
      pm41.showProgramMemory();
      npq::ProgramMemoryWindow *w = pm41.programMemory();
      CHECK(w && w->isVisible(), "no Program Memory window for the HP-41");
      if (w) {
        QString error;
        CHECK(w->newProgram("TESTP", &error), "new program failed: %s", qPrintable(error));
        CHECK(w->insertChoice(3) && w->insertChoice(4), "HP-41 inserts failed: %s", qPrintable(w->status()));
        CHECK(w->apply(), "HP-41 apply failed: %s", qPrintable(w->status()));
        if (const char *shots = std::getenv("NPQ_UI_SHOTS")) w->grab().save(QString("%1/program-memory-41.png").arg(shots));
      }
      // The HP-41's files: a V41 configuration and a DM41 dump keep the program; a new session clears it.
      {
        auto programs = [&](npq::MainWindow &m) {
          unsigned char buffer[8192];
          return QByteArray(reinterpret_cast<const char *>(buffer), int(npq_hp41_all_program_bytes(m.face()->app(), buffer, sizeof buffer)));
        };
        QTemporaryDir files;
        const QString lod = files.path() + "/session.lod", dump = files.path() + "/session.d41";
        const QByteArray before = programs(pm41);
        CHECK(!before.isEmpty(), "the HP-41 has no program to keep");
        for (const char *entry : {"New HP-41 Session...", "Import V41 Configuration...", "Export V41 Configuration...",
                                  "Import HP-41 DM41 Dump...", "Export HP-41 DM41 Dump..."}) {
          QAction *a = pm41.action(entry);
          CHECK(a && a->isVisible() && a->isEnabled(), "File > %s is not offered for an HP-41", entry);
        }
        CHECK(pm41.exportLod(lod) && QFileInfo(lod).size() > 0, "the V41 configuration was not exported");
        CHECK(pm41.exportDumpFile(dump) && QFileInfo(dump).size() > 0, "the DM41 dump was not exported");
        CHECK(pm41.startHp41Session(false), "a new HP-41 session was refused");
        run(pm41.face(), 1.0);
        CHECK(programs(pm41) != before, "a new session kept the program");
        CHECK(pm41.importDumpFile(dump), "the DM41 dump was not imported");
        CHECK(programs(pm41) == before, "the DM41 dump did not bring the program back");
        CHECK(pm41.startHp41Session(false), "a second new HP-41 session was refused");
        run(pm41.face(), 1.0);
        CHECK(pm41.openLod(lod), "the V41 configuration was not imported: %s", npq_hp41_lod_error());
        run(pm41.face(), 1.0);
        CHECK(programs(pm41) == before, "the V41 configuration did not bring the program back");
        CHECK(QString::fromUtf8(npq_model(pm41.face()->app())).startsWith("41"), "the configuration opened a %s", npq_model(pm41.face()->app()));
      }
    }
  }

  // Scheduling sound must not hold up the GUI thread, even without a device.
  // qt-audio checks the actual samples with a private sound server.
  if (npq_audio_start()) {
    QElapsedTimer clock;
    clock.start();
    qint64 worst = 0;
    for (int i = 0; i < 50; i++) {
      const qint64 before = clock.elapsed();
      npq_audio_pump();
      face->step(0.02);
      worst = std::max(worst, clock.elapsed() - before);
      QThread::msleep(20);
    }
    CHECK(worst < 60, "one pump took %lld ms", worst);
    npq_audio_stop();
  } else {
    CHECK(false, "the sound worker did not start");
  }

  // Last: these open an HP-75 and an adaptive HP-15C, whose remembered shape the sections above start from.
  checkLaunchExtras(root);
  checkLostKey(root);
  checkKept(root);
  checkLeftOut(root);
  checkNotRestored(root);
  checkOpenOwnState(root);
  checkSettingsFile();
  checkExitSaveFails(root);
  checkDefaults(root);
  checkFreshStart(root);
  checkOtherState(root);
  checkReplacedInFront(root);
  checkFileOpenEvent(root);
  checkMenuLetters(root);
  checkSizeOpenedAgain(root);
  checkReplacedState(root);
  checkHpilDevices(root);
  checkPaperFolder(root);
  checkPaperQuestion(root);
  checkCloseQuestion(root);
  checkRunningChange(root);
  checkSignalDuringQuestion(root);
  checkTwoWindows(root);   // last: it uses the settings and the files every section shares

  std::printf("%s: %d failure(s)\n", failures ? "FAILED" : "ok", failures);
  return failures ? 1 : 0;
}
