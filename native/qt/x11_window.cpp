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
enum { STATE, VERT, HORZ, FULL, ATOMS };
// The numbers stay the same as long as the X server runs.
const xcb_atom_t *atoms(xcb_connection_t *c) {
  static const char *const names[ATOMS] = {"_NET_WM_STATE", "_NET_WM_STATE_MAXIMIZED_VERT", "_NET_WM_STATE_MAXIMIZED_HORZ", "_NET_WM_STATE_FULLSCREEN"};
  static xcb_atom_t known[ATOMS] = {};
  if (known[FULL]) return known;
  xcb_intern_atom_cookie_t asked[ATOMS];
  for (int i = 0; i < ATOMS; i++) asked[i] = xcb_intern_atom(c, 0, uint16_t(std::strlen(names[i])), names[i]);
  for (int i = 0; i < ATOMS; i++) {
    xcb_intern_atom_reply_t *a = xcb_intern_atom_reply(c, asked[i], nullptr);
    known[i] = a ? a->atom : xcb_atom_t(XCB_ATOM_NONE);
    std::free(a);
  }
  return known;
}
// _NET_WM_STATE as the window manager has set it
bool maximizedOrFullScreen(const xcb_get_property_reply_t *r, const xcb_atom_t *atom) {
  int found = 0;
  if (r && r->format == 32 && atom[FULL]) {
    const auto *set = static_cast<const xcb_atom_t *>(xcb_get_property_value(r));
    for (int i = 0, n = xcb_get_property_value_length(r) / 4; i < n; i++)
      found |= set[i] == atom[VERT] ? 1 : set[i] == atom[HORZ] ? 2 : set[i] == atom[FULL] ? 3 : 0;
  }
  return found == 3;
}
}  // namespace

bool read(const QWidget *window, Window *now) {
  xcb_connection_t *c = connection(window);
  if (!c) return false;
  const xcb_window_t id = xcb_window_t(window->internalWinId());
  const xcb_atom_t *atom = atoms(c);
  // All questions first, then the answers: each wait for one delays the window manager's next size in a drag.
  const auto size = xcb_get_geometry(c, id);
  const auto pointer = xcb_query_pointer(c, id);
  const auto place = xcb_translate_coordinates(c, id, xcb_setup_roots_iterator(xcb_get_setup(c)).data->root, 0, 0);
  const auto state = xcb_get_property(c, 0, id, atom[STATE], XCB_ATOM_ATOM, 0, 64);
  xcb_get_geometry_reply_t *s = xcb_get_geometry_reply(c, size, nullptr);
  xcb_query_pointer_reply_t *p = xcb_query_pointer_reply(c, pointer, nullptr);
  xcb_translate_coordinates_reply_t *t = xcb_translate_coordinates_reply(c, place, nullptr);
  xcb_get_property_reply_t *r = xcb_get_property_reply(c, state, nullptr);
  const bool ok = s && p && t;
  if (ok) {
    now->size = QSize(s->width, s->height);
    now->place = QPoint(t->dst_x, t->dst_y);
    now->pointerDown = p->mask & (XCB_BUTTON_MASK_1 | XCB_BUTTON_MASK_2 | XCB_BUTTON_MASK_3);
    now->ctrl = p->mask & XCB_MOD_MASK_CONTROL;
    now->large = maximizedOrFullScreen(r, atom);
  }
  std::free(s);
  std::free(p);
  std::free(t);
  std::free(r);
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
}  // namespace npq::x11
#else
namespace npq::x11 {
bool read(const QWidget *, Window *) { return false; }
bool ask(const QWidget *, const QSize &) { return false; }
}  // namespace npq::x11
#endif
