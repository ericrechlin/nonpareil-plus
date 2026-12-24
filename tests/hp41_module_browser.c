/* SPDX-License-Identifier: GPL-2.0-or-later
 * The HP-41 Modules Browser catalog and the port
 * drop-downs (native/hp41_module_browser.c): the catalog matches
 * np_standard_modules and the bundled files, the drop-down lists HP's modules,
 * the third-party module in the port and the recent ones, and the recents
 * list keeps ten, most recent first. The modules of hp41.org's list that are
 * not bundled follow, not available.
 * usage: np-hp41-module-browser-test <calculators root (with modules/; its overlays/ beside it)>
 */
#include "hp41_module_browser.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static const char *root;

static int idx(const char *file) {
  for (unsigned i = 0; i < np_standard_module_count; i++)
    if (!strcmp(np_standard_modules[i].file, file)) return (int)i;
  fprintf(stderr, "no %s\n", file);
  exit(2);
}
static np_port_module header(const char *file) {
  char path[4096];
  np_port_module m;
  snprintf(path, sizeof path, "%s/modules/%s", root, file);
  CHECK(np_port_module_read(path, &m));
  return m;
}
/* The port reads a title byte outside ASCII as '?'; the catalog gives the
   title as meant ("Mücke"), one UTF-8 character for each '?'. */
static bool same_title(const char *port, const char *catalog) {
  while (*port && *catalog) {
    if ((unsigned char)*catalog >= 0x80) {
      if (*port != '?') return false;
      catalog++;
      while (((unsigned char)*catalog & 0xC0) == 0x80) catalog++;
    } else if (*port != *catalog++) return false;
    port++;
  }
  return !*port && !*catalog;
}
static unsigned hp_count(void) {
  unsigned n = 0;
  for (unsigned i = 0; i < np_module_info_count; i++) n += np_module_infos[i].hp;
  return n;
}

