// SPDX-License-Identifier: GPL-2.0-or-later
// The Nonpareil+ window for Linux: the face and the menu bar of the Windows front end.
#pragma once
#include <QMap>
#include <QSet>
#include <QMainWindow>
#include <QActionGroup>
#include <functional>
#include <QString>
#include <QStringList>
#include <QHash>
#include <QIcon>
#include <QDateTime>
#include <QTimer>
#include <QElapsedTimer>
#include "qt_bridge.h"
#include "paper_window.h"
#include "modules_window.h"
#include "card_library_window.h"
#include "program_library_window.h"
#include "debugger_window.h"
#include "hp75_windows.h"
#include "link_window.h"
#include "memory_windows.h"

class QAction;
class QActionGroup;
class QMenu;

namespace npq {
class BackLabelWindow;
class FaceWidget;
class ProgramMemoryWindow;
class StackWindow;

class MainWindow : public QMainWindow {
  Q_OBJECT
public:
  explicit MainWindow(const QString &facesRoot, QWidget *parent = nullptr);
  ~MainWindow() override;
  // Open a calculator from a KML or a saved state (.nst); false (and a message) when it cannot.
  bool openDocument(const QString &path);
  bool afterOpen(const QString &skin, const QString &remembered, bool restoreSaved);
  bool openFresh(const QString &path);              // a calculator with no saved state brought back   // what follows a calculator being shown
  // Open what the last session had, else the HP-15C (or the first calculator found); false when there is none.
  bool openLastOrDefault();
  FaceWidget *face() const { return face_; }
  ProgramMemoryWindow *programMemory() const { return programMemory_; }   // after it was opened (tests)
  void showProgramMemory();
  StackWindow *stackWindow() const { return stack_; }
  void setDebugPacs(bool on) { debugPacs_ = on; }   // --debug-pacs: About lists where the faceplate packs were found
  void startInDebugger();                          // --console: paused, with the Internal Debugger open
  // --mod and --program: plug modules, then load program files, after the calculator is open.
  bool loadStartup(const QStringList &mods, const QStringList &programs);
  QString modelId() const;            // the calculator that is open ("15c"), empty for none
  void bringForward();                // raise and focus this window, restoring it if it was minimized

