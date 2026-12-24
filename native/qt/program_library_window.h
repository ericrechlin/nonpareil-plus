// SPDX-License-Identifier: GPL-2.0-or-later
// Tools > Program Library: the books of programs in programs/library.xml, the ones the open calculator is offered
// (or every model's), and Load to key one in.
#pragma once
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTreeWidget>
#include "qt_bridge.h"

namespace npq {
class FaceWidget;

class ProgramLibraryWindow : public QDialog {
  Q_OBJECT
public:
  ProgramLibraryWindow(FaceWidget *face, const QString &calculatorsRoot, QWidget *parent = nullptr);
  ~ProgramLibraryWindow() override;
  void refresh();                                   // the calculator changed: offer its programs
  bool hasLibrary() const { return lib_ != nullptr; }
  int bookCount() const { return books_->count(); }
  bool selectBook(int i);
  int rowCount() const { return tree_->topLevelItemCount(); }
  bool selectRow(int row);
  QString rowText(int row, int column) const;
  void setAllModels(bool on) { all_->setChecked(on); }
  QString status() const { return status_->text(); }
  QString details() const { return info_->toPlainText(); }
  // What loading the selected program asks (see npq_program_plan_kind), and the load itself; `answer` is the user's
  // reply to the question: 1 = Yes (clear first), 0 = No / OK, -1 = Cancel. Returns the core's message, "" when cancelled.
  int planKind() const;
  QString planText() const;
  QString loadSelected(int answer);
signals:
  void programLoaded();
private:
  void fillBooks();
  void fillRows();
  void selectionChanged();
  int currentIndex() const;
  FaceWidget *face_;
  npq_program_lib *lib_ = nullptr;
  QComboBox *books_;
  QCheckBox *all_;
  QTreeWidget *tree_;
  QPlainTextEdit *info_;
  QLabel *status_;
  QPushButton *load_;
  QList<QVariantMap> bookData_;
};
}  // namespace npq
