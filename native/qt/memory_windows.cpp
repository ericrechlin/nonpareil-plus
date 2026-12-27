// SPDX-License-Identifier: GPL-2.0-or-later
#include "memory_windows.h"
#include <QHash>
#include <QTreeWidgetItemIterator>
#include "face_widget.h"
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace npq {
ReportWindow::ReportWindow(FaceWidget *face, bool full, QWidget *parent) : QDialog(parent), face_(face), full_(full) {
  setWindowTitle(full ? tr("HP-41 Module Information") : tr("HP-41 ROM Page View"));
  resize(820, 560);
  auto *layout = new QVBoxLayout(this);
  view_ = new QPlainTextEdit(this);
  view_->setReadOnly(true);
  view_->setLineWrapMode(QPlainTextEdit::NoWrap);
  view_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  layout->addWidget(view_);
  refresh();
}

void ReportWindow::refresh() {
  npq_app *a = face_->app();
  char *text = a ? npq_module_text(a, full_) : nullptr;
  if (!text) { view_->setPlainText(tr("The report is not available.")); return; }
  view_->setPlainText(QString::fromUtf8(text).replace("\r\n", "\n"));
  npq_free(text);
}

NutRamWindow::NutRamWindow(FaceWidget *face, QWidget *parent) : QDialog(parent), face_(face) {
  setWindowTitle(tr("Nut RAM Editor"));
  resize(620, 560);
  auto *layout = new QVBoxLayout(this);
  tree_ = new QTreeWidget(this);
  tree_->setColumnCount(3);
  tree_->setHeaderLabels({tr("Address"), tr("Bytes"), tr("Name")});
  tree_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  tree_->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
  layout->addWidget(tree_);
  connect(tree_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item, int) {
    if (item->data(0, Qt::UserRole).isNull()) return;   // only registers
    const unsigned address = item->data(0, Qt::UserRole).toUInt();
    bool ok = false;
    const QString bytes = QInputDialog::getText(this, tr("Edit register"), tr("Bytes of register %1:").arg(item->text(0)),
                                                QLineEdit::Normal, item->text(1), &ok);
    if (!ok) return;
    const QString why = setRegister(address, bytes);
    if (!why.isEmpty()) QMessageBox::warning(this, tr("Nut RAM Editor"), why);
  });
  refresh();
}

namespace {
void collect(QTreeWidgetItem *item, QHash<QString, bool> &open) {
  open[item->data(0, Qt::UserRole + 2).toString()] = item->isExpanded();
  for (int i = 0; i < item->childCount(); i++) collect(item->child(i), open);
}
void apply(QTreeWidgetItem *item, const QHash<QString, bool> &open) {
  if (item->childCount() > 0) {
    const QString key = item->data(0, Qt::UserRole + 2).toString();
    item->setExpanded(open.contains(key) ? open.value(key) : item->data(0, Qt::UserRole + 1).toChar() == 'G');
  }
  for (int i = 0; i < item->childCount(); i++) apply(item->child(i), open);
}
}  // namespace

int NutRamWindow::count(QChar kind) const {
  int n = 0;
  for (QTreeWidgetItemIterator it(tree_); *it; ++it) n += (*it)->data(0, Qt::UserRole + 1).toChar() == kind;
  return n;
}

QTreeWidgetItem *NutRamWindow::node(QChar kind, int index) const {
  for (QTreeWidgetItemIterator it(tree_); *it; ++it)
    if ((*it)->data(0, Qt::UserRole + 1).toChar() == kind && index-- == 0) return *it;
  return nullptr;
}

