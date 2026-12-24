/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Shared keyboard map (doc/native/keyboard-mapping.md).  The table is
   generated from native/keymaps.txt by tools/keymap.py. */
#ifndef NP_KEYMAP_H
#define NP_KEYMAP_H
#include <stdbool.h>
#include <stddef.h>

/* Host key codes: printable keys are their character (letters lowercase). */
enum {
  NP_HOST_BACKSPACE = 8, NP_HOST_TAB = 9, NP_HOST_ENTER = 13, NP_HOST_ESC = 27,
  NP_HOST_SPACE = 32, NP_HOST_DELETE = 127, NP_HOST_F1 = 0x1001,
  NP_HOST_F12 = 0x100c, NP_HOST_PAGE_DOWN = 0x1100, NP_HOST_BACKTAB = 0x1101,
  /* the HP-75C's cursor keys (native/app.c, hp75_type) */
  NP_HOST_LEFT = 0x1102, NP_HOST_RIGHT = 0x1103, NP_HOST_UP = 0x1104,
  NP_HOST_DOWN = 0x1105, NP_HOST_HOME = 0x1106, NP_HOST_END = 0x1107,
  NP_HOST_PAGE_UP = 0x1108, NP_HOST_INSERT = 0x1109,
  /* the HP-75C's Emu75/DOS chords: Ctrl+Backspace and Ctrl+Delete (-LINE),
     and Shift+F1 to Shift+F12 */
  NP_HOST_CTRL_BACKSPACE = 0x110a, NP_HOST_CTRL_DELETE = 0x110b,
  NP_HOST_SHIFT_F1 = 0x1201, NP_HOST_SHIFT_F12 = 0x120c,
  /* the PC's modifiers on their own: the HP-75C's SHIFT, CTL and LOCK;
     Caps Lock as the press that turns it on, or off */
  NP_HOST_SHIFT = 0x1300, NP_HOST_CTRL = 0x1301, NP_HOST_CAPS_LOCK = 0x1302,
  NP_HOST_CAPS_LOCK_OFF = 0x1303
};
/* The Topcat printer control is outside the keyboard matrix. */
enum { NP_KEYMAP_PAPER_ADVANCE = 255 };
enum { NP_KEYMAP_SEMANTIC = 0, NP_KEYMAP_ALPHABETIC = 1 };
#define NP_KEYMAP_MAX_HOST 8

typedef struct {
  short code;              /* KML user keycode or a non-matrix control */
  const char *legend;      /* primary legend, UTF-8 */
  unsigned char shift;     /* 1-3 for prefix keys, else 0 */
  int semantic[NP_KEYMAP_MAX_HOST];   /* 0-terminated host keys */
  int alphabetic[NP_KEYMAP_MAX_HOST];
  const char *label;       /* letter printed beside the key (A-E, A-F), or NULL */
} np_keymap_key;
typedef struct {
  const char *name, *models; /* models: space separated KML model strings */
  bool alpha_only;
  unsigned count;
  const np_keymap_key *keys; /* reading order */
} np_keymap_layout;

const np_keymap_layout *np_keymap_layouts(unsigned *count);
const np_keymap_layout *np_keymap_find(const char *model);
/* Calculator key for a host key, or false when the scheme has none. */
bool np_keymap_lookup(const np_keymap_layout *layout, int scheme, int host,
                      int *keycode);
/* Display name of a host key ("Tab", "Shift+Tab", "Q", "`"). */
const char *np_keymap_host_name(int host, char *buf, size_t size);
/* The same, short enough to print on a key cap (Help > Show Keyboard Mappings):
   "Bksp", "Del", "PgDn", "Shift Tab" become shorter; NULL for a key with no printable name. */
const char *np_keymap_host_cap(int host, char *buf, size_t size);
/* Plain-text help for a model: one "legend<TAB>keys" line per key.  Returns
   the length that would have been written (snprintf style). */
size_t np_keymap_help(const char *model, int scheme, char *text, size_t size);
/* Lines above the table: scheme, shift keys, multi-key input. */
size_t np_keymap_intro(const char *model, int scheme, char *text, size_t size);
#endif