  void showStack();
  // The HP-41's files, with the dialogs left out (the menu asks for the file; these do the work).
  bool startHp41Session(bool removeModules);
  bool openLod(const QString &document);
  bool exportLod(const QString &path);
  bool importDumpFile(const QString &path);
  bool exportDumpFile(const QString &path);
  // The magnetic card reader: each returns whether the core accepted it; the dialogs call these.
  bool cardInsert(const QString &path);
  bool cardInsertBlank();   // toggles: a card on the band is removed
  bool cardLabel(const QString &title, const QStringList &keys);
  bool cardSave(const QString &path);
  bool cardRecord();
  void showMemoryTool(int which);   // 0 ROM pages, 1 module information, 2 nut RAM, 3 memory editor
  QDialog *memoryTool(int which) const { return which >= 0 && which < 4 ? memoryTools_[which] : nullptr; }
  // Help > HP Documentation; View > HP-41 Display Font and HP-75 Large Screen.
  QMenu *docsMenu() const { return docsMenu_; }
  QMenu *hp41FontMenu() const { return hp41FontMenu_; }
  QMenu *hp75ScreenMenu() const { return hp75ScreenMenu_; }
  bool viewMenuHas(const QString &submenu) const;   // a View submenu with that title is shown
  QString lastDocument() const { return lastDocument_; }
  // HP-41 program cards: a .raw dump into program memory, and the only program out of it. Both return what to tell the user.
  QString readCard41(const QString &path, bool *ok = nullptr);
  QString writeCard41(const QString &path, bool *ok = nullptr);
  void showCardLibrary();
  void showProgramLibrary();
  void showLink(npq_link kind);
  void showHp75Modules();
  Hp75ModulesWindow *hp75Modules() const { return hp75Modules_; }
  Hp75HpilWindow *hp75Hpil() const { return hp75Hpil_; }
  void showHp75Hpil();
  void loadHp75Program();                       // asks for the file
  void loadHp75Program(const QString &path);    // a file dropped or chosen
  LinkWindow *link(npq_link kind) const { return links_[kind]; }
  void showDebugger(bool program);
  DebuggerWindow *debugger(bool program) const { return program ? programDebugger_ : internalDebugger_; }
  ProgramLibraryWindow *programLibrary() const { return programLibrary_; }
  CardLibraryWindow *cardLibrary() const { return cardLibrary_; }
  void showModules();
  void showWand();
  ModulesWindow *modulesWindow() const { return modules_; }
  // The printer's paper.
  void showPaper();
  void showBackLabel();                       // View > Back Label: opens it, or closes it when it is open
  BackLabelWindow *backLabelWindow() const { return backLabel_; }
  QMenu *overlayMenu() const { return overlayMenu_; }
  QString chooseOverlay(int index);           // View > Overlay's choice (-1 Default); "" on success, else why not
  // The window is cut to the face where the window system cannot show transparency (on by default on X11; NPQ_NO_SHAPE=1 turns it off).
  // Cut only where the face's own outline is the window: no title bar and no menu bar. With either shown the window is its whole rectangle.
  void setWindowShape(bool on);
  bool windowShaped() const { return shaped_; }
  bool shapeActive() const;                    // cut to the face right now
  void refreshShape();                         // read it again (or clear it): called on every change of calculator, look or frame
  QString overlayError() const { return overlayError_; }
  PaperWindow *paperWindow() const { return paper_; }
  bool paperCopyText();
  bool paperSaveText(const QString &path);
  bool paperExport(const QString &path);
  bool tearPaper(bool ask = true);
  void setPrinterMode(int mode);
  void paste();                                  // Edit > Paste as entry into X
  bool pasting() const { return paste_ != nullptr; }
  void factoryReset(bool ask = true);
  void chooseFirmware(const QString &name, bool ask = true);
  QString factoryResetFolder() const;
  void rotateOrientation() { rotate(); }
  void setOptionForTest(unsigned bit, bool on) { setOption(bit, on); }
  void chooseSkinForTest(const QString &kml) { chooseSkin(kml, false); }
  void toggleCompact();
  void toggleMagnify();
  QString paperPath(const QString &model) const;   // where a model's printed paper is kept between sessions
  bool keepPaper(bool tell = true);                 // write the open calculator's paper there now; tell: say so once when it cannot; false: it would be lost
  bool stateMayGo();                                // the same for the save of Auto Save On Exit
  bool stateAsking_ = false;
  bool paperMayGo();                                // before the calculator is closed or changed: asks when its paper cannot be written; false: stay
  bool changesMayGo(bool closing, bool autosave = true, bool *discarded = nullptr);   // before the window closes, or another calculator or state takes its place: asks when the calculator changed; false: stay
  void refreshModelMenus();   // every menu mark that belongs to the open calculator, read from it now
  QAction *compactAction() const { return compact_; }
  QMenu *variantMenuForTest() const { return variantMenu_; }
  QMenu *skinMenuForTest() const { return skinMenu_; }
  // A window the compositor sizes freely keeps the face's proportions by boxing it in a translucent window; on by default
  // under Wayland. Set before the window is shown.
  void setBoxedFace(bool on);
  // Whether the window's surface is translucent on this Qt platform: Wayland and X11 (a compositing window manager shows what is
  // behind a transparent margin or a see-through corner; one without shows black, as an opaque window would).
  static bool translucentPlatform(const QString &platform) { return platform.contains("wayland") || platform == "xcb"; }
  bool boxedFace() const { return boxed_; }                    // View > Compact (tests)   // View > Rotate Orientation (tests)
  QMenu *menu(const QString &title) const;       // a top-level menu by its title without &
  QAction *action(const QString &text) const;    // any menu item by its label without & (for tests)
  QString aboutText() const;                     // what Help > About shows
  QStringList contextMenuTitles() const;         // the menus a right-click on the face offers
  // The Settings dialog's choices that the core holds; each is kept and applied at once.
  void setKeyboardAlphabetic(bool on);
  void setDialect(int dialect);
  void setHostClock(bool on);
  void setBluePrint(bool on);
  static bool bluePrint();
  // Settings > Printer paper: the HP printer font (smooth) or the ROM's dot matrix. One choice for the built-in printers and one of its own
  // for the HP-41's 82143A, which draws the font only when asked.
  static bool paperFont();
  static bool paperFont41();
  static bool paperFontDrawn(const npq_app *a);   // what the open calculator's paper shows now
  void setPaperFont(bool font, bool font41);
  void applyPaperStyle();                      // the paper prints in blue ink
  bool rotateVisible() const { return rotate_ && rotate_->isVisible(); }   // Rotate Orientation is offered (the face can turn)
  void setCtrlForTest(int held) { ctrlOverride_ = held; }   // -1: ask the window system; 0/1: Ctrl is up/down (tests)
  bool shapeTurnsFace() const { return (isMaximized() || isFullScreen()) && !turnedInPlace_; }   // until Rotate Orientation turns it there
  bool proportionsHeld() const;   // Keep Proportions, with Ctrl switching it, as a resize uses it
  QString facesRoot() const { return facesRoot_; }
  void setSoundEnabled(bool allowed);   // process override, independent of Allow Beep
  bool option(unsigned bit) const;               // a Settings check box (NPQ_OPT_*)
  void setOption(unsigned bit, bool on);
  QString savedStatePath(const QString &model) const;   // where Auto Save On Exit keeps a model's state
  bool saveOnExit();   // false: it could not be written
  static QString saveName(const QString &path, const QString &chosenType);   // a save dialog's name, with the chosen type's extension when it has none; empty: not to be saved
  static bool mayReplace(const QString &path);   // asks when the file exists; false: keep it
  void sessionEnds();                          // keeps the same at the end of the session, and nothing is asked on the way out
  void endNow();                               // a signal ends the program: keeps the same and closes, also while a question is open
  void keepForExit(bool discarded = false);                          // all that closing the window keeps: the state (by the settings), the paper, the window's place
  // Settings > Auto Save Files: the open calculator's state is kept every 60 seconds and before another calculator replaces it.
  QString autosavePath(const QString &model) const;
  bool autosaveNow();
  void autosaveDue();
  void setAutosaveInterval(int ms) { autosaveTimer_.setInterval(ms); }
  // Choose Calculator: the newest saved state of a model (its Auto Save file or its exit state), by file time; empty when there is none.
  QString latestState(const QString &model, bool *autosaved = nullptr, QDateTime *when = nullptr, bool withAutosave = true) const;
  void setScaling(int mode);                      // Settings > Smooth scaling: 0 Lanczos, 1 Halftone, 2 Nearest neighbor
  int scaling() const;
  void chooseCalculator(const QString &kml);   // a model from the list: its variant, and its saved state by the Choose Calculator setting
  void openOrResume(const QString &target, const QString &model);
protected:
  void closeEvent(QCloseEvent *) override;
  void dragEnterEvent(QDragEnterEvent *) override;   // a file dropped on the HP-75 is loaded into it, as on Windows
  void dropEvent(QDropEvent *) override;
  void changeEvent(QEvent *) override;
  void paintEvent(QPaintEvent *) override;
  void showEvent(QShowEvent *) override;
  void resizeEvent(QResizeEvent *) override;
  void moveEvent(QMoveEvent *) override;
  bool nativeEvent(const QByteArray &type, void *message, qintptr *result) override;
private slots:
  void tick();
  void programReplaced();   // an open Program Memory window reads the program again
private:
  void buildMenus();
  void buildFileMenu();
  void buildEditMenu();
  void buildViewMenu();
  void buildToolsMenu();
  void buildPrinterTools();
  void buildDocsAndFonts();
  void openDocumentation(const QString &url);
  void setHp41Font(int font);
  void setHp75Font(int font);
  void setHp75Size(int cols, int rows);
  void setHp75Hints(bool on);
  void updateViewExtras();
  void buildCardTools();
  void cardChanged();
  void refreshMemoryTools(bool replaced);
  void buildHelpMenu();
  size_t scanCatalog();
  void refreshCatalog();
  void refreshRecent();
  QStringList recentPaths() const;
  QString movedFace(const QString &path) const;
  void openRecent(const QString &path);   // a Recent Calculators entry: opens it, or offers to drop an entry whose file is gone
  void refreshEnabled();
  void snapToProportions();   // the window takes the face's proportions once it stands still
  QSize proportionalSize(const QSize &now, const QSize &from) const;   // the size that has them, for a window resized from there; now: they are not kept
  void fitOnScreen();
  void checkRealSize();       // X11: the window ends a drag with the size that was asked for
  void showMenusAt(const QPoint &global);
  void openCalculatorDialog();
  bool saveStateAs(const QString &offered = QString());   // false: not saved
  void newHp41Session();
  void importV41();
  void exportV41();
  void importDump();
  void exportDump();
  void openState();
  void resetCalculator();
  void togglePause();
  void copyDisplayValue();
  void copyDisplayText();
  void copyDisplayImage();
  void pasteAsEntry();
  void setSpeed(int index);
public:
  void zoomBy(int steps);
  void zoomTo(double zoom);
  // The window at a zoom, for the size rules shared with Windows (aspect_sizing.h): the face at 1x, the frame around it and the screen.
  struct ZoomGeometry { double oneW, oneH; long frameW, frameH, workW, workH, screenH; };
  ZoomGeometry zoomGeometry() const;
  double defaultZoom() const;                  // View > Zoom > Default Size: the largest of at least 1x within half the screen's height
  // What the Zoom menu lists now: the steps and, between them, the size shown when it is none of them (a dragged window), as Windows lists it.
  // `checked` is the index of the entry that is the size shown.
  QStringList zoomMenuLabels(QList<bool> *enabled, int *checked);
  QStringList zoomSizeLabels(QList<bool> *enabled = nullptr);   // the sizes the Zoom menu offers now, grayed when the window would not fit
  double zoom() const;
private:
  void showSettings();
  void applyOptions();
  void showAbout();
  void showKeyboardHelp();
  void toggleKeymapLabels(bool on);
  void applyTitle();
  void remember(const QString &kml);
  void error(const QString &title, const QString &text);
  void applyIcon();
  void refreshSkinMenus();
  void refreshFirmwareMenu();
  void pasteTick();
  void cancelPaste(bool announce);
  void notice(const QString &title, const QString &text, bool warning = false);
  void setStateAside(const QString &title, const QString &state, const QString &reason, bool fresh = true);   // a state that could not be restored
  QString ownStateFile(const QString &path) const;
  bool saveUnder(const QString &path, bool automatic);
  void savesOpened(const QString &path, const QByteArray &content);
  QString orderPath(const QString &model) const;
  struct SavedState { quint64 number = 0; QByteArray hash; QList<QByteArray> line; };
  QMap<QString, SavedState> saveOrder(const QString &model) const;
  quint64 saveNumber(const QString &model, const QByteArray &content) const;
  void noteSave(const QString &model, const QString &path, const QByteArray &content);
  QSet<QByteArray> lineOf(const QString &model, const QByteArray &content) const;
  void lineEnds();
  void stateStored(const QByteArray &content);
  bool stateKnown(const QString &model, const QByteArray &content) const;
  QString lastCopy(const QString &model) const;
  void noteSave(const QString &model, const QString &path, const QByteArray &content) const;
  QString newestKept() const;
  QString takeKept();
  bool resumed_ = false;       // this calculator was opened from one of them
  QString written_;            // the file this window saved last, and what it wrote there
  QByteArray writtenHash_;
  QSet<QByteArray> line_;      // SHA-256 of the states that the open calculator came from, and of its own saves
  QSet<QByteArray> stored_;    // of other states that have a copy
  bool stateAsked_ = false;
  virtual QString backupStamp() const { return QDateTime::currentDateTime().toString("yyyyMMdd-HHmmsszzz"); }
  bool keepReplaced(const QString &model, const QString &opening, QString *copy) const;
  void pruneReplaced(const QString &model, const QString &opened, const QString &made) const;
  void tellLeftOut(const QString &title);   // the message when a restore left a module out
  QString toolModel_;
  void followTools(bool replaced, bool board = false);
  bool toolsMayGo();
  bool restoringTools_ = false;
  void calculatorReplaced(bool replaced = true);   // module changes keep drafts
  void chooseSkin(const QString &kml, bool remember);
  void browseSkin();
  void rotate();
  void rememberSize();
  bool pendingZoom_ = false;
  void sizeToFace(bool reopening = false);   // the window takes the size of the face at its zoom
  void fitWindowToDesign(const QSize &design, double scale);
  void toggleLock();
  void applyOrientation();
  void rememberShownOrientation();
  // A Tools entry: shown while the open calculator has the capability (0: always), as the Windows menu hides the rest.
  QAction *addTool(const QString &text, const std::function<bool(npq_app *)> &shown, const std::function<void()> &run);
  QAction *toolSeparator();
  // Tools entries go in the Windows menu's groups (0: program tools, 1: libraries, 2: modules, 3: HP-41 memory,
  // 4: cards, 5: HP-IL, 6: printers), each group set off by a separator that is shown only between visible entries.
  QAction *addToolIn(int group, const QString &text, const std::function<bool(npq_app *)> &shown, const std::function<void()> &run);
  QMenu *addToolMenuIn(int group, const QString &text, const std::function<bool(npq_app *)> &shown, QAction **entry = nullptr);
  QAction *addEntry(QMenu *menu, const QString &text, const std::function<bool(npq_app *)> &shown, const std::function<void()> &run);
  QAction *entrySeparator(QMenu *menu);
  void updateTools();
  bool keepProportions() const;
  QAction *add(QMenu *menu, const QString &text, const std::function<void()> &run,
               const QKeySequence &shortcut = QKeySequence());

