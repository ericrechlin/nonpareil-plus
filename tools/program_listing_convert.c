/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The corpus converter uses the production spelling and listing writer. */
#include "program_listing.h"
#include "program_loader.h"
#include "program_memory.h"
#include "program_mnemonic_catalog.h"
#include "hp41_listing.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "program_commands_95c.inc"

static const char *unpadded(const char *s) {
  while (*s == '0' && isdigit((unsigned char)s[1])) s++;
  return s;
}

static void keyboard_name(const char *model, const np_prog_step *step,
                          const np_prog_step *previous, const char *codes, char name[96],
                          const np_progmem_step *catalog, size_t count) {
  if (!strcmp(model, "95c")) {
    for (size_t n = 0; n < sizeof hp95c_commands / sizeof hp95c_commands[0]; n++)
      if (!strcasecmp(hp95c_commands[n].codes, codes)) {
        snprintf(name, 96, "%s", hp95c_commands[n].name);
        return;
      }
    return;
  }
  if (!strcmp(model, "55") &&
      np_progmem_hp55_shift_label(codes, previous ? previous->code[0] : NULL, name, 96))
    return;
  for (size_t n = 0; n < count; n++) {
    const np_progmem_step *entry = &catalog[n];
    if (entry->count != step->count || entry->user != step->user)
      continue;
    int i = 0;
    while (i < step->count && !strcasecmp(unpadded(entry->code[i]), unpadded(step->code[i])))
      i++;
    if (i == step->count) {
      snprintf(name, 96, "%s", entry->mnemonic);
      return;
    }
  }
}

static bool keyboard(np_listing_text *out, const char *path, const char *model, char error[256]) {
  np_program *p = malloc(sizeof *p), *check = malloc(sizeof *check);
  size_t count = np_progmem_mnemonic_catalog_count(model);
  np_progmem_step *catalog = count ? calloc(count, sizeof *catalog) : NULL;
  bool ok = p && check && (!count || catalog) && np_program_parse_file(path, p, error, 256) &&
            !strcmp(p->model, model);
  for (size_t n = 0; ok && n < count; n++)
    np_progmem_mnemonic_catalog_step(model, n, &catalog[n]);
  for (int i = 0; ok && i < p->count; i++) {
    const np_prog_step *step = &p->step[i];
    char codes[32], name[96] = "";
    size_t used = 0;
    for (int j = 0; j < step->count; j++)
      used += snprintf(codes + used, sizeof codes - used, "%s%s", j ? " " : "", step->code[j]);
    keyboard_name(model, step, i ? &p->step[i - 1] : NULL, codes, name, catalog, count);
    if (step->user) strcpy(codes + used, " u");
    ok = np_listing_step(out, model, step->program, step->number >= 0 ? step->number : i + 1,
                         p->count, codes, name);
    if (!ok) snprintf(error, 256, "line %d: cannot write %s", step->line, codes);
  }
  ok = ok && np_program_read_listing(out->s, model, false, check, error, 256);
  if (ok && (check->count != p->count || check->warning[0])) {
    snprintf(error, 256, "converted listing: %.220s", check->warning[0] ? check->warning : "step count changed");
    ok = false;
  }
  free(p);
  free(check);
  free(catalog);
  return ok;
}

static bool hp41(np_listing_text *out, const char *path, const char *model, char error[256]) {
  FILE *file = fopen(path, "rb");
  if (!file) return false;
  uint8_t bytes[8192], check[8192];
  size_t size = fread(bytes, 1, sizeof bytes, file);
  bool ok = !ferror(file) && feof(file);
  fclose(file);
  char *rows = ok ? np_hp41_disassemble(bytes, size) : NULL;
  int total = 0;
  for (const char *p = rows; p && *p; p++) total += *p == '\n';
  ok = rows && total;
  char *save;
  int step = 0;
  for (char *row = ok ? strtok_r(rows, "\n", &save) : NULL; row && ok; row = strtok_r(NULL, "\n", &save)) {
    char *name = strchr(row, ' ');
    char *comment = name && !strncmp(name + 1, "BYTES ", 6) ? strstr(name, " ;") : NULL;
    if (comment) *comment = 0;
    ok = name && np_listing_step(out, model, 0, ++step, total, NULL, name + 1);
    if (!ok) snprintf(error, 256, "step %d: cannot write %.192s", step, name ? name + 1 : row);
  }
  free(rows);
  if (ok && (np_hp41_assemble(out->s, check, sizeof check, error, 256) != size ||
             memcmp(bytes, check, size))) {
    if (!*error) snprintf(error, 256, "converted HP-41 byte stream changed");
    ok = false;
  }
  return ok;
}

int main(int argc, char **argv) {
  if (argc != 3) {
    fprintf(stderr, "usage: %s MODEL LEGACY-KEYBOARD-LISTING-OR-HP41-RAW\n", argv[0]);
    return 2;
  }
  const char *model = argv[1], *path = argv[2];
  np_listing_text out = {0};
  char error[256] = "";
  bool ok = np_listing_header(&out, model) &&
            (!strncmp(model, "41", 2) ? hp41(&out, path, model, error) : keyboard(&out, path, model, error));
  if (ok)
    ok = fwrite(out.s, 1, out.used, stdout) == out.used;
  else
    fprintf(stderr, "%s: %s\n", path, *error ? error : "could not convert listing");
  free(out.s);
  return ok ? 0 : 1;
}
