// SPDX-License-Identifier: GPL-2.0-or-later
// Tools > Card Library: the card collections of the cards folder, listed for the open calculator, searchable, with
// Load card (or Translate card) and Show card.
#pragma once
#include <QCheckBox>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>
#include "qt_bridge.h"

namespace npq {
class FaceWidget;

// The cards folder opened once and shared by the Card Library window and the card shown on the face; opened when first asked for.
class CardCatalog {
public:
  explicit CardCatalog(const QString &calculatorsRoot) : root_(calculatorsRoot) {}
  ~CardCatalog() { npq_cards_close(catalog_); }
  CardCatalog(const CardCatalog &) = delete;
  CardCatalog &operator=(const CardCatalog &) = delete;
  npq_card_catalog *get();                       // nullptr: no cards folder beside the faces
  QString notes() { get(); return notes_; }      // what the folder left out, and why
private:
  QString root_, notes_;
  npq_card_catalog *catalog_ = nullptr;
  bool opened_ = false;
};

class CardLibraryWindow : public QDialog {
  Q_OBJECT
public:
  CardLibraryWindow(FaceWidget *face, CardCatalog *cards, QWidget *parent = nullptr);
  ~CardLibraryWindow() override = default;
  void refresh();                                // the calculator changed: list its cards again
  int rowCount() const { return tree_->topLevelItemCount(); }
  int collectionCount() const;                   // the card collections found
  bool selectRow(int row);
  void search(const QString &text) { search_->setText(text); }
  void setAllModels(bool on) { all_->setChecked(on); }
  QString rowText(int row, int column) const;
  QString status() const { return status_->text(); }
  QString actionText() const { return load_->text(); }
  bool actionReady() const { return load_->isEnabled(); }
  bool showEnabled() const { return show_->isEnabled(); }
  // Load or translate the selected card; `confirm` answers the question a translation asks. Returns the core's message.
  QString loadSelected(bool confirm);
  QString showSelected();
  QImage previewImage() const { return preview_->pixmap().toImage(); }   // the selected card's drawing; null: it has none
  bool hasPreview() const { return !preview_->pixmap().isNull(); }
signals:
  void cardChanged();                            // a card was loaded or shown: the face may have changed
protected:
  void resizeEvent(QResizeEvent *e) override;
private:
  void fillRows();
  void selectionChanged();
  FaceWidget *face_;
  CardCatalog *cards_;
  npq_card_catalog *catalog_ = nullptr;
  QString notes_;
  QLineEdit *search_;
  QCheckBox *all_;
  QTreeWidget *tree_;
  QLabel *status_;
  QLabel *preview_;
  void updatePreview();
  QPushButton *show_, *load_;
  int kind_ = -2;
};
}  // namespace npq
