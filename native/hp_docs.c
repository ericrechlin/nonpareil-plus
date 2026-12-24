/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Help > HP Documentation: see hp_docs.h. */
#include "hp_docs.h"
#include "app.h"
#include "hp41_ports.h"
#include "hp75_ports.h"
#include "proc_capricorn.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>

static bool model_listed(const char *models, const char *model)
{
  size_t n = strlen(model);
  for (const char *p = models; *p;) {
    const char *end = strchr(p, '|');
    size_t len = end ? (size_t)(end - p) : strlen(p);
    if (len == n && !strncmp(p, model, n))
      return true;
    if (!end)
      break;
    p = end + 1;
  }
  return false;
}

static const char *base_name(const char *path)
{
  const char *slash = strrchr(path, '/'), *back = strrchr(path, '\\');
  if (back && (!slash || back > slash))
    slash = back;
  return slash ? slash + 1 : path;
}

static bool row_applies(const np_doc_row *r, const char *card_pac,
                        const char *const *modules, size_t module_count)
{
  if (r->kind == NP_DOC_CARD)
    return card_pac && *card_pac && !strcmp(r->when + strlen("card "), card_pac);
  if (r->kind == NP_DOC_MODULE) {
    for (size_t i = 0; i < module_count; i++)
      if (modules[i] && !strcasecmp(r->when + strlen("module "), base_name(modules[i])))
        return true;
    return false;
  }
  return true;
}

typedef struct {
  np_doc_link *out;
  size_t max, count;
} list;

/* Whether url is already in menu. A submenu may hold a book that is also at
   the top: the card in the reader's pac book is listed there as well. */
static bool listed(const list *l, int menu, const char *url)
{
  for (size_t i = 0; i < l->count && i < l->max; i++)
    if (l->out[i].menu == menu && l->out[i].url && !strcmp(l->out[i].url, url))
      return true;
  return false;
}

static void add(list *l, int menu, int submenu, bool *separator, const char *title, const char *url)
{
  if (url && listed(l, menu, url))
    return;
  if (l->count < l->max)
    l->out[l->count] = (np_doc_link){menu, submenu, *separator, title, url};
  l->count++;
  *separator = false;
}

const char *np_docs_submenu_title(int submenu)
{
  return submenu == NP_DOCS_APPLICATIONS ? "Applications"
       : submenu == NP_DOCS_USERS_LIBRARY ? "Users' Library Solutions" : "";
}

size_t np_docs_for(const char *model, const char *card_pac,
                   const char *const *modules, size_t module_count,
                   np_doc_link *out, size_t max)
{
  list l = {out, max, 0};
  if (!model || !*model)
    return 0;
  const np_doc_row *rows[NP_DOCS_MAX];
  size_t n = 0, applications = 0, users_library = 0;
  for (unsigned i = 0; i < np_doc_row_count && n < NP_DOCS_MAX; i++) {
    const np_doc_row *r = &np_doc_rows[i];
    if (!model_listed(r->models, model) || !row_applies(r, card_pac, modules, module_count))
      continue;
    rows[n++] = r;
    applications += r->kind == NP_DOC_APPLICATIONS;
    users_library += r->kind == NP_DOC_USERS_LIBRARY;
  }
  bool separator = false;
  /* The manual, the advanced guide and the quick reference, in that order. */
  static const np_doc_kind first[] = {NP_DOC_MANUAL, NP_DOC_ADVANCED, NP_DOC_QUICK};
  for (size_t k = 0; k < sizeof first / sizeof first[0]; k++)
    for (size_t i = 0; i < n; i++)
      if (rows[i]->kind == first[k])
        add(&l, NP_DOCS_MENU, 0, &separator, rows[i]->title, rows[i]->url);
  /* Applications: inline when three or fewer, else a submenu. */
  separator = l.count > 0;
  bool submenu = applications > 3;
  if (applications && submenu)
    add(&l, NP_DOCS_MENU, NP_DOCS_APPLICATIONS, &separator, np_docs_submenu_title(NP_DOCS_APPLICATIONS), NULL);
  for (size_t i = 0; i < n; i++)
    if (rows[i]->kind == NP_DOC_APPLICATIONS)
      add(&l, submenu ? NP_DOCS_APPLICATIONS : NP_DOCS_MENU, 0, &separator, rows[i]->title, rows[i]->url);
  if (users_library) {
    if (submenu)
      separator = false;
    add(&l, NP_DOCS_MENU, NP_DOCS_USERS_LIBRARY, &separator, np_docs_submenu_title(NP_DOCS_USERS_LIBRARY), NULL);
    bool none = false;
    for (size_t i = 0; i < n; i++)
      if (rows[i]->kind == NP_DOC_USERS_LIBRARY)
        add(&l, NP_DOCS_USERS_LIBRARY, 0, &none, rows[i]->title, rows[i]->url);
  }
  /* The book of the card in the reader, then the installed modules' manuals. */
  separator = l.count > 0;
  for (size_t i = 0; i < n; i++)
    if (rows[i]->kind == NP_DOC_CARD)
      add(&l, NP_DOCS_MENU, 0, &separator, rows[i]->title, rows[i]->url);
  for (size_t m = 0; m < module_count; m++)
    for (size_t i = 0; i < n; i++)
      if (rows[i]->kind == NP_DOC_MODULE && modules[m] &&
          !strcasecmp(rows[i]->when + strlen("module "), base_name(modules[m])))
        add(&l, NP_DOCS_MENU, 0, &separator, rows[i]->title, rows[i]->url);
  return l.count < max ? l.count : max;
}

size_t np_docs_links(np_app *a, np_doc_link *out, size_t max)
{
  if (!a || !a->kml || !a->kml->model)
    return 0;
  const char *model = np_active_model(a);
  const char *card = a->card && a->slot.pac[0] ? a->slot.pac : NULL;
  const char *modules[8];
  char names[8][64];
  size_t count = 0;
  if (np_hp41_model_of(model) != NP_HP41_UNKNOWN) {
    np_port_module ports[4];
    if (np_ports_current(a, ports))
      for (int p = 0; p < 4; p++) {
        if (!ports[p].present)
          continue;
        const np_standard_module *s = np_standard_module_of(&ports[p]);
        snprintf(names[count], sizeof names[count], "%s", s ? s->file : ports[p].file);
        modules[count] = names[count];
        count++;
      }
  } else if (!strcmp(model, "75c") && a->sim) {
    for (int p = 1; p <= NP_HP75_PORTS; p++) {
      const char *file = p == NP_HP75_POD_PORT && np_hp75_pod(a) ? "EXPPOD.BIN" : capricorn_port(a->sim, p);
      if (file && *file) {
        snprintf(names[count], sizeof names[count], "%s", base_name(file));
        modules[count] = names[count];
        count++;
      }
    }
  }
  return np_docs_for(model, card, modules, count, out, max);
}

size_t np_docs_text(np_app *a, char *out, size_t size)
{
  np_doc_link links[NP_DOCS_MAX];
  size_t n = np_docs_links(a, links, NP_DOCS_MAX), used = 0;
  if (size)
    out[0] = 0;
  for (size_t i = 0; i < n && used < size; i++) {
    int w = snprintf(out + used, size - used, "%d\t%d\t%d\t%s\t%s\n", links[i].menu, links[i].submenu,
                     links[i].separator ? 1 : 0, links[i].title, links[i].url ? links[i].url : "");
    if (w < 0 || (size_t)w >= size - used) {
      out[used] = 0;
      break;
    }
    used += (size_t)w;
  }
  return used;
}
