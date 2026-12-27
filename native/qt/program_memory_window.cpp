// SPDX-License-Identifier: GPL-2.0-or-later
#include "program_memory_window.h"
#include "face_widget.h"
#include "main_window.h"
#include <QAbstractItemDelegate>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QCompleter>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QStackedWidget>
#include <QTemporaryFile>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QRegularExpression>
#include <memory>
#include <cstring>
#include <vector>

namespace npq {
namespace {
constexpr size_t kLabel = 96;
constexpr qint64 kMaxListing = 262144;
QString utf8(const char *s) { return QString::fromUtf8(s ? s : ""); }
bool isRaw(const QString &path) { return path.endsWith(".raw", Qt::CaseInsensitive); }
}  // namespace

// The editor's fixed-width font, as on Windows: DejaVu Sans Mono, embedded, because it has the symbols the listings use (R⬇, x≠0, ↔) that
// many system fixed fonts lack, so the columns line up. The size is the system fixed font's; the system font is the fallback.
static QFont editorFont() {
  static int family = -2;
  QFont fallback = QFontDatabase::systemFont(QFontDatabase::FixedFont);
  if (family == -2) {
    QFile file(":/dejavu/DejaVuSansMono.ttf");
    family = file.open(QIODevice::ReadOnly) ? QFontDatabase::addApplicationFontFromData(file.readAll()) : -1;
  }
  const QStringList names = family >= 0 ? QFontDatabase::applicationFontFamilies(family) : QStringList();
  if (names.isEmpty()) return fallback;
  QFont font(names.first());
  font.setPointSizeF(fallback.pointSizeF() > 0 ? fallback.pointSizeF() : 10);
  font.setStyleHint(QFont::Monospace);
  return font;
}

ProgramMemoryWindow::ProgramMemoryWindow(FaceWidget *face, QWidget *parent)
    : QDialog(parent), face_(face), pm_(npq_pm_create()) {
  setWindowTitle(tr("Program Memory"));
  setModal(false);
  resize(760, 520);
  const QFont mono = editorFont();

  programLabel_ = new QLabel(tr("Program"), this);
  catalog_ = new QComboBox(this);
  catalog_->setMinimumWidth(220);
  newButton_ = new QPushButton(tr("New..."), this);
  textButton_ = new QPushButton(tr("Edit as Text"), this);
  importButton_ = new QPushButton(tr("Import..."), this);
  exportButton_ = new QPushButton(tr("Export..."), this);
  exportAllButton_ = new QPushButton(tr("Export All..."), this);
  copyButton_ = new QPushButton(tr("Copy"), this);
  pasteButton_ = new QPushButton(tr("Paste"), this);
  reload_ = new QPushButton(tr("&Reload"), this);
  insert_ = new QPushButton(tr("&Insert Step"), this);
  change_ = new QPushButton(tr("&Change Step"), this);
  remove_ = new QPushButton(tr("Re&move Step"), this);
  undo_ = new QPushButton(tr("&Undo"), this);
  redo_ = new QPushButton(tr("Red&o"), this);
  apply_ = new QPushButton(tr("&Apply"), this);
  picker_ = new QComboBox(this);
  picker_->setEditable(true);
  picker_->setInsertPolicy(QComboBox::NoInsert);
  picker_->setMinimumWidth(240);
  status_ = new QLabel(this);
  status_->setWordWrap(true);
  status_->setTextInteractionFlags(Qt::TextSelectableByMouse);

  list_ = new QTreeWidget(this);
  list_->setColumnCount(3);
  list_->setHeaderLabels({tr("Step"), tr("Key code"), tr("Mnemonic")});
  list_->setRootIsDecorated(false);
  QFont steps("Monospace");   // the Program Debugger's
  steps.setStyleHint(QFont::TypeWriter);
  list_->setFont(steps);
  list_->setUniformRowHeights(true);
  list_->setEditTriggers(QAbstractItemView::NoEditTriggers);   // rowDoubleClicked and F2 open the editor; Qt's own would take text nobody reads
  list_->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
  list_->header()->setSectionResizeMode(1, QHeaderView::Interactive);
  list_->setColumnWidth(1, 180);
  list_->header()->setStretchLastSection(true);
  text_ = new QPlainTextEdit(this);
  text_->setFont(mono);
  text_->setLineWrapMode(QPlainTextEdit::NoWrap);
  cancel_ = new QPushButton(tr("Cancel"), this);
  convert_ = new QPushButton(tr("Convert Text to Steps"), this);

  auto *textPage = new QWidget(this);
  auto *textLayout = new QVBoxLayout(textPage);
  textLayout->setContentsMargins(0, 0, 0, 0);
  auto *bar = new QHBoxLayout;
  bar->addWidget(cancel_);
  bar->addWidget(convert_);
  bar->addStretch(1);
  textLayout->addLayout(bar);
  textLayout->addWidget(text_, 1);
  stack_ = new QStackedWidget(this);
  stack_->addWidget(list_);
  stack_->addWidget(textPage);

  auto *top = new QHBoxLayout;
  top->addWidget(programLabel_);
  top->addWidget(catalog_, 1);
  top->addWidget(newButton_);
  auto *transfer = new QHBoxLayout;
  for (QPushButton *b : {textButton_, importButton_, exportButton_, exportAllButton_, copyButton_, pasteButton_})
    transfer->addWidget(b);
  transfer->addStretch(1);
  auto *edit = new QHBoxLayout;
  edit->addWidget(reload_);
  edit->addWidget(picker_, 1);
  for (QPushButton *b : {insert_, change_, remove_, undo_, redo_, apply_}) edit->addWidget(b);
  auto *layout = new QVBoxLayout(this);
  layout->addLayout(top);
  layout->addLayout(transfer);
  layout->addWidget(stack_, 1);
  layout->addLayout(edit);
  layout->addWidget(status_);

  connect(catalog_, &QComboBox::activated, this, [this] { chooseProgram(); });
  connect(newButton_, &QPushButton::clicked, this, &ProgramMemoryWindow::newProgramDialog);
  connect(textButton_, &QPushButton::clicked, this, &ProgramMemoryWindow::showText);
  connect(importButton_, &QPushButton::clicked, this, &ProgramMemoryWindow::importFile);
  connect(exportButton_, &QPushButton::clicked, this, &ProgramMemoryWindow::exportFile);
  connect(exportAllButton_, &QPushButton::clicked, this, &ProgramMemoryWindow::exportAll);
  connect(copyButton_, &QPushButton::clicked, this, &ProgramMemoryWindow::copyListing);
  connect(pasteButton_, &QPushButton::clicked, this, &ProgramMemoryWindow::pasteListing);
  connect(reload_, &QPushButton::clicked, this, [this] { refresh(true); });
  connect(insert_, &QPushButton::clicked, this, &ProgramMemoryWindow::insertStep);
  connect(change_, &QPushButton::clicked, this, &ProgramMemoryWindow::changeStep);
  connect(remove_, &QPushButton::clicked, this, &ProgramMemoryWindow::removeStep);
  connect(undo_, &QPushButton::clicked, this, &ProgramMemoryWindow::undoStep);
  connect(redo_, &QPushButton::clicked, this, &ProgramMemoryWindow::redoStep);
  connect(apply_, &QPushButton::clicked, this, &ProgramMemoryWindow::applySteps);
  connect(cancel_, &QPushButton::clicked, this, &ProgramMemoryWindow::leaveText);
  connect(convert_, &QPushButton::clicked, this, &ProgramMemoryWindow::convertText);
  connect(list_, &QTreeWidget::itemDoubleClicked, this, &ProgramMemoryWindow::rowDoubleClicked);
  connect(list_, &QTreeWidget::itemChanged, this, &ProgramMemoryWindow::codesEdited);
  connect(list_->itemDelegate(), &QAbstractItemDelegate::closeEditor, this, [this] { editingCell_ = false; });   // Esc, or left unchanged
  connect(list_, &QTreeWidget::itemSelectionChanged, this, [this] { updateButtons(); });
  updateButtons();
}

ProgramMemoryWindow::~ProgramMemoryWindow() { npq_pm_destroy(pm_); }

npq_app *ProgramMemoryWindow::app() const { return face_->app(); }
bool ProgramMemoryWindow::hp41() const { return app() && npq_pm_kind(app()) == NPQ_PM_HP41; }
bool ProgramMemoryWindow::textMode() const { return stack_->currentIndex() == 1; }
int ProgramMemoryWindow::rowCount() const { return npq_pm_rows(pm_); }
QString ProgramMemoryWindow::rowCodes(int row) const { return utf8(npq_pm_row_codes(pm_, row)); }
QString ProgramMemoryWindow::status() const { return status_->text(); }
int ProgramMemoryWindow::choiceCount() const { return npq_pm_choices(pm_); }
void ProgramMemoryWindow::setStatus(const QString &text) { status_->setText(text); }

bool ProgramMemoryWindow::hasEdits() const {
  return editingCell_ || picker_->lineEdit()->isModified() || (textMode() && text_->document()->isModified()) || npq_pm_has_edits(pm_);
}

void ProgramMemoryWindow::calculatorChanged() {
  const bool discarded = hasEdits();
  editingCell_ = draftItem_ = false;
  text_->clear();
  { const QSignalBlocker block(catalog_); catalog_->clear(); }
  if (!isVisible()) {
    // Release the old editor without keying through the new calculator's
    // program memory until the user actually opens this tool.
    ready_ = false;
    picker_->lineEdit()->setModified(false);
    npq_pm_reset(pm_);
    return;
  }
  refresh(true);
  if (discarded && ready_) setStatus(tr("Program memory changed; the unapplied edits were discarded."));
}

void ProgramMemoryWindow::refresh(bool discard) {
  if (property("earlierTitle").isValid()) return;   // read-only draft of a previous LP calculator
  if (!discard && hasEdits()) return;
  changedUnderDraft_ = false;
  if (!app()) { hide(); return; }
  if (textMode()) leaveText();
  model_ = utf8(npq_model(app()));
  programsRead_ = npq_programs_read(app());
  const int kind = npq_pm_kind(app());
  if (kind == NPQ_PM_HP41 || kind == NPQ_PM_HP95C) fillCatalog(-1);   // the HP-65's memory is one entry: no list
  else viewProgram();
}

void ProgramMemoryWindow::memoryChanged() {
  if (hasEdits()) {
    programsRead_ = npq_programs_read(app());
    changedUnderDraft_ = true;
    apply_->setEnabled(false);
    setStatus(tr("Program memory changed. Copy your edits before choosing Reload."));
    return;
  }
  refresh();
}

bool ProgramMemoryWindow::cardRead() const { return app() && npq_programs_read(app()) != programsRead_; }

void ProgramMemoryWindow::fillCatalog(int index) {
  if (index < 0) index = draftItem_ ? npq_pm_index(pm_) : catalog_->currentIndex();
  draftItem_ = false;
  QSignalBlocker block(catalog_);
  catalog_->clear();
  const size_t count = app() ? npq_pm_catalog(app(), nullptr, 0, 0) : 0;
  std::vector<char> labels(count * kLabel + 1);
  if (count) npq_pm_catalog(app(), labels.data(), kLabel, count);
  for (size_t i = 0; i < count; i++) catalog_->addItem(utf8(labels.data() + i * kLabel));
  if (count) catalog_->setCurrentIndex(index >= 0 && size_t(index) < count ? index : 0);
  viewProgram();
}

void ProgramMemoryWindow::chooseProgram() { viewProgram(); }

void ProgramMemoryWindow::viewProgram() {
  if (!app()) return;
  const int kind = npq_pm_kind(app());
  const bool listed = kind == NPQ_PM_HP41 || kind == NPQ_PM_HP95C;   // the Windows window lists programs for these
  catalog_->setVisible(listed);
  programLabel_->setVisible(listed);
  newButton_->setVisible(kind == NPQ_PM_HP41);
  const int index = listed ? catalog_->currentIndex() : 0;
  ready_ = npq_pm_open(pm_, app(), index < 0 ? 0 : index);
  fillChoices();
  fillRows();
  setStatus(utf8(npq_pm_message(pm_)));
}

void ProgramMemoryWindow::fillChoices() {
  picker_->clear();
  picker_->addItem(tr("Choose an instruction…"));
  for (int i = 0; i < npq_pm_choices(pm_); i++)
    picker_->addItem(QString("%1: %2").arg(utf8(npq_pm_choice_codes(pm_, i)), utf8(npq_pm_choice_label(pm_, i))));
  picker_->setCurrentIndex(0);
  auto *completer = new QCompleter(picker_->model(), picker_);
  completer->setFilterMode(Qt::MatchContains);
  completer->setCaseSensitivity(Qt::CaseInsensitive);
  picker_->setCompleter(completer);
}

int ProgramMemoryWindow::pickedChoice() const {
  int at = picker_->currentIndex();
  const QString typed = picker_->currentText();
  if (at < 0 || picker_->itemText(at) != typed) at = picker_->findText(typed, Qt::MatchFixedString);
  return at - 1;   // item 0 is the prompt
}

void ProgramMemoryWindow::fillRows() {
  QSignalBlocker block(list_);
  list_->clear();
  list_->headerItem()->setText(1, hp41() ? tr("Opcode (hex)") : tr("Key code"));
  for (int i = 0; i < npq_pm_rows(pm_); i++) {
    auto *item = new QTreeWidgetItem(list_, {utf8(npq_pm_row_number(pm_, i)), utf8(npq_pm_row_codes(pm_, i)), utf8(npq_pm_row_label(pm_, i))});
    item->setFlags((item->flags() | Qt::ItemIsEditable) & ~Qt::ItemIsUserCheckable);
  }
  updateButtons();
}

void ProgramMemoryWindow::updateButtons() {
  const bool editing = textMode();
  const bool selected = selectedRow() >= 0;
  const bool undoable = *npq_pm_history_label(pm_, false) != 0, redoable = *npq_pm_history_label(pm_, true) != 0;
  undo_->setEnabled(!editing && undoable);
  redo_->setEnabled(!editing && redoable);
  undo_->setToolTip(undoable ? tr("Undo %1").arg(utf8(npq_pm_history_label(pm_, false))) : tr("Undo"));
  redo_->setToolTip(redoable ? tr("Redo %1").arg(utf8(npq_pm_history_label(pm_, true))) : tr("Redo"));
  change_->setEnabled(!editing && ready_ && selected);
  remove_->setEnabled(!editing && ready_ && selected);
  apply_->setEnabled(!editing && ready_ && !changedUnderDraft_);
  insert_->setEnabled(!editing && ready_);
  picker_->setEnabled(!editing && ready_);
  reload_->setEnabled(!editing);
  textButton_->setEnabled(!editing);
  exportAllButton_->setEnabled(hp41());
  newButton_->setEnabled(!editing && ready_ && !npq_pm_has_edits(pm_));
  if (app() && !catalog_->isHidden()) {
    const QString draft = utf8(npq_pm_new_name(pm_));
    QSignalBlocker block(catalog_);
    if (!draft.isEmpty() && !draftItem_) {
      catalog_->addItem(draft);
      catalog_->setCurrentIndex(catalog_->count() - 1);
      draftItem_ = true;
    } else if (draft.isEmpty() && draftItem_) {
      catalog_->removeItem(catalog_->count() - 1);
      catalog_->setCurrentIndex(npq_pm_index(pm_));
      draftItem_ = false;
    }
    catalog_->setEnabled(!editing && !npq_pm_has_edits(pm_) && catalog_->count() > 0);
  }
}

int ProgramMemoryWindow::selectedRow() const {
  const auto picked = list_->selectedItems();
  if (picked.isEmpty()) return -1;
  const int row = list_->indexOfTopLevelItem(picked.first());
  return row >= 0 && row < npq_pm_rows(pm_) ? row : -1;
}

void ProgramMemoryWindow::updated(bool ok, int row) {
  if (ok) {
    if (row >= npq_pm_rows(pm_)) row = npq_pm_rows(pm_) - 1;
    fillRows();
    if (row >= 0 && row < list_->topLevelItemCount()) {
      list_->setCurrentItem(list_->topLevelItem(row));
      list_->scrollToItem(list_->topLevelItem(row));
    }
  }
  setStatus(utf8(npq_pm_message(pm_)));
}

void ProgramMemoryWindow::insertStep() {
  if (!ready_) return;
  const int choice = pickedChoice();
  if (choice < 0 || choice >= npq_pm_choices(pm_)) { setStatus(tr("Choose an instruction.")); return; }
  int row = selectedRow();
  if (row < 0) row = npq_pm_rows(pm_);
  picker_->lineEdit()->setModified(false);
  updated(npq_pm_edit(pm_, "insert", row, npq_pm_choice_codes(pm_, choice)), row);
}

void ProgramMemoryWindow::changeStep() {
  if (!ready_) return;
  const int choice = pickedChoice(), row = selectedRow();
  if (choice < 0 || choice >= npq_pm_choices(pm_)) { setStatus(tr("Choose an instruction.")); return; }
  if (row < 0) return;
  picker_->lineEdit()->setModified(false);
  updated(npq_pm_edit(pm_, "replace", row, npq_pm_choice_codes(pm_, choice)), row);
}

void ProgramMemoryWindow::removeStep() {
  const int row = selectedRow();
  if (ready_ && row >= 0) updated(npq_pm_edit(pm_, "delete", row, ""), row);
}

// F2 edits the selected step's codes, Ctrl+Z and Ctrl+Y undo and redo, as on Windows (not while a cell or the listing is being edited: those
// have their own undo).
void ProgramMemoryWindow::keyPressEvent(QKeyEvent *e) {
  if (property("earlierTitle").isValid()) return;
  if (e->key() == Qt::Key_Escape && (textMode() || npq_pm_has_edits(pm_))) {   // Esc would close the window and lose them
    setStatus(textMode() ? tr("Choose Convert Text to Steps, or Cancel to leave the text.")
                         : tr("The edits are not applied yet: choose Apply, or Reload to discard them."));
    return;
  }
  if (!ready_ || editingCell_ || textMode()) { QDialog::keyPressEvent(e); return; }
  if (e->key() == Qt::Key_F2 && selectedRow() >= 0 && selectedRow() < npq_pm_rows(pm_)) {
    rowDoubleClicked(list_->topLevelItem(selectedRow()), 1);
    return;
  }
  if ((e->modifiers() & Qt::ControlModifier) && (e->key() == Qt::Key_Z || e->key() == Qt::Key_Y)) {
    if (e->key() == Qt::Key_Z) undoStep(); else redoStep();
    return;
  }
  QDialog::keyPressEvent(e);
}

void ProgramMemoryWindow::undoStep() { updated(npq_pm_history(pm_, false), selectedRow()); }
void ProgramMemoryWindow::redoStep() { updated(npq_pm_history(pm_, true), selectedRow()); }

void ProgramMemoryWindow::applySteps() {
  if (changedUnderDraft_ || property("earlierTitle").isValid()) return;
  if (!app() || !ready_) return;
  QString path;
  std::unique_ptr<QTemporaryFile> snapshot;
  if (npq_pm_kind(app()) == NPQ_PM_NO_CATALOG) {   // a keyboard program: the state is kept to restore if loading fails
    snapshot.reset(new QTemporaryFile(QDir::tempPath() + "/npm-XXXXXX"));
    if (!snapshot->open()) { setStatus(tr("Error: Could not create a recovery snapshot.")); return; }
    path = snapshot->fileName();
    snapshot->close();
    snapshot->setAutoRemove(false);
  }
  const bool ok = npq_pm_apply(pm_, path.toUtf8().constData());
  if (!path.isEmpty() && !npq_pm_snapshot_retained(pm_)) QFile::remove(path);   // a failed load keeps it for recovery
  if (ok && !catalog_->isHidden()) fillCatalog(npq_pm_index(pm_));
  updated(ok, -1);
  if (ok) list_->setFocus();
}

// ---- text ----

void ProgramMemoryWindow::showText() {
  char *text = npq_pm_text(pm_);
  if (!text && hp41() && npq_pm_catalog(app(), nullptr, 0, 0) == 0) text = strdup("");
  if (!text) { setStatus(utf8(npq_pm_unread_message(pm_))); return; }
  text_->setPlainText(utf8(text));
  npq_free(text);
  stack_->setCurrentIndex(1);
  updateButtons();
  if (hp41()) setStatus(tr("Text line \"ABC\", append |-\"ABC\", raw bytes BYTES F2 41 42."));
  text_->setFocus();
}

void ProgramMemoryWindow::leaveText() {
  stack_->setCurrentIndex(0);
  updateButtons();
  list_->setFocus();
}

void ProgramMemoryWindow::convertText() {
  if (!textMode()) return;
  const bool ok = npq_pm_convert(pm_, text_->toPlainText().toUtf8().constData());
  if (ok) leaveText();
  updated(ok, -1);
  if (!ok) showErrors();
}

// Every bad line of the text; the status line holds the first. Not modal to the event loop.
void ProgramMemoryWindow::showErrors() {
  const QString errors = utf8(npq_pm_errors(pm_)).trimmed();
  if (errors.isEmpty()) return;
  auto *box = new QMessageBox(QMessageBox::Warning, tr("Listing errors"), errors, QMessageBox::Ok, this);
  box->setAttribute(Qt::WA_DeleteOnClose);
  box->open();
}

bool ProgramMemoryWindow::editAsText(const QString &text) {
  showText();
  if (!textMode()) return false;
  text_->setPlainText(text);
  convertText();
  return !textMode();
}

QString ProgramMemoryWindow::listing() const {
  char *text = npq_pm_text(pm_);
  const QString s = utf8(text);
  npq_free(text);
  return s;
}

bool ProgramMemoryWindow::importListing(const QString &text) {
  const bool ok = textMode() ? npq_pm_convert(pm_, text.toUtf8().constData()) : npq_pm_import(pm_, text.toUtf8().constData());
  if (ok) leaveText();
  updated(ok, -1);
  if (!ok) showErrors();
  return ok;
}

void ProgramMemoryWindow::copyListing() {
  QString text;
  if (textMode()) text = text_->toPlainText();
  else {
    char *listing = npq_pm_text(pm_);
    if (!listing) { setStatus(utf8(npq_pm_unread_message(pm_))); return; }
    text = utf8(listing);
    npq_free(listing);
  }
  QApplication::clipboard()->setText(text);
  setStatus(tr("Copied the listing."));
}

// A pasted or imported listing takes the place of text typed in Edit as Text: ask first.
bool ProgramMemoryWindow::mayReplaceText() {
  if (!textMode() || !text_->document()->isModified()) return true;
  return QMessageBox::question(this, tr("Program Memory"), tr("This discards the unapplied edits here. Continue?"),
                               QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
}

void ProgramMemoryWindow::pasteListing() {
  const QString text = QApplication::clipboard()->text();
  if (text.isEmpty()) { setStatus(tr("The clipboard text could not be read as a listing.")); return; }
  if (!mayReplaceText()) return;
  const bool ok = npq_pm_convert(pm_, text.toUtf8().constData());
  if (ok) leaveText();
  updated(ok, -1);
  if (!ok) showErrors();
}

// ---- files ----

bool ProgramMemoryWindow::writeFile(const QString &path, const QByteArray &data) {
  QSaveFile file(path);   // written whole or not at all
  return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}

bool ProgramMemoryWindow::rawBlocked() {
  if (!changedUnderDraft_ && !textMode() && !hasEdits()) return false;
  setStatus(tr("Apply or Reload first: a .raw file holds the programs as they are in calculator memory."));
  return true;
}

void ProgramMemoryWindow::importFile() {
  const QString filter = hp41()
      ? tr("Program listings and HP-41 programs (*.lst *.txt *.prog *.raw);;Program listings (*.lst *.txt *.prog);;"
           "HP-41 programs (*.raw);;All files (*)")
      : tr("Program listings (*.txt *.lst *.prog *.10c *.11c *.12c *.15c *.16c *.19c *.25 *.25c *.29c *.33c *.33e "
           "*.34c *.38c *.38e *.55 *.65 *.67 *.95c *.97);;All files (*)");
  const QString path = QFileDialog::getOpenFileName(this, tr("Import"), QString(), filter);
  if (path.isEmpty()) return;
  QFile file(path);
  QByteArray bytes;
  if (file.open(QIODevice::ReadOnly)) bytes = file.read(kMaxListing + 1);
  if (bytes.isEmpty() && file.error() != QFileDevice::NoError) bytes.clear();
  if (!file.isOpen() || file.error() != QFileDevice::NoError) { setStatus(tr("Cannot read the UTF-8 listing.")); return; }
  if (hp41() && isRaw(path)) {
    if (bytes.size() > 8192) { setStatus(tr("The file is too large for HP-41 program memory.")); return; }
    if ((npq_pm_has_edits(pm_) || textMode()) &&
        QMessageBox::question(this, tr("Program Memory"),
                              tr("Importing a .raw file adds its programs to calculator memory and discards the "
                                 "unapplied edits here. Continue?")) != QMessageBox::Yes)
      return;
    const int before = catalog_->count();
    char message[256] = "";
    const bool ok = npq_hp41_import_raw(app(), reinterpret_cast<const unsigned char *>(bytes.constData()),
                                        size_t(bytes.size()), message, sizeof message);
    if (ok) {
      if (textMode()) leaveText();
      const int now = int(npq_pm_catalog(app(), nullptr, 0, 0));
      fillCatalog(now > before ? before : -1);
    }
    setStatus(utf8(message));
    return;
  }
  if (bytes.size() > kMaxListing) { setStatus(tr("Cannot read the UTF-8 listing.")); return; }
  char error[256] = "";
  char *listing = npq_listing_decode(bytes.constData(), size_t(bytes.size()), error, sizeof error);
  if (!listing) { setStatus(utf8(error)); return; }
  if (mayReplaceText()) importListing(utf8(listing));
  npq_free(listing);
}

void ProgramMemoryWindow::exportFile() {
  // What is exported is the steps, or, while Edit as Text is open, the text as typed.
  const bool editing = textMode();
  const QString typed = text_->toPlainText();
  char *text = editing ? strdup(typed.toUtf8().constData()) : npq_pm_export_file(pm_);
  if (!text) { setStatus(utf8(npq_pm_unread_message(pm_))); return; }
  char *listing = editing ? npq_pm_export_edited_text(pm_, text) : text;
  if (!listing) { setStatus(tr("Could not export the listing. Check the edited steps.")); npq_free(text); return; }
  npq_format formats[8];
  const int count = npq_pm_formats(app(), formats, 8);
  QStringList filters;
  for (int i = 0; i < count + (hp41() ? 1 : 0); i++) {
    const QString label = i == count ? tr("HP-41 program") : i ? utf8(formats[i].label) : tr("Nonpareil program listing");
    const QString extension = i == count ? "raw" : utf8(formats[i].extension);
    filters << QString("%1 (*.%2)").arg(label, extension);
  }
  QString suggested;
  if (hp41() && catalog_->currentIndex() >= 0) {
    suggested = catalog_->currentText();
    const int paren = suggested.indexOf(" (");
    if (paren >= 0) suggested.truncate(paren);
    suggested.replace(QRegularExpression("[\\\\/:*?\"<>|\\x00-\\x1f]"), "_");
    if (suggested == ".END.") suggested.clear();
  }
  QString chosenFilter = filters.value(0);
  const QString path = MainWindow::saveName(QFileDialog::getSaveFileName(this, tr("Export"), suggested, filters.join(";;"), &chosenFilter), chosenFilter);
  if (path.isEmpty()) { if (editing) npq_free(listing); npq_free(text); return; }
  const int chosen = int(filters.indexOf(chosenFilter));
  QByteArray data;
  bool done = false;
  if (chosen > 0 && chosen < count && !isRaw(path)) {
    char *other = editing ? npq_pm_export_edited_as(pm_, formats[chosen].id, text) : npq_pm_export_as(pm_, formats[chosen].id);
    if (!other) setStatus(utf8(npq_pm_message(pm_)));
    else {
      if (formats[chosen].utf16) {   // UTF-16LE with a byte order mark
        const QString s = utf8(other);
        data = QByteArray("\xff\xfe", 2) + QByteArray(reinterpret_cast<const char *>(s.utf16()), int(s.size() * 2));
      } else data = QByteArray(other);
      setStatus(writeFile(path, data) ? tr("Saved %1.").arg(QFileInfo(path).fileName()) : tr("Could not export the program."));
      npq_free(other);
    }
    done = true;
  } else if (hp41() && isRaw(path)) {
    if (!rawBlocked()) {
      unsigned char code[8192];
      const int index = catalog_->currentIndex();
      const size_t n = index < 0 ? 0 : npq_hp41_program_bytes(app(), size_t(index), code, sizeof code);
      if (!n) setStatus(tr("This program cannot be written as .raw."));
      else setStatus(writeFile(path, QByteArray(reinterpret_cast<const char *>(code), int(n)))
                         ? tr("Saved %1.").arg(QFileInfo(path).fileName()) : tr("Could not export the program."));
    }
    done = true;
  }
  if (!done)
    setStatus(writeFile(path, QByteArray(listing)) ? tr("Saved %1.").arg(QFileInfo(path).fileName())
                                                   : tr("Could not export the listing."));
  if (editing) npq_free(listing);
  npq_free(text);
}

void ProgramMemoryWindow::exportAll() {
  if (!hp41() || rawBlocked()) return;
  unsigned char code[8192];
  const size_t n = npq_hp41_all_program_bytes(app(), code, sizeof code);
  if (!n) { setStatus(tr("No HP-41 programs to export.")); return; }
  QString path = QFileDialog::getSaveFileName(this, tr("Export All"), "programs.raw", tr("HP-41 programs (*.raw)"));
  if (path.isEmpty()) return;
  if (!isRaw(path)) {
    path += ".raw";
    if (!MainWindow::mayReplace(path)) return;
  }
  setStatus(writeFile(path, QByteArray(reinterpret_cast<const char *>(code), int(n)))
                ? tr("Saved %1.").arg(QFileInfo(path).fileName()) : tr("Could not export the programs."));
}

// ---- new program and cell editing ----

bool ProgramMemoryWindow::newProgram(const QString &name, QString *error) {
  const bool ok = npq_pm_new_program(pm_, name.isEmpty() ? nullptr : name.toUtf8().constData());
  if (ok) updated(true, 1);
  else if (error) *error = utf8(npq_pm_message(pm_));
  return ok;
}

void ProgramMemoryWindow::newProgramDialog() {
  QDialog dialog(this);
  dialog.setWindowTitle(tr("New Program"));
  auto *layout = new QVBoxLayout(&dialog);
  layout->addWidget(new QLabel(tr("Program name (optional)")));
  auto *name = new QLineEdit;
  layout->addWidget(name);
  auto *problem = new QLabel;
  problem->setWordWrap(true);
  problem->setMinimumHeight(40);
  layout->addWidget(problem);
  auto *buttons = new QDialogButtonBox;
  buttons->addButton(tr("Create"), QDialogButtonBox::AcceptRole);
  buttons->addButton(QDialogButtonBox::Cancel);
  layout->addWidget(buttons);
  connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
    QString error;
    if (newProgram(name->text(), &error)) dialog.accept();
    else problem->setText(error);
  });
  if (dialog.exec() == QDialog::Accepted) picker_->setCurrentIndex(0);
}

