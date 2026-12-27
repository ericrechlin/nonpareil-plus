// SPDX-License-Identifier: GPL-2.0-or-later
#include "settings.h"
#include "main_window.h"
#include "x11_window.h"
#include "face_widget.h"
#include "host_keys.h"
#include "program_memory_window.h"
#include "stack_window.h"
#include "back_label_window.h"
#include "paper_font.h"
#include "../tool_edits.h"
#include "../aspect_sizing.h"
#include <QCryptographicHash>
#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QEvent>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QMap>
#include <QMenu>
#include <QMenuBar>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QLocale>
#include <QMimeData>
#include <QMessageBox>
#include <QKeyEvent>
#include <QPushButton>
#include <QTemporaryFile>
#include <QPlainTextEdit>
#include <QDialog>
#include <QVBoxLayout>
#include <QDialogButtonBox>
#include <QProcess>
#include <QRegularExpression>
#include <QCheckBox>
#include <QStandardPaths>
#include <QFontDatabase>
#include <QScopedValueRollback>
#include <QScreen>
#include <cstdio>
#include <QSaveFile>
#include <QFormLayout>
#include <QLineEdit>
#include <QDesktopServices>
#include <QUrl>
#include <QSettings>
#include <QFile>
#include <QHBoxLayout>
#include <QLabel>
#include <QRadioButton>
#include <QGroupBox>
#include <QComboBox>
#include <QPixmap>
#include <QImage>
#include <QResizeEvent>
#include <QWindow>
#include <algorithm>
#include <cmath>
#include <utility>

#ifdef Q_OS_LINUX
#include <QResource>
static QIcon applicationIcon() {
  Q_INIT_RESOURCE(app_icons);
  QIcon icon;
  const QDir icons(":/icons");
  for (const QString &file : icons.entryList({"*.png"}, QDir::Files))
    icon.addFile(icons.filePath(file));
  return icon;
}
#endif

