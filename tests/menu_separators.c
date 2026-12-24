/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Host test for np_menu_separator_plan: menus are written as strings where
   '-' is a separator and any letter is an item; the expected result is the
   string after removal. */
#include "menu_separators.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void check(const char *menu, const char *expected) {
  size_t n = strlen(menu);
  bool separator[64], remove[64];
  char out[65];
  size_t k = 0;
  assert(n < 64);
  for (size_t i = 0; i < n; i++) separator[i] = menu[i] == '-';
  size_t removed = np_menu_separator_plan(separator, n, remove);
  for (size_t i = 0; i < n; i++) {
    assert(!remove[i] || separator[i]); /* only separators are removed */
    if (!remove[i]) out[k++] = menu[i];
  }
  out[k] = 0;
  if (strcmp(out, expected) || removed != n - k) {
    fprintf(stderr, "FAIL %s -> %s (expected %s)\n", menu, out, expected);
    assert(0);
  }
  /* Invariants on the result, independent of the expectation. */
  for (size_t i = 0; i < k; i++) {
    if (out[i] != '-') continue;
    assert(i > 0 && i + 1 < k && out[i + 1] != '-');
  }
}
int main(void) {
  check("", "");
  check("-", "");
  check("---", "");
  check("a", "a");
  check("a-b", "a-b");
  check("-a", "a");
  check("a-", "a");
  check("-a-", "a");
  check("a--b", "a-b");
  check("a---b-c", "a-b-c");
  check("--a--b--", "a-b");
  /* File menu with every HP-41 item hidden (non-HP-41 model). */
  check("KOSR-ab-SX", "KOSR-ab-SX");
  check("KOSR--SX", "KOSR-SX");
  /* Tools menu as built: a trailing separator after the paper items. */
  check("RMSTBDE-ppp-", "RMSTBDE-ppp");
  /* Everything between two separators hidden, and the last group hidden. */
  check("ab--cd-", "ab-cd");
  /* Exhaustive: every 0..10-item menu over {item, separator}. */
  for (unsigned n = 0; n <= 10; n++)
    for (unsigned bits = 0; bits < (1u << n); bits++) {
      char menu[16], expected[16];
      size_t e = 0;
      for (unsigned i = 0; i < n; i++) menu[i] = (bits >> i) & 1 ? '-' : 'a';
      menu[n] = 0;
      /* Reference: keep a separator iff content precedes it, content
         follows it, and the previous kept element is not a separator. */
      for (unsigned i = 0; i < n; i++) {
        if (menu[i] != '-') { expected[e++] = menu[i]; continue; }
        bool after = false;
        for (unsigned j = i + 1; j < n; j++) if (menu[j] != '-') after = true;
        if (e && expected[e - 1] != '-' && after) expected[e++] = '-';
      }
      expected[e] = 0;
      check(menu, expected);
    }
  puts("PASS menu separators: none leading, trailing or doubled (2047 exhaustive menus + named cases)");
  return 0;
}
