// SPDX-License-Identifier: GPL-2.0-or-later
#include "link_window.h"
#include "face_widget.h"
#include <QFormLayout>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace npq {
LinkWindow::LinkWindow(FaceWidget *face, npq_link kind, QWidget *parent) : QDialog(parent), face_(face), kind_(kind) {
  static const char *const titles[] = {"Virtual HP-IL", "PIL-Box Serial Connection", "Infrared Printer UDP", "82143A Printer UDP", "82143A Serial Connection"};
  setWindowTitle(tr(titles[kind]));
  auto *layout = new QVBoxLayout(this);
  auto *form = new QFormLayout;
  QStringList labels, values;
  switch (kind) {
    case NPQ_LINK_HPIL: labels = {tr("Peer IPv4 address"), tr("Outgoing TCP port"), tr("Incoming TCP port")}; values = {"127.0.0.1", "60001", "60000"}; break;
#ifdef Q_OS_MACOS
    case NPQ_LINK_PILBOX_SERIAL: labels = {tr("PIL-Box serial device"), tr("Baud (115200 or 230400)")}; values = {"/dev/cu.usbserial", "115200"}; break;
    case NPQ_LINK_THERMAL_SERIAL: labels = {tr("Printer serial device"), tr("Baud (default 9600)")}; values = {"/dev/cu.usbserial", "9600"}; break;
#else
    case NPQ_LINK_PILBOX_SERIAL: labels = {tr("PIL-Box serial device"), tr("Baud (115200 or 230400)")}; values = {"/dev/ttyUSB0", "115200"}; break;
    case NPQ_LINK_THERMAL_SERIAL: labels = {tr("Printer serial device"), tr("Baud (default 9600)")}; values = {"/dev/ttyUSB0", "9600"}; break;
#endif
    default: labels = {tr("Printer IPv4 address"), tr("UDP port")}; values = {"127.0.0.1", "5025"}; break;
  }
  for (int i = 0; i < labels.size(); i++) {
    fields_[i] = new QLineEdit(values[i], this);
    fields_[i]->setProperty("saved", values[i]);
    form->addRow(labels[i], fields_[i]);
  }
  layout->addLayout(form);
  auto *row = new QHBoxLayout;
  auto *connectButton = new QPushButton(tr("Connect"), this), *disconnectButton = new QPushButton(tr("Disconnect"), this);
  row->addWidget(connectButton);
  row->addWidget(disconnectButton);
  row->addStretch(1);
  layout->addLayout(row);
  if (kind == NPQ_LINK_HPIL) {
    idy_ = new QCheckBox(tr("Automatic IDY frames"), this);
    layout->addWidget(idy_);
    connect(idy_, &QCheckBox::clicked, this, [this](bool on) { setAutoIdy(on); });
  }
  status_ = new QLabel(this);
  status_->setWordWrap(true);
  status_->setMinimumHeight(48);
  layout->addWidget(status_);
  layout->addStretch(1);
  connect(connectButton, &QPushButton::clicked, this, [this] {
    const QString problem = connectNow();
    if (!problem.isEmpty()) QMessageBox::warning(this, windowTitle(), problem);
  });
  connect(disconnectButton, &QPushButton::clicked, this, [this] { disconnectNow(); });
  timer_.setInterval(250);
  connect(&timer_, &QTimer::timeout, this, [this] { refresh(); });
  resize(460, 260);
}

bool LinkWindow::hasEdits() const {
  for (auto *field : fields_) if (field && field->isModified()) return true;
  return false;
}

void LinkWindow::discardEdits() {
  for (auto *field : fields_) if (field) field->setText(field->property("saved").toString());
}

void LinkWindow::refresh() {
  npq_app *a = face_->app();
  char text[400] = "";
  npq_link_status(a, kind_, text, sizeof text);
  const QString line = QString::fromUtf8(text);
  if (line != status_->text()) status_->setText(line);
  if (idy_) {
    idy_->setEnabled(npq_hpil_auto_idy_available(a));
    const bool on = npq_hpil_auto_idy_get(a);
    if (idy_->isChecked() != on) idy_->setChecked(on);
  }
}

void LinkWindow::setAutoIdy(bool on) {
  if (face_->app()) npq_hpil_auto_idy_set(face_->app(), on);
  refresh();
}

QString LinkWindow::connectNow() {
  npq_app *a = face_->app();
  if (!a) return tr("No calculator is open.");
  bool ok1 = true, ok2 = true;
  const unsigned first = fields_[1] ? fields_[1]->text().trimmed().toUInt(&ok1) : 0;
  const unsigned second = fields_[2] ? fields_[2]->text().trimmed().toUInt(&ok2) : 0;
  char message[256] = "";
  QString problem;
  if (!npq_link_ready(a, kind_)) {
    npq_link_connect(a, kind_, "", 0, 0, message, sizeof message);
    problem = QString::fromUtf8(message);
  } else if (!ok1 || !ok2 || fields_[1]->text().trimmed().isEmpty()) {
    problem = kind_ == NPQ_LINK_HPIL ? tr("Enter valid TCP ports from 1 to 65535 (incoming 0 chooses a free port).")
              : kind_ == NPQ_LINK_PILBOX_SERIAL || kind_ == NPQ_LINK_THERMAL_SERIAL ? tr("Enter a serial device and a supported baud rate.")
                                                                                    : tr("Enter a valid UDP port (1-65535).");
  } else if (!npq_link_connect(a, kind_, fields_[0]->text().trimmed().toUtf8().constData(), first, second, message, sizeof message)) {
    problem = QString::fromUtf8(message);
  }
  if (problem.isEmpty()) for (auto *field : fields_) if (field) {
    field->setProperty("saved", field->text());
    field->setModified(false);
  }
  refresh();
  return problem;
}

void LinkWindow::disconnectNow() {
  npq_link_disconnect(face_->app(), kind_);
  refresh();
}
}  // namespace npq
