// SPDX-License-Identifier: GPL-2.0-or-later
#include "debugger_window.h"
#include "face_widget.h"
#include <QSplitter>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QVBoxLayout>
#include <QAction>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QInputDialog>
#include <QTextBlock>
#include <QMenu>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSpinBox>

namespace npq {
static QFont mono() {
  QFont f("Monospace");
  f.setStyleHint(QFont::TypeWriter);
  return f;
}
static const char *const kLabels[7] = {"Run", "Break", "Into", "Over", "Out", "To cursor", "Breakpoint"};
static const char *const kKeys[7] = {"F5", "F11", "F7", "F8", "F9", "F6", "F2"};   // as the web version

DebuggerWindow::DebuggerWindow(FaceWidget *face, bool program, QWidget *parent) : QDialog(parent), face_(face), program_(program) {
  resize(program ? 560 : 760, program ? 520 : 600);
  auto *layout = new QVBoxLayout(this);
  if (program) {
    programs_ = new QComboBox(this);
    programs_->hide();
    layout->addWidget(programs_);
    // Another program chosen: its steps are listed (the breakpoint and "to cursor" commands act on the listed program) until
    // the calculator moves again.
    connect(programs_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int index) {
      if (index < 0) return;
      scope_ = programs_->itemData(index).toInt();
      cursor_ = -1;
      refresh();
    });
  } else {
    auto *top = new QHBoxLayout;
    address_ = new QLineEdit(this);
    address_->setPlaceholderText(tr("Address (hex) or name"));
    auto *go = new QPushButton(tr("Browse"), this);
    auto *pc = new QPushButton(tr("PC"), this);
    top->addWidget(address_, 1);
    top->addWidget(go);
    top->addWidget(pc);
    layout->addLayout(top);
    connect(go, &QPushButton::clicked, this, [this] { if (!browse(address_->text().trimmed())) status_->setText(tr("Enter a hexadecimal address or a known name.")); });
    connect(pc, &QPushButton::clicked, this, [this] { followPc(); });
  }
  code_ = new QTreeWidget(this);
  code_->setColumnCount(4);
  // A program lists as in Program Memory: the step, its key code, its mnemonic.
  if (program) code_->setHeaderLabels({QString(), tr("Step"), tr("Key code"), tr("Mnemonic")});
  else code_->setHeaderLabels({QString(), tr("Location"), tr("Operation"), tr("Codes")});
  code_->setRootIsDecorated(false);
  code_->setSelectionMode(QAbstractItemView::SingleSelection);
  code_->setFont(mono());
  code_->setUniformRowHeights(program);   // as in Program Memory, also where a mark's sign comes from a taller font
  if (!program) code_->header()->setSectionResizeMode(2, QHeaderView::Stretch);
  // The marker column holds the current-step arrow and a breakpoint's circle side by side: wide enough for both, so neither is cut off.
  code_->header()->setSectionResizeMode(0, QHeaderView::Fixed);
  code_->setColumnWidth(0, code_->fontMetrics().horizontalAdvance(QString::fromUtf8("\xe2\x96\xb6\xe2\x97\x8f")) + 24);
  if (program) {
    layout->addWidget(code_, 1);
  } else {
    // Code, Registers and Memory are on screen together, as on Windows: the code to the left, the registers above the memory to
    // its right; History, Transfers and Returns, which are read less often, share a tab strip under them.
    tabs_ = new QTabWidget(this);
    auto *regs = new QWidget(this);
    auto *rl = new QVBoxLayout(regs);
    auto *rt = new QHBoxLayout;
    chips_ = new QComboBox(regs);
    formats_ = new QComboBox(regs);
    allRegisters_ = new QCheckBox(tr("All"), regs);
    rt->addWidget(chips_, 1);
    rt->addWidget(formats_);
    rt->addWidget(allRegisters_);
    rl->addLayout(rt);
    registers_ = new QTreeWidget(regs);
    registers_->setColumnCount(2);
    registers_->setHeaderLabels({tr("Register"), tr("Value")});
    registers_->setRootIsDecorated(false);
    registers_->setFont(mono());
    rl->addWidget(registers_, 1);
    {   // Write one register element: pick a row, change its hex value, Write (the machine must be stopped)
      auto *edit = new QHBoxLayout;
      editLabel_ = new QLabel(tr("Select a register or RAM word to edit"), regs);
      editLabel_->setObjectName("regLabel");
      editValue_ = new QLineEdit(regs);
      editValue_->setObjectName("regEdit");
      editValue_->setEnabled(false);
      editWrite_ = new QPushButton(tr("Write"), regs);
      editWrite_->setObjectName("regWrite");
      editWrite_->setEnabled(false);
      edit->addWidget(editLabel_, 1);
      edit->addWidget(editValue_);
      edit->addWidget(editWrite_);
      rl->addLayout(edit);
      note_ = new QLabel(regs);
      note_->setObjectName("editNote");
      rl->addWidget(note_);
    }
    auto *mem = new QWidget(this);
    auto *ml = new QVBoxLayout(mem);
    auto *mt = new QHBoxLayout;
    memoryAddress_ = new QLineEdit("000", mem);
    memoryFormat_ = new QComboBox(mem);
    auto *prev = new QPushButton(tr("Previous"), mem), *next = new QPushButton(tr("Next"), mem);
    mt->addWidget(memoryAddress_, 1);
    mt->addWidget(memoryFormat_);
    mt->addWidget(prev);
    mt->addWidget(next);
    ml->addLayout(mt);
    memory_ = new QPlainTextEdit(mem);
    memory_->setReadOnly(true);
    memory_->setFont(mono());
    ml->addWidget(memory_, 1);
    {   // Write one RAM word
      auto *edit = new QHBoxLayout;
      ramLabel_ = new QLabel(tr("RAM address (hex) / 56-bit value (hex)"), mem);
      ramAddress_ = new QLineEdit(mem);
      ramAddress_->setObjectName("ramAddress");
      ramAddress_->setMaximumWidth(70);
      ramValue_ = new QLineEdit(mem);
      ramValue_->setObjectName("ramEdit");
      ramWrite_ = new QPushButton(tr("Write"), mem);
      ramWrite_->setObjectName("ramWrite");
      edit->addWidget(ramLabel_, 1);
      edit->addWidget(ramAddress_);
      edit->addWidget(ramValue_);
      edit->addWidget(ramWrite_);
      ml->addLayout(edit);
    }
    for (auto **edit : {&history_, &transfers_, &returns_}) {
      *edit = new QPlainTextEdit(this);
      (*edit)->setReadOnly(true);
      (*edit)->setFont(mono());
    }
    tabs_->addTab(history_, tr("History"));
    tabs_->addTab(transfers_, tr("Transfers"));
    tabs_->addTab(returns_, tr("Returns"));
    registersPane_ = regs;
    memoryPane_ = mem;
    auto *side = new QSplitter(Qt::Vertical, this);
    side->addWidget(regs);
    side->addWidget(mem);
    side->addWidget(tabs_);
    side->setStretchFactor(0, 3);
    side->setStretchFactor(1, 3);
    side->setStretchFactor(2, 2);
    auto *across = new QSplitter(Qt::Horizontal, this);
    across->addWidget(code_);
    across->addWidget(side);
    across->setStretchFactor(0, 3);
    across->setStretchFactor(1, 2);
    across->setSizes({560, 440});
    layout->addWidget(across, 1);
    connect(tabs_, &QTabWidget::currentChanged, this, [this] { refresh(); });
    const auto reload = [this] {   // another chip, format or field set: the row being edited is gone
      editValue_->setEnabled(false);
      editWrite_->setEnabled(false);
      editLabel_->setText(tr("Select a register or RAM word to edit"));
      fillRegisters();
    };
    connect(chips_, qOverload<int>(&QComboBox::activated), this, reload);
    connect(formats_, qOverload<int>(&QComboBox::activated), this, reload);
    connect(allRegisters_, &QCheckBox::toggled, this, reload);
    connect(memoryAddress_, &QLineEdit::editingFinished, this, [this] { refresh(); });
    connect(memoryFormat_, qOverload<int>(&QComboBox::activated), this, [this] { refresh(); });
    const auto page = [this](int delta) {
      unsigned a = memoryAddress_->text().toUInt(nullptr, 16);
      a = delta < 0 ? (a >= 16 ? a - 16 : 0) : a + 16;
      memoryAddress_->setText(QString("%1").arg(a & ~15u, 3, 16, QChar('0')).toUpper());
      refresh();
    };
    connect(registers_, &QTreeWidget::currentItemChanged, this, [this] { loadRegisterEdit(); });
    connect(editWrite_, &QPushButton::clicked, this, [this] { writeRegister(registers_->indexOfTopLevelItem(registers_->currentItem()), editValue_->text()); });
    connect(ramAddress_, &QLineEdit::editingFinished, this, [this] { if (!ramValue_->isModified()) loadRamEdit(); });
    connect(ramWrite_, &QPushButton::clicked, this, [this] { writeRam(ramAddress_->text().toUInt(nullptr, 16), ramValue_->text()); });
    connect(prev, &QPushButton::clicked, this, [page] { page(-1); });
    connect(next, &QPushButton::clicked, this, [page] { page(1); });
  }
  auto *row = new QHBoxLayout;
  for (int i = 0; i < 7; i++) {
    buttons_[i] = new QPushButton(tr("%1 %2").arg(tr(kLabels[i]), kKeys[i]), this);
    buttons_[i]->setShortcut(QKeySequence(kKeys[i]));
    buttons_[i]->setEnabled(false);
    connect(buttons_[i], &QPushButton::clicked, this, [this, i] { command(i); });
    row->addWidget(buttons_[i]);
  }
  layout->addLayout(row);
  master_ = new QCheckBox(program ? tr("Enable program breakpoints") : tr("Enable breakpoints"), this);
  connect(master_, &QCheckBox::clicked, this, [this](bool on) { setMaster(on); });
  layout->addWidget(master_);
  status_ = new QLabel(this);
  status_->setWordWrap(true);
  layout->addWidget(status_);
  connect(code_, &QTreeWidget::itemSelectionChanged, this, [this] {
    QTreeWidgetItem *item = code_->currentItem();
    if (!item) { cursor_ = -1; return; }
    cursor_ = item->data(0, Qt::UserRole + 1).toBool() ? item->data(0, Qt::UserRole).toInt() : -1;
    cursorBank_ = item->data(1, Qt::UserRole).toInt();
    refresh();
  });
  timer_.setInterval(250);
  connect(&timer_, &QTimer::timeout, this, [this] { refresh(); });
  setWindowTitle(program ? tr("Program Debugger") : tr("Internal Debugger"));
  if (!program) buildMenus();
}