static void catalog(void) {
  CHECK(np_module_info_count >= np_standard_module_count);
  unsigned hp = 0, third = 0, manuals = 0, overlays = 0;
  for (unsigned i = 0; i < np_standard_module_count; i++) {
    const np_module_info *m = &np_module_infos[i];
    CHECK(m->available);
    CHECK(!strcmp(m->file, np_standard_modules[i].file));
    CHECK(!strcmp(m->name, np_standard_modules[i].name));
    CHECK(np_module_info_by_file(m->file) == m);
    CHECK(m->description[0] && m->size[0] && m->source[0]);
    /* The HEPAX variants outside the hp41.org list name their exact V41 archive entry. */
    if (!strcmp(m->file, "HepaxAdv.mod") || !strcmp(m->file, "HEP-MEM.MOD") || !strcmp(m->file, "HEP-2MEM.MOD")) {
      char source[128];
      snprintf(source, sizeof source, "V41 R9O (V41R9O-Source.zip, V41R9/MOD/%s)", m->file);
      CHECK(!strcmp(m->source, source));
      CHECK(!strcmp(m->source_url, "https://hp.giesselink.com/V41/V41R9O-Source.zip"));
    } else if (!strncmp(m->source, "systemyde's 41CL ROM images, set ", 33)) {
      CHECK(!strcmp(m->source_url, "https://www.systemyde.com/hp41/files.html"));
    } else if (m->hp) {
      CHECK(!strncmp(m->source_url, "https://", 8));
    } else {
      CHECK(!strncmp(m->source_url, "http://www.hp41.org/", 20));
      CHECK(!strncmp(m->source, "hp41.org's module library", 25));
    }
    /* a manual's link is literature.hpcalc.org's, else the module's page on hp41.org */
    CHECK(!m->manual_url[0] || (m->manual[0] && np_module_manual_site(m)));
    CHECK(!m->manual[0] || m->manual_url[0] || !strcmp(m->manual, "on hp41.org"));
    /* an overlay shipped is named; one hp41.org has and we do not, "on hp41.org" */
    CHECK(!m->overlays[0] == !m->overlay_files[0] || !strcmp(m->overlays, "on hp41.org"));
    /* HP's modules first, as np_standard_modules lists them */
    CHECK(m->hp == (i < hp_count()));
    CHECK(m->hp == !strncmp(m->name, "HP ", 3));
    /* the header the catalog was made from is the bundled file's */
    np_port_module h = header(m->file);
    CHECK(np_standard_module_index(&h) == (int)i);
    CHECK(np_module_is_hp(&h) == m->hp);
    CHECK(same_title(h.title, m->title));
    /* every overlay it names is shipped */
    char files[1024];
    snprintf(files, sizeof files, "%s", m->overlay_files);
    for (char *f = strtok(files, ","); f; f = strtok(NULL, ",")) {
      char path[4096];
      snprintf(path, sizeof path, "%s/../overlays/%s", root, f);
      FILE *o = fopen(path, "rb");
      if (!o) fprintf(stderr, "missing overlay %s\n", path);
      CHECK(o);
      fclose(o);
      overlays++;
    }
    hp += m->hp;
    third += !m->hp;
    manuals += m->manual[0] != 0;
  }
  CHECK(hp == 33 && third == 409);   /* with three HP modules from systemyde's 41CL images */
  CHECK(manuals >= 38);
  CHECK(overlays >= 40);
  /* then the list's modules Nonpareil+ has no file for (not available yet):
     third-party, no file and none of a file's facts, each name once. There
     are none now; those not-bundled.tsv leaves out on purpose (they need
     hardware, or repeat a bundled module's ROM) are not listed. */
  unsigned missing = 0;
  for (unsigned i = np_standard_module_count; i < np_module_info_count; i++) {
    const np_module_info *m = &np_module_infos[i];
    CHECK(!m->available && !m->hp && !m->file[0] && m->name[0]);
    CHECK(!m->title[0] && !m->size[0] && !m->functions[0] && !m->overlay_files[0]);
    CHECK(!strncmp(m->description, "Not available yet", 17));
    CHECK(!strncmp(m->source_url, "http://www.hp41.org/", 20));
    CHECK(!m->manual_url[0] || np_module_manual_site(m));
    CHECK(!np_module_info_by_file(m->name));
    for (unsigned j = 0; j < i; j++) CHECK(strcmp(np_module_infos[j].name, m->name));
    missing++;
  }
  CHECK(missing == 0);
  /* one spelling per person, "and" between names */
  for (unsigned i = 0; i < np_module_info_count; i++) {
    const char *a = np_module_infos[i].author;
    CHECK(!strstr(a, "Angel Martin") && !strstr(a, "JM Baillard") && !strstr(a, "Hakan") && !strstr(a, "Greg McClure"));
    CHECK(!strstr(a, " & "));
  }
  CHECK(!strcmp(np_module_infos[idx("41Z_BS_2X2.MOD")].author, "\xc3\x81ngel Martin"));
  CHECK(!strcmp(np_module_infos[idx("POLYN_8K.MOD")].author, "\xc3\x81ngel Martin and Jean-Marc Baillard"));
  CHECK(!strcmp(np_module_infos[idx("RAMPAGX4.MOD")].author, "H\xc3\xa5kan Th\xc3\xb6rngren and \xc3\x81ngel Martin"));
  /* a header saved as UTF-8 reads as meant (boost.mod: "H\xc3\x83\xc2\xa5kan Th\xc3\x83\xc2\xb6rngren") */
  CHECK(!strcmp(np_module_infos[idx("boost.mod")].author, "H\xc3\xa5kan Th\xc3\xb6rngren"));
  /* every source is the module's own: no person's archive or list */
  for (unsigned i = 0; i < np_module_info_count; i++) {
    const np_module_info *m = &np_module_infos[i];
    CHECK(!strstr(m->source, "Rechlin") && !strstr(m->source_url, "user-attachments") &&
          (!strstr(m->source, ".zip") || strstr(m->source, "V41R9O-Source.zip")));
  }
  /* a description combines the hp41.org list's ("Amateur astronomy ROM: Telescope and observational
     utilities") with what the module's functions show */
  CHECK(!strcmp(np_module_infos[idx("AMASTRO.mod")].description,
                "Amateur astronomy: telescope and observation utilities, with programs such as *GAZE, *OBSRV, MOON, "
                "EPCALC and JDT."));
  /* the two converted from ROM images say so */
  CHECK(strstr(np_module_infos[idx("DISASM4E.MOD")].source, "DISASM4E.ROM, converted to MOD"));
  CHECK(strstr(np_module_infos[idx("IEC287.MOD")].source, "iec287.rom, converted to MOD"));
  CHECK(!np_module_info_by_file(""));
  /* a module that is not bundled is neither HP's nor in the catalog */
  np_port_module other = {.present = true};
  snprintf(other.title, sizeof other.title, "Somebody's ROM");
  CHECK(np_standard_module_index(&other) == -1 && !np_module_is_hp(&other));
  CHECK(!np_module_info_by_file("NOPE.MOD") && np_module_info_by_file("ccd.mod") == &np_module_infos[idx("CCD.MOD")]);
}

