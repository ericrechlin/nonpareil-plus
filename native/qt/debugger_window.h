// SPDX-License-Identifier: GPL-2.0-or-later
// Tools > Program Debugger and Internal Debugger. The simulator owns execution and the breakpoints; these windows read
// the core's debugger reports (the web and Android front ends read the same ones) and send its commands.
#pragma once
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialog>
#include <QLabel>
#include <QListWidget>
#include <QMenuBar>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QTimer>
#include <QTreeWidget>
#include "qt_bridge.h"

namespace npq {
class FaceWidget;

class DebuggerWindow : public QDialog {
  Q_OBJECT
public:
  // program: the Program Debugger (the user's program steps); otherwise the Internal Debugger (the machine's instructions).
  DebuggerWindow(FaceWidget *face, bool program, QWidget *parent = nullptr);
  bool isProgram() const { return program_; }
  bool hasEdits() const;
  void calculatorChanged();
  void refresh();                                  // read the state now (a timer does it every quarter second while shown)
  int rowCount() const { return code_->topLevelItemCount(); }
  QString rowText(int row, int column) const;     // columns: marker, location, operation, codes
  bool selectRow(int row);
  int programCount() const { return programs_ ? programs_->count() : 0; }   // Program Debugger: the programs offered
  void selectProgram(int index) { if (programs_) programs_->setCurrentIndex(index); }
  int programIndex() const { return programs_ ? programs_->currentIndex() : -1; }
  int listedProgram() const { return scope_; }                               // the program whose steps are listed
  int programId(int index) const { return programs_ ? programs_->itemData(index).toInt() : -1; }
  int markerWidth() const { return code_->columnWidth(0); }   // the first column's width in pixels (the arrow and the breakpoint circle)
  int markerNeeded() const;                                    // the width the arrow and a circle together need
  bool command(int command);                       // NPQ_DB_*; false when the core refuses it
  bool commandEnabled(int command) const;
  bool masterChecked() const { return master_->isChecked(); }
  void setMaster(bool on);
  QString status() const { return status_->text(); }
  QString state(int field) const { return state_.value(field); }
  // Internal Debugger only.
  // The views by number: 0 Code, 1 Registers, 2 Memory (all on screen at once), 3 History, 4 Transfers, 5 Returns (tabs).
  int tabCount() const { return tabs_ ? tabs_->count() + 3 : 0; }
  void showTab(int i) { if (tabs_ && i >= 3) tabs_->setCurrentIndex(i - 3); refresh(); }
  bool paneVisible(int i) const;                   // whether view i (0..2) is shown now
  QString tabText(int i) const;                    // what the tab shows
  bool browse(const QString &address);             // the code from an address (hex, or a name); false: not an address
  void followPc() { origin_ = -1; refresh(); }
  // Execution, Breakpoints, Trace and Inspect (the Windows debugger's menus), Internal Debugger only.
  QMenuBar *menus() const { return menus_; }
  unsigned stepMultiple(unsigned count);           // Execution > Step multiple...: runs up to count instructions, then pauses
  QDialog *stepMultipleDialog();                   // the window that asks for the count
  bool setPcAtCursor();                            // Inspect > Set PC at cursor
  QDialog *manageBreakpoints();                    // Breakpoints > Manage breakpoints...
  QDialog *instructionTrace();                     // Trace > Instruction trace...
  bool startTrace(const QString &path, unsigned options, bool append, int bank, unsigned first, unsigned last);
  void stopTrace();
  bool toggleProfile();                            // Trace > Start new profile / Stop profile; true while profiling
  bool profiling() const;
  QString profileText() const;                     // Trace > View profile...
  QDialog *viewProfile();
  bool eventAvailable(unsigned bit) const;
  bool eventStops(unsigned bit) const;
  bool setEventStops(unsigned bit, bool on);       // Breakpoints > the clock and watch events
  QString watchWrites(const QString &text);        // the HP-75's write watches ("82CE+2, EDFILE; clear"): what was armed, or why not
  void setAllRegisters(bool on);
  bool writeRegister(int row, const QString &hex);  // the registers view's Write (a CPU register element of the row shown), machine stopped
  bool writeRam(unsigned address, const QString &hex);  // the memory view's Write: one RAM word (bytes on the HP-75)
  int registerRows() const { return registers_ ? registers_->topLevelItemCount() : 0; }
  QString registerName(int row) const { return registers_ && row >= 0 && row < registers_->topLevelItemCount() ? registers_->topLevelItem(row)->text(0) : QString(); }
  QString registerValue(int row) const { return registers_ && row >= 0 && row < registers_->topLevelItemCount() ? registers_->topLevelItem(row)->text(1) : QString(); }
  void selectRegister(int row) { if (registers_ && row >= 0 && row < registers_->topLevelItemCount()) registers_->setCurrentItem(registers_->topLevelItem(row)); }
  QString editNote() const { return note_ ? note_->text() : QString(); }                   // Inspect > Show all CPU register fields
signals:
  void stateChanged();
  void toolRequested(const QString &label);       // Inspect > Stack and Registers... and the like: the main window opens it
protected:
  void showEvent(QShowEvent *e) override { QDialog::showEvent(e); timer_.start(); }
  void hideEvent(QHideEvent *e) override { QDialog::hideEvent(e); timer_.stop(); }
private:
  void fillCode(bool rebuild);
  void fillCatalog();
  void fillRegisters();
  void fillText(QPlainTextEdit *edit, int report, unsigned scope, int selected);
  QString report(int kind, unsigned scope = 0, int selected = -1, bool rows = false) const;
  void buildMenus();
  void loadRegisterEdit();
  void loadRamEdit();
  QLabel *editLabel_ = nullptr, *note_ = nullptr, *ramLabel_ = nullptr;
  QLineEdit *editValue_ = nullptr, *ramAddress_ = nullptr, *ramValue_ = nullptr;
  QPushButton *editWrite_ = nullptr, *ramWrite_ = nullptr;
  void refreshBreakpoints();
  QMenuBar *menus_ = nullptr;
  QMenu *eventsMenu_ = nullptr, *traceMenu_ = nullptr;
  QAction *profileAction_ = nullptr, *viewProfileAction_ = nullptr, *allFieldsAction_ = nullptr, *setPcAction_ = nullptr, *watchAction_ = nullptr;
  QDialog *stepDialog_ = nullptr, *breakpointsDialog_ = nullptr, *traceDialog_ = nullptr, *profileDialog_ = nullptr;
  QListWidget *breakpointList_ = nullptr;
  QLabel *breakpointNote_ = nullptr, *traceStatus_ = nullptr, *stepResult_ = nullptr;
  QCheckBox *breakpointMaster_ = nullptr;
  QPlainTextEdit *profileView_ = nullptr;
  FaceWidget *face_;
  bool program_;
  QTimer timer_;
  QComboBox *programs_ = nullptr;
  QTreeWidget *code_;
  QPushButton *buttons_[7];
  QCheckBox *master_;
  QLabel *status_;
  QStringList state_;
  QTabWidget *tabs_ = nullptr;
  QWidget *registersPane_ = nullptr, *memoryPane_ = nullptr;
  QLineEdit *address_ = nullptr, *memoryAddress_ = nullptr;
  QComboBox *chips_ = nullptr, *formats_ = nullptr, *memoryFormat_ = nullptr;
  QCheckBox *allRegisters_ = nullptr;
  QTreeWidget *registers_ = nullptr;
  QPlainTextEdit *memory_ = nullptr, *history_ = nullptr, *transfers_ = nullptr, *returns_ = nullptr;
  int origin_ = -1, cursor_ = -1, cursorBank_ = 0, scope_ = 0;
  QString version_, position_, rendered_, chipReport_;
  unsigned long sim_ = 0;
};
}  // namespace npq
