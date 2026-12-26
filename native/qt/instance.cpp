// SPDX-License-Identifier: GPL-2.0-or-later
#include "instance.h"
#include "main_window.h"
#include <QFileOpenEvent>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QLocalSocket>
#include <QStandardPaths>
#include <QTimer>

namespace npq {
QString instanceFolder() {
  const QString env = qEnvironmentVariable("NPQ_INSTANCE_DIR");
  if (!env.isEmpty()) return env;
  QString base = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
  if (base.isEmpty()) base = QDir::tempPath() + "/nonpareil-plus-" + qEnvironmentVariable("USER", "user");
  return base + "/nonpareil-plus";
}

InstanceServer::InstanceServer(MainWindow *window, QObject *parent) : QObject(parent), window_(window) {
  connect(&server_, &QLocalServer::newConnection, this, [this] {
    while (QLocalSocket *s = server_.nextPendingConnection()) {
      connect(s, &QLocalSocket::readyRead, this, [this, s] { handle(s); });
      connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
    }
  });
}
InstanceServer::~InstanceServer() { server_.close(); QFile::remove(name_); }

bool InstanceServer::listen() {
  QDir().mkpath(instanceFolder());
  QFile::setPermissions(instanceFolder(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
  name_ = instanceFolder() + "/" + QString::number(QCoreApplication::applicationPid());
  QLocalServer::removeServer(name_);
  server_.setSocketOptions(QLocalServer::UserAccessOption);
  return server_.listen(name_);
}

// One request per line: "RAISE", "OPEN\t<path or name>", "MODEL\t<id>". The answer is one line: OK, YES or NO.
void InstanceServer::handle(QLocalSocket *socket) {
  while (socket->canReadLine()) {
    const QStringList f = QString::fromUtf8(socket->readLine()).trimmed().split('\t');
    QByteArray answer = "NO\n";
    if (f.value(0) == "MODEL") {
      if (window_->modelId().compare(f.value(1), Qt::CaseInsensitive) == 0) { window_->bringForward(); answer = "YES\n"; }
    } else if (f.value(0) == "OPEN") {
      // Answered first, opened after: opening can take long or stop at a message box, and a launch left without its answer
      // would start a second window.
      window_->bringForward();
      const QString document = f.value(1);
      if (!document.isEmpty()) QTimer::singleShot(0, window_, [w = window_, document] { w->openDocument(document); });
      answer = "OK\n";
    } else if (f.value(0) == "RAISE") {
      window_->bringForward();
      answer = "OK\n";
    } else if (f.value(0) == "PING") {
      answer = "OK\n";
    }
    socket->write(answer);
    socket->flush();
  }
}

bool FileOpener::eventFilter(QObject *watched, QEvent *event) {
  if (event->type() != QEvent::FileOpen) return QObject::eventFilter(watched, event);
  const QString document = static_cast<QFileOpenEvent *>(event)->file();
  window_->bringForward();
  // After the event: opening can stop at a message box.
  if (!document.isEmpty()) QTimer::singleShot(0, window_, [w = window_, document] { w->openDocument(document); });
  return true;
}

// What a running window says to a request: its answer, or an empty string when nothing answers (a leftover socket of a window that
// closed without cleaning up is removed).
static QString ask(const QString &socketPath, const QString &request) {
  QLocalSocket s;
  s.connectToServer(socketPath);
  if (!s.waitForConnected(500)) {
    if (s.error() == QLocalSocket::ConnectionRefusedError || s.error() == QLocalSocket::ServerNotFoundError) QFile::remove(socketPath);
    return QString();
  }
  s.write(request.toUtf8() + "\n");
  s.flush();
  if (!s.waitForReadyRead(3000)) return QString();
  return QString::fromUtf8(s.readLine()).trimmed();
}

bool handOverLaunch(bool single, bool perModel, const QString &document, const QString &model, const QString &folder) {
  if (!single && !(perModel && !model.isEmpty())) return false;
  const QString dir = folder.isEmpty() ? instanceFolder() : folder;
  const QString self = dir + "/" + QString::number(QCoreApplication::applicationPid());
  const QStringList sockets = QDir(dir).entryList(QDir::System | QDir::Files | QDir::NoDotAndDotDot, QDir::Time);
  for (const QString &file : sockets) {
    const QString path = dir + "/" + file;
    if (path == self) continue;
    if (single) {
      // Single Instance wins when both are set: the first window that answers takes the launch.
      if (ask(path, "PING") != "OK") continue;
      return ask(path, document.isEmpty() ? "RAISE" : "OPEN\t" + document) == "OK";
    }
    if (ask(path, "MODEL\t" + model) == "YES") return true;
  }
  return false;
}
}  // namespace npq
