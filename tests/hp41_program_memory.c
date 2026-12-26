/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The HP-41 read-only Program Memory listing
 * (np_hp41_read_program). The listing text is checked line by line against
 * what the real ROM itself displays: the same SST walk tests/hp41_listing.c
 * performs (GTO "label", PRGM mode, SST), with the display's quote glyph
 * mapped back to the listing's quotes. Reading must not disturb the
 * calculator: the program counter, RAM and display are compared before and
 * after every listing read. */
#include "app.h"
#include "hp41_program.h"
#include "program_memory.h"
#include "program_editor.h"
#include "debug_view.h"
#include "hp41_listing.h"
#include "arch.h"
#include "platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>

static np_app *a;
static double rate;
static int failures;

static chip_t *cpu_of(np_app *a, arch_t arch) {
  for (chip_t *c = sim_get_next_chip(a->sim, NULL); c;
       c = sim_get_next_chip(a->sim, c)) {
    chip_type_t type = sim_get_chip_info(a->sim, c)->type;
    if (arch == ARCH_NUT && type == CHIP_NUT_CPU)
      return c;
  }
  return NULL;
}

static void fail(const char *what, const char *detail) {
  fprintf(stderr, "FAIL %s: %s\n", what, detail ? detail : "");
  failures++;
}

static void run(double s) { sim_advance(a->sim, (uint64_t)(s * rate)); }
static void key(int k) { sim_key(a->sim, k, true); sim_advance(a->sim, 1000); sim_key(a->sim, k, false); sim_advance(a->sim, 5000); }
static void shift_key(int k) { key(31); key(k); }
static void text(const char *s) {
  for (; *s; s++) {
    if (*s == '-' || *s == '*' || *s == '/' || *s == '+') key(31);
    np_key(a, *s, true); sim_advance(a->sim, 1000); np_key(a, *s, false); sim_advance(a->sim, 5000);
  }
}

static void boot(const char *kml) {
  a = np_open(kml);
  if (!a) { fail("open", kml); exit(3); }
  rate = calcdef_get_clock_frequency(sim_get_calcdef(a->sim)) /
         get_arch_info(calcdef_get_arch(sim_get_calcdef(a->sim)))->word_length;
  if (!np_set_speed(a, 1)) { fail("speed", ""); exit(3); }
  run(1); key(44); run(0.5);              /* ON; clear MEMORY LOST */
}

/* The display's quote glyph decodes as '?': "LBL?AA" is LBL "AA", "?MSG"
 * is "MSG". Payload = the characters after the marker. */
static void payload_of(const char *rendered, char *out, size_t size) {
  const char *q = strchr(rendered, '"');
  snprintf(out, size, "%s", q ? q + 1 : rendered);
  char *end = strchr(out, '"');
  if (end)
    *end = 0;                 /* the text between the quotes */
}

static int compare_listing(const np_hp41_listing *list, const char *label,
                           char shown[][24], int steps) {
  int bad = 0;
  for (int i = 0; i < steps && i < list->count; i++) {
    const char *want = shown[i], *got = list->step[i].display;
    char rom[24], mine[96];
    snprintf(rom, sizeof rom, "%s", want);
    rom[strcspn(rom, " ")] = 0;                     /* first display word */
    for (char *p = (char *)want; *p; p++)           /* trailing pad */
      ;
    /* alpha steps compare by payload; others by exact word/number text */
    const char *romq = strchr(want, '?');
    const char *mineq = strchr(got, '"');
    if (getenv("NP_PM_TRACE"))
      printf("cmp %02d want='%s' got='%s' romq=%p mineq=%p\n", i + 1, want, got,
             (void *)romq, (void *)mineq);
    if (romq && mineq) {
      payload_of(got, mine, sizeof mine);
      char rom_payload[24];
      snprintf(rom_payload, sizeof rom_payload, "%s", romq + 1);
      while (*rom_payload == '?')                /* the append marker decodes
                                                    as a further '?' */
        memmove(rom_payload, rom_payload + 1, strlen(rom_payload));
      for (char *p = rom_payload + strlen(rom_payload) - 1;
           p >= rom_payload && *p == ' '; p--)
        *p = 0;                          /* the display's trailing pad */
      const char *rp = rom_payload;
      char mine_trim[96];
      snprintf(mine_trim, sizeof mine_trim, "%s", mine);
      if (strcmp(rp, mine_trim)) {
        char detail[160];
        snprintf(detail, sizeof detail, "step %02d rom '%s' vs '%s'", i + 1, rp, mine_trim);
        fail(label, detail);
        bad++;
      }
    } else {
      char rom_trim[24], got_trim[96];
      snprintf(rom_trim, sizeof rom_trim, "%s", want);
      snprintf(got_trim, sizeof got_trim, "%s", got);
      for (char *p = rom_trim + strlen(rom_trim) - 1; p >= rom_trim && *p == ' '; p--) *p = 0;
      for (char *p = got_trim + strlen(got_trim) - 1; p >= got_trim && *p == ' '; p--) *p = 0;
      bool same = strlen(rom_trim) == strlen(got_trim);
      for (size_t c = 0; same && c < strlen(rom_trim); c++)
        same = rom_trim[c] == got_trim[c] ||
               (rom_trim[c] == '?' && got_trim[c] != ' ');   /* glyph wildcard */
      if (!same) {
        char detail[160];
        snprintf(detail, sizeof detail, "step %02d rom '%s' vs '%s'", i + 1, rom_trim, got_trim);
        fail(label, detail);
        bad++;
      }
    }
  }
  return bad;
}

/* One ROM walk on a pristine machine (as tests/hp41_listing.c): import RAW,
 * GTO "label", PRGM, SST through the steps, and compare the display with the
 * listing the core rendered on the main, long-lived calculator. */
