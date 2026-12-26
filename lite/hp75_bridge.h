/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Included by bridge.c for the HP-75C engine's app. */
#include "hp75_load_list.h"
#include "hp75_ports.h"
#include "proc_capricorn.h"

static np_hp75_load_set hp75_load_set;
static char *hp75_checklist;
static char hp75_message[1024];

EMSCRIPTEN_KEEPALIVE
const char *lite_hp75_read(const char *path) {
  np_hp75_load_free(&hp75_load_set);
  free(hp75_checklist);
  hp75_checklist = NULL;
  hp75_message[0] = '!';
  if (!np_hp75_load_read_file(path, &hp75_load_set, hp75_message + 1, sizeof hp75_message - 1))
    return hp75_message;
  size_t size = np_hp75_load_list_size(&hp75_load_set);
  hp75_checklist = size ? malloc(size) : NULL;
  return np_hp75_load_list(app, &hp75_load_set, hp75_checklist, size);
}

EMSCRIPTEN_KEEPALIVE
int lite_hp75_present(unsigned index) {
  return index < hp75_load_set.count && np_hp75_has_file(app, hp75_load_set.files[index].name);
}

EMSCRIPTEN_KEEPALIVE
const char *lite_hp75_load(const char *chosen) {
  bool *pick = calloc(hp75_load_set.count ? hp75_load_set.count : 1, sizeof *pick);
  if (!pick) return "!Out of memory.";
  size_t want = 0;
  for (size_t i = 0; i < hp75_load_set.count && chosen[i]; i++)
    want += pick[i] = chosen[i] == '1' && hp75_load_set.files[i].loadable;
  int loaded = want ? np_hp75_load(app, &hp75_load_set, pick, hp75_message + 1, sizeof hp75_message - 1) : -1;
  free(pick);
  if (!want) return "!No file was chosen.";
  hp75_message[0] = '!';
  return loaded > 0 && (size_t)loaded == want ? hp75_message + 1 : hp75_message;
}

/* The ROM's directory at DIRECT (Roo Memory Document, NOMAS vol. 2).
   Export the same DR entry + body that Load Program reads. */
static unsigned lite_hp75_word(hp75_t *machine, unsigned address) {
  return hp75_peek(machine, address) | hp75_peek(machine, address + 1) << 8;
}

EMSCRIPTEN_KEEPALIVE
const char *lite_hp75_directory(int export_entry, const char *expected) {
  hp75_t *machine = capricorn_machine(app->sim);
  static char directory[32768];
  size_t used = 0;
  directory[0] = 0;
  unsigned top = HP75_RAM_TOP(machine);
  for (unsigned entry = 0x854a; entry + NP_HP75_FILE_HEADER <= top; entry += NP_HP75_FILE_HEADER) {
    unsigned loc = lite_hp75_word(machine, entry);
    if (!loc) break;
    unsigned size = lite_hp75_word(machine, entry + 2);
    char kind = hp75_peek(machine, entry + 5);
    if (loc < 0x8000 || loc > top || size > top - loc || !np_hp75_lif_of_kind(kind)) continue;
    char name[9] = {0};
    for (int i = 0; i < 8; i++) name[i] = hp75_peek(machine, entry + 10 + i);
    size_t len = strnlen(name, 8);
    while (len && name[len - 1] == ' ') name[--len] = 0;
    if (!(name[0] == '.' || (name[0] >= 'A' && name[0] <= 'Z'))) continue;
    bool valid = strpbrk(name, ":'\"") == NULL;
    for (size_t i = 0; i < len; i++) valid &= name[i] > ' ' && name[i] <= '~';
    if (!valid) continue;
    if (export_entry) {
      if (entry != (unsigned)export_entry || strcmp(name, expected)) continue;
      FILE *file = fopen("/hp75-export", "wb");
      if (!file) return "!Could not export the file.";
      bool ok = true;
      for (unsigned i = 0; i < NP_HP75_FILE_HEADER; i++)
        ok &= fputc(hp75_peek(machine, entry + i), file) != EOF;
      for (unsigned i = 0; i < size; i++) ok &= fputc(hp75_peek(machine, loc + i), file) != EOF;
      return fclose(file) == 0 && ok ? "" : "!Could not write the file.";
    }
    int n = snprintf(directory + used, sizeof directory - used, "%u\t%s\t%s\n",
                     entry, name, np_hp75_kind_name(kind));
    if (n < 0 || (size_t)n >= sizeof directory - used) return "!The directory is too large.";
    used += (size_t)n;
  }
  return export_entry ? "!The file is no longer in memory." : directory;
}

