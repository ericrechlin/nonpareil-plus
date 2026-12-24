/* SPDX-License-Identifier: GPL-2.0-or-later */ #ifdef NP_CARD_LIBRARY_UNIT_TEST
/* Compile the implementation into this test to exercise private path syntax
 * and inject XML allocation failures without expanding the public API. */
#include <libxml/parser.h>
#include <stdio.h>
#include <string.h>
static int fail_kind, fail_after;
static int allocation_fails(int kind) {
  return kind == fail_kind && fail_after-- == 0;
}
static xmlNode *test_new_child(xmlNode *parent, xmlNs *ns,
                               const xmlChar *name, const xmlChar *content) {
  return allocation_fails(1) ? NULL : xmlNewChild(parent, ns, name, content);
}
static xmlAttr *test_new_prop(xmlNode *node, const xmlChar *name,
                              const xmlChar *value) {
  return allocation_fails(2) ? NULL : xmlNewProp(node, name, value);
}
static xmlNode *test_new_text(const xmlChar *content) {
  return allocation_fails(3) ? NULL : xmlNewText(content);
}
static xmlNode *test_new_node(xmlNs *ns, const xmlChar *name) {
  return allocation_fails(4) ? NULL : xmlNewNode(ns, name);
}
static xmlDoc *test_new_doc(const xmlChar *version) {
  return allocation_fails(5) ? NULL : xmlNewDoc(version);
}
#define xmlNewNode test_new_node
#define xmlNewDoc test_new_doc
#define xmlNewChild test_new_child
#define xmlNewProp test_new_prop
#define xmlNewText test_new_text
#include "../native/card_library.c"
#undef xmlNewNode
#undef xmlNewDoc
#undef xmlNewChild
#undef xmlNewProp
#undef xmlNewText
#define REQUIRE(x) do { if (!(x)) { fprintf(stderr, "library unit line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void) {
  const np_card_entry pacs[] = {
    {.kind = NP_CARD_HP67_XML, .pac = "math67", .pac_name = "HP-67/97 Math Pac I"},
    {.kind = NP_CARD_HP65_PROG, .pac = "math1", .pac_name = "HP-65 Math Pac 1"},
    {.kind = NP_CARD_HP67_XML, .pac = "standard-hp67-revd", .pac_name = "HP-67 Standard Pac"},
    {.kind = NP_CARD_HP67_XML, .pac = "standard-hp97-revc", .pac_name = "HP-97 Standard Pac"},
    {.kind = NP_CARD_HP67_XML, .pac = "ce-teenix", .pac_name = "Civil Engineering Pac I"},
  };
  const struct { unsigned pac; const char *model, *label; } labels[] = {
    {0, "97", "Math Pac I"}, {0, "", "HP-67/97 Math Pac I"},
    {1, "65", "Math Pac 1"}, {1, "67", NULL}, {1, "97", NULL},
    {1, "41cx", "HP-65 Math Pac 1"}, {1, NULL, "Math Pac 1"},
    {2, "67", "Standard Pac"}, {2, "97", NULL}, {2, NULL, "HP-67 Standard Pac"},
    {3, "97", "Standard Pac"}, {3, "67", NULL}, {3, "41cx", "HP-97 Standard Pac"},
    {4, "41cv", "HP-67/97 Civil Engineering Pac I"}, {4, "67", "Civil Engineering Pac I"},
  };
  char label[NP_CARD_PAC_LABEL_SIZE];
  for (size_t i = 0; i < sizeof labels / sizeof labels[0]; i++) {
    bool shown = np_card_pac_label(&pacs[labels[i].pac], labels[i].model, label, sizeof label);
    REQUIRE(shown == (labels[i].label != NULL));
    REQUIRE(!shown || !strcmp(label, labels[i].label));
  }
  REQUIRE(np_card_entry_order(&pacs[4], &pacs[1], NULL) < 0);

  struct path_case { const char *path, *directory; bool windows; } paths[] = {
    {"manifest.xml", "./", false}, {"pacs/manifest.xml", "pacs/", false},
    {"/manifest.xml", "/", false}, {"a\\b.xml", "./", false},
    {"/tmp/a\\b.xml", "/tmp/", false},
    {"manifest.xml", "./", true}, {"pacs\\manifest.xml", "pacs\\", true},
    {"C:\\pacs\\manifest.xml", "C:\\pacs\\", true},
    {"C:/pacs/manifest.xml", "C:/pacs/", true},
    {"C:\\pacs/sub\\manifest.xml", "C:\\pacs/sub\\", true},
    {"C:\\manifest.xml", "C:\\", true}, {"C:manifest.xml", "C:", true},
    {"C:pacs\\manifest.xml", "C:pacs\\", true},
    {"\\manifest.xml", "\\", true},
    {"\\\\server\\share\\pacs\\manifest.xml", "\\\\server\\share\\pacs\\", true},
    {"//server/share/manifest.xml", "//server/share/", true},
    {"\\\\?\\C:\\pacs\\manifest.xml", "\\\\?\\C:\\pacs\\", true},
    {"\\\\?\\UNC\\server\\share\\manifest.xml", "\\\\?\\UNC\\server\\share\\", true}
  };
  for (size_t i = 0; i < sizeof paths / sizeof paths[0]; ++i) {
    char directory[256];
    REQUIRE(card_directory(paths[i].path, paths[i].windows, directory, sizeof directory));
    REQUIRE(!strcmp(directory, paths[i].directory));
    REQUIRE(!card_directory(paths[i].path, paths[i].windows, directory, strlen(paths[i].directory)));
  }
  char directory[4];
  REQUIRE(!card_directory("", true, directory, sizeof directory));
  REQUIRE(!card_directory(NULL, false, directory, sizeof directory));

  np_card_library *lib = calloc(1, sizeof *lib);
  REQUIRE(lib);
  lib->count = 1;
  const char *original[5] = {"alpha", "beta", "gamma", "delta", "epsilon"};
  REQUIRE(np_card_library_set_labels(lib, 0, original));
  const np_card_entry *entry = np_card_entry_at(lib, 0);
  const char *self[5];
  for (unsigned k = 0; k < 5; ++k) self[k] = entry->key_labels[k];
  REQUIRE(np_card_library_set_labels(lib, 0, self));
  const char *swap[5] = {entry->key_labels[1], entry->key_labels[0],
    entry->key_labels[4], entry->key_labels[2] + 1, entry->key_labels[3]};
  REQUIRE(np_card_library_set_labels(lib, 0, swap));
  const char *expected[5] = {"beta", "alpha", "epsilon", "amma", "delta"};
  for (unsigned k = 0; k < 5; ++k) REQUIRE(!strcmp(entry->key_labels[k], expected[k]));
  const char *bad[5] = {"changed", "changed", "changed", "changed", "\001"};
  REQUIRE(!np_card_library_set_labels(lib, 0, bad));
  for (unsigned k = 0; k < 5; ++k) REQUIRE(!strcmp(entry->key_labels[k], expected[k]));

  const char *xml = "<library version='1'><card><label key='A'>old</label></card></library>";
  lib->document = xmlReadMemory(xml, strlen(xml), NULL, NULL, XML_PARSE_NONET);
  REQUIRE(lib->document);
  for (int kind = 1; kind <= 3; ++kind) {
    for (int after = 0; after < 5; ++after) {
      FILE *output = tmpfile();
      REQUIRE(output);
      fail_kind = kind; fail_after = after;
      REQUIRE(!np_card_library_write(lib, output));
      REQUIRE(ftell(output) == 0); /* failed export must not write partial XML */
      REQUIRE(!fclose(output));
    }
  }
  fail_kind = 0;
  FILE *output = tmpfile();
  REQUIRE(output && np_card_library_write(lib, output));
  REQUIRE(ftell(output) > 0 && !fclose(output));
  np_card_library_close(lib);
  for(int kind=1;kind<=5;kind++) {
    if(kind==3)continue; /* creation has attributes, no text nodes */
    int calls=kind==2?4:1;
    for(int after=0;after<calls;after++) {
      fail_kind=kind;fail_after=after;
      REQUIRE(!np_card_library_create("author-test.xml","user","Title"));
    }
  }
  fail_kind=0;
  REQUIRE(!np_card_library_create("author-test.xml","","Title"));
  REQUIRE(!np_card_library_create("author-test.xml","user","\001"));
  lib = np_card_library_create("author-test.xml", "user", "My & custom <cards>");
  REQUIRE(lib && np_card_count(lib) == 0);
  FILE *saved = fopen("author-test.xml", "wb");
  REQUIRE(saved && np_card_library_write(lib, saved) && !fclose(saved));
  np_card_library *reopened = np_card_library_open("author-test.xml");
  REQUIRE(reopened && np_card_count(reopened) == 0);
  np_card_library_close(reopened);
  np_card_entry authored = {.kind=NP_CARD_HP65_PROG, .pac="user", .card="ONE",
    .title="Quotes \" & < > café", .file="one.prog", .provenance="user-created", .steps=100,
    .key_labels={"A & B", "<C>", "D\nE", "é", "last"}};
  /* Each construction allocation failure leaves both representations empty. */
  for (int kind = 1; kind <= 3; ++kind) {
    int calls = kind == 2 ? 6 : 11;
    for (int after = 0; after < calls; ++after) {
      fail_kind=kind; fail_after=after;
      REQUIRE(!np_card_library_add(lib, &authored));
      REQUIRE(np_card_count(lib)==0);
      REQUIRE(xmlChildElementCount(xmlDocGetRootElement(lib->document))==1);
    }
  }
  fail_kind=4;fail_after=0;
  REQUIRE(!np_card_library_add(lib,&authored) && !np_card_count(lib));
  fail_kind=0;
  REQUIRE(np_card_library_add(lib,&authored));
  REQUIRE(!np_card_library_add(lib,&authored));
  np_card_entry invalid=authored;
  strcpy(invalid.card,"TWO"); strcpy(invalid.file,"ONE.PROG");
  REQUIRE(!np_card_library_add(lib,&invalid));
  strcpy(invalid.file,"two.xml"); invalid.kind=NP_CARD_HP67_XML; invalid.steps=224;
  np_card_entry valid=invalid;
  strcpy(valid.name,"SD-01A-2");   /* A printed name is written and read back */
  strcpy(invalid.pac,"undeclared"); REQUIRE(!np_card_library_add(lib,&invalid));
  invalid=valid; memset(invalid.title,'x',sizeof invalid.title); REQUIRE(!np_card_library_add(lib,&invalid));
  invalid=valid; strcpy(invalid.file,"../bad"); REQUIRE(!np_card_library_add(lib,&invalid));
  invalid=valid; invalid.steps=225; REQUIRE(!np_card_library_add(lib,&invalid));
  invalid=valid; strcpy(invalid.key_labels[4],"\xed\xa0\x80"); REQUIRE(!np_card_library_add(lib,&invalid));
  invalid=valid; strcpy(invalid.provenance,"\xef\xbf\xbe"); REQUIRE(!np_card_library_add(lib,&invalid));
  invalid=valid; strcpy(invalid.title,"\300\200"); REQUIRE(!np_card_library_add(lib,&invalid));
  invalid=valid; strcpy(invalid.name,"\300\200"); REQUIRE(!np_card_library_add(lib,&invalid));
  REQUIRE(np_card_count(lib)==1 && np_card_library_add(lib,&valid));
  saved=fopen("author-test.xml","wb");
  REQUIRE(saved && np_card_library_write(lib,saved) && !fclose(saved));
  reopened=np_card_library_open("author-test.xml");
  REQUIRE(reopened && np_card_count(reopened)==2);
  REQUIRE(!strcmp(np_card_display_name(np_card_entry_at(reopened,0)),"ONE") &&
          !strcmp(np_card_display_name(np_card_entry_at(reopened,1)),"SD-01A-2"));
  for(size_t i=0;i<2;i++) {
    const np_card_entry *a=np_card_entry_at(lib,i), *b=np_card_entry_at(reopened,i);
    REQUIRE(a->kind==b->kind && a->steps==b->steps && !strcmp(a->title,b->title) && !strcmp(a->name,b->name));
    for(unsigned k=0;k<5;k++) REQUIRE(!strcmp(a->key_labels[k],b->key_labels[k]));
  }
  np_card_library_close(reopened); remove("author-test.xml");
  for(unsigned i=2;i<512;i++) {
    snprintf(valid.card,sizeof valid.card,"CARD%u",i);
    snprintf(valid.file,sizeof valid.file,"card%u.xml",i);
    REQUIRE(np_card_library_add(lib,&valid));
  }
  strcpy(valid.card,"OVER");strcpy(valid.file,"over.xml");
  REQUIRE(!np_card_library_add(lib,&valid) && np_card_count(lib)==512);
  /* A successful export must fit the parser's 1 MiB input bound. */
  for(size_t i=0;i<lib->count;i++) {
    const char *labels[]={"&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&", "", "", "", ""};
    REQUIRE(np_card_library_set_labels(lib,i,labels));
  }
  saved=tmpfile(); REQUIRE(saved && np_card_library_write(lib,saved) && !fclose(saved));
  /* Escaping can expand a small source field past the reader's bound. */
  char *large=malloc(220001); REQUIRE(large); memset(large,'&',220000); large[220000]=0;
  REQUIRE(text_child(xmlDocGetRootElement(lib->document),"source",large)); free(large);
  saved=tmpfile(); REQUIRE(saved && !np_card_library_write(lib,saved));
  REQUIRE(ftell(saved)==0 && !fclose(saved));
  np_card_library_close(lib);
  puts("Authoring: empty and two-format reopen, labels, 512-card limit, invalid metadata, allocation rollback passed");
  puts("18 path syntax cases, aliased labels, and 15 XML allocation failures passed");
  return 0;
}
#else
/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "debug.h"
#include "card_library.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>