static void rom_walk_check(const char *kml, const char *dir, const char *raw,
                           const char *label, const np_hp41_listing *list,
                           int skip_last) {
  np_app *main_app = a;
  char path[512];
  snprintf(path, sizeof path, "%s/%s", dir, raw);
  boot(kml);                                   /* fresh machine, fresh alpha */
  if (!np_hp41_import_raw(a, path)) { fail("rom walk import", raw); a = main_app; return; }
  static char shown[32][24];
  int steps = list->count - skip_last;
  shift_key(34); key(4); text(label); key(4); run(0.5);   /* GTO "label" */
  key(3); run(0.5);                                        /* PRGM mode */
  for (int i = 0; i < steps; i++) {
    if (i) {
      key(35);
      run(0.08);
    }
    snprintf(shown[i], 24, "%s", np_display_text(a));
    if (isdigit((unsigned char)shown[i][0]) && isdigit((unsigned char)shown[i][1]) &&
        shown[i][2] == ' ')
      memmove(shown[i], shown[i] + 3, strlen(shown[i] + 3) + 1);  /* "NN " */
    else if (strlen(shown[i]) >= 11 && strchr(shown[i], '?'))
      run(3.0);                                            /* alpha scroll */
  }
  np_close(a);
  a = main_app;
  compare_listing(list, label, shown, steps);
}

static uint64_t pc_now(void) {
  chip_t *cpu2 = cpu_of(a, calcdef_get_arch(sim_get_calcdef(a->sim)));
  int r = sim_find_register(a->sim, cpu2, (char *)"pc");
  uint64_t pc = 0;
  if (r >= 0)
    sim_read_register(a->sim, cpu2, r, 0, &pc);
  return pc;
}

/* The listing read must not move anything. */
static void check_state_preserved(const char *what) {
  char detail[256];
  uint64_t pc = pc_now();
  int pressed = a->pressed;
  uint64_t ram[4] = {0, 0, 0, 0};
  for (int r = 0; r < 4; r++)
    sim_read_ram(a->sim, r, &ram[r]);
  char display[32];
  snprintf(display, sizeof display, "%s", np_display_text(a));
  np_hp41_listing list;
  np_hp41_programs(a, NULL, 0);
  np_hp41_read_program(a, 0, &list);
  np_hp41_read_program(a, 1, &list);
  if (pressed != a->pressed)
    fail("state preserved", "catalog or listing released a held key");
  if (pc != pc_now()) {
    snprintf(detail, sizeof detail, "%s: pc %04llX -> %04llX", what,
             (unsigned long long)pc, (unsigned long long)pc_now());
    fail("state preserved", detail);
  }
  for (int r = 0; r < 4; r++) {
    uint64_t v = 0;
    sim_read_ram(a->sim, r, &v);
    if (v != ram[r]) {
      snprintf(detail, sizeof detail, "%s: RAM %d %016llX -> %016llX", what, r,
               (unsigned long long)ram[r], (unsigned long long)v);
      fail("state preserved", detail);
    }
  }
  if (strcmp(display, np_display_text(a))) {
    snprintf(detail, sizeof detail, "%s: display '%s' -> '%s'", what, display,
             np_display_text(a));
    fail("state preserved", detail);
  }
}

static void alpha(const char *name) {
  key(4);
  text(name);
  key(4);
  run(0.3);
}

static void execute(const char *name) {
  key(32);
  alpha(name);
  run(2);
}

static void named_label(const char *name) {
  shift_key(33);
  alpha(name);
}

/* The reference is entered entirely on the keyboard of a second 41CV. */
static void key_reference(void) {
  key(3);
  named_label("EDIT");
  shift_key(34);
  text("01");
  shift_key(33);
  text("02");
  text("2");
  key(61);
  execute("RTN");
  named_label("MIDDLE");
  shift_key(33);
  text("01");
  text("42");
  key(32);
  text("02");
  execute("RTN");
  shift_key(34);
  key(83);
  key(83);
  run(1);
  named_label("TAIL");
  shift_key(34);
  text("03");
  text("9");
  shift_key(33);
  text("03");
  text("8");
  key(3);
  run(0.5);
  execute("PACK");
}

/* Record settled displays while the firmware walks CAT 1. */
static void catalog_walk(char *entries, size_t cap) {
  char last[32] = "";
  int stable = 0;
  shift_key(41);
  sim_key(a->sim, 72, true);
  run(0.1);
  sim_key(a->sim, 72, false);
  for (int tick = 0; tick < 2000; tick++) {
    run(0.01);
    const char *display = np_display_text(a);
    if (strcmp(display, last)) {
      snprintf(last, sizeof last, "%s", display);
      stable = 0;
    }
    if (++stable != 14)
      continue;
    char line[32];
    snprintf(line, sizeof line, "%s", last);
    size_t n = strlen(line);
    while (n && line[n - 1] == ' ')
      line[--n] = 0;
    if (strstr(line, "LBL") || strstr(line, "END"))
      snprintf(entries + strlen(entries), cap - strlen(entries), "[%s]", line);
    if (strstr(line, ".END."))
      return;
  }
}

static bool import_text(size_t index, const char *listing) {
  char error[160] = "";
  if (np_progmem_import_catalog(a, index, listing, error, sizeof error))
    return true;
  fail("resident import", error);
  return false;
}

static bool edit_row(const char *action, int row, const char *instruction) {
  np_program_editor editor = {0};
  bool ok = np_editor_open(&editor, a, 0) && np_editor_edit(&editor, action, row, instruction) &&
            np_editor_history(&editor, false) && np_editor_history(&editor, true) &&
            np_editor_apply(&editor, NULL);
  if (!ok)
    fail(action, editor.message);
  np_editor_close(&editor);
  return ok;
}

typedef struct {
  unsigned short_link, long_op, long_link, operand;
} jumps;

/* The bytes come from the ROM's resident program, after XEQ. The opcodes in
   these two fixtures occur only at their respective instruction boundaries. */