namespace npq {
namespace {
constexpr int kRecentMax = 10;

QString plain(const QString &label) { QString s = label; s.remove('&'); return s; }

// "Copy Display as &Value\tCtrl+C" -> label and shortcut.
void splitShortcut(const QString &label, QString *text, QKeySequence *shortcut) {
  const int tab = label.indexOf('\t');
  *text = tab < 0 ? label : label.left(tab);
  *shortcut = tab < 0 ? QKeySequence() : QKeySequence(label.mid(tab + 1));
}

// NPQ_DEBUG_RESIZE=1 prints every resize and what the snap did; =2 also leaves the window as the compositor sized it (what a
// compositor that ignores the size set from here looks like).
int debugResize() { return qEnvironmentVariableIntValue("NPQ_DEBUG_RESIZE"); }

}  // namespace

MainWindow::MainWindow(const QString &facesRoot, QWidget *parent)
    : QMainWindow(parent), facesRoot_(facesRoot), face_(new FaceWidget(this)) {
  static int windows = 0;
  identity_ = QString("%1-%2-%3").arg(QDateTime::currentDateTime().toString("yyyyMMddHHmmsszzz")).arg(QCoreApplication::applicationPid()).arg(++windows);
  setWindowTitle("Nonpareil+");
  setAcceptDrops(true);   // a state file, or a program dropped on the HP-75
  Hp75HpilWindow::startup();   // the HP-75's drive, printer and DOSLINK, before any calculator opens
  applyCoreSettings();   // before any calculator opens: the keyboard map, the mnemonics, the clock
  cardCatalog_ = new CardCatalog(facesRoot_);   // the cards folder, opened when the first card is shown or the library is
  face_->setCardCatalogProvider([this] { return cardCatalog_->get(); });
  if (QGuiApplication::platformName().contains("wayland")) setBoxedFace(true);
  else if (translucentPlatform(QGuiApplication::platformName())) {   // X11 (also Wayland through XWayland): the margin and the face's corners show what is behind
    setAttribute(Qt::WA_TranslucentBackground, true);
    face_->setTransparentMargins(true);
    // A window system without compositing (WSLg's) draws the transparent parts black whatever the visual says: cut the window to the face.
    if (QGuiApplication::platformName() == "xcb" && !qEnvironmentVariableIsSet("NPQ_NO_SHAPE")) setWindowShape(true);
  }
  setCentralWidget(face_);
  buildMenus();
  refreshCatalog();
  refreshRecent();
  face_->setScaling(scaling());
  connect(&timer_, &QTimer::timeout, this, &MainWindow::tick);
  autosaveTimer_.setInterval(60000);
  connect(&autosaveTimer_, &QTimer::timeout, this, &MainWindow::autosaveDue);
  autosaveAgain_.setSingleShot(true);
  autosaveAgain_.setInterval(1000);
  connect(&autosaveAgain_, &QTimer::timeout, this, &MainWindow::autosaveDue);
  autosaveTimer_.start();
  // Read now: what this session puts aside is for the next start.
  QTimer::singleShot(0, this, [this, kept = takeKept()] {
    static bool told = false;
    if (const QString text = settingsNotice(); !told && !text.isEmpty()) notice(tr("Settings"), text, true);
    told = true;
    if (!kept.isEmpty()) notice(tr("Saved Calculator Kept"), kept);
  });
  clock_.start();
  timer_.start(16);
  connect(face_, &FaceWidget::contextMenuAt, this, [this](const QPoint &at) { showMenusAt(at); });
  shapeTimer_.setSingleShot(true);
  connect(&shapeTimer_, &QTimer::timeout, this, [this] { if (shapeActive()) face_->setReportShape(true); });
  snapTimer_.setSingleShot(true);
  connect(&snapTimer_, &QTimer::timeout, this, [this] {
    snapToProportions();
    settled_ = size();
    ownSize_ = QSize();
    if (!realTimer_.isActive()) face_->setSizing(false);
    rememberShownOrientation();
    if (debugResize())   // did the compositor take the size set from here?
      QTimer::singleShot(300, this, [this] {
        std::fprintf(stderr, "NPQ_DEBUG_RESIZE: 300 ms after the snap the window is %dx%d\n", width(), height());
      });
  });
  aspectTimer_.setSingleShot(true);
  connect(&aspectTimer_, &QTimer::timeout, this, &MainWindow::updateAspect);
  hintTimer_.setSingleShot(true);
  connect(&hintTimer_, &QTimer::timeout, this, [this] { dragged_ = false; dragCtrl_ = -1; updateAspect(); });
  realTimer_.setSingleShot(true);
  connect(&realTimer_, &QTimer::timeout, this, &MainWindow::checkRealSize);
  connect(face_, &FaceWidget::userInput, this, [this] { cancelPaste(false); });
  connect(face_, &FaceWidget::speedHold, this, [this](bool on) {   // 16x while held; "Maximum" is faster already
    if (!face_->app()) return;
    const double chosen = settings().value(QString("speed/%1").arg(QString::fromUtf8(npq_model(face_->app()))),
                                           npq_speed_value(npq_speed_default())).toDouble();
    npq_set_speed(face_->app(), on && chosen != 0 ? 16.0 : chosen);
  });
  face_->mayClose = [this] { return changesMayGo(false) && paperMayGo(); };
  connect(face_, &FaceWidget::closing, this, [this] { calculatorClosing_ = true; keepPaper(); if (option(NPQ_OPT_AUTOSAVE)) autosaveNow(); });   // another calculator takes this one's place
  npq_lp_set_keep_awake(settings().value("panamatik/disableSleep", false).toBool());
  npq_lp_set_guise(settings().value("panamatik/showKeys", true).toBool());
  connect(face_, &FaceWidget::faceChanged, this, [this] {
    refreshShape();   // another calculator: never the old one's shape
    updateBoxing();   // the face's own proportions decide whether it is boxed
    applyTitle(); applyIcon(); refreshEnabled(); updateTools(); updateViewExtras();
    // Another skin of the same calculator leaves the program, and the edits not applied yet, as they are.
    const bool replaced = std::exchange(calculatorClosing_, false);
    if (!restoringTools_) followTools(replaced);
  });
  {   // the display fonts chosen earlier apply to every calculator
    const int f41 = npq_hp41_font_find(settings().value("display/hp41Font").toString().toUtf8().constData());
    if (f41 >= 0) npq_hp41_set_font(nullptr, f41);
    const int f75 = npq_hp75_font_find(settings().value("display/hp75Font").toString().toUtf8().constData());
    if (f75 >= 0) npq_hp75_set_font(nullptr, f75);
  }
  applyIcon();
  refreshEnabled();
  restoreGeometry(settings().value("window/geometry").toByteArray());
  // Reopening maximized, remember the normal window before the manager resizes it.
  if (isMaximized() || isFullScreen()) normalSize_ = normalGeometry().size();
  reopenMaximized_ = isMaximized() && !isFullScreen() && QGuiApplication::platformName() == "xcb";
  applyOptions();
}

MainWindow::~MainWindow() {
  npq_claim_release(keeper_);
  cancelPaste(false);
  npq_audio_stop();
  delete cardLibrary_;   // it reads the catalog
  cardLibrary_ = nullptr;
  delete cardCatalog_;
}

void MainWindow::tick() {
  const qint64 now = clock_.elapsed();
  const double seconds = std::min(0.25, (now - lastTick_) / 1000.0);
  lastTick_ = now;
  face_->step(seconds);
  if (face_->app() && npq_hpil_doslink_error(face_->app()))
    notice(tr("DOSLINK"), tr("The output file could not be written completely. Check the folder and free space, use Clear pointer and send again."), true);
  keeperRetry(now);
  if (programMemory_ && programMemory_->isVisible() && programMemory_->cardRead()) cardChanged();
  // The Panamatik board's calculator can change at any time (its own model menu): the keys and the name under them follow, as on Windows.
  if (face_->app() && npq_lp_present(face_->app()) && toolModel_ != QString::fromUtf8(npq_model(face_->app()))) {
    followTools(true, true);
    updateTools();
  }
  if (face_->app() && npq_lp_guise_update(face_->app())) face_->refresh();
  if (face_->app() && npq_paper_revision(face_->app()) != paperKept_) {   // printed, advanced or torn off: kept once it has rested
    if (paperChangedAt_ < 0) paperChangedAt_ = now;
    else if (now - paperChangedAt_ >= 2000) keepPaper();
  }
  if (paste_) pasteTick();   // once after each slice of calculator time, as on Windows: a tick between slices would see an idle CPU
  if (sound_) npq_audio_pump();
}

void MainWindow::setSoundEnabled(bool allowed) {
  soundAllowed_ = allowed;
  applySound();
}

void MainWindow::applySound() {
  const bool on = soundAllowed_ && settings().value("sound", true).toBool();
  sound_ = on && npq_audio_start();
  if (!on) npq_audio_stop();
}

bool MainWindow::option(unsigned bit) const {
  // On by default: Auto Save On Exit, and the title and menu bars.
  return settings().value(QString("options/%1").arg(bit), bit == NPQ_OPT_EXIT_SAVE || bit == NPQ_OPT_MENU || bit == NPQ_OPT_TITLE).toBool();
}

void MainWindow::setOption(unsigned bit, bool on) {
  settings().setValue(QString("options/%1").arg(bit), on);
  applyOptions();
}

void MainWindow::applyOptions() {
  // Hiding or showing the menu bar changes the window's size by its height, not the face's: the face keeps the size it had.
  const QSize faceBefore = face_->size();
  const bool resizeWindow = isVisible() && !isMaximized() && !isFullScreen() && faceBefore.isValid();
  menuBar()->setVisible(option(NPQ_OPT_MENU));
  if (newWindow_) newWindow_->setEnabled(!option(NPQ_OPT_SINGLE));
  if (resizeWindow && layout()) {
    layout()->activate();
    const QSize grew = faceBefore - face_->size();
    if (grew != QSize(0, 0)) {
      const bool was = fitting_;
      fitting_ = true;   // not a drag: no snap to the face's proportions
      resize(size() + grew);
      fitting_ = was;
    }
    settled_ = size();
  }
  face_->setDragAnywhere(!option(NPQ_OPT_MENU) || !option(NPQ_OPT_TITLE));   // with no menu bar or no title bar the face is what holds the window
  face_->setFrameless(!option(NPQ_OPT_TITLE));
  updateBoxing();
  applyShape();   // the face moved up or down by the menu bar's height
  const bool top = option(NPQ_OPT_TOP), frameless = !option(NPQ_OPT_TITLE);
  if (bool(windowFlags() & Qt::WindowStaysOnTopHint) != top || bool(windowFlags() & Qt::FramelessWindowHint) != frameless) {
    const bool shown = isVisible();
    setWindowFlag(Qt::WindowStaysOnTopHint, top);
    setWindowFlag(Qt::FramelessWindowHint, frameless);
    if (shown) show();   // changing a window flag hides the window
  }
  refreshShape();   // the shape follows the frame and the menu bar
}

QString MainWindow::savedStatePath(const QString &model) const {
  const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/state";
  return dir + "/" + model + ".nst";
}

// Auto Save On Exit: the open calculator's state is kept per model and comes back when that model is opened.
bool MainWindow::saveOnExit() {
  if (!face_->app() || !option(NPQ_OPT_EXIT_SAVE)) return true;
  const QString model = QString::fromUtf8(npq_loaded_model(face_->app()));
  return saveUnder(companion_ ? companionPath(model) : savedStatePath(model), false);
}

// Closing the window: false when Auto Save On Exit cannot write its file and the user does not close without it.
bool MainWindow::stateMayGo() {
  if (stateAsking_) return false;
  while (!saveOnExit()) {
    npq_app *const a = face_->app();
    const QString model = QString::fromUtf8(npq_loaded_model(a));
    QMessageBox box(QMessageBox::Warning, tr("Auto Save On Exit"),
                    tr("The HP-%1 cannot be saved in %2. Check the folder and the free space.\n\n"
                       "If you close without saving, its programs and data are lost.")
                      .arg(model.toUpper(), QDir::toNativeSeparators(QFileInfo(companion_ ? companionPath(model) : savedStatePath(model)).absolutePath())),
                    QMessageBox::NoButton, this);
    box.setObjectName("exitSaveAsk");
    QPushButton *again = box.addButton(tr("Try Again"), QMessageBox::AcceptRole);
    QPushButton *other = box.addButton(tr("Save As..."), QMessageBox::ActionRole);
    QPushButton *without = box.addButton(tr("Close Without Saving"), QMessageBox::DestructiveRole);
    QPushButton *stay = box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(stay);
    box.setEscapeButton(stay);
    stateAsking_ = true;
    box.exec();
    const bool saved = box.clickedButton() == other && face_->app() == a && saveStateAs();
    stateAsking_ = false;
    if (face_->app() != a || ended_) return false;
    if (saved || box.clickedButton() == without) return true;
    if (box.clickedButton() != again && box.clickedButton() != other) return false;
  }
  return true;
}

static QByteArray bytes(const QString &name) {
  QFile f(name);
  return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
// A file as it is now: name, size, time in milliseconds and SHA-256 of the content; empty when it cannot be read.
static QString fileRecord(const QString &path) {
  const QFileInfo info(path);
  QFile file(path);
  QCryptographicHash hash(QCryptographicHash::Sha256);
  if (path.isEmpty() || info.isSymLink() || !info.isFile() || !file.open(QIODevice::ReadOnly) || !hash.addData(&file)) return QString();
  return QString("%1 %2 %3 %4").arg(info.fileName()).arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch()).arg(QString::fromLatin1(hash.result().toHex()));
}
// A copy made in an action that then failed. It goes only when it is still as it was right after it was made.
static void removeMade(const QString &path, const QString &made) {
  if (!made.isEmpty() && fileRecord(path) == made) QFile::remove(path);
}
static QByteArray contentHash(const QByteArray &content) { return QCryptographicHash::hash(content, QCryptographicHash::Sha256).toHex(); }

// The only place that writes a calculator's own files. A calculator that was started new leaves what was saved before under
// a name of its own, which is never deleted: when it cannot be renamed, nothing is written. Nothing is written either as long
// as nothing was done with the new calculator. The same holds for a resumed calculator and a state that it does not have.
bool MainWindow::saveUnder(const QString &path, bool automatic) {
  const QString model = QString::fromUtf8(npq_loaded_model(face_->app()));
  const QString stamp = QDateTime::currentDateTime().toString("yyyyMMdd-HHmmsszzz");
  if (!QFileInfo::exists(path) && npq_blank(face_->app())) return true;
  QStringList kept;
  QDir().mkpath(QFileInfo(path).absolutePath());
  const QStringList own = companion_ ? QStringList{companionPath(model)} : QStringList{autosavePath(model), savedStatePath(model)};
  QStringList held;
  QByteArray first;
  for (const QString &file : own) {
    if (QFileInfo(file).size() == 0) continue;
    const QByteArray now = bytes(file);
    const bool readable = !now.isEmpty();
    if (readable && (now == first || stateKnown(model, now))) continue;
    if (!npq_used(face_->app())) return true;
    first = now;
    held << file;
    kept << QFileInfo(file).absolutePath() + "/" + model + "-kept-" + stamp + ".nst";
  }
  // Said once for each model; for a resumed calculator each time, as nobody expects a second state there.
  const bool other = resumed_ || !line_.isEmpty();   // this calculator was saved before, or resumed
  const QString note = (other ? "keptOther/" : "kept/") + model;
  const QStringList noted = settings().value(note).toStringList();
  const bool told = !other && settings().contains(note);
  if (!kept.isEmpty() && !told) {   // noted before it, for a crash in between
    settings().setValue(note, noted + kept);
    settings().sync();
  }
  bool ok = true;
  qsizetype moved = 0;
  while (ok && moved < held.size()) if ((ok = QFile::rename(held[moved], kept[moved]))) moved++;
  ok = ok && (automatic ? npq_state_save_auto(face_->app(), path.toUtf8().constData()) : npq_state_save(face_->app(), path.toUtf8().constData()));
  if (!ok) {
    while (moved--) QFile::rename(kept[moved], held[moved]);
    if (!kept.isEmpty() && !told) {
      if (noted.isEmpty()) settings().remove(note);
      else settings().setValue(note, noted);
    }
    return false;
  }
  noteSave(model, path, bytes(path));
  return true;
}

// At the start of the program: the settings have the files. For a new calculator once for each model, "told" from then on.
QString MainWindow::takeKept() {
  QString text;
  for (const bool other : {false, true}) {
    const QString group = other ? "keptOther/" : "kept/";
    QStringList models, folders;
    for (const QString &key : settings().allKeys()) {
      if (!key.startsWith(group)) continue;
      QStringList files = settings().value(key).toStringList();
      if (files.value(0) == "told") continue;
      if (other) settings().remove(key);
      else settings().setValue(key, "told");
      files.removeIf([](const QString &file) { return !QFileInfo::exists(file); });
      if (files.isEmpty()) continue;
      models << "HP-" + key.mid(group.size()).toUpper();
      for (const QString &file : files) folders << QDir::toNativeSeparators(QFileInfo(file).absolutePath());
    }
    folders.removeDuplicates();
    if (models.isEmpty()) continue;
    if (!text.isEmpty()) text += "\n\n";
    text += (other ? tr("There was another saved state of the %1 than the one in use. It was not replaced, it is kept in:\n%2\n\n"
                        "File > Open State opens it: the files with \"-kept-\" and the time in their names.")
                   : tr("A new %1 was started. What was saved before was not replaced, it is kept in:\n%2\n\n"
                        "File > Open State opens it: the files with \"-kept-\" and the time in their names.")).arg(models.join(", "), folders.join("\n"));
  }
  return text;
}

// MODEL-order.list in the autosave folder has a line for each file that this program saved the calculator in: which one, a number that
// grows with every save, the SHA-256 of what was written, and those of the other files' contents that this state came from. The
// number says which state is newer without the clock, which can be set back. That a state went on from another only its line says.
QMap<QString, MainWindow::SavedState> MainWindow::saveOrder(const QString &model) const {
  static const QRegularExpression form("^(autosave|state|reset) ([1-9][0-9]{0,17}) ([0-9a-f]{64})((?: [0-9a-f]{64})*)$");
  QMap<QString, SavedState> order;
  const QStringList lines = QString::fromLatin1(bytes(orderPath(model))).split('\n', Qt::SkipEmptyParts);
  for (const QString &line : lines) {
    const QRegularExpressionMatch m = form.match(line);
    if (!m.hasMatch() || order.contains(m.captured(1))) return {};   // damaged: nothing is known
    order[m.captured(1)] = {m.captured(2).toULongLong(), m.captured(3).toLatin1(), m.captured(4).toLatin1().simplified().split(' ')};
  }
  return order;
}

QString MainWindow::orderPath(const QString &model) const { return QFileInfo(autosavePath(model)).absolutePath() + "/" + model + "-order.list"; }

// The number of the save that wrote this content, 0 when that is not known.
quint64 MainWindow::saveNumber(const QString &model, const QByteArray &content) const {
  const QByteArray hash = contentHash(content);
  quint64 number = 0;
  for (const SavedState &saved : saveOrder(model)) if (saved.hash == hash) number = std::max(number, saved.number);
  return number;
}

// The open calculator has just been written into this file.
void MainWindow::noteSave(const QString &model, const QString &path, const QByteArray &content) {
  const QByteArray hash = contentHash(content);
  written_ = path;
  writtenHash_ = hash;
  const QFileInfo file(path);
  const QString name = file == QFileInfo(autosavePath(model)) ? "autosave" : file == QFileInfo(savedStatePath(model)) ? "state"
                       : file == QFileInfo(factoryResetFolder() + "/" + model + ".nst") ? "reset" : QString();
  if (!name.isEmpty() && !companion_) {
    auto order = saveOrder(model);
    SavedState now{1, hash, {}};
    for (auto it = order.cbegin(); it != order.cend(); ++it) {
      now.number = std::max(now.number, it->number + 1);
      if (it.key() != name && line_.contains(it->hash)) now.line << it->hash;
    }
    order[name] = now;
    QByteArray text;
    for (auto it = order.cbegin(); it != order.cend(); ++it) {
      text += it.key().toLatin1() + " " + QByteArray::number(it->number) + " " + it->hash;
      for (const QByteArray &from : it->line) if (!from.isEmpty()) text += " " + from;
      text += "\n";
    }
    QDir().mkpath(QFileInfo(orderPath(model)).absolutePath());
    QSaveFile list(orderPath(model));   // when it cannot be written, nothing is known of the content of the file, and it is kept
    if (list.open(QIODevice::WriteOnly) && list.write(text) == text.size()) list.commit();
  }
  line_ << hash;
}

// This content and the states it came from.
QSet<QByteArray> MainWindow::lineOf(const QString &model, const QByteArray &content) const {
  const QByteArray hash = contentHash(content);
  QSet<QByteArray> line{hash};
  for (const SavedState &saved : saveOrder(model)) if (saved.hash == hash) line.unite(QSet<QByteArray>(saved.line.begin(), saved.line.end()));
  line.remove(QByteArray());
  return line;
}

// A copy of this content was made, or there is one: in this session it may be replaced, and so may the states it came from.
void MainWindow::stateStored(const QByteArray &content) {
  stored_.unite(lineOf(QString::fromUtf8(npq_loaded_model(face_->app())), content));
}

// The open calculator was resumed from this content of the file: it goes on from it and from what that came from.
void MainWindow::savesOpened(const QString &path, const QByteArray &content) {
  lineEnds();
  line_ = lineOf(QString::fromUtf8(npq_loaded_model(face_->app())), content);
  if (!written_.isEmpty() && QFileInfo(path) == QFileInfo(written_)) stored_ << writtenHash_;   // by its own running program, since the copy
  resumed_ = true;
}

// Something else is in the open calculator now, and what was in it has a copy.
void MainWindow::lineEnds() {
  stored_.unite(line_);
  line_.clear();
}

// Whether a file with this content may be replaced: asked before every write, for each of its files, as
// another program can have put a file there. Neither a
// date nor a number is a reason: two windows can have gone on from the same state.
bool MainWindow::stateKnown(const QString &model, const QByteArray &content) const {
  const QByteArray hash = contentHash(content);
  if (line_.contains(hash) || stored_.contains(hash)) return true;
  for (const QString &path : {autosavePath(model), savedStatePath(model)}) {
    const QDir folder = QFileInfo(path).dir();
    for (const QString &name : folder.entryList({model + "-kept-*.nst"}, QDir::Files)) if (bytes(folder.filePath(name)) == content) return true;
  }
  const QString copy = lastCopy(model);
  return !copy.isEmpty() && bytes(copy) == content;
}

// The newest state that was put aside for this calculator.
QString MainWindow::newestKept() const {
  QFileInfo newest;
  if (!face_->app()) return QString();
  const QString model = QString::fromUtf8(npq_loaded_model(face_->app()));
  for (const QString &path : {autosavePath(model), savedStatePath(model)})
    for (const QFileInfo &info : QFileInfo(path).dir().entryInfoList({model + "-kept-*.nst"}, QDir::Files))
      if (newest.filePath().isEmpty() || info.fileName() > newest.fileName()) newest = info;
  return newest.filePath();
}

// The printed paper of each calculator model is kept between sessions, as on Windows and Android: written when the calculator closes
// or another one opens, and two seconds after it changes while it runs; read back whenever that model opens, whichever state it
// resumes. Tearing the paper off empties the file.
QString MainWindow::paperPath(const QString &model) const {
  return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/Paper/" + model + ".paper";
}

bool MainWindow::keepPaper(bool tell) {
  npq_app *a = face_->app();
  paperChangedAt_ = -1;
  if (!a || !npq_has_paper(a) || !npq_known_model(npq_loaded_model(a))) return true;
  const unsigned revision = npq_paper_revision(a);
  if (paperSaved_ == revision) return true;
  if (companion_) { paperKept_ = revision; return true; }   // the keeper's roll is not this window's to replace
  const QString path = paperPath(QString::fromUtf8(npq_loaded_model(a)));
  QDir().mkpath(QFileInfo(path).absolutePath());
  const bool kept = npq_paper_file(a, path.toUtf8().constData(), true), news = paperKept_ != revision;
  // A failed write waits for the next print, another calculator or the end: not for the next tick.
  paperKept_ = revision;
  if (kept) {
    paperSaved_ = revision;
    paperFailed_ = false;
  } else if (tell && news && !paperFailed_) {
    paperFailed_ = true;
    notice(tr("Printer Paper"), tr("Cannot save the printer paper in %1. Check the folder and the free space. "
                                   "Saving is tried again when something is printed or the calculator is closed.")
                                  .arg(QDir::toNativeSeparators(QFileInfo(path).absolutePath())), true);
  }
  return kept || paperSaved_ == revision || !npq_paper_lines(a);
}

bool MainWindow::paperMayGo() {
  if (paperAsking_) return false;
  for (;;) {
    npq_app *const a = face_->app();
    if (keepPaper(false)) return true;
    paperFailed_ = true;   // said here
    const QString model = QString::fromUtf8(npq_loaded_model(a));
    QMessageBox box(QMessageBox::Warning, tr("Printer Paper"),
                    tr("The HP-%1's printer paper cannot be saved in %2. Check the folder and the free space.\n\n"
                       "If you continue without the paper, what is printed on it is lost.")
                      .arg(model.toUpper(), QDir::toNativeSeparators(QFileInfo(paperPath(model)).absolutePath())), QMessageBox::NoButton, this);
    box.setObjectName("paperAsk");
    QPushButton *again = box.addButton(tr("Try Again"), QMessageBox::AcceptRole);
    QPushButton *other = box.addButton(tr("Save As..."), QMessageBox::ActionRole);
    QPushButton *without = box.addButton(tr("Continue Without Paper"), QMessageBox::DestructiveRole);
    QPushButton *stay = box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(stay);
    box.setEscapeButton(stay);
    // Qt on macOS does not close a QMessageBox for Escape delivered with sendEvent.
    struct EscapeCloses : QObject {
      QPushButton *stay;
      bool eventFilter(QObject *, QEvent *e) override {
        if (e->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) {
          stay->click();
          return true;
        }
        return false;
      }
    } escape;
    escape.stay = stay;
    box.installEventFilter(&escape);
    paperAsking_ = true;
    box.exec();
    bool saved = false;
    if (box.clickedButton() == other && face_->app() == a) {
      QString type;
      const QString path = saveName(QFileDialog::getSaveFileName(this, tr("Export Printer Paper"), model + "-paper.png",
                                                                 tr("PNG image (*.png);;Portable bitmap (*.pbm);;Text file (*.txt)"), &type), type);
      saved = !path.isEmpty() && face_->app() == a && (path.endsWith(".txt", Qt::CaseInsensitive) ? paperSaveText(path) : paperExport(path));
    }
    paperAsking_ = false;
    if (face_->app() != a || ended_) return false;
    if (saved || box.clickedButton() == without) return true;
    if (box.clickedButton() != again && box.clickedButton() != other) return false;
  }
}

// Closing the window without Auto Save On Exit, or changing the calculator without Auto Save Files, after a change that is in no
// file. A save that is cancelled or fails keeps the calculator too.
bool MainWindow::toolsMayGo() {
  if (changesAsking_ || QApplication::activeModalWidget()) return false;
  // X and Escape hide a tool. Its fields are still there on reopening,
  // so even a hidden tool participates when the calculator is replaced.
  auto pending = [](void *context, np_tool_edit edit) {
    auto *w = static_cast<MainWindow *>(context);
    auto *memory = static_cast<MemoryEditWindow *>(w->memoryTools_[3]);
    switch (edit) {
      case NP_EDIT_PROGRAM: return w->programMemory_ && w->programMemory_->hasEdits();
      case NP_EDIT_STACK: return w->stack_ && w->stack_->hasEdits();
      case NP_EDIT_DEBUGGER: return w->internalDebugger_ && w->internalDebugger_->hasEdits();
      case NP_EDIT_HPIL: case NP_EDIT_PILBOX: case NP_EDIT_INFRARED: case NP_EDIT_THERMAL: case NP_EDIT_SERIAL: {
        auto *link = w->links_[edit - NP_EDIT_HPIL];
        return link && link->hasEdits();
      }
      case NP_EDIT_RAM: return memory && memory->registerEdited();
      case NP_EDIT_ALPHA: return memory && memory->alphaEdited();
      case NP_EDIT_FLAG: return memory && memory->flagEdited();
      default: return false;  // no separate editor or a modal dialog
    }
  };
  char message[512];
  if (!np_tool_question(message, sizeof message, this, pending)) return true;
  const QScopedValueRollback<bool> asking(changesAsking_, true);
  QMessageBox box(QMessageBox::Question, tr("Discard edits?"), QString::fromUtf8(message),
                  QMessageBox::Yes | QMessageBox::No, this);
  box.setObjectName("toolEditsAsk");
  box.setDefaultButton(QMessageBox::No);
  return box.exec() == QMessageBox::Yes;
}

bool MainWindow::changesMayGo(bool closing, bool autosave, bool *discarded) {
  if (changesAsking_ || paperAsking_) return false;
  if (changesSettled_ && !closing) return true;
  if (!toolsMayGo()) return false;
  npq_app *const a = face_->app();
  if (!a || (closing && option(NPQ_OPT_EXIT_SAVE)) || !npq_changed(a)) return true;
  // A program that is running stays a change, but the file is of this moment. A second window's file is not offered again.
  if (!closing && autosave && option(NPQ_OPT_AUTOSAVE) && autosaveNow() && !companion_) return true;
  const QString model = QString::fromUtf8(npq_loaded_model(a));
  QMessageBox box(QMessageBox::Question, tr("Save Changes"),
                  tr("Do you want to save the changes to the HP-%1?\n\nIf you don't save, its programs and data are lost.\n\n"
                     "Settings > %2 saves without asking.").arg(model.toUpper(), closing ? tr("Auto Save On Exit") : tr("Auto Save Files")), QMessageBox::NoButton, this);
  box.setObjectName("changesAsk");
  QPushButton *save = box.addButton(tr("Save..."), QMessageBox::AcceptRole);
  QPushButton *without = box.addButton(tr("Don't Save"), QMessageBox::DestructiveRole);
  QPushButton *stay = box.addButton(QMessageBox::Cancel);
  box.setDefaultButton(save);
  box.setEscapeButton(stay);
  // Qt on macOS does not close a QMessageBox for Escape delivered with sendEvent.
  struct EscapeCloses : QObject {
    QPushButton *stay;
    bool eventFilter(QObject *, QEvent *e) override {
      if (e->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Escape) {
        stay->click();
        return true;
      }
      return false;
    }
  } escape;
  escape.stay = stay;
  box.installEventFilter(&escape);
  changesAsking_ = true;
  box.exec();
  const bool saved = box.clickedButton() == save && face_->app() == a && !ended_ && saveStateAs(model + ".nst");
  changesAsking_ = false;
  if (face_->app() != a || ended_) return false;
  if (discarded) *discarded = box.clickedButton() == without;
  return saved || box.clickedButton() == without;
}

void MainWindow::resumePaper() {
  keeperFollow();
  npq_app *a = face_->app();
  paperChangedAt_ = -1;
  if (!a) return;
  if (npq_has_paper(a) && npq_known_model(npq_loaded_model(a)))
    npq_paper_file(a, paperPath(QString::fromUtf8(npq_loaded_model(a))).toUtf8().constData(), false);
  paperSaved_ = paperKept_ = npq_paper_revision(a);
}

QString MainWindow::autosavePath(const QString &model) const {
  return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/autosave/" + model + ".nst";
}

// The periodic save waits while a key is held, ten seconds at most (np_state_save_free), and while a card is in use.
void MainWindow::autosaveDue() {
  if (changesAsking_ || paperAsking_ || stateAsking_ || !option(NPQ_OPT_AUTOSAVE) || !face_->app()) return;
  if (!npq_save_free(face_->app(), static_cast<unsigned long long>(clock_.elapsed()))) {
    autosaveAgain_.start();
    return;
  }
  if (!autosaveNow() && !autosaveFailed_) {
    autosaveFailed_ = true;
    const QString model = modelId();
    const QString path = companion_ ? companionPath(model) : autosavePath(model);
    notice(tr("Autosave"), tr("Automatic recovery save failed. The previous snapshot is preserved. "
                              "Check the free space and the folder %1. Saving will be tried again in one minute.")
                              .arg(QDir::toNativeSeparators(QFileInfo(path).absolutePath())), true);
  }
}

// A key that is held stays so, and is not down in the file; the previous file is kept when a save fails.
bool MainWindow::autosaveNow() {
  if (!face_->app() || !npq_save_ready(face_->app())) return false;
  keepPaper();   // The recovery file must not get ahead of the two-second paper timer.
  const QString model = QString::fromUtf8(npq_loaded_model(face_->app()));
  if (!saveUnder(companion_ ? companionPath(model) : autosavePath(model), true)) return false;
  autosaveFailed_ = false;
  if (!companion_) npq_set_saved(face_->app());   // a companion's file is not offered again: the question at close stays
  return true;
}

QString MainWindow::companionPath(const QString &model) const {
  return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/autosave/" + identity_ + "-" + model + ".companion.nst";
}

void MainWindow::keeperFollow() {
  npq_app *a = face_->app();
  const QString model = a && npq_known_model(npq_loaded_model(a)) ? QString::fromUtf8(npq_loaded_model(a)) : QString();
  const bool was = companion_ && model == keeperModel_;
  npq_claim *next = model.isEmpty() ? nullptr : npq_claim_keeper(model.toUtf8().constData());
  npq_claim_release(keeper_);
  keeper_ = next;
  keeperModel_ = model;
  keeperTried_ = clock_.elapsed();
  companion_ = !model.isEmpty() && !next;
  // A companion that loads its own calculator again after the keeper has gone takes over, as on the timer.
  if (was && next) { companion_ = true; takeOver(model, true); }
  if (companion_ && !was) {
    const QString kept = npq_capabilities(a) & NPQ_CAP_PRINTER ? tr("autosave and paper") : tr("autosave");
    notice(tr("Also open in another window"),
           tr("The HP-%1 is also open in another window, which keeps its %2. Changes here are saved separately. "
              "Use File > Save State As to keep them.").arg(model.toUpper(), kept));
  }
}

// A companion asks every 5 s whether the keeper has gone.
void MainWindow::keeperRetry(qint64 now) {
  if (!companion_ || !face_->app() || now - keeperTried_ < 5000) return;
  keeperTried_ = now;
  if (!keeper_) keeper_ = npq_claim_keeper(keeperModel_.toUtf8().constData());
  // Saved at once here, so that there is a state of this window to resume. Not when it takes over while loading a calculator:
  // that one is still empty, and afterOpen is about to bring the saved one back.
  if (keeper_ && takeOver(keeperModel_) && option(NPQ_OPT_AUTOSAVE)) autosaveNow();
}

// The window that has gone saved its calculator under the names this one writes from now on: a copy of each stays. When a
// copy cannot be made, this window stays a companion and writes neither file.
bool MainWindow::takeOver(const QString &model, bool reopening) {
  const QString stamp = QDateTime::currentDateTime().toString("yyyyMMdd-HHmmsszzz");
  QStringList copies, made;
  for (const QString &path : {autosavePath(model), savedStatePath(model)}) {
    if (!QFileInfo::exists(path)) continue;
    const QString copy = QFileInfo(path).absolutePath() + "/" + model + "-other-window-" + stamp + ".nst";
    if (!QFile::copy(path, copy)) {
      for (qsizetype i = 0; i < copies.size(); i++) removeMade(copies[i], made[i]);
      npq_claim_release(keeper_);
      keeper_ = nullptr;
      return false;
    }
    copies << copy;
    made << fileRecord(copy);
  }
  // A newly opened calculator reads the roll in resumePaper. A running one
  // either follows the latest roll or keeps both if it printed independently.
  QString paperCopy;
  npq_app *a = face_->app();
  if (!reopening && npq_has_paper(a)) {
    const QString path = paperPath(model);
    const bool printed = npq_paper_revision(a) != paperSaved_;
    bool ok = true;
    if (printed && QFileInfo::exists(path)) {
      paperCopy = QFileInfo(path).absolutePath() + "/" + model + "-other-window-" + stamp + ".paper";
      ok = QFile::copy(path, paperCopy);
    } else if (!printed) {
      if (QFileInfo::exists(path)) ok = npq_paper_file(a, path.toUtf8().constData(), false);
      else if (npq_paper_lines(a)) npq_paper_clear(a);   // torn off in the other window
      if (ok) paperSaved_ = npq_paper_revision(a);
    }
    if (!ok) {
      for (qsizetype i = 0; i < copies.size(); i++) removeMade(copies[i], made[i]);
      npq_claim_release(keeper_);
      keeper_ = nullptr;
      return false;
    }
    paperKept_ = paperSaved_;
    paperChangedAt_ = -1;
  }
  companion_ = false;
  for (const QString &copy : std::as_const(copies)) stateStored(bytes(copy));
  const QString kept = npq_capabilities(a) & NPQ_CAP_PRINTER ? tr("autosave and paper") : tr("autosave");
  QString text = tr("This window now keeps the HP-%1's %2.").arg(model.toUpper(), kept);
  if (!paperCopy.isEmpty()) text += "\n\n" + tr("The other window's paper was kept in %1.").arg(QDir::toNativeSeparators(paperCopy));
  if (!copies.isEmpty())
    text += "\n\n" + tr("What the other window saved was kept. File > Open State opens it:") + "\n" + copies.join("\n");
  notice(tr("Also open in another window"), text);
  return true;
}

QString MainWindow::latestState(const QString &model, bool *autosaved, QDateTime *when, bool withAutosave) const {
  QString best;
  QDateTime bestTime;
  quint64 bestNumber = 0;
  bool bestAuto = false;
  // The fresh state Factory Reset wrote counts too, as on Windows: a state saved before the reset must not bring back what it cleared.
  for (int i = withAutosave ? 0 : 1; i < 3; i++) {
    const QString path = i == 0 ? autosavePath(model) : i == 1 ? savedStatePath(model) : factoryResetFolder() + "/" + model + ".nst";
    const QFileInfo info(path);
    if (!info.exists() || info.size() == 0) continue;
    // The order of the saves where it is known, else their dates.
    const quint64 number = saveNumber(model, bytes(path));
    if (best.isEmpty() || (number && bestNumber ? number > bestNumber : info.lastModified() > bestTime)) {
      best = path;
      bestTime = info.lastModified();
      bestNumber = number;
      bestAuto = i != 1;
    }
  }
  if (autosaved) *autosaved = bestAuto;
  if (when) *when = bestTime;
  return best;
}

void MainWindow::setScaling(int mode) {
  settings().setValue("scaling", mode);
  face_->setScaling(mode);
}
int MainWindow::scaling() const { return settings().value("scaling", 0).toInt(); }

// Paste goes on only while this window is the active one, as on Windows.
void MainWindow::changeEvent(QEvent *e) {
  if (e->type() == QEvent::ActivationChange && !isActiveWindow() && paste_ && !(stack_ && stack_->isActiveWindow()))
    cancelPaste(true);
  QMainWindow::changeEvent(e);
  if (e->type() == QEvent::WindowStateChange && shapeActive()) shapeTimer_.start(80);
  if (e->type() == QEvent::WindowStateChange) {
    const bool large = isMaximized() || isFullScreen();
    const bool wasLarge = static_cast<QWindowStateChangeEvent *>(e)->oldState() & (Qt::WindowMaximized | Qt::WindowFullScreen);
    npq_app *a = face_->app();
    if (large) { largeSize_ = size(); pendingZoom_ = false; }
    if (large && !wasLarge && a) {
      normalShown_ = npq_shown_orientation(a);
      if (normalSize_.isEmpty()) normalSize_ = ownSize_.isEmpty() ? settled_ : ownSize_;   // also a size set a moment ago, as by Zoom
    }
    if (wasLarge && !large) {   // restored: the face it had, also when it was turned meanwhile; a lock keeps the face it holds
      const bool turned = std::exchange(turnedInPlace_, false);
      if (a && !npq_orientation_lock(a) && (turned || npq_keep_proportions(face_->adaptive(), keepProportions(), false)) && npq_show_orientation(a, normalShown_))
        face_->syncDesign();
      snapTimer_.start(120);
    }
    updateBoxing();   // maximized: the face keeps its proportions in the window, with a margin
    if (large != wasLarge) face_->refresh();
  }
}

// A name typed into a save dialog without an extension gets the one of the file type chosen there, so the file is written in that
// format and the open dialogs list it afterwards.
QString MainWindow::saveName(const QString &path, const QString &chosenType) {
  if (path.isEmpty() || !QFileInfo(path).suffix().isEmpty()) return path;
  const QRegularExpressionMatch match = QRegularExpression("\\*\\.([A-Za-z0-9]+)").match(chosenType);
  if (!match.hasMatch()) return path;
  const QString full = path + "." + match.captured(1);
  return mayReplace(full) ? full : QString();
}

// The save dialog asked about the name as typed; a name completed afterwards may be another file's, so that one is asked about here.
bool MainWindow::mayReplace(const QString &path) {
  if (!QFileInfo::exists(path)) return true;
  return QMessageBox::question(QApplication::activeWindow(), tr("Save"), tr("%1 already exists.\nDo you want to replace it?").arg(QFileInfo(path).fileName()),
                               QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
}

void MainWindow::sessionEnds() {
  sessionEndAt_ = clock_.elapsed();
  keepForExit();
}

void MainWindow::endNow() {
  ended_ = true;
  sessionEnds();   // here: while File > Exit waits for an answer, Qt passes over a second close
  close();
}

void MainWindow::keepForExit(bool discarded) {
  rememberShownOrientation();
  keepPaper(false);   // the window is going
  if (!discarded && option(NPQ_OPT_AUTOSAVE)) autosaveNow();
  saveOnExit();
  settings().setValue("window/geometry", saveGeometry());
  settings().sync();
}

void MainWindow::closeEvent(QCloseEvent *e) {
  // The user closes it, not the end of the session (its close can come soon after it asked) or a signal: only then is there someone to ask.
  const bool ending = sessionEndAt_ >= 0 && clock_.elapsed() - sessionEndAt_ < 30000;
  bool discarded = false;
  if ((e->spontaneous() || exitAsked_) && !ending && !(changesMayGo(true, true, &discarded) && paperMayGo() && stateMayGo()) && !ended_) {
    exitAsked_ = false;
    e->ignore();
    return;
  }
  // The close is final. A tick while the window closes could write another
  // HP-75 disc sector after the calculator's record pointer has been saved.
  timer_.stop();
  keepForExit(discarded);
  // As on Windows: with Auto Save On Exit, a companion says where its calculator went. Not when the session or a signal ends the program.
  if (companion_ && face_->app() && !ended_ && option(NPQ_OPT_EXIT_SAVE) && QFileInfo::exists(companionPath(keeperModel_)) && (e->spontaneous() || exitAsked_))
    QMessageBox::information(this, tr("Auto Save On Exit"),
        tr("The HP-%1 is also open in another window, which keeps its autosave.\n\nThis window's calculator was saved to:\n%2\n\n"
           "File > Open State opens it.").arg(keeperModel_.toUpper(), companionPath(keeperModel_)));
  exitAsked_ = false;
  QMainWindow::closeEvent(e);
}

QAction *MainWindow::add(QMenu *menu, const QString &text, const std::function<void()> &run, const QKeySequence &shortcut) {
  QAction *a = menu->addAction(text);
  if (!shortcut.isEmpty()) a->setShortcut(shortcut);
  connect(a, &QAction::triggered, this, [run] { run(); });
  return a;
}

void MainWindow::error(const QString &title, const QString &text) {
  QMessageBox::warning(this, title, text);
}

// What a restore or a V41 configuration had to leave out (a module that cannot be installed with another), as on Windows.
// Called right after the restore, whose notice is the one read; shown once the window is up again.
void MainWindow::tellLeftOut(const QString &title) {
  const QString text = QString::fromUtf8(npq_state_notice());
  if (!text.isEmpty()) QTimer::singleShot(0, this, [this, title, text] { notice(title, text); });
}

// A saved state that could not be restored (a module's file that is gone, say): the calculator goes on without it, and its next save must not
// replace the only copy. The file is set aside under a name of its own, and the message says why and where.
void MainWindow::setStateAside(const QString &title, const QString &state, const QString &reason, bool fresh) {
  const QFileInfo info(state);
  const QString aside = QString("%1/%2-not-restored-%3.nst").arg(info.path(), info.completeBaseName(), QDateTime::currentDateTime().toString("yyyyMMdd-HHmmsszzz"));
  const bool kept = QFile::rename(state, aside);
  const QString why = reason.isEmpty() ? tr("Check the model, file and module paths.") : reason;
  const QString text = tr("The saved state could not be restored. %1 %2\n\n")
                           .arg(why, fresh ? tr("A new calculator was started.") : tr("The open calculator was kept.")) +
                       (kept ? tr("The saved state was kept as:\n%1\n\nFile > Open State opens it.").arg(aside)
                             : tr("It could not be set aside, and the next save replaces it. To keep it, copy this file now:\n%1").arg(state));
  QTimer::singleShot(0, this, [this, title, text] { notice(title, text, true); });
}

void MainWindow::buildMenus() {
  buildFileMenu();
  buildEditMenu();
  buildViewMenu();
  buildToolsMenu();
  buildHelpMenu();
}

void MainWindow::buildFileMenu() {
  fileMenu_ = menuBar()->addMenu(tr("&File"));
  // With Single Instance on, the new start would only bring this window forward: the item is grayed then, as on Windows.
  newWindow_ = add(fileMenu_, tr("&New Window"), [this] {
    if (!QProcess::startDetached(QApplication::applicationFilePath(), facesRoot_.isEmpty() ? QStringList() : QStringList{"-f", facesRoot_}))
      error(tr("New Window"), tr("Nonpareil+ could not start a new window."));
  }, QKeySequence::New);
  fileMenu_->addSeparator();
  chooseMenu_ = fileMenu_->addMenu(tr("&Choose Calculator"));
  add(fileMenu_, tr("&Open Calculator..."), [this] { openCalculatorDialog(); }, QKeySequence::Open);
  skinMenu_ = fileMenu_->addMenu(tr("Select s&kin"));
  needsCalculator_ << skinMenu_->menuAction();
  connect(skinMenu_, &QMenu::aboutToShow, this, [this] { refreshSkinMenus(); });
  firmwareMenu_ = fileMenu_->addMenu(tr("F&irmware"));
  firmwareMenu_->menuAction()->setEnabled(false);
  connect(fileMenu_, &QMenu::aboutToShow, this, [this] {
    npq_app *a = face_->app();
    firmwareChoices_ = a ? npq_firmware_count(a) : 0;
    if (firmwareChoices_ == 1 && !qstrcmp(npq_firmware_current(a), npq_firmware_name(a, 0)))
      firmwareChoices_ = 0;
    firmwareMenu_->menuAction()->setEnabled(firmwareChoices_ || (a && npq_lp_present(a)));
  });
  connect(firmwareMenu_, &QMenu::aboutToShow, this, [this] { refreshFirmwareMenu(); });
  recentMenu_ = fileMenu_->addMenu(tr("&Recent Calculators"));
  fileMenu_->addSeparator();
  needsCalculator_ << add(fileMenu_, tr("Open S&tate..."), [this] { openState(); });
  needsCalculator_ << add(fileMenu_, tr("&Save State As..."), [this] { saveStateAs(); }, QKeySequence::Save);
  // The HP-41's files, shown for an HP-41 (as the Windows menu does).
  const auto hp41 = [](npq_app *a) { return npq_has_capability(a, NPQ_CAP_HP41); };
  addEntry(fileMenu_, tr("New &HP-41 Session..."), hp41, [this] { newHp41Session(); });
  addEntry(fileMenu_, tr("Import &V41 Configuration..."), hp41, [this] { importV41(); });
  addEntry(fileMenu_, tr("&Export V41 Configuration..."), hp41, [this] { exportV41(); });
  addEntry(fileMenu_, tr("Import HP-41 &DM41 Dump..."), hp41, [this] { importDump(); });
  addEntry(fileMenu_, tr("Export HP-41 D&M41 Dump..."), hp41, [this] { exportDump(); });
  fileMenu_->addSeparator();
  add(fileMenu_, tr("Settin&gs..."), [this] { showSettings(); });
  add(fileMenu_, tr("E&xit"), [this] { exitAsked_ = true; close(); }, QKeySequence::Quit);
}

void MainWindow::buildEditMenu() {
  editMenu_ = menuBar()->addMenu(tr("&Edit"));
  int command = 0;
  const char *label = nullptr;
  for (int i = 0; npq_ux_menu(NPQ_MENU_EDIT, i, &command, &label); i++) {
    if (command == NPQ_SEPARATOR) { editMenu_->addSeparator(); continue; }
    QString text;
    QKeySequence shortcut;
    splitShortcut(QString::fromUtf8(label), &text, &shortcut);
    QAction *a = nullptr;
    switch (command) {
      case NPQ_EDIT_PAUSE: a = add(editMenu_, text, [this] { togglePause(); }); a->setCheckable(true); pause_ = a; break;
      case NPQ_EDIT_RESET: a = add(editMenu_, text, [this] { resetCalculator(); }); break;
      case NPQ_EDIT_COPY_VALUE: a = add(editMenu_, text, [this] { copyDisplayValue(); }, shortcut); break;
      case NPQ_EDIT_COPY_TEXT: a = add(editMenu_, text, [this] { copyDisplayText(); }, shortcut); break;
      case NPQ_EDIT_COPY_IMAGE: a = add(editMenu_, text, [this] { copyDisplayImage(); }, shortcut); break;
      case NPQ_EDIT_PASTE: a = add(editMenu_, text, [this] { paste(); }, shortcut); break;
      case NPQ_EDIT_FACTORY_RESET: a = add(editMenu_, text, [this] { factoryReset(); }); break;
      default: break;
    }
    if (a) needsCalculator_ << a;
  }
}

void MainWindow::buildViewMenu() {
  viewMenu_ = menuBar()->addMenu(tr("&View"));
  connect(viewMenu_, &QMenu::aboutToShow, this, [this] {
    updateRotateVisible();
    if (magnify_ && face_->app()) magnify_->setChecked(npq_magnify(face_->app()));   // each orientation has its own
  });
  int command = 0;
  const char *label = nullptr;
  for (int i = 0; npq_ux_menu(NPQ_MENU_VIEW, i, &command, &label); i++) {
    const QString text = QString::fromUtf8(label ? label : "");
    if (command == NPQ_SEPARATOR) { viewMenu_->addSeparator(); continue; }
    if (command == NPQ_POPUP_SPEED) {
      speedMenu_ = viewMenu_->addMenu(text);
      speeds_ = new QActionGroup(this);
      for (int s = 0; s < npq_speed_count(); s++) {
        QAction *a = speedMenu_->addAction(QString::fromUtf8(npq_speed_label(s)));
        a->setCheckable(true);
        a->setChecked(s == npq_speed_default());
        speeds_->addAction(a);
        connect(a, &QAction::triggered, this, [this, s] { setSpeed(s); });
        needsCalculator_ << a;
      }
    } else if (command == NPQ_POPUP_ZOOM) {
      zoomMenu_ = viewMenu_->addMenu(text);
      int zc = 0;
      const char *zl = nullptr;
      for (int z = 0; npq_ux_menu(NPQ_MENU_ZOOM, z, &zc, &zl); z++) {
        if (zc == NPQ_SEPARATOR) { zoomMenu_->addSeparator(); continue; }
        if (zc == NPQ_ZOOM_SIZES) {   // the sizes are listed as the menu opens (the screen and the window decide them)
          zoomAnchor_ = zoomMenu_->addSeparator();
          zoomAnchor_->setVisible(false);
          connect(zoomMenu_, &QMenu::aboutToShow, this, [this] { rebuildZoomSizes(); });
          continue;
        }
        QString t;
        QKeySequence sc;
        splitShortcut(QString::fromUtf8(zl), &t, &sc);
        QAction *a = add(zoomMenu_, t, [this, zc] {
          if (zc == NPQ_ZOOM_IN) zoomBy(1); else if (zc == NPQ_ZOOM_OUT) zoomBy(-1); else zoomTo(defaultZoom());
        }, sc);
        needsCalculator_ << a;
      }
    } else if (command == NPQ_POPUP_VARIANT) {
      variantMenu_ = viewMenu_->addMenu(text);
      needsCalculator_ << variantMenu_->menuAction();
      connect(variantMenu_, &QMenu::aboutToShow, this, [this] { refreshSkinMenus(); });
    } else if (command == NPQ_VIEW_ROTATE) {
      rotate_ = add(viewMenu_, text, [this] { rotate(); });
      needsCalculator_ << rotate_;
    } else if (command == NPQ_VIEW_LOCK) {
      lock_ = add(viewMenu_, text, [this] { toggleLock(); });
      lock_->setCheckable(true);
      needsCalculator_ << lock_;
    } else if (command == NPQ_VIEW_PROPORTIONS) {
      QAction *a = add(viewMenu_, text, [this] {
        if (face_->app()) settings().remove("freeSize/" + QString::fromUtf8(npq_model(face_->app())));
        settings().setValue("proportions", !keepProportions());
        updateBoxing();
        QResizeEvent again(size(), size());
        resizeEvent(&again);   // the window takes the face's proportions now
      });
      a->setCheckable(true);
      a->setChecked(keepProportions());
    } else if (command == NPQ_VIEW_MAGNIFY) {
      magnify_ = add(viewMenu_, text, [this] { toggleMagnify(); });
      magnify_->setCheckable(true);
      needsCalculator_ << magnify_;
    } else if (command == NPQ_VIEW_COMPACT) {
      compact_ = add(viewMenu_, text, [this] { toggleCompact(); });
      compact_->setCheckable(true);
      needsCalculator_ << compact_;
    } else if (command == NPQ_VIEW_BACK) {
      back_ = add(viewMenu_, text, [this] { showBackLabel(); });
      back_->setCheckable(true);
      needsCalculator_ << back_;
    }
  }
  while (!viewMenu_->actions().isEmpty() && viewMenu_->actions().last()->isSeparator())
    viewMenu_->removeAction(viewMenu_->actions().last());
  // View > Overlay follows Variant, for a calculator with overlays (an HP-41, an HP-15C and the other Voyagers).
  for (const QString &c : {facesRoot_ + "/../overlays/overlays.xml", facesRoot_ + "/overlays/overlays.xml"})
    if (QFileInfo::exists(c)) {
      char error[512] = "";
      if (npq_overlay_open_library(c.toUtf8().constData(), error, sizeof error)) overlayError_.clear();
      else overlayError_ = QString::fromUtf8(error);
      break;
    }
  overlayMenu_ = viewMenu_->addMenu(tr("&Overlay"));
  overlayMenu_->menuAction()->setVisible(false);
  connect(overlayMenu_, &QMenu::aboutToShow, this, [this] { rebuildOverlayMenu(); });
}

// The Tools menu has the Windows menu's entries one by one as their windows are done; an entry the open
// calculator cannot use is hidden, and the menu with it when nothing is left.
QAction *MainWindow::addEntry(QMenu *menu, const QString &text, const std::function<bool(npq_app *)> &shown,
                              const std::function<void()> &run) {
  QAction *a = add(menu, text, run);
  tools_.append({a, shown, menu});
  return a;
}

QAction *MainWindow::entrySeparator(QMenu *menu) {
  QAction *a = menu->addSeparator();
  tools_.append({a, nullptr, menu});
  return a;
}

QAction *MainWindow::addTool(const QString &text, const std::function<bool(npq_app *)> &shown, const std::function<void()> &run) {
  return addEntry(toolsMenu_, text, shown, run);
}

QAction *MainWindow::toolSeparator() { return entrySeparator(toolsMenu_); }

QAction *MainWindow::addToolIn(int group, const QString &text, const std::function<bool(npq_app *)> &shown,
                               const std::function<void()> &run) {
  QAction *a = addTool(text, shown, run);   // appended; moved to the end of its group
  if (QAction *before = groupEnd_[group]) {
    toolsMenu_->removeAction(a);
    toolsMenu_->insertAction(before, a);
    const Tool moved = tools_.takeLast();
    for (int i = 0; i < tools_.size(); i++)
      if (tools_[i].action == before) { tools_.insert(i, moved); break; }
  }
  return a;
}

// A submenu of Tools in a group (the 82143A printer mode); returns the menu, and its action through entry.
QMenu *MainWindow::addToolMenuIn(int group, const QString &text, const std::function<bool(npq_app *)> &shown, QAction **entry) {
  QMenu *m = new QMenu(text, toolsMenu_);
  QAction *a = toolsMenu_->addMenu(m);
  tools_.append({a, shown, toolsMenu_});
  if (QAction *before = groupEnd_[group]) {
    toolsMenu_->removeAction(a);
    toolsMenu_->insertAction(before, a);
    const Tool moved = tools_.takeLast();
    for (int i = 0; i < tools_.size(); i++)
      if (tools_[i].action == before) { tools_.insert(i, moved); break; }
  }
  if (entry) *entry = a;
  return m;
}

// Entries the open calculator cannot use are hidden, as on Windows; a separator shows only between visible entries.
void MainWindow::updateTools() {
  npq_app *a = face_->app();
  bool anyInTools = false;
  for (QMenu *menu : {fileMenu_, toolsMenu_}) {
    bool visibleSince = false;   // an entry shown since the last separator
    QAction *pending = nullptr;  // a separator waiting for an entry after it
    for (const Tool &t : tools_) {
      if (t.menu != menu) continue;
      if (t.action->isSeparator()) {
        t.action->setVisible(false);
        if (visibleSince) pending = t.action;
        visibleSince = false;
        continue;
      }
      const bool shown = a && (!t.shown || t.shown(a));
      t.action->setVisible(shown);
      t.action->setEnabled(shown);
      if (shown) {
        if (pending) { pending->setVisible(true); pending = nullptr; }
        visibleSince = true;
        if (menu == toolsMenu_) anyInTools = true;
      }
    }
  }
  toolsMenu_->menuAction()->setVisible(anyInTools);
  // During restore the new calculator appears briefly without its modules.
  if (!restoringTools_ && wand_ && wand_->isVisible()) wand_->refresh();
}

// ---- the printer's paper ----

void MainWindow::buildPrinterTools() {
  const auto printer = [](npq_app *a) { return npq_has_capability(a, NPQ_CAP_PRINTER); };
  QAction *modeEntry = nullptr;
  QMenu *mode = addToolMenuIn(6, tr("82143A Printer Mode"), [](npq_app *a) { return npq_has_capability(a, NPQ_CAP_PRINTER82143); }, &modeEntry);
  printerModes_ = new QActionGroup(this);
  const struct { const char *label; int value; } modes[] = {{"MAN (manual)", 0}, {"NORM (normal)", 2}, {"TRACE", 1}};
  for (const auto &m : modes) {
    QAction *a = mode->addAction(tr(m.label));
    a->setCheckable(true);
    a->setData(m.value);
    printerModes_->addAction(a);
    const int value = m.value;
    connect(a, &QAction::triggered, this, [this, value] { setPrinterMode(value); });
  }
  connect(mode, &QMenu::aboutToShow, this, [this] {
    if (!face_->app()) return;
    const int now = npq_printer_mode(face_->app(), -1);
    for (QAction *a : printerModes_->actions()) a->setChecked(a->data().toInt() == now);
  });
  addToolIn(6, tr("Printer Paper"), printer, [this] { showPaper(); });
  addToolIn(6, tr("Export Printer Paper..."), printer, [this] {
    QString type;
    const QString path = saveName(QFileDialog::getSaveFileName(this, tr("Export Printer Paper"), QString(), tr("PNG image (*.png);;Portable bitmap (*.pbm)"), &type), type);
    if (!path.isEmpty()) paperExport(path);
  });
  addToolIn(6, tr("Copy Printer Paper as Text"), printer, [this] { paperCopyText(); });
  addToolIn(6, tr("Save Printer Paper as Text..."), printer, [this] {
    const QString path = saveName(QFileDialog::getSaveFileName(this, tr("Save Printer Paper as Text"), QString(), tr("Text file (*.txt)")), "*.txt");
    if (!path.isEmpty()) paperSaveText(path);
  });
  addToolIn(6, tr("Clear Printer Paper"), printer, [this] { tearPaper(); });
}

// ---- the card reader ----

static bool confirmCard(MainWindow *window, const QString &title, const char *warning) {
  if (!warning) return true;
  npq_app *a = window->face()->app();
  const auto sim = npq_debug_sim_id(a);
  QMessageBox box(QMessageBox::Warning, title, QString::fromUtf8(warning),
                  QMessageBox::Ok | QMessageBox::Cancel, window);
  box.setObjectName("cardAsk");
  box.setDefaultButton(QMessageBox::Cancel);
  return box.exec() == QMessageBox::Ok && a == window->face()->app() && npq_debug_sim_id(a) == sim;
}

void MainWindow::buildCardTools() {
  const auto card = [](npq_app *a) { return npq_has_capability(a, NPQ_CAP_CARD); };
  addToolIn(4, tr("Insert Card..."), card, [this] {
    const bool hp65 = face_->app() && npq_is_hp65(face_->app());
    const QString path = QFileDialog::getOpenFileName(this, tr("Insert Card"), QString(),
        hp65 ? tr("HP-65 program card (*.prog *.txt *.dat);;Magnetic card (*.xml);;All files (*)")
             : tr("Magnetic card (*.xml);;All files (*)"));
    if (!path.isEmpty()) cardInsert(path);
  });
  const auto hp41 = [](npq_app *a) { return npq_has_capability(a, NPQ_CAP_HP41); };
  addToolIn(4, tr("Read Card..."), hp41, [this] {
    npq_app *a = face_->app();
    const auto sim = npq_debug_sim_id(a);
    const char *warning = npq_card41_warning(a);
    if (!confirmCard(this, tr("Read Card"), warning)) return;
    const QString path = QFileDialog::getOpenFileName(this, tr("Read Card"), QString(), tr("HP-41 program card dump (*.raw);;All files (*)"));
    if (path.isEmpty() || face_->app() != a || npq_debug_sim_id(a) != sim) return;
    if (!warning && !confirmCard(this, tr("Read Card"), npq_card41_warning(a))) return;
    bool ok = false;
    const QString message = readCard41(path, &ok);
    if (ok) notice(tr("Read Card"), message); else error(tr("Read Card"), message);
  });
  addToolIn(4, tr("Write Card..."), hp41, [this] {
    npq_app *a = face_->app();
    if (!a) return;
    if (npq_card41_programs(a) == 1) {
      const QString path = saveName(QFileDialog::getSaveFileName(this, tr("Write Card"), QString(), tr("HP-41 program card dump (*.raw)")), "*.raw");
      if (path.isEmpty()) return;
      bool ok = false;
      const QString message = writeCard41(path, &ok);
      if (ok) notice(tr("Write Card"), message); else error(tr("Write Card"), message);
    } else {
      const QString message = writeCard41(QString());
      notice(tr("Write Card"), message);
    }
  });
  QAction *blank = addToolIn(4, tr("Insert Blank Card"), card, [this] { cardInsertBlank(); });
  // As on Windows: the entry takes the card out while one is in the reader, and says so.
  connect(toolsMenu_, &QMenu::aboutToShow, this, [this, blank] {
    blank->setText(face_->app() && npq_card_present(face_->app()) ? tr("Remove Card") : tr("Insert Blank Card"));
  });
  addToolIn(4, tr("Write to Card"), card, [this] { cardRecord(); });
  addToolIn(4, tr("Label Card..."), card, [this] {
    npq_app *a = face_->app();
    if (!a || !npq_card_present(a)) return;
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Label Card"));
    auto *form = new QFormLayout(&dialog);
    auto *title = new QLineEdit(&dialog);
    const char *now = npq_card_field(a, 0);
    title->setText(now ? QString::fromUtf8(now) : QString());
    form->addRow(tr("Title"), title);
    // As on Windows: a key's label can have several lines, and the dialog says how many.
    const int lines = npq_is_hp65(a) ? 3 : 2;
    form->addRow(new QLabel(tr("A-E: up to %1 lines each. Press Enter for a new line.").arg(lines), &dialog));
    QPlainTextEdit *edits[5];
    for (int i = 0; i < 5; i++) {
      edits[i] = new QPlainTextEdit(&dialog);
      edits[i]->setTabChangesFocus(true);
      edits[i]->setLineWrapMode(QPlainTextEdit::NoWrap);
      edits[i]->setFixedHeight(edits[i]->fontMetrics().lineSpacing() * lines + 14);
      const char *label = npq_card_field(a, 2 + i);
      edits[i]->setPlainText(label ? QString::fromUtf8(label) : QString());
      form->addRow(tr("Key %1").arg(QChar('A' + i)), edits[i]);
    }
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form->addRow(buttons);
    if (dialog.exec() != QDialog::Accepted) return;
    QStringList keys;
    for (QPlainTextEdit *edit : edits) keys << edit->toPlainText();
    if (!cardLabel(title->text(), keys))
      error(tr("Label Card"), tr("Check the line limit and use at most 79 UTF-8 bytes for the title and 39 for each key."));
  });
  addToolIn(4, tr("Save Returned Card..."), card, [this] {
    const bool hp65 = face_->app() && npq_is_hp65(face_->app());
    const QString path = saveName(QFileDialog::getSaveFileName(this, tr("Save Returned Card"), QString(),
        hp65 ? tr("HP-65 program card (*.prog)") : tr("Magnetic card (*.xml)")), hp65 ? "*.prog" : "*.xml");
    if (!path.isEmpty() && !cardSave(path))
      error(tr("Card reader"), tr("No completed card to save, or the file could not be written."));
  });
}

void MainWindow::cardChanged() {
  face_->refresh();
  if (programMemory_ && programMemory_->isVisible() && programMemory_->cardRead()) programReplaced();
  if (wand_ && wand_->isVisible()) wand_->refresh();
  if (stack_ && stack_->isVisible()) stack_->refresh();
  for (DebuggerWindow *d : {programDebugger_, internalDebugger_})
    if (d && d->isVisible()) d->refresh();
  refreshMemoryTools(false);
}

bool MainWindow::cardInsert(const QString &path) {
  npq_app *a = face_->app();
  if (!a || !confirmCard(this, tr("Blank card"), npq_card_erase_warning(a, path.toUtf8().constData()))) return false;
  if (!npq_card_insert(a, path.toUtf8().constData(), false)) {
    error(tr("Card reader"), tr("Cannot insert card. Check format, reader availability, and whether a card is already in use."));
    return false;
  }
  cardChanged();
  return true;
}

bool MainWindow::cardInsertBlank() {
  npq_app *a = face_->app();
  if (!a) return false;
  const bool remove = npq_card_present(a);
  if (!remove && !confirmCard(this, tr("Blank card"), npq_card_erase_warning(a, nullptr))) return false;
  const bool ok = remove ? npq_card_remove(a) : npq_card_insert(a, nullptr, true);
  if (!ok) error(tr("Card reader"), tr("Card reader unavailable or busy."));
  if (ok) cardChanged();
  return ok;
}

bool MainWindow::cardLabel(const QString &title, const QStringList &keys) {
  npq_app *a = face_->app();
  if (!a || !npq_card_present(a) || keys.size() != 5) return false;
  QList<QByteArray> bytes;
  const char *k[5];
  for (int i = 0; i < 5; i++) { bytes << keys[i].toUtf8(); k[i] = bytes[i].constData(); }
  const bool ok = npq_card_label(a, title.toUtf8().constData(), k);
  face_->refresh();
  return ok;
}

bool MainWindow::cardSave(const QString &path) {
  return face_->app() && npq_card_save(face_->app(), path.toUtf8().constData());
}

bool MainWindow::cardRecord() {
  npq_app *a = face_->app();
  if (!a) return false;
  if (!npq_card_record(a)) {
    notice(tr("Write to Card"), tr("Set W/PRGM and use a writable card with the reader idle."));
    return false;
  }
  return true;
}

void MainWindow::showMemoryTool(int which) {
  if (!face_->app() || which < 0 || which > 3) return;
  if (!memoryTools_[which]) {
    memoryTools_[which] = which < 2 ? static_cast<QDialog *>(new ReportWindow(face_, which == 1, this))
                        : which == 2 ? static_cast<QDialog *>(new NutRamWindow(face_, this))
                                     : static_cast<QDialog *>(new MemoryEditWindow(face_, this));
  }
  if (which < 2) static_cast<ReportWindow *>(memoryTools_[which])->refresh();
  else if (which == 2) static_cast<NutRamWindow *>(memoryTools_[which])->refresh();
  memoryTools_[which]->show();
  memoryTools_[which]->raise();
  memoryTools_[which]->activateWindow();
}

QString MainWindow::readCard41(const QString &path, bool *ok) {
  char message[256] = "";
  npq_app *a = face_->app();
  const bool done = a && npq_card41_read(a, path.toUtf8().constData(), message, sizeof message) != NPQ_CARD41_FAILED;
  if (ok) *ok = done;
  if (done) cardChanged();
  return a ? QString::fromUtf8(message) : tr("No calculator is open.");
}

// Program Memory chooses among several programs and exports the one wanted; with one program it goes straight to a file.
QString MainWindow::writeCard41(const QString &path, bool *ok) {
  npq_app *a = face_->app();
  if (ok) *ok = false;
  if (!a) return tr("No calculator is open.");
  const size_t count = npq_card41_programs(a);
  if (!count) return tr("There are no programs in memory to write to a card.");
  if (count > 1 || path.isEmpty()) {
    showProgramMemory();
    const QString text = tr("Several programs: choose one, then Export... it as an HP-41 program (*.raw).");
    if (programMemory_) programMemory_->setStatus(text);
    return text;
  }
  const bool done = npq_card41_write(a, path.toUtf8().constData());
  if (ok) *ok = done;
  return done ? tr("Program written to a card dump.") : tr("The card dump could not be written.");
}

void MainWindow::showCardLibrary() {
  if (!face_->app()) return;
  if (!cardLibrary_) {
    cardLibrary_ = new CardLibraryWindow(face_, cardCatalog_, this);
    connect(cardLibrary_, &CardLibraryWindow::cardChanged, this, &MainWindow::cardChanged);
  } else {
    cardLibrary_->refresh();
  }
  cardLibrary_->show();
  cardLibrary_->raise();
  cardLibrary_->activateWindow();
}

QString MainWindow::modelId() const { return face_->app() ? QString::fromUtf8(npq_loaded_model(face_->app())) : QString(); }

void MainWindow::bringForward() {
  if (isMinimized()) showNormal();
  show();
  raise();
  activateWindow();
}

void MainWindow::startInDebugger() {
  if (!face_->app()) return;
  if (!npq_paused(face_->app())) togglePause();   // stopped before the first instruction, like /console on Windows
  showDebugger(false);
}

bool MainWindow::loadStartup(const QStringList &mods, const QStringList &programs) {
  npq_app *a = face_->app();
  auto fail = [this](const QString &text) {
    std::fprintf(stderr, "nonpareil-plus: %s\n", qPrintable(text));
    QTimer::singleShot(0, this, [this, text] { notice(tr("Command line"), text, true); });
    return false;
  };
  if (!a) {
    if (!mods.isEmpty() || !programs.isEmpty())
      return fail(tr("No calculator is open."));
    return true;
  }
  if (!programs.isEmpty() && !npq_startup_can_load(a))
    return fail(tr("Switch the calculator on or stop the running program, then use File > Program Memory."));
  for (const QString &mod : mods) {
    char why[200] = "";
    if (!npq_mod_install(a, facesRoot_.toUtf8().constData(), mod.toUtf8().constData(), why, sizeof why))
      return fail(why[0] ? QString::fromUtf8(why) : tr("The module could not be plugged in."));
  }
  QString copy;
  const QString model = modelId();
  if (!programs.isEmpty() && !keepReplaced(model, QString(), &copy))
    return fail(tr("Cannot keep the state of the HP-%1. Check the free space.").arg(model.toUpper()));
  const QString made = fileRecord(copy);
  bool loaded = false;
  QString error;
  for (const QString &program : programs) {
    char message[256] = "";
    bool changed = false;
    if (!npq_program_file_load(a, program.toUtf8().constData(), &changed, message, sizeof message)) {
      error = message[0] ? QString::fromUtf8(message) : tr("The program could not be loaded.");
      break;
    }
    loaded |= changed;
  }
  if (!copy.isEmpty()) {
    if (!loaded) removeMade(copy, made);
    else {
      pruneReplaced(model, QString(), made);
      const QString text = tr("The saved state was kept as:\n%1\n\nFile > Open State opens it.").arg(copy);
      QTimer::singleShot(0, this, [this, text] { notice(tr("Command line"), text); });
    }
  }
  if (!mods.isEmpty() || !programs.isEmpty()) {
    face_->refresh();
    if (programMemory_ && programMemory_->isVisible()) programMemory_->refresh();
  }
  return error.isEmpty() || fail(error);
}

// Use the first local file, as on Windows. A state takes precedence over the HP-75 program loader.
static QString droppedFile(const QMimeData *data, npq_app *app) {
  for (const QUrl &url : data->urls()) {
    if (!url.isLocalFile()) continue;
    const QString path = url.toLocalFile();
    if (path.endsWith(".nst", Qt::CaseInsensitive) || (app && npq_has_capability(app, NPQ_CAP_HP75))) return path;
    break;
  }
  return {};
}

void MainWindow::dragEnterEvent(QDragEnterEvent *e) {
  if (!droppedFile(e->mimeData(), face_->app()).isEmpty()) e->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent *e) {
  const QString path = droppedFile(e->mimeData(), face_->app());
  if (path.isEmpty()) return;
  e->acceptProposedAction();
  activateWindow();
  if (path.endsWith(".nst", Qt::CaseInsensitive)) openDocument(path);
  else loadHp75Program(path);
}

void MainWindow::showDebugger(bool program) {
  if (!face_->app()) return;
  DebuggerWindow *&window = program ? programDebugger_ : internalDebugger_;
  if (!window) {
    window = new DebuggerWindow(face_, program, this);
    connect(window, &DebuggerWindow::stateChanged, this, [this] { face_->refresh(); });
    connect(window, &DebuggerWindow::toolRequested, this, [this](const QString &label) { if (QAction *a = action(label)) a->trigger(); });
  }
  window->show();
  window->refresh();
  window->raise();
  window->activateWindow();
}

void MainWindow::showHp75Modules() {
  if (!face_->app()) return;
  if (!hp75Modules_) hp75Modules_ = new Hp75ModulesWindow(face_, this);
  hp75Modules_->refresh();
  hp75Modules_->show();
  hp75Modules_->raise();
  hp75Modules_->activateWindow();
}

void MainWindow::showHp75Hpil() {
  if (!face_->app()) return;
  if (!hp75Hpil_) hp75Hpil_ = new Hp75HpilWindow(face_, this);
  hp75Hpil_->refresh();
  hp75Hpil_->show();
  hp75Hpil_->raise();
  hp75Hpil_->activateWindow();
}

void MainWindow::loadHp75Program() {
  const QString path = QFileDialog::getOpenFileName(this, tr("Load Program"), QString(),
      tr("HP-75 files (*.lif *.dat *.hpi *.lex *.75 *.bas *.txt);;All files (*)"));
  if (!path.isEmpty()) loadHp75Program(path);
}

void MainWindow::loadHp75Program(const QString &path) {
  if (!face_->app() || !npq_has_capability(face_->app(), NPQ_CAP_HP75)) return;
  Hp75LoadWindow w(face_, path, this);
  if (!w.ok()) { error(tr("Load Program"), w.error()); return; }
  if (w.rows() > 1 || [&] { for (int i = 0; i < w.rows(); i++) if (!w.isLoadable(i)) return true; return false; }())
    if (w.exec() != QDialog::Accepted) return;
  int loaded = 0, wanted = 0;
  for (int i = 0; i < w.rows(); i++) wanted += w.isLoadable(i) && w.isChecked(i);
  const QString report = w.loadChecked([this](const QString &name) {
    return QMessageBox::question(this, tr("Load Program"), tr("%1 is already in the HP-75's memory. Replace it?").arg(name),
                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
  }, &loaded);
  if (!report.isEmpty()) {
    if (loaded > 0) notice(tr("Load Program"), report); else error(tr("Load Program"), report);
  }
  face_->update();
}

void MainWindow::showLink(npq_link kind) {
  if (!face_->app()) return;
  if (!links_[kind]) links_[kind] = new LinkWindow(face_, kind, this);
  links_[kind]->show();
  links_[kind]->raise();
  links_[kind]->activateWindow();
}

void MainWindow::showProgramLibrary() {
  if (!face_->app()) return;
  if (!programLibrary_) {
    programLibrary_ = new ProgramLibraryWindow(face_, facesRoot_, this);
    connect(programLibrary_, &ProgramLibraryWindow::programLoaded, this, [this] { face_->refresh(); programReplaced(); });
  } else {
    programLibrary_->refresh();
  }
  programLibrary_->show();
  programLibrary_->raise();
  programLibrary_->activateWindow();
}

void MainWindow::showWand() {
  if (!npq_has_capability(face_->app(), NPQ_CAP_HP41_WAND)) return;
  if (!wand_) wand_ = new WandWindow(face_, this);
  wand_->refresh();
  wand_->show();
  wand_->raise();
  wand_->activateWindow();
}

void MainWindow::showModules() {
  if (!face_->app()) return;
  if (!modules_) {
    modules_ = new ModulesWindow(face_, facesRoot_, this);
    connect(modules_, &ModulesWindow::changed, this, [this] { calculatorReplaced(false); });
  }
  modules_->refresh();
  modules_->show();
  modules_->raise();
  modules_->activateWindow();
}

bool MainWindow::shapeActive() const {
  return shaped_ && face_->app() && !option(NPQ_OPT_TITLE) && !option(NPQ_OPT_MENU);
}

void MainWindow::setWindowShape(bool on) {
  if (shaped_ == on) return;
  shaped_ = on;
  if (on) connect(face_, &FaceWidget::shapeChanged, this, [this](const QRegion &covered) { faceShape_ = covered; applyShape(); });
  else disconnect(face_, &FaceWidget::shapeChanged, this, nullptr);
  refreshShape();
}

// The window is its face only when nothing else is in it: no title bar (which would be cut) and no menu bar (whose corners would be). Then
// the shape is the face's own outline, read again at the next paint. In every other case, and while the new look is not known yet, there
// is no shape: the whole rectangle, with the opaque margin.
void MainWindow::refreshShape() {
  faceShape_ = QRegion();
  clearMask();
  if (!shapeActive()) { face_->setReportShape(false); return; }
  face_->setReportShape(true);
}

// The face's covered pixels, where the face is in the window.
void MainWindow::applyShape() {
  if (!shapeActive()) { clearMask(); return; }
  const QRegion region = faceShape_.translated(face_->pos());
  if (debugResize())
    std::fprintf(stderr, "NPQ_DEBUG_RESIZE: window shape %d rectangles, bounds %dx%d of the window's %dx%d\n", int(region.rectCount()),
                 region.boundingRect().width(), region.boundingRect().height(), width(), height());
  if (region.isEmpty()) clearMask(); else setMask(region);
}

void MainWindow::showBackLabel() {
  if (!face_->app() || !npq_back_available(face_->app())) return;
  if (!backLabel_) {
    backLabel_ = new BackLabelWindow(face_, this);
    connect(backLabel_, &BackLabelWindow::shownChanged, this, [this](bool shown) { if (back_) back_->setChecked(shown); });   // the tick follows the window
  }
  if (backLabel_->isVisible()) { backLabel_->close(); return; }
  backLabel_->open();
  refreshEnabled();
}

// View > Overlay: Default, the library's overlays that fit the calculator (some in submenus), the plugged-in modules' own
// overlays, then Browse... for a file. The tick follows the overlay in use.
void MainWindow::rebuildOverlayMenu() {
  overlayMenu_->clear();
  npq_app *a = face_->app();
  if (!a || !npq_overlay_available(a)) return;
  const int choice = npq_overlay_choice(a);
  auto addChoice = [&](QMenu *menu, const QString &name, int index) {
    QAction *act = menu->addAction(name, this, [this, index] {
      const QString why = chooseOverlay(index);
      if (!why.isEmpty()) QMessageBox::warning(this, tr("Overlay"), why);
    });
    act->setCheckable(true);
    act->setChecked(choice == index);
  };
  addChoice(overlayMenu_, tr("&Default"), -1);
  const bool grouped = npq_overlay_grouped(a);
  for (size_t i = 0; i < npq_overlay_count(); i++)
    if (npq_overlay_fits(a, i) && (!grouped || !npq_overlay_group(i))) addChoice(overlayMenu_, QString::fromUtf8(npq_overlay_name(i)), int(i));
  for (size_t g = 0; grouped && g < npq_overlay_group_count(); g++) {
    if (!npq_overlay_group_fits(a, g)) continue;
    QMenu *sub = new QMenu(QString::fromUtf8(npq_overlay_group_name(g)), overlayMenu_);
    for (size_t i = 0; i < npq_overlay_count(); i++)
      if (npq_overlay_fits(a, i) && npq_overlay_group(i) && !strcmp(npq_overlay_group(i), npq_overlay_group_name(g)))
        addChoice(sub, QString::fromUtf8(npq_overlay_name(i)), int(i));
    if (sub->isEmpty()) delete sub; else overlayMenu_->addMenu(sub);
  }
  int modules[16];
  const size_t count = npq_overlay_module_entries(a, modules, 16);
  if (count) overlayMenu_->addSeparator();
  for (size_t k = 0; k < count; k++) addChoice(overlayMenu_, QString::fromUtf8(npq_overlay_name(size_t(modules[k]))), modules[k]);
  if (!overlayError_.isEmpty()) overlayMenu_->addAction(overlayError_)->setEnabled(false);   // a missing or broken index: the reason shows
  overlayMenu_->addSeparator();
  overlayMenu_->addAction(tr("&Browse..."), this, [this] { openOverlayFile(); });
}

QString MainWindow::chooseOverlay(int index) {
  char error[512] = "";
  if (!face_->app() || !npq_overlay_choose(face_->app(), index, error, sizeof error))
    return *error ? QString::fromUtf8(error) : tr("This overlay cannot be shown.");
  face_->refresh();
  return QString();
}

void MainWindow::openOverlayFile() {
  const QString path = QFileDialog::getOpenFileName(this, tr("Keyboard overlay"), QString(), tr("Keyboard overlay (*.nov);;All files (*)"));
  if (path.isEmpty() || !face_->app()) return;
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) { QMessageBox::warning(this, tr("Overlay"), tr("The file cannot be read.")); return; }
  const QByteArray text = file.readAll();
  char error[512] = "";
  if (!npq_overlay_choose_text(face_->app(), text.constData(), size_t(text.size()), error, sizeof error))
    QMessageBox::warning(this, tr("Overlay"), *error ? QString::fromUtf8(error) : tr("This overlay cannot be shown."));
  else face_->refresh();
}

void MainWindow::showPaper() {
  if (!face_->app()) return;
  if (!paper_) {
    paper_ = new PaperWindow(face_, this);
    connect(paper_, &PaperWindow::tearRequested, this, [this] { tearPaper(); });
    connect(paper_, &PaperWindow::menuRequested, this, [this](const QPoint &at) {   // the tape's own menu
      QMenu menu(this);
      menu.addAction(tr("Copy as Text"), this, [this] { paperCopyText(); });
      menu.addAction(tr("Save as Text..."), this, [this] {
        const QString path = saveName(QFileDialog::getSaveFileName(this, tr("Save Printer Paper as Text"), QString(), tr("Text file (*.txt)")), "*.txt");
        if (!path.isEmpty()) paperSaveText(path);
      });
      menu.addSeparator();
      menu.addAction(tr("Export Image..."), this, [this] {
        QString type;
        const QString path = saveName(QFileDialog::getSaveFileName(this, tr("Export Printer Paper"), QString(), tr("PNG image (*.png);;Portable bitmap (*.pbm)"), &type), type);
        if (!path.isEmpty()) paperExport(path);
      });
      menu.addAction(tr("Tear Off Paper"), this, [this] { tearPaper(); });
      menu.exec(at);
    });
  }
  paper_->refresh();
  paper_->show();
  paper_->raise();
  paper_->activateWindow();
}

// The paper as text, or a notice saying why there is none.
static QByteArray paperText(npq_app *a, QWidget *parent) {
  size_t size = 0;
  char *text = a ? npq_paper_text(a, &size) : nullptr;
  if (!text) {
    QMessageBox::information(parent, QObject::tr("Printer"), a && npq_paper_lines(a) ? QObject::tr("This paper cannot be read as text.")
                                                                                       : QObject::tr("There is no printed paper."));
    return QByteArray();
  }
  const QByteArray out(text, int(size));
  npq_free(text);
  return out;
}

bool MainWindow::paperCopyText() {
  const QByteArray text = paperText(face_->app(), this);
  if (text.isNull()) return false;
  QGuiApplication::clipboard()->setText(QString::fromUtf8(text));
  return true;
}

bool MainWindow::paperSaveText(const QString &path) {
  const QByteArray text = paperText(face_->app(), this);
  if (text.isNull()) return false;
  QSaveFile file(path);
  if (!file.open(QIODevice::WriteOnly) || file.write(text) != text.size() || !file.commit()) {
    error(tr("Printer"), tr("The text file could not be written."));
    return false;
  }
  return true;
}

// PNG by default; PBM stays available. The format follows the extension.
bool MainWindow::paperExport(const QString &path) {
  npq_app *a = face_->app();
  const bool pbm = path.endsWith(".pbm", Qt::CaseInsensitive);
  const QByteArray file = path.toUtf8();
  if (!a || !(pbm ? npq_paper_save_pbm(a, file.constData()) : npq_paper_save_png(a, file.constData(), bluePrint()))) {
    error(tr("Printer"), tr("No paper to export, or the file could not be written."));
    return false;
  }
  return true;
}

bool MainWindow::tearPaper(bool ask) {
  npq_app *a = face_->app();
  if (!a || !npq_paper_lines(a)) return false;
  if (ask && QMessageBox::question(this, tr("Printer"), tr("Tear off the printed paper?"), QMessageBox::Yes | QMessageBox::No,
                                   QMessageBox::No) != QMessageBox::Yes) return false;
  npq_paper_clear(a);
  if (paper_) paper_->refresh();
  return true;
}

void MainWindow::setPrinterMode(int mode) {
  if (face_->app()) npq_printer_mode(face_->app(), mode);
}

void MainWindow::showProgramMemory() {
  if (!face_->app()) return;
  if (!programMemory_) programMemory_ = new ProgramMemoryWindow(face_, this);
  if (!programMemory_->isVisible()) programMemory_->refresh();
  programMemory_->show();
  programMemory_->raise();
  programMemory_->activateWindow();
}

void MainWindow::showStack() {
  if (!face_->app()) return;
  if (!stack_) stack_ = new StackWindow(face_, this);
  stack_->show();
  stack_->raise();
  stack_->activateWindow();
}

void MainWindow::buildToolsMenu() {
  toolsMenu_ = menuBar()->addMenu(tr("&Tools"));
  for (int g = 0; g < 6; g++) groupEnd_[g] = toolSeparator();   // the groups; their entries go in before the separators
  addToolIn(0, QString::fromUtf8(npq_tool_label(NPQ_TOOL_PROGRAM_MEMORY)),
            [](npq_app *a) { return npq_has_capability(a, NPQ_CAP_PROGRAM_MEMORY); }, [this] { showProgramMemory(); });
  addToolIn(0, QString::fromUtf8(npq_tool_label(NPQ_TOOL_STACK)),
            [](npq_app *a) { return !npq_is_hp75_calculator(a); }, [this] { showStack(); });
  addToolIn(2, QString::fromUtf8(npq_tool_label(NPQ_TOOL_WAND)),
            [](npq_app *a) { return npq_has_capability(a, NPQ_CAP_HP41_WAND); }, [this] { showWand(); });
  addToolIn(2, tr("HP-41 Modules..."), [](npq_app *a) { return npq_has_capability(a, NPQ_CAP_HP41); }, [this] { showModules(); });
  {
    const auto hp41 = [](npq_app *a) { return npq_has_capability(a, NPQ_CAP_HP41); };
    addToolIn(3, QString::fromUtf8(npq_tool_label(NPQ_TOOL_NUT_RAM)), [](npq_app *a) { return npq_has_capability(a, NPQ_CAP_NUT_RAM); }, [this] { showMemoryTool(2); });
    addToolIn(3, tr("HP-41 ROM Page View..."), hp41, [this] { showMemoryTool(0); });
    addToolIn(3, tr("HP-41 Module Information..."), hp41, [this] { showMemoryTool(1); });
    addToolIn(3, tr("HP-41 Memory Editor..."), hp41, [this] { showMemoryTool(3); });
  }
  addToolIn(0, tr("Program &Debugger..."), [](npq_app *a) { return npq_debug_supported(a, true); }, [this] { showDebugger(true); });
  addToolIn(0, tr("&Internal Debugger..."), [](npq_app *a) { return npq_debug_supported(a, false); }, [this] { showDebugger(false); });
  addToolIn(1, QString::fromUtf8(npq_tool_label(NPQ_TOOL_CARD_LIBRARY)), [](npq_app *a) { return npq_has_capability(a, NPQ_CAP_CARD | NPQ_CAP_HP41); },
            [this] { showCardLibrary(); });
  addToolIn(1, QString::fromUtf8(npq_tool_label(NPQ_TOOL_PROGRAM_LIBRARY)), [](npq_app *a) { return npq_has_capability(a, NPQ_CAP_PROGRAM_LIBRARY); },
            [this] { showProgramLibrary(); });
  {
    const auto hpil = [](npq_app *a) { return npq_has_capability(a, NPQ_CAP_HPIL); };
    const auto infrared = [](npq_app *a) { return npq_has_capability(a, NPQ_CAP_INFRARED); };
    const auto thermal = [](npq_app *a) { return npq_has_capability(a, NPQ_CAP_PRINTER82143); };
    addToolIn(5, tr("Virtual HP-IL..."), hpil, [this] { showLink(NPQ_LINK_HPIL); });
    addToolIn(5, tr("PIL-Box Serial Connection..."), hpil, [this] { showLink(NPQ_LINK_PILBOX_SERIAL); });
    addToolIn(6, tr("Infrared Printer UDP..."), infrared, [this] { showLink(NPQ_LINK_INFRARED); });
    addToolIn(6, tr("82143A Printer UDP..."), thermal, [this] { showLink(NPQ_LINK_THERMAL_UDP); });
    addToolIn(6, tr("82143A Serial Connection..."), thermal, [this] { showLink(NPQ_LINK_THERMAL_SERIAL); });
  }
  {
    const auto hp75 = [](npq_app *a) { return npq_has_capability(a, NPQ_CAP_HP75); };
    addToolIn(2, tr("HP-75 Modules..."), hp75, [this] { showHp75Modules(); });
    addToolIn(5, tr("HP-75 HP-IL Devices..."), hp75, [this] { showHp75Hpil(); });
    addToolIn(1, tr("Load Program..."), hp75, [this] { loadHp75Program(); });
  }
  buildCardTools();
  buildPrinterTools();
  updateTools();
}

// Help > HP Documentation (rebuilt each time it opens: the card in the reader and the modules change it), and the View
// items that exist only for an HP-41 (its display font) and for an HP-75 with the Large Screen.
void MainWindow::buildDocsAndFonts() {
  docsMenu_ = new QMenu(tr("HP &Documentation"), this);
  connect(docsMenu_, &QMenu::aboutToShow, this, [this] {
    docsMenu_->clear();
    npq_app *a = face_->app();
    if (!a) { docsMenu_->setEnabled(false); return; }
    static npq_doc links[128];
    const size_t n = npq_docs(a, links, 128);
    QMenu *subs[3] = {docsMenu_, nullptr, nullptr};   // in the core's order: a submenu's entry comes before its links
    for (size_t i = 0; i < n; i++) {
      const npq_doc &d = links[i];
      QMenu *in = d.menu >= 0 && d.menu < 3 && subs[d.menu] ? subs[d.menu] : docsMenu_;
      if (d.separator) in->addSeparator();
      if (d.submenu > 0) {
        if (d.submenu < 3) subs[d.submenu] = in->addMenu(QString::fromUtf8(d.title));
        continue;
      }
      const QString url = QString::fromUtf8(d.url ? d.url : "");
      in->addAction(QString::fromUtf8(d.title), this, [this, url] { openDocumentation(url); });
    }
  });
  helpMenu_->addMenu(docsMenu_);
  helpMenu_->addSeparator();

  hp41FontMenu_ = new QMenu(tr("HP-41 Display Font"), this);
  auto *fonts41 = new QActionGroup(this);
  for (int i = 0; npq_hp41_font_name(i); i++) {
    QAction *a = hp41FontMenu_->addAction(QString::fromUtf8(npq_hp41_font_name(i)));
    a->setCheckable(true);
    fonts41->addAction(a);
    a->setChecked(npq_hp41_font() == i);
    connect(a, &QAction::triggered, this, [this, i] { setHp41Font(i); });
  }
  hp75ScreenMenu_ = new QMenu(tr("HP-75 Large Screen"), this);
}

bool MainWindow::viewMenuHas(const QString &submenu) const {
  for (QAction *a : viewMenu_->actions()) if (a->menu() && a->menu()->title() == submenu) return a->isVisible();
  return false;
}

void MainWindow::openDocumentation(const QString &url) {
  lastDocument_ = url;
  if (url.isEmpty()) return;
  QDesktopServices::openUrl(url.startsWith("http") ? QUrl(url) : QUrl::fromLocalFile(url));
}

void MainWindow::setHp41Font(int font) {
  npq_hp41_set_font(face_->app(), font);
  settings().setValue("display/hp41Font", QString::fromUtf8(npq_hp41_font_name(font)));
  face_->refresh();
}

void MainWindow::setHp75Font(int font) {
  npq_hp75_set_font(face_->app(), font);
  settings().setValue("display/hp75Font", QString::fromUtf8(npq_hp75_font_name(font)));
  face_->refresh();
}

void MainWindow::setHp75Size(int cols, int rows) {
  if (!face_->app() || !npq_hp75_set_size(face_->app(), cols, rows)) return;
  settings().setValue("display/hp75Size", QString("%1x%2").arg(cols).arg(rows));
  face_->refresh();
}

void MainWindow::setHp75Hints(bool on) {
  if (!face_->app()) return;
  npq_hp75_set_key_hints(face_->app(), on);
  settings().setValue("display/hp75Hints", on);
  face_->refresh();
}

// The two View submenus come and go with the calculator; their checks follow the core.
void MainWindow::updateViewExtras() {
  npq_app *a = face_->app();
  const bool font41 = a && npq_hp41_font_applies(a);
  if (font41 && !hp41FontAction_) hp41FontAction_ = viewMenu_->addMenu(hp41FontMenu_);
  if (hp41FontAction_) hp41FontAction_->setVisible(font41);
  if (font41)
    for (QAction *x : hp41FontMenu_->actions()) x->setChecked(x->text() == QString::fromUtf8(npq_hp41_font_name(npq_hp41_font())));
  const bool large = a && npq_has_capability(a, NPQ_CAP_HP75_LARGE_SCREEN);
  if (large && !hp75ScreenAction_) {
    hp75ScreenAction_ = viewMenu_->addMenu(hp75ScreenMenu_);
    auto *sizes = new QActionGroup(this);
    for (size_t i = 0; i < npq_hp75_size_count(); i++) {
      int cols = 0, rows = 0;
      npq_hp75_size(i, &cols, &rows);
      QAction *s = hp75ScreenMenu_->addAction(QString("%1 x %2%3").arg(cols).arg(rows).arg(i == 0 ? tr(" (default)") : QString()));
      s->setCheckable(true);
      s->setData(int(i) + 1);
      sizes->addAction(s);
      connect(s, &QAction::triggered, this, [this, cols, rows] { setHp75Size(cols, rows); });
    }
    hp75ScreenMenu_->addSeparator();
    QAction *hints = hp75ScreenMenu_->addAction(tr("Show Key Hints"));
    hints->setCheckable(true);
    connect(hints, &QAction::triggered, this, [this](bool on) { setHp75Hints(on); });
    QMenu *fontMenu = hp75ScreenMenu_->addMenu(tr("Font"));   // a submenu, as on Windows
    auto *fonts = new QActionGroup(this);
    for (int i = 0; npq_hp75_font_name(i); i++) {
      QAction *f = fontMenu->addAction(QString::fromUtf8(npq_hp75_font_name(i)));
      f->setCheckable(true);
      f->setData(-1 - i);
      fonts->addAction(f);
      connect(f, &QAction::triggered, this, [this, i] { setHp75Font(i); });
    }
  }
  if (hp75ScreenAction_) hp75ScreenAction_->setVisible(large);
  if (large) {
    const int choice = npq_hp75_size_choice(a);
    for (QAction *x : hp75ScreenMenu_->actions()) {
      if (x->text() == tr("Show Key Hints")) x->setChecked(npq_hp75_key_hints(a));
      else if (x->data().isValid() && x->data().toInt() > 0) x->setChecked(x->data().toInt() == choice);
      else if (x->menu())
        for (QAction *f : x->menu()->actions()) f->setChecked(-1 - f->data().toInt() == npq_hp75_font());
    }
  }
}

void MainWindow::buildHelpMenu() {
  helpMenu_ = menuBar()->addMenu(tr("&Help"));
  buildDocsAndFonts();
  needsCalculator_ << add(helpMenu_, tr("&Keyboard..."), [this] { showKeyboardHelp(); });
  keymapLabels_ = helpMenu_->addAction(tr("Show Keyboard &Mappings"));
  keymapLabels_->setCheckable(true);
  connect(keymapLabels_, &QAction::triggered, this, [this](bool on) { toggleKeymapLabels(on); });
  add(helpMenu_, tr("&About"), [this] { showAbout(); });
}

QMenu *MainWindow::menu(const QString &title) const {
  for (QAction *a : menuBar()->actions())
    if (a->menu() && a->isVisible() && plain(a->text()) == title) return a->menu();
  return nullptr;
}

QAction *MainWindow::action(const QString &text) const {
  QList<QMenu *> todo;
  for (QAction *a : menuBar()->actions()) if (a->menu()) todo << a->menu();
  while (!todo.isEmpty()) {
    QMenu *m = todo.takeFirst();
    for (QAction *a : m->actions()) {
      if (a->menu()) todo << a->menu();
      QString t = plain(a->text());
      const int tab = t.indexOf('\t');
      if (tab >= 0) t = t.left(tab);
      if (t == text) return a;
    }
  }
  return nullptr;
}

// The faceplates folder and the faceplate pacs beside it (or one level down, as an unpacked download lands), and
// the user's own folder of pacs.
size_t MainWindow::scanCatalog() {
  const size_t count = npq_catalog_scan(facesRoot_.toUtf8().constData());
  QDir parent(QFileInfo(facesRoot_).absoluteDir());
  npq_catalog_pacs(parent.filePath("faceplate-pacs").toUtf8().constData());
  for (const QFileInfo &entry : parent.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
    npq_catalog_pacs(QDir(entry.absoluteFilePath()).filePath("faceplate-pacs").toUtf8().constData());
  npq_catalog_pacs((QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/faceplate-pacs").toUtf8().constData());
  return count ? npq_catalog_count() : 0;
}

// Choose Calculator as the Windows menu has it: one entry per model, labelled with the model's name (and its
// family), in the catalog's order, with no grouping.
void MainWindow::refreshCatalog() {
  chooseMenu_->clear();
  const size_t count = scanCatalog();
  int listed = 0;
  for (size_t i = 0; i < count; i++) {
    char label[640];
    if (!npq_catalog_menu_entry(i, label, sizeof label)) continue;
    QString text = QString::fromUtf8(label);
    text.replace('&', "&&");   // a source title is not a mnemonic
    QAction *a = chooseMenu_->addAction(text);
    const QString path = QString::fromUtf8(npq_catalog_item(i)->path);
    connect(a, &QAction::triggered, this, [this, path] { chooseCalculator(path); });
    listed++;
  }
  if (!listed) chooseMenu_->addAction(tr("No prepared calculators found"))->setEnabled(false);
}

// The settings name calculators by their full path, and an AppImage has another folder at each start: one of the program's own faces that
// is gone is looked for in the same place in this program's folder. A file of the user's that is gone stays as it is.
QString MainWindow::movedFace(const QString &path) const {
  if (facesRoot_.isEmpty() || QFileInfo::exists(path)) return path;
  const QString folder = "/nonpareil-plus/faceplates/";   // where the packages have them
  const qsizetype at = path.lastIndexOf(folder);
  const QString here = at < 0 ? QString() : facesRoot_ + "/" + path.mid(at + folder.size());
  return !here.isEmpty() && QFileInfo::exists(here) ? here : path;
}

QStringList MainWindow::recentPaths() const {
  QStringList recent = settings().value("recent").toStringList();
  for (QString &path : recent) path = movedFace(path);
  recent.removeDuplicates();
  return recent;
}

void MainWindow::refreshRecent() {
  recentMenu_->clear();
  const QStringList recent = recentPaths();
  for (const QString &path : recent) {
    char name[640];
    npq_recent_name(path.toUtf8().constData(), name, sizeof name);
    QAction *a = recentMenu_->addAction(QString::fromUtf8(name).replace('&', "&&"));   // a name's & is not a mnemonic
    a->setToolTip(path);
    connect(a, &QAction::triggered, this, [this, path] { openRecent(path); });
  }
  recentMenu_->setEnabled(!recent.isEmpty());
}

// An entry whose file is gone (deleted, moved, on a drive that is not there) offers to leave the list, as on Windows.
void MainWindow::openRecent(const QString &path) {
  if (QFileInfo::exists(path)) {   // a calculator opens as from Choose Calculator, with the entry's own skin; a file as before
    char model[64] = "";
    if (path.endsWith(".kml", Qt::CaseInsensitive) && npq_kml_model(path.toUtf8().constData(), model, sizeof model)) openOrResume(path, model);
    else openDocument(path);
    return;
  }
  QMessageBox box(QMessageBox::Question, tr("Recent Calculators"),
                  tr("This document is no longer available:\n%1\n\nRemove it from the Recent Calculators list?").arg(path),
                  QMessageBox::Yes | QMessageBox::No, this);
  box.setObjectName("recentGone");
  if (box.exec() != QMessageBox::Yes) return;
  QStringList recent = recentPaths();
  recent.removeAll(path);
  settings().setValue("recent", recent);
  refreshRecent();
}

void MainWindow::remember(const QString &path) {
  QStringList recent = recentPaths();
  recent.removeAll(path);
  recent.prepend(path);
  while (recent.size() > kRecentMax) recent.removeLast();
  settings().setValue("recent", recent);
  refreshRecent();
}

// Rotate Orientation is offered only for a face that can turn: an adaptive one with two orientations, or a bitmap skin with a paired
// one (Windows grays it; here it is left out, so the menu does not list what does nothing).
void MainWindow::updateRotateVisible() {
  if (!rotate_) return;
  npq_app *a = face_->app();
  bool can = a && npq_has_two_orientations(a);
  if (a && !can && !npq_adaptive(a)) {
    char paired[4096];
    can = npq_paired_orientation(a, currentKml_.toUtf8().constData(), paired, sizeof paired);
  }
  rotate_->setVisible(can);
}

void MainWindow::refreshEnabled() {
  const bool have = face_->app() != nullptr;
  for (QAction *a : needsCalculator_) a->setEnabled(have);
  updateRotateVisible();
  if (back_) {
    back_->setEnabled(have && npq_back_available(face_->app()));
    back_->setChecked(backLabel_ && backLabel_->isVisible());
  }
  if (backLabel_) backLabel_->refresh();   // it follows the calculator, and closes when that has no back label
  if (overlayMenu_) {
    overlayMenu_->menuAction()->setVisible(have && npq_overlay_available(face_->app()));
    overlayMenu_->menuAction()->setEnabled(have && npq_adaptive(face_->app()));   // a bitmap skin has no faceplate to relabel
  }
  if (have) {
    if (pause_) pause_->setChecked(npq_paused(face_->app()));
    if (lock_) lock_->setChecked(npq_orientation_lock(face_->app()) != 0);
    if (magnify_) magnify_->setChecked(npq_magnify(face_->app()));
    if (compact_) {   // Compact belongs to the calculator: its mark and its place follow the one that is open
      const bool has = npq_has_compact(face_->app());
      compact_->setVisible(has);
      compact_->setChecked(has && npq_compact(face_->app()));
    }
    if (keymapLabels_) {
      keymapLabels_->setEnabled(npq_keymap_labels_available(face_->app()));
      keymapLabels_->setChecked(npq_keymap_labels(face_->app()));
    }
    const double speed = settings().value(QString("speed/%1").arg(QString::fromUtf8(npq_model(face_->app()))),
                                          npq_speed_value(npq_speed_default())).toDouble();
    for (int s = 0; s < npq_speed_count() && speeds_; s++)
      if (npq_speed_value(s) == speed) speeds_->actions().at(s)->setChecked(true);
  }
}

// An open calculator uses its default face, with the HP-35 as a fallback.
// An empty Linux window uses the launcher icon. On macOS the Dock keeps the app icon.
void MainWindow::applyIcon() {
  QString model = face_->app() ? QString::fromUtf8(npq_model(face_->app())) : QString();
#ifdef Q_OS_LINUX
  if (model.isEmpty()) {
    static const QIcon program = applicationIcon();
    setWindowIcon(program);
    QApplication::setWindowIcon(program);
    return;
  }
#endif
  if (!icons_.contains(model)) {
    static const int sizes[] = {16, 24, 32, 48, 64, 128, 256};
    constexpr int kCount = int(sizeof sizes / sizeof sizes[0]);
    for (const QString &name : {model, QString("35")}) {
      if (name.isEmpty()) continue;
      uint32_t *pixels[kCount];
      QList<QImage> images;
      for (int i = 0; i < kCount; i++) pixels[i] = new uint32_t[size_t(sizes[i]) * sizes[i]];
      if (npq_model_icons(name.toUtf8().constData(), sizes, kCount, pixels)) {
        QIcon icon;
        for (int i = 0; i < kCount; i++)
          icon.addPixmap(QPixmap::fromImage(QImage(reinterpret_cast<const uchar *>(pixels[i]), sizes[i], sizes[i],
                                                   sizes[i] * 4, QImage::Format_ARGB32).copy()));
        icons_.insert(model, icon);
      }
      for (int i = 0; i < kCount; i++) delete[] pixels[i];
      if (icons_.contains(model)) break;
    }
  }
  const QIcon icon = icons_.value(model);
  setWindowIcon(icon);
#ifndef Q_OS_MACOS
  QApplication::setWindowIcon(icon);
#endif
}

// The face keeps its proportions inside a window that is not held to them (Wayland: the compositor sizes it while
// it is dragged, and the size set from here is taken only after the drag): drawn as large as fits, the rest transparent.
void MainWindow::setBoxedFace(bool on) {
  boxed_ = on;
  setAttribute(Qt::WA_TranslucentBackground, on);
  face_->setTransparentMargins(on);
  updateBoxing();
}

void MainWindow::updateBoxing() {
  const bool aspect = face_->app() && !face_->designSize().isEmpty() &&
                      (turnedInPlace_ || ((boxed_ || isMaximized() || isFullScreen()) && npq_keep_proportions(face_->adaptive(), keepProportions(), false)));
  face_->setLetterbox(aspect);
  aspectTimer_.start(100);
}

// Only while the window is dragged: a window manager that found the proportions there at any other time would hold them when it
// maximizes the window (KWin), or change its size by itself (Metacity).
void MainWindow::updateAspect() {
  const bool held = dragged_ && !realTries_ && !isMaximized() && !isFullScreen() && proportionsHeld() && !face_->designSize().isEmpty() && debugResize() <= 1;
  if (!dragged_ || !beside_.isValid()) beside_ = size() - face_->size();   // in a drag the face may not have been laid out yet
  const QSize shape = held ? face_->designSize() : QSize();
  const QSize base = (QSizeF(beside_) * devicePixelRatioF()).toSize();
  const QSize now = (QSizeF(size() - beside_) * devicePixelRatioF()).toSize();
  x11::setAspect(this, shape, base, now);
}

bool MainWindow::nativeEvent(const QByteArray &type, void *message, qintptr *result) {
  if (dragged_ && x11::hintsWritten(type, message) && !aspectTimer_.isActive()) aspectTimer_.start(20);   // Qt writes them anew, without the proportions
  return QMainWindow::nativeEvent(type, message, result);
}

bool MainWindow::keepProportions() const { return settings().value("proportions", true).toBool(); }
bool MainWindow::proportionsHeld() const {
  return face_->app() && npq_keep_proportions(face_->adaptive(), keepProportions(), ctrlHeld());
}

// Mutter can map a saved maximized window at its normal size. Check once when
// the window has appeared, before a later user restore could be mistaken for it.
void MainWindow::paintEvent(QPaintEvent *e) {
  QMainWindow::paintEvent(e);
  if (!std::exchange(reopenMaximized_, false)) return;
  QTimer::singleShot(0, this, [this] {
    x11::Window real;
    if (!isVisible() || isMinimized() || isFullScreen() || !x11::read(this, &real) || real.large || real.pointerDown) return;
    // Qt may still believe it is maximized and ignore a second request.
    setWindowState(windowState() & ~Qt::WindowMaximized);
    showMaximized();
  });
}

constexpr int kHintWait = 1500;   // ms to allow for an unreported mouse button
constexpr int kStill = 250;   // ms without a new size: the drag is over, or rests. A remote desktop sends 10 to 15 sizes a second.

void MainWindow::showEvent(QShowEvent *e) {
  QMainWindow::showEvent(e);
  if (windowHandle()) connect(windowHandle(), &QWindow::screenChanged, this, &MainWindow::fitOnScreen, Qt::UniqueConnection);
  fitOnScreen();   // moving to another X screen can recreate the window there
}

// Moving between screens at different scales need not send a resize. Give
// Qt time to update the frame margins before comparing logical sizes.
void MainWindow::fitOnScreen() {
  QTimer::singleShot(kStill, this, [this] {
    if (!isVisible() || isMinimized() || isMaximized() || isFullScreen() || !face_->app() || !screen()) return;
    const QSize room = screen()->availableGeometry().size() - (frameGeometry().size() - face_->size());
    if (room.isEmpty() || face_->size().boundedTo(room) == face_->size()) return;
    if (lastResize_.isValid() && lastResize_.elapsed() < kStill) return fitOnScreen();
    x11::Window real;
    if (x11::read(this, &real)) {
      if (real.large) return;
      if (real.pointerDown) return fitOnScreen();
    }
    resize(size() - face_->size() + face_->size().scaled(room, Qt::KeepAspectRatio));
  });
}

// Resizing keeps the face's proportions, as the Windows window does, so the face never has a black margin:
// a bitmap face always, an adaptive one when View > Keep Proportions is on (Ctrl held switches), and the
// window takes the size that has them (the same rule as the Windows drag: the dragged side leads, a corner
// follows the larger scale).
void MainWindow::resizeEvent(QResizeEvent *e) {
  QMainWindow::resizeEvent(e);
  if (shapeActive()) shapeTimer_.start(80);   // whatever the window system did to the size, the shape is read for the size it settled at
  if (debugResize())
    std::fprintf(stderr, "NPQ_DEBUG_RESIZE: resize %dx%d -> %dx%d, platform '%s', %s%s\n", e->oldSize().width(), e->oldSize().height(),
                 e->size().width(), e->size().height(), qPrintable(QGuiApplication::platformName()), fitting_ ? "(set by the snap) " : "",
                 debugResize() > 1 ? "(snap off)" : "");
  if (isMaximized() || isFullScreen()) largeSize_ = e->size();
  if (debugResize() > 1) return;
  if (!isMaximized() && !isFullScreen() && (fitting_ || !e->spontaneous())) ownSize_ = e->size();
  if (fitting_ || !face_->app() || isMaximized() || isFullScreen()) return;
  if (!settled_.isValid()) settled_ = e->oldSize().isValid() ? e->oldSize() : e->size();
  if (!realTimer_.isActive()) {
    // Corrected while the button was held, but not reported: the window manager sets the size of the mouse once more when it is
    // let go. That is still the same drag, not one of the other edge.
    const bool undone = e->spontaneous() && e->size() == uncorrected_;
    resizedFrom_ = undone ? correctedFrom_ : settled_;
    if (!undone) uncorrected_ = QSize();
  }
  pendingZoom_ = e->spontaneous() && e->oldSize().isValid() && normalSize_.isEmpty();
  if (e->spontaneous()) followResize();   // else the size was set by this program
  else face_->setSizing(false);
  snapTimer_.start(kStill);
  if (!realTimer_.isActive()) realTimer_.start(kStill + 30);
}

void MainWindow::moveEvent(QMoveEvent *e) {
  QMainWindow::moveEvent(e);
  if (size() == lastPlace_.size()) lastPlace_ = realPlace();   // moved only; while it is resized, followResize compares the two
}

// Where the window is by the last word of the window system: in a resize event geometry() still has the old position.
QRect MainWindow::realPlace() const { return windowHandle() ? windowHandle()->geometry() : geometry(); }

// While the user drags the border the window is never sized from here: the window manager would answer with the size of the
// mouse, and the window would jump between the two. Under X11 the manager is told the proportions and holds them itself. Until
// it does, and where it cannot (Wayland, macOS), the face keeps them inside the window, at the edges that stand still.
void MainWindow::followResize() {
  const bool again = lastResize_.isValid() && lastResize_.elapsed() < 2 * kStill;
  lastResize_.start();
  const QRect was = std::exchange(lastPlace_, realPlace()), now = lastPlace_;
  if (was.isValid() && now.left() != was.left()) keepRight_ = std::abs(now.right() - was.right()) <= 1;
  else if (now.width() != was.width()) keepRight_ = false;
  if (was.isValid() && now.top() != was.top()) keepBottom_ = std::abs(now.bottom() - was.bottom()) <= 1;
  else if (now.height() != was.height()) keepBottom_ = false;
  // Each question to the X server waits for its answer, which takes long over a network: then not for every size.
  if (!asked_.isValid() || asked_.elapsed() >= 2 * askTook_) {
    asked_.start();
    x11::Window real;
    const bool x = x11::read(this, &real);
    largeSeen_ = x && real.large;
    if (x) {
      // A new size may come from being maximized, and be told before that is. The mouse button tells a drag; a remote desktop may
      // not report it, and there a drag is more than one size.
      if (!real.large && (real.pointerDown || (again && normalSize_.isEmpty()))) {
        dragged_ = true;
        buttonSeen_ = buttonSeen_ || real.pointerDown;
        hintTimer_.stop();
        updateAspect();   // also when Ctrl was pressed or let go
      }
    }
    dragCtrl_ = -1;
    dragCtrl_ = ctrlHeld();   // what it was at the last size holds until the window is corrected, though the key is let go with the mouse
    askTook_ = asked_.restart();
  }
  // From the first size on: also a size that is no drag shows the face in its proportions until it is corrected.
  face_->setSizing(!largeSeen_ && !face_->designSize().isEmpty() && proportionsHeld(), keepRight_, keepBottom_);
}

// The size that keeps the proportions, set once the window stands still, from the edges that did not move.
void MainWindow::correctSize(const QSize &to) {
  uncorrected_ = size();
  correctedFrom_ = realTries_ || realTimer_.isActive() ? resizedFrom_ : settled_;
  QRect place = realPlace();
  if (keepRight_) place.setLeft(place.right() + 1 - to.width());
  if (keepBottom_) place.setTop(place.bottom() + 1 - to.height());
  place.setSize(to);
  fitting_ = true;
  if (place.topLeft() == realPlace().topLeft()) resize(to); else setGeometry(place);
  fitting_ = false;
  lastPlace_ = place;
}

// Ctrl as the window system has it now. keyboardModifiers() is the state at the last key or mouse event this program
// got, so a Ctrl pressed in another window (a shortcut) and let go while this one was not focused stays "down" in it
// and would make every free resize snap to the face's proportions; queryKeyboardModifiers() asks for the real state.
bool MainWindow::ctrlHeld() const {
  if (dragCtrl_ >= 0) return dragCtrl_ != 0;
  if (ctrlOverride_ >= 0) return ctrlOverride_ != 0;
  return calculatorCtrl(QGuiApplication::queryKeyboardModifiers());
}

QSize MainWindow::proportionalSize(const QSize &now, const QSize &from) const {
  const QSize design = face_->designSize();
  if (design.isEmpty() || !proportionsHeld()) return now;
  int edge = NPQ_EDGE_BOTTOMRIGHT;
  if (from.isValid()) {
    if (from.height() == now.height()) edge = NPQ_EDGE_RIGHT;
    else if (from.width() == now.width()) edge = NPQ_EDGE_BOTTOM;
  }
  long w = now.width(), h = now.height();
  const long frameW = std::max(0, width() - face_->width()), frameH = std::max(0, height() - face_->height());
  const auto fit = [&](int side) {
    return npq_aspect_fit(side, &w, &h, frameW, frameH, design.width(), design.height(), 60, 60);
  };
  if (!fit(edge)) return now;
  // A tiled window can arrive without any drag. The longer side of the
  // corrected window must still fit, including the title and borders.
  if (screen()) {
    const QSize room = screen()->availableGeometry().size() - (frameGeometry().size() - size());
    if (w > room.width()) { w = room.width(); fit(NPQ_EDGE_RIGHT); }
    if (h > room.height()) { h = room.height(); fit(NPQ_EDGE_BOTTOM); }
  }
  return QSize(int(w), int(h));
}

void MainWindow::snapToProportions() {
  if (debugResize() > 1) return;
  if (fitting_ || !face_->app() || isMaximized() || isFullScreen()) return;
  x11::Window real;
  const bool x = x11::read(this, &real);
  if (x && (real.large || real.pointerDown || dragged_)) return;   // checkRealSize corrects the size after a drag
  if (!normalSize_.isEmpty()) {
    // A window manager can report the normal state while Qt still has the full
    // screen size. Never fit the restored face to that transient rectangle.
    const QSize normal = std::exchange(normalSize_, QSize());
    if (x && screen() && normal.boundedTo(screen()->availableGeometry().size()) == normal) {
      const QSize pixels = (QSizeF(normal) * devicePixelRatioF()).toSize();
      if (size() != normal) resize(normal);
      else if (real.size != pixels) x11::ask(this, pixels);
      settled_ = normal;
      return;
    }
    // Restored, but still as large: the size comes later, and the snap then follows it, or the desktop keeps the window so.
    if (!x && size() == largeSize_ && size() != normal) return;
  }
  if (face_->designSize().isEmpty() || !proportionsHeld()) { settled_ = size(); return; }
  const QSize to = proportionalSize(size(), realTimer_.isActive() ? resizedFrom_ : settled_);
  if (std::abs(to.width() - width()) <= 1 && std::abs(to.height() - height()) <= 1) return;
  if (debugResize())
    std::fprintf(stderr, "NPQ_DEBUG_RESIZE: snap %dx%d -> %dx%d\n", width(), height(), to.width(), to.height());
  correctSize(to);
}

// While the window manager resizes the window with the mouse it drops the sizes asked for from here, and Qt goes on
// believing in them: the window then ends with another size than Qt's, and part of the face is cut off. So once the
// button is up the X server is asked for the real size, and the window for the one it is to have, until both agree. A
// window manager that gives another size on purpose (a tiling one) is asked a few times, and then its size stands.
void MainWindow::checkRealSize() {
  if (const qint64 still = lastResize_.isValid() ? lastResize_.elapsed() : kStill; still < kStill && !realTries_) return realTimer_.start(int(kStill - still) + 30);
  constexpr int kTries = 12, kPointerWaits = 600;   // about two seconds; about a minute, should a button never seem to be let go
  x11::Window real{};
  const auto done = [this, &real] {
    realTries_ = pointerWaits_ = 0;
    if (std::exchange(pendingZoom_, false) && !largeSeen_ && !real.large && isVisible() &&
        !isMinimized() && !isMaximized() && !isFullScreen()) rememberSize();
    // Where the button is not reported the drag may go on after a pause: the manager then still has the proportions.
    if (dragged_ && !std::exchange(buttonSeen_, false)) hintTimer_.start(kHintWait);
    else { dragged_ = false; dragCtrl_ = -1; }
    updateAspect();
    face_->setSizing(false);
    if (shapeActive()) shapeTimer_.start(80);
  };
  if (debugResize() > 1 || !face_->app() || !isVisible() || isMinimized() || isMaximized() || isFullScreen() || !x11::read(this, &real) || real.large) return done();
  if (real.pointerDown && pointerWaits_ < kPointerWaits) {
    pointerWaits_++;
    realTries_ = 0;
    dragged_ = true;
    updateAspect();   // Ctrl may have been pressed or let go
    realTimer_.start(100);
    return;
  }
  const double scale = devicePixelRatioF();
  const QSize now(int(std::lround(real.size.width() / scale)), int(std::lround(real.size.height() / scale)));
  QSize want = proportionalSize(now, resizedFrom_);
  const auto near = [](const QSize &a, const QSize &b, int by) { return std::abs(a.width() - b.width()) <= by && std::abs(a.height() - b.height()) <= by; };
  if (near(now, want, 1)) want = now;   // whole pixels: the window manager may round the other way
  // Without a button report, the pointer may still be holding this size.
  // Mutter fights a small correction then. Give it the same quiet time as
  // the aspect hint, but still correct the final pixels after release.
  else if (dragged_ && !buttonSeen_ && !realTries_ && lastResize_.isValid() && near(now, want, 8)) {
    const qint64 still = lastResize_.elapsed();
    if (still < kHintWait) return realTimer_.start(int(kHintWait - still) + 30);
  }
  if (debugResize())
    std::fprintf(stderr, "NPQ_DEBUG_RESIZE: the real window is %dx%d, Qt's %dx%d, wanted %dx%d\n", now.width(), now.height(), width(), height(), want.width(), want.height());
  const bool agreed = now == want && near(size(), now, scale == 1 ? 0 : 1);
  if (agreed || ++realTries_ > kTries) {
    settled_ = size();
    return done();
  }
  if (dragged_ && realTries_ == 1) updateAspect();   // the button is up: do not constrain the correction itself
  if (size() != want) {
    correctSize(want);
  } else {
    x11::ask(this, QSize(int(std::lround(want.width() * scale)), int(std::lround(want.height() * scale))));
  }
  realTimer_.start(150);
}

// Right-click on the face (away from the keys): the menus, as Windows offers them, so the menu bar can stay hidden.
QStringList MainWindow::contextMenuTitles() const {
  QStringList titles;
  for (QAction *top : menuBar()->actions())
    if (top->menu() && top->isVisible()) titles << top->text().remove('&');
  return titles;
}

void MainWindow::showMenusAt(const QPoint &global) {
  QMenu *popup = new QMenu(this);
  popup->setAttribute(Qt::WA_DeleteOnClose);
  connect(popup, &QMenu::aboutToHide, popup, &QObject::deleteLater);
  for (QAction *top : menuBar()->actions())
    if (top->menu() && top->isVisible()) popup->addMenu(top->menu());
  popup->popup(global);
}

// ---- skins and orientation ----

static QString variantFolder(const QString &model) { return settings().value("variant/" + model).toString(); }

void MainWindow::refreshSkinMenus() {
  if (!face_->app()) return;
  for (int pass = 0; pass < 2; pass++) {
    QMenu *menu = pass == 0 ? skinMenu_ : variantMenu_;
    if (!menu) continue;
    menu->clear();
    static npq_skin_choice choices[256];
    const size_t n = npq_skin_choices(face_->app(), currentKml_.toUtf8().constData(), pass == 0, choices, 256);
    for (size_t i = 0; i < n; i++) {
      QString text = QString::fromUtf8(choices[i].caption);
      text.replace('&', "&&");
      QAction *a = menu->addAction(text);
      a->setCheckable(true);
      a->setChecked(choices[i].checked);
      const QString path = QString::fromUtf8(choices[i].path);
      const bool base = choices[i].base;
      connect(a, &QAction::triggered, this, [this, path, base, pass] { chooseSkin(path, pass == 1 || base); });
    }
    if (pass == 0) {
      if (n) menu->addSeparator();
      menu->addAction(tr("Browse..."), this, [this] { browseSkin(); });
    }
  }
}

void MainWindow::browseSkin() {
  if (!face_->app()) return;
  const QString path = QFileDialog::getOpenFileName(this, tr("Select skin"), facesRoot_, tr("Calculator skin (*.kml)"));
  if (!path.isEmpty()) chooseSkin(path, false);
}

// A skin of the calculator shown: the machine stays. The variants chosen from the menus are remembered per
// model (as the Windows front end does), the default face by forgetting it.
void MainWindow::chooseSkin(const QString &kml, bool remember) {
  if (!face_->app() || npq_same_path(kml.toUtf8().constData(), currentKml_.toUtf8().constData())) return;
  QString problem;
  if (!face_->selectSkin(kml, &problem)) { error(tr("Select skin"), problem); return; }
  currentKml_ = kml;
  const QString model = QString::fromUtf8(npq_model(face_->app()));
  if (remember) {
    char folder[128], standard[4096];
    if (npq_default_skin(model.toUtf8().constData(), standard, sizeof standard) &&
        npq_same_path(standard, kml.toUtf8().constData()))
      settings().remove("variant/" + model);
    else if (npq_skin_folder(kml.toUtf8().constData(), folder, sizeof folder))
      settings().setValue("variant/" + model, QString::fromUtf8(folder));
  }
  settings().remove("freeSize/" + model);   // a different skin has its own shape
  applyOrientation();
  applySavedZoom();
  sizeToFace();
  refreshModelMenus();
}

// The orientation lock of the model is remembered; a locked skin starts on the locked face.
void MainWindow::applyOrientation() {
  if (!face_->app() || !npq_adaptive(face_->app())) return;
  const QString model = QString::fromUtf8(npq_model(face_->app()));
  const QString lock = settings().value("orientationLock/" + model).toString();
  npq_set_orientation_lock(face_->app(), lock.isEmpty() ? 0 : lock.at(0).toLatin1());
  bool turned = false;
  if (!lock.isEmpty()) turned = npq_show_locked_face(face_->app());   // a saved lock wins
  else {   // else the orientation the calculator was last shown in (turned with Rotate, or the window's shape)
    const QString shown = settings().value("shownOrientation/" + model).toString();
    if (!shown.isEmpty()) turned = npq_show_orientation(face_->app(), shown.at(0).toLatin1());
  }
  normalShown_ = npq_shown_orientation(face_->app());
  if (turned) face_->syncDesign();   // the window is sized from the face now shown
  face_->refresh();
}

// The orientation shown is kept per calculator, as the window's size is, so another calculator opened and this
// one again comes back as it was turned. (Written when a resize ends, which Rotate is, and on closing.)
void MainWindow::rememberShownOrientation() {
  npq_app *a = face_->app();
  if (!a || !npq_has_two_orientations(a)) return;
  // Maximized with Keep Proportions, the window's shape chose the face: the one it is restored with counts.
  const bool chosen = (isMaximized() || isFullScreen()) && normalShown_ && !npq_orientation_lock(a) && npq_keep_proportions(npq_adaptive(a), keepProportions(), false);
  const char shown = chosen ? normalShown_ : npq_shown_orientation(a);
  if (shown == 'L' || shown == 'P') settings().setValue("shownOrientation/" + QString::fromUtf8(npq_model(a)), QString(QChar(shown)));
}

void MainWindow::toggleLock() {
  npq_app *a = face_->app();
  if (!a || !npq_has_two_orientations(a)) { if (lock_) lock_->setChecked(false); return; }
  const char lock = npq_orientation_lock(a) ? 0 : npq_shown_orientation(a);   // lock the face shown: nothing turns
  npq_set_orientation_lock(a, lock);
  const QString key = "orientationLock/" + QString::fromUtf8(npq_model(a));
  if (lock) settings().setValue(key, QString(QChar(lock))); else settings().remove(key);
  face_->refresh();
  if (lock_) lock_->setChecked(lock != 0);
}

// Rotate Orientation: an adaptive face with two orientations turns in place (the window takes the other face's
// shape at the same scale); a bitmap skin takes its paired orientation's skin.
// The window takes the shape of a face of this design size at the scale the face has now (the frame stays what it
// is), and no larger than the screen: what Rotate does, and a change of the face's own shape (Compact) too.
void MainWindow::fitWindowToDesign(const QSize &design, double scale) {
  if (isMaximized() || isFullScreen()) showNormal();
  int width = std::max(60, int(design.width() * scale + .5)), height = std::max(60, int(design.height() * scale + .5));
  if (const QScreen *screen = this->screen()) {   // not larger than the screen
    const QRect avail = screen->availableGeometry();
    const double room = std::min((avail.width() - (this->width() - face_->width())) / double(width),
                                 (avail.height() - (this->height() - face_->height())) / double(height));
    if (room < 1.0) { width = int(width * room); height = int(height * room); }
  }
  resize(width + (this->width() - face_->width()), height + (this->height() - face_->height()));
  // Rotate and Compact replace the rectangle from the last free drag.
  if (settings().contains("freeSize/" + QString::fromUtf8(npq_model(face_->app())))) rememberSize();
}

// Magnify Display (each orientation's own choice), Compact Mode and Show Keyboard Mappings are kept per calculator, as on Windows:
// a calculator opens with what it was left with.
static QString magnifyKey(const QString &model, char orientation) { return QString("magnify/%1 %2").arg(model).arg(QChar(orientation)); }

void MainWindow::applyViewChoices() {
  npq_app *a = face_->app();
  if (!a) return;
  const QString model = QString::fromUtf8(npq_model(a));
  const QSize design = face_->designSize();   // as applyOrientation left it; the face itself may be drawn for the window's old shape
  for (char orientation : {'L', 'P'}) npq_set_magnify_orientation(a, orientation, settings().value(magnifyKey(model, orientation), false).toBool());
  if (npq_has_compact(a)) npq_set_compact(a, settings().value("compact/" + model, false).toBool());
  if (npq_keymap_labels_available(a)) npq_set_keymap_labels(a, settings().value("keymapLabels/" + model, false).toBool());
  if (npq_compact(a)) {   // a compact face has another shape: the window is sized from it, in the same orientation
    face_->setAllowOrientationTurn(true);
    npq_show_orientation(a, design.width() >= design.height() ? 'L' : 'P');
    face_->syncDesign();
  }
  face_->refresh();
  face_->setAllowOrientationTurn(false);
}

void MainWindow::toggleMagnify() {
  npq_app *a = face_->app();
  if (!a) return;
  const bool on = !npq_magnify(a);
  npq_set_magnify(a, on);
  const char shown = npq_shown_orientation(a);
  if (shown == 'L' || shown == 'P') {
    const QString key = magnifyKey(QString::fromUtf8(npq_model(a)), shown);
    if (on) settings().setValue(key, true); else settings().remove(key);
  }
  if (magnify_) magnify_->setChecked(npq_magnify(a));
  face_->refresh();
}

// Compact changes the face's own shape: the window follows it at the scale it had, as for Rotate.
void MainWindow::toggleCompact() {
  if (!face_->app() || !npq_has_compact(face_->app())) return;
  struct AllowTurn {
    FaceWidget *face;
    explicit AllowTurn(FaceWidget *face) : face(face) { face->setAllowOrientationTurn(true); }
    ~AllowTurn() { face->setAllowOrientationTurn(false); }
  } turn(face_);
  const QSize before = face_->designSize();
  const double scale = before.width() > 0 ? double(face_->width()) / before.width() : 1.0;
  npq_set_compact(face_->app(), !npq_compact(face_->app()));
  {
    const QString key = "compact/" + QString::fromUtf8(npq_model(face_->app()));
    if (npq_compact(face_->app())) settings().setValue(key, true); else settings().remove(key);
  }
  face_->syncDesign();
  face_->refresh();
  refreshShape();
  refreshModelMenus();
  if (face_->designSize() != before) fitWindowToDesign(face_->designSize(), scale);
}

void MainWindow::rotate() {
  npq_app *a = face_->app();
  if (!a) return;
  struct AllowTurn {
    FaceWidget *face;
    explicit AllowTurn(FaceWidget *face) : face(face) { face->setAllowOrientationTurn(true); }
    ~AllowTurn() { face->setAllowOrientationTurn(false); }
  } turn(face_);
  int aw = 0, ah = 0;
  if (npq_alt_design_size(a, &aw, &ah)) {
    if (isMaximized() || isFullScreen()) {   // stays as it is: the face turns inside the window, in its own proportions
      const char lock = npq_orientation_lock(a), other = npq_shown_orientation(a) == 'L' ? 'P' : 'L';
      if (lock) {
        settings().remove("freeSize/" + QString::fromUtf8(npq_model(a)));
        npq_set_orientation_lock(a, other);
        settings().setValue("orientationLock/" + QString::fromUtf8(npq_model(a)), QString(QChar(other)));
      } else {
        npq_show_orientation(a, other);
      }
      turnedInPlace_ = true;
      face_->syncDesign();
      updateBoxing();
      face_->refresh();
      refreshShape();
      return;
    }
    const QSize design = face_->designSize();
    const double scale = design.width() > 0 ? double(face_->width()) / design.width() : 1.0;
    const char lock = npq_orientation_lock(a), other = npq_shown_orientation(a) == 'L' ? 'P' : 'L';
    if (lock) npq_set_orientation_lock(a, other);
    fitWindowToDesign(QSize(aw, ah), scale);
    if (lock) {
      settings().setValue("orientationLock/" + QString::fromUtf8(npq_model(a)), QString(QChar(other)));
      face_->refresh();
    }
    return;
  }
  char paired[4096];
  if (npq_paired_orientation(a, currentKml_.toUtf8().constData(), paired, sizeof paired)) chooseSkin(QString::fromUtf8(paired), false);
  else QMessageBox::information(this, tr("Rotate Orientation"),
                                tr("No valid paired orientation skin is available for this calculator. The current state is unchanged."));
}

// ---- firmware, Factory Reset, Paste ----

// The marks and entries that belong to one calculator (Compact, Select skin, Variant, the printer's mode, the
// View items for the HP-41 and the HP-75) are read from the calculator that is open every time it changes, not when
// a menu is next opened, so they never show the calculator that was open before.
void MainWindow::refreshModelMenus() {
  refreshEnabled();
  refreshSkinMenus();
  updateViewExtras();
  if (face_->app() && printerModes_) {
    const int now = npq_printer_mode(face_->app(), -1);
    for (QAction *a : printerModes_->actions()) a->setChecked(a->data().toInt() == now);
  }
}

void MainWindow::refreshFirmwareMenu() {
  firmwareMenu_->clear();
  npq_app *a = face_->app();
  if (!a) return;
  for (int i = 0; i < firmwareChoices_; i++) {
    const QString name = QString::fromUtf8(npq_firmware_name(a, i));
    QString text = QString::fromUtf8(npq_firmware_label(a, i));
    text.replace('&', "&&");
    QAction *item = firmwareMenu_->addAction(text);
    item->setCheckable(true);
    item->setChecked(name == QString::fromUtf8(npq_firmware_current(a)));
    connect(item, &QAction::triggered, this, [this, name] { chooseFirmware(name); });
  }
  if (npq_lp_present(a)) {   // Panamatik's calculators: one setting for all of them
    if (firmwareChoices_) firmwareMenu_->addSeparator();
    QAction *sleep = firmwareMenu_->addAction(tr("Disable Sleep Mode"));
    sleep->setCheckable(true);
    sleep->setChecked(npq_lp_keep_awake());
    connect(sleep, &QAction::triggered, this, [this] {
      npq_lp_set_keep_awake(!npq_lp_keep_awake());
      settings().setValue("panamatik/disableSleep", npq_lp_keep_awake());
    });
    QAction *keys = firmwareMenu_->addAction(tr("Show Panamatik Calculator's Keys"));
    keys->setCheckable(true);
    keys->setChecked(npq_lp_guise());
    connect(keys, &QAction::triggered, this, [this] {
      npq_lp_set_guise(!npq_lp_guise());
      settings().setValue("panamatik/showKeys", npq_lp_guise());
      if (face_->app() && npq_lp_guise_update(face_->app())) face_->refresh();
    });
  }
}

void MainWindow::programReplaced() {
  if (programMemory_ && programMemory_->isVisible()) programMemory_->memoryChanged();
}

// A skin change keeps the live calculator. Opening a state can replace it
// without changing its model or even its application pointer.
void MainWindow::followTools(bool replaced, bool board) {
  npq_app *a = face_->app();
  if (!a) return;
  const auto hold = [this, replaced, board](QDialog *window, bool dirty) {
    if (!window) return false;
    const QVariant title = window->property("earlierTitle");
    if (title.isValid()) {
      if (!replaced || board) return true;
      window->setWindowTitle(title.toString());
      window->setProperty("earlierTitle", QVariant());
      for (auto *field : window->findChildren<QWidget *>()) {
        if (field->property("earlierEnabled").isValid()) {
          field->setEnabled(true);
          field->setProperty("earlierEnabled", QVariant());
        }
        if (field->property("earlierWritable").isValid()) {
          field->setProperty("readOnly", false);
          field->blockSignals(field->property("earlierWritable").toBool());
          field->setProperty("earlierWritable", QVariant());
        }
      }
    } else if (board && dirty) {
      window->setProperty("earlierTitle", window->windowTitle());
      window->setWindowTitle(tr("%1 - Unapplied edits for HP-%2 (read only)").arg(window->windowTitle(), toolModel_));
      // Leave text selectable for copying. Block Return in a read-only
      // field too, since that shortcut normally writes a register.
      for (auto *field : window->findChildren<QWidget *>()) {
        if (qobject_cast<QLineEdit *>(field) || qobject_cast<QPlainTextEdit *>(field)) {
          if (!field->property("readOnly").toBool()) {
            field->setProperty("earlierWritable", field->blockSignals(true));
            field->setProperty("readOnly", true);
          }
        } else if (field->isEnabled() && (qobject_cast<QAbstractButton *>(field) ||
                   qobject_cast<QAbstractSpinBox *>(field) || qobject_cast<QAbstractItemView *>(field) ||
                   qobject_cast<QComboBox *>(field) || qobject_cast<QMenuBar *>(field))) {
          field->setProperty("earlierEnabled", true);
          field->setEnabled(false);
        }
      }
      return true;
    }
    return false;
  };
  const bool keepProgram = hold(programMemory_, programMemory_ && programMemory_->hasEdits());
  const bool keepStack = hold(stack_, stack_ && stack_->hasEdits());
  const bool keepDebug = hold(internalDebugger_, internalDebugger_ && internalDebugger_->hasEdits());
  toolModel_ = QString::fromUtf8(npq_model(a));
  const auto has = [a](unsigned bit) { return npq_has_capability(a, bit); };
  const auto keep = [](QWidget *window, bool available) {
    if (!window || !window->isVisible()) return false;
    if (!available) window->hide();
    return available;
  };
  if (!keepProgram && programMemory_) {
    keep(programMemory_, has(NPQ_CAP_PROGRAM_MEMORY));
    if (replaced) programMemory_->calculatorChanged();
  }
  if (!keepStack) {
    if (stack_ && replaced) stack_->calculatorChanged();
    else if (keep(stack_, !npq_is_hp75_calculator(a))) stack_->refresh();
  }
  if (modules_ && replaced) modules_->calculatorChanged(has(NPQ_CAP_HP41));
  else if (keep(modules_, has(NPQ_CAP_HP41))) modules_->refresh();
  if (keep(cardLibrary_, has(NPQ_CAP_CARD | NPQ_CAP_HP41))) cardLibrary_->refresh();
  if (keep(programLibrary_, has(NPQ_CAP_PROGRAM_LIBRARY))) programLibrary_->refresh();
  for (DebuggerWindow *d : {programDebugger_, internalDebugger_}) {
    if (keepDebug && d == internalDebugger_) continue;
    const bool visible = keep(d, npq_debug_supported(a, d == programDebugger_));
    if (d && replaced) d->calculatorChanged();
    else if (visible) d->refresh();
  }
  for (int i = 0; i < 4; i++) keep(memoryTools_[i], has(i == 2 ? NPQ_CAP_NUT_RAM : NPQ_CAP_HP41));
  refreshMemoryTools(replaced);
  if (keep(hp75Modules_, has(NPQ_CAP_HP75))) {
    if (replaced) hp75Modules_->calculatorChanged(); else hp75Modules_->refresh();
  }
  if (keep(hp75Hpil_, has(NPQ_CAP_HP75))) {
    if (replaced) hp75Hpil_->calculatorChanged(); else hp75Hpil_->refresh();
  }
  for (auto *link : links_) if (link) {
    const auto k = link->kind();
    const auto bit = k == NPQ_LINK_HPIL || k == NPQ_LINK_PILBOX_SERIAL ? NPQ_CAP_HPIL :
                     k == NPQ_LINK_INFRARED ? NPQ_CAP_INFRARED : NPQ_CAP_PRINTER82143;
    if (replaced) link->discardEdits();
    if (keep(link, has(bit))) link->refresh();
  }
  if (keep(paper_, has(NPQ_CAP_PRINTER))) paper_->refresh();
}

void MainWindow::refreshMemoryTools(bool replaced) {
  for (int i = 0; i < 4; i++) {
    auto *tool = memoryTools_[i];
    if (!tool || (!tool->isVisible() && !(i == 3 && replaced))) continue;
    if (i < 2) static_cast<ReportWindow *>(tool)->refresh();
    else if (i == 2) static_cast<NutRamWindow *>(tool)->refresh();
    else static_cast<MemoryEditWindow *>(tool)->refresh(replaced);
  }
}

void MainWindow::calculatorReplaced(bool replaced) {
  followTools(replaced);
  refreshModelMenus();
  updateTools();
  face_->refresh();
}

void MainWindow::chooseFirmware(const QString &name, bool ask) {
  npq_app *a = face_->app();
  if (!a || name.isEmpty() || name == QString::fromUtf8(npq_firmware_current(a))) return;
  if (ask && QMessageBox::question(this, tr("Firmware"),
        tr("Switch to %1?\n\nThis clears the calculator's memory (as a battery change) and starts it afresh.")
          .arg(QString::fromUtf8(npq_firmware_label_of(name.toUtf8().constData())))) != QMessageBox::Yes) return;
  cancelPaste(false);
  if (!toolsMayGo()) return;
  if (option(NPQ_OPT_AUTOSAVE) && !autosaveNow()) {   // the switch clears the memory
    error(tr("Autosave"), tr("Recovery state could not be saved. The operation was cancelled and your calculator remains open. "
                             "Release any held key, finish any card transaction, and check the autosave folder/free space."));
    return;
  }
  if (!npq_firmware_select(a, name.toUtf8().constData())) {
    error(tr("Firmware"), tr("The firmware could not be loaded. Nothing changed."));
    return;
  }
  calculatorReplaced();
}

QString MainWindow::factoryResetFolder() const {
  return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/FactoryReset";
}

// A fresh state of the model, kept as a recovery file first (np_factory_reset saves it before clearing anything).
void MainWindow::factoryReset(bool ask) {
  npq_app *a = face_->app();
  if (!a || !npq_known_model(npq_loaded_model(a))) return;
  const QString model = QString::fromUtf8(npq_loaded_model(a));
  if (ask && QMessageBox::warning(this, tr("Factory Reset"),
        tr("Clear programs, registers and plug-in modules on the HP-%1?\n\nThe current firmware, appearance and explicit state files are kept.")
          .arg(model.toUpper()), QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Ok) return;
  if (!toolsMayGo()) return;
  QDir().mkpath(factoryResetFolder());
  cancelPaste(false);
  if (!npq_factory_reset(a, (factoryResetFolder() + "/" + model + ".nst").toUtf8().constData())) {
    error(tr("Factory Reset"), tr("Factory Reset could not save a fresh state. Release any key, finish any card transaction, "
                                  "and check the recovery folder and free space. Your calculator and saved state were kept."));
    return;
  }
  noteSave(model, factoryResetFolder() + "/" + model + ".nst", bytes(factoryResetFolder() + "/" + model + ".nst"));
  calculatorReplaced();
}

// A message that does not hold the calculator up (the paste goes on being cancelled behind it).
void MainWindow::notice(const QString &title, const QString &text, bool warning) {
  auto *box = new QMessageBox(warning ? QMessageBox::Warning : QMessageBox::Information, title, text, QMessageBox::Ok, this);
  box->setObjectName(title);   // macOS Qt leaves QMessageBox::windowTitle() empty
  box->setAttribute(Qt::WA_DeleteOnClose);
  box->setModal(false);
  box->show();
}

void MainWindow::cancelPaste(bool announce) {
  if (!paste_) return;
  npq_paste_cancel(paste_, face_->app(), "Input or calculator context changed.");
  npq_paste_free(paste_);
  paste_ = nullptr;
  applyTitle();
  if (announce) {
    pasteNotice_ = tr("Paste cancelled. Any input already entered remains on the calculator.");
    notice(tr("Paste as entry into X"), pasteNotice_);
  }
}

// Edit > Paste: the clipboard's text goes in as key presses at the firmware's pace, while the calculator runs.
void MainWindow::paste() {
  npq_app *a = face_->app();
  if (!a) return;
  cancelPaste(false);
  const QString title = tr("Paste as entry into X");
  if (npq_paused(a)) { QMessageBox::information(this, title, tr("Open and resume the calculator before pasting.")); return; }
  const QString text = QGuiApplication::clipboard()->text();
  if (text.isEmpty()) { error(title, tr("The clipboard does not contain text.")); return; }
  const QByteArray utf8 = text.toUtf8();
  if (size_t(utf8.size()) > npq_paste_max_text()) {
    error(title, tr("Clipboard text is empty, invalid Unicode, or exceeds 4096 UTF-8 bytes."));
    return;
  }
  char problem[256] = "";
  pasteClock_.start();
  paste_ = npq_paste_begin(a, utf8.constData(), 0, problem, sizeof problem);
  if (!paste_) { error(title, QString::fromUtf8(problem)); return; }
  setWindowTitle(tr("Pasting into calculator - Escape or other input cancels"));
}

void MainWindow::pasteTick() {
  if (!paste_) return;
  const int result = npq_paste_tick(paste_, face_->app(), uint64_t(pasteClock_.elapsed()));
  if (result == NPQ_PASTE_ACTIVE) return;
  const QString reason = QString::fromUtf8(npq_paste_reason(paste_));
  npq_paste_free(paste_);
  paste_ = nullptr;
  applyTitle();
  if (result == NPQ_PASTE_CANCELLED)
    notice(tr("Paste as entry into X"), tr("Paste stopped: %1 Any input already entered remains on the calculator.").arg(reason));
}

// ---- the HP-41's files ----

void MainWindow::newHp41Session() {
  npq_app *a = face_->app();
  if (!a) return;
  const auto answer = QMessageBox::question(this, tr("New HP-41 session"),
      tr("Start a new HP-41 session with cleared calculator memory.\n\nRemove the plug-in modules too?"),
      QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, QMessageBox::No);
  if (answer == QMessageBox::Cancel) return;
  startHp41Session(answer == QMessageBox::Yes);
}

bool MainWindow::startHp41Session(bool removeModules) {
  npq_app *a = face_->app();
  if (!a || !toolsMayGo()) return false;
  cancelPaste(false);
  if (!npq_hp41_new(a, removeModules)) {
    error(tr("New HP-41 session"), tr("Cannot start a new session: a module file is unavailable. Nothing changed."));
    return false;
  }
  calculatorReplaced();
  return true;
}

void MainWindow::exportV41() {
  if (!face_->app()) return;
  QString path = QFileDialog::getSaveFileName(this, tr("Export V41 Configuration"), QString(), tr("V41 configuration (*.lod)"));
  if (path.isEmpty()) return;
  if (!path.endsWith(".lod", Qt::CaseInsensitive)) {
    path += ".lod";
    if (!mayReplace(path)) return;
  }
  exportLod(path);
}

bool MainWindow::exportLod(const QString &path) {
  if (!face_->app() || !npq_hp41_export_lod(face_->app(), path.toUtf8().constData())) {
    error(tr("V41 export"), tr("Cannot export LOD. Check the destination folder, installed module files, and HP-41 configuration."));
    return false;
  }
  return true;
}

void MainWindow::importV41() {
  const QString path = QFileDialog::getOpenFileName(this, tr("Import V41 Configuration"), QString(), tr("V41 configuration (*.lod)"));
  if (!path.isEmpty()) openLod(path);
}

// The configuration is read into a calculator opened for it (each of the 41C, 41CV and 41CX in turn, until one
// takes it), so a document that fails leaves the open calculator alone.
bool MainWindow::openLod(const QString &document) {
  cancelPaste(false);
  const size_t count = scanCatalog();
  npq_app *candidate = nullptr;
  QString skin;
  for (const char *model : {"41c", "41cv", "41cx"}) {
    for (int adaptive = 1; adaptive >= 0 && !candidate; adaptive--) {
      for (size_t i = 0; i < count && !candidate; i++) {
        const npq_known *k = npq_catalog_item(i);
        const QString m = model;
        const QString want = adaptive ? "/" + m + "-adaptive/" + m + ".kml" : "/" + m + "/" + m + ".kml";   // the model's own faces, not a variant
        if (!QString::fromUtf8(k->path).endsWith(want)) continue;
        npq_app *trial = npq_open(k->path);
        if (trial && npq_hp41_import_lod(trial, document.toUtf8().constData())) { candidate = trial; skin = QString::fromUtf8(k->path); npq_set_unchanged(trial); }
        else if (trial) npq_close(trial);
      }
    }
    if (candidate) break;
  }
  if (!candidate) {
    const QString why = QString::fromUtf8(npq_hp41_lod_error());
    error(tr("V41 configuration"), tr("Cannot open the V41 configuration or find its prepared calculator.\n"
          "Check the .lod file and its MOD/RAW sidecars.\n%1%2The current calculator was preserved.")
          .arg(why, why.isEmpty() ? QString() : QString("\n")));
    return false;
  }
  if (!face_->adopt(candidate)) return false;
  tellLeftOut(tr("V41 configuration"));
  afterOpen(skin, document, false);
  calculatorReplaced();
  return true;
}

void MainWindow::importDump() {
  if (!face_->app()) return;
  const QString path = QFileDialog::getOpenFileName(this, tr("Import HP-41 DM41 Dump"), QString(), tr("DM41 dump (*.d41);;All files (*)"));
  if (!path.isEmpty()) importDumpFile(path);
}

bool MainWindow::importDumpFile(const QString &path) {
  if (!toolsMayGo()) return false;
  // What is in the calculator is kept first, as for a state file; here also what is in no file yet, since nothing asks.
  const QString model = face_->app() ? QString::fromUtf8(npq_loaded_model(face_->app())) : QString();
  QString kept, made;
  if (face_->app() && (npq_used(face_->app()) || !latestState(model).isEmpty())) {
    const QDir folder(QFileInfo(autosavePath(model)).absolutePath());
    kept = folder.filePath(model + "-saved-" + backupStamp() + ".nst");
    // State saving replaces its destination. Reserve a new name before using it.
    QFile backup(kept);
    const bool created = QDir().mkpath(folder.path()) && backup.open(QIODevice::WriteOnly | QIODevice::NewOnly);
    if (created) { backup.close(); made = fileRecord(kept); }
    if (!created || !npq_state_save(face_->app(), kept.toUtf8().constData())) {
      if (created) removeMade(kept, made);
      error(tr("DM41 import"), tr("Cannot keep the state of the HP-%1. Check the free space.").arg(model.toUpper()));
      return false;
    }
    made = fileRecord(kept);
  }
  if (!face_->app() || !npq_hp41_import_dump(face_->app(), path.toUtf8().constData())) {
    removeMade(kept, made);
    error(tr("DM41 import"), tr("Cannot import dump. Select the matching HP-41 memory configuration and a valid DM41 file."));
    return false;
  }
  if (!kept.isEmpty()) pruneReplaced(model, path, made);
  lineEnds();
  calculatorReplaced();
  notice(tr("DM41 import"), tr("Dump imported. Press ON to resume the calculator. Modules are configured separately."));
  return true;
}

void MainWindow::exportDump() {
  if (!face_->app()) return;
  QString path = QFileDialog::getSaveFileName(this, tr("Export HP-41 DM41 Dump"), QString(), tr("DM41 dump (*.d41)"));
  if (path.isEmpty()) return;
  if (!path.endsWith(".d41", Qt::CaseInsensitive)) {
    path += ".d41";
    if (!mayReplace(path)) return;
  }
  exportDumpFile(path);
}

bool MainWindow::exportDumpFile(const QString &path) {
  if (!face_->app() || !npq_hp41_export_dump(face_->app(), path.toUtf8().constData())) {
    error(tr("DM41 export"), tr("Cannot export this calculator as a DM41 dump."));
    return false;
  }
  return true;
}

void MainWindow::applyTitle() {
  // The calculator's full name first, then the program's, as the Windows title reads: "HP-15C - Nonpareil+".
  QString title = "Nonpareil+";
  if (face_->app()) {
    char name[256];
    if (npq_model_title(face_->app(), name, sizeof name)) title = QString::fromUtf8(name) + " - Nonpareil+";
  }
  setWindowTitle(title);
}

// The open calculator's own Auto Save or exit file when path is that file, which its next save replaces; empty for a file of the user's.
QString MainWindow::ownStateFile(const QString &path) const {
  if (!face_->app()) return QString();
  const QString model = QString::fromUtf8(npq_loaded_model(face_->app()));
  QStringList owned = {autosavePath(model), savedStatePath(model)};
  if (companion_) owned << companionPath(model);   // where a second window saves
  for (const QString &own : std::as_const(owned))
    if (QFileInfo::exists(own) && QFileInfo(own) == QFileInfo(path)) return own;
  return QString();
}

bool MainWindow::openDocument(const QString &path) {
  QString problem;
  if (path.endsWith(".lod", Qt::CaseInsensitive)) return openLod(path);   // a V41 configuration: its HP-41 opens with it, as on Windows
  if (path.endsWith(".nst", Qt::CaseInsensitive)) {
    if (!changesMayGo(false, ownStateFile(path).isEmpty())) return false;   // Auto Save must not replace the file being opened
    const QScopedValueRollback<bool> settled(changesSettled_, true);
    QString kept;   // of the calculator in front, when the state is for it: the next save replaces its files
    char stateKml[4096] = "", stateModel[64] = "";
    const QString front = face_->app() ? QString::fromUtf8(npq_loaded_model(face_->app())) : QString();
    const bool others = npq_state_calculator(path.toUtf8().constData(), stateKml, sizeof stateKml) &&
                        npq_kml_model(stateKml, stateModel, sizeof stateModel) && front != stateModel;
    if (face_->app() && !others && !keepReplaced(front, path, &kept)) {
      error(tr("Open State"), tr("Cannot keep the state of the HP-%1. Check the free space.").arg(front.toUpper()));
      return false;
    }
    const QString made = fileRecord(kept), own = ownStateFile(path);
    const QByteArray content = own.isEmpty() ? QByteArray() : bytes(own);
    if (face_->app() && npq_state_restore(face_->app(), path.toUtf8().constData())) {
      if (!kept.isEmpty()) pruneReplaced(front, path, made);
      calculatorReplaced();
      tellLeftOut(tr("Open State"));
      if (const QString copy = lastCopy(front); !copy.isEmpty()) stateStored(bytes(copy));
      if (own.isEmpty()) lineEnds();
      else savesOpened(own, content);
      remember(path);
      return true;
    }
    removeMade(kept, made);
    // A state is its calculator's: with no calculator open (a state file opened from a file manager or the command line), or
    // another model's, the calculator the state was made on opens for it.
    const QString why = face_->app() ? QString::fromUtf8(npq_state_notice()) : QString();
    char kml[4096] = "", model[64] = "";
    scanCatalog();
    if (!npq_state_calculator(path.toUtf8().constData(), kml, sizeof kml) || !npq_kml_model(kml, model, sizeof model) ||
        (face_->app() && !qstrcmp(model, npq_loaded_model(face_->app())))) {
      if (!own.isEmpty()) { setStateAside(tr("Open State"), own, why, false); return false; }
      error(tr("Open State"), face_->app() ? tr("Cannot open that state file: %1").arg(why)
                                           : tr("Cannot open that state file: its calculator is not among the installed ones."));
      return false;
    }
    if (face_->app() && option(NPQ_OPT_AUTOSAVE)) autosaveNow();   // before another calculator replaces this one
    QTemporaryFile copy;   // that Auto Save may be the very file being opened
    if (!copy.open() || !QFile::copy(path, copy.fileName() + ".nst")) { error(tr("Open State"), tr("Cannot read the saved state.")); return false; }
    QString replaced;
    if (!keepReplaced(model, path, &replaced)) {
      QFile::remove(copy.fileName() + ".nst");
      error(tr("Open State"), tr("Cannot keep the state of the HP-%1. Check the free space.").arg(QString(model).toUpper()));
      return false;
    }
    const QString replacedMade = fileRecord(replaced);
    char variant[4096];
    const QString folder = settings().value(QString("variant/") + model).toString();
    const QString face = !folder.isEmpty() && npq_variant_path(model, folder.toUtf8().constData(), variant, sizeof variant) ? QString::fromUtf8(variant)
                                                                                                                        : QString::fromUtf8(kml);
    restoringTools_ = true;
    const bool shown = openFresh(face);
    restoringTools_ = false;
    if (shown && !replaced.isEmpty()) stateStored(bytes(replaced));
    bool restored = shown;
    if (restored && !(restored = npq_state_restore_copy(face_->app(), (copy.fileName() + ".nst").toUtf8().constData(), path.toUtf8().constData()))) {
      calculatorReplaced();
      const QString reason = QString::fromUtf8(npq_state_notice()), own = ownStateFile(path);
      if (!own.isEmpty()) setStateAside(tr("Open State"), own, reason);
      else error(tr("Open State"), tr("Cannot open that state file: %1").arg(reason));
    } else if (restored) {
      savesOpened(path, bytes(copy.fileName() + ".nst"));
      calculatorReplaced();
      tellLeftOut(tr("Open State"));
    }
    QFile::remove(copy.fileName() + ".nst");
    if (restored) remember(path);
    // Not restored, a new calculator is on screen, and its next save replaces what the copy holds: the copy stays then too.
    if (shown) pruneReplaced(model, path, replacedMade);
    else removeMade(replaced, replacedMade);
    return restored;
  }
  // Closing decisions depend on the modules in the saved state.
  restoringTools_ = option(NPQ_OPT_EXIT_SAVE);
  const bool opened = face_->open(path, &problem);
  restoringTools_ = false;
  if (!opened) {
    if (!problem.isEmpty()) error(tr("Open Calculator"), tr("Cannot open %1.\n\n%2").arg(path, problem));
    return false;
  }
  return afterOpen(path, path, true);
}

// The copy of what a calculator held that was made last (pruneReplaced has the list), empty when there is none.
QString MainWindow::lastCopy(const QString &model) const {
  const QDir folder = QFileInfo(autosavePath(model)).dir();
  const QStringList made = QString::fromUtf8(bytes(folder.filePath(model + "-saved.list"))).split('\n', Qt::SkipEmptyParts);
  const QString name = made.value(made.size() - 1).section(' ', 0, 0);
  return name.isEmpty() || name.contains('/') ? QString() : folder.filePath(name);
}

// What a calculator held before a state file opens it: a copy beside its Auto Save, the newest five of each calculator. *copy is
// empty when it held nothing, or when the file being opened is that state itself.
bool MainWindow::keepReplaced(const QString &model, const QString &opening, QString *copy) const {
  copy->clear();
  // While another window keeps this model, a window's own file is the companion's, and only that one is replaced.
  const bool front = face_->app() && model == QString::fromUtf8(npq_loaded_model(face_->app()));   // then this window knows it
  npq_claim *keeper = front ? nullptr : npq_claim_keeper(model.toUtf8().constData());
  const bool shared = front ? companion_ : !keeper;
  npq_claim_release(keeper);
  const QString held = !shared ? latestState(model) : QFileInfo::exists(companionPath(model)) ? companionPath(model) : QString();
  if (held.isEmpty() || QFileInfo(held) == QFileInfo(opening)) return true;
  const QDir folder(QFileInfo(autosavePath(model)).absolutePath());
  if (front) {   // one state file after another: the same contents are kept once
    const QString last = lastCopy(model);
    const QByteArray now = bytes(held);
    if (!last.isEmpty() && !now.isEmpty() && bytes(last) == now) return true;
  }
  const QString path = folder.filePath(model + "-saved-" + backupStamp() + ".nst");
  if (!QDir().mkpath(folder.path()) || !QFile::copy(held, path)) return false;
  *copy = path;
  return true;
}

// The copies this program made, the oldest first, are in MODEL-saved.list beside them: name, size, time in milliseconds and SHA-256
// of the content, as each was when it was written. The newest five stay. Only a file in the list is ever deleted, and only while it
// is as it was written: files of the user, those of version 1.0 and all of them when the list cannot be read or written stay.
// The file just opened may be one of them: it is not counted, and stays.
void MainWindow::pruneReplaced(const QString &model, const QString &opened, const QString &made) const {
  const QDir folder(QFileInfo(autosavePath(model)).absolutePath());
  const QRegularExpression ours("^" + QRegularExpression::escape(model) + "-saved-[0-9]+-[0-9]+\\.nst$");
  const auto record = [&](const QString &name) { return fileRecord(folder.filePath(name)); };
  QStringList lines;
  QFile list(folder.filePath(model + "-saved.list"));
  if (list.exists()) {
    if (!list.open(QIODevice::ReadOnly)) return;
    const QString text = QString::fromUtf8(list.readAll());
    if (list.error() != QFileDevice::NoError) return;
    list.close();
    static const QRegularExpression form("^\\S+ [0-9]+ -?[0-9]+ [0-9a-f]{64}$");
    lines = text.split('\n', Qt::SkipEmptyParts);
    for (const QString &line : std::as_const(lines))
      if (!form.match(line).hasMatch() || !ours.match(line.section(' ', 0, 0)).hasMatch()) { lines.clear(); break; }   // damaged: a new one
  }
  lines.removeDuplicates();
  lines.removeIf([&](const QString &line) { return record(line.section(' ', 0, 0)) != line; });
  // made: the copy of this action, as it was right after it was made. Another file can have got its name since.
  if (const QString name = made.section(' ', 0, 0); ours.match(name).hasMatch() && record(name) == made) { lines.removeAll(made); lines << made; }
  QStringList gone;
  int count = 0;
  for (qsizetype i = lines.size(); i-- > 0;) {
    const QString name = lines[i].section(' ', 0, 0);
    if (QFileInfo(folder.filePath(name)) == QFileInfo(opened) || ++count <= 5) continue;
    gone << lines.takeAt(i);
  }
  QSaveFile file(folder.filePath(model + "-saved.list"));   // before anything is deleted
  const QByteArray text = lines.isEmpty() ? QByteArray() : (lines.join('\n') + "\n").toUtf8();
  if (!file.open(QIODevice::WriteOnly) || file.write(text) != text.size() || !file.commit()) return;
  for (const QString &line : std::as_const(gone)) {
    const QString name = line.section(' ', 0, 0);
    if (record(name) == line) QFile::remove(folder.filePath(name));
  }
}

// The size a calculator was last left at, or the default size; never one that does not fit this screen. A face that was swapped
// (another variant) comes back at 1x from the face widget, so it is set here too, not only when a calculator is opened.
void MainWindow::applySavedZoom() {
  pendingZoom_ = false;
  if (!face_->app()) return;
  const QString key = QString("zoom/%1").arg(QString::fromUtf8(npq_model(face_->app())));
  face_->setZoom(1.0);
  double zoom = settings().contains(key) ? settings().value(key).toDouble() : 0;
  const ZoomGeometry g = zoomGeometry();
  const double most = np_zoom_largest(g.oneW, g.oneH, g.frameW, g.frameH, g.workW, g.workH);
  zoom = zoom >= 0.1 ? std::min(zoom, std::max(most, 0.5)) : defaultZoom();
  face_->setZoom(zoom);
}

// What follows a calculator being shown: its orientation, speed, saved state, zoom and the recent list.
bool MainWindow::afterOpen(const QString &skin, const QString &remembered, bool restoreSaved) {
  const QString path = remembered;
  currentKml_ = skin;
  applyOrientation();
  applyViewChoices();
  const QString id = QString::fromUtf8(npq_loaded_model(face_->app()));
  autosaveFailed_ = false;
  line_.clear();
  stored_.clear();
  resumed_ = false;
  resumePaper();
  if (paper_ && paper_->isVisible()) paper_->refresh();
  settings().setValue("last", skin);
  const double speed = settings().value(QString("speed/%1").arg(QString::fromUtf8(npq_model(face_->app()))),
                                        npq_speed_value(npq_speed_default())).toDouble();
  npq_set_speed(face_->app(), speed);
  if (restoreSaved && option(NPQ_OPT_EXIT_SAVE)) {
    // With Auto Save Files on as well, the newer of the two: after a crash or a power cut that is the recovery autosave, and the
    // next periodic save would replace it. A Factory Reset after the exit save counts in either case.
    const QString model = QString::fromUtf8(npq_loaded_model(face_->app()));
    const QString saved = latestState(model, nullptr, nullptr, option(NPQ_OPT_AUTOSAVE));
    if (!saved.isEmpty() && QFileInfo::exists(saved)) {
      const QByteArray content = bytes(saved);
      if (npq_state_restore(face_->app(), saved.toUtf8().constData())) {
        savesOpened(saved, content);
        calculatorReplaced();
        tellLeftOut(tr("Restore state"));
      }
      else {
        calculatorReplaced();
        setStateAside(tr("Restore state"), saved, QString::fromUtf8(npq_state_notice()));
      }
    } else calculatorReplaced();
  }
  applySavedZoom();
  npq_set_paper_blue(face_->app(), bluePrint());
  npq_paper_font_use(face_->app(), paperFontDrawn(face_->app()) ? paperFontBand : nullptr);
  if (npq_has_capability(face_->app(), NPQ_CAP_HP75_LARGE_SCREEN)) {   // the Large Screen choices are kept for every HP-75
    const QStringList size = settings().value("display/hp75Size").toString().split('x');
    if (size.size() == 2) npq_hp75_set_size(face_->app(), size[0].toInt(), size[1].toInt());
    if (settings().contains("display/hp75Hints")) npq_hp75_set_key_hints(face_->app(), settings().value("display/hp75Hints").toBool());
  }
  // adjustSize() clears the maximized state and can replace the saved normal size.
  if (!isMaximized() && !isFullScreen()) sizeToFace(true);
  remember(path);
  refreshModelMenus();
  return true;
}

bool MainWindow::openLastOrDefault() {
  const QString last = movedFace(settings().value("last").toString());
  if (!last.isEmpty() && QFileInfo::exists(last) && openDocument(last)) return true;
  QString first;
  for (size_t i = 0, n = scanCatalog(); i < n; i++) {
    const npq_known *k = npq_catalog_item(i);
    if (first.isEmpty()) first = QString::fromUtf8(k->path);
    if (QString::fromUtf8(k->id) == "15c") return openDocument(QString::fromUtf8(k->path));
  }
  return !first.isEmpty() && openDocument(first);
}

bool MainWindow::openFresh(const QString &path) {
  QString problem;
  if (!face_->open(path, &problem)) {
    if (!problem.isEmpty()) error(tr("Open Calculator"), tr("Cannot open %1.\n\n%2").arg(path, problem));
    return false;
  }
  return afterOpen(path, path, false);
}

// Choosing a calculator from the list opens its remembered variant, if the model has one.
void MainWindow::chooseCalculator(const QString &kml) {
  QString target = kml, model;
  for (size_t i = 0, n = scanCatalog(); i < n; i++) {
    const npq_known *k = npq_catalog_item(i);
    if (!npq_same_path(k->path, kml.toUtf8().constData())) continue;
    model = QString::fromUtf8(k->id);
    char variant[4096];
    const QString folder = variantFolder(model);
    if (!folder.isEmpty() && npq_variant_path(k->id, folder.toUtf8().constData(), variant, sizeof variant)) target = QString::fromUtf8(variant);
    break;
  }
  openOrResume(target, model);
}

// Choose Calculator and Recent Calculators: when the model has a saved state, what Settings > Choose Calculator, Recent Calculators
// says: ask, always resume the newest state, or always start a new calculator (as Windows does).
void MainWindow::openOrResume(const QString &target, const QString &model) {
  if (face_->app() && option(NPQ_OPT_AUTOSAVE)) autosaveNow();   // before another calculator replaces this one
  bool autosaved = false;
  QDateTime when;
  const QString state = model.isEmpty() ? QString() : latestState(model, &autosaved, &when);
  if (state.isEmpty()) { openDocument(target); return; }
  bool resume = option(NPQ_OPT_KNOWN_RESUME);
  if (!option(NPQ_OPT_KNOWN_FRESH) && !resume) {
    QMessageBox box(QMessageBox::Question, tr("Choose Calculator"),
                    tr("Resume %1 from its latest saved state?\n\n%2, saved %3\n\nYes: resume it.  No: start a new calculator.\n"
                       "(Settings > Choose Calculator can make this automatic.)")
                        .arg(model, autosaved ? tr("Recovery autosave") : tr("Your saved state"), QLocale().toString(when, QLocale::ShortFormat)),
                    QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel, this);
    box.setObjectName("resumeAsk");
    const int answer = box.exec();
    if (answer == QMessageBox::Cancel) return;
    resume = answer == QMessageBox::Yes;
  }
  if (option(NPQ_OPT_KNOWN_FRESH)) resume = false;
  // The chosen file is copied first: the outgoing calculator's own Auto Save may be the file about to be resumed.
  QTemporaryFile copy;
  const bool unread = resume && !(copy.open() && QFile::copy(state, copy.fileName() + ".nst"));
  if (unread) resume = false;
  restoringTools_ = resume;
  const bool opened = openFresh(target);
  restoringTools_ = false;
  if (!opened) { if (resume) QFile::remove(copy.fileName() + ".nst"); return; }
  if (unread) setStateAside(tr("Choose Calculator"), state, tr("It cannot be read."));
  if (resume) {
    const bool restored = npq_state_restore_copy(face_->app(), (copy.fileName() + ".nst").toUtf8().constData(), state.toUtf8().constData());
    calculatorReplaced();
    if (!restored) setStateAside(tr("Choose Calculator"), state, QString::fromUtf8(npq_state_notice()));
    else { savesOpened(state, bytes(copy.fileName() + ".nst")); tellLeftOut(tr("Choose Calculator")); }
    QFile::remove(copy.fileName() + ".nst");
  }
}

void MainWindow::openCalculatorDialog() {
  const QString path = QFileDialog::getOpenFileName(this, tr("Open Calculator"), facesRoot_,
                                                    tr("Calculator, state or V41 configuration (*.kml *.nst *.lod);;All files (*)"));
  if (!path.isEmpty()) openDocument(path);
}

bool MainWindow::saveStateAs(const QString &offered) {
  npq_app *const a = face_->app();
  if (!a) return false;
  QString path = QFileDialog::getSaveFileName(this, tr("Save State As"), offered, tr("Nonpareil state (*.nst)"));
  if (path.isEmpty() || face_->app() != a || ended_) return false;
  if (!path.endsWith(".nst", Qt::CaseInsensitive)) {
    path += ".nst";
    if (!mayReplace(path)) return false;
  }
  if (!npq_state_save(a, path.toUtf8().constData())) {
    error(tr("Save State"), tr("Cannot save the state. Check the path and the free space. The previous state file is kept."));
    return false;
  }
  npq_set_saved(a);
  if (!offered.isEmpty()) remember(path);   // saved while closing: the next start has it in Recent Calculators
  return true;
}

void MainWindow::openState() {
  if (!face_->app()) return;
  // The first time it starts at what was put aside for this calculator, later where the dialog was left.
  const QString path = QFileDialog::getOpenFileName(this, tr("Open State"), stateAsked_ ? QString() : newestKept(), tr("Nonpareil state (*.nst)"));
  stateAsked_ = true;
  if (!path.isEmpty()) openDocument(path);
}

void MainWindow::resetCalculator() {
  if (!face_->app()) return;
  if (QMessageBox::question(this, "Nonpareil+", tr("Reset the calculator?")) == QMessageBox::Yes)
    npq_reset(face_->app());
}

void MainWindow::togglePause() {
  if (!face_->app()) return;
  const bool paused = npq_pause(face_->app());
  if (pause_) pause_->setChecked(paused);
}

void MainWindow::copyDisplayText() {
  if (face_->app()) QGuiApplication::clipboard()->setText(QString::fromUtf8(npq_display_text(face_->app())).trimmed());
}

void MainWindow::copyDisplayValue() {
  if (!face_->app()) return;
  // The display as a value, as Windows copies it; a display that holds none (blank, or a model whose display is not decoded) gives
  // its visible text, as Ctrl+C does there, so the shortcut never stops for a message.
  char value[128];
  if (npq_display_value(face_->app(), value, sizeof value) > 0) QGuiApplication::clipboard()->setText(QString::fromUtf8(value));
  else copyDisplayText();
}

void MainWindow::copyDisplayImage() {
  if (face_->app()) QGuiApplication::clipboard()->setImage(face_->image());
}

void MainWindow::setSpeed(int index) {
  if (!face_->app()) return;
  const double value = npq_speed_value(index);
  npq_set_speed(face_->app(), value);
  settings().setValue(QString("speed/%1").arg(QString::fromUtf8(npq_model(face_->app()))), value);
}

// adjustSize() makes no window larger than two thirds of the screen. The zoom is already one that fits the screen
// (applySavedZoom, the Zoom menu), and a face cut off that way was then drawn smaller to keep its proportions.
void MainWindow::sizeToFace(bool reopening) {
  ensurePolished();
  layout()->activate();
  QSize target = sizeHint();
  if (reopening && face_->adaptive() && !keepProportions()) {
    const QSize saved = settings().value("freeSize/" + QString::fromUtf8(npq_model(face_->app()))).toSize();
    const ZoomGeometry g = zoomGeometry();
    if (!saved.isEmpty() && saved.width() <= g.workW - g.frameW && saved.height() <= g.workH - g.frameH)
      target += saved - face_->sizeHint();
  }
  resize(target);   // in one step: the proportions would be kept from a step between
}

// A window manager can send many intermediate sizes. Use the final face, after
// the correction for proportions, and leave the normal zoom alone on maximize.
void MainWindow::rememberSize() {
  if (!face_->app() || face_->size().isEmpty()) return;
  const QSizeF one = face_->oneX();
  const double scale = std::max(face_->width(), face_->height()) / std::max(one.width(), one.height());
  if (!np_zoom_storable(scale)) return;
  const QString model = QString::fromUtf8(npq_model(face_->app()));
  face_->setZoom(scale);
  settings().setValue("zoom/" + model, scale);
  if (face_->adaptive() && !keepProportions()) settings().setValue("freeSize/" + model, face_->size());
  else settings().remove("freeSize/" + model);
}

void MainWindow::zoomTo(double zoom) {
  if (!face_->app()) return;
  pendingZoom_ = false;
  settings().remove("freeSize/" + QString::fromUtf8(npq_model(face_->app())));
  face_->setZoom(zoom);
  refreshShape();
  settings().setValue(QString("zoom/%1").arg(QString::fromUtf8(npq_model(face_->app()))), zoom);
  sizeToFace();
}

double MainWindow::zoom() const { return face_->zoom(); }

MainWindow::ZoomGeometry MainWindow::zoomGeometry() const {
  ZoomGeometry g;
  const QSizeF one = face_->oneX();
  g.oneW = one.width();
  g.oneH = one.height();
  QSize frame;
  if (isVisible() && face_->width() > 0) frame = frameGeometry().size() - face_->size();   // the menu bar and what the window manager adds are in it
  else frame = QSize(0, (!menuBar()->isHidden() ? menuBar()->sizeHint().height() : 0) + 32);
  g.frameW = frame.width();
  g.frameH = frame.height();
  const QScreen *screen = this->screen() ? this->screen() : QGuiApplication::primaryScreen();
  const QRect work = screen ? screen->availableGeometry() : QRect(0, 0, 1024, 768);
  g.workW = work.width();
  g.workH = work.height();
  g.screenH = screen ? screen->geometry().height() : 768;
  return g;
}

double MainWindow::defaultZoom() const {
  if (!face_->app()) return 1.0;
  const ZoomGeometry g = zoomGeometry();
  return np_default_zoom(g.oneW, g.oneH, g.frameW, g.frameH, g.workW, g.workH, g.screenH);
}

// The sizes the Zoom menu offers: 0.5x, 0.75x, 1x, then every 0.5x up to the largest the screen holds and at least 3x (the Windows list),
// those whose window would not fit the screen grayed.
QStringList MainWindow::zoomSizeLabels(QList<bool> *enabled) {
  QStringList labels;
  if (enabled) enabled->clear();
  if (!face_->app()) return labels;
  const ZoomGeometry g = zoomGeometry();
  double steps[NP_ZOOM_STEPS_MAX];
  const int count = np_zoom_step_list(np_zoom_largest(g.oneW, g.oneH, g.frameW, g.frameH, g.workW, g.workH), steps);
  for (int i = 0; i < count; i++) {
    labels << QString("%1x").arg(steps[i]);
    if (enabled) *enabled << np_zoom_fits(steps[i], g.oneW, g.oneH, g.frameW, g.frameH, g.workW, g.workH);
  }
  return labels;
}

QStringList MainWindow::zoomMenuLabels(QList<bool> *enabled, int *checked) {
  QList<bool> fits;
  QStringList labels = zoomSizeLabels(&fits);
  if (checked) *checked = -1;
  if (!face_->app()) { if (enabled) *enabled = fits; return labels; }
  double steps[NP_ZOOM_STEPS_MAX];
  const ZoomGeometry g = zoomGeometry();
  const int count = np_zoom_step_list(np_zoom_largest(g.oneW, g.oneH, g.frameW, g.frameH, g.workW, g.workH), steps);
  int before = 0;
  const int shown = np_zoom_step_shown(steps, count, face_->zoom(), &before);
  if (shown >= 0) { if (checked) *checked = shown; }
  else {   // the size shown is between two steps: listed there, checked
    char label[16];
    np_zoom_label(label, sizeof label, face_->zoom());
    labels.insert(before, QString::fromUtf8(label));
    fits.insert(before, true);
    if (checked) *checked = before;
  }
  if (enabled) *enabled = fits;
  return labels;
}

void MainWindow::rebuildZoomSizes() {
  if (!zoomAnchor_ || !zoomMenu_) return;
  for (QAction *a : zoomSizeActions_) { zoomMenu_->removeAction(a); delete a; }
  zoomSizeActions_.clear();
  QList<bool> fits;
  int checked = -1;
  const QStringList labels = zoomMenuLabels(&fits, &checked);
  for (int i = 0; i < labels.size(); i++) {
    const double zoom = labels[i].chopped(1).toDouble();
    QAction *a = new QAction(labels[i], zoomMenu_);
    a->setCheckable(true);
    a->setChecked(i == checked);
    a->setEnabled(face_->app() && fits[i]);
    connect(a, &QAction::triggered, this, [this, i, checked, zoom] { zoomTo(i == checked ? face_->zoom() : zoom); });
    zoomMenu_->insertAction(zoomAnchor_, a);
    zoomSizeActions_ << a;
  }
}

void MainWindow::zoomBy(int steps) {
  if (!face_->app()) return;
  const ZoomGeometry g = zoomGeometry();
  double list[NP_ZOOM_STEPS_MAX];
  const int count = np_zoom_step_list(np_zoom_largest(g.oneW, g.oneH, g.frameW, g.frameH, g.workW, g.workH), list);
  bool fits[NP_ZOOM_STEPS_MAX];
  for (int i = 0; i < count; i++) fits[i] = np_zoom_fits(list[i], g.oneW, g.oneH, g.frameW, g.frameH, g.workW, g.workH);
  const int at = steps > 0 ? np_zoom_step_in(list, count, face_->zoom()) : np_zoom_step_out_fitting(list, fits, count, face_->zoom());
  if (at >= 0 && fits[at]) zoomTo(list[at]);
}

// What Settings keeps for the core: the keyboard map, the disassembler's mnemonics, the clock and the paper's ink. The first three are
// process-wide, so they are applied once at start; the ink goes to each calculator that opens.
void MainWindow::applyCoreSettings() {
  npq_set_keymap_scheme(face_->app(), settings().value("settings/alphaKeys", false).toBool());
  npq_dialect_set(settings().value("settings/dialect", 0).toInt());
  npq_set_host_clock(settings().value("settings/hostClock", true).toBool());
  npq_set_paper_blue(face_->app(), bluePrint());
}
void MainWindow::setKeyboardAlphabetic(bool on) {
  settings().setValue("settings/alphaKeys", on);
  npq_set_keymap_scheme(face_->app(), on);
  face_->refresh();
}
void MainWindow::setDialect(int dialect) {
  settings().setValue("settings/dialect", dialect);
  npq_dialect_set(dialect);
}
void MainWindow::setHostClock(bool on) {
  settings().setValue("settings/hostClock", on);
  npq_set_host_clock(on);
}
void MainWindow::setBluePrint(bool on) {
  settings().setValue("settings/bluePrint", on);
  npq_set_paper_blue(face_->app(), on);
  face_->refresh();
  if (paper_) paper_->viewport()->update();
}
bool MainWindow::paperFont() { return settings().value("settings/paperFont", true).toBool(); }
bool MainWindow::paperFont41() { return settings().value("settings/paperFont41", false).toBool(); }
bool MainWindow::paperFontDrawn(const npq_app *a) { return npq_paper_font_draw(a, paperFont(), paperFont41()) && paperFontAvailable(); }
void MainWindow::applyPaperStyle() {
  npq_app *a = face_->app();
  if (!a) return;
  npq_paper_font_use(a, paperFontDrawn(a) ? paperFontBand : nullptr);   // the paper on the face
  face_->refresh();
  if (paper_) paper_->viewport()->update();                                // and the Printer Paper window
}
void MainWindow::setPaperFont(bool font, bool font41) {
  settings().setValue("settings/paperFont", font);
  settings().setValue("settings/paperFont41", font41);
  applyPaperStyle();
}
bool MainWindow::bluePrint() { return settings().value("settings/bluePrint", false).toBool(); }

void MainWindow::showSettings() {
  QDialog dialog(this);
  dialog.setWindowTitle(tr("Settings"));
  auto *layout = new QVBoxLayout(&dialog);
  QList<QPair<unsigned, QCheckBox *>> boxes;
  for (unsigned bit : {unsigned(NPQ_OPT_TOP), unsigned(NPQ_OPT_SINGLE), unsigned(NPQ_OPT_SINGLE_MODEL), unsigned(NPQ_OPT_AUTOSAVE), unsigned(NPQ_OPT_EXIT_SAVE), unsigned(NPQ_OPT_TITLE), unsigned(NPQ_OPT_MENU)}) {
    const char *label = nullptr;
    if (!npq_option_label(bit, &label)) continue;
    auto *box = new QCheckBox(QString::fromUtf8(label));
    box->setChecked(option(bit));
    layout->addWidget(box);
    boxes << qMakePair(bit, box);
  }
  // As on Windows: offered while the open calculator has a beeper.
  auto *sound = new QCheckBox(tr("Allow Beep"));
  sound->setChecked(settings().value("sound", true).toBool());
  layout->addWidget(sound);
  sound->setVisible(npq_beep_supported(face_->app()));
  auto *clock = new QCheckBox(tr("Clock from the computer"));   // the HP-41's and HP-75's clocks
  clock->setChecked(npq_host_clock());
  layout->addWidget(clock);
  auto *blue = new QCheckBox(tr("Blue print color"));
  blue->setChecked(bluePrint());
  layout->addWidget(blue);
  // As on Windows: offered while a printing calculator is open, or none is.
  blue->setVisible(!face_->app() || npq_has_capability(face_->app(), NPQ_CAP_PRINTER));
  // The paper style is offered while the open calculator has a printer the font can draw (or none is open: the choices are kept).
  QComboBox *paper = nullptr;
  if (!face_->app() || npq_paper_font_applies(face_->app())) {
    paper = new QComboBox;
    paper->addItems({tr("Dot matrix (ROM patterns)"), tr("HP printer font (smooth)")});
    const bool own = face_->app() && npq_paper_font_optional(face_->app());   // the 82143A's own choice
    paper->setCurrentIndex((own ? paperFont41() : paperFont()) ? 1 : 0);
    auto *paperRow = new QHBoxLayout;
    paperRow->addWidget(new QLabel(tr("Printer paper:")));
    paperRow->addWidget(paper, 1);
    layout->addLayout(paperRow);
  }
  auto *scale = new QComboBox;   // Settings > Smooth scaling
  scale->addItems({tr("Lanczos"), tr("Halftone"), tr("Nearest neighbor")});
  scale->setCurrentIndex(scaling());
  auto *scaleRow = new QHBoxLayout;
  scaleRow->addWidget(new QLabel(tr("Smooth scaling:")));
  scaleRow->addWidget(scale, 1);
  layout->addLayout(scaleRow);
  auto *known = new QComboBox;   // Settings > Choose Calculator, Recent Calculators
  known->addItems({tr("Ask whether to resume the model's latest saved state"), tr("Always resume the model's latest saved state"), tr("Always start a new calculator")});
  known->setCurrentIndex(option(NPQ_OPT_KNOWN_FRESH) ? 2 : option(NPQ_OPT_KNOWN_RESUME) ? 1 : 0);
  auto *knownRow = new QHBoxLayout;
  knownRow->addWidget(new QLabel(tr("Choose Calculator, Recent Calculators:")));
  knownRow->addWidget(known, 1);
  layout->addLayout(knownRow);
  auto *keys = new QComboBox;   // the PC keyboard's map
  keys->addItems({tr("Semantic"), tr("Alphabetic")});
  keys->setCurrentIndex(npq_keymap_alphabetic() ? 1 : 0);
  auto *keyRow = new QHBoxLayout;
  keyRow->addWidget(new QLabel(tr("Keyboard:")));
  keyRow->addWidget(keys, 1);
  layout->addLayout(keyRow);
  auto *dialects = new QGroupBox(tr("Disassembler"));
  auto *dialectLayout = new QVBoxLayout(dialects);
  QList<QRadioButton *> dialectButtons;
  for (int i = 0; i < npq_dialect_count(); i++) {
    auto *radio = new QRadioButton(QString::fromUtf8(npq_dialect_description(i)));
    radio->setEnabled(npq_dialect_supported(face_->app(), i));   // a dialect without tables for this architecture would fall back
    radio->setChecked(npq_dialect_get() == i);
    dialectLayout->addWidget(radio);
    dialectButtons << radio;
  }
  dialectLayout->addWidget(new QLabel(tr("Unavailable dialects use Nonpareil for this architecture.")));
  layout->addWidget(dialects);
  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  layout->addWidget(buttons);
  if (dialog.exec() != QDialog::Accepted) return;
  for (const auto &box : boxes) setOption(box.first, box.second->isChecked());
  settings().setValue("sound", sound->isChecked());
  applySound();
  setHostClock(clock->isChecked());
  setBluePrint(blue->isChecked());
  setKeyboardAlphabetic(keys->currentIndex() == 1);
  setScaling(scale->currentIndex());
  setOption(NPQ_OPT_KNOWN_RESUME, known->currentIndex() == 1);
  setOption(NPQ_OPT_KNOWN_FRESH, known->currentIndex() == 2);
  if (paper) {   // the row edits the open printer's own choice and carries the other over
    const bool font = paper->currentIndex() == 1, own = face_->app() && npq_paper_font_optional(face_->app());
    setPaperFont(own ? paperFont() : font, own ? font : paperFont41());
  }
  for (int i = 0; i < dialectButtons.size(); i++)
    if (dialectButtons[i]->isChecked()) setDialect(i);
}

QString MainWindow::aboutText() const {
  char text[4096];
  npq_about_windows(text, sizeof text);   // the Windows About's text, with its credits
  // The Windows About, whose front end line names Win32; this program's is the Qt one.
  QString out = QString::fromUtf8(text).replace("Native Win32 frontend", "Qt front end");
  if (debugPacs_) {
    char pacs[8192];
    npq_debug_pacs(facesRoot_.toUtf8().constData(), pacs, sizeof pacs);
    out += QString::fromUtf8(pacs);
  }
  return out;
}

void MainWindow::showAbout() {
  QMessageBox::about(this, tr("About Nonpareil+"), aboutText());
}

void MainWindow::showKeyboardHelp() {
  if (!face_->app()) return;
  QByteArray buffer(65536, '\0');
  npq_keyboard_help(face_->app(), buffer.data(), size_t(buffer.size()));
  QDialog dialog(this);
  dialog.setWindowTitle(tr("Keyboard"));
  auto *layout = new QVBoxLayout(&dialog);
  auto *view = new QPlainTextEdit(QString::fromUtf8(buffer.constData()));
  view->setReadOnly(true);
  view->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  layout->addWidget(view);
  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
  connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  layout->addWidget(buttons);
  dialog.resize(560, 520);
  dialog.exec();
}

void MainWindow::toggleKeymapLabels(bool on) {
  if (!face_->app() || !npq_keymap_labels_available(face_->app())) return;
  npq_set_keymap_labels(face_->app(), on);
  const QString key = "keymapLabels/" + QString::fromUtf8(npq_model(face_->app()));
  if (on) settings().setValue(key, true); else settings().remove(key);
  face_->refresh();
}
}  // namespace npq
