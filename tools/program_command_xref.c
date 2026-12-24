/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "program_translate.h"
#include "program_listing.h"
#include "program_mnemonic_catalog.h"
#include "hp41_listing.h"
#include "hp65_card.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "program_commands_95c.inc"

static bool listing_reference_row(const char *model, const char *codes, const char *label,
                                  const char *bytes) {
  np_listing_text text = {0};
  bool ok = np_listing_step(&text, model, !strcmp(model, "95c") ? 'A' : 0,
                            1, 1, codes, label);
  if (ok) {
    const char *name = strchr(text.s, ' ') + 1;
    if (codes)
      name += np_listing_code_width(model) + 2;
    printf("%s\t%s\t%s\t%s", model, codes ? codes : bytes, label, name);
  } else
    fprintf(stderr, "Cannot write %s %s (%s)\n", model, codes ? codes : "", label);
  free(text.s);
  return ok;
}

static bool listing_reference(char (*models)[32], size_t count) {
  bool ok = true;
  puts("Model\tKey code or bytes\tCatalog name\tListing name");
  for (size_t i = 0; i < count; i++) {
    const char *model = models[i];
    if (!strcmp(model, "95c")) {
      for (size_t j = 0; j < sizeof hp95c_commands / sizeof *hp95c_commands; j++)
        ok = listing_reference_row(model, hp95c_commands[j].codes, hp95c_commands[j].name, NULL) && ok;
    } else if (!strcmp(model, "65")) {
      for (unsigned j = 0; j < NP_HP65_CODE_COUNT; j++) {
        const char *code = np_hp65_card_keycode(j);
        if (!code) continue;
        char first[4], second[4], name[72];
        const char *tokens[] = {first, second};
        int parts = sscanf(code, "%3s %3s", first, second);
        bool named = np_progmem_mnemonic(model, tokens, parts, name, sizeof name);
        ok = ((j == 0 || named) && listing_reference_row(model, code, j == 0 ? "NOP" : name, NULL)) && ok;
      }
    } else {
      for (size_t j = 0, n = np_progmem_mnemonic_catalog_count(model); j < n; j++) {
        np_progmem_step step;
        if (!np_progmem_mnemonic_catalog_step(model, j, &step)) {
          ok = false;
          continue;
        }
        char codes[32] = "";
        for (int k = 0; k < step.count; k++) {
          if (k) strcat(codes, " ");
          strcat(codes, step.code[k]);
        }
        if (step.user) strcat(codes, " u");
        ok = listing_reference_row(model, codes, step.mnemonic, NULL) && ok;
      }
    }
  }
  bool seen[65536] = {0};
  for (int i = 0; np_hp41_picker_name(i); i++) {
    const char *label = np_hp41_picker_name(i);
    uint8_t code[1024];
    int n = np_hp41_encode_row(label, code);
    if (n != 1 && n != 2) {
      fprintf(stderr, "Unexpected HP-41 fixed instruction length for %s\n", label);
      ok = false;
      continue;
    }
    unsigned encoding = n == 1 ? code[0] : (code[0] << 8) | code[1];
    if (seen[encoding])
      continue;
    seen[encoding] = true;
    char bytes[6], xrom[16];
    if (n == 1)
      snprintf(bytes, sizeof bytes, "%02X", code[0]);
    else
      snprintf(bytes, sizeof bytes, "%02X %02X", code[0], code[1]);
    if (n == 2 && code[0] >= 0xa0 && code[0] <= 0xa7) {
      snprintf(xrom, sizeof xrom, "XROM %02u,%02u",
               ((code[0] & 7) << 2) | (code[1] >> 6), code[1] & 63u);
      label = xrom;
    }
    ok = listing_reference_row("41", NULL, label, bytes) && ok;
  }
  return ok && !fflush(stdout) && !ferror(stdout);
}

typedef struct {
  char name[96], codes[96];
  size_t model, order;
  int count;
  np_prog_step steps[3];
} encoding;