static jumps read_jumps(size_t index) {
  uint8_t code[128];
  size_t n = np_hp41_program_bytes(a, index, code, sizeof code);
  jumps j = {0};
  for (size_t i = 0; i + 2 < n; i++) {
    if (code[i] == (index ? 0xb4 : 0xb2))
      j.short_link = code[i + 1];
    if ((code[i] & 0xf0) == 0xe0) {
      j.long_op = code[i];
      j.long_link = code[i + 1];
      j.operand = code[i + 2];
    }
  }
  return j;
}

static void resident_edits(const char *kml) {
  np_app *saved = a;
  boot(kml);
  key_reference();
  execute("EDIT");
  uint8_t keyed_code[256], edited_code[256];
  size_t keyed_bytes = np_hp41_program_bytes(a, 0, keyed_code, sizeof keyed_code);
  char reference[32], reference_cat[256] = "", edited_cat[256] = "";
  snprintf(reference, sizeof reference, "%s", np_display_text(a));
  char *listing = np_hp41_resident_text(a, 1);
  if (!listing || !strstr(listing, ".END.\n") || strstr(listing, "; END"))
    fail("keyed .END. mnemonic", listing);
  free(listing);
  catalog_walk(reference_cat, sizeof reference_cat);
  run(2);
  shift_key(34);
  alpha("EDIT"); /* GTO "EDIT", then SST to its GTO */
  key(3);
  key(35);
  alpha("TEMPORARY STEP");
  key(3);
  run(0.5);
  execute("PACK");
  jumps keyed_clear = read_jumps(0);
  np_close(a);
  boot(kml);
  if (!import_text(0, "LBL \"EDIT\"\nGTO 01\nLBL 02\n2\n+\nRTN\nLBL \"MIDDLE\"\n"
                      "LBL 01\n5\nXEQ 02\nRTN\nEND\nLBL \"TAIL\"\nGTO 03\n9\nLBL 03\n8\n.END."))
    goto done;
  execute("TAIL");
  jumps other = read_jumps(1);
  execute("EDIT");
  jumps compiled = read_jumps(0);
  if (atoi(np_display_text(a)) != 7 || !compiled.short_link ||
      (!compiled.long_link && compiled.long_op == 0xe0) || !other.short_link)
    fail("ROM did not compile the test branches", np_display_text(a));
  np_hp41_room before, grown, packed;
  np_hp41_room_for(a, 0, &before);
  if (!edit_row("insert", 2, "=\"TEMPORARY STEP\""))
    goto done;
  jumps cleared = read_jumps(0);
  if (cleared.short_link || cleared.long_op != 0xe0 || cleared.long_link ||
      cleared.operand != compiled.operand)
    fail("DCPL", "expected short link zero and long magnitude zero with original operand");
  if (keyed_clear.short_link != cleared.short_link || keyed_clear.long_op != cleared.long_op ||
      keyed_clear.long_link != cleared.long_link || keyed_clear.operand != cleared.operand)
    fail("decompiled bytes differ from keyboard insertion and ROM PACK", "GTO or XEQ");
  np_hp41_room_for(a, 0, &grown);
  if (!edit_row("delete", 2, "") || !edit_row("replace", 8, "=42"))
    goto done;
  np_hp41_room_for(a, 0, &packed);
  if (grown.room >= before.room || packed.room <= grown.room ||
      read_jumps(1).short_link != other.short_link)
    fail("pack", "space or unaffected compiled GTO changed unexpectedly");
  listing = np_hp41_resident_text(a, 0);
  if (!listing || !strstr(listing, "12 END\n") || strstr(listing, "; END"))
    fail("linked END mnemonic", listing);
  free(listing);
  execute("EDIT");
  char result[32];
  snprintf(result, sizeof result, "%s", np_display_text(a));
  if (strcmp(result, reference) || atoi(result) != 44)
    fail("execution differs from keyed ROM", result);
  size_t edited_bytes = np_hp41_program_bytes(a, 0, edited_code, sizeof edited_code);
  if (!keyed_bytes || keyed_bytes > sizeof keyed_code || edited_bytes != keyed_bytes ||
      memcmp(keyed_code, edited_code, keyed_bytes))
    fail("edited program bytes differ from the keyboard-entered program", result);
  else
    printf("Edited and keyboard-entered program match in all %zu bytes.\n", keyed_bytes);
  catalog_walk(edited_cat, sizeof edited_cat);
  if (strcmp(reference_cat, edited_cat) || !strstr(edited_cat, "EDIT") ||
      !strstr(edited_cat, "MIDDLE") || !strstr(edited_cat, "[END]") || !strstr(edited_cat, "TAIL") ||
      !strstr(edited_cat, ".END."))
    fail("CAT 1 differs from keyed ROM", edited_cat);
  printf("Resident edit: ROM keyed [%s], edited [%s]; CAT 1 keyed %s, edited %s\n", reference, result,
         reference_cat, edited_cat);
  printf("GTO 01 link %02X -> %02X; XEQ 02 %02X %02X %02X -> %02X %02X %02X; "
         "free bytes %d -> %d -> %d; neighboring GTO link %02X\n",
         compiled.short_link, cleared.short_link, compiled.long_op, compiled.long_link,
         compiled.operand, cleared.long_op, cleared.long_link, cleared.operand, before.room, grown.room,
         packed.room, other.short_link);
  /* The old literal END format remains valid. A nonstandard trailer is
     visible and survives editing, even as its global link moves. */
  run(2);
  if (!import_text(0, "LBL \"NEW\"\n1 E-3\nBYTES C2 02 0D ; END"))
    goto done;
  listing = np_hp41_resident_text(a, 0);
  if (!listing || !strstr(listing, "02 1 E-3\n03 END\n"))
    fail("legacy END", listing);
  free(listing);
  if (!import_text(0, "01 LBL \"NEW\"\n04 1 E-3\nBYTES C0 00 18 ; END"))
    goto done;
  listing = np_hp41_resident_text(a, 0);
  if (!listing || !strstr(listing, "18 ; END") || !strstr(listing, "02 1 E-3"))
    fail("nonstandard END", listing);
  free(listing);
  uint64_t snapshot[1024] = {0};
  for (int r = 0; r < 1024; r++)
    sim_read_ram(a->sim, r, &snapshot[r]);
  char oversized[4096] = "", error[160] = "";
  for (int i = 0; i < 600; i++)
    strcat(oversized, "RTN\n");
  if (np_progmem_import_catalog(a, 0, oversized, error, sizeof error) || !strstr(error, "register"))
    fail("oversized program", error);
  printf("Oversized edit refusal: %s\n", error);
  if (np_progmem_import_catalog(a, 0, ".END.", error, sizeof error) || !strstr(error, "follows"))
    fail("premature permanent END", error);
  for (int r = 0; r < 1024; r++) {
    uint64_t actual = 0;
    if (sim_read_ram(a->sim, r, &actual) && actual != snapshot[r])
      fail("atomic edit refusal", "RAM changed");
  }
  /* Empty assignment registers and released I/O buffers are reclaimed by
     ROM PKIOAS. Keep the live buffer intact, including a zero data byte. */
  uint64_t unused_key = 0xf0000000000000ULL, released_buffer = 0x00020000000000ULL;
  uint64_t live_buffer = 0x10020000000000ULL, payload = 0x12003400567800ULL;
  sim_write_ram(a->sim, 0xc0, &unused_key);
  sim_write_ram(a->sim, 0xc1, &released_buffer);
  sim_write_ram(a->sim, 0xc3, &live_buffer);
  sim_write_ram(a->sim, 0xc4, &payload);
  if (!import_text(1, "LBL \"TAIL\"\n8\n.END."))
    goto done;
  uint64_t head = 0, body = 0;
  sim_read_ram(a->sim, 0xc0, &head);
  sim_read_ram(a->sim, 0xc1, &body);
  if (head != live_buffer || body != payload)
    fail("buffer packing", "live buffer moved incorrectly");
  /* Assign and then transfer an actual USER key (column 2, row 1). */
  if (!import_text(0, "BYTES C0 00 F4 11 4E 45 57\n63\nEND"))
    goto done;
  key(2);
  key(12);
  run(1);
  if (atoi(np_display_text(a)) != 63)
    fail("USER key for NEW", np_display_text(a));
  if (!import_text(1, "BYTES C0 00 F5 11 54 41 49 4C\n84\n.END."))
    goto done;
  key(12);
  run(1);
  if (atoi(np_display_text(a)) != 84)
    fail("reassigned USER key for TAIL", np_display_text(a));
  listing = np_hp41_resident_text(a, 0);
  if (!listing || !strstr(listing, "LBL \"NEW\""))
    fail("previous assignment not cleared", listing);
  free(listing);
done:
  np_close(a);
  a = saved;
}

