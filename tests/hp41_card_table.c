/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "hp41_card.h"
#include "hp41_program.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *catalog_text(const char *display) {
  /* Represent the ROM glyphs that are shown by the ASCII viewer without
     treating alternate spellings as different instructions. */
  static const struct { const char *display, *text; } aliases[] = {
    {" E", "EEX"}, {"?", "SQRT"}, {"7RCL?", "7RCLΣ"},
    {"?+", "SIGMA+"}, {"?-", "SIGMA-"}, {"R?", "R^"},
    {"X?0?", "X#0?"}, {"X?Y?", "X#Y?"},
  };
  for (size_t i = 0; i < sizeof aliases / sizeof aliases[0]; i++)
    if (!strcmp(display, aliases[i].display)) return aliases[i].text;
  return display;
}

/* Key the real ROM's single-step display. The viewer also supplies the
   complete text of operands that extend past the twelve-character LCD. */
static bool rom_walk(np_app *target, int first, int last, char *trace, size_t size) {
  np_script_report report;
  if (np_script_run(target, "keys: #31 #34 . 0 0 0 #3\n", &report) != NP_PROG_OK)
    return false;
  size_t used = 0;
  for (int i = 0; i <= last; i++) {
    sim_key(target->sim, 35, true);
    sim_advance(target->sim, 1000);
    sim_key(target->sim, 35, false);
    sim_advance(target->sim, 2000);
    const char *display = np_display_text(target);
    if (!isdigit((unsigned char)display[0]) || atoi(display) != i + 1)
      return false;
    const char *command = strchr(display, ' ');
    if (!command) return false;
    while (*command == ' ') command++;
    size_t len = strlen(command);
    while (len && command[len - 1] == ' ') len--;
    if (i >= first && i < last) {
      int n = snprintf(trace + used, size - used, "%s%.*s", i > first ? "|" : "",
                       len ? (int)len : 8, len ? command : "<blank>");
      if (n < 0 || (size_t)n >= size - used) return false;
      used += (size_t)n;
    }
    if (i == last && (len != 3 || strncmp(command, "RTN", 3)))
      return false;
    if (strlen(display) >= 11 && display[10] != ' ')
      sim_advance(target->sim, 32000);  /* allow a long operand to finish scrolling */
  }
  return used > 0;
}

static bool measure(const char *target_path, const char *module_path, const char *source_path,
                    const char *model, const char *keys, char *actual, char *sst, size_t size) {
  np_app *source = np_open_for_keyboard(source_path);
  np_app *target = np_open_for_keyboard(target_path);
  np_prog_report report;
  np_program program;
  crc_card_side_t sides[2];
  char text[160];
  snprintf(text, sizeof text, "model: %s\n01 %s\n02 %s\n03 %s\n", model,
           !strcmp(model, "67") ? "35 72" : "16 51", keys,
           !strcmp(model, "67") ? "35 22" : "24");
  bool ok = false;
  if (!source || !target || !np_module_load(target, module_path)) {
    snprintf(actual, size, "could not open the ROMs");
  } else if (!np_program_parse(text, &program, actual, size)) {
    /* The parser provided the diagnostic. */
  } else if (np_magcard_stamp_program(source, &program, sides, &report) != 1 ||
             !np_hp41_card_prepare(target, true, &report) ||
             np_hp41_card_read_track(target, sides, &report) != NP_HP41_TRACK_DONE) {
    snprintf(actual, size, "%.*s", (int)size - 1, report.message);
  } else {
    np_hp41_listing *listing = calloc(1, sizeof *listing);
    int count = listing ? np_hp41_read_program(target, 0, listing) : -1;
    int first = -1, last = -1;
    for (int i = 0; i < count; i++) {
      const char *display = listing->step[i].display;
      if (first < 0 && !strcmp(display, "PSE")) first = i + 1;
      if (!strcmp(display, "RTN")) last = i;
    }
    if (first >= 0 && last >= first) {
      actual[0] = 0;
      size_t used = 0;
      for (int i = first; i < last; i++) {
        const char *display = catalog_text(listing->step[i].display);
        int n = snprintf(actual + used, size - used, "%s%s", i > first ? "|" : "", display);
        if (n < 0 || (size_t)n >= size - used) break;
        used += (size_t)n;
      }
      ok = rom_walk(target, first, last, sst, size);
    } else {
      snprintf(actual, size, "no ROM marker (%d program lines)", count);
    }
    free(listing);
  }
  if (target) np_close(target);
  if (source) np_close(source);
  return ok;
}

int main(int argc, char **argv) {
  bool sample = argc == 7 && !strcmp(argv[6], "--sample");
  bool remaining = argc == 7 && !strcmp(argv[6], "--remaining");
  if (argc != 6 && !sample && !remaining) return 2;
  FILE *fixture = fopen(argv[5], "r");
  if (!fixture) return 2;
  puts("page\tcommand\tmodel\tkeycodes\thandbook\tstored\tSST\tverdict");
  char line[256];
  int rows = 0, failures = 0, checked = 0;
  while (fgets(line, sizeof line, fixture)) {
    if (line[0] == '#') continue;
    char *fields[5] = {line};
    for (size_t i = 1; i < sizeof fields / sizeof fields[0]; i++) {
      fields[i] = strchr(fields[i - 1], '\t');
      if (!fields[i]) {
        fprintf(stderr, "Invalid fixture at row %d.\n", rows + 1);
        fclose(fixture);
        return 2;
      }
      *fields[i]++ = 0;
    }
    fields[4][strcspn(fields[4], "\r\n")] = 0;
    rows++;
    for (int model = 0; model < 2; model++) {
      /* Default alternates the two machines. Release uses the other one. */
      if (model == rows % 2 ? remaining : sample) continue;
      checked++;
      char actual[128], sst[128] = "";
      const char *source = model ? "97" : "67";
      bool ok = measure(argv[1], argv[2], argv[3 + model], source, fields[2 + model],
                        actual, sst, sizeof actual) && !strcmp(actual, fields[4]);
      printf("%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n", fields[0], fields[1], source, fields[2 + model],
             fields[4], actual, sst, ok ? "PASS" : "FAIL");
      if (!ok) failures++;
    }
  }
  fclose(fixture);
  fprintf(stderr, "%d handbook rows, %d of %d model results match\n",
          rows, checked - failures, checked);
  return rows == 250 && !failures ? 0 : 1;
}
