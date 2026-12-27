// SPDX-License-Identifier: GPL-2.0-or-later
// The HP-41's memory tools in Tools: the ROM page view and the module report (read-only text), the nut RAM tree
// (registers can be edited) and the memory editor (registers, flags, the alpha register).
#pragma once
#include <QCheckBox>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QTreeWidget>
#include "qt_bridge.h"

namespace npq {
class FaceWidget;

// A read-only text report; refresh() reads it again.
class ReportWindow : public QDialog {
  Q_OBJECT
public:
  ReportWindow(FaceWidget *face, bool full, QWidget *parent = nullptr);
  void refresh();
  QString text() const { return view_->toPlainText(); }
private:
  FaceWidget *face_;
  bool full_;
  QPlainTextEdit *view_;
};

// The nut RAM tree: groups and registers with their bytes; a double click on a register edits its bytes.
class NutRamWindow : public QDialog {
  Q_OBJECT
public:
  explicit NutRamWindow(FaceWidget *face, QWidget *parent = nullptr);
  void refresh();
  int registerCount() const { return registers_; }
  QString setRegister(unsigned address, const QString &bytes);   // "" on success, else the core's reason
  QString bytesOf(unsigned address) const;
  QList<unsigned> addresses() const;   // the registers the tree lists
  // The runs of empty registers and the groups: a group starts open, a run of empty registers starts closed, and what the user opened
  // or closed stays so when the tree is read again (as on Windows).
  int runCount() const { return count('E'); }
  int groupCount() const { return count('G'); }
  bool runExpanded(int i) const { return node('E', i) && node('E', i)->isExpanded(); }
  bool groupExpanded(int i) const { return node('G', i) && node('G', i)->isExpanded(); }
  void setRunExpanded(int i, bool on) { if (QTreeWidgetItem *n = node('E', i)) n->setExpanded(on); }
private:
  int count(QChar kind) const;
  QTreeWidgetItem *node(QChar kind, int index) const;
  FaceWidget *face_;
  QTreeWidget *tree_;
  int registers_ = 0;
};

// The memory editor: a register (14 hex digits), a flag, and the alpha register.
class MemoryEditWindow : public QDialog {
  Q_OBJECT
public:
  explicit MemoryEditWindow(FaceWidget *face, QWidget *parent = nullptr);
  bool registerEdited() const { return value_->isModified(); }
  bool alphaEdited() const { return alpha_->isModified(); }
  bool flagEdited() const { return flagEdited_; }
  void refresh(bool replaced = false);
  QString readRegister(unsigned index, quint64 *value);
  QString writeRegister(unsigned index, quint64 value);
  QString readFlag(unsigned flag, bool *set);
  QString writeFlag(unsigned flag, bool set);
  QString readAlpha(QString *text);
  QString writeAlpha(const QString &text);
private:
  bool flagEdited_ = false;
  FaceWidget *face_;
  QSpinBox *index_, *flag_;
  QLineEdit *value_, *alpha_;
  QCheckBox *set_;
  QLabel *status_;
};
}  // namespace npq