static void new_program(const char *kml) {
  np_app *saved = a;
  boot(kml);
  np_program_editor e = {0};
  np_program_info items[5];
  static const uint8_t prior[] = {0xc0, 0, 0xf4, 0, 'O', 'L', 'D', 0x13, 0xc0, 0, 0x0d};
  if (!np_hp41_import_raw_bytes(a, prior, sizeof prior) || !np_editor_open(&e, a, 0)) {
    fail("open New Program test", e.message);
    goto done;
  }
  char *original = np_hp41_resident_text(a, 0);
  if (np_editor_new_program(&e, "TOOLONG8") ||
      np_editor_new_program(&e, "☃") || np_editor_new_program(&e, "A") ||
      np_editor_new_program(&e, "a") || np_editor_new_program(&e, "BAD:LBL") ||
      np_editor_new_program(&e, "OLD"))
    fail("invalid or duplicate name accepted", e.message);
  if (!np_editor_edit(&e, "insert", 1, "=1") || np_editor_new_program(&e, "FRESH") ||
      !np_editor_history(&e, false))
    fail("new draft protects unapplied edits", e.message);
  if (!np_editor_new_program(&e, "FRESH") || strcmp(np_editor_new_name(&e), "FRESH") ||
      e.draft->count != 2 ||
      strcmp(e.draft->row[0].mnemonic, "LBL \"FRESH\"") ||
      strcmp(e.draft->row[1].mnemonic, "END") || !np_editor_history(&e, false) ||
      *np_editor_new_name(&e) || np_hp41_programs(a, items, 3) != 1 ||
      !np_editor_history(&e, true) || strcmp(np_editor_new_name(&e), "FRESH") ||
      !np_editor_edit(&e, "insert", 1, "=42") || !np_editor_apply(&e, NULL) ||
      *np_editor_new_name(&e)) {
    fail("draft, Undo, Redo and Apply", e.message);
    free(original);
    goto done;
  }
  char *after = np_hp41_resident_text(a, 0);
  if (!after || !original || strcmp(after, original) || e.index != 1 ||
      np_hp41_programs(a, items, 3) != 2 || strcmp(items[1].name, "FRESH"))
    fail("append after intact prior program", e.message);
  free(after);
  free(original);
  key(32); key(4); text("FRESH"); key(4); run(0.5);
  if (!strstr(np_display_text(a), "42."))
    fail("ROM runs new program by name", np_display_text(a));

  if (!np_editor_new_program(&e, "Σ") || !np_editor_apply(&e, NULL) ||
      np_hp41_programs(a, items, 3) != 3 || strcmp(items[2].name, "Σ"))
    fail("Alpha symbols in the catalog", e.message);

  if (!np_editor_new_program(&e, "") || strcmp(np_editor_new_name(&e), "(unnamed)") ||
      e.draft->count != 1 || strcmp(e.draft->row[0].mnemonic, "END") ||
      !np_editor_apply(&e, NULL) || e.index != 3 ||
      np_hp41_programs(a, items, 5) != 4 || strcmp(items[3].name, "(unnamed) #4") ||
      !np_editor_edit(&e, "insert", 0, "=73") || !np_editor_apply(&e, NULL))
    fail("create and edit an unnamed program", e.message);

  if (!np_editor_open(&e, a, 1) || !np_editor_edit(&e, "delete", 0, "") ||
      !np_editor_apply(&e, NULL) ||
      np_hp41_programs(a, items, 5) != 4 || strcmp(items[1].name, "(unnamed) #2") ||
      strcmp(items[3].name, "(unnamed) #4") || np_hp41_has_global_label(a, "FRESH"))
    fail("remove the global label from a resident program", e.message);

  /* The manual (vol. 1, pp. 98–100) selects an unnamed program by
     its END in CAT 1. Stop on the first entry, then SST to the
     second END. GTO .000 goes to that program's first line. */
  shift_key(41);
  sim_key(a->sim, 72, true);
  run(0.04);
  sim_key(a->sim, 72, false);
  key(84);
  key(35);
  key(35);
  if (!strstr(np_display_text(a), "END"))
    fail("CAT 1 reaches the unnamed program's END", np_display_text(a));
  shift_key(34);
  key(83);
  text("000");
  key(84);
  run(0.5);
  if (!strstr(np_display_text(a), "42."))
    fail("ROM runs the unnamed program selected by END", np_display_text(a));
  else
    printf("CAT 1 selected the second END and the ROM ran the unlabeled 42 program.\n");

  np_hp41_room room;
  static uint8_t filler[2304];
  if (np_hp41_room_for(a, 0, &room) && room.room >= 3 && (size_t)room.room <= sizeof filler) {
    memset(filler, 0x40, room.room);
    memcpy(filler + room.room - 3, "\xc0\x00\x0d", 3);
    if (!np_hp41_import_raw_bytes(a, filler, room.room) || np_editor_new_program(&e, "NOROOM"))
      fail("new program reports full memory", e.message);
  } else
    fail("size full-memory fixture", "");
done:
  np_editor_close(&e);
  np_close(a);
  a = saved;
}