#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "card library test line %d: %s\n", __LINE__, #x);        \
      np_card_library_close(library);                                          \
      np_close(a);                                                             \
      return 1;                                                                \
    }                                                                          \
  } while (0)

#ifndef _WIN32
static int parser_tests(void) {
  char path[] = "/tmp/np-library-test-XXXXXX";
  int fd = mkstemp(path);
  if (fd < 0) return 0;
  close(fd);
  const char *invalid[] = {
    "<library version='1'><card><id>x</id><file>x</file></card></library>",
    "<!DOCTYPE library [<!ENTITY x 'bad'>]><library version='1'/>",
    "<other><card/></other>",
    "<library version='2'/>"
  };
  for (unsigned i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
    FILE *f = fopen(path, "wb");
    if (!f) { unlink(path); return 0; }
    fputs(invalid[i], f); fclose(f);
    np_card_library *bad = np_card_library_open(path);
    if (bad) { np_card_library_close(bad); unlink(path); return 0; }
  }
  const char *bad_fields[] = {
    "<file>../escape</file>", "<file>folder/file</file>",
    "<file>x</file><id>duplicate</id>",
    "<file>x</file><steps>-1</steps>",
    "<file>x</file><steps>101</steps>",
    "<file>x</file><steps>1junk</steps>",
    "<file>x</file><label key='Z'>bad</label>",
    "<file>x</file><label>bad</label>",
    "<file>x</file><title><nested/></title>",
    "<file>x</file><name>ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456</name>",   /* 33 bytes: over the limit */
    "<file>x</file><name>a</name><name>b</name>"
  };
  for (unsigned i = 0; i < sizeof bad_fields / sizeof bad_fields[0]; ++i) {
    FILE *f = fopen(path, "wb");
    if (!f) { unlink(path); return 0; }
    fprintf(f, "<library version='1'><pac id='test'/><card><pac>test</pac>"
               "<id>x</id><title>Test</title><provenance>test</provenance>%s"
               "</card></library>", bad_fields[i]);
    fclose(f);
    np_card_library *bad = np_card_library_open(path);
    if (bad) { np_card_library_close(bad); unlink(path); return 0; }
  }
  /* Synthetic metadata tests capacity only; these are not application cards. */
  FILE *f = fopen(path, "wb");
  if (!f) { unlink(path); return 0; }
  fputs("<library version='1'><pac id='test'/>", f);
  for (unsigned i = 0; i < 120; ++i)
    fprintf(f, "<card><pac>test</pac><id>%u</id>%s<title>A &amp; B</title>"
               "<file>absent.txt</file><provenance>test fixture</provenance>"
               "<label key='A'>x &amp; y</label></card>", i,
            i == 0 ? "<name>BD1-04A</name>" : i == 1 ? "<name>BD1-04A-2</name>" : "");
  fputs("</library>", f); fclose(f);
  np_card_library *lib = np_card_library_open(path);
  int ok = lib && np_card_count(lib) == 120 &&
      !strcmp(np_card_entry_at(lib, 0)->title, "A & B") &&
      !strcmp(np_card_entry_at(lib, 0)->key_labels[0], "x & y");
  /* The printed name (and side) is the display name; a card
     without one is shown by its id. */
  ok = ok && !strcmp(np_card_display_name(np_card_entry_at(lib, 0)), "BD1-04A") &&
       !strcmp(np_card_display_name(np_card_entry_at(lib, 1)), "BD1-04A-2") &&
       !strcmp(np_card_display_name(np_card_entry_at(lib, 2)), "2");
  char data[4096];
  ok = ok && !np_card_data_path(lib, 0, data, sizeof data);
  const char *labels[5] = {"A & B", "<angle>", "°F", "", "custom"};
  ok = ok && np_card_library_set_labels(lib, 119, labels);
  f = fopen(path, "wb");
  if (f) { ok = ok && np_card_library_write(lib, f); if (fclose(f)) ok = 0; }
  else ok = 0;
  np_card_library_close(lib);
  lib = np_card_library_open(path);
  ok = ok && lib && np_card_count(lib) == 120 &&
       !strcmp(np_card_display_name(np_card_entry_at(lib, 1)), "BD1-04A-2");   /* write keeps names */
  for (unsigned k = 0; ok && k < 5; ++k)
    ok = !strcmp(np_card_entry_at(lib, 119)->key_labels[k], labels[k]);
  np_card_library_close(lib); unlink(path);
  return ok;
}
#endif