typedef struct {
  encoding *rows;
  size_t used, capacity, model;
} catalog;

static bool add_encoding(const char *name, const np_prog_step *steps, int count, void *context) {
  catalog *source = context;
  if (source->used == source->capacity) {
    size_t size = source->capacity ? 2 * source->capacity : 1024;
    encoding *rows = realloc(source->rows, size * sizeof *rows);
    if (!rows) return false;
    source->rows = rows;
    source->capacity = size;
  }
  encoding *row = &source->rows[source->used];
  if (count < 1 || (size_t)count > sizeof row->steps / sizeof row->steps[0]) return false;
  row->count = count;
  memcpy(row->steps, steps, (size_t)count * sizeof *steps);
  int n = snprintf(row->name, sizeof row->name, "%s", name);
  if (n < 0 || (size_t)n >= sizeof row->name) return false;
  row->model = source->model;
  row->order = source->used;
  size_t at = 0;
  for (int step = 0; step < count; step++) {
    for (int k = 0; k < steps[step].count; k++) {
      const char *separator = k ? " " : step ? " | " : "";
      n = snprintf(row->codes + at, sizeof row->codes - at, "%s%s", separator, steps[step].code[k]);
      if (n < 0 || (size_t)n >= sizeof row->codes - at) return false;
      at += (size_t)n;
    }
    if (steps[step].user) {
      if (at + sizeof " u" > sizeof row->codes) return false;
      memcpy(row->codes + at, " u", sizeof " u");
      at += sizeof " u" - 1;
    }
  }
  source->used++;
  return true;
}

static int by_name_model_order(const void *a, const void *b) {
  const encoding *x = a, *y = b;
  int cmp = strcmp(x->name, y->name);
  if (cmp) return cmp;
  if (x->model != y->model) return x->model < y->model ? -1 : 1;
  return (x->order > y->order) - (x->order < y->order);
}

static bool same_steps(const np_program *program, const encoding *target) {
  if (program->count != target->count) return false;
  for (int i = 0; i < target->count; i++) {
    const np_prog_step *actual = &program->step[i], *expected = &target->steps[i];
    if (actual->count != expected->count || actual->user != expected->user) return false;
    for (int k = 0; k < expected->count; k++)
      if (strcmp(actual->code[k], expected->code[k])) return false;
  }
  return true;
}

static const char *expected_refusal(const char *from, const char *to, const char *name) {
  if (!strcmp(from, "95c") && (!strcmp(to, "19c") || !strcmp(to, "29c")) &&
      (!strcmp(name, "ISZ") || !strcmp(name, "DSZ")))
    return "counts register R0";
  if (strstr(name, "(I)") &&
      ((!strcmp(to, "95c") && strcmp(from, to)) ||
       (!strcmp(to, "11c") && (!strcmp(from, "15c") || !strcmp(from, "15c-192")))))
    return "indirectly";
  return NULL;
}

/* Translate each shared command between every pair of advertised models.
   The Program Library should emit the same steps as the matrix. */
/* stride 1 checks every command/model pair; a larger one every stride-th pair in catalog order, so a
   sample still reaches every model and most commands (the default test run uses 8). */