static void delete_programs(const char *kml, const char *fixture) {
  np_app *saved = a;
  boot(kml);
  char error[160] = "";
  if (!np_hp41_import_raw(a, fixture) || np_hp41_programs(a, NULL, 0) != 2) {
    fail("delete fixture", fixture);
  } else {
    np_program_info survivor;
    if (!np_hp41_delete_program(a, 0, error, sizeof error) ||
        np_hp41_programs(a, &survivor, 1) != 1 || strcmp(survivor.name, "BB"))
      fail("delete first program", error);
    if (!np_hp41_delete_program(a, 0, error, sizeof error) ||
        np_hp41_programs(a, NULL, 0) || np_hp41_delete_program(a, 0, error, sizeof error))
      fail("delete last program", error);
    char *listing = np_hp41_resident_text(a, 0);
    if (!listing || strcmp(listing, "01 .END.\n"))
      fail("delete keeps the permanent END", listing ? listing : "(none)");
    free(listing);
  }
  np_close(a);
  a = saved;
}

static bool snapshot_ram(uint64_t ram[1024]) {
  bool any = false;
  for (int r = 0; r < 1024; r++) {
    ram[r] = 0;
    any |= sim_read_ram(a->sim, r, &ram[r]);
  }
  return any;
}

/* The step names of the editor and the listing a file export writes. */
static char *editor_views(size_t index) {
  np_program_editor e = {0};
  np_listing_text out = {0};
  char *file = np_editor_open(&e, a, (int)index) ? np_editor_export_file(&e) : NULL;
  for (int i = 0; file && i < e.draft->count; i++)
    np_listing_append(&out, "%d %s | %s\n", i + 1, e.draft->row[i].codes, e.draft->row[i].mnemonic);
  if (file) np_listing_append(&out, "%s", file);
  else fail("open the editor", e.message);
  free(file);
  np_editor_close(&e);
  return out.s;
}

static void debugger_name(unsigned line, const char *step, const char *name, const char *codes, void *ctx) {
  (void)line;
  (void)codes;
  np_listing_append(ctx, "%s %s\n", step, name);
}

/* The ROM compiles the distance of a numeric GTO or XEQ into its bytes on the
   first run. The step is still the same step in the window, in the export and
   in the debugger, also after the state is saved and opened; reading or applying
   an unchanged program leaves the compiled bytes alone. */
