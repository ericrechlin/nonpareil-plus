// SPDX-License-Identifier: GPL-2.0-or-later
// Tools > Program Memory: the program of the open calculator as numbered steps that can be edited, applied,
// loaded from and saved to files; the Windows window's buttons and rules over the core's program editor.
#pragma once
#include <QDialog>
#include <QKeyEvent>
#include <QString>
#include "qt_bridge.h"

class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;
class QTreeWidget;
class QTreeWidgetItem;

namespace npq {
class FaceWidget;

class ProgramMemoryWindow : public QDialog {
  Q_OBJECT
public:
  explicit ProgramMemoryWindow(FaceWidget *face, QWidget *parent = nullptr);
  ~ProgramMemoryWindow() override;
  // Read the open calculator's program again (a different calculator, or Reload); keeps no draft.
  void refresh();
  // The program was replaced behind the window (a Program Library load, a restored state, a card): the steps shown are the old
  // program's, and Apply would put it back. Reads it again and says so when that drops unapplied edits.
  void memoryChanged();
  bool cardRead() const;   // a card has brought a program since the window read the calculator's
  // For tests: the steps shown, the status line, and the buttons' actions.
  int rowCount() const;
  QString rowCodes(int row) const;
  QString status() const;
  int choiceCount() const;
  bool insertChoice(int choice, int row = -1);   // insert the choice-th instruction before the row (the end by default)
  bool changeChoice(int choice, int row);
  bool removeRow(int row);
  bool undo();
  bool redo();
  bool apply();
  bool editAsText(const QString &text);          // Edit as Text, then Convert Text to Steps with this text
  QString listing() const;                       // the listing text (Copy)
  bool importListing(const QString &text);
  bool newProgram(const QString &name, QString *error = nullptr);
  bool textMode() const;
protected:
  void keyPressEvent(QKeyEvent *) override;
private slots:
  void chooseProgram();
  void insertStep();
  void changeStep();
  void removeStep();
  void applySteps();
  void undoStep();
  void redoStep();
  void showText();
  void leaveText();
  void convertText();
  void importFile();
  void exportFile();
  void exportAll();
  void copyListing();
  void pasteListing();
  bool mayReplaceText();
  void newProgramDialog();
  void rowDoubleClicked(QTreeWidgetItem *item, int column);
  void codesEdited(QTreeWidgetItem *item, int column);
public:
  void setStatus(const QString &text);
private:
  npq_app *app() const;
  void fillCatalog(int index);
  void viewProgram();
  void fillChoices();
  void fillRows();
  void updateButtons();
  void updated(bool ok, int row);
  void showErrors();
  int selectedRow() const;
  int pickedChoice() const;
  bool hp41() const;
  bool rawBlocked();
  bool writeFile(const QString &path, const QByteArray &data);

  FaceWidget *face_;
  npq_pm *pm_;
  QString model_;
  unsigned programsRead_ = 0;
  bool ready_ = false, editingCell_ = false, draftItem_ = false;
  QComboBox *catalog_, *picker_;
  QLabel *programLabel_, *status_;
  QPushButton *newButton_, *textButton_, *importButton_, *exportButton_, *exportAllButton_, *copyButton_, *pasteButton_,
      *reload_, *insert_, *change_, *remove_, *undo_, *redo_, *apply_, *convert_, *cancel_;
  QStackedWidget *stack_;
  QTreeWidget *list_;
  QPlainTextEdit *text_;
};
}  // namespace npq