QString DebuggerWindow::report(int kind, unsigned scope, int selected, bool rows) const {
  npq_app *a = face_->app();
  char *text = a ? npq_debug_report(a, program_, kind, scope, selected, rows) : nullptr;
  const QString result = text ? QString::fromUtf8(text) : QString();
  npq_free(text);
  return result;
}

QString DebuggerWindow::rowText(int row, int column) const {
  return row >= 0 && row < code_->topLevelItemCount() ? code_->topLevelItem(row)->text(column) : QString();
}
int DebuggerWindow::markerNeeded() const { return code_->fontMetrics().horizontalAdvance(QString::fromUtf8("\xe2\x96\xb6\xe2\x97\x8f")); }
bool DebuggerWindow::selectRow(int row) {
  if (row < 0 || row >= code_->topLevelItemCount()) return false;
  code_->setCurrentItem(code_->topLevelItem(row));
  return cursor_ >= 0;
}
bool DebuggerWindow::commandEnabled(int c) const { return c >= 0 && c < 7 && buttons_[c]->isEnabled(); }

bool DebuggerWindow::command(int c) {
  npq_app *a = face_->app();
  if (!a) return false;
  const bool done = npq_debug_command(a, program_, c, unsigned(program_ ? scope_ : cursorBank_), cursor_);
  if (!done) status_->setText(tr("Debugger command unavailable."));
  face_->refresh();
  refresh();
  emit stateChanged();
  return done;
}
void DebuggerWindow::setMaster(bool on) {
  npq_app *a = face_->app();
  if (a) npq_debug_command(a, program_, NPQ_DB_MASTER, unsigned(program_ ? scope_ : cursorBank_), on ? 1 : 0);
  refresh();
}

