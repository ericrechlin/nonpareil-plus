/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_HP_DOCS_H
#define NP_HP_DOCS_H
/*
 * Help > HP Documentation: links to HP's own manuals for the
 * open calculator on literature.hpcalc.org, the same on every frontend.
 *
 * The links come from doc/hp-documentation.tsv (tools/hp_docs.py writes
 * hp_docs_data.c from it). For a calculator, the menu lists, in order:
 *   - its main manual, an advanced guide and a quick reference, where they exist;
 *   - a separator, then its applications books: inline when there are three or
 *     fewer, else an Applications submenu (the HP-65, HP-67, HP-97 and HP-41
 *     list all of HP's application pacs' books there); then a Users' Library
 *     Solutions submenu with all of those books (HP-67/97, HP-41, HP-75C);
 *   - a separator, then the book of the pac whose card is in the card reader
 *     (HP-65, HP-67, HP-97) and the manual of each installed HP-41 module or
 *     HP-75 ROM (and the HP-75 Expansion Pod) that has one.
 * A link already in a menu is not listed in it again; the card's pac book or
 * a module's manual is still listed at the top when a submenu holds it too.
 */
#include <stdbool.h>
#include <stddef.h>

typedef enum {
  NP_DOC_MANUAL, NP_DOC_ADVANCED, NP_DOC_QUICK, NP_DOC_APPLICATIONS,
  NP_DOC_USERS_LIBRARY, NP_DOC_CARD, NP_DOC_MODULE
} np_doc_kind;

/* One row of doc/hp-documentation.tsv. models: KML model ids separated by
   "|"; when: "always", "card <pac id>" or "module <file>". */
typedef struct {
  const char *models;
  np_doc_kind kind;
  const char *when, *title, *url;
} np_doc_row;
extern const np_doc_row np_doc_rows[];
extern const unsigned np_doc_row_count;

/* Where an entry goes: Help > HP Documentation itself or one of its submenus. */
enum { NP_DOCS_MENU = 0, NP_DOCS_APPLICATIONS = 1, NP_DOCS_USERS_LIBRARY = 2 };
#define NP_DOCS_MAX 128
/* np_docs_text's buffer on the web and Android: it holds NP_DOCS_MAX lines. */
#define NP_DOCS_TEXT_MAX 24576

typedef struct {
  int menu;          /* NP_DOCS_MENU, NP_DOCS_APPLICATIONS or NP_DOCS_USERS_LIBRARY */
  int submenu;       /* > 0: this entry opens that submenu (url is NULL) */
  bool separator;    /* a separator comes before it, in its menu */
  const char *title, *url;
} np_doc_link;

/* The entries for model (a KML model id) with the pac card_pac in its card
   reader ("" or NULL for none) and the module files installed (their names,
   any case; an HP-75 Expansion Pod is "EXPPOD.BIN"). Returns how many were
   written to out (at most max). */
size_t np_docs_for(const char *model, const char *card_pac,
                   const char *const *modules, size_t module_count,
                   np_doc_link *out, size_t max);

/* The title a submenu entry shows. */
const char *np_docs_submenu_title(int submenu);

struct np_app;
/* The entries for the open calculator (none when there is none). */
size_t np_docs_links(struct np_app *a, np_doc_link *out, size_t max);

/* The same entries as text for the web and Android: one line each,
   "menu<TAB>submenu<TAB>separator<TAB>title<TAB>url" (url empty for a
   submenu entry). Returns the length written (truncated to fit size). */
size_t np_docs_text(struct np_app *a, char *out, size_t size);

#endif
