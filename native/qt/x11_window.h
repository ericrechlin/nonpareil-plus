// SPDX-License-Identifier: GPL-2.0-or-later
// What Qt does not tell or offer about a window under X11. Everywhere else (Wayland, macOS, a build without
// libxcb) each function answers false.
#pragma once
#include <QSize>
#include <QWidget>

namespace npq::x11 {
struct Window {
  QSize size;            // the size it really has, in the screen's own pixels
  bool pointerDown;      // a mouse button is held, also while the window manager has the pointer for a drag
  bool large;            // maximized or full screen, which Qt may not know yet
};
bool read(const QWidget *window, Window *now);
// Asks the window manager for a size in the screen's own pixels. (QWidget::resize sends nothing when Qt believes that
// the window has that size already.)
bool ask(const QWidget *window, const QSize &size);
// Tells the window manager the proportions to hold while it resizes the window (WM_NORMAL_HINTS): those of `shape`, for what is
// left of the window without `beside` (the menu bar), in the screen's own pixels, give or take half a pixel at the size `now`: held
// exactly, a window manager would cut a pixel off a size that is rounded already. An empty shape: any size.
bool setAspect(const QWidget *window, const QSize &shape, const QSize &beside, const QSize &now);
// Whether a native event says that those hints were written, by whomever: Qt writes them anew without the proportions.
bool hintsWritten(const QByteArray &type, const void *event);
}  // namespace npq::x11