static void executed_jumps(const char *kml) {
  static const char gcd[] = "LBL \"GCD\"\nLBL 00\nX=0?\nGTO 01\nMOD\nLASTX\nX<>Y\nGTO 00\nLBL 01\n+\nEND";
  static const char every_form[] =
    "LBL \"JMP\"\nGTO 14\nLBL 05\nRTN\nLBL \"MID\"\nLBL 14\nXEQ 05\nXEQ 07\nGTO 20\nLBL 07\n1\nRTN\n"
    "LBL 20\nGTO A\nLBL b\nGTO 40\nLBL A\nXEQ 05\nGTO b\nLBL 40\n42\nEND";
  np_app *saved = a;
  boot(kml);
  char state[] = "hp41-executed-jumps.state", *before[2] = {0};
  np_program_editor waiting = {0};
  uint8_t code[256];
  if (!import_text(0, gcd)) goto done;
  char error[160];
  size_t n = np_hp41_assemble(every_form, code, sizeof code, error, sizeof error);
  if (!n || !np_hp41_append_program(a, code, n, true, error, sizeof error)) {
    fail("append the jump forms", error);
    goto done;
  }
  for (int i = 0; i < 2; i++) before[i] = editor_views(i);
  if (!np_editor_open(&waiting, a, 0)) fail("open before the run", waiting.message);
  text("91"); key(41); text("35");
  execute("GCD");
  if (atoi(np_display_text(a)) != 7) fail("GCD of 91 and 35", np_display_text(a));
  execute("JMP");
  if (atoi(np_display_text(a)) != 42) fail("every jump form runs", np_display_text(a));
  /* Every numeric branch did get a distance: otherwise this proves nothing. */
  for (int i = 0; i < 2; i++) {
    static np_hp41_listing list;
    int steps = np_hp41_read_program_with_bytes(a, i, &list, code, sizeof code), jumps = 0;
    for (int s = 0; s < steps; s++) {
      const uint8_t *op = code + list.step[s].offset;
      if (op[0] >= 0xb1 && op[0] <= 0xbf) { jumps++; if (!op[1]) fail("no distance", list.step[s].display); }
      if (op[0] >= 0xd0 && op[0] <= 0xef) { jumps++; if (!op[1] && !(op[0] & 15)) fail("no distance", list.step[s].display); }
    }
    if (jumps != (i ? 8 : 2)) fail("numeric branches", "unexpected count");
  }
  static uint64_t ram[1024], after[1024];
  snapshot_ram(ram);
  for (int pass = 0; pass < 2; pass++) {
    for (int i = 0; i < 2; i++) {
      char *now = editor_views(i);
      if (!now || !before[i] || strcmp(now, before[i])) fail(pass ? "after reopening the state" : "after the run", now);
      free(now);
      np_listing_text names = {0};
      np_debug_program_rows(a, i, debugger_name, &names);
      char *listing = np_hp41_resident_text(a, i);
      if (!listing || !names.s || strcmp(listing, names.s)) fail("Program Debugger and Program Memory", names.s);
      free(listing);
      free(names.s);
    }
    snapshot_ram(after);
    if (memcmp(ram, after, sizeof ram)) fail("reading changed calculator memory", "");
    if (!pass) {
      if (waiting.draft && !np_editor_apply(&waiting, NULL)) fail("apply an unchanged program after its run", waiting.message);
      snapshot_ram(after);
      if (memcmp(ram, after, sizeof ram)) fail("an unchanged Apply rewrote memory", "");
      if (!np_state_save(a, state) || !np_state_restore(a, state)) fail("save and restore", state);
    }
  }
  /* Comments kept by version 1.0 belong to the listing as it was written then,
     with the compiled steps as BYTES. */
  char *old = np_hp41_resident_text_exact(a, 0);
  if (!old || !strstr(old, "04 BYTES B2 ")) fail("listing of version 1.0", old);
  np_listing_note note = {.step = 4, .inline_text = "divisor found"};
  np_listing_notes notes = {.steps = &note};
  np_listing_notes_save(a, np_active_model(a), 0, old, &notes, 0, 1, 11, true, true);
  free(old);
  np_program_editor e = {0};
  const np_listing_note *kept = np_editor_open(&e, a, 0) ? np_listing_note_at(&e.draft->notes, 0, 4) : NULL;
  if (!kept || !kept->inline_text || strcmp(kept->inline_text, "divisor found"))
    fail("comments of version 1.0 on an executed program", "lost");
  np_editor_close(&e);
  /* The bytes the debugger shows can be typed in for the same step. */
  static const char *const typed[][3] = {
    {"B2 50", "GTO 01", "B2 00"}, {"D6 52 94", "GTO 20", "D0 00 14"}, {"E1 05 8F", "XEQ 15", "E0 00 0F"},
    {"B0 35", "BYTES B0 35", "B0 35"}};
  if (!np_editor_open(&e, a, 0)) fail("open to type bytes", e.message);
  for (int i = 0; e.draft && i < 4; i++)
    if (!np_editor_edit(&e, "replace", 3 + i, typed[i][0]) || strcmp(e.draft->row[3 + i].mnemonic, typed[i][1]) ||
        strcmp(e.draft->row[3 + i].codes, typed[i][2])) {
      char detail[400];
      snprintf(detail, sizeof detail, "%s: %s | %s | %s", typed[i][0], e.draft->row[3 + i].mnemonic,
               e.draft->row[3 + i].codes, e.message);
      fail("typed bytes of a compiled jump", detail);
    }
  np_editor_close(&e);
  /* An edit clears the distances of the program it changes, and the pointer
     stays on its step. */
  if (edit_row("insert", 10, "=RTN") && edit_row("delete", 10, "")) {
    text("91"); key(41); text("35");
    execute("GCD");
    if (atoi(np_display_text(a)) != 7) fail("GCD after an edit", np_display_text(a));
  }
done:
  np_editor_close(&waiting);
  free(before[0]);
  free(before[1]);
  remove(state);
  np_close(a);
  a = saved;
}

/* A listing with the spellings printed programs use goes in, comes out in one
 * spelling, and runs on the ROM; the step editor takes the same spellings. */
static void typed_programs(const char *kml) {
  np_app *saved = a;
  boot(kml);
  np_program_editor e = {0};
  if (!np_editor_open(&e, a, 0) ||
      !np_editor_import(&e, "01 LBL \"SYN\"\n02 \"HI\"\n03 \xe2\x94\x9c\"  @\"\n04 5\n05 STO 10\n06 10\n"
                            "07 ENTER^\n08 5\n09 X=NN?\n10 ST+10\n11 X\xe2\x89\xa0NN?\n12 ST+10\n"
                            "13 X=NN?\n14 ST+10\n15 FIX 0\n16 ARCL 10\n17 AVIEW\n18 END\n") ||
      !np_editor_apply(&e, NULL))
    fail("synthetic listing import", e.message);
  np_editor_close(&e);
  char *text = np_hp41_resident_text(a, 0);
  if (!text || !strstr(text, "|-\"  @\"") || !strstr(text, "X=NN?") || !strstr(text, "X#NN?") ||
      strstr(text, "BYTES"))
    fail("synthetic listing export", text ? text : "(none)");
  free(text);
  execute("SYN");
  /* 5 in register 10; equal, so 10; unequal, so 15; unequal again, so the last is skipped */
  if (!strstr(np_display_text(a), "HI  @15"))
    fail("synthetic listing run", np_display_text(a));
  if (edit_row("insert", 1, "\"HELLO\"") && edit_row("insert", 2, "|-\"MORE\"") &&
      edit_row("replace", 3, "X<NN?")) {
    text = np_hp41_resident_text(a, 0);
    if (!text || !strstr(text, "02 \"HELLO\"\n03 |-\"MORE\"\n04 X<NN?\n"))
      fail("typed steps", text ? text : "(none)");
    free(text);
  }
  np_close(a);
  a = saved;
}