  QString facesRoot_;
  FaceWidget *face_;
  QString currentKml_;
  QTimer timer_;
  QTimer autosaveTimer_;
  bool autosaveFailed_ = false;   // warned once, until a save succeeds
  QTimer autosaveAgain_;   // a key was held when it was due
  bool debugPacs_ = false;
  QElapsedTimer clock_;
  qint64 lastTick_ = 0;
  QMenu *fileMenu_ = nullptr, *chooseMenu_ = nullptr, *recentMenu_ = nullptr, *speedMenu_ = nullptr,
        *zoomMenu_ = nullptr, *editMenu_ = nullptr, *viewMenu_ = nullptr, *toolsMenu_ = nullptr, *helpMenu_ = nullptr;
  QMenu *skinMenu_ = nullptr, *variantMenu_ = nullptr, *firmwareMenu_ = nullptr;
  int firmwareChoices_ = 0;
  npq_paste *paste_ = nullptr;
  QElapsedTimer pasteClock_;
  QString pasteNotice_;
  QAction *pause_ = nullptr, *keymapLabels_ = nullptr, *lock_ = nullptr;
  QAction *zoomAnchor_ = nullptr;
  QList<QAction *> zoomSizeActions_;
  void rebuildZoomSizes();
  QActionGroup *speeds_ = nullptr;
  QList<QAction *> needsCalculator_;
  void applySound();
  bool soundAllowed_ = true;
  bool sound_ = false;
  PaperWindow *paper_ = nullptr;
  BackLabelWindow *backLabel_ = nullptr;
  QAction *back_ = nullptr;
  QMenu *overlayMenu_ = nullptr;
  QString overlayError_;
  bool shaped_ = false;
  QTimer shapeTimer_;                          // reads the shape again once a resize or a change of window state has settled
  QRegion faceShape_;
  void applyShape();
  void rebuildOverlayMenu();
  void openOverlayFile();
  ModulesWindow *modules_ = nullptr;
  WandWindow *wand_ = nullptr;
  CardLibraryWindow *cardLibrary_ = nullptr;
  CardCatalog *cardCatalog_ = nullptr;
  QAction *rotate_ = nullptr;
  void updateRotateVisible();
  void applyCoreSettings();
  void applySavedZoom();
  ProgramLibraryWindow *programLibrary_ = nullptr;
  DebuggerWindow *programDebugger_ = nullptr, *internalDebugger_ = nullptr;
  Hp75ModulesWindow *hp75Modules_ = nullptr;
  Hp75HpilWindow *hp75Hpil_ = nullptr;
  LinkWindow *links_[5] = {nullptr, nullptr, nullptr, nullptr, nullptr};
  QMenu *docsMenu_ = nullptr, *hp41FontMenu_ = nullptr, *hp75ScreenMenu_ = nullptr;
  QAction *hp41FontAction_ = nullptr, *hp75ScreenAction_ = nullptr;
  QString lastDocument_;   // the address Help > HP Documentation last opened
  QDialog *memoryTools_[4] = {};
  QActionGroup *printerModes_ = nullptr;
  QTimer snapTimer_;       // fires when the window has stopped being resized
  QSize settled_;          // the size the window had when the last resize ended
  bool reopenMaximized_ = false;
  QSize ownSize_;          // a size set by this program that has not settled yet
  QSize normalSize_;       // the size before maximizing, including a window opened maximized
  QSize largeSize_;        // the last size it had while maximized or full screen
  QTimer realTimer_;       // checkRealSize, until the real window and Qt's agree
  void updateAspect();     // X11: the window manager holds the face's proportions while it resizes the window
  QTimer aspectTimer_;
  QSize beside_;           // what the window holds beside the face: the menu bar
  QSize uncorrected_, correctedFrom_;   // the size the last correction found, and resizedFrom_ then
  QSize resizedFrom_;      // the size before the resizing that realTimer_ waits for
  int realTries_ = 0, pointerWaits_ = 0;
  void followResize();     // the user resizes the window
  void correctSize(const QSize &to);
  QRect realPlace() const;
  QElapsedTimer lastResize_, asked_;   // since the last new size, and since the X server was last asked about it
  qint64 askTook_ = 0;
  QRect lastPlace_;        // where the window was at the last size
  bool keepRight_ = false, keepBottom_ = false;   // the edge that stands still when the window is resized at the other one
  bool largeSeen_ = false;                        // the X server said that the window is maximized or full screen, which Qt may not know yet
  bool buttonSeen_ = false;                       // the X server reported the mouse button in this drag
  QTimer hintTimer_;       // takes the proportions back from the window manager when the button is not reported
  bool dragged_ = false;   // that resizing is one with the mouse
  int ctrlOverride_ = -1, dragCtrl_ = -1;   // dragCtrl_: Ctrl at the last size of a drag, until the window is corrected
  bool ctrlHeld() const;
  bool boxed_ = false;
  char normalShown_ = 0;   // the orientation the face had before the window was maximized or full screen, and has again when it is restored
  bool turnedInPlace_ = false;   // Rotate on a maximized window: the face turned inside it, kept in its own proportions until the window is restored
  QAction *compact_ = nullptr, *magnify_ = nullptr, *newWindow_ = nullptr;
  void applyViewChoices();   // the open calculator's kept Magnify Display, Compact Mode and Show Keyboard Mappings
  void resumePaper();
  // The same calculator in two windows: the first keeps its Auto Save file, its exit state and its paper; another one (a
  // companion) saves to a file of its own, leaves the paper's file alone and says so, and takes over when the keeper has gone.
  void keeperFollow();                       // on every change of calculator
  void keeperRetry(qint64 now);
  bool takeOver(const QString &model, bool reopening = false);       // the keeper has gone: what it saved is kept under names of its own first
  QString companionPath(const QString &model) const;
  npq_claim *keeper_ = nullptr;
  QString keeperModel_;
  bool companion_ = false;
  bool calculatorClosing_ = false;   // the next faceChanged shows another calculator, not another skin
  bool exitAsked_ = false;                   // File > Exit: a companion says where its state went
  qint64 keeperTried_ = 0;
  QString identity_;                         // names this window's companion files
  unsigned paperKept_ = 0;        // the paper's revision that is in its file, or could not be written
  unsigned paperSaved_ = 0;       // the revision that is in its file
  bool paperAsking_ = false;
  bool changesAsking_ = false;
  bool changesSettled_ = false;   // answered for the state file being opened, which may open its calculator next
  bool ended_ = false;            // by a signal: no answer is waited for
  qint64 sessionEndAt_ = -1;      // when the session asked what is to be kept (the clock's milliseconds)
  bool paperFailed_ = false;      // the last write failed, and that was said
  qint64 paperChangedAt_ = -1;    // when the paper was first seen changed since (the clock's milliseconds)
  void updateBoxing();
  bool fitting_ = false;   // resizeEvent is setting the size the proportions need
  struct Tool { QAction *action; std::function<bool(npq_app *)> shown; QMenu *menu; };
  QList<Tool> tools_;
  QAction *groupEnd_[7] = {};   // the separator after each Tools group (the last group has none)
  ProgramMemoryWindow *programMemory_ = nullptr;
  StackWindow *stack_ = nullptr;
  QHash<QString, QIcon> icons_;   // a model's window icon, drawn once
};
}  // namespace npq
