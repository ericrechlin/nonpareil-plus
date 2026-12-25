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
// The number of a physical key on macOS. Qt gives no scan code there (always 0), only the Mac's virtual key code, in
// which 0 is a key too, the letter A: those codes stand above the scan codes, so none of them is 0. A scan code that
// is there counts first. Compiled everywhere, so that the test of it runs everywhere.
constexpr quint32 macKeyNumber(quint32 scanCode, quint32 virtualKey) {
  return scanCode ? scanCode & 0x1ff : 0x200 + (virtualKey & 0x1ff);
}
inline quint32 keyNumber(const QKeyEvent *event) {
#ifdef Q_OS_MACOS
  return macKeyNumber(event->nativeScanCode(), event->nativeVirtualKey());
#else
  return event->nativeScanCode() & 0x1ff;
#endif
}
// The source number that identifies a physical key to the core's rollover logic.
inline int keySource(const QKeyEvent *event) { return 0x10000 + int(keyNumber(event)); }
}  // namespace npq