bool DebuggerWindow::browse(const QString &text) {
  unsigned address = 0;
  npq_app *a = face_->app();
  if (!a || text.isEmpty() || !npq_debug_resolve(a, text.toUtf8().constData(), &address)) return false;
  origin_ = int(address);
  cursor_ = -1;
  rendered_.clear();
  refresh();
  return true;
}

void DebuggerWindow::fillCatalog() {
  const QString catalog = report(NPQ_DB_CATALOG);
  const QSignalBlocker block(programs_);
  programs_->clear();
  for (const QString &line : catalog.split('\n', Qt::SkipEmptyParts)) {
    const QStringList f = line.split('\t');
    if (f.size() >= 2) programs_->addItem(f[1], f[0].toInt());
  }
  programs_->setVisible(programs_->count() > 0);
}

// The listing: the program's steps, or twenty instructions from the PC (or from the address browsed to).
void DebuggerWindow::fillCode(bool rebuild) {
  if (rebuild) {
    code_->clear();
    const QString data = !program_ && origin_ >= 0 ? report(NPQ_DB_BROWSE, unsigned(origin_)) : report(NPQ_DB_ROWS, unsigned(scope_));
    for (const QString &line : data.split('\n', Qt::SkipEmptyParts)) {
      const QStringList f = line.split('\t');
      if (f.size() < 4) continue;
      auto *item = new QTreeWidgetItem({QString(), f[1], f[program_ ? 3 : 2], f[program_ ? 2 : 3]});
      item->setData(0, Qt::UserRole, f[0].toInt());
      item->setData(0, Qt::UserRole + 1, f.value(4) == "1");   // an instruction boundary: it can be the cursor
      item->setData(1, Qt::UserRole, program_ ? scope_ : f.value(5).toInt());
      item->setData(2, Qt::UserRole, f.value(6));
      item->setData(3, Qt::UserRole, f.value(7).toInt());
      code_->addTopLevelItem(item);
    }
    code_->resizeColumnToContents(1);
    if (!program_) code_->resizeColumnToContents(3);
    else {
      const npq_app *a = face_->app();
      code_->headerItem()->setText(2, a && npq_pm_kind(a) == NPQ_PM_HP41 ? tr("Opcode (hex)") : tr("Key code"));
      code_->setColumnWidth(2, 180);   // as in Program Memory; an HP-41 text step has many bytes
    }
  }
  QMap<QString, QString> marks;
  if (program_)
    for (const QString &line : report(NPQ_DB_MARKS, unsigned(scope_)).split('\n', Qt::SkipEmptyParts)) {
      const QStringList f = line.split('\t');
      if (f.size() == 2) marks[f[0]] = f[1];
    }
  const int pc = state_.value(1).toInt(), bank = state_.value(0).toInt();
  for (int i = 0; i < code_->topLevelItemCount(); i++) {
    QTreeWidgetItem *item = code_->topLevelItem(i);
    const int id = item->data(0, Qt::UserRole).toInt();
    const bool current = id == pc && item->data(1, Qt::UserRole).toInt() == bank;   // the arrow only in the program the calculator is in
    const QString mark = program_ ? marks.value(QString::number(id)) : item->data(2, Qt::UserRole).toString();
    item->setText(0, QString(current ? QString::fromUtf8("\xe2\x96\xb6") : QString()) + (mark == "*" ? QString::fromUtf8("\xe2\x97\x8f") : mark == "-" ? QString::fromUtf8("\xe2\x97\x8b") : QString()));
  }
}

void DebuggerWindow::fillRegisters() {
  if (!registers_) return;
  // A module can add or remove chips without replacing the simulator.
  const QString chips = report(NPQ_DB_CHIPS);
  if (chips != chipReport_) {
    chipReport_ = chips;
    const QSignalBlocker block(chips_);
    const QString selected = chips_->currentText();
    const int index = chips_->currentIndex();
    chips_->clear();
    chips_->addItems(chips.split('\n', Qt::SkipEmptyParts));
    const int at = chips_->itemText(index) == selected ? index : chips_->findText(selected);
    if (at >= 0) chips_->setCurrentIndex(at);
    else if (index >= 0) {
      // Never let Write apply a removed chip's edit to the first chip.
      editValue_->setEnabled(false);
      editWrite_->setEnabled(false);
      editLabel_->setText(tr("Select a register or RAM word to edit"));
    }
  }
  if (formats_->count() == 0) {
    const int n = report(NPQ_DB_FORMATS).toInt();
    const QStringList names = {tr("Raw hex"), tr("Nibbles"), tr("Bytes"), tr("BCD fields"), tr("ASCII (HP-41)")};
    for (int i = 0; i < n && i < names.size(); i++) { formats_->addItem(names[i]); memoryFormat_->addItem(names[i]); }
  }
  // A refresh every quarter second must not drop the row being edited (nor its text): keep it selected without telling the edit box.
  const QTreeWidgetItem *was = registers_->currentItem();
  const int wasId = was ? was->data(0, Qt::UserRole).toInt() : -1;
  QSignalBlocker keepEdit(registers_);
  registers_->clear();
  for (const QString &line : report(NPQ_DB_REGISTERS, unsigned(qMax(0, chips_->currentIndex())), formats_->currentIndex(), allRegisters_->isChecked()).split('\n', Qt::SkipEmptyParts)) {
    const QStringList f = line.split('\t');
    if (f.size() >= 3) {
      auto *item = new QTreeWidgetItem({f[1], f[2]});
      item->setData(0, Qt::UserRole, f[0].toInt());
      registers_->addTopLevelItem(item);
    }
  }
  if (wasId >= 0 && editValue_ && editValue_->isEnabled())
    for (int r = 0; r < registers_->topLevelItemCount(); r++)
      if (registers_->topLevelItem(r)->data(0, Qt::UserRole).toInt() == wasId) { registers_->setCurrentItem(registers_->topLevelItem(r)); break; }
  registers_->resizeColumnToContents(0);
}

