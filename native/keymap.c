/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "continuous_memory.h"
#include "keymap.h"
#include <stdio.h>
#include <string.h>
#include "keymap_table.h"

const np_keymap_layout *np_keymap_layouts(unsigned *count) {
  if (count) *count = sizeof np_keymap_layouts_table / sizeof np_keymap_layouts_table[0];
  return np_keymap_layouts_table;
}

const np_keymap_layout *np_keymap_find(const char *model) {
  if (!model || !*model) return NULL;
  size_t n = strlen(model);
  for (unsigned i = 0; i < sizeof np_keymap_layouts_table / sizeof np_keymap_layouts_table[0]; i++) {
    const char *p = np_keymap_layouts_table[i].models;
    while (*p) {
      size_t w = strcspn(p, " ");
      if (w == n && !strncmp(p, model, n)) return &np_keymap_layouts_table[i];
      p += w;
      while (*p == ' ') p++;
    }
  }
  return NULL;
}

static int fold(int host) {
  return host >= 'A' && host <= 'Z' ? host - 'A' + 'a' : host;
}

bool np_keymap_lookup(const np_keymap_layout *layout, int scheme, int host,
                      int *keycode) {
  if (!layout) return false;
  host = fold(host);
  if (!host) return false;
  for (unsigned i = 0; i < layout->count; i++) {
    const np_keymap_key *k = &layout->keys[i];
    const int *list = scheme == NP_KEYMAP_ALPHABETIC ? k->alphabetic : k->semantic;
    for (unsigned j = 0; j < NP_KEYMAP_MAX_HOST && list[j]; j++)
      if (list[j] == host) {
        if (keycode) *keycode = k->code;
        return true;
      }
  }
  return false;
}

const char *np_keymap_host_name(int host, char *buf, size_t size) {
  static const struct { int code; const char *name; } named[] = {
      {NP_HOST_BACKSPACE, "Backspace"}, {NP_HOST_TAB, "Tab"},
      {NP_HOST_ENTER, "Enter"},         {NP_HOST_ESC, "Esc"},
      {NP_HOST_SPACE, "Space"},         {NP_HOST_DELETE, "Delete"},
      {NP_HOST_BACKTAB, "Shift+Tab"},   {NP_HOST_PAGE_DOWN, "Page Down"},
      /* the HP-75C's PC keys (Emu75's, native/app.c hp75_host_code) */
      {NP_HOST_LEFT, "Left"},           {NP_HOST_RIGHT, "Right"},
      {NP_HOST_UP, "Up"},               {NP_HOST_DOWN, "Down"},
      {NP_HOST_HOME, "Home"},           {NP_HOST_END, "End"},
      {NP_HOST_PAGE_UP, "Page Up"},     {NP_HOST_INSERT, "Insert"},
      {NP_HOST_CTRL_BACKSPACE, "Ctrl+Backspace"}, {NP_HOST_CTRL_DELETE, "Ctrl+Delete"},
      {10, "Ctrl+Enter"},               {NP_HOST_SHIFT, "Shift"},
      {NP_HOST_CTRL, "Ctrl"},           {NP_HOST_CAPS_LOCK, "Caps Lock"},
      {NP_HOST_CAPS_LOCK_OFF, "Caps Lock"}};
  for (unsigned i = 0; i < sizeof named / sizeof named[0]; i++)
    if (named[i].code == host) {
      snprintf(buf, size, "%s", named[i].name);
      return buf;
    }
  if (host >= NP_HOST_F1 && host <= NP_HOST_F12)
    snprintf(buf, size, "F%d", host - NP_HOST_F1 + 1);
  else if (host >= NP_HOST_SHIFT_F1 && host <= NP_HOST_SHIFT_F12)
    snprintf(buf, size, "Shift+F%d", host - NP_HOST_SHIFT_F1 + 1);
  else if (host >= 1 && host <= 26 && host != 8 && host != 9 && host != 13)
    snprintf(buf, size, "Ctrl+%c", host - 1 + 'A');   /* a Ctrl+letter's control code */
  else if (host >= 'a' && host <= 'z')
    snprintf(buf, size, "%c", host - 'a' + 'A');
  else if (host > 32 && host < 127)
    snprintf(buf, size, "%c", host);
  else
    snprintf(buf, size, "#%d", host);
  return buf;
}

