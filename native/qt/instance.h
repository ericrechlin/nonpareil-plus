// SPDX-License-Identifier: GPL-2.0-or-later
// Settings > Single Instance and Single Instance per Calculator. Every running window listens on a local socket in a folder of the
// user's runtime directory; a later launch asks them (the Windows version asks over WM_COPYDATA): Single Instance hands the launch to the
// first window that answers, per Calculator brings forward the window that already shows the requested model.
#pragma once
#include <QLocalServer>
#include <QObject>
#include <QString>

namespace npq {
class MainWindow;

class InstanceServer : public QObject {
  Q_OBJECT
public:
  explicit InstanceServer(MainWindow *window, QObject *parent = nullptr);
  ~InstanceServer() override;
  bool listen();
  QString name() const { return name_; }
private:
  void handle(QLocalSocket *socket);
  MainWindow *window_;
  QLocalServer server_;
  QString name_;
};

// macOS hands the program the files the user opens in the Finder as events, not as arguments: the running window opens them.
class FileOpener : public QObject {
  Q_OBJECT
public:
  explicit FileOpener(MainWindow *window) : window_(window) {}
protected:
  bool eventFilter(QObject *watched, QEvent *event) override;
private:
  MainWindow *window_;
};

// Hand a launch to a running window. single: any other window takes it (document may be empty: it is only brought forward); otherwise
// perModel with a model: a window already showing that model is brought forward and the document is not opened again. True when handled:
// the caller exits. folder overrides where the sockets are (the tests).
bool handOverLaunch(bool single, bool perModel, const QString &document, const QString &model, const QString &folder = QString());
QString instanceFolder();
}  // namespace npq