void NutRamWindow::refresh() {
  QHash<QString, bool> open;   // what was open, by kind and title, so a new read keeps it
  for (int i = 0; i < tree_->topLevelItemCount(); i++) collect(tree_->topLevelItem(i), open);
  tree_->clear();
  registers_ = 0;
  npq_app *a = face_->app();
  char *text = a && npq_nut_ram_supported(a) ? npq_nut_ram_text(a) : nullptr;
  if (!text) return;
  QList<QTreeWidgetItem *> parents;   // by depth
  for (const QString &line : QString::fromUtf8(text).split('\n', Qt::SkipEmptyParts)) {
    const QStringList f = line.split('\t');
    if (f.size() < 5) continue;
    const int depth = f[0].toInt();
    const QChar kind = f[1].isEmpty() ? QChar() : f[1][0];
    auto *item = new QTreeWidgetItem({f[2] == "-" ? QString() : f[2], f[3] == "-" ? QString() : f[3], f[4]});
    item->setData(0, Qt::UserRole + 1, kind);
    item->setData(0, Qt::UserRole + 2, QString(kind) + ":" + f[4]);
    if (kind == 'R') {
      bool ok = false;
      const unsigned address = f[2].toUInt(&ok, 16);
      if (ok) { item->setData(0, Qt::UserRole, address); registers_++; }
    }
    while (parents.size() > depth) parents.removeLast();
    if (depth > 0 && !parents.isEmpty()) parents.last()->addChild(item); else tree_->addTopLevelItem(item);
    parents.append(item);
  }
  npq_free(text);
  for (int i = 0; i < tree_->topLevelItemCount(); i++) apply(tree_->topLevelItem(i), open);
}

QString NutRamWindow::setRegister(unsigned address, const QString &bytes) {
  char why[256] = "";
  npq_app *a = face_->app();
  if (!a) return tr("No calculator.");
  if (!npq_nut_ram_set(a, address, bytes.toUtf8().constData(), why, sizeof why)) return *why ? QString::fromUtf8(why) : tr("The register was not changed.");
  face_->refresh();
  refresh();
  return QString();
}

QString NutRamWindow::bytesOf(unsigned address) const {
  QTreeWidgetItemIterator it(tree_);
  for (; *it; ++it) if (!(*it)->data(0, Qt::UserRole).isNull() && (*it)->data(0, Qt::UserRole).toUInt() == address) return (*it)->text(1);
  return QString();
}

QList<unsigned> NutRamWindow::addresses() const {
  QList<unsigned> out;
  QTreeWidgetItemIterator it(tree_);
  for (; *it; ++it) if (!(*it)->data(0, Qt::UserRole).isNull()) out << (*it)->data(0, Qt::UserRole).toUInt();
  return out;
}

