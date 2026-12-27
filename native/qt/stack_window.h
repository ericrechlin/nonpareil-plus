// SPDX-License-Identifier: GPL-2.0-or-later
// Tools > Stack and Registers: the calculator's stack, flags, storage registers and (HP-15C) matrices, read
// from the core's report and, in Edit Mode, written back; the Windows window's behaviour.
#pragma once
#include <QByteArray>
#include <QDialog>
#include <QStringList>
#include <QTimer>
#include <QVector>
#include "qt_bridge.h"

class QCheckBox;
class QComboBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;
class QTreeWidget;
class QVBoxLayout;

namespace npq {
class FaceWidget;

class StackWindow : public QDialog {
  Q_OBJECT
public:
  explicit StackWindow(FaceWidget *face, QWidget *parent = nullptr);
  bool hasEdits() const;
  void calculatorChanged();
  void refresh();                       // read the calculator and update what changed
  void showEvent(QShowEvent *) override;
  void hideEvent(QHideEvent *) override;
  // For tests.
  void applyReport(const QByteArray &fields, const QByteArray &writable);
  QString stackValue(const QString &label) const;
  QStringList stackLabels() const;
  int flagCount() const;
  bool flagChecked(const QString &label) const;
  int registerCount() const;
  QString registerValue(const QString &label) const;
  int matrixCount() const;
  QString matrixCell(int matrix, int row, int column) const;
  bool editMode() const { return editMode_; }
  void setEditMode(bool on);
  QString setStack(const QString &label, const QString &text);        // Set on a stack row; the error text or ""
  QString setRegister(const QString &label, const QString &text);
  QString setFlag(const QString &label, bool on);                     // without the question
  QString setElement(int matrix, int row, int column, const QString &text);
  // The registers are in a column to the right of the stack and flags, as on Windows (the horizontal gap in pixels,
  // negative when they overlap, or -100000 without registers or stack).
  int registersGapRight() const;
  QString clipboardText() const;
private:
  struct Record { QChar kind; QString label, value; bool writable; };
  struct StackRow { QString label; bool writable = false, dirty = false; QLineEdit *edit = nullptr; QPushButton *undo = nullptr, *set = nullptr; };
  struct Flag { QString label; bool writable = false; QCheckBox *box = nullptr; };
  struct Matrix { int columns = 0; QString title; QVector<Record> cells; };
  npq_app *app() const;
  void rebuild(const QVector<Record> &records);
  void update(const QVector<Record> &records);
  void applyEditMode();
  void reread();
  void error(const QString &text);
  QString setRecord(char kind, const QString &label, const QString &text);
  void flagClicked(int index, bool checked);
  void registerSelected();
  void showMatrix();
  void cellSelected();
  QString matrixLabel(int matrix, int row, int column) const;

  FaceWidget *face_;
  QTimer timer_;
  QByteArray report_;
  QString signature_;
  bool editMode_ = false, updating_ = false, registerDirty_ = false, cellDirty_ = false;
  QVector<StackRow> stack_;
  QVector<Flag> flags_;
  QVector<Matrix> matrices_;
  QStringList registerLabels_;
  QVector<bool> registerWritable_;
  QVBoxLayout *layout_ = nullptr;
  QWidget *body_ = nullptr;
  QPushButton *copy_ = nullptr;
  QLabel *note_ = nullptr;
  QCheckBox *editBox_ = nullptr;
  QTreeWidget *registers_ = nullptr;
  QLineEdit *registerEdit_ = nullptr, *cellEdit_ = nullptr;
  QPushButton *registerSet_ = nullptr, *cellSet_ = nullptr, *cellUndo_ = nullptr;
  QComboBox *matrixPick_ = nullptr;
  QTableWidget *grid_ = nullptr;
  QLabel *cellName_ = nullptr;
};
}  // namespace npq