static void recents(void) {
  char buf[1024];
  /* the first one */
  CHECK(np_module_recents_add(NULL, "CCD.MOD", buf, sizeof buf) == strlen("CCD.MOD\n"));
  CHECK(!strcmp(buf, "CCD.MOD\n"));
  /* most recent first; a name in another case is the same module, and the
     list keeps the table's spelling */
  np_module_recents_add(buf, "ppc.mod", buf, sizeof buf);
  CHECK(!strcmp(buf, "PPC.MOD\nCCD.MOD\n"));
  np_module_recents_add(buf, "CCD.MOD", buf, sizeof buf);
  CHECK(!strcmp(buf, "CCD.MOD\nPPC.MOD\n"));
  /* HP's modules, unknown files and junk are not kept */
  np_module_recents_add(buf, "TIME.MOD", buf, sizeof buf);
  CHECK(!strcmp(buf, "CCD.MOD\nPPC.MOD\n"));
  np_module_recents_add(buf, "/home/user/MINE.MOD", buf, sizeof buf);
  CHECK(!strcmp(buf, "CCD.MOD\nPPC.MOD\n"));
  np_module_recents_add("TIME.MOD\r\nxx\n\nHEPAX.MOD\nhepax.mod\n", NULL, buf, sizeof buf);
  CHECK(!strcmp(buf, "HEPAX.MOD\n"));
  /* at most ten: the eleventh pushes the oldest out */
  buf[0] = '\0';
  int added = 0;
  for (unsigned i = 0; i < np_standard_module_count; i++)
    if (!np_module_infos[i].hp && added < 11) {
      np_module_recents_add(buf, np_module_infos[i].file, buf, sizeof buf);
      added++;
    }
  int list[NP_MODULE_RECENTS];
  CHECK(np_module_recents_indices(buf, list, NP_MODULE_RECENTS) == NP_MODULE_RECENTS);
  CHECK(list[0] == (int)hp_count() + 10);          /* the eleventh third-party module */
  CHECK(list[9] == (int)hp_count() + 1);           /* the first one was dropped */
  CHECK(!strstr(buf, np_module_infos[hp_count()].file));
  /* a buffer too small keeps whole lines only */
  char small[12];
  np_module_recents_add("PPC.MOD\nCCD.MOD\n", "HEPAX.MOD", small, sizeof small);
  CHECK(!strcmp(small, "HEPAX.MOD\n"));
}

