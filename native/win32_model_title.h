/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_WIN32_MODEL_TITLE_H
#define NP_WIN32_MODEL_TITLE_H
static inline const char *np_model_title_prefix(const char *title) {
  return title[0] >= '0' && title[0] <= '9' ? "HP-" : "";
}

#ifdef _WIN32
#include <windows.h>
#include "app.h"
#include <stdio.h>

static inline void np_set_model_caption(HWND window, const np_app *calculator) {
  const char *title = calculator->kml->title;
  if (!title || !*title) title = calculator->kml->model;
  char caption[512];
  snprintf(caption, sizeof caption, "%s%s - Nonpareil+", np_model_title_prefix(title), title);
  SetWindowTextA(window, caption);
}
#endif
#endif