void ProgramMemoryWindow::rowDoubleClicked(QTreeWidgetItem *item, int column) {
  const int row = list_->indexOfTopLevelItem(item);
  if (!ready_ || row < 0 || row >= npq_pm_rows(pm_)) return;
  if (column == 1) {
    editingCell_ = true;
    list_->editItem(item, 1);
    return;
  }
  if (column != 2) return;
  // The instruction of the step: filter the instructions as you type, pick one (on the HP-41 a typed name is a text line).
  QDialog dialog(this);
  dialog.setWindowTitle(tr("Instruction"));
  auto *layout = new QVBoxLayout(&dialog);
  auto *filter = new QLineEdit;
  filter->setPlaceholderText(tr("Type to filter"));
  auto *choices = new QListWidget;
  layout->addWidget(filter);
  layout->addWidget(choices);
  for (int i = 0; i < npq_pm_choices(pm_); i++) {
    auto *entry = new QListWidgetItem(QString("%1: %2").arg(utf8(npq_pm_choice_codes(pm_, i)), utf8(npq_pm_choice_label(pm_, i))), choices);
    entry->setData(Qt::UserRole, i);
  }
  auto refilter = [&] {
    for (int i = 0; i < choices->count(); i++)
      choices->item(i)->setHidden(!choices->item(i)->text().contains(filter->text(), Qt::CaseInsensitive));
    for (int i = 0; i < choices->count(); i++)
      if (!choices->item(i)->isHidden()) { choices->setCurrentRow(i); break; }
  };
  connect(filter, &QLineEdit::textChanged, &dialog, refilter);
  connect(choices, &QListWidget::itemDoubleClicked, &dialog, &QDialog::accept);
  connect(filter, &QLineEdit::returnPressed, &dialog, &QDialog::accept);
  auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
  connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
  layout->addWidget(buttons);
  refilter();
  if (dialog.exec() != QDialog::Accepted) return;
  QListWidgetItem *chosen = choices->currentItem();
  if (chosen && !chosen->isHidden()) {
    updated(npq_pm_edit(pm_, "replace", row, npq_pm_choice_codes(pm_, chosen->data(Qt::UserRole).toInt())), row);
  } else if (hp41() && !filter->text().isEmpty()) {
    updated(npq_pm_edit(pm_, "replace", row, ("=" + filter->text()).toUtf8().constData()), row);
  } else {
    setStatus(tr("Choose an instruction from the filtered list."));
  }
}

