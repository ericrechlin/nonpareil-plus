// SPDX-License-Identifier: GPL-2.0-or-later
// One settings store for the Qt front end. Linux keeps QSettings' native INI file.
// macOS NativeFormat goes through cfprefsd and ignores HOME, so the store is an INI file too.
#pragma once
#include <QSettings>

namespace npq {
inline QSettings::Format settingsFormat() {
#ifdef Q_OS_MACOS
  return QSettings::IniFormat;
#else
  return QSettings::NativeFormat;
#endif
}
}  // namespace npq
