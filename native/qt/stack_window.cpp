// SPDX-License-Identifier: GPL-2.0-or-later
#include "settings.h"
#include "stack_window.h"
#include "face_widget.h"
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QFontDatabase>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QTableWidget>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <cstdlib>

namespace npq {
namespace {
QString utf8(const char *s) { return QString::fromUtf8(s ? s : ""); }
}  // namespace

StackWindow::StackWindow(FaceWidget *face, QWidget *parent) : QDialog(parent), face_(face) {
  setWindowTitle(tr("Stack and Registers"));
  setModal(false);
  resize(420, 520);
  editMode_ = settings().value("stack/editMode", false).toBool();
  layout_ = new QVBoxLayout(this);
  timer_.setInterval(100);
  connect(&timer_, &QTimer::timeout, this, &StackWindow::refresh);
}

npq_app *StackWindow::app() const { return face_->app(); }
void StackWindow::showEvent(QShowEvent *e) { QDialog::showEvent(e); refresh(); timer_.start(); }
void StackWindow::hideEvent(QHideEvent *e) { timer_.stop(); QDialog::hideEvent(e); }

bool StackWindow::hasEdits() const {
  for (const auto &row : stack_) if (row.dirty) return true;
  return registerDirty_ || cellDirty_;
}

void StackWindow::calculatorChanged() {
  report_.clear();
  for (auto &row : stack_) row.dirty = false;
  registerDirty_ = cellDirty_ = false;
  signature_.clear();
  if (isVisible()) refresh();
}

void StackWindow::refresh() {
  if (property("earlierTitle").isValid()) return;   // read-only draft of a previous LP calculator
  if (!app() || npq_is_hp75_calculator(app())) {   // no calculator (or none with a stack): nothing to show
    if (isVisible()) hide();
    return;
  }
  char *fields = npq_reg_fields(app());
  if (!fields) return;
  if (report_ == fields) { npq_free(fields); return; }
  char *mask = npq_reg_writable(app());
  applyReport(QByteArray(fields), QByteArray(mask ? mask : ""));
  npq_free(fields);
  npq_free(mask);
}

void StackWindow::reread() {
  report_.clear();
  refresh();
}

void StackWindow::error(const QString &text) { QMessageBox::critical(this, tr("Stack and Registers"), text); }

// ---- the report ----

void StackWindow::applyReport(const QByteArray &fields, const QByteArray &mask) {
  QVector<Record> records;
  int n = 0;
  for (const QByteArray &line : fields.split('\n')) {
    if (line.isEmpty()) continue;
    const QList<QByteArray> parts = line.split('\t');
    if (parts.size() < 3) { n++; continue; }
    records.append({QChar(parts[0].at(0)), QString::fromUtf8(parts[1]), QString::fromUtf8(line.mid(parts[0].size() + parts[1].size() + 2)),
                    n < mask.size() && mask.at(n) == '1'});
    n++;
  }
  // What the window is built from: the number of each kind of record and the shape of each matrix.
  QString signature;
  int stack = 0, flags = 0;
  for (const Record &r : records) {
    if (r.kind == 'S') stack++;
    else if (r.kind == 'F') { flags++; if (flags == 1) signature += "f" + r.label; if (r.label.size() > 1) signature += "g"; }
    else if (r.kind == 'R' && !signature.contains("r")) signature += "r";
    else if (r.kind == 'N') signature += "n";
    else if (r.kind == 'M') signature += "m" + r.label;
    else if (r.kind == 'E') signature += "e";
  }
  signature += QString("s%1f%2").arg(stack).arg(flags);
  if (signature != signature_ || !body_) {
    // Rebuilding deletes the fields. Defer a layout change until edits
    // are settled. An approved replacement clears signature_ first.
    if (!signature_.isEmpty() && hasEdits()) return;
    signature_ = signature;
    rebuild(records);
  }
  update(records);
  report_ = fields;
}

void StackWindow::rebuild(const QVector<Record> &records) {
  delete body_;
  stack_.clear();
  flags_.clear();
  matrices_.clear();
  registers_ = nullptr; registerEdit_ = cellEdit_ = nullptr; registerSet_ = cellSet_ = cellUndo_ = nullptr;
  matrixPick_ = nullptr; grid_ = nullptr; cellName_ = nullptr; copy_ = nullptr; editBox_ = nullptr; note_ = nullptr;
  registerDirty_ = cellDirty_ = false;
  body_ = new QWidget(this);
  layout_->addWidget(body_);
  // The stack and flags in the left column, the registers (and the matrices) in the right one, as on Windows.
  auto *outer = new QHBoxLayout(body_);
  outer->setContentsMargins(0, 0, 0, 0);
  auto *column = new QVBoxLayout;
  column->setContentsMargins(0, 0, 0, 0);
  auto *right = new QVBoxLayout;
  right->setContentsMargins(0, 0, 0, 0);
  outer->addLayout(column);
  outer->addLayout(right, 1);
  const QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);

