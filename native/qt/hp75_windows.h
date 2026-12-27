// SPDX-License-Identifier: GPL-2.0-or-later
// Tools > HP-75 Modules (the three front ports, the 8 KB memory module and the Expansion Pod) and Tools > Load
// Program (the files of a LIF image or an HP-75 file, checked, then copied into the HP-75's memory).
#pragma once
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QTreeWidget>
#include <functional>
#include "qt_bridge.h"

namespace npq {
class FaceWidget;

class Hp75ModulesWindow : public QDialog {
  Q_OBJECT
public:
  Hp75ModulesWindow(FaceWidget *face, QWidget *parent = nullptr);
  void refresh();
  void calculatorChanged() { status_->clear(); refresh(); }
  QString portLabel(int port) const { return labels_[port - 1]->text(); }
  QString memoryLabel() const { return memory_->text(); }
  QString podLabel() const { return pod_->text(); }
  QString status() const { return status_->text(); }
  // The actions of the buttons, without the questions the buttons ask first. Each gives "" or the reason.
  QString plug(int port, const QString &file);   // a bundled module's file name or a path
  QString remove(int port);
  QString memoryModule(bool in);
  QString expansionPod(int kb);                  // 0 takes it away
  int choiceCount() const { return choices_[0]->count(); }
  QString choiceFile(int i) const;               // "" for Choose... and From file...
private:
  void ask(int port);
  void fill();
  FaceWidget *face_;
  QLabel *labels_[3], *memory_, *pod_, *status_;
  QComboBox *choices_[3], *podSize_;
  QPushButton *load_[3], *remove_[3], *memoryButton_, *podButton_;
};

// Tools > HP-75 HP-IL Devices: the drives HDRIVE1 and HDRIVE2 (an image each, write protection), the printer and DOSLINK (an input and an
// output file), on the loop in the order the HP-75 sees them. A change applies at once, to this HP-75 and every one opened after, and is kept.
class Hp75HpilWindow : public QDialog {
  Q_OBJECT
public:
  Hp75HpilWindow(FaceWidget *face, QWidget *parent = nullptr);
  void refresh();
  void calculatorChanged() { status_->clear(); refresh(); }
  static void loadSettings(npq_hpil_devices *h);   // the folder's files, then what the user chose
  static void startup();                           // sets the defaults every HP-75 gets (Windows does this at start)
  QString status() const { return status_->text(); }
  QString imagePath(int drive) const { return path_[drive]->text(); }
  QString imageNote(int drive) const { return about_[drive]->text(); }
  QString dosIn() const { return dosIn_->text(); }
  QString dosOut() const { return dosOut_->text(); }
  bool onLoop(unsigned device) const;
  // The actions of the buttons, without the file dialogs: each reports through status(); "" or the reason it was refused.
  QString setOnLoop(unsigned device, bool on);
  QString chooseImage(int drive, const QString &path);
  QString newImage(int drive, unsigned medium, const QString &path);
  QString eject(int drive);
  QString setWriteProtected(int drive, bool on);
  QString chooseDosIn(const QString &path);       // "" is None
  QString chooseDosOut(const QString &path);
  void clearPointer();
protected:
  void showEvent(QShowEvent *e) override { QDialog::showEvent(e); timer_.start(250); }
  void hideEvent(QHideEvent *e) override { timer_.stop(); QDialog::hideEvent(e); }
private:
  QTimer timer_;
  void apply(const npq_hpil_devices &h, const QString &status);
  void refreshDrive(int i, bool opening);
  uint64_t seen_[2] = {};
  void save(const npq_hpil_devices &h);
  FaceWidget *face_;
  QLabel *path_[2], *about_[2], *dosIn_, *dosOut_, *status_;
  QCheckBox *drive_[2], *protect_[2], *printer_, *dos_;
  QPushButton *choose_[2], *new_[2], *eject_[2], *inChoose_, *inNone_, *outChoose_, *outNone_, *clear_;
};

class Hp75LoadWindow : public QDialog {
  Q_OBJECT
public:
  // Reads `path`; ok() false with error() when it cannot be read.
  Hp75LoadWindow(FaceWidget *face, const QString &path, QWidget *parent = nullptr);
  ~Hp75LoadWindow() override;
  bool ok() const { return set_ != nullptr; }
  QString error() const { return error_; }
  int rows() const { return tree_->topLevelItemCount(); }
  QString rowText(int row, int column) const { return tree_->topLevelItem(row)->text(column); }
  bool isChecked(int row) const;
  bool isLoadable(int row) const;
  void setChecked(int row, bool on);
  // Load the checked files; `replace(name)` answers "already in the HP-75's memory. Replace it?". Gives the report.
  QString loadChecked(const std::function<bool(const QString &)> &replace, int *loaded = nullptr);
private:
  FaceWidget *face_;
  npq_hp75_set *set_ = nullptr;
  QString error_;
  QTreeWidget *tree_;
};
}  // namespace npq