int main(int argc, char **argv) {
  if (argc < 2) { fprintf(stderr, "usage: %s <41cv.kml> [fixtures dir] [41cx.kml] [41c.kml]\n", argv[0]); return 2; }
  const char *dir = argc > 2 ? argv[2] : "tests/fixtures/hp41pm";
  char path[512];
  boot(argv[1]);

  /* Empty memory: no programs, no listing. */
  np_program_info items[8];
  size_t count = np_hp41_programs(a, items, 8);
  if (count != 0) fail("empty memory", "programs exist after MEMORY LOST");
  np_hp41_listing list;
  if (np_hp41_read_program(a, 0, &list) != -1) fail("empty memory", "listed a program");

  /* Program Memory on an empty 41 shows the permanent .END. as its one step.
     MEMORY LOST writes it as C0 00 20, which is still .END. by name, not BYTES; and the
     listing converts back to steps, leaving memory empty. */
  char *resident = np_hp41_resident_text(a, 0);
  if (!resident || strcmp(resident, "01 .END.\n"))
    fail("empty memory .END.", resident ? resident : "(none)");
  free(resident);
  {
    np_program_editor editor = {0};
    bool opened = np_editor_open(&editor, a, 0);
    if (!opened || !editor.draft || editor.draft->count != 1 ||
        strcmp(editor.draft->row[0].mnemonic, ".END."))
      fail("empty memory step", opened && editor.draft && editor.draft->count
                                    ? editor.draft->row[0].mnemonic : editor.message);
    char *listing = opened ? np_editor_export_file(&editor) : NULL;
    if (!listing || !np_editor_import(&editor, listing) || !np_editor_apply(&editor, NULL))
      fail("empty memory Convert Text to Steps", editor.message);
    free(listing);
    np_editor_close(&editor);
    if (np_hp41_programs(a, items, 8) != 0)
      fail("empty memory", "a program appeared after converting the listing");
  }

  /* An unnamed program (no global label), exactly as the CATALOG shows. */
  snprintf(path, sizeof path, "%s/unnamed.raw", dir);
  if (!np_hp41_import_raw(a, path)) { fail("import", path); return 4; }
  count = np_hp41_programs(a, items, 8);
  if (count != 1 || strcmp(items[0].name, "(unnamed) #1"))
    fail("unnamed", items[0].name);
  if (np_hp41_read_program(a, 0, &list) != 3 || strcmp(list.step[0].display, "RCL 05") ||
      strcmp(list.step[1].display, "STO 06") || strcmp(list.step[2].display, "END"))
    fail("unnamed listing", list.count ? list.step[0].display : "none");
  {
    np_program_editor editor = {0};
    char *listing = np_editor_open(&editor, a, 0) ?
      np_editor_export_edited_text(&editor, "01 LBL \"A # B\"\n02 ST+ 07\n03 END\n") : NULL;
    if (!listing || !strstr(listing, "# model: 41cv\n01 LBL \"A # B\"\n02 STO + 07\n") ||
        !np_editor_import(&editor, listing) || !np_editor_edit(&editor, "replace", 1, "=ST+ 08"))
      fail("version-one HP-41 listing", listing ? listing : editor.message);
    free(listing);
    np_editor_close(&editor);
  }
  check_state_preserved("unnamed");
  np_key(a, '2', true);
  if (a->pressed == NP_NO_KEY) fail("held key", "test could not press 2");
  check_state_preserved("held key");
  np_key(a, '2', false);

  /* Two named programs: selectable, each listing from its own first step. */
  snprintf(path, sizeof path, "%s/two-programs.raw", dir);
  if (!np_hp41_import_raw(a, path)) { fail("import", path); return 4; }
  count = np_hp41_programs(a, items, 8);
  if (count != 3 || strcmp(items[1].name, "AA") || strcmp(items[2].name, "BB")) {
    char detail[128] = "";
    for (size_t i = 0; i < count && i < 8; i++)
      snprintf(detail + strlen(detail), sizeof detail - strlen(detail), "%s ", items[i].name);
    fail("two named programs", detail);
  }
  if (np_hp41_read_program(a, 1, &list) != 5) fail("AA steps", "");
  rom_walk_check(argv[1], dir, "two-programs.raw", "AA", &list, 0);
  check_state_preserved("AA");
  if (np_hp41_read_program(a, 2, &list) != 6) fail("BB steps", "");
  rom_walk_check(argv[1], dir, "two-programs.raw", "BB", &list, 0);
  check_state_preserved("BB");

  /* The instruction forms: negative numbers, appended text, stack and IND
   * operands, FIX digits, alpha and numeric jumps, X<>, extended LBL,
   * XROM (module-dependent on the ROM side, so checked for form only). */
  snprintf(path, sizeof path, "%s/forms.raw", dir);
  if (!np_hp41_import_raw(a, path)) { fail("import", path); return 4; }
  count = np_hp41_programs(a, items, 8);
  if (count != 4 || strcmp(items[3].name, "FM")) fail("forms program", "not listed");
  int n = np_hp41_read_program(a, 3, &list);
  static const char *const want[] = {
      "LBL \"FM\"", "-12", "\x01\"APP\"", "ST+ 07", "XEQ \"FM\"",
      "X<> 23", "LBL 15", NULL /* XROM: named or "XROM nn,nn" */, "ENTER^",
      "END",
  };
  if (n != 10) {
    char detail[64];
    snprintf(detail, sizeof detail, "%d steps", n);
    fail("forms steps", detail);
  }
  for (int i = 0; i < n && i < 10; i++) {
    if (i == 7) {                        /* XROM 29,01 */
      if (strncmp(list.step[i].display, "XROM ", 5) &&
          strcmp(list.step[i].display, "ACA"))
        fail("xrom step", list.step[i].display);
      continue;
    }
    if (strcmp(list.step[i].display, want[i])) {
      char detail[160];
      snprintf(detail, sizeof detail, "step %d '%s' vs '%s'", i + 1,
               list.step[i].display, want[i]);
      fail("forms listing", detail);
    }
  }
  /* The first seven steps against the ROM's own display; the XROM step's
   * text depends on the plugged modules, so the walk stops before it. */
  if (np_hp41_read_program(a, 3, &list) >= 7) {
    np_hp41_listing walk_list = list;
    walk_list.count = 7;
    rom_walk_check(argv[1], dir, "forms.raw", "FM", &walk_list, 0);
  }
  check_state_preserved("FM");

  /* RAW import relinks the second global label. The undocumented B0 form
   * is shown literally. */
  snprintf(path, sizeof path, "%s/bytes.raw", dir);
  if (!np_hp41_import_raw(a, path)) { fail("import", path); return 4; }
  count = np_hp41_programs(a, items, 8);
  if (count != 5 || strcmp(items[4].name, "BY")) fail("bytes program", "not listed");
  n = np_hp41_read_program(a, 4, &list);
  if (n != 5) fail("bytes steps", "wrong count");
  if (strcmp(list.step[0].display, "LBL \"BY\"") || strcmp(list.step[1].display, "RCL 05") ||
      strcmp(list.step[2].display, "LBL \"A\"") || /* the import normalized
                                                      the synthetic global */
      strncmp(list.step[3].display, "B0 35", 5) || strcmp(list.step[4].display, "END"))
    for (int i = 0; i < n && i < 5; i++)
      fail("bytes fallback", list.step[i].display);
  /* An executed branch with computed offsets: RUN the program (R/S follows
   * the relocated XEQ \"FM\" to its target and back), then the listing still
   * shows every step unchanged - the rendered form is the live, executed
   * one, not the imported file's. */
  {
    np_app *main_app = a;
    boot(argv[1]);
    snprintf(path, sizeof path, "%s/forms.raw", dir);
    if (!np_hp41_import_raw(a, path)) { fail("import", path); return 4; }
    shift_key(34); key(4); text("FM"); key(4); run(0.5);   /* GTO "FM" in RUN */
    char before[32];
    snprintf(before, sizeof before, "%s", np_display_text(a));
    key(32); key(4);                               /* XEQ ALPHA "FM" ALPHA,
                                                        as tests/hp41_program.c */
    text("FM");
    key(4); run(3.0);                              /* run to the END */
    const char *run_display = np_display_text(a);
    if (!strcmp(before, run_display))
      fail("executed branch", "the run did not execute");
    np_hp41_listing run_list;
    int rn = np_hp41_read_program(a, 0, &run_list);
    if (rn != 10 || strcmp(run_list.step[4].display, "XEQ \"FM\"") ||
        strcmp(run_list.step[9].display, "END"))
      fail("listing after execution", run_list.count ? run_list.step[4].display : "");
    if (strcmp(run_display, np_display_text(a)))
      fail("executed branch", "the listing read moved the display");
    np_close(a);
    a = main_app;
  }

  /* A structurally unusable RAW never reaches memory (probe/import guard);
   * the listing reader stays safe on whatever memory does hold. */
  snprintf(path, sizeof path, "%s/truncated.raw", dir);
  np_raw_info info;
  np_hp41_raw_probe(a, path, &info);
  if (info.kind != NP_RAW_INVALID) fail("truncated raw", "not INVALID");
  if (np_hp41_read_program(a, 99, &list) != -1) fail("no such program", "listed index 99");

  /* XROM 28 functions used by the HP-41 Structural Design programs. */
  static const uint8_t hpil[] = {
    0xa7, 0x01, 0xa7, 0x07, 0xa7, 0x08, 0xa7, 0x0e, 0xa7, 0x16, 0xc0, 0x00, 0x0d,
  };
  static const char *const expected_hpil[] = {"CREATE", "READP", "READR", "SEEKR", "WRTRX"};
  count = np_hp41_programs(a, NULL, 0);
  if (!np_hp41_import_raw_bytes(a, hpil, sizeof hpil) || np_hp41_read_program(a, count, &list) != 6)
    fail("HP-IL XROM listing", "import or read failed");
  else
    for (size_t i = 0; i < sizeof expected_hpil / sizeof expected_hpil[0]; i++)
      if (strcmp(expected_hpil[i], list.step[i].display))
        fail("HP-IL XROM name", list.step[i].display);

  snprintf(path, sizeof path, "%s/two-programs.raw", dir);
  delete_programs(argv[1], path);
  resident_edits(argv[1]);
  executed_jumps(argv[1]);
  for (int i = 3; i < argc; i++)
    executed_jumps(argv[i]);
  if (argc > 3)
    typed_programs(argv[3]);
  new_program(argc > 3 ? argv[3] : argv[1]);
  if (failures) {
    fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  puts("PASS hp41 program memory: listings match the ROM's own display; "
       "state preserved; unnamed, named, forms and rejects covered");
  return 0;
}