void ProgramMemoryWindow::codesEdited(QTreeWidgetItem *item, int column) {
  if (!editingCell_ || column != 1) return;
  editingCell_ = false;
  const int row = list_->indexOfTopLevelItem(item);
  if (row < 0 || row >= npq_pm_rows(pm_)) return;
  const QString value = item->text(1);
  if (value == rowCodes(row)) return;
  updated(npq_pm_edit(pm_, "replace", row, value.toUtf8().constData()), row);
  if (!status().isEmpty() && status().startsWith("Error")) fillRows();   // show the steps as they are again
}

// ---- for the tests ----

bool ProgramMemoryWindow::insertChoice(int choice, int row) {
  picker_->setCurrentIndex(choice + 1);
  const int before = rowCount();
  if (row >= 0 && row < list_->topLevelItemCount()) list_->setCurrentItem(list_->topLevelItem(row));
  else list_->clearSelection();
  insertStep();
  return rowCount() == before + 1;
}
bool ProgramMemoryWindow::changeChoice(int choice, int row) {
  picker_->setCurrentIndex(choice + 1);
  if (row < 0 || row >= list_->topLevelItemCount()) return false;
  list_->setCurrentItem(list_->topLevelItem(row));
  changeStep();
  return true;
}
bool ProgramMemoryWindow::removeRow(int row) {
  const int before = rowCount();
  if (row < 0 || row >= list_->topLevelItemCount()) return false;
  list_->setCurrentItem(list_->topLevelItem(row));
  removeStep();
  return rowCount() == before - 1;
}
bool ProgramMemoryWindow::undo() { undoStep(); return true; }
bool ProgramMemoryWindow::redo() { redoStep(); return true; }
bool ProgramMemoryWindow::apply() { applySteps(); return !status().startsWith("Error"); }
}  // namespace npq