void DebuggerWindow::fillText(QPlainTextEdit *edit, int kind, unsigned scope, int selected) {
  const QString text = report(kind, scope, selected, true);
  if (text != edit->toPlainText()) edit->setPlainText(text);
}

bool DebuggerWindow::paneVisible(int i) const {
  QWidget *w = i == 0 ? static_cast<QWidget *>(code_) : i == 1 ? registersPane_ : i == 2 ? memoryPane_ : nullptr;
  return w && w->isVisibleTo(const_cast<DebuggerWindow *>(this));
}

// The views by number: 0 Code, 1 Registers, 2 Memory, 3 History, 4 Transfers, 5 Returns.
QString DebuggerWindow::tabText(int i) const {
  if (!tabs_) return QString();
  QWidget *w = i == 1 ? registersPane_ : i == 2 ? memoryPane_ : i >= 3 ? tabs_->widget(i - 3) : nullptr;
  if (w == history_) return history_->toPlainText();
  if (w == transfers_) return transfers_->toPlainText();
  if (w == returns_) return returns_->toPlainText();
  if (w == memory_->parentWidget()) return memory_->toPlainText();
  if (w == registers_->parentWidget()) {
    QStringList lines;
    for (int r = 0; r < registers_->topLevelItemCount(); r++) lines << registers_->topLevelItem(r)->text(0) + "\t" + registers_->topLevelItem(r)->text(1);
    return lines.join('\n');
  }
  return QString();
}

bool DebuggerWindow::hasEdits() const {
  return (editValue_ && editValue_->isModified()) ||
         (ramValue_ && ramValue_->isModified());
}

void DebuggerWindow::calculatorChanged() {
  sim_ = 0;
  state_.clear();
  if (tabs_) {
    chipReport_.clear();
    chips_->clear(); formats_->clear(); memoryFormat_->clear();
    editValue_->setEnabled(false);
    editWrite_->setEnabled(false);
    editLabel_->setText(tr("Select a register or RAM word to edit"));
    for (auto *field : {editValue_, ramValue_, ramAddress_, address_, memoryAddress_})
      if (field) field->setText(QString());
    for (auto *pane : {history_, transfers_, returns_}) pane->clear();
    if (note_) note_->clear();
  }
  if (breakpointList_) {
    breakpointsDialog_->findChild<QLineEdit *>("bpAddress")->setText("0000");
    breakpointList_->setCurrentRow(-1);
    breakpointNote_->clear();
    refreshBreakpoints();
  }
  if (profileView_) profileView_->setPlainText(profileText());
  if (traceStatus_) traceStatus_->setText(QString::fromUtf8(npq_trace_status(face_->app())));
  if (stepDialog_) {
    stepDialog_->findChild<QSpinBox *>("stepCount")->setValue(100);
  }
  if (traceDialog_) {
    traceDialog_->findChild<QLineEdit *>("traceFrom")->setText("0000");
    traceDialog_->findChild<QLineEdit *>("traceTo")->setText("FFFF");
    traceDialog_->findChild<QComboBox *>("traceBank")->setCurrentIndex(0);
  }
  if (stepResult_) stepResult_->clear();
  if (isVisible()) refresh();
}

void DebuggerWindow::refresh() {
  if (property("earlierTitle").isValid()) return;   // read-only draft of a previous LP calculator
  npq_app *a = face_->app();
  if (!a || !npq_debug_supported(a, program_)) {
    status_->setText(a ? tr("This calculator has no %1.").arg(windowTitle().toLower()) : QString());
    for (QPushButton *b : buttons_) b->setEnabled(false);
    master_->setEnabled(false);
    return;
  }
  // Even a module change can rebuild the simulator. Clear the code here,
  // but keep the selected chip and format until the calculator changes.
  const unsigned long sim = npq_debug_sim_id(a);
  if (sim != sim_) {
    sim_ = sim;
    origin_ = -1; cursor_ = -1; scope_ = 0;
    position_.clear(); version_.clear(); rendered_.clear();
  }
  const QStringList state = report(NPQ_DB_STATE, 0, cursor_ >= 0 ? 0 : -1, code_->topLevelItemCount() > 0).split('\t');
  if (state.size() < 10) { status_->setText(tr("Debugger unavailable.")); return; }
  state_ = state;
  const QString here = state[0] + "/" + state[1];
  const bool moved = position_ != here;
  if (moved && !program_) origin_ = -1;
  if (moved) { scope_ = state[0].toInt(); cursor_ = state[1].toInt(); cursorBank_ = state[0].toInt(); position_ = here; if (program_) cursor_ = -1; }
  if (program_ && version_ != state[2]) {
    fillCatalog();
    const int at = programs_->findData(scope_);
    if (at >= 0) { const QSignalBlocker b(programs_); programs_->setCurrentIndex(at); }
  }
  version_ = state[2];
  const QString key = program_ ? QString::number(scope_) + "/" + version_ : here + "/" + version_ + "/" + state[7];
  const bool rebuild = key != rendered_ || !program_;
  if (rebuild) {
    // The Internal Debugger lists from the PC again each time the machine moves; compare what would be shown.
    rendered_ = key;
  }
  fillCode(rebuild);
  const unsigned mask = state[3].toUInt();
  for (int i = 0; i < 7; i++) buttons_[i]->setEnabled(mask & (1u << i));
  if (!program_) buttons_[0]->setText(tr("%1 %2").arg(state[5] == "1" ? tr("Stop") : tr("Run"), kKeys[0]));
  master_->setEnabled(mask & (1u << NPQ_DB_MASTER));
  { const QSignalBlocker b(master_); master_->setChecked(state[4] == "1"); }
  QString text = code_->topLevelItemCount() == 0 && program_ ? tr("No stored steps") : (state[5] == "1" ? tr("Running") : tr("Stopped"));
  if (program_) {
    const int digits = code_->topLevelItemCount() ? code_->topLevelItem(0)->text(1).section('-', -1).size() : 0;   // as listed
    if (code_->topLevelItemCount()) text += tr(" · Step %1%2 · %3").arg(state[1].toInt(), digits, 10, QChar('0')).arg(state[1].toInt() ? QString() : tr(" (top of program)")).arg(state.value(10));
  } else {
    text += tr(" · %1 · Cycle %2 (+%3)").arg(state.value(10), state[7], state[8]);
  }
  if (!state[9].isEmpty()) text += " · " + state[9];
  status_->setText(text);
  if (tabs_) {
    fillRegisters();   // the registers and the memory are always on screen
    fillText(memory_, NPQ_DB_MEMORY, memoryAddress_->text().toUInt(nullptr, 16), qMax(0, memoryFormat_->currentIndex()));
    QWidget *w = tabs_->currentWidget();
    if (w == history_) fillText(history_, NPQ_DB_HISTORY, 0, -1);
    else if (w == transfers_) fillText(transfers_, NPQ_DB_TRANSFERS, 1, -1);
    else if (w == returns_) fillText(returns_, NPQ_DB_RETURNS, 0, -1);
  }
}
}  // namespace npq