  auto *top = new QHBoxLayout;
  copy_ = new QPushButton(tr("Copy to Clipboard"), body_);
  editBox_ = new QCheckBox(tr("Edit Mode"), body_);
  editBox_->setChecked(editMode_);
  top->addWidget(copy_);
  top->addWidget(editBox_);
  top->addStretch(1);
  column->addLayout(top);
  connect(copy_, &QPushButton::clicked, this, [this] {
    char *text = app() ? npq_reg_clipboard(app()) : nullptr;
    if (!text) { error(tr("Could not copy to the clipboard.")); return; }
    QApplication::clipboard()->setText(utf8(text));
    npq_free(text);
  });
  connect(editBox_, &QCheckBox::clicked, this, [this](bool on) { setEditMode(on); });

  auto *rows = new QGridLayout;
  QString note;
  QVector<const Record *> flagRecords;
  bool grid = false;
  for (const Record &r : records) {
    if (r.kind == 'S' && stack_.size() < 16) {   // the HP-15C in complex mode has ten rows
      StackRow row;
      row.label = r.label;
      row.writable = r.writable;
      const int at = stack_.size();
      auto *label = new QLabel(r.label, body_);
      row.edit = new QLineEdit(body_);
      row.edit->setFont(mono);
      row.undo = new QPushButton(tr("Undo"), body_);
      row.set = new QPushButton(tr("Set"), body_);
      rows->addWidget(label, at, 0);
      rows->addWidget(row.edit, at, 1);
      rows->addWidget(row.undo, at, 2);
      rows->addWidget(row.set, at, 3);
      stack_.append(row);
      connect(row.edit, &QLineEdit::textEdited, this, [this, at] {
        if (updating_) return;
        stack_[at].dirty = true;
        stack_[at].undo->setEnabled(true);
      });
      connect(row.edit, &QLineEdit::returnPressed, this, [this, at] { {
        const QString message = setRecord('S', stack_[at].label, stack_[at].edit->text());
        if (!message.isEmpty()) error(message); else { stack_[at].dirty = false; stack_[at].undo->setEnabled(false); reread(); } } });
      connect(row.set, &QPushButton::clicked, this, [this, at] {
        const QString message = setRecord('S', stack_[at].label, stack_[at].edit->text());
        if (!message.isEmpty()) error(message); else { stack_[at].dirty = false; stack_[at].undo->setEnabled(false); reread(); } });
      connect(row.undo, &QPushButton::clicked, this, [this, at] { stack_[at].dirty = false; stack_[at].undo->setEnabled(false); reread(); });
    } else if (r.kind == 'F') {
      flagRecords.append(&r);
      if (r.label.size() > 1) grid = true;   // two-digit HP-41 flag labels
    } else if (r.kind == 'N') {
      note = r.value;
    }
  }
  column->addLayout(rows);
  if (!note.isEmpty()) {
    note_ = new QLabel(note, body_);
    note_->setWordWrap(true);
    column->addWidget(note_);
  }
  if (!flagRecords.isEmpty()) {
    auto *box = new QGroupBox(tr("Flags"), body_);
    auto *flagGrid = new QGridLayout(box);
    flagGrid->setSpacing(2);
    for (int i = 0; i < flagRecords.size(); i++) {
      const Record &r = *flagRecords[i];
      Flag flag;
      flag.label = r.label;
      flag.writable = r.writable;
      flag.box = new QCheckBox(grid ? QString() : r.label, box);
      flag.box->setAccessibleName(grid ? tr("Flag %1").arg(r.label) : r.label);
      char purpose[640];
      if (app() && npq_flag_tip(app(), r.label.toUtf8().constData(), purpose, sizeof purpose)) flag.box->setToolTip(utf8(purpose));
      flag.box->setEnabled(r.writable);
      if (grid) {
        const int number = r.label.toInt();
        if (number < 10 || i == 0) {}   // headers below
        flagGrid->addWidget(flag.box, 1 + number / 10, 1 + number % 10);
      } else {
        flagGrid->addWidget(flag.box, i / 10, i % 10);
      }
      flags_.append(flag);
      connect(flag.box, &QCheckBox::clicked, this, [this, i](bool checked) { flagClicked(i, checked); });
    }
    if (grid) {
      for (int c = 0; c < 10; c++) { auto *h = new QLabel(QString::number(c), box); h->setAlignment(Qt::AlignCenter); flagGrid->addWidget(h, 0, 1 + c); }
      int last = 0;
      for (const Flag &f : flags_) last = std::max(last, f.label.toInt());
      for (int row = 0; row <= last / 10; row++) flagGrid->addWidget(new QLabel(QString("%1").arg(row * 10, 2, 10, QChar('0')), box), 1 + row, 0);
    }
    column->addWidget(box);
  }
  column->addStretch(1);
  bool storage = false, matrix = false;
  for (const Record &r : records) { storage |= r.kind == 'R'; matrix |= r.kind == 'M'; }
  if (storage) {
    auto *title = new QLabel(tr("Registers"), body_);
    registers_ = new QTreeWidget(body_);
    registers_->setColumnCount(2);
    registers_->setHeaderHidden(true);
    registers_->setRootIsDecorated(false);
    registers_->setFont(mono);
    registers_->setMinimumHeight(120);
    registerEdit_ = new QLineEdit(body_);
    registerEdit_->setFont(mono);
    registerEdit_->setPlaceholderText(tr("Select a register"));
    registerSet_ = new QPushButton(tr("Set"), body_);
    auto *editRow = new QHBoxLayout;
    editRow->addWidget(registerEdit_, 1);
    editRow->addWidget(registerSet_);
    right->addWidget(title);
    right->addWidget(registers_, 1);
    right->addLayout(editRow);
    connect(registers_, &QTreeWidget::itemSelectionChanged, this, [this] { if (!updating_) { registerDirty_ = false; registerSelected(); } });
    connect(registerEdit_, &QLineEdit::textEdited, this, [this] { if (!updating_) registerDirty_ = true; });
    auto setRegisterRow = [this] {
      const auto picked = registers_->selectedItems();
      if (picked.isEmpty() || !editMode_) return;
      const QString message = setRecord('R', picked.first()->text(0), registerEdit_->text());
      if (!message.isEmpty()) error(message); else { registerDirty_ = false; reread(); }
    };
    connect(registerSet_, &QPushButton::clicked, this, setRegisterRow);
    connect(registerEdit_, &QLineEdit::returnPressed, this, setRegisterRow);
  }
  if (matrix) {
    auto *title = new QLabel(tr("Matrices"), body_);
    matrixPick_ = new QComboBox(body_);
    grid_ = new QTableWidget(body_);
    grid_->setFont(mono);
    grid_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    grid_->setSelectionMode(QAbstractItemView::SingleSelection);
    grid_->setMinimumHeight(140);
    cellName_ = new QLabel(tr("Element"), body_);
    cellEdit_ = new QLineEdit(body_);
    cellEdit_->setFont(mono);
    cellSet_ = new QPushButton(tr("Set"), body_);
    cellUndo_ = new QPushButton(tr("Undo"), body_);
    auto *cellRow = new QHBoxLayout;
    cellRow->addWidget(cellName_);
    cellRow->addWidget(cellEdit_, 1);
    cellRow->addWidget(cellUndo_);
    cellRow->addWidget(cellSet_);
    right->addWidget(title);
    right->addWidget(matrixPick_);
    right->addWidget(grid_, 1);
    right->addLayout(cellRow);
    connect(matrixPick_, &QComboBox::currentIndexChanged, this, [this] { if (!updating_) showMatrix(); });
    connect(grid_, &QTableWidget::currentCellChanged, this, [this] { cellDirty_ = false; cellSelected(); });
    connect(cellEdit_, &QLineEdit::textEdited, this, [this] { if (!updating_) { cellDirty_ = true; cellUndo_->setEnabled(true); } });
    auto setCell = [this] {
      if (!editMode_ || !grid_->currentItem()) return;
      const QString label = grid_->currentItem()->data(Qt::UserRole).toString();
      const QString message = setRecord('E', label, cellEdit_->text());
      if (!message.isEmpty()) error(message); else { cellDirty_ = false; reread(); }
    };
    connect(cellSet_, &QPushButton::clicked, this, setCell);
    connect(cellEdit_, &QLineEdit::returnPressed, this, setCell);
    connect(cellUndo_, &QPushButton::clicked, this, [this] { cellDirty_ = false; reread(); });
  }
  applyEditMode();
  body_->show();   // built after the window may already be on screen: show it with everything in it
}

