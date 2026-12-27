/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Firmware choice (native/firmware.h; the Q2, 0.16), through a 15C skin.
   np-firmware-test CALCULATORS PARTIAL_FRACTIONS_LISTING

   1. Every 12C, 15C, 16C, 01, 35, 45 and 80 folder offers its model's
      firmware, in order and labelled; selecting a
      firmware the folder lacks fails and changes nothing.
   2. Memory, read from MEM (g, RCL held) after a cold start:
        15C original   19 46  0-0  (HP-15C Owner's Handbook, appendix C:
                                    DIM (i) 19, 46 registers uncommitted)
        CE             19 78 00-0  (the 15C CE's default mode: 99 registers;
                                    CE Owner's Handbook p. ix "up to 99 registers")
        Max            94 99 00-0, and with 19 DIM (i) 19174 00-0, the CE's
                                    15.2 mode as the CE shows it on entry
   3. GTO CHS nnn reaches line 500 of a 512-line program on the CE (limit 672,
      CE handbook: "000 <= nnn <= 672") and on Max (15c-192-steps.patch), and
      Error 4 on the CE past its last line.
   4. Pepin Torres' Partial Fraction Expansion (hpcalc.org 9657), whose guide
      says order 4 in the CE's default mode and order 7 in 15.2 mode: order 4
      on the CE; order 5 (the guide's example) gives Error 10 on the CE and
      the guide's values on Max; an independent order 7 on Max. */
#include "test_model_face.h"
#include "firmware.h"
#include "program_loader.h"
#include "skin_switch.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { fprintf(stderr, "FAIL: " __VA_ARGS__); fputc('\n', stderr); failures++; } } while (0)

static void tick(np_app *a, double seconds) {
  while (seconds > 0) {
    double frame = seconds > 0.016 ? 0.016 : seconds;
    np_tick(a, frame);
    seconds -= frame;
  }
}
static void key(np_app *a, int code) {
  sim_key(a->sim, code, true); tick(a, 0.15);
  sim_key(a->sim, code, false); tick(a, 0.4);
}
static const char *trimmed(np_app *a) {
  static char t[64];
  const char *s = np_display_text(a);
  while (*s == ' ') s++;
  snprintf(t, sizeof t, "%s", s);
  for (size_t n = strlen(t); n && t[n - 1] == ' '; ) t[--n] = 0;
  return t;
}
/* MEM: g, then RCL held. */
static const char *mem(np_app *a) {
  static char shown[64];
  key(a, 43);
  sim_key(a->sim, 45, true); tick(a, 0.6);
  snprintf(shown, sizeof shown, "%s", trimmed(a));
  sim_key(a->sim, 45, false); tick(a, 0.4);
  return shown;
}
static np_app *open_kml(const char *dir, const char *folder, const char *model) {
  char path[4096];
  const char *suffix = strcmp(folder, model) == 0 ? NP_TEST_MODEL_SUFFIX : "";
  snprintf(path, sizeof path, "%s/%s%s/%s.kml", dir, folder, suffix, model);
  np_app *a = np_open(path);
  CHECK(a, "cannot open %s", path);
  return a;
}
/* Switch to the firmware and clear the cold start's Pr Error. */
static bool firmware(np_app *a, const char *name) {
  bool ok = np_firmware_select(a, name);
  CHECK(ok, "cannot select %s", name);
  tick(a, 1.0);
  if (!strcmp(trimmed(a), "")) key(a, 41);   /* ON */
  tick(a, 0.5);
  key(a, 35);                                /* clear Pr Error */
  return ok;
}
static void script(np_app *a, const char *what, const char *text) {
  np_script_report r;
  int status = np_script_run(a, text, &r);
  CHECK(status == NP_PROG_OK && r.checks && r.passed == r.checks, "%s: %d of %d checks: %s\n%s",
        what, r.passed, r.checks, r.message, r.log);
  if (status == NP_PROG_OK) printf("%s: %d checks\n", what, r.checks);
}
static bool load(np_app *a, const np_program *p, const char *what) {
  np_prog_options o = {.clear = true};
  np_prog_report *r = malloc(sizeof *r);
  int status = np_program_load(a, p, &o, r);
  CHECK(status == NP_PROG_OK, "%s: %s", what, r->message);
  free(r);
  return status == NP_PROG_OK;
}

static void choices(const char *dir) {
  static const struct { const char *folder, *model; int n; const char *names[3]; const char *label; } folders[] = {
    {"01", "01", 2, {"01", "01-patent"}, "01"},
    {"01-adaptive", "01", 2, {"01", "01-patent"}, "01"},
    {"01-silver", "01", 2, {"01", "01-patent"}, "01"},
    {"12c", "12c", 2, {"12c", "12c-improved"}, "12C"},
    {"12c-adaptive", "12c", 2, {"12c", "12c-improved"}, "12C"},
    {"15c", "15c", 3, {"15c", "15c-ce", "15c-192"}, "15C"},
    {"15c-adaptive", "15c", 3, {"15c", "15c-ce", "15c-192"}, "15C"},
    {"16c", "16c", 3, {"16c", "16c-extended", "16c-plus"}, "16C"},
    {"16c-adaptive", "16c", 3, {"16c", "16c-extended", "16c-plus"}, "16C"},
    {"35", "35", 2, {"35", "35-early"}, "35"},
    {"35-adaptive", "35", 2, {"35", "35-early"}, "35"},
    {"45", "45", 2, {"45", "45-early"}, "45"},
    {"45-adaptive", "45", 2, {"45", "45-early"}, "45"},
    {"80", "80", 2, {"80", "80-regular"}, "80"},
    {"80-adaptive", "80", 2, {"80", "80-regular"}, "80"},
    {"80-landscape", "80", 2, {"80", "80-regular"}, "80"},
  };
  for (unsigned f = 0; f < sizeof folders / sizeof folders[0]; f++) {
#ifdef NP_TEST_DEFAULT_FACES
    if (!strstr(folders[f].folder, "-adaptive"))
      continue;
#endif
    np_app *a = open_kml(dir, folders[f].folder, folders[f].model);
    if (!a) continue;
    const char *initial = !strcmp(folders[f].model, "80") ? NP_HP80_DEFAULT : folders[f].model;
    int n = np_firmware_count(a);
    CHECK(n == folders[f].n, "%s: %d firmware, expected %d", folders[f].folder, n, folders[f].n);
    for (int i = 0; i < n && i < folders[f].n; i++) {
      const char *name = np_firmware_name(a, i), *label = np_firmware_label(a, i);
      CHECK(name && !strcmp(name, folders[f].names[i]), "%s: firmware %d is %s", folders[f].folder, i, name);
      CHECK(label && label != name && strstr(label, folders[f].label),
            "%s: %s labelled %s", folders[f].folder, name, label);
    }
    CHECK(!strcmp(np_firmware_current(a), initial), "%s: runs %s", folders[f].folder, np_firmware_current(a));
    CHECK(!np_firmware_select(a, "16c") || folders[f].model[1] == '6', "%s: selected another model's firmware", folders[f].folder);
    CHECK(!np_firmware_select(a, "45") || !strcmp(folders[f].model, "45"), "%s: selected another model's firmware", folders[f].folder);
    CHECK(!np_firmware_select(a, "none"), "%s: selected a missing firmware", folders[f].folder);
    CHECK(!strcmp(np_firmware_current(a), initial), "%s: a refused selection changed the firmware", folders[f].folder);
    np_close(a);
  }
  printf("firmware lists: %s\n", np_firmware_label_of("15c-192"));
}

#ifndef _WIN32
/* A private KML folder. Keep the prepared calculators untouched, including
   while the other tests use them. Change just the last instruction. */
#include "debug_record.h"
#include "proc_capricorn.h"
#include "program_editor.h"
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#include <libxml/parser.h>
static bool modified(const char *source, const char *copy, unsigned *address, rom_word_t *word) {
  xmlDoc *doc = xmlReadFile(source, NULL, XML_PARSE_NONET);
  if (!doc) return false;
  xmlNode *last = NULL;
  for (xmlNode *chip = xmlDocGetRootElement(doc)->children; chip; chip = chip->next)
    for (xmlNode *mem = chip->children; mem; mem = mem->next)
      for (xmlNode *loc = mem->children; loc; loc = loc->next)
        if (xmlStrEqual(loc->name, BAD_CAST "loc")) last = loc;
  xmlChar *addr = last ? xmlGetProp(last, BAD_CAST "addr") : NULL;
  xmlChar *data = last ? xmlGetProp(last, BAD_CAST "data") : NULL;
  bool ok = addr && data;
  if (ok && address) {
    *address = strtoul((char *)addr, NULL, 0);
    *word = strtoul((char *)data, NULL, 0) ^ 1;
    char text[16];
    snprintf(text, sizeof text, "0x%x", *word);
    xmlSetProp(last, BAD_CAST "data", BAD_CAST text);
  }
  if (ok) ok = xmlSaveFile(copy, doc) > 0;
  xmlFree(addr);
  xmlFree(data);
  xmlFreeDoc(doc);
  return ok;
}

static void link_model(const char *root, const char *model, const char *folder, const char *tmpdir) {
  char from[4096], to[4096];
  snprintf(from, sizeof from, "%s/%s-adaptive", root, model);
  DIR *source = opendir(from);
  struct dirent *file;
  CHECK(source, "read %s", from);
  while (source && (file = readdir(source))) {
    if (file->d_name[0] == '.') continue;
    snprintf(from, sizeof from, "%s/%s-adaptive/%s", root, model, file->d_name);
    snprintf(to, sizeof to, "%s/%s", folder, file->d_name);
    if (tmpdir && !strcmp(file->d_name, "10c.ncd"))
      snprintf(to, sizeof to, "%s/calculators/10c/10c.ncd", tmpdir);
    CHECK(!symlink(from, to), "link %s", file->d_name);
  }
  if (source) closedir(source);
}

static void remove_model(const char *folder) {
  char to[4096];
  struct dirent *file;
  DIR *tmp = opendir(folder);
  while (tmp && (file = readdir(tmp))) {
    if (file->d_name[0] == '.') continue;
    snprintf(to, sizeof to, "%s/%s", folder, file->d_name);
    unlink(to);
  }
  if (tmp) closedir(tmp);
  rmdir(folder);
}

/* A copy's file name is its state identity. It must have no effect on
   program listings, memory size or the running model. */
static bool copy_file(const char *source, const char *target) {
  FILE *in = fopen(source, "rb"), *out = fopen(target, "wbx");
  bool ok = in && out;
  char bytes[8192];
  size_t n;
  while (ok && (n = fread(bytes, 1, sizeof bytes, in)))
    ok = fwrite(bytes, 1, n, out) == n;
  if (in) { if (ferror(in)) ok = false; fclose(in); }
  if (out && fclose(out)) ok = false;
  return ok;
}

static char *program_example(np_app *a, const char *model, bool restored) {
  char error[256] = "", text[128];
  const char *example = NULL;
  switch (np_progmem_catalog_for(a)) {
  case NP_PROGMEM_HP41_CATALOG: example = "LBL \"TEST\"\n3\nEND"; break;
  case NP_PROGMEM_HP65_MEMORY: example = "PROG\n2\n23\n11\nEND\n"; break;
  case NP_PROGMEM_HP95C_SLOTS: example = "model: 95c\nA-001  1\n"; break;
  default: {
    if (!np_program_model_supported(model)) return strdup("");
    static np_progmem_program draft;
    snprintf(text, sizeof text, "model: %s\n01  1  1\n", model);
    if (!strcmp(model, "15c-192") || !strcmp(model, "16c-extended")) {
      if (!restored) {
        static np_program program;
        tick(a, 1);
        if (!*trimmed(a)) key(a, 41);
        tick(a, 0.5);
        key(a, 35);
        CHECK(np_program_parse(text, &program, error, sizeof error) && load(a, &program, model),
              "%s load extended listing: %s", model, error);
      }
      CHECK(np_progmem_read(a, &draft, NULL) == 1 && !strcmp(draft.step[0].code[0], "1"),
            "%s read back extended program%s", model, restored ? " after restore" : "");
      np_program_editor editor = {0};
      char replacement[128];
      snprintf(replacement, sizeof replacement, "model: %s\n01  2  2\n", model);
      bool opened = np_editor_open(&editor, a, 0) && np_editor_import(&editor, replacement);
      char *file = opened ? np_editor_export_file(&editor) : NULL;
      char *plain = opened ? np_editor_export(&editor) : NULL;
      CHECK(file && strstr(file, model) && plain && strstr(plain, model),
            "%s editor import/export: %s", model, editor.message);
      free(file);
      free(plain);
      np_editor_close(&editor);
    }
    bool ok = np_progmem_import_listing(model, text, &draft, error, sizeof error);
    CHECK(ok && draft.count == 1 && !strcmp(model, draft.model), "%s import: %s", model, error);
    return ok ? np_progmem_export_text(a, 0, &draft) : NULL;
  }
  }
  if (!restored) {
    sim_advance(a->sim, 300000);
    CHECK(np_progmem_import_catalog(a, 0, example, error, sizeof error), "%s catalog import: %s", model, error);
  }
  return np_progmem_export_text(a, 0, NULL);
}

/* Voyager RAM is sparse. Count the installed registers, including those
   below the ordinary 15C's program area on the CE and Max. */
static unsigned readable_ram(np_app *a) {
  unsigned count = 0, end = sim_get_max_ram_addr(a->sim);
  uint64_t word;
  for (unsigned i = 0; i < end; ++i)
    if (sim_read_ram(a->sim, i, &word)) count++;
  return count;
}

static void compare_copy(np_app *a, const char *name, const char *copy, const char *state) {
  if (!np_firmware_select(a, name)) { CHECK(false, "select original %s", name); return; }
  calcdef_t *def = sim_get_calcdef(a->sim);
  char model[64], active[64], listing[64];
  snprintf(model, sizeof model, "%s", calcdef_get_model_name(def));
  snprintf(active, sizeof active, "%s", np_active_model(a));
  snprintf(listing, sizeof listing, "%s", np_firmware_listing_model(a));
  unsigned ram = readable_ram(a);
  int variant = calcdef_get_arch_variant(def);
  unsigned limit = calcdef_data_limit(def), steps = sim_debug_user_step_limit(a->sim);
  if (!strcmp(name, "15c-192") || !strcmp(name, "16c-extended"))
    CHECK(!strcmp(listing, name) && steps == (!strcmp(name, "15c-192") ? 1344 : 999),
          "%s original listing %s, %u steps", name, listing, steps);
  char *expected = program_example(a, listing, false);
  CHECK(expected, "%s original export", name);
  for (int restored = 0; restored <= 1; ++restored) {
    bool ok = restored ? np_state_save(a, state) && np_firmware_select(a, name) && np_state_restore(a, state)
                       : np_firmware_select(a, copy);
    CHECK(ok && !strcmp(np_firmware_current(a), copy), "%s: %s copy %s", name,
          restored ? "reopen" : "select", copy);
    if (!ok) break;
    def = sim_get_calcdef(a->sim);
    CHECK(!strcmp(model, calcdef_get_model_name(def)) && !strcmp(active, np_active_model(a)) &&
          variant == calcdef_get_arch_variant(def), "%s copy changed model", name);
    CHECK(ram == readable_ram(a) && limit == calcdef_data_limit(def) &&
          steps == sim_debug_user_step_limit(a->sim), "%s copy changed memory or step limit", name);
    if (np_is_hp75(a))
      CHECK(*capricorn_rom_dir(a->sim), "%s copy lost the calculator ROM folder", name);
    const char *running = np_firmware_listing_model(a);
    CHECK(!strcmp(listing, running), "%s copy uses %s listings, expected %s", name, running, listing);
    char *actual = program_example(a, running, restored);
    CHECK(actual && expected && !strcmp(actual, expected), "%s copy import/export differs", name);
    free(actual);
  }
  printf("%s -> %s: model %s, listings %s, RAM %u, steps %u\n", name, copy, model, listing, ram, steps);
  free(expected);
}

static void all_copies(const char *dir, const char *listing) {
  char *root = realpath(dir, NULL);
  DIR *models = root ? opendir(root) : NULL;
  struct dirent *folder, *entry;
  int count = 0;
  while (models && (folder = readdir(models))) {
    const char *suffix = strstr(folder->d_name, "-adaptive");
    if (!suffix || strcmp(suffix, "-adaptive")) continue;
    char model[32], copy[64], tmp[] = "/tmp/np-rename-XXXXXX", from[4096], to[256], state[256];
    snprintf(model, sizeof model, "%.*s", (int)(suffix - folder->d_name), folder->d_name);
    if (!mkdtemp(tmp)) { CHECK(false, "private folder for %s", model); continue; }
    /* As installed, the 75C has its separate ROMs in calculators/75c/roms.
       Put only the renamed NCD beside the KML, in a different directory. */
    char skin[96], shared[96], faces[96];
    bool split = !strcmp(model, "75c");
    if (split) {
      snprintf(shared, sizeof shared, "%s/calculators", tmp);
      snprintf(faces, sizeof faces, "%s/faceplates", tmp);
      snprintf(skin, sizeof skin, "%s/faceplates/75c-adaptive", tmp);
      CHECK(!symlink(root, shared) && !mkdir(faces, 0700) && !mkdir(skin, 0700), "75C package layout");
    } else strcpy(skin, tmp);
    link_model(root, model, skin, NULL);
    snprintf(to, sizeof to, "%s/%s.kml", skin, model);
    np_app *a = np_open_for_keyboard(to);
    CHECK(a, "open %s: %s", model, np_open_error());
    snprintf(copy, sizeof copy, "%s-copy", model);
    snprintf(to, sizeof to, "%s/%s.ncd", skin, copy);
    snprintf(state, sizeof state, "%s/copy.nst", skin);
    snprintf(from, sizeof from, "%s/%s", root, folder->d_name);
    DIR *source = opendir(from);
    CHECK(source, "read firmware for %s", model);
    while (a && source && (entry = readdir(source))) {
      const char *dot = strrchr(entry->d_name, '.');
      if (!dot || strcmp(dot, ".ncd")) continue;
      char name[64];
      snprintf(name, sizeof name, "%.*s", (int)(dot - entry->d_name), entry->d_name);
      snprintf(from, sizeof from, "%s/%s/%s", root, folder->d_name, entry->d_name);
      if (!copy_file(from, to)) { CHECK(false, "copy %s", name); continue; }
      int n = np_firmware_count(a);
      CHECK(n >= 2 && !strcmp(np_firmware_name(a, n-1), copy), "menu for %s", name);
      compare_copy(a, name, copy, state);
      if (!strcmp(name, "15c-192")) {
        static np_program program;
        char error[256] = "";
        CHECK(!strcmp(np_firmware_current(a), copy) &&
              np_program_parse_file(listing, &program, error, sizeof error) &&
              load(a, &program, "Partial Fractions on renamed Max"),
              "renamed Max must accept the 15c-192 listing: %s", error);
      }
      unlink(to);
      count++;
    }
    if (source) closedir(source);
    if (a) np_close(a);
    remove_model(skin);
    if (split) { unlink(shared); rmdir(faces); rmdir(tmp); }
  }
  if (models) closedir(models);
  free(root);
  CHECK(count > 0, "no packaged firmware tested");
  printf("Compared %d packaged definitions with renamed copies and reopened states\n", count);
}

static void own_files(const char *dir, const char *model) {
  char tmpdir[] = "/tmp/np-firmware-XXXXXX", folder[96], from[4096], to[4096], copy[256], state[256];
  char *root = realpath(dir, NULL);
  if (!root || !mkdtemp(tmpdir)) { CHECK(false, "private calculator folder"); free(root); return; }
  /* A packaged 10C, and a standalone KML for the 35. */
  bool split = !strcmp(model, "10c");
  strcpy(folder, tmpdir);
  if (split) {
    snprintf(to, sizeof to, "%s/faceplates", tmpdir);
    CHECK(!mkdir(to, 0700), "faceplates directory");
    snprintf(folder, sizeof folder, "%s/faceplates/10c-adaptive", tmpdir);
    CHECK(!mkdir(folder, 0700), "KML directory");
    snprintf(to, sizeof to, "%s/calculators", tmpdir);
    CHECK(!mkdir(to, 0700), "calculators directory");
    snprintf(to, sizeof to, "%s/calculators/10c", tmpdir);
    CHECK(!mkdir(to, 0700), "NCD directory");
  }
  link_model(root, model, folder, split ? tmpdir : NULL);
  snprintf(from, sizeof from, "%s/%s-adaptive/%s%s.ncd", root, model, model, split ? "" : "-early");
  snprintf(copy, sizeof copy, "%s/%s-my_ROM.ncd", folder, model);
  snprintf(state, sizeof state, "%s/saved.nst", folder);
  unsigned address = 0;
  rom_word_t expected = 0, word = 0;
  CHECK(modified(from, copy, split ? &address : NULL, &expected), "copy %s", from);
  snprintf(to, sizeof to, "%s/%s.kml", folder, model);
  np_app *a = np_open(to);
  CHECK(a, "open %s", to);
  if (a && !strcmp(model, "35")) {
    CHECK(np_firmware_count(a) == 3 && !strcmp(np_firmware_label(a, 1), "35 (early microcode)") &&
          !strcmp(np_firmware_label(a, 2), "35-my_ROM"), "built-in order and labels before own file");
    CHECK(np_firmware_select(a, "35-my_ROM"), "select renamed 35-early");
    tick(a, 1);
    CHECK(np_state_save(a, state) && np_firmware_select(a, "35") && np_state_restore(a, state) &&
          !strcmp(np_firmware_current(a), "35-my_ROM"), "reopen state on renamed 35-early");
    printf("Renamed 35-early restored as %s\n", np_firmware_current(a));
  } else if (a) {
    CHECK(np_firmware_count(a) == 2 && !strcmp(np_firmware_name(a, 1), "10c-my_ROM"),
          "NCD only beside the packaged 10C KML");
    for (int i = 69; i >= 0; --i) {
      snprintf(to, sizeof to, "%s/10c-v%02d.ncd", folder, i);
      CHECK(!link(copy, to), "extra file %d", i);
    }
    snprintf(to, sizeof to, "%s/calculators/10c/10c-v05.ncd", tmpdir);
    CHECK(!link(copy, to), "same name in both folders");
    const char *ignored[] = {"10c-", "10c-a.b", "11c-v", "10c-12345678901234567890123456789012345678901"};
    for (unsigned i = 0; i < sizeof ignored / sizeof *ignored; i++) {
      snprintf(to, sizeof to, "%s/%s.ncd", folder, ignored[i]);
      CHECK(!link(copy, to), "ignored file %s", to);
    }
    snprintf(to, sizeof to, "%s/10c-alias.ncd", folder);
    CHECK(!symlink(copy, to), "link alias");
    int n = np_firmware_count(a);
    CHECK(n == 72 && !strcmp(np_firmware_name(a, 0), "10c") &&
          !strcmp(np_firmware_label(a, 1), "10c-my_ROM") && !strcmp(np_firmware_name(a, 71), "10c-v69"),
          "10C sorted choices beyond four and 64: %d", n);
    CHECK(!np_firmware_select(a, "10c-../10c-my_ROM") && !np_firmware_select(a, "10c-alias"), "unsafe name");
    CHECK(np_firmware_select(a, "10c-my_ROM") && sim_read_rom(a->sim, 0, address, &word) &&
          word == expected, "modified 10C instruction at %x", address);
    tick(a, 0.5);
    CHECK(np_state_save(a, state), "save own firmware");
    CHECK(np_firmware_select(a, "10c"), "back to original");
    CHECK(np_state_restore(a, state) && !strcmp(np_firmware_current(a), "10c-my_ROM") &&
          sim_read_rom(a->sim, 0, address, &word) && word == expected, "restore own firmware");
    CHECK(np_firmware_select(a, "10c") && !unlink(copy), "remove own file");
    sim_t *running = a->sim;
    CHECK(!np_state_restore(a, state) && strstr(np_state_notice(), "10c-my_ROM.ncd") && a->sim == running,
          "missing file refused and identified: %s", np_state_notice());
    snprintf(from, sizeof from, "%s/35-adaptive/35.ncd", root);
    CHECK(modified(from, copy, &address, &expected), "wrong processor fixture");
    CHECK(!np_firmware_select(a, "10c-my_ROM") && !np_state_restore(a, state) && a->sim == running,
          "wrong processor leaves original running");
    snprintf(from, sizeof from, "%s/11c-adaptive/11c.ncd", root);
    CHECK(modified(from, copy, NULL, NULL), "same processor, unrelated model");
    CHECK(!np_firmware_select(a, "10c-my_ROM") && a->sim == running, "11C refused on 10C");
    FILE *bad = fopen(copy, "wb");
    if (bad) { fputs("<calcdef>", bad); fclose(bad); }
    CHECK(bad && !np_firmware_select(a, "10c-my_ROM") && !np_state_restore(a, state) &&
          a->sim == running && !strcmp(np_firmware_current(a), "10c"), "damaged NCD");
    CHECK(!truncate(copy, 8 * 1024 * 1024 + 1) && !np_firmware_select(a, "10c-my_ROM") &&
          a->sim == running, "oversized NCD");
    CHECK(!unlink(copy), "remove damaged copy");
    snprintf(from, sizeof from, "%s/10c-v69.ncd", folder);
    CHECK(!link(from, copy) && np_state_restore(a, state) && !strcmp(np_firmware_current(a), "10c-my_ROM"),
          "same state reopens after file comes back");
    printf("10C: %d firmware choices, saved state reopened on %s\n", n, np_firmware_current(a));
  }
  if (a) np_close(a);
  free(root);
  remove_model(folder);
  if (split) {
    snprintf(to, sizeof to, "%s/calculators/10c/10c-v05.ncd", tmpdir); unlink(to);
    snprintf(to, sizeof to, "%s/calculators/10c/10c.ncd", tmpdir); unlink(to);
    snprintf(to, sizeof to, "%s/calculators/10c", tmpdir); rmdir(to);
    snprintf(to, sizeof to, "%s/calculators", tmpdir); rmdir(to);
    snprintf(to, sizeof to, "%s/faceplates", tmpdir); rmdir(to);
    rmdir(tmpdir);
  }
}
#endif

static void collector_faces(const char *dir) {
  static const char *models[] = {"15c", "16c"};
  static const char *defaults[] = {"15c-192", "16c-extended"};
  for (unsigned i = 0; i < sizeof models / sizeof models[0]; i++) {
    const char *model = models[i];
    char folder[24], path[4096], error[512];
    snprintf(folder, sizeof folder, "%s-ce", model);
    np_app *ce = open_kml(dir, folder, model);
    if (!ce) continue;
    CHECK(!strcmp(np_firmware_current(ce), defaults[i]), "%s starts on %s", folder, np_firmware_current(ce));
    CHECK(!strcmp(np_active_model(ce), model), "%s: base model changed", folder);
    if (np_set_render_size(ce, 1289, 797)) {
      int x = 87;
      while (x <= 626 && (ce->base[759 * ce->width + x] & 255) >= 160)
        x++;
      CHECK(x > 626, "%s: silver trim is interrupted at x=%d", folder, x);
    } else {
      CHECK(false, "%s: cannot render CE landscape", folder);
    }
    int count = np_firmware_count(ce);
    CHECK(count == 3, "%s: expected all three firmware choices", folder);
    for (int choice = 0; choice < count; choice++) {
      const char *name = np_firmware_name(ce, choice);
      CHECK(np_firmware_select(ce, name) && !strcmp(np_firmware_current(ce), name),
            "%s: cannot select %s", folder, name);
    }

    snprintf(path, sizeof path, "%s/%s/%s.kml", dir, folder, model);
    snprintf(folder, sizeof folder, "%s-adaptive", model);
    np_app *base = open_kml(dir, folder, model);
    if (base) {
      CHECK(np_set_render_size(base, 420, 680) && np_set_render_size(ce, 420, 680) &&
            np_shown_orientation(ce) == 'P' &&
            !memcmp(base->base, ce->base, 420 * 680 * sizeof *base->base),
            "%s: CE portrait differs from the regular portrait", model);
      sim_t *sim = base->sim;
      CHECK(np_select_skin(base, path, error, sizeof error), "%s: cannot select CE face: %s", model, error);
      CHECK(base->sim == sim && !strcmp(np_firmware_current(base), model),
            "%s: selecting the CE face changed the running firmware", model);
      np_close(base);
    }
    np_close(ce);
  }
}

static void memory(const char *dir) {
  static const struct { const char *firmware, *mem, *mem19; } cases[] = {
    {"15c", "19 46  0-0", NULL},
    {"15c-ce", "19 78 00-0", NULL},
    {"15c-192", "94 99 00-0", "19174 00-0"},
  };
  np_app *a = open_kml(dir, "15c", "15c");
  if (!a) return;
  for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    if (!firmware(a, cases[i].firmware)) continue;
    CHECK(!strcmp(np_firmware_current(a), cases[i].firmware), "runs %s", np_firmware_current(a));
    const char *shown = mem(a);
    CHECK(!strcmp(shown, cases[i].mem), "%s: MEM [%s], expected [%s]", cases[i].firmware, shown, cases[i].mem);
    printf("%s: MEM [%s]\n", cases[i].firmware, shown);
    if (cases[i].mem19) {
      script(a, "Max: 19 DIM (i)", "model: 15c\nkeys: <-\nkeys: 19 f SIN COS\nkeys: RCL SIN COS => 19.0000\n");
      shown = mem(a);
      CHECK(!strcmp(shown, cases[i].mem19), "%s: MEM with 19 DIM (i) [%s], expected [%s]",
            cases[i].firmware, shown, cases[i].mem19);
      printf("%s: MEM with 19 DIM (i) [%s]\n", cases[i].firmware, shown);
    }
  }
  np_close(a);
}

static void lines(const char *dir) {
  /* 512 one-key lines: digits 1 to 9, which the 15C shows as the digit. */
  static np_program p;
  static char text[512 * 16 + 64];
  size_t n = (size_t)snprintf(text, sizeof text, "model: 15c\n");
  for (int i = 1; i <= 512; i++)
    n += (size_t)snprintf(text + n, sizeof text - n, "%03d  %d\n", i, (i - 1) % 9 + 1);
  char error[256];
  CHECK(np_program_parse(text, &p, error, sizeof error), "512-line listing: %s", error);
  np_app *a = open_kml(dir, "15c", "15c");
  if (!a) return;
  /* Line 500 holds the digit (500 - 1) mod 9 + 1 = 5; P/R shows "500-    5". */
  /* GTO CHS nnn is still busy when the keys after it come: wait for X. */
  const char *both = "model: 15c\nkeys: GTO CHS 5 0 0 => 0.0000\nkeys: g R/S => 500- 5\nkeys: g R/S\n";
  if (firmware(a, "15c-ce") && load(a, &p, "512 lines on the CE")) {
    script(a, "CE: GTO CHS 500", both);
    script(a, "CE: GTO CHS 513", "model: 15c\nkeys: GTO CHS 5 1 3 => Error 4\nkeys: <-\n");
  }
  if (firmware(a, "15c-192") && load(a, &p, "512 lines on Max"))
    script(a, "Max: GTO CHS 500", both);
  np_close(a);
}

/* Pepin Torres' guide (pf-users-guide.pdf, in hpcalc.org's
   hp15c-engineering-basics-partfrac.zip): A is 2 x N, row 1 the numerator
   (A[1,1] = 0), row 2 the poles; GSB A; B is 1 x N. 19 DIM (i): the program
   uses R0 to R.9. */
static const char *order4 =
  "model: 15c\n"
  "source: (s+5)/((s-4)(s+2)(s-1)^2) = (1/6)/(s-4) - (1/18)/(s+2) - (1/9)/(s-1) - (2/3)/(s-1)^2\n"
  "keys: 19 f SIN COS\n"
  "keys: 2 ENTER 4 f SIN A\n"
  "keys: f CHS 1 f RCL\n"
  "keys: 0 STO A 0 STO A 1 STO A 5 STO A\n"
  "keys: 4 STO A 2 CHS STO A 1 STO A 1 STO A\n"
  "keys: f RCL GSB A\n"
  "wait: 900\n"
  "keys: f CHS 1 f RCL RCL B  => 0.1667\n"
  "keys: RCL B  => -0.0556\n"
  "keys: RCL B  => -0.1111\n"
  "keys: RCL B  => -0.6667\n"
  "keys: f RCL\n";
#define ORDER5_SETUP \
  "model: 15c\n" \
  "source: the guide's example, A = [[0 0 0 1 5] [4 -2 1 1 1]]: B = 0.055555 0.0185185 -0.074074 -0.11111 -.6666\n" \
  "keys: 19 f SIN COS\n" \
  "keys: 2 ENTER 5 f SIN A\n" \
  "keys: f CHS 1 f RCL\n" \
  "keys: 0 STO A 0 STO A 0 STO A 1 STO A 5 STO A\n" \
  "keys: 4 STO A 2 CHS STO A 1 STO A 1 STO A 1 STO A\n" \
  "keys: f RCL GSB A\n" \
  "wait: 900\n"
static const char *order5_fails = ORDER5_SETUP "keys: => Error 10\nkeys: <-\n";
static const char *order5 = ORDER5_SETUP
  "keys: f CHS 1 f RCL RCL B  => 0.0556\n"
  "keys: RCL B  => 0.0185\n"
  "keys: RCL B  => -0.0741\n"
  "keys: RCL B  => -0.1111\n"
  "keys: RCL B  => -0.6667\n"
  "keys: f RCL\n";
static const char *order7 =
  "model: 15c\n"
  "source: (s+5)/((s-4)(s+2)(s-3)(s+1)(s-1)^3) = (1/90)/(s-4) + (1/270)/(s+2) - (1/20)/(s-3) - (1/40)/(s+1)"
  " + (13/216)/(s-1) + (1/36)/(s-1)^2 + (1/6)/(s-1)^3 (worked independently)\n"
  "keys: 19 f SIN COS\n"
  "keys: 2 ENTER 7 f SIN A\n"
  "keys: f CHS 1 f RCL\n"
  "keys: 0 STO A 0 STO A 0 STO A 0 STO A 0 STO A 1 STO A 5 STO A\n"
  "keys: 4 STO A 2 CHS STO A 3 STO A 1 CHS STO A 1 STO A 1 STO A 1 STO A\n"
  "keys: f RCL GSB A\n"
  "wait: 1800\n"
  "keys: f CHS 1 f RCL RCL B  => 0.0111\n"
  "keys: RCL B  => 0.0037\n"
  "keys: RCL B  => -0.0500\n"
  "keys: RCL B  => -0.0250\n"
  "keys: RCL B  => 0.0602\n"
  "keys: RCL B  => 0.0278\n"
  "keys: RCL B  => 0.1667\n"
  "keys: f RCL\n";

static void fractions(const char *dir, const char *listing) {
  static np_program p;
  char error[256];
  if (!np_program_parse_file(listing, &p, error, sizeof error)) { CHECK(false, "%s: %s", listing, error); return; }
  np_app *a = open_kml(dir, "15c", "15c");
  if (!a) return;
  /* The listing is for 15c-192: a 15C face accepts it only on Max. */
  CHECK(strcmp(p.model, "15c-192") == 0, "listing model %s", p.model);
  {
    np_prog_options o = {.clear = true};
    np_prog_report *r = malloc(sizeof *r);
    CHECK(np_program_load(a, &p, &o, r) == NP_PROG_MODEL_MISMATCH, "a 15c-192 listing loaded on the original 15C");
    bool max = firmware(a, "15c-192") && load(a, &p, "the 15c-192 listing on a 15C face running Max");
    printf("15c-192 listing: refused on the original 15C, %s on a 15C face running Max\n", max ? "loads" : "FAILS");
    free(r);
  }
  snprintf(p.model, sizeof p.model, "15c");   /* the rest run on the CE, whose listing model is 15c */
  if (firmware(a, "15c-ce") && load(a, &p, "Partial Fractions on the CE")) {
    script(a, "CE: Partial Fractions order 4", order4);
    script(a, "CE: Partial Fractions order 5 (Error 10)", order5_fails);
  }
  if (firmware(a, "15c-192") && load(a, &p, "Partial Fractions on Max")) {
    script(a, "Max: Partial Fractions order 5", order5);
    script(a, "Max: Partial Fractions order 7", order7);
  }
  np_close(a);
}

/* Stage 2: a state names its firmware and restore follows it. Saved on Max
   (15c-192) it loads into Max, with its program and memory, whichever 15C
   firmware is open; a 15C face stays a 15C face. */
static void states(const char *dir) {
  char path[4096];
  snprintf(path, sizeof path, "%s/firmware-state-test.xml", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp");
  np_app *a = open_kml(dir, "15c", "15c");
  if (!a) return;
  if (firmware(a, "15c-192")) {
    script(a, "Max: store 73 in R1", "model: 15c\nkeys: 7 3 STO 1\nkeys: <- => 0.0000\n");
    CHECK(np_state_save(a, path), "cannot save the Max state");
    static const char *others[] = {"15c", "15c-ce"};
    for (int i = 0; i < 2; i++) {
      CHECK(np_firmware_select(a, others[i]), "cannot select %s", others[i]);
      CHECK(np_state_restore(a, path), "restore of a Max state on %s", others[i]);
      CHECK(!strcmp(np_firmware_current(a), "15c-192"), "restore on %s ran %s", others[i], np_firmware_current(a));
      tick(a, 0.5);
      script(a, "Max state: R1", "model: 15c\nkeys: RCL 1 => 73.0000\nkeys: <-\n");
      CHECK(!strcmp(mem(a), "94 99 00-0"), "Max state: MEM [%s], expected [94 99 00-0]", mem(a));
      printf("state saved on 15c-192 restored on %s: runs %s\n", others[i], np_firmware_current(a));
    }
    CHECK(np_state_restore(a, path) && !strcmp(np_firmware_current(a), "15c-192"), "restore on Max");
    remove(path);
  }
  np_close(a);
  /* The same on the 16C: saved on 16c-extended, restored from the original. */
  a = open_kml(dir, "16c", "16c");
  if (!a) return;
  if (firmware(a, "16c-extended")) {
    script(a, "Extended: store 73 in R1", "model: 16c\nkeys: 7 3 STO 1\nkeys: 5 => 5 h\n");
    CHECK(np_state_save(a, path), "cannot save the Extended state");
    CHECK(np_firmware_select(a, "16c"), "cannot select 16c");
    CHECK(np_state_restore(a, path), "restore of an Extended state on the 16C");
    CHECK(!strcmp(np_firmware_current(a), "16c-extended"), "restore on the 16C ran %s", np_firmware_current(a));
    tick(a, 0.5);
    script(a, "Extended state: R1", "model: 16c\nkeys: RCL 1 => 73 h\n");
    printf("state saved on 16c-extended restored on 16c: runs %s\n", np_firmware_current(a));
    remove(path);
  }
  np_close(a);
  /* The 35-early is firmware of the 35; a state saved on it
     restores into the 35 face running the early microcode. */
  a = open_kml(dir, "35", "35");
  if (a) {
    CHECK(np_firmware_select(a, "35-early"), "cannot select 35-early");
    tick(a, 1.0);
    CHECK(np_state_save(a, path), "cannot save the early-35 state");
    CHECK(np_firmware_select(a, "35"), "cannot select 35");
    CHECK(np_state_restore(a, path), "restore of an early-35 state on the 35");
    CHECK(!strcmp(np_firmware_current(a), "35-early"), "restore on the 35 ran %s", np_firmware_current(a));
    printf("state saved on 35-early restored on 35: runs %s\n", np_firmware_current(a));
    remove(path);
    np_close(a);
  }
  /* The 80 released with one firmware. A saved calculation must continue
     in that version even if a fresh calculator would use the other one. */
  a = open_kml(dir, "80-adaptive", "80");
  if (!a) return;
  static const char *versions[] = {"80", "80-regular"};
  static const int example[] = {21, 52, 72, 41, 73, 81};  /* orange prefix, 7, 1, SAVE, 2, divide */
  static const char *expected[] = {"-5.         -99", "-5.         -01"};
  for (int i = 0; i < 2; i++) {
    CHECK(np_firmware_select(a, versions[i]), "cannot select %s", versions[i]);
    tick(a, 1);
    for (unsigned j = 0; j < sizeof example / sizeof example[0]; j++)
      key(a, example[j]);
    CHECK(np_state_save(a, path), "cannot save %s", versions[i]);
    CHECK(np_firmware_select(a, versions[1-i]), "cannot select %s", versions[1-i]);
    CHECK(np_state_restore(a, path), "cannot restore %s", versions[i]);
    CHECK(!strcmp(np_firmware_current(a), versions[i]), "restoring %s ran %s", versions[i], np_firmware_current(a));
    tick(a, 0.5);
    key(a, 43);  /* CHS */
    printf("%s after restore and CHS: [%s]\n", versions[i], trimmed(a));
    CHECK(!strcmp(trimmed(a), expected[i]), "%s CHS: [%s], expected [%s]", versions[i], trimmed(a), expected[i]);
    remove(path);
  }
  np_close(a);
}

int main(int argc, char **argv) {
  if (argc != 3) { fputs("usage: np-firmware-test CALCULATORS PARTIAL_FRACTIONS_LISTING\n", stderr); return 2; }
  choices(argv[1]);
#ifndef _WIN32
  own_files(argv[1], "10c");
  own_files(argv[1], "35");
  all_copies(argv[1], argv[2]);
#endif
  collector_faces(argv[1]);
  memory(argv[1]);
  lines(argv[1]);
  fractions(argv[1], argv[2]);
  states(argv[1]);
  if (failures) return 1;
  puts("PASS: firmware choice (15C original, CE, 15.2 mode; 16C original, Extended; 35/45 later and early; 80 patent and regular)");
  return 0;
}
