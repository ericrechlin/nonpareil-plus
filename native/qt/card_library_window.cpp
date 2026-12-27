// SPDX-License-Identifier: GPL-2.0-or-later
#include "card_library_window.h"
#include "face_widget.h"
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMessageBox>
#include <QPixmap>
#include <QVBoxLayout>

namespace npq {
static QString firstExisting(const QStringList &candidates, bool directory) {
  for (const QString &c : candidates) {
    const QFileInfo info(c);
    if (directory ? info.isDir() : info.isFile()) return info.absoluteFilePath();
  }
  return QString();
}

npq_card_catalog *CardCatalog::get() {
  if (opened_) return catalog_;
  opened_ = true;
  // The cards folder and models.json are in the install beside the faces (or in the build tree).
  const QString cards = firstExisting({root_ + "/../cards", root_ + "/cards"}, true);
  const QString inventory = firstExisting({root_ + "/models.json", root_ + "/../models.json"}, false);
  char notes[1024] = "";
  if (!cards.isEmpty()) catalog_ = npq_cards_open(cards.toUtf8().constData(), inventory.isEmpty() ? nullptr : inventory.toUtf8().constData(), notes, sizeof notes);
  notes_ = QString::fromUtf8(notes);
  return catalog_;
}

CardLibraryWindow::CardLibraryWindow(FaceWidget *face, CardCatalog *cards, QWidget *parent) : QDialog(parent), face_(face), cards_(cards) {
  setWindowTitle(tr("Card Library"));
  resize(780, 540);
  auto *layout = new QVBoxLayout(this);
  auto *top = new QHBoxLayout;
  search_ = new QLineEdit(this);
  search_->setPlaceholderText(tr("Search"));
  search_->setMaxLength(255);
  all_ = new QCheckBox(tr("All models"), this);
  top->addWidget(new QLabel(tr("Search"), this));
  top->addWidget(search_, 1);
  top->addWidget(all_);
  layout->addLayout(top);
  tree_ = new QTreeWidget(this);
  tree_->setColumnCount(4);
  tree_->setHeaderLabels({tr("Pac"), tr("Card"), tr("Title"), tr("Calculator")});
  tree_->setRootIsDecorated(false);
  tree_->setSelectionBehavior(QAbstractItemView::SelectRows);
  tree_->setSelectionMode(QAbstractItemView::SingleSelection);
  tree_->header()->setStretchLastSection(false);
  tree_->header()->setSectionResizeMode(2, QHeaderView::Stretch);
  layout->addWidget(tree_, 1);
  // The selected card as it is drawn, as in the Windows library; empty when the card has no drawing.
  preview_ = new QLabel(this);
  preview_->setAlignment(Qt::AlignCenter);
  preview_->setMinimumHeight(60);
  layout->addWidget(preview_);
  status_ = new QLabel(this);
  status_->setWordWrap(true);
  status_->setMinimumHeight(48);
  layout->addWidget(status_);
  auto *buttons = new QHBoxLayout;
  buttons->addStretch(1);
  show_ = new QPushButton(tr("Show card"), this);
  load_ = new QPushButton(tr("Load card"), this);
  buttons->addWidget(show_);
  buttons->addWidget(load_);
  layout->addLayout(buttons);

  catalog_ = cards_->get();
  notes_ = cards_->notes();
  connect(search_, &QLineEdit::textChanged, this, [this] { fillRows(); });
  connect(all_, &QCheckBox::toggled, this, [this] { fillRows(); });
  connect(tree_, &QTreeWidget::itemSelectionChanged, this, [this] { selectionChanged(); });
  connect(load_, &QPushButton::clicked, this, [this] {
    const QString message = loadSelected(true);
    if (!message.isEmpty()) status_->setText(message);
  });
  connect(show_, &QPushButton::clicked, this, [this] { status_->setText(showSelected()); });
  refresh();
}

int CardLibraryWindow::collectionCount() const { return catalog_ ? int(npq_cards_total(catalog_)) : 0; }

void CardLibraryWindow::refresh() {
  kind_ = -2;
  fillRows();
  if (!notes_.isEmpty() && tree_->topLevelItemCount() == 0) status_->setText(notes_);
}

// The rows are the cards the calculator can load, or translate, narrowed by the search words (every word must be in
// the pac's name, the card's name or its title).
void CardLibraryWindow::fillRows() {
  tree_->clear();
  npq_app *a = face_->app();
  if (!catalog_ || !a) {
    status_->setText(catalog_ ? QString() : tr("No cards found. Put card collections in the cards folder beside the program and restart."));
    load_->setEnabled(false);
    show_->setEnabled(false);
    return;
  }
  static npq_card_row rows[8192];
  const size_t n = npq_cards_rows(catalog_, a, all_->isChecked(), rows, 8192);
  const QStringList words = search_->text().toLower().simplified().split(' ', Qt::SkipEmptyParts);
  tree_->setUpdatesEnabled(false);
  for (size_t i = 0; i < n; i++) {
    const QString haystack = QString::fromUtf8(rows[i].search).toLower();
    bool all = true;
    for (const QString &w : words) all = all && haystack.contains(w);
    if (!all) continue;
    auto *item = new QTreeWidgetItem({QString::fromUtf8(rows[i].pac), QString::fromUtf8(rows[i].card), QString::fromUtf8(rows[i].title),
                                      QString::fromUtf8(rows[i].kind)});
    item->setData(0, Qt::UserRole, rows[i].library);
    item->setData(1, Qt::UserRole, rows[i].index);
    tree_->addTopLevelItem(item);
  }
  tree_->setUpdatesEnabled(true);
  for (int c = 0; c < 4; c++) if (c != 2) tree_->resizeColumnToContents(c);
  if (tree_->topLevelItemCount()) tree_->setCurrentItem(tree_->topLevelItem(0));
  else {
    load_->setEnabled(false);
    show_->setEnabled(false);
    status_->setText(search_->text().trimmed().isEmpty() ? tr("No cards for this calculator. Choose All models to see every card.")
                                                         : tr("No cards match your search."));
  }
}

bool CardLibraryWindow::selectRow(int row) {
  if (row < 0 || row >= tree_->topLevelItemCount()) return false;
  tree_->setCurrentItem(tree_->topLevelItem(row));
  return true;
}

QString CardLibraryWindow::rowText(int row, int column) const {
  return row >= 0 && row < tree_->topLevelItemCount() ? tree_->topLevelItem(row)->text(column) : QString();
}

void CardLibraryWindow::resizeEvent(QResizeEvent *e) {
  QDialog::resizeEvent(e);
  updatePreview();
}

void CardLibraryWindow::updatePreview() {
  preview_->clear();
  QTreeWidgetItem *item = tree_->currentItem();
  if (!item || !catalog_) return;
  const double r = devicePixelRatioF();
  int width = std::max(8, preview_->width() - 8);
  int height = int(width / 6.45 + .5);   // NP_CARD_VECTOR_ASPECT
  if (height > 140) { height = 140; width = int(height * 6.45 + .5); }
  QImage img(int(width * r), int(height * r), QImage::Format_ARGB32_Premultiplied);
  const QColor bg = palette().color(QPalette::Window);
  if (!npq_card_preview(catalog_, item->data(0, Qt::UserRole).toInt(), item->data(1, Qt::UserRole).toInt(), img.width(), img.height(),
                        bg.rgb() & 0xffffff, reinterpret_cast<uint32_t *>(img.bits()))) return;
  img.setDevicePixelRatio(r);
  preview_->setPixmap(QPixmap::fromImage(img));
}

void CardLibraryWindow::selectionChanged() {
  updatePreview();
  QTreeWidgetItem *item = tree_->currentItem();
  npq_app *a = face_->app();
  if (!item || !a || !catalog_) { load_->setEnabled(false); show_->setEnabled(false); return; }
  npq_card_state state;
  npq_cards_state(catalog_, a, item->data(0, Qt::UserRole).toInt(), item->data(1, Qt::UserRole).toInt(), &state);
  load_->setText(QString::fromUtf8(state.action));
  load_->setEnabled(state.ready);
  show_->setEnabled(state.can_show);
  status_->setText(QString::fromUtf8(state.status));
}

QString CardLibraryWindow::loadSelected(bool confirm) {
  QTreeWidgetItem *item = tree_->currentItem();
  npq_app *a = face_->app();
  if (!item || !a || !catalog_) return tr("No card is selected.");
  const int library = item->data(0, Qt::UserRole).toInt(), index = item->data(1, Qt::UserRole).toInt();
  char text[1024] = "", message[512] = "";
  bool erases;
  if (!npq_cards_offer(catalog_, a, library, index, text, sizeof text, &erases)) return QString::fromUtf8(*text ? text : "This card cannot be loaded.");
  if (*text) {   // translation, HP-41 reader or blank program card
    const QString title = load_->text();
    const auto sim = npq_debug_sim_id(a);
    if (!confirm || QMessageBox::question(this, title, QString::fromUtf8(text), QMessageBox::Ok | QMessageBox::Cancel,
                                           erases ? QMessageBox::Cancel : QMessageBox::NoButton) != QMessageBox::Ok)
      return confirm ? QString() : QString::fromUtf8(text);
    if (face_->app() != a || npq_debug_sim_id(a) != sim || tree_->currentItem() != item) return {};
  }
  const bool loaded = npq_cards_load(catalog_, a, library, index, message, sizeof message);
  face_->refresh();
  emit cardChanged();
  selectionChanged();
  if (!loaded) QMessageBox::warning(this, tr("Load card"), QString::fromUtf8(message));
  const QString result = QString::fromUtf8(message);
  status_->setText(result);
  return loaded ? result : result.isEmpty() ? tr("The card was not loaded.") : result;
}

QString CardLibraryWindow::showSelected() {
  QTreeWidgetItem *item = tree_->currentItem();
  npq_app *a = face_->app();
  if (!item || !a || !catalog_) return tr("No card is selected.");
  char message[512] = "";
  npq_cards_show(catalog_, a, item->data(0, Qt::UserRole).toInt(), item->data(1, Qt::UserRole).toInt(), message, sizeof message);
  face_->refresh();
  emit cardChanged();
  return QString::fromUtf8(message);
}
}  // namespace npq