void StackWindow::update(const QVector<Record> &records) {
  updating_ = true;
  int stack = 0, flag = 0, record = 0;
  QVector<const Record *> storage;
  matrices_.clear();
  for (const Record &r : records) {
    record++;
    if (r.kind == 'S' && stack < stack_.size()) {
      StackRow &row = stack_[stack++];
      if (row.writable != r.writable) { row.writable = r.writable; }   // the HP-41's X is the display during entry
      row.set->setEnabled(r.writable);
      row.edit->setReadOnly(!(r.writable && editMode_));
      if (!row.dirty && row.edit->text() != r.value) row.edit->setText(r.value);
    } else if (r.kind == 'F' && flag < flags_.size()) {
      flags_[flag++].box->setChecked(r.value == "1");
    } else if (r.kind == 'R') {
      storage.append(&r);
    } else if (r.kind == 'M') {
      Matrix m;
      m.columns = r.label.toInt();
      m.title = r.value;
      matrices_.append(m);
    } else if (r.kind == 'E' && !matrices_.isEmpty()) {
      matrices_.last().cells.append(r);
    } else if (r.kind == 'N' && note_) {
      note_->setText(r.value);
    }
  }
  if (registers_) {
    // The list changes only when a register did: the selection and the scroll position stay.
    bool same = registers_->topLevelItemCount() == storage.size();
    for (int i = 0; same && i < storage.size(); i++)
      same = registers_->topLevelItem(i)->text(0) == storage[i]->label && registers_->topLevelItem(i)->text(1) == storage[i]->value;
    if (!same) {
      const int current = registers_->indexOfTopLevelItem(registers_->currentItem());
      const int top = registers_->verticalScrollBar()->value();
      registers_->clear();
      registerLabels_.clear();
      registerWritable_.clear();
      for (const Record *r : storage) {
        new QTreeWidgetItem(registers_, {r->label, r->value});
        registerLabels_ << r->label;
        registerWritable_ << r->writable;
      }
      registers_->resizeColumnToContents(0);
      registers_->resizeColumnToContents(1);
      if (current >= 0 && current < registers_->topLevelItemCount()) registers_->setCurrentItem(registers_->topLevelItem(current));
      registers_->verticalScrollBar()->setValue(top);
      registerSelected();
    }
  }
  if (matrixPick_) {
    const int was = matrixPick_->currentIndex();
    matrixPick_->clear();
    for (const Matrix &m : matrices_) matrixPick_->addItem(m.title);
    matrixPick_->setVisible(!matrices_.isEmpty());
    matrixPick_->setCurrentIndex(was >= 0 && was < matrices_.size() ? was : 0);
    showMatrix();
  }
  updating_ = false;
}

