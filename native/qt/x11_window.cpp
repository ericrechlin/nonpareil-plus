// SPDX-License-Identifier: GPL-2.0-or-later
#include "x11_window.h"
// A machine with libxcb may still have a Qt build without its X11 interface.
#if defined(NPQ_XCB) && defined(QT_FEATURE_xcb) && QT_FEATURE_xcb == 1
#include <QGuiApplication>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <xcb/xcb.h>

namespace npq::x11 {
namespace {
xcb_connection_t *connection(const QWidget *window) {
  auto *x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
  return x11 && window->internalWinId() ? x11->connection() : nullptr;
}
// _NET_WM_STATE as the window manager has set it
bool maximizedOrFullScreen(xcb_connection_t *c, xcb_window_t id) {
  static const char *const names[] = {"_NET_WM_STATE", "_NET_WM_STATE_MAXIMIZED_VERT", "_NET_WM_STATE_MAXIMIZED_HORZ", "_NET_WM_STATE_FULLSCREEN"};
  static xcb_atom_t atoms[4] = {};
  for (int i = 0; i < 4 && !atoms[3]; i++) {   // the numbers stay the same as long as the X server runs
    xcb_intern_atom_reply_t *a = xcb_intern_atom_reply(c, xcb_intern_atom(c, 0, uint16_t(std::strlen(names[i])), names[i]), nullptr);
    if (!a) return false;
    atoms[i] = a->atom;
    std::free(a);
  }
  xcb_get_property_reply_t *r = xcb_get_property_reply(c, xcb_get_property(c, 0, id, atoms[0], XCB_ATOM_ATOM, 0, 64), nullptr);
  int found = 0;
  if (r && r->format == 32) {
    const auto *set = static_cast<const xcb_atom_t *>(xcb_get_property_value(r));
    for (int i = 0, n = xcb_get_property_value_length(r) / 4; i < n; i++)
      found |= set[i] == atoms[1] ? 1 : set[i] == atoms[2] ? 2 : set[i] == atoms[3] ? 3 : 0;
  }
  std::free(r);
  return found == 3;
}
}  // namespace

bool read(const QWidget *window, Window *now) {
  xcb_connection_t *c = connection(window);
  if (!c) return false;
  const xcb_window_t id = xcb_window_t(window->internalWinId());
  const auto size = xcb_get_geometry(c, id);
  const auto pointer = xcb_query_pointer(c, id);
  xcb_get_geometry_reply_t *s = xcb_get_geometry_reply(c, size, nullptr);
  xcb_query_pointer_reply_t *p = xcb_query_pointer_reply(c, pointer, nullptr);
  const bool ok = s && p;
  if (ok) {
    now->size = QSize(s->width, s->height);
    now->pointerDown = p->mask & (XCB_BUTTON_MASK_1 | XCB_BUTTON_MASK_2 | XCB_BUTTON_MASK_3);
    now->large = maximizedOrFullScreen(c, id);
  }
  std::free(s);
  std::free(p);
  return ok;
}

bool ask(const QWidget *window, const QSize &size) {
  xcb_connection_t *c = connection(window);
  if (!c || size.isEmpty()) return false;
  const uint32_t values[] = {uint32_t(size.width()), uint32_t(size.height())};
  xcb_configure_window(c, xcb_window_t(window->internalWinId()), XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT, values);
  xcb_flush(c);
  return true;
}

bool setAspect(const QWidget *window, const QSize &shape, const QSize &beside, const QSize &now) {
  xcb_connection_t *c = connection(window);
  if (!c) return false;
  const xcb_window_t id = xcb_window_t(window->internalWinId());
  // ICCCM 4.1.2.3: 18 words. The rest of them is Qt's (the smallest size, the place) and stays.
  enum { FLAGS, MIN_ASPECT = 11, MAX_ASPECT = 13, BASE = 15, WORDS = 18 };
  constexpr uint32_t kAspect = 1 << 7, kBase = 1 << 8;
  uint32_t hints[WORDS] = {}, before[WORDS] = {};
  xcb_get_property_reply_t *r = xcb_get_property_reply(c, xcb_get_property(c, 0, id, XCB_ATOM_WM_NORMAL_HINTS, XCB_ATOM_WM_SIZE_HINTS, 0, WORDS), nullptr);
  if (r && r->format == 32) std::memcpy(before, xcb_get_property_value(r), std::min<size_t>(sizeof before, xcb_get_property_value_length(r)));
  std::free(r);
  std::memcpy(hints, before, sizeof hints);
  if (shape.isEmpty()) {
    hints[FLAGS] &= ~(kAspect | kBase);
    std::fill(hints + MIN_ASPECT, hints + BASE + 2, 0);
  } else {
    hints[FLAGS] |= kAspect | kBase;
    constexpr double kScale = 100000;
    // Some managers count the menu even with an explicit base height. Give all of
    // them the whole window's ratio at this width. Round only in the final hint.
    const double w = std::max(1, now.width());
    const double ratio = (w + beside.width()) / (w * shape.height() / shape.width() + beside.height());
    // A manager that reads new hints places the window anew (Mutter, around its middle), which shows as a jump in a drag. So a
    // ratio that is right to a pixel at this size stays.
    if ((before[FLAGS] & kAspect) && before[MIN_ASPECT + 1] == uint32_t(kScale) && before[MAX_ASPECT + 1] == uint32_t(kScale)) {
      const double set = (double(before[MIN_ASPECT]) + before[MAX_ASPECT]) / 2 / kScale;
      if (std::abs(set / ratio - 1) * std::min(now.width() + beside.width(), now.height() + beside.height()) <= 1) return true;
    }
    const double pixel = 0.5 / std::max(100, std::min(now.width(), now.height()));
    hints[MIN_ASPECT] = uint32_t(kScale * ratio * (1 - pixel));
    hints[MAX_ASPECT] = uint32_t(kScale * ratio * (1 + pixel));
    hints[MIN_ASPECT + 1] = hints[MAX_ASPECT + 1] = uint32_t(kScale);
    hints[BASE] = hints[BASE + 1] = 0;
  }
  if (std::memcmp(hints, before, sizeof hints) == 0) return true;
  xcb_change_property(c, XCB_PROP_MODE_REPLACE, id, XCB_ATOM_WM_NORMAL_HINTS, XCB_ATOM_WM_SIZE_HINTS, 32, WORDS, hints);
  xcb_flush(c);
  return true;
}

bool hintsWritten(const QByteArray &type, const void *event) {
  if (type != "xcb_generic_event_t") return false;
  auto *e = static_cast<const xcb_generic_event_t *>(event);
  return (e->response_type & ~0x80) == XCB_PROPERTY_NOTIFY &&
         reinterpret_cast<const xcb_property_notify_event_t *>(e)->atom == XCB_ATOM_WM_NORMAL_HINTS;
}
}  // namespace npq::x11
#else
namespace npq::x11 {
bool read(const QWidget *, Window *) { return false; }
bool ask(const QWidget *, const QSize &) { return false; }
bool setAspect(const QWidget *, const QSize &, const QSize &, const QSize &) { return false; }
bool hintsWritten(const QByteArray &, const void *) { return false; }
}  // namespace npq::x11
#endif