static void menu(void) {
  int out[128];
  size_t hp = hp_count();
  /* empty port, no recents: HP's modules only, in table order */
  size_t n = np_module_menu(NULL, NULL, out, 128);
  CHECK(n == hp);
  for (size_t i = 0; i < n; i++) CHECK(out[i] == (int)i);
  /* recents follow, most recent first */
  n = np_module_menu(NULL, "PPC.MOD\nCCD.MOD\n", out, 128);
  CHECK(n == hp + 2 && out[hp] == idx("PPC.MOD") && out[hp + 1] == idx("CCD.MOD"));
  /* the third-party module in the port comes before the recents, once */
  np_port_module hepax = header("HEPAX.MOD"), ccd = header("CCD.MOD"), time = header("TIME.MOD");
  n = np_module_menu(&ccd, "PPC.MOD\nCCD.MOD\n", out, 128);
  CHECK(n == hp + 2 && out[hp] == idx("CCD.MOD") && out[hp + 1] == idx("PPC.MOD"));
  n = np_module_menu(&hepax, "PPC.MOD\n", out, 128);
  CHECK(n == hp + 2 && out[hp] == idx("HEPAX.MOD") && out[hp + 1] == idx("PPC.MOD"));
  /* an HP module in the port is listed only as HP's modules are */
  n = np_module_menu(&time, "PPC.MOD\n", out, 128);
  CHECK(n == hp + 1 && out[hp] == idx("PPC.MOD"));
  /* a module from a file that is not bundled */
  np_port_module mine = {.present = true};
  snprintf(mine.title, sizeof mine.title, "My Own ROM");
  n = np_module_menu(&mine, NULL, out, 128);
  CHECK(n == hp + 1 && out[hp] == NP_MODULE_MENU_IN_PORT);
  /* an empty port's header (present false) */
  np_port_module empty = {0};
  CHECK(np_module_menu(&empty, NULL, out, 128) == hp);
  /* the others, never more than max */
  CHECK(np_module_menu(&hepax, "PPC.MOD\n", out, 3) == 3);
  /* no third-party module other than these */
  n = np_module_menu(&hepax, "PPC.MOD\n", out, 128);
  for (size_t i = 0; i < hp; i++) CHECK(np_module_infos[out[i]].hp);
}

