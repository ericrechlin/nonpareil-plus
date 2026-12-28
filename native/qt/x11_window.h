// SPDX-License-Identifier: GPL-2.0-or-later
// What Qt does not tell or offer about a window under X11. Everywhere else (Wayland, macOS, a build without
// libxcb) each function answers false.
#pragma once
#include <QPoint>
#include <QSize>
#include <QWidget>

namespace npq::x11 {
struct Window {
  QSize size;            // the size it really has, in the screen's own pixels
  QPoint place;          // and where its upper left corner is, without the frame
  bool pointerDown;      // a mouse button is held, also while the window manager has the pointer for a drag
  bool ctrl;             // the Ctrl key is held
  bool large;            // maximized or full screen, which Qt may not know yet
};
bool read(const QWidget *window, Window *now);
// Asks the window manager for a size in the screen's own pixels. (QWidget::resize sends nothing when Qt believes that
// the window has that size already.)
bool ask(const QWidget *window, const QSize &size);
}  // namespace npq::x11
