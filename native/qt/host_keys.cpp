// SPDX-License-Identifier: GPL-2.0-or-later
#include "host_keys.h"

namespace npq {
// The host codes of native/keymap.h, which this file may not include (C only).
enum {
  HostBackspace = 8, HostTab = 9, HostEnter = 13, HostEsc = 27, HostSpace = 32, HostDelete = 127,
  HostF1 = 0x1001, HostPageDown = 0x1100, HostBackTab = 0x1101, HostLeft = 0x1102, HostRight = 0x1103,
  HostUp = 0x1104, HostDown = 0x1105, HostHome = 0x1106, HostEnd = 0x1107, HostPageUp = 0x1108,
  HostInsert = 0x1109, HostCtrlBackspace = 0x110a, HostCtrlDelete = 0x110b, HostShiftF1 = 0x1201,
  HostShift = 0x1300, HostCtrl = 0x1301, HostCapsLock = 0x1302, HostCapsLockOff = 0x1303
};

int hostKey(const QKeyEvent *e, bool hp75) {
  const Qt::KeyboardModifiers mods = e->modifiers();
  const bool shift = mods & Qt::ShiftModifier, ctrl = calculatorCtrl(mods);
  const int key = e->key();
  // The key left of 1 is the second shift prefix, whatever character the layout puts there.
#ifdef Q_OS_MACOS
  const unsigned grave = macKeyNumber(0, 0x32);   // kVK_ANSI_Grave
#else
  const unsigned grave = 49;
#endif
  if (keyNumber(e) == grave) return '`';
  // Ctrl+Tab is no key of a calculator; on the HP-75C Tab is TAB, whatever is held.
  if (key == Qt::Key_Tab) return ctrl && !hp75 ? 0 : HostTab;
  if (key == Qt::Key_Backtab) return HostBackTab;
  if (hp75) {
    if (key == Qt::Key_Shift) return HostShift;
#ifdef Q_OS_MACOS
    if (key == Qt::Key_Meta) return HostCtrl;   // the physical Control key
#else
    if (key == Qt::Key_Control) return HostCtrl;
#endif
    if (key == Qt::Key_CapsLock) {
#ifdef Q_OS_MACOS
      // Cocoa sends a press when Caps Lock becomes active and a release when it clears.
      return e->type() == QEvent::KeyRelease ? HostCapsLockOff : HostCapsLock;
#else
      // The XKB Lock modifier describes the state *before* this press.
      return (e->nativeModifiers() & 2u) ? HostCapsLockOff : HostCapsLock;
#endif
    }
    if (shift && !ctrl && key >= Qt::Key_F1 && key <= Qt::Key_F11) return HostShiftF1 + (key - Qt::Key_F1);
    if (ctrl && key == Qt::Key_Delete) return HostCtrlDelete;
    if (ctrl && key == Qt::Key_Backspace) return HostCtrlBackspace;
    // Emu75's Ctrl keys, sent as the control codes the Windows keyboard gives: Ctrl+E EDIT, Ctrl+F FETCH, Ctrl+R RUN,
    // Ctrl+T SST and Ctrl+Enter CMDS.
    if (ctrl && !(mods & Qt::AltModifier)) {
      if (key == Qt::Key_E || key == Qt::Key_F || key == Qt::Key_R || key == Qt::Key_T) return key - Qt::Key_A + 1;
      if (key == Qt::Key_Return || key == Qt::Key_Enter) return 10;
    }
    switch (key) {
      case Qt::Key_Left: return HostLeft;
      case Qt::Key_Right: return HostRight;
      case Qt::Key_Up: return HostUp;
      case Qt::Key_Down: return HostDown;
      case Qt::Key_Home: return HostHome;
      case Qt::Key_End: return HostEnd;
      case Qt::Key_PageUp: return HostPageUp;
      case Qt::Key_Insert: return HostInsert;
      default: break;
    }
  }
  if (key >= Qt::Key_F1 && key <= Qt::Key_F11) return HostF1 + (key - Qt::Key_F1);
  if (key == Qt::Key_Delete) return HostDelete;
  if (key == Qt::Key_PageDown) return HostPageDown;
  if (key == Qt::Key_Backspace) return HostBackspace;
  if (key == Qt::Key_Return || key == Qt::Key_Enter) return HostEnter;
  if (key == Qt::Key_Escape) return HostEsc;
  if (key == Qt::Key_Space) return HostSpace;
  const QString text = e->text();
  if (!text.isEmpty()) {
    const ushort c = text.at(0).unicode();
    // The HP-75 types text as delivered. Other models map letters to key names.
    if (c >= 33 && c < 127) return (!hp75 && c >= 'A' && c <= 'Z') ? c + 32 : c;
  }
  return 0;
}
}  // namespace npq