namespace npq {
static const struct { unsigned bit; const char *name; } kEvents[] = {{1, "41 interval timer"}, {2, "41 clock alarm"}, {4, "Watch alarm"}, {8, "Watch wake"}};

// "available <TAB> mask <TAB> profiling <TAB> ram limit <TAB> page", the core's options report.
static QStringList options(const DebuggerWindow *w, npq_app *a) {
  char *text = a ? npq_debug_report(a, false, NPQ_DB_OPTIONS, 0, -1, false) : nullptr;
  const QStringList f = text ? QString::fromUtf8(text).trimmed().split('\t') : QStringList();
  npq_free(text);
  Q_UNUSED(w);
  return f;
}
bool DebuggerWindow::eventAvailable(unsigned bit) const { return options(this, face_->app()).value(0).toUInt() & bit; }
bool DebuggerWindow::eventStops(unsigned bit) const { return options(this, face_->app()).value(1).toUInt() & bit; }
bool DebuggerWindow::setEventStops(unsigned bit, bool on) {
  npq_app *a = face_->app();
  return a && npq_debug_command(a, false, NPQ_DB_EVENT, bit, on ? 1 : 0);
}
bool DebuggerWindow::profiling() const { return options(this, face_->app()).value(2).toInt() != 0; }
bool DebuggerWindow::toggleProfile() {
  npq_app *a = face_->app();
  if (!a) return false;
  const bool now = profiling();
  const bool done = npq_debug_command(a, false, NPQ_DB_PROFILE_RECORD, 0, now ? 0 : 1);
  status_->setText(!done ? tr("Unable to allocate profile") : now ? tr("Profile stopped") : tr("Profiling"));
  return done && !now;
}
QString DebuggerWindow::profileText() const { return const_cast<DebuggerWindow *>(this)->report(NPQ_DB_PROFILE); }
QDialog *DebuggerWindow::viewProfile() {
  if (!profileDialog_) {
    profileDialog_ = new QDialog(this);
    profileDialog_->setWindowTitle(tr("Instruction profile"));
    profileDialog_->resize(730, 500);
    auto *l = new QVBoxLayout(profileDialog_);
    profileView_ = new QPlainTextEdit(profileDialog_);
    profileView_->setReadOnly(true);
    profileView_->setFont(mono());
    profileView_->setLineWrapMode(QPlainTextEdit::NoWrap);
    l->addWidget(profileView_);
  }
  profileView_->setPlainText(profileText());
  profileDialog_->show();
  profileDialog_->raise();
  return profileDialog_;
}

unsigned DebuggerWindow::stepMultiple(unsigned count) {
  npq_app *a = face_->app();
  if (!a || count < 1 || count > 100000) return 0;
  const unsigned done = npq_debug_steps(a, count);
  status_->setText(tr("Stepped %1 instruction(s); paused").arg(done));
  face_->refresh();
  refresh();
  emit stateChanged();
  return done;
}
QDialog *DebuggerWindow::stepMultipleDialog() {
  if (!stepDialog_) {
    stepDialog_ = new QDialog(this);
    stepDialog_->setObjectName("stepMultiple");
    stepDialog_->setWindowTitle(tr("Step Multiple Instructions"));
    auto *l = new QFormLayout(stepDialog_);
    auto *count = new QSpinBox(stepDialog_);
    count->setObjectName("stepCount");
    count->setRange(1, 100000);
    count->setValue(100);
    auto *go = new QPushButton(tr("Step"), stepDialog_);
    go->setObjectName("stepGo");
    go->setDefault(true);
    stepResult_ = new QLabel(stepDialog_);
    stepResult_->setObjectName("stepResult");
    l->addRow(tr("Instructions (1-100000):"), count);
    l->addRow(go);
    l->addRow(stepResult_);
    connect(go, &QPushButton::clicked, this, [this, count] {
      const unsigned done = stepMultiple(unsigned(count->value()));
      stepResult_->setText(tr("Stepped %1 instruction(s); paused").arg(done));
    });
  }
  stepDialog_->show();
  stepDialog_->raise();
  return stepDialog_;
}

bool DebuggerWindow::setPcAtCursor() {
  npq_app *a = face_->app();
  if (!a || cursor_ < 0 || !buttons_[0]->isEnabled()) return false;
  const bool done = npq_debug_command(a, false, NPQ_DB_SET_PC, unsigned(cursorBank_), cursor_);
  status_->setText(done ? tr("Program counter set") : tr("Unable to execute at this instruction"));
  face_->refresh();
  origin_ = -1;
  refresh();
  emit stateChanged();
  return done;
}

void DebuggerWindow::refreshBreakpoints() {
  if (!breakpointList_) return;
  npq_app *a = face_->app();
  const int row = breakpointList_->currentRow();
  breakpointList_->clear();
  for (int i = 0; a && i < npq_bp_count(a); i++) {
    char label[160];
    bool on = false;
    if (npq_bp_get(a, i, label, sizeof label, &on)) breakpointList_->addItem(QString("[%1] %2").arg(on ? "x" : " ", QString::fromUtf8(label)));
  }
  if (row >= 0 && row < breakpointList_->count()) breakpointList_->setCurrentRow(row);
  const QSignalBlocker block(breakpointMaster_);
  breakpointMaster_->setChecked(a && npq_bp_enabled(a));
}
QDialog *DebuggerWindow::manageBreakpoints() {
  if (!breakpointsDialog_) {
    breakpointsDialog_ = new QDialog(this);
    breakpointsDialog_->setObjectName("breakpoints");
    breakpointsDialog_->setWindowTitle(tr("Breakpoints"));
    breakpointsDialog_->resize(480, 415);
    auto *l = new QVBoxLayout(breakpointsDialog_);
    l->addWidget(new QLabel(tr("Hex, octal (50400o), 2#5100, HP-41 name or @moduleLabel"), breakpointsDialog_));
    auto *row = new QHBoxLayout;
    auto *edit = new QLineEdit("0000", breakpointsDialog_);
    edit->setObjectName("bpAddress");
    auto *set = new QPushButton(tr("Set"), breakpointsDialog_);
    set->setObjectName("bpSet");
    auto *clear = new QPushButton(tr("Clear address"), breakpointsDialog_);
    clear->setObjectName("bpClear");
    row->addWidget(edit, 1);
    row->addWidget(set);
    row->addWidget(clear);
    l->addLayout(row);
    breakpointList_ = new QListWidget(breakpointsDialog_);
    breakpointList_->setObjectName("bpList");
    breakpointList_->setFont(mono());
    l->addWidget(breakpointList_, 1);
    auto *row2 = new QHBoxLayout;
    auto *toggle = new QPushButton(tr("Enable / disable"), breakpointsDialog_);
    toggle->setObjectName("bpToggle");
    auto *remove = new QPushButton(tr("Remove selected"), breakpointsDialog_);
    remove->setObjectName("bpRemove");
    row2->addWidget(toggle);
    row2->addWidget(remove);
    row2->addStretch(1);
    l->addLayout(row2);
    breakpointMaster_ = new QCheckBox(tr("Enable breakpoints"), breakpointsDialog_);
    breakpointMaster_->setObjectName("bpMaster");
    l->addWidget(breakpointMaster_);
    breakpointNote_ = new QLabel(tr("Run or Edit > Pause resumes from a breakpoint."), breakpointsDialog_);
    breakpointNote_->setObjectName("bpNote");
    breakpointNote_->setWordWrap(true);
    l->addWidget(breakpointNote_);
    connect(set, &QPushButton::clicked, this, [this, edit] {
      const bool ok = npq_bp_set(face_->app(), edit->text().toUtf8().constData());
      if (ok) edit->setModified(false);
      breakpointNote_->setText(ok ? tr("Breakpoint list updated.") : tr("Invalid address/name, or breakpoint list is full."));
      refreshBreakpoints();
      refresh();
    });
    connect(clear, &QPushButton::clicked, this, [this, edit] {
      const bool ok = npq_bp_clear(face_->app(), edit->text().toUtf8().constData());
      if (ok) edit->setModified(false);
      breakpointNote_->setText(ok ? tr("Breakpoint list updated.") : tr("Invalid address/name, or breakpoint list is full."));
      refreshBreakpoints();
      refresh();
    });
    connect(toggle, &QPushButton::clicked, this, [this] { npq_bp_toggle(face_->app(), breakpointList_->currentRow()); refreshBreakpoints(); refresh(); });
    connect(remove, &QPushButton::clicked, this, [this] { npq_bp_remove(face_->app(), breakpointList_->currentRow()); refreshBreakpoints(); refresh(); });
    connect(breakpointMaster_, &QCheckBox::clicked, this, [this](bool on) { setMaster(on); refreshBreakpoints(); });
  }
  refreshBreakpoints();
  breakpointsDialog_->show();
  breakpointsDialog_->raise();
  return breakpointsDialog_;
}

bool DebuggerWindow::startTrace(const QString &path, unsigned flags, bool append, int bank, unsigned first, unsigned last) {
  return npq_trace_start(face_->app(), path.toUtf8().constData(), append, flags, bank, first, last);
}
void DebuggerWindow::stopTrace() { npq_trace_stop(face_->app()); }
QDialog *DebuggerWindow::instructionTrace() {
  if (!traceDialog_) {
    traceDialog_ = new QDialog(this);
    traceDialog_->setObjectName("trace");
    traceDialog_->setWindowTitle(tr("Instruction Trace"));
    auto *l = new QVBoxLayout(traceDialog_);
    auto *grid = new QGridLayout;
    // The bits, in the order of the NPQ_TRACE_* values: CPU, clock, IR, octal, HP-IL, opcode, labels; Append is no bit of them.
    const struct { const char *name; unsigned bit; bool on; } boxes[] = {
      {"CPU registers", NPQ_TRACE_CPU, false}, {"Clock registers", NPQ_TRACE_CLOCK, false}, {"IR registers", NPQ_TRACE_IR, false},
      {"Octal addresses", NPQ_TRACE_OCTAL, false}, {"HP-IL frames", NPQ_TRACE_HPIL, false}, {"Append to file", 0, false},
      {"Opcode (numeric)", NPQ_TRACE_OPCODE, true}, {"Module labels", NPQ_TRACE_LABELS, false}};
    int i = 0;
    for (const auto &b : boxes) {
      auto *box = new QCheckBox(tr(b.name), traceDialog_);
      box->setObjectName(b.bit ? QString("traceBit%1").arg(b.bit) : QString("traceAppend"));
      box->setChecked(b.on);
      grid->addWidget(box, i / 2, i % 2);
      i++;
    }
    l->addLayout(grid);
    auto *range = new QHBoxLayout;
    auto *lo = new QLineEdit("0000", traceDialog_), *hi = new QLineEdit("FFFF", traceDialog_);
    lo->setObjectName("traceFrom");
    hi->setObjectName("traceTo");
    lo->setMaximumWidth(70);
    hi->setMaximumWidth(70);
    auto *bank = new QComboBox(traceDialog_);
    bank->setObjectName("traceBank");
    bank->addItems({tr("All"), "1", "2", "3", "4"});
    range->addWidget(new QLabel(tr("ROM range (hex)"), traceDialog_));
    range->addWidget(lo);
    range->addWidget(new QLabel(tr("to"), traceDialog_));
    range->addWidget(hi);
    range->addWidget(new QLabel(tr("Bank"), traceDialog_));
    range->addWidget(bank);
    range->addStretch(1);
    l->addLayout(range);
    auto *buttons = new QHBoxLayout;
    auto *start = new QPushButton(tr("Start trace..."), traceDialog_);
    start->setObjectName("traceStart");
    auto *stop = new QPushButton(tr("Stop trace"), traceDialog_);
    stop->setObjectName("traceStop");
    buttons->addWidget(start);
    buttons->addWidget(stop);
    buttons->addStretch(1);
    l->addLayout(buttons);
    traceStatus_ = new QLabel(tr("Trace inactive (64 MiB limit per session)"), traceDialog_);
    traceStatus_->setObjectName("traceStatus");
    traceStatus_->setWordWrap(true);
    l->addWidget(traceStatus_);
    connect(start, &QPushButton::clicked, this, [this, lo, hi, bank] {
      static const QRegularExpression hex("^[0-9A-Fa-f]{1,4}$");
      const bool valid = hex.match(lo->text()).hasMatch() && hex.match(hi->text()).hasMatch() && lo->text().toUInt(nullptr, 16) <= hi->text().toUInt(nullptr, 16);
      if (!valid) { QMessageBox::information(this, tr("Instruction trace"), tr("Enter an inclusive hex range from 0000 to FFFF.")); return; }
      const bool append = traceDialog_->findChild<QCheckBox *>("traceAppend")->isChecked();
      unsigned flags = 0;
      for (unsigned bit : {1u, 2u, 4u, 8u, 16u, 32u, 64u})
        if (traceDialog_->findChild<QCheckBox *>(QString("traceBit%1").arg(bit))->isChecked()) flags |= bit;
      const QString path = append ? QFileDialog::getOpenFileName(this, tr("Instruction trace"), QString(), tr("Trace text (*.txt);;All files (*)"))
                                  : QFileDialog::getSaveFileName(this, tr("Instruction trace"), QString(), tr("Trace text (*.txt);;All files (*)"));
      if (path.isEmpty()) return;
      if (!startTrace(path, flags, append, bank->currentIndex() - 1, lo->text().toUInt(nullptr, 16), hi->text().toUInt(nullptr, 16)))
        QMessageBox::information(this, tr("Instruction trace"), tr("Cannot start trace. Stop any active trace and check the destination."));
      else { lo->setModified(false); hi->setModified(false); }
    });
    connect(stop, &QPushButton::clicked, this, [this] { stopTrace(); });
    auto *timer = new QTimer(traceDialog_);
    timer->setInterval(500);
    connect(timer, &QTimer::timeout, this, [this] {
      if (traceDialog_->isVisible() && face_->app()) traceStatus_->setText(QString::fromUtf8(npq_trace_status(face_->app())));
    });
    timer->start();
  }
  if (face_->app()) traceStatus_->setText(QString::fromUtf8(npq_trace_status(face_->app())));
  traceDialog_->show();
  traceDialog_->raise();
  return traceDialog_;
}

QString DebuggerWindow::watchWrites(const QString &text) {
  char note[256] = "";
  npq_app *a = face_->app();
  if (a) npq_debug_watch(a, text.toUtf8().constData(), note, sizeof note);
  status_->setText(QString::fromUtf8(note));
  return QString::fromUtf8(note);
}

void DebuggerWindow::setAllRegisters(bool on) {
  if (allRegisters_) allRegisters_->setChecked(on);
  if (allFieldsAction_) { const QSignalBlocker b(allFieldsAction_); allFieldsAction_->setChecked(on); }
}

void DebuggerWindow::buildMenus() {
  menus_ = new QMenuBar(this);
  layout()->setMenuBar(menus_);
  QMenu *run = menus_->addMenu(tr("&Execution"));
  for (int i = 0; i < 6; i++) {
    QAction *a = run->addAction(tr("%1\t%2").arg(tr(kLabels[i]), kKeys[i]));
    connect(a, &QAction::triggered, this, [this, i] { command(i); });
  }
  run->addAction(tr("Step multiple..."), this, [this] { stepMultipleDialog(); });
  QMenu *bp = menus_->addMenu(tr("&Breakpoints"));
  bp->addAction(tr("Toggle at cursor\tF2"), this, [this] { command(NPQ_DB_BREAKPOINT); });
  bp->addAction(tr("Manage breakpoints..."), this, [this] { manageBreakpoints(); });
  eventsMenu_ = bp->addMenu(tr("Stop on"));
  connect(bp, &QMenu::aboutToShow, this, [this] {
    eventsMenu_->clear();
    unsigned avail = options(this, face_->app()).value(0).toUInt();
    for (const auto &e : kEvents) {
      if (!(avail & e.bit)) continue;
      QAction *a = eventsMenu_->addAction(tr(e.name));
      a->setCheckable(true);
      a->setChecked(eventStops(e.bit));
      const unsigned bit = e.bit;
      connect(a, &QAction::triggered, this, [this, bit](bool on) { setEventStops(bit, on); });
    }
    eventsMenu_->menuAction()->setVisible(!eventsMenu_->isEmpty());
  });
  traceMenu_ = menus_->addMenu(tr("&Trace"));
  traceMenu_->addAction(tr("Instruction trace..."), this, [this] { instructionTrace(); });
  traceMenu_->addAction(tr("Last instructions"), this, [this] { if (tabs_) { tabs_->setCurrentWidget(history_); refresh(); } });
  traceMenu_->addAction(tr("Calls and returns"), this, [this] { if (tabs_) { tabs_->setCurrentWidget(transfers_); refresh(); } });
  profileAction_ = traceMenu_->addAction(tr("Start new profile"), this, [this] { toggleProfile(); });
  viewProfileAction_ = traceMenu_->addAction(tr("View profile..."), this, [this] { viewProfile(); });
  connect(traceMenu_, &QMenu::aboutToShow, this, [this] {
    profileAction_->setText(profiling() ? tr("Stop profile") : tr("Start new profile"));
    viewProfileAction_->setEnabled(!profileText().trimmed().isEmpty());
  });
  QMenu *inspect = menus_->addMenu(tr("&Inspect"));
  inspect->addAction(tr("Show program counter"), this, [this] { followPc(); });
  inspect->addAction(tr("Follow selected address"), this, [this] {
    // A line of History or Calls and returns starts with the address it was at: show that instruction in the Code.
    QPlainTextEdit *text = tabs_ && tabs_->currentWidget() == transfers_ ? transfers_ : tabs_ && tabs_->currentWidget() == returns_ ? returns_ : history_;
    const QString line = text->textCursor().block().text();
    static const QRegularExpression address("^(?:[0-9]+[#/])?([0-9A-Fa-f]{3,4})\\b");
    const QRegularExpressionMatch m = address.match(line);
    if (m.hasMatch()) browse(m.captured(1));
    else if (cursor_ >= 0) { origin_ = cursor_; rendered_.clear(); refresh(); }
  });
  setPcAction_ = inspect->addAction(tr("Set PC at cursor"), this, [this] { setPcAtCursor(); });
  allFieldsAction_ = inspect->addAction(tr("Show all CPU register fields"));
  allFieldsAction_->setCheckable(true);
  connect(allFieldsAction_, &QAction::toggled, this, [this](bool on) { allRegisters_->setChecked(on); });
  connect(allRegisters_, &QCheckBox::toggled, this, [this](bool on) { const QSignalBlocker b(allFieldsAction_); allFieldsAction_->setChecked(on); });
  watchAction_ = inspect->addAction(tr("Watch writes..."), this, [this] {
    bool ok = false;
    const QString text = QInputDialog::getText(this, tr("Watch writes"), tr("Watch writes (82CE+2, EDFILE, R52; clear)"), QLineEdit::Normal, QString(), &ok);
    if (ok) watchWrites(text);
  });
  inspect->addSeparator();
  for (const char *tool : {"Stack and Registers...", "Program Memory...", "HP-41 Memory Editor...", "HP-41 ROM Page View..."}) {
    const QString label = tr(tool);
    inspect->addAction(label, this, [this, label] { emit toolRequested(label); });
  }
  connect(inspect, &QMenu::aboutToShow, this, [this] {
    setPcAction_->setEnabled(cursor_ >= 0 && buttons_[0]->isEnabled());
    watchAction_->setVisible(npq_debug_capricorn(face_->app()));   // the HP-75 only
  });
}
}  // namespace npq

