/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Help > HP Documentation's entries (native/hp_docs.c). */
#include "hp_docs.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static size_t count_in(const np_doc_link *l, size_t n, int menu)
{
  size_t c = 0;
  for (size_t i = 0; i < n; i++) c += l[i].menu == menu;
  return c;
}

int main(void)
{
  np_doc_link l[NP_DOCS_MAX];
  /* The 15C: manual, then its advanced guide; no applications; the 192-register variant shares them. */
  size_t n = np_docs_for("15c", NULL, NULL, 0, l, NP_DOCS_MAX);
  assert(n == 2 && strstr(l[0].title, "Owner's Handbook") && strstr(l[1].title, "Advanced Functions"));
  assert(np_docs_for("15c-192", NULL, NULL, 0, l, NP_DOCS_MAX) == 2);
  /* The 21: one applications book, inline after a separator. */
  n = np_docs_for("21", NULL, NULL, 0, l, NP_DOCS_MAX);
  assert(n == 2 && l[1].menu == NP_DOCS_MENU && l[1].separator && l[1].url);
  /* The 34C: more than three, so an Applications submenu holds them all. */
  n = np_docs_for("34c", NULL, NULL, 0, l, NP_DOCS_MAX);
  assert(l[2].submenu == NP_DOCS_APPLICATIONS && l[2].separator && !l[2].url);
  assert(count_in(l, n, NP_DOCS_APPLICATIONS) == 6 && count_in(l, n, NP_DOCS_MENU) == 3);
  /* The 12C: four applications books, so a submenu holds them, the Training Guide last. */
  n = np_docs_for("12c", NULL, NULL, 0, l, NP_DOCS_MAX);
  assert(count_in(l, n, NP_DOCS_APPLICATIONS) == 4 && count_in(l, n, NP_DOCS_MENU) == 3);
  assert(!strcmp(l[n - 1].title, "HP-12C Training Guide") && !strcmp(l[n - 1].url, "https://literature.hpcalc.org/items/571"));
  /* The HP-75C: Users' Library Solutions in their own submenu; the Math ROM adds its manuals. */
  const char *math[] = {"MATH.BIN"};
  size_t bare = np_docs_for("75c", NULL, NULL, 0, l, NP_DOCS_MAX);
  assert(count_in(l, bare, NP_DOCS_USERS_LIBRARY) == 13);
  n = np_docs_for("75c", NULL, math, 1, l, NP_DOCS_MAX);
  assert(n == bare + 2 && l[bare].separator && strstr(l[bare].title, "Math Pac"));
  /* The HP-35: the Math Pac is an applications book, inline. */
  n = np_docs_for("35", NULL, NULL, 0, l, NP_DOCS_MAX);
  assert(n == 3 && !strcmp(l[1].title, "HP-35 Math Pac") && l[1].menu == NP_DOCS_MENU);
  /* The HP-67: every application pac's book and every Users' Library Solutions book in
     submenus; the card in the reader's pac book at the top too, though Applications has it. */
  bare = np_docs_for("67", NULL, NULL, 0, l, NP_DOCS_MAX);
  assert(count_in(l, bare, NP_DOCS_APPLICATIONS) == 11 && count_in(l, bare, NP_DOCS_USERS_LIBRARY) == 42);
  n = np_docs_for("67", "math67", NULL, 0, l, NP_DOCS_MAX);
  assert(n == bare + 1 && !strcmp(l[n - 1].title, "HP-67/HP-97 Math Pac") && l[n - 1].menu == NP_DOCS_MENU);
  /* The HP-41: its pacs and Users' Library Solutions, Applied Statistics I with no scan yet. */
  n = np_docs_for("41cv", NULL, NULL, 0, l, NP_DOCS_MAX);
  assert(count_in(l, n, NP_DOCS_APPLICATIONS) == 19 && count_in(l, n, NP_DOCS_USERS_LIBRARY) == 37);
  bool applied = false;
  for (size_t i = 0; i < n; i++)
    applied |= l[i].menu == NP_DOCS_USERS_LIBRARY && !strcmp(l[i].url, "https://literature.hpcalc.org/items/812");
  assert(applied);
  assert(np_docs_for("65", "math67", NULL, 0, l, NP_DOCS_MAX) == np_docs_for("65", NULL, NULL, 0, l, NP_DOCS_MAX));
  /* HP-41 modules by file name, any case, each listed once. */
  const char *mods[] = {"card-rdr.mod", "CARD-RDR.MOD", "/somewhere/TIME.MOD"};
  bare = np_docs_for("41cx", NULL, NULL, 0, l, NP_DOCS_MAX);
  n = np_docs_for("41cx", NULL, mods, 3, l, NP_DOCS_MAX);
  assert(n == bare + 2 && strstr(l[bare].title, "82104A") && strstr(l[bare + 1].title, "82182A"));
  /* No model, nothing; an unknown one, nothing. */
  assert(np_docs_for("", NULL, NULL, 0, l, NP_DOCS_MAX) == 0 && np_docs_for("99", NULL, NULL, 0, l, NP_DOCS_MAX) == 0);
  /* Every model with a KML row gets at least its manual first. */
  for (unsigned i = 0; i < np_doc_row_count; i++)
    if (np_doc_rows[i].kind == NP_DOC_MANUAL) {
      char model[32];
      snprintf(model, sizeof model, "%.*s", (int)strcspn(np_doc_rows[i].models, "|"), np_doc_rows[i].models);
      n = np_docs_for(model, NULL, NULL, 0, l, NP_DOCS_MAX);
      assert(n > 0 && l[0].url);
      /* Room for four modules more, in the entries and in np_docs_text's lines. */
      size_t text = 0;
      for (size_t i = 0; i < n; i++) text += strlen(l[i].title) + (l[i].url ? strlen(l[i].url) : 0) + 12;
      assert(n + 4 <= NP_DOCS_MAX && text + 4 * 200 < NP_DOCS_TEXT_MAX);
    }
  puts("hp-docs: ok");
  return 0;
}