static bool verify_pairs(const catalog *source, char (*models)[32], size_t count, size_t stride) {
  const encoding **preferred = calloc(count, sizeof *preferred);
  np_program *listing = calloc(1, sizeof *listing);
  if (!preferred || !listing) {
    free(preferred);
    free(listing);
    return false;
  }
  size_t checked = 0, failed = 0, pair = 0, whole_program = 0, refused = 0;
  for (size_t i = 0; i < source->used;) {
    const char *name = source->rows[i].name;
    memset(preferred, 0, count * sizeof *preferred);
    while (i < source->used && !strcmp(source->rows[i].name, name)) {
      const encoding *row = &source->rows[i++];
      if (!preferred[row->model]) preferred[row->model] = row;
    }
    for (size_t from = 0; from < count; from++) {
      const encoding *src = preferred[from];
      if (!src) continue;
      for (size_t to = 0; to < count; to++) {
        const encoding *dst = preferred[to];
        if (!dst) continue;
        if (pair++ % stride) continue;
        /* These conversions depend on the complete HP-65 program.
           The ROM tests verify their control flow and calculator state. */
        if (!strcmp(models[from], "65") &&
            (!strcmp(models[to], "67") || !strcmp(models[to], "97"))) {
          whole_program++;
          continue;
        }
        snprintf(listing->model, sizeof listing->model, "%s", models[from]);
        listing->count = src->count;
        memcpy(listing->step, src->steps, (size_t)src->count * sizeof *listing->step);
        for (int step = 0; step < src->count; step++)
          listing->step[step].program = !strcmp(models[from], "95c") ? 'A' : 0;
        np_prog_report report;
        checked++;
        bool translated = np_program_translate(listing, models[to], &report);
        const char *reason = expected_refusal(models[from], models[to], name);
        if (reason) {
          if (!translated && strstr(report.message, reason)) {
            refused++;
            continue;
          }
        } else if (translated && same_steps(listing, dst)) {
          continue;
        }
        if (failed++ < 20)
          fprintf(stderr, "%s %s (%s) -> %s (%s): %s\n", models[from], name,
                  src->codes, models[to], dst->codes,
                  report.message[0] ? report.message : "stored steps differ");
      }
    }
  }
  printf("%zu command/model pairs checked, %zu mismatches, %zu expected refusals, "
         "%zu need a complete program\n", checked, failed, refused, whole_program);
  free(listing);
  free(preferred);
  return checked && !failed;
}

int main(int argc, char **argv) {
  bool verify = argc == 2 && !strcmp(argv[1], "--verify");
  bool verify_sample = argc == 2 && !strcmp(argv[1], "--verify-sample");
  bool listing = argc == 2 && !strcmp(argv[1], "--listing-reference");
  if (argc != 1 && !verify && !verify_sample && !listing) {
    fprintf(stderr, "Usage: %s [--verify | --verify-sample | --listing-reference]\n", argv[0]);
    return EXIT_FAILURE;
  }
  size_t count = np_program_list_models(NULL, 0);
  char (*models)[32] = malloc(count * sizeof *models);
  if (!models) return EXIT_FAILURE;
  np_program_list_models(models, count);
  if (listing) {
    bool ok = listing_reference(models, count);
    free(models);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
  }
  catalog source = {0};
  for (source.model = 0; source.model < count; source.model++) {
    if (!np_program_visit_commands(models[source.model], add_encoding, &source)) {
      fprintf(stderr, "Could not read the command catalog for %s\n", models[source.model]);
      free(source.rows);
      free(models);
      return EXIT_FAILURE;
    }
  }
  qsort(source.rows, source.used, sizeof *source.rows, by_name_model_order);
  if (verify || verify_sample) {
    bool ok = verify_pairs(&source, models, count, verify ? 1 : 8);
    free(source.rows);
    free(models);
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
  }
  fputs("Command", stdout);
  for (size_t model = 0; model < count; model++) printf("\t%s", models[model]);
  fputc('\n', stdout);
  for (size_t i = 0; i < source.used;) {
    const char *name = source.rows[i].name;
    fputs(name, stdout);
    for (size_t model = 0; model < count; model++) {
      const encoding *row = i < source.used ? &source.rows[i] : NULL;
      if (row && row->model == model && !strcmp(row->name, name)) {
        printf("\t%s", row->codes);
        do { i++; } while (i < source.used && source.rows[i].model == model &&
                          !strcmp(source.rows[i].name, name));
      } else fputs("\t—", stdout);
    }
    fputc('\n', stdout);
  }
  free(source.rows);
  free(models);
  return fflush(stdout) || ferror(stdout) ? EXIT_FAILURE : EXIT_SUCCESS;
}