void StackWindow::registerSelected() {
  if (!registerEdit_) return;
  const auto picked = registers_->selectedItems();
  const bool had = updating_;
  updating_ = true;
  if (!registerDirty_) {
    const QString value = picked.isEmpty() ? QString() : picked.first()->text(1);
    if (registerEdit_->text() != value) registerEdit_->setText(value);
  }
  updating_ = had;
  const int at = picked.isEmpty() ? -1 : registers_->indexOfTopLevelItem(picked.first());
  const bool writable = editMode_ && at >= 0 && at < registerWritable_.size() && registerWritable_[at];
  registerEdit_->setReadOnly(!writable);
  registerSet_->setEnabled(writable);
  if (editMode_ && !picked.isEmpty() && !registerDirty_) registerEdit_->selectAll();
}

void StackWindow::showMatrix() {
  if (!grid_) return;
  const int m = matrixPick_->currentIndex();
  if (m < 0 || m >= matrices_.size()) { grid_->setRowCount(0); grid_->setColumnCount(0); return; }
  const Matrix &matrix = matrices_[m];
  const int columns = std::max(1, matrix.columns), rows = (matrix.cells.size() + columns - 1) / columns;
  const int row = grid_->currentRow(), col = grid_->currentColumn();
  const bool had = updating_;
  updating_ = true;
  grid_->clear();
  grid_->setColumnCount(columns);
  grid_->setRowCount(rows);
  QStringList heads, lines;
  for (int c = 0; c < columns; c++) heads << QString::number(c + 1);
  for (int r = 0; r < rows; r++) lines << QString::number(r + 1);
  grid_->setHorizontalHeaderLabels(heads);
  grid_->setVerticalHeaderLabels(lines);
  for (int i = 0; i < matrix.cells.size(); i++) {
    auto *item = new QTableWidgetItem(matrix.cells[i].value);
    item->setData(Qt::UserRole, matrix.cells[i].label);
    item->setData(Qt::UserRole + 1, matrix.cells[i].writable);
    item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    grid_->setItem(i / columns, i % columns, item);
  }
  grid_->resizeColumnsToContents();
  if (row >= 0 && col >= 0 && row < rows && col < columns) grid_->setCurrentCell(row, col);
  updating_ = had;
  cellSelected();
}

