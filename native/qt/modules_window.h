// SPDX-License-Identifier: GPL-2.0-or-later
// Tools > HP-41 Modules: the four ports as on the calculator (1 and 2 above 3 and 4), each with the module in it,
// a list of the modules it takes, Load or Replace, Remove, and Move to another port.
#pragma once
#include <QComboBox>
#include <QDialog>
#include <QGroupBox>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QStringList>
#include <QTreeWidget>
#include <QTimer>
#include <QPushButton>
#include "qt_bridge.h"

namespace npq {
// The HP-41 Modules Browser: every module known, with what is known about it; Select puts one in a port's drop-down.
class ModuleBrowser : public QDialog {
  Q_OBJECT
public:
  explicit ModuleBrowser(QWidget *parent = nullptr);
  int rowCount() const;                         // the rows the filter and the search leave
  void setFilter(int filter) { filter_->setCurrentIndex(filter); fill(); }   // 0 all, 1 HP's, 2 third-party
  void setSearch(const QString &text) { search_->setText(text); fill(); }
  QString fileOfRow(int row) const;
  QString details() const { return details_->toPlainText(); }
  void selectRow(int row);                      // the row's details show; Select is offered when the module is available
  bool selectEnabled() const { return select_->isEnabled(); }
  QString chosen() const { return chosen_; }    // the bundled file Select picked
  bool pick();                                  // Select: false when the module is not available
private:
  void fill();
  void showDetails();
  QComboBox *filter_;
  QLineEdit *search_;
  QTreeWidget *list_;
  QPlainTextEdit *details_;
  QPushButton *select_;
  QString chosen_;
};

class FaceWidget;

class WandWindow : public QDialog {
  Q_OBJECT
public:
  explicit WandWindow(FaceWidget *face, QWidget *parent);
  void refresh(bool edited = false);
private:
  void scan(const QString &action, const QString &name);
  void clearStatus();
  FaceWidget *face_;
  QLineEdit *entry_;
  QTreeWidget *tree_;
  QLabel *status_;
  QString rows_;
  QHash<QString, bool> expanded_;
  QString selected_;
  int scroll_ = 0;
  bool filtered_ = false, expandMatches_ = false;
  QTimer *timer_, *statusTimer_;
};

class ModulesWindow : public QDialog {
  Q_OBJECT
public:
  ModulesWindow(FaceWidget *face, const QString &calculatorsRoot, QWidget *parent = nullptr);
  void calculatorChanged(bool available);
  void refresh();
  // The operations of the buttons, for the menu and the tests; each returns the refusal (empty on success).
  QString load(int port, const QString &path);
  QString remove(int port);
  QString move(int port, int target);
  // The question the buttons ask before a change (op: NPQ_MODULE_*): what is lost; empty when there is nothing to ask.
  // *allowed is false when the port rules refuse the change, and the text is then the refusal.
  QString question(int op, int port, int to, const QString &path, bool *allowed);
  QString label(int port) const { return port >= 1 && port <= 4 ? labels_[port - 1]->text() : QString(); }
  int choiceCount(int port);
  QString choicePath(int port, int index);
  // What a port's drop-down lists besides Browse Modules... and From file...: the entries' paths in order.
  QStringList choicePaths(int port) const;
  ModuleBrowser *browser(int port);              // opens the browser for the port (the drop-down's Browse Modules...)
  QString recents() const;                       // the recently used third-party modules, one bundled file name per line
  QString status() const { return status_->text(); }
signals:
  void changed();   // a module was loaded, removed or moved: the calculator is not what it was
private:
  void fill(int port);
  void loadFromBox(int port);
  bool confirmed(int op, int port, int to, const QString &path);   // asks; false when refused or answered No
  void useModule(const QString &path);
  ModuleBrowser *browser_ = nullptr;
  int browserPort_ = 0;
  QStringList pending_ = {QString(), QString(), QString(), QString(), QString()};
  void loadFromFile(int port);
  QString report(const QString &why, const QString &done);
  FaceWidget *face_;
  QString root_;
  QLabel *labels_[4], *status_;
  QComboBox *choices_[4], *targets_[4];
  QPushButton *load_[4], *remove_[4], *move_[4];
};
}  // namespace npq