namespace npq {
void DebuggerWindow::loadRegisterEdit() {
  QTreeWidgetItem *item = registers_ ? registers_->currentItem() : nullptr;
  char label[64] = "", hex[40] = "";
  int bits = 0;
  npq_app *a = face_->app();
  const bool ok = item && a && npq_debug_edit_read(a, false, qMax(0, chips_->currentIndex()), item->data(0, Qt::UserRole).toInt(), allRegisters_->isChecked(), label, sizeof label, hex, sizeof hex, &bits);
  editLabel_->setText(ok ? QString::fromUtf8(label) : tr("Select a register or RAM word to edit"));
  editValue_->setText(ok ? QString::fromUtf8(hex) : QString());
  editValue_->setEnabled(ok);
  editWrite_->setEnabled(ok);
}
void DebuggerWindow::loadRamEdit() {
  char hex[40] = "";
  npq_app *a = face_->app();
  bool ok = false;
  const unsigned address = ramAddress_->text().toUInt(&ok, 16);
  if (ok && a && !npq_debug_capricorn(a) && npq_debug_edit_read(a, true, 0, int(address), false, nullptr, 0, hex, sizeof hex, nullptr)) ramValue_->setText(QString::fromUtf8(hex));
}
bool DebuggerWindow::writeRegister(int row, const QString &hex) {
  QTreeWidgetItem *item = registers_ && row >= 0 ? registers_->topLevelItem(row) : nullptr;
  npq_app *a = face_->app();
  const bool done = item && a && npq_debug_edit_write(a, false, qMax(0, chips_->currentIndex()), item->data(0, Qt::UserRole).toInt(), allRegisters_->isChecked(), hex.toUtf8().constData());
  note_->setText(done ? tr("Value written") : tr("Write rejected: check the hexadecimal value and register range"));
  if (done) { editValue_->setModified(false); face_->refresh(); refresh(); emit stateChanged(); }
  return done;
}
bool DebuggerWindow::writeRam(unsigned address, const QString &hex) {
  npq_app *a = face_->app();
  const bool done = a && (npq_debug_capricorn(a) ? npq_debug_write_bytes(a, int(address), hex.toUtf8().constData())
                                                  : npq_debug_edit_write(a, true, 0, int(address), false, hex.toUtf8().constData()));
  note_->setText(done ? (a && npq_debug_capricorn(a) ? tr("Bytes written") : tr("Value written")) : tr("Write rejected: hex bytes, into RAM, while stopped"));
  if (done) { ramAddress_->setModified(false); ramValue_->setModified(false); face_->refresh(); refresh(); emit stateChanged(); }
  return done;
}
}  // namespace npq
