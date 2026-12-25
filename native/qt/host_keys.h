// SPDX-License-Identifier: GPL-2.0-or-later
// Qt key events as the shared host key codes of native/keymap.h (the core maps them to calculator keys).
#pragma once
#include <QKeyEvent>

namespace npq {
// Calculator Ctrl: the physical Control key. On macOS Qt maps ControlModifier to Command.
inline bool calculatorCtrl(Qt::KeyboardModifiers mods) {
#ifdef Q_OS_MACOS
  return mods & Qt::MetaModifier;
#else
  return mods & Qt::ControlModifier;
#endif
}
// What a key press sends: 0 for none. `hp75` selects the HP-75C's cursor keys and modifier keys.
int hostKey(const QKeyEvent *event, bool hp75);
// The source number that identifies a physical key to the core's rollover logic.
inline int keySource(const QKeyEvent *event) { return 0x10000 + int(event->nativeScanCode() & 0x1ff); }
}  // namespace npq
