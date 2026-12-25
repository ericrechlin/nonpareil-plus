/* SPDX-License-Identifier: GPL-2.0-or-later */
// The program's settings, nonpareil-plus.conf in the user's configuration folder.
#pragma once

#include <QString>

class QSettings;

namespace npq {

QSettings &settings();
QString settingsNotice();   // what to say at the start when the file was empty or damaged; empty otherwise

}  // namespace npq
