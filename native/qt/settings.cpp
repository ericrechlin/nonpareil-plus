/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "settings.h"

#include <QSettings>

#ifdef Q_OS_MACOS
// QSettings' own store, unchecked: the check below reads through /proc, which only Linux has. An INI file, because
// NativeFormat goes through cfprefsd there and ignores HOME.
QSettings &npq::settings() {
  static QSettings settings(QSettings::IniFormat, QSettings::UserScope, "nonpareil-plus", "nonpareil-plus");
  return settings;
}

QString npq::settingsNotice() { return QString(); }
#else
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

// QSettings writes a new file and renames it, but does not see that its last write failed, on a full disk: the settings
// were an empty file then. This is its own format in the same file; only that write is made, and checked, here.
namespace {

QString notice;
bool closed;   // the file is there and could not be read: nothing is written over it

// QSettings itself reads the file that is open, by a name that is not the one it is just working on.
bool readFile(QIODevice &device, QSettings::SettingsMap &map) {
  auto *file = qobject_cast<QFileDevice *>(&device);
  if (!file) return false;
  const QSettings text(QString("/proc/self/fd/%1").arg(file->handle()), QSettings::NativeFormat);
  for (const QString &key : text.allKeys()) map.insert(key, text.value(key));
  return text.status() == QSettings::NoError && (file->size() == 0 || !map.isEmpty());
}

// The file has a switch or a number as a text, a list of one as its only member and an empty list as nothing.
bool same(const QVariant &set, const QVariant &read) {
  if (set.typeId() == QMetaType::QByteArray) return set.toByteArray() == read.toByteArray();
  if (set.typeId() == QMetaType::QStringList || read.typeId() == QMetaType::QStringList) return set.toStringList() == read.toStringList();
  return set.toString() == read.toString();
}

bool writeFile(QIODevice &device, const QSettings::SettingsMap &map) {
  auto *file = qobject_cast<QFileDevice *>(&device);
  if (closed || !file) return false;
  const QTemporaryDir folder(QFileInfo(file->fileName()).absolutePath() + "/.settings-XXXXXX");
  if (!folder.isValid()) return false;
  QFile made(folder.filePath("settings"));
  {
    QSettings text(made.fileName(), QSettings::NativeFormat);
    for (auto i = map.begin(); i != map.end(); ++i) text.setValue(i.key(), i.value());
    text.sync();
  }
  QSettings::SettingsMap written;
  if (!made.open(QIODevice::ReadOnly) || !readFile(made, written) || written.size() != map.size()) return false;
  for (auto i = map.begin(); i != map.end(); ++i)
    if (!same(i.value(), written.value(i.key()))) return false;
  const QByteArray bytes = made.readAll();
  return bytes.size() == made.size() && file->write(bytes) == bytes.size() && file->flush();
}

QSettings::Format checkedFormat() {
  static const QSettings::Format format = QSettings::registerFormat("conf", readFile, writeFile);
  return format;
}

void check() {
  const QString path = QSettings(QSettings::NativeFormat, QSettings::UserScope, "nonpareil-plus", "nonpareil-plus").fileName();
  QFile file(path);
  if (!file.exists()) return;
  QSettings::SettingsMap map;
  const bool opened = file.open(QIODevice::ReadOnly);
  if (opened && file.size() > 0 && readFile(file, map)) return;
  const QString look = "\n\n" + QObject::tr("Look at File > Settings, above all at Auto Save On Exit and Auto Save Files.");
  if (opened && file.size() == 0) {
    notice = QObject::tr("The settings were lost, their file is empty. That can happen when the disk is full. They start again from their defaults.") +
             look + "\n\n" + path;
    return;
  }
  const QString aside = QFileInfo(path).path() + "/nonpareil-plus-damaged-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmsszzz") + ".conf";
  file.close();
  closed = !opened || !QFile::rename(path, aside);
  notice = QObject::tr("The settings cannot be read. They start again from their defaults.") + look + "\n\n" +
           (closed ? QObject::tr("Changes to the settings are not saved as long as this file is there:\n%1").arg(path)
                   : QObject::tr("The file is kept as:\n%1").arg(aside));
}

}  // namespace

QSettings &npq::settings() {
  static const bool checked = (check(), true);
  static QSettings settings(checked ? checkedFormat() : QSettings::NativeFormat, QSettings::UserScope, "nonpareil-plus", "nonpareil-plus");
  return settings;
}

QString npq::settingsNotice() {
  settings();
  return notice;
}
#endif
