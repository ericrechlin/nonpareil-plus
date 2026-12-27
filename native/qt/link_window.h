// SPDX-License-Identifier: GPL-2.0-or-later
// Tools > Virtual HP-IL, PIL-Box Serial Connection, Infrared Printer UDP, 82143A Printer UDP and 82143A Serial Connection:
// the small connection forms of the Windows version, on the core's links.
#pragma once
#include <QCheckBox>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QTimer>
#include "qt_bridge.h"

namespace npq {
class FaceWidget;

class LinkWindow : public QDialog {
  Q_OBJECT
public:
  LinkWindow(FaceWidget *face, npq_link kind, QWidget *parent = nullptr);
  npq_link kind() const { return kind_; }
  QString status() const { return status_->text(); }
  void setField(int i, const QString &text) { fields_[i]->setText(text); }
  QString field(int i) const { return fields_[i]->text(); }
  // Connect with what the fields say; "" when it connected, otherwise the reason (the dialog box the user would see).
  QString connectNow();
  void disconnectNow();
  void setAutoIdy(bool on);
  bool autoIdy() const { return idy_ ? idy_->isChecked() : false; }
  bool hasEdits() const;
  void discardEdits();
  void refresh();
protected:
  void showEvent(QShowEvent *e) override { QDialog::showEvent(e); timer_.start(); refresh(); }
  void hideEvent(QHideEvent *e) override { QDialog::hideEvent(e); timer_.stop(); }
private:
  FaceWidget *face_;
  npq_link kind_;
  QLineEdit *fields_[3] = {nullptr, nullptr, nullptr};
  QLabel *status_;
  QCheckBox *idy_ = nullptr;
  QTimer timer_;
};
}  // namespace npq