static void browser(void) {
  unsigned all = 0, hp = 0, third = 0;
  for (unsigned i = 0; i < np_module_info_count; i++) {
    all += np_module_browser_shows(i, NP_MODULE_FILTER_ALL, NULL);
    hp += np_module_browser_shows(i, NP_MODULE_FILTER_HP, "");
    third += np_module_browser_shows(i, NP_MODULE_FILTER_THIRD_PARTY, NULL);
  }
  CHECK(all == np_module_info_count && hp == hp_count() && third == all - hp);
  CHECK(!np_module_browser_shows(np_module_info_count, NP_MODULE_FILTER_ALL, NULL));
  /* search: name, author, function, any case */
  CHECK(np_module_browser_shows(idx("HEPAX.MOD"), NP_MODULE_FILTER_ALL, "hepax"));
  CHECK(np_module_browser_shows(idx("SMATH44_4x4.MOD"), NP_MODULE_FILTER_THIRD_PARTY, "ANGEL"));
  /* accents aside, either way */
  CHECK(np_module_browser_shows(idx("RAMPAGX4.MOD"), NP_MODULE_FILTER_ALL, "thorngren"));
  CHECK(np_module_browser_shows(idx("RAMPAGX4.MOD"), NP_MODULE_FILTER_ALL, "H\xc3\x85KAN"));
  CHECK(np_module_browser_shows(idx("SMATH44_4x4.MOD"), NP_MODULE_FILTER_ALL, "\xc3\xa1ngel mart"));
  CHECK(!np_module_browser_shows(idx("SMATH44_4x4.MOD"), NP_MODULE_FILTER_ALL, "angelx"));
  CHECK(np_module_browser_shows(idx("TIME.MOD"), NP_MODULE_FILTER_HP, "stopsw"));
  CHECK(!np_module_browser_shows(idx("TIME.MOD"), NP_MODULE_FILTER_THIRD_PARTY, "stopsw"));
  CHECK(!np_module_browser_shows(idx("CCD.MOD"), NP_MODULE_FILTER_ALL, "no such words"));

  char s[64];
  CHECK(np_module_description_short("Short.", 40, s, sizeof s) == 6 && !strcmp(s, "Short."));
  np_module_description_short("Matrices, base conversions and bit operations, complex numbers", 30, s, sizeof s);
  CHECK(strlen(s) <= 30 + 2 && !strcmp(s + strlen(s) - 3, "\xe2\x80\xa6"));
  CHECK(!strcmp(s, "Matrices, base conversions\xe2\x80\xa6"));
  /* characters, not bytes: one "é" is one character */
  np_module_description_short("\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9", 4, s, sizeof s);
  CHECK(!strcmp(s, "\xc3\xa9\xc3\xa9\xc3\xa9\xe2\x80\xa6"));
  char tiny[5];
  np_module_description_short("abcdefghij", 8, tiny, sizeof tiny);
  CHECK(strlen(tiny) < sizeof tiny);

  /* details: everything known */
  char d[8192];
  size_t len = np_module_details(idx("HEPAX.MOD"), NULL, 0);
  CHECK(len > 100 && np_module_details(idx("HEPAX.MOD"), d, sizeof d) == len && strlen(d) == len);
  CHECK(strstr(d, "HEPAX (third party)") && strstr(d, "Author: VM Electronics"));
  CHECK(strstr(d, "Overlay: ") && strstr(d, "https://literature.hpcalc.org/items/1235"));
  CHECK(strstr(d, "Functions: XROM 7: -HEPAX 1D") && strstr(d, "Source: "));
  np_module_details(idx("FUNSTUFF.MOD"), d, sizeof d);
  CHECK(strstr(d, "Manual: none known") && strstr(d, "File: FUNSTUFF.MOD") && !strstr(d, "Not available"));
  /* a manual only hp41.org has links the module's page there, which the list
     links; literature.hpcalc.org's is preferred where there is one */
  np_module_details(idx("FORTH.MOD"), d, sizeof d);
  CHECK(strstr(d, "Manual: on hp41.org\n  http://www.hp41.org/LibView.cfm?Command=View&ItemID=637\n") &&
        strstr(d, "File: FORTH.MOD"));
  CHECK(!strcmp(np_module_manual_site(&np_module_infos[idx("FORTH.MOD")]), "hp41.org"));
  CHECK(!strcmp(np_module_manual_site(&np_module_infos[idx("HEPAX.MOD")]), "literature.hpcalc.org"));
  CHECK(!np_module_manual_site(&np_module_infos[idx("FUNSTUFF.MOD")]));
  CHECK(!strcmp(np_module_manual_site(&np_module_infos[idx("CONTOUR.MOD")]), "systemyde.com"));
  CHECK(!strcmp(np_module_manual_site(&np_module_infos[idx("SUDOKU.MOD")]), "calc.fjk.ch"));
  CHECK(!strcmp(np_module_manual_site(&np_module_infos[idx("VERMPACK.MOD")]), "hp41.org"));
  /* the modules left out because they need hardware, and the files that
     repeat a bundled module's ROM, are not listed at all */
  static const char *const left_out[] = {"Zeprom", "CLUTILS", "MCTEST", "ProtoPARIO", "PK3E Time (Keyable)",
                                         "PK1B Flag (Keyable)", "Toulouse Math ROM"};
  for (unsigned i = 0; i < np_module_info_count; i++)
    for (size_t k = 0; k < sizeof left_out / sizeof *left_out; k++) CHECK(strcmp(np_module_infos[i].name, left_out[k]));
  CHECK(!np_module_info_by_file("ZEPROM.MOD") && !np_module_info_by_file("TOULROM1D.MOD") &&
        !np_module_info_by_file("PK3E_KEYABLE.MOD") && !np_module_info_by_file("PK1B_KEYABLE.MOD"));
  /* PK3E Time is its own file now (the list's two PK3E rows had each other's) */
  CHECK(!strcmp(np_module_infos[idx("PK3E_TIME.MOD")].name, "PK3E Time"));
  /* the three that had no file are bundled: Tides ROM, the Ports ROM it reads, Power_CL Extreme */
  np_module_details(idx("TIDES.MOD"), d, sizeof d);
  CHECK(strstr(d, "Tides ROM (third party)\n") && strstr(d, "Jean-Marc Baillard") && strstr(d, "File: TIDES.MOD"));
  CHECK(!strstr(d, "Not available") && !strstr(d, "Not included"));
  CHECK(!strcmp(np_module_infos[idx("PORTS.MOD")].size, "8K ROM"));
  CHECK(!strcmp(np_module_infos[idx("PWREXT.MOD")].name, "Power_CL Extreme Module"));
  /* the source is the module's own page in hp41.org's library when the list gives it, else the library */
  CHECK(!strcmp(np_module_infos[idx("TIDES.MOD")].source_url, "http://www.hp41.org/LibView.cfm?Command=View&ItemID=1261"));
  CHECK(!strcmp(np_module_infos[idx("PWREXT.MOD")].source_url, "http://www.hp41.org/LibView.cfm?Command=View&ItemID=1206"));
  CHECK(!strcmp(np_module_infos[idx("CCD.MOD")].source_url, "http://www.hp41.org/LibView.cfm?Command=List&CategoryID=75"));
  np_module_details(idx("PORTS.MOD"), d, sizeof d);
  CHECK(strstr(d, "http://www.hp41.org/LibView.cfm?Command=View&ItemID=1261"));
  /* ROMED's overlay goes with the two modules that have ROMED */
  CHECK(strstr(np_module_infos[idx("TBOX4_L4.MOD")].overlay_files, "romed.nov"));
  CHECK(strstr(np_module_infos[idx("POWER_CL.MOD")].overlay_files, "romed.nov"));
  CHECK(!strcmp(np_module_infos[idx("HepaxAdv.mod")].overlay_files, np_module_infos[idx("HEPAX.MOD")].overlay_files));
  /* Speed Machine II, not available before, is bundled now */
  np_module_details(idx("SPEED-MACHINE2.MOD"), d, sizeof d);
  CHECK(strstr(d, "File: SPEED-MACHINE2.MOD") && !strstr(d, "Not available"));
  /* the Laitram XQ2, not available before, is bundled now: its file, and the
     manual the list's row links */
  np_module_details(idx("Laitram-XQ2.mod"), d, sizeof d);
  CHECK(strstr(d, "Laitram XQ2 Module (third party)\n") && !strstr(d, "Not available"));
  CHECK(strstr(d, "File: Laitram-XQ2.mod") && strstr(d, "https://literature.hpcalc.org/items/1297"));
  np_module_details(idx("AVIATION.MOD"), d, sizeof d);
  CHECK(strstr(d, "(HP)") && strstr(d, "Overlay: none") && strstr(d, "Part number: 00041-15018"));
  /* a short buffer is cut, still terminated */
  char cut[40];
  CHECK(np_module_details(idx("HEPAX.MOD"), cut, sizeof cut) == len && strlen(cut) == sizeof cut - 1);
}

int main(int argc, char **argv) {
  if (argc != 2) { fprintf(stderr, "usage: %s <calculators root>\n", argv[0]); return 2; }
  root = argv[1];
  catalog();
  recents();
  menu();
  browser();
  printf("hp41 module browser: %u modules, ok\n", np_module_info_count);
  return 0;
}