void StackWindow::cellSelected() {
  if (!grid_) return;
  QTableWidgetItem *item = grid_->currentItem();
  const bool had = updating_;
  updating_ = true;
  cellName_->setText(item ? item->data(Qt::UserRole).toString() : tr("Element"));
  if (!cellDirty_) cellEdit_->setText(item ? item->text() : QString());
  updating_ = had;
  const bool writable = editMode_ && item && item->data(Qt::UserRole + 1).toBool();
  cellEdit_->setReadOnly(!writable);
  cellSet_->setEnabled(writable);
  cellUndo_->setEnabled(cellDirty_);
}

// ---- editing ----

void StackWindow::setEditMode(bool on) {
  editMode_ = on;
  settings().setValue("stack/editMode", on);
  if (editBox_) editBox_->setChecked(on);
  if (!on) { registerDirty_ = cellDirty_ = false; for (StackRow &r : stack_) r.dirty = false; }
  applyEditMode();
  reread();
}

void StackWindow::applyEditMode() {
  for (StackRow &r : stack_) {
    r.edit->setReadOnly(!(editMode_ && r.writable));
    const bool shown = editMode_ && r.label != "Alpha";
    r.undo->setVisible(shown);
    r.set->setVisible(shown);
    r.undo->setEnabled(r.dirty);
  }
  if (registerEdit_) { registerEdit_->setVisible(editMode_); registerSet_->setVisible(editMode_); registerSelected(); }
  if (cellEdit_) {
    cellName_->setVisible(editMode_); cellEdit_->setVisible(editMode_); cellSet_->setVisible(editMode_); cellUndo_->setVisible(editMode_);
    cellSelected();
  }
}