EMSCRIPTEN_KEEPALIVE
void lite_hp75_devices(int locks, const char *disc1, const char *disc2, const char *input) {
  np_hp75_hpil h = {.devices = NP_HP75_DISC | NP_HP75_DISC2 | NP_HP75_DOSLINK,
                    .read_only = {(locks & 1) != 0, (locks & 2) != 0}};
  snprintf(h.disc[0], sizeof h.disc[0], "%s", disc1);
  snprintf(h.disc[1], sizeof h.disc[1], "%s", disc2);
  snprintf(h.dos_in, sizeof h.dos_in, "%s", input);
  snprintf(h.dos_out, sizeof h.dos_out, "/hp75-dos-output");
  np_hp75_hpil_defaults(&h);
  if (app) np_hp75_set_hpil(app, &h);
}

EMSCRIPTEN_KEEPALIVE
const char *lite_hp75_image(const char *path, int create) {
  if (create >= 0)
    return np_hp75_new_image(path, (unsigned)create, hp75_message, sizeof hp75_message)
      ? "" : hp75_message;
  return np_hp75_check_image(path, hp75_message, sizeof hp75_message) ? "" : hp75_message;
}

EMSCRIPTEN_KEEPALIVE
const char *lite_hp75_media(void) {
  hp75_message[0] = 0;
  for (unsigned i = 0; i < np_hp75_medium_count; i++) {
    size_t n = strlen(hp75_message);
    snprintf(hp75_message + n, sizeof hp75_message - n, "%s\n", np_hp75_media[i].name);
  }
  return hp75_message;
}

EMSCRIPTEN_KEEPALIVE
int lite_hp75_doslink_error(void) { return np_hp75_doslink_error(app); }

EMSCRIPTEN_KEEPALIVE
void lite_hp75_rewind(void) { np_hp75_doslink_clear(app); }

EMSCRIPTEN_KEEPALIVE
const char *lite_hp75_modules(void) {
  hp75_message[0] = 0;
  for (unsigned i = 0; i < np_hp75_module_count; i++) {
    if (!np_hp75_module_available(app, i)) continue;
    size_t n = strlen(hp75_message);
    snprintf(hp75_message + n, sizeof hp75_message - n, "%s\t%s\n",
             np_hp75_modules[i].file, np_hp75_modules[i].name);
  }
  return hp75_message;
}

EMSCRIPTEN_KEEPALIVE
const char *lite_hp75_port(int port) { return capricorn_port(app->sim, port); }

EMSCRIPTEN_KEEPALIVE
int lite_hp75_memory(int pod) { return pod ? np_hp75_pod(app) : np_hp75_ram_module(app); }

EMSCRIPTEN_KEEPALIVE
const char *lite_hp75_configure(int port, const char *file, int size) {
  hp75_message[0] = 0;
  if (port > 0) np_hp75_port_change(app, port, *file ? file : NULL, hp75_message, sizeof hp75_message);
  else if (port == 0) np_hp75_ram_change(app, size != 0, hp75_message, sizeof hp75_message);
  else np_hp75_pod_change(app, size, hp75_message, sizeof hp75_message);
  return hp75_message;
}
