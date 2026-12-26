// SPDX-License-Identifier: GPL-2.0-or-later
#include "x11_window.h"
#ifdef NPQ_XCB
#include <QGuiApplication>
#include <cstdlib>
#include <xcb/xcb.h>

namespace npq::x11 {
namespace {
xcb_connection_t *connection(const QWidget *window) {
  auto *x11 = qGuiApp->nativeInterface<QNativeInterface::QX11Application>();
  return x11 && window->internalWinId() ? x11->connection() : nullptr;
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
}  // namespace npq::x11
#else
namespace npq::x11 {
bool read(const QWidget *, Window *) { return false; }
bool ask(const QWidget *, const QSize &) { return false; }
}  // namespace npq::x11
#endif