const char *np_keymap_host_cap(int host, char *buf, size_t size) {
  static const struct { int code; const char *name; } named[] = {
      {NP_HOST_BACKSPACE, "Bksp"}, {NP_HOST_DELETE, "Del"}, {NP_HOST_BACKTAB, "\u21e7Tab"},
      {NP_HOST_PAGE_DOWN, "PgDn"}, {NP_HOST_SPACE, "Space"},
      {NP_HOST_LEFT, "\u2190"}, {NP_HOST_RIGHT, "\u2192"}, {NP_HOST_UP, "\u2191"},
      {NP_HOST_DOWN, "\u2193"}, {NP_HOST_PAGE_UP, "PgUp"}, {NP_HOST_INSERT, "Ins"},
      {NP_HOST_CTRL_BACKSPACE, "^Bksp"}, {NP_HOST_CTRL_DELETE, "^Del"}, {10, "^Enter"},
      {NP_HOST_SHIFT, "\u21e7"}, {NP_HOST_CTRL, "Ctrl"}, {NP_HOST_CAPS_LOCK, "Caps"}};
  for (unsigned i = 0; i < sizeof named / sizeof named[0]; i++)
    if (named[i].code == host) {
      snprintf(buf, size, "%s", named[i].name);
      return buf;
    }
  if (host >= NP_HOST_SHIFT_F1 && host <= NP_HOST_SHIFT_F12) {
    snprintf(buf, size, "\u21e7F%d", host - NP_HOST_SHIFT_F1 + 1);
    return buf;
  }
  if (host >= 1 && host <= 26 && host != 8 && host != 9 && host != 13) {
    snprintf(buf, size, "^%c", host - 1 + 'A');
    return buf;
  }
  np_keymap_host_name(host, buf, size);
  return buf[0] == '#' ? NULL : buf;
}

size_t np_keymap_help(const char *model, int scheme, char *text, size_t size) {
  const np_keymap_layout *layout = np_keymap_find(model);
  size_t out = 0;
  char name[32];
#define EMIT(...) do { \
    int w_ = snprintf(text && out < size ? text + out : NULL, \
                      text && out < size ? size - out : 0, __VA_ARGS__); \
    if (w_ > 0) out += (size_t)w_; } while (0)
  if (size && text) text[0] = '\0';
  if (!layout) return 0;
  if (layout->alpha_only) scheme = NP_KEYMAP_ALPHABETIC;
  for (unsigned i = 0; i < layout->count; i++) {
    const np_keymap_key *k = &layout->keys[i];
    const int *list = scheme == NP_KEYMAP_ALPHABETIC ? k->alphabetic : k->semantic;
    EMIT("%s\t", k->legend);
    for (unsigned j = 0; j < NP_KEYMAP_MAX_HOST && list[j]; j++)
      EMIT("%s%s", j ? " " : "", np_keymap_host_name(list[j], name, sizeof name));
    EMIT("\n");
  }
#undef EMIT
  return out;
}

size_t np_keymap_intro(const char *model, int scheme, char *text, size_t size) {
  const np_keymap_layout *layout = np_keymap_find(model);
  size_t out = 0;
#define EMIT(...) do { \
    int w_ = snprintf(text && out < size ? text + out : NULL, \
                      text && out < size ? size - out : 0, __VA_ARGS__); \
    if (w_ > 0) out += (size_t)w_; } while (0)
  if (size && text) text[0] = '\0';
  if (!layout) {
    EMIT("This skin uses the keyboard bindings in its own KML file.\n");
    return out;
  }
  if (layout->alpha_only)
    EMIT("Keyboard: the letters printed beside the keys (this model has no "
         "separate Semantic map).\n");
  else
    EMIT("Keyboard: %s map (change it in Settings).\n",
         scheme == NP_KEYMAP_ALPHABETIC ? "Alphabetic" : "Semantic");
  static const char *shift_host[] = {"", "Tab", "` (backtick)", "Shift+Tab"};
  bool any = false;
  for (int s = 1; s <= 3; s++)
    for (unsigned i = 0; i < layout->count; i++)
      if (layout->keys[i].shift == s) {
        EMIT("%s%s = %s", any ? ", " : "Shift keys: ", shift_host[s],
             layout->keys[i].legend);
        any = true;
      }
  if (any) EMIT(". Press and release a shift key, then the next key, as on the "
                "calculator.\n");
  bool on = false;
  for (unsigned i = 0; i < layout->count; i++)
    on |= !strcmp(layout->keys[i].legend, "ON");
  EMIT("Several keys can be held at once%s. Right-click a key, or drag the "
       "mouse off it, to latch it down; the next key you click or type releases "
       "the latch first. ",
       on ? " (for example hold Esc for ON and press another key)" : "");
  if (!strcmp(layout->name, "coconut-41"))
    EMIT("On a touch screen, lift your finger to run a function or wait for NULL "
         "and lift to cancel. Hold ON for half a second to latch it, or hold two "
         "keys with two fingers. Other keys latch only when the calculator is off.\n");
  else
    EMIT("On a touch screen, touch and hold a key for half a second to latch it, "
         "or hold two keys with two fingers.\n");
  const char *note = np_continuous_memory_note(model);
  if (note) EMIT("%s\n", note);
#undef EMIT
  return out;
}
