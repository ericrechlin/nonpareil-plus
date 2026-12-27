// SPDX-License-Identifier: GPL-2.0-or-later
#include "program_library_window.h"
#include "face_widget.h"
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QSplitter>
#include <QVBoxLayout>

namespace npq {
ProgramLibraryWindow::ProgramLibraryWindow(FaceWidget *face, const QString &root, QWidget *parent) : QDialog(parent), face_(face) {
  setWindowTitle(tr("Program Library"));
  resize(740, 560);
  auto *layout = new QVBoxLayout(this);
  auto *top = new QHBoxLayout;
  top->addWidget(new QLabel(tr("Book:"), this));
  books_ = new QComboBox(this);
  top->addWidget(books_, 1);
  layout->addLayout(top);
  all_ = new QCheckBox(tr("Show programs for all models"), this);
  layout->addWidget(all_);
  tree_ = new QTreeWidget(this);
  tree_->setColumnCount(3);
  tree_->setHeaderLabels({tr("Program"), tr("Size"), tr("Page")});
  tree_->setRootIsDecorated(false);
  tree_->setSelectionMode(QAbstractItemView::SingleSelection);
  tree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
  info_ = new QPlainTextEdit(this);
  info_->setReadOnly(true);
  // As on Windows: the separator between the list and the text can be dragged.
  auto *split = new QSplitter(Qt::Vertical, this);
  split->addWidget(tree_);
  split->addWidget(info_);
  split->setStretchFactor(0, 3);
  split->setStretchFactor(1, 2);
  split->setChildrenCollapsible(false);
  layout->addWidget(split, 1);
  auto *bottom = new QHBoxLayout;
  load_ = new QPushButton(tr("Load"), this);
  load_->setEnabled(false);
  status_ = new QLabel(this);
  status_->setWordWrap(true);
  bottom->addWidget(load_);
  bottom->addWidget(status_, 1);
  layout->addLayout(bottom);

  // programs/library.xml is beside the faces in the install, or in the build tree.
  for (const QString &c : {root + "/../programs/library.xml", root + "/programs/library.xml"}) {
    if (QFileInfo(c).isFile()) { lib_ = npq_programs_open(QFileInfo(c).absoluteFilePath().toUtf8().constData()); break; }
  }
  connect(books_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { fillRows(); });
  connect(all_, &QCheckBox::toggled, this, [this] { fillBooks(); });
  connect(tree_, &QTreeWidget::itemSelectionChanged, this, [this] { selectionChanged(); });
  connect(load_, &QPushButton::clicked, this, [this] {
    const int kind = planKind();
    int answer = 0;
    if (kind == NPQ_PROGRAM_REFUSED) { QMessageBox::warning(this, tr("Program Library"), planText()); status_->setText(tr("The program was not loaded; see the message.")); return; }
    if (kind == NPQ_PROGRAM_CLEAR || kind == NPQ_PROGRAM_DUPLICATE) {
      const auto b = QMessageBox::question(this, tr("Program Library"), planText(), QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
      answer = b == QMessageBox::Yes ? 1 : b == QMessageBox::No ? 0 : -1;
    } else if (QMessageBox::question(this, tr("Program Library"), planText(), QMessageBox::Ok | QMessageBox::Cancel) != QMessageBox::Ok) answer = -1;
    if (answer < 0) return;
    const QString message = loadSelected(answer);
    QMessageBox::information(this, tr("Program Library"), message);
  });
  refresh();
}

ProgramLibraryWindow::~ProgramLibraryWindow() { npq_programs_close(lib_); }

void ProgramLibraryWindow::refresh() { status_->clear(); fillBooks(); }

// The books that have a program for this calculator (or any, with All models), the first one selected.
void ProgramLibraryWindow::fillBooks() {
  const QSignalBlocker block(books_);
  const QString keep = books_->currentData().toString();
  books_->clear();
  bookData_.clear();
  npq_app *a = face_->app();
  if (!lib_ || !a) {
    status_->setText(lib_ ? QString() : tr("No program library found. Put programs/library.xml beside the program and restart."));
    fillRows();
    return;
  }
  char *json = npq_programs_json(lib_, a, all_->isChecked());
  const QJsonArray books = QJsonDocument::fromJson(json ? QByteArray(json) : QByteArray()).object().value("books").toArray();
  npq_free(json);
  int select = 0, programs = 0;
  for (const QJsonValue &v : books) {
    const QJsonObject book = v.toObject();
    const int n = book.value("programs").toArray().size();
    if (!n) continue;
    programs += n;
    QVariantMap data = book.toVariantMap();
    if (book.value("id").toString() == keep) select = books_->count();
    books_->addItem(QString("%1 (%2)").arg(book.value("title").toString()).arg(n), book.value("id").toString());
    bookData_.append(data);
  }
  if (books_->count()) books_->setCurrentIndex(select);
  status_->setText(!books_->count() ? (all_->isChecked() ? tr("The library has no listings.") : tr("The library has no listings for this calculator. Choose Show programs for all models to browse every listing."))
                                    : tr("%1 book(s), %2 programs for %3.").arg(books_->count()).arg(programs).arg(all_->isChecked() ? tr("all models") : tr("this calculator")));
  fillRows();
}

void ProgramLibraryWindow::fillRows() {
  tree_->clear();
  info_->clear();
  load_->setEnabled(false);
  const int b = books_->currentIndex();
  if (b < 0 || b >= bookData_.size()) return;
  for (const QVariant &v : bookData_[b].value("programs").toList()) {
    const QVariantMap p = v.toMap();
    QString size = p.value("row").toString();
    if (size.isEmpty()) {
      const int steps = p.value("steps").toInt(), bytes = p.value("bytes").toInt();
      size = steps ? tr("%1 steps").arg(steps) : bytes ? tr("%1 bytes").arg(bytes) : QString();
    }
    auto *item = new QTreeWidgetItem({p.value("title").toString(), size, p.value("page").toString()});
    item->setData(0, Qt::UserRole, p.value("index").toInt());
    item->setData(1, Qt::UserRole, p.value("note").toString());
    item->setData(2, Qt::UserRole, p.value("remark").toString());
    item->setData(0, Qt::UserRole + 1, p.value("capacity").toString());
    tree_->addTopLevelItem(item);
  }
  if (tree_->topLevelItemCount()) tree_->setCurrentItem(tree_->topLevelItem(0));
}

bool ProgramLibraryWindow::selectBook(int i) {
  if (i < 0 || i >= books_->count()) return false;
  books_->setCurrentIndex(i);
  return true;
}
bool ProgramLibraryWindow::selectRow(int row) {
  if (row < 0 || row >= tree_->topLevelItemCount()) return false;
  tree_->setCurrentItem(tree_->topLevelItem(row));
  return true;
}
QString ProgramLibraryWindow::rowText(int row, int column) const {
  return row >= 0 && row < tree_->topLevelItemCount() ? tree_->topLevelItem(row)->text(column) : QString();
}
int ProgramLibraryWindow::currentIndex() const {
  QTreeWidgetItem *item = tree_->currentItem();
  return item ? item->data(0, Qt::UserRole).toInt() : -1;
}

void ProgramLibraryWindow::selectionChanged() {
  QTreeWidgetItem *item = tree_->currentItem();
  const int b = books_->currentIndex();
  if (!item || b < 0 || b >= bookData_.size()) { info_->clear(); load_->setEnabled(false); return; }
  const QVariantMap book = bookData_[b];
  QString text = item->text(0);
  if (!item->text(2).isEmpty()) text += tr("\nExample on page %1.").arg(item->text(2));
  if (!item->data(2, Qt::UserRole).toString().isEmpty()) text += "\n" + item->data(2, Qt::UserRole).toString();
  text += "\n\n" + book.value("title").toString();
  for (const char *key : {"part", "edition", "credit", "source"})
    if (!book.value(key).toString().isEmpty()) text += "\n" + book.value(key).toString();
  if (!item->data(0, Qt::UserRole + 1).toString().isEmpty()) text += "\n\n" + item->data(0, Qt::UserRole + 1).toString();
  if (!item->data(1, Qt::UserRole).toString().isEmpty()) text += "\n\nNote: " + item->data(1, Qt::UserRole).toString();
  info_->setPlainText(text);
  load_->setEnabled(true);
}

int ProgramLibraryWindow::planKind() const {
  npq_program_plan plan;
  if (!lib_ || !face_->app() || currentIndex() < 0) return NPQ_PROGRAM_REFUSED;
  npq_programs_plan(lib_, face_->app(), currentIndex(), &plan);
  return plan.kind;
}
QString ProgramLibraryWindow::planText() const {
  npq_program_plan plan;
  if (!lib_ || !face_->app() || currentIndex() < 0) return tr("No program is selected.");
  npq_programs_plan(lib_, face_->app(), currentIndex(), &plan);
  return QString::fromUtf8(plan.text);
}
QString ProgramLibraryWindow::loadSelected(int answer) {
  if (!lib_ || !face_->app() || currentIndex() < 0 || answer < 0) return QString();
  npq_program_plan plan;
  npq_programs_plan(lib_, face_->app(), currentIndex(), &plan);
  if (plan.kind == NPQ_PROGRAM_REFUSED) return QString::fromUtf8(plan.text);
  char message[4096] = "";
  const bool ok = plan.kind == NPQ_PROGRAM_DUPLICATE
      ? npq_programs_load_dup(lib_, face_->app(), currentIndex(), answer == 1, message, sizeof message)
      : npq_programs_load(lib_, face_->app(), currentIndex(), answer == 1, message, sizeof message);
  face_->refresh();
  emit programLoaded();
  const QString text = QString::fromUtf8(message);
  status_->setText(ok ? text : tr("The listing was not keyed in; see the message."));
  fillBooks();   // the import may have changed the room: say again what each program lacks
  return text;
}
}  // namespace npq