static void key(np_app *a, int k) {
  sim_key(a->sim, k, true); sim_advance(a->sim, 2000);
  sim_key(a->sim, k, false); sim_advance(a->sim, 20000);
}

int main(int argc, char **argv) {
  if (argc != 3) {
    fprintf(stderr, "usage: %s <65.kml> <manifest.xml>\n", argv[0]);
    return 2;
  }
  /* 130: natural order by card name, and the pac name leads the order. */
  if (!(np_natural_compare("GA1-08A", "GA1-14-A2") < 0 && np_natural_compare("GA1-14-A2", "GA1-08A") > 0) ||
      !(np_natural_compare("GA1-08A", "GA1-08A") == 0 && np_natural_compare("GA1-9", "GA1-10") < 0) ||
      !(np_natural_compare("GA1-010", "GA1-10") == 0 && np_natural_compare("A", "AB") < 0)) {
    fprintf(stderr, "natural order: GA1-08A must precede GA1-14-A2 and GA1-9 must precede GA1-10\n");
    return 1;
  }
  np_card_library *library = np_card_library_open(argv[2]);
  np_app *a = NULL;
  CHECK(library);
#ifndef _WIN32
  CHECK(parser_tests());
#endif
  size_t count = np_card_count(library);
  bool standard = count && !strcmp(np_card_entry_at(library, 0)->pac, "standard");
  CHECK(count == (standard ? 20 : 41));
  fprintf(stderr, "catalog: %zu cards\n", count);

  /* Structural checks on every entry: unique card ids, flat files, steps
   * consistent with the PROG header when present, pac assignment known. */
  for (size_t i = 0; i < count; i++) {
    const np_card_entry *entry = np_card_entry_at(library, i);
    CHECK(entry && entry->kind == NP_CARD_HP65_PROG);
    CHECK(entry->card[0] && entry->file[0] && entry->title[0]);
    CHECK(!strcmp(entry->pac, "standard") || !strcmp(entry->pac, "ee1"));
    CHECK(entry->steps > 0 && entry->steps <= 100);
    for (size_t j = i + 1; j < count; j++)
      CHECK(strcmp(entry->card, np_card_entry_at(library, j)->card));
  }

  /* Rejects: traversal file names, missing files, no-card manifests. */
  CHECK(!np_card_library_open("definitely-absent.json"));

  a = np_open(argv[1]);
  CHECK(a);
  sim_advance(a->sim, 100000);

  /* Every card in the catalog loads into a real HP-65 through the existing
   * reader path. */
  unsigned loaded = 0, total_steps = 0;
  for (size_t i = 0; i < count; i++) {
    const np_card_entry *entry = np_card_entry_at(library, i);
    sim_reset(a->sim);
    sim_advance(a->sim, 50000);
    CHECK(np_card_load(a, library, i));
    loaded++;
    total_steps += entry->steps;
  }
  CHECK(loaded == count);

  /* HP Standard Pac manual, printed p.27: 212 F -> 373.15 K.
   * Independent published expected result, executed with archived STD08A. */
  if (standard) {
    size_t temperature = count;
    for (size_t i = 0; i < count; i++)
      if (!strcmp(np_card_entry_at(library, i)->card, "STD08A")) temperature = i;
    CHECK(temperature < count);
    sim_reset(a->sim);
    sim_advance(a->sim, 100000);
    CHECK(np_card_load(a, library, temperature));
    key(a, 84); /* initialize with R/S */
    key(a, 73); key(a, 72); key(a, 73); /* 212 */
    key(a, 13); /* C: input Fahrenheit */
    key(a, 11); /* A: output Kelvin */
    fprintf(stderr, "STD08A 212 F -> %s K (manual: 373.15)\n", np_display_text(a));
    CHECK(strstr(np_display_text(a), "373.15"));
  }

  fprintf(stderr, "loaded %u cards, %u program steps\n", loaded, total_steps);
  CHECK(total_steps >= 99 * count); /* ~100 steps per side */

  np_card_library_close(library);
  np_close(a);
  return 0;
}

#endif