QString StackWindow::setRecord(char kind, const QString &label, const QString &text) {
  if (!app() || !editMode_) return tr("Edit Mode is off.");
  char message[256] = "";
  if (npq_reg_set(app(), kind, label.toUtf8().constData(), text.toUtf8().constData(), message, sizeof message)) return QString();
  return utf8(message[0] ? message : "The value was not accepted.");
}

void StackWindow::flagClicked(int index, bool checked) {
  Flag &flag = flags_[index];
  if (!app() || !flag.writable) { reread(); return; }
  char question[1024];
  if (npq_flag_question(app(), flag.label.toUtf8().constData(), checked, question, sizeof question) &&
      QMessageBox::question(this, tr("Stack and Registers"), utf8(question), QMessageBox::Yes | QMessageBox::No,
                            QMessageBox::No) != QMessageBox::Yes) {
    reread();
    return;
  }
  char message[256] = "";
  if (!npq_reg_set(app(), 'F', flag.label.toUtf8().constData(), checked ? "1" : "0", message, sizeof message)) error(utf8(message));
  reread();
}

// ---- for the tests ----

QString StackWindow::stackValue(const QString &label) const {
  for (const StackRow &r : stack_) if (r.label == label) return r.edit->text();
  return QString();
}
QStringList StackWindow::stackLabels() const { QStringList l; for (const StackRow &r : stack_) l << r.label; return l; }
int StackWindow::flagCount() const { return flags_.size(); }
bool StackWindow::flagChecked(const QString &label) const {
  for (const Flag &f : flags_) if (f.label == label) return f.box->isChecked();
  return false;
}
int StackWindow::registerCount() const { return registers_ ? registers_->topLevelItemCount() : 0; }
QString StackWindow::registerValue(const QString &label) const {
  for (int i = 0; registers_ && i < registers_->topLevelItemCount(); i++)
    if (registers_->topLevelItem(i)->text(0) == label) return registers_->topLevelItem(i)->text(1);
  return QString();
}
int StackWindow::matrixCount() const { return matrices_.size(); }
QString StackWindow::matrixLabel(int matrix, int row, int column) const {
  if (matrix < 0 || matrix >= matrices_.size()) return QString();
  const int at = row * matrices_[matrix].columns + column;
  return at >= 0 && at < matrices_[matrix].cells.size() ? matrices_[matrix].cells[at].label : QString();
}
QString StackWindow::matrixCell(int matrix, int row, int column) const {
  if (matrix < 0 || matrix >= matrices_.size()) return QString();
  const int at = row * matrices_[matrix].columns + column;
  return at >= 0 && at < matrices_[matrix].cells.size() ? matrices_[matrix].cells[at].value : QString();
}
QString StackWindow::setStack(const QString &label, const QString &text) {
  const QString message = setRecord('S', label, text);
  if (message.isEmpty()) reread();
  return message;
}
QString StackWindow::setRegister(const QString &label, const QString &text) {
  const QString message = setRecord('R', label, text);
  if (message.isEmpty()) reread();
  return message;
}
QString StackWindow::setFlag(const QString &label, bool on) {
  if (!app()) return tr("No calculator.");
  char message[256] = "";
  const bool ok = npq_reg_set(app(), 'F', label.toUtf8().constData(), on ? "1" : "0", message, sizeof message);
  reread();
  return ok ? QString() : utf8(message);
}
QString StackWindow::setElement(int matrix, int row, int column, const QString &text) {
  const QString message = setRecord('E', matrixLabel(matrix, row, column), text);
  if (message.isEmpty()) reread();
  return message;
}
QString StackWindow::clipboardText() const {
  char *text = app() ? npq_reg_clipboard(app()) : nullptr;
  const QString s = utf8(text);
  npq_free(text);
  return s;
}
}  // namespace npq

namespace npq {
int StackWindow::registersGapRight() const {
  if (!registers_ || stack_.isEmpty() || !stack_.first().edit) return -100000;
  const QWidget *edit = stack_.first().edit;
  const int stackRight = edit->mapTo(const_cast<StackWindow *>(this), QPoint(edit->width(), 0)).x();
  return registers_->mapTo(const_cast<StackWindow *>(this), QPoint(0, 0)).x() - stackRight;
}
}  // namespace npq