MemoryEditWindow::MemoryEditWindow(FaceWidget *face, QWidget *parent) : QDialog(parent), face_(face) {
  setWindowTitle(tr("HP-41 Memory Editor"));
  auto *form = new QFormLayout(this);
  index_ = new QSpinBox(this);
  index_->setRange(0, 0x3ff);
  value_ = new QLineEdit(this);
  value_->setPlaceholderText(tr("14 hexadecimal digits"));
  auto *readReg = new QPushButton(tr("Read"), this), *writeReg = new QPushButton(tr("Write"), this);
  auto *regRow = new QHBoxLayout;
  regRow->addWidget(index_);
  regRow->addWidget(value_);
  regRow->addWidget(readReg);
  regRow->addWidget(writeReg);
  form->addRow(tr("Register"), regRow);
  flag_ = new QSpinBox(this);
  flag_->setRange(0, 55);
  set_ = new QCheckBox(tr("Set"), this);
  auto *readFlg = new QPushButton(tr("Read"), this), *writeFlg = new QPushButton(tr("Write"), this);
  auto *flagRow = new QHBoxLayout;
  flagRow->addWidget(flag_);
  flagRow->addWidget(set_);
  flagRow->addWidget(readFlg);
  flagRow->addWidget(writeFlg);
  form->addRow(tr("Flag"), flagRow);
  alpha_ = new QLineEdit(this);
  alpha_->setMaxLength(24);
  auto *readAl = new QPushButton(tr("Read"), this), *writeAl = new QPushButton(tr("Write"), this);
  auto *alRow = new QHBoxLayout;
  alRow->addWidget(alpha_);
  alRow->addWidget(readAl);
  alRow->addWidget(writeAl);
  form->addRow(tr("Alpha"), alRow);
  status_ = new QLabel(this);
  form->addRow(status_);
  connect(set_, &QCheckBox::clicked, this, [this] { flagEdited_ = true; });
  connect(readReg, &QPushButton::clicked, this, [this] {
    quint64 v = 0;
    const QString why = readRegister(index_->value(), &v);
    if (why.isEmpty()) value_->setText(QString("%1").arg(v, 14, 16, QChar('0')).toUpper());
    status_->setText(why);
  });
  connect(writeReg, &QPushButton::clicked, this, [this] {
    bool ok = false;
    const quint64 v = value_->text().toULongLong(&ok, 16);
    const QString why = ok && value_->text().size() <= 14 ? writeRegister(index_->value(), v) : tr("Enter up to 14 hexadecimal digits.");
    if (why.isEmpty()) value_->setModified(false);
    status_->setText(why);
  });
  connect(readFlg, &QPushButton::clicked, this, [this] { bool s = false; const QString why = readFlag(flag_->value(), &s); if (why.isEmpty()) { set_->setChecked(s); flagEdited_ = false; } status_->setText(why); });
  connect(writeFlg, &QPushButton::clicked, this, [this] {
    const QString why = writeFlag(flag_->value(), set_->isChecked());
    if (why.isEmpty()) flagEdited_ = false;
    status_->setText(why);
  });
  connect(readAl, &QPushButton::clicked, this, [this] { QString t; const QString why = readAlpha(&t); if (why.isEmpty()) alpha_->setText(t); status_->setText(why); });
  connect(writeAl, &QPushButton::clicked, this, [this] {
    const QString why = writeAlpha(alpha_->text());
    if (why.isEmpty()) alpha_->setModified(false);
    status_->setText(why);
  });
}

void MemoryEditWindow::refresh(bool replaced) {
  // A module can change memory without changing the calculator. Preserve
  // each edited value and its address together until Write or discard.
  if (replaced || !registerEdited()) {
    index_->setValue(0);
    value_->clear();
    value_->setModified(false);
  }
  if (replaced || !flagEdited()) {
    flag_->setValue(0);
    flagEdited_ = false;
    set_->setChecked(false);
  }
  if (replaced || !alphaEdited()) {
    alpha_->clear();
    alpha_->setModified(false);
  }
  status_->clear();
}

#define CALL(expr) do { if (!face_->app()) return tr("No calculator."); const char *why = (expr); return why && *why ? QString::fromUtf8(why) : QString(); } while (0)
QString MemoryEditWindow::readRegister(unsigned i, quint64 *v) { uint64_t x = 0; if (!face_->app()) return tr("No calculator."); const char *why = npq_mem_read_register(face_->app(), i, &x); *v = x; return QString::fromUtf8(why); }
QString MemoryEditWindow::writeRegister(unsigned i, quint64 v) { CALL(npq_mem_write_register(face_->app(), i, v)); }
QString MemoryEditWindow::readFlag(unsigned f, bool *s) { CALL(npq_mem_flag_read(face_->app(), f, s)); }
QString MemoryEditWindow::writeFlag(unsigned f, bool s) { CALL(npq_mem_flag_write(face_->app(), f, s)); }
QString MemoryEditWindow::readAlpha(QString *t) {
  char out[25] = "";
  if (!face_->app()) return tr("No calculator.");
  const char *why = npq_mem_alpha_read(face_->app(), out);
  *t = QString::fromLatin1(out);
  return QString::fromUtf8(why);
}
QString MemoryEditWindow::writeAlpha(const QString &t) { CALL(npq_mem_alpha_write(face_->app(), t.toLatin1().constData())); }
}  // namespace npq
