/* SPDX-License-Identifier: GPL-3.0-only */
/*
 * HP-65 virtual magnetic-card read/write, implemented entirely through
 * the public simulator register interface (no core edits). Program-memory
 * controller semantics mirror the reference implementation verified by
 * differential tracing: slot 0 holds the end marker (63); main (61)
 * and optional subroutine (57) pointer markers move among 100 program
 * words, giving 102 or 103 occupied slots.
 *
 * The keycode <-> six-bit program code table below is the published
 * HP-65 program-code chart (Pierre Fleur's HP-Classic reverse
 * engineering, republished by Greg Sydney-Smith with the PROG card
 * interchange format). Entries marked NULL are controller-internal
 * markers that never appear as program steps; display-only duplicates
 * are excluded from the reverse map so real keys win.
 */
#include "hp65_card.h"
#include "card_slot.h"
#include "atomic_file.h"
#include "program_translate.h"
#include "sha-256.h"
#include <libxml/parser.h>

/* hp65_card.h -> app.h -> core.h provides util.h, chip.h and proc.h
   (the upstream headers have no include guards); do not include them
   again directly. */
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  char sha256[65];
  np_hp65_card_verdict verdict;
  const char *reason;
  bool last_digits;
} hp65_audit_verdict;

static const hp65_audit_verdict hp65_audit_verdicts[] = {
#include "hp65_card_verdicts.inc"
};

static int compare_verdict_hash(const void *key, const void *entry) {
  const hp65_audit_verdict *verdict = entry;
  return strcmp(key, verdict->sha256);
}

static const hp65_audit_verdict *hp65_bundled_verdict(const char *text, size_t length) {
  uint8_t digest[SIZE_OF_SHA_256_HASH];
  char hex[2 * SIZE_OF_SHA_256_HASH + 1];
  calc_sha_256(digest, text, length);
  for (size_t i = 0; i < sizeof digest; i++)
    snprintf(hex + 2 * i, 3, "%02x", digest[i]);
  return bsearch(hex, hp65_audit_verdicts,
      sizeof hp65_audit_verdicts / sizeof hp65_audit_verdicts[0],
      sizeof hp65_audit_verdicts[0], compare_verdict_hash);
}

static const char *hp65_card_reason(const char *reason) {
  if (strstr(reason, "register 9"))
    return "Uses register 9 in a way that can't be translated.";
  if (strstr(reason, "free label") || strstr(reason, "overlapping label"))
    return "Not enough free labels to translate.";
  if (strstr(reason, "does not provide") || strstr(reason, "lacks a command"))
    return "Uses a function the HP-67 and HP-97 don't have.";
  if (strstr(reason, "224") || strstr(reason, "too long"))
    return "The translated program won't fit in memory.";
  if (strstr(reason, "Published"))
    return "Can give a different answer from the HP-65.";
  if (strstr(reason, "Lockstep"))
    return "A program step behaves differently on the HP-67 and HP-97.";
  if (strstr(reason, "calls a subroutine label"))
    return "Calls a subroutine label the card doesn't define.";
  if (strstr(reason, "number entry"))
    return "Number entry after a stop works differently on the HP-67 and HP-97.";
  return *reason ? reason : "This card uses program steps that can't be translated.";
}

np_hp65_card_verdict np_hp65_card_preflight(const char *text, size_t length,
                                           bool bundled, const char *target, unsigned entry_keys,
                                           np_program *program, np_prog_report *report) {
  if (!report) return NP_HP65_CARD_INCOMPATIBLE;
  *report = (np_prog_report){.status = NP_PROG_UNSUPPORTED, .first_bad_step = -1};
  const char *reason = NULL;
  if (!target || (strcmp(target, "67") && strcmp(target, "97")))
    reason = "Select an HP-67 or HP-97 to translate this card.";
  else if (!text || !program || memchr(text, 0, length) || text[length])
    reason = "The card does not contain a readable HP-65 program.";
  const hp65_audit_verdict *verdict = NULL;
  if (!reason && bundled) {
    verdict = hp65_bundled_verdict(text, length);
    if (!verdict) reason = "This bundled card does not match a checked copy.";
    else if (verdict->verdict == NP_HP65_CARD_INCOMPATIBLE) reason = hp65_card_reason(verdict->reason);
  }
  if (reason) {
    snprintf(report->message, sizeof report->message, "%s", reason);
    return NP_HP65_CARD_INCOMPATIBLE;
  }
  np_program translated;
  if (!np_hp65_card_program(text, &translated)) {
    report->status = NP_PROG_BAD_CODE;
    snprintf(report->message, sizeof report->message, "The card does not contain a readable HP-65 program.");
    return NP_HP65_CARD_INCOMPATIBLE;
  }
  if (!np_program_translate_hp65(&translated, target, report, NULL, entry_keys)) {
    const char *plain = hp65_card_reason(report->message);
    if (plain != report->message) snprintf(report->message, sizeof report->message, "%s", plain);
    return NP_HP65_CARD_INCOMPATIBLE;
  }
  *program = translated;
  bool verified = verdict && verdict->verdict == NP_HP65_CARD_VERIFIED;
  const char *notice = verified ? "" : bundled
      ? "This card has not been fully checked on the emulated calculators."
      : "This card has not been checked on the emulated calculators.";
  char translation_note[sizeof report->message];
  snprintf(translation_note, sizeof translation_note, "%s", report->message);
  report->message[0] = 0;
  const char *parts[] = {notice, verdict ? verdict->reason : NULL, translation_note};
  size_t used = 0;
  for (size_t i = 0; i < sizeof parts / sizeof parts[0]; i++) {
    if (!parts[i] || !*parts[i] || used >= sizeof report->message - 1) continue;
    snprintf(report->message + used, sizeof report->message - used,
             "%s%s", used ? "\n" : "", parts[i]);
    used = strlen(report->message);
  }
  return verified ? NP_HP65_CARD_VERIFIED : NP_HP65_CARD_UNVERIFIED;
}

#define HP65_CODE_END_MARKER 63
#define HP65_CODE_MAIN_POINTER 61
#define HP65_CODE_SUB_POINTER 57
#define HP65_FLAG_DONE 5
#define HP65_PROTECT_TAG "PROTECT\n"

static const char *const code_to_keycode[NP_HP65_CODE_COUNT] = {
    "35 01", /*  0 NOP */
    "33 04", /*  1 STO 4 */
    "03",    /*  2 digit 3 */
    "02",    /*  3 digit 2 */
    "01",    /*  4 digit 1 */
    "33 06", /*  5 STO 6 */
    "71",    /*  6 multiply */
    "35 21", /*  7 g DSP: x!=y */
    "35",    /*  8 g */
    "35 09", /*  9 g 9: R^ */
    "34",    /* 10 RCL */
    "33",    /* 11 STO */
    "32",    /* 12 f-1 */
    "35 08", /* 13 g 8: Rv */
    "31",    /* 14 f */
    "34 08", /* 15 RCL 8 */
    "34 07", /* 16 RCL 7 */
    "35 07", /* 17 g 7: x<->y */
    "06",    /* 18 digit 6 */
    "05",    /* 19 digit 5 */
    "04",    /* 20 digit 4 */
    "34 06", /* 21 RCL 6 */
    "61",    /* 22 plus */
    "34 04", /* 23 RCL 4 */
    "15",    /* 24 E */
    "35 23", /* 25 g LBL: x=y */
    "14",    /* 26 D */
    "13",    /* 27 C */
    "12",    /* 28 B */
    "34 05", /* 29 RCL 5 */
    "11",    /* 30 A */
    "34 03", /* 31 RCL 3 */
    "34 02", /* 32 RCL 2 */
    "34 01", /* 33 RCL 1 */
    "84",    /* 34 R/S */
    "83",    /* 35 decimal point */
    "00",    /* 36 digit 0 */
    "33 07", /* 37 STO 7 */
    "81",    /* 38 divide */
    "32",    /* 39 unused, displays as f-1 */
    "02",    /* 40 unused, displays as 2 */
    "35 24", /* 41 g RTN: x>y */
    "24",    /* 42 RTN */
    "23",    /* 43 LBL */
    "22",    /* 44 GTO */
    "33 05", /* 45 STO 5 */
    "21",    /* 46 DSP */
    "33 03", /* 47 STO 3 */
    "33 02", /* 48 STO 2 */
    "33 01", /* 49 STO 1 */
    "09",    /* 50 digit 9 */
    "08",    /* 51 digit 8 */
    "07",    /* 52 digit 7 */
    "33 08", /* 53 STO 8 */
    "51",    /* 54 minus */
    "35 22", /* 55 g GTO: x<=y */
    "44",    /* 56 CLx */
    NULL,    /* 57 subroutine pointer marker */
    "43",    /* 58 EEX */
    "42",    /* 59 CHS */
    "35 00", /* 60 LSTx */
    NULL,    /* 61 main pointer marker */
    "41",    /* 62 ENTER */
    NULL,    /* 63 end marker */
};

const char *np_hp65_card_keycode(unsigned code) {
  if (code >= NP_HP65_CODE_COUNT || code == 39 || code == 40) return NULL;
  return code_to_keycode[code];
}

static chip_t *hp65_cpu(np_app *a) {
  for (chip_t *c = sim_get_next_chip(a->sim, NULL); c;
       c = sim_get_next_chip(a->sim, c)) {
    chip_type_t t = sim_get_chip_info(a->sim, c)->type;
    if (t == CHIP_CLASSIC_CTC || t == CHIP_CLASSIC_ARC)
      return c;
  }
  return NULL;
}

static bool read_reg(sim_t *sim, chip_t *cpu, const char *name, int index,
                     uint64_t *val) {
  int r = sim_find_register(sim, cpu, (char *)name);
  return r >= 0 && sim_read_register(sim, cpu, r, index, val);
}

static bool write_reg(sim_t *sim, chip_t *cpu, const char *name, int index,
                      uint64_t val) {
  int r = sim_find_register(sim, cpu, (char *)name);
  return r >= 0 && sim_write_register(sim, cpu, r, index, &val);
}

static int keycode_to_code(const char *text) {
  /* Normalize whitespace between the tokens of merged codes. */
  char norm[16];
  unsigned n = 0;
  for (const char *p = text; *p && n + 1 < sizeof norm; p++) {
    if (isspace((unsigned char)*p)) {
      if (n && norm[n - 1] != ' ')
        norm[n++] = ' ';
    } else
      norm[n++] = *p;
  }
  while (n && norm[n - 1] == ' ')
    n--;
  norm[n] = 0;
  for (unsigned code = 0; code < NP_HP65_CODE_COUNT; code++) {
    const char *keycode = np_hp65_card_keycode(code);
    if (keycode && !strcmp(keycode, norm)) return (int)code;
  }
  return -1;
}

/* Strip an optional "NN:" line-number prefix; returns the step text. */
static const char *skip_line_number(const char *line) {
  const char *p = line;
  while (isdigit((unsigned char)*p))
    p++;
  if (p > line && *p == ':')
    while (isspace((unsigned char)*++p))
      ;
  else
    p = line;
  while (isspace((unsigned char)*p))
    p++;
  return p;
}

/* Bounded text input; reject embedded NULs rather than silently treating
   a truncated prefix as a valid card. */
static bool parse_card_text(const char *text, int codes[NP_HP65_PROGRAM_STEPS], unsigned *count_out, bool editor) {
  if (strlen(text) > 65536)
    return false;
  unsigned count = 0, total = 0;
  bool first = true;
  if (!strncmp(text, "\xef\xbb\xbf", 3)) text += 3; /* Notepad's byte order mark */
  while (*text) {
    char line[256];
    size_t length = strcspn(text, "\n");
    bool complete = !editor && !first && total == count;
    if (length >= sizeof line - 1) {
      if (complete) break; /* text after the last step */
      return false;
    }
    memcpy(line, text, length);
    line[length] = 0;
    text += length;
    if (*text)
      text++;
    const char *p = skip_line_number(line);
    if (!*p)
      continue;
    if (first) {
      first = false;
      if (!strncmp(p, "PROG", 4) && isspace((unsigned char)p[4])) {
        p += 4;
        while (isspace((unsigned char)*p)) p++;
        if (!isdigit((unsigned char)*p))
          return false;
        if (editor) {
          p += strspn(p, "0123456789");
        } else {
          errno = 0;
          char *end;
          unsigned long n = strtoul(p, &end, 10);
          if (errno || n > NP_HP65_PROGRAM_STEPS)
            return false;
          count = (unsigned)n;
          p = end;
        }
        while (isspace((unsigned char)*p)) p++;
        if (*p)
          return false;
        continue;
      }
      if (!editor)
        return false;
    }
    if (editor || total == count) {
      if ((strncmp(p, "CARD", 4) == 0 && (!p[4] || isspace((unsigned char)p[4]))) ||
          (strncmp(p, "HELP", 4) == 0 && (!p[4] || isspace((unsigned char)p[4]))) ||
          (strncmp(p, "DATA", 4) == 0 && (!p[4] || isspace((unsigned char)p[4]))))
        break;
    }
    /* Text after the last step is not the reader's; a further step is, and
       means that the number in the first line is wrong. */
    if (complete) {
      if (p[strspn(p, "0123456789 \t\r")]) break;
      return false;
    }
    if (total == NP_HP65_PROGRAM_STEPS)
      return false;
    /* Normalize and compare the entire line, never an accepted prefix. */
    if (strlen(p) >= 16)
      return false;
    int code = keycode_to_code(p);
    if (code < 0)
      return false;
    codes[total++] = code;
  }
  if (!editor && (first || total != count))
    return false;
  *count_out = total;
  return true;
}

int np_hp65_listing_codes(const char *text, int codes[NP_HP65_PROGRAM_STEPS]) {
  unsigned count;
  return parse_card_text(text, codes, &count, false) ? (int)count : -1;
}

bool np_hp65_card_program(const char *text, np_program *program) {
  if (!text || !program) return false;
  int words[NP_HP65_PROGRAM_STEPS];
  int count = np_hp65_listing_codes(text, words);
  if (count < 0) return false;
  memset(program, 0, sizeof *program);
  strcpy(program->model, "65");
  program->count = count;
  for (int i = 0; i < count; i++) {
    np_prog_step *step = &program->step[i];
    step->line = step->number = i + 1;
    step->count = sscanf(np_hp65_card_keycode(words[i]), "%3s %3s", step->code[0], step->code[1]);
  }
  return true;
}

int np_hp65_editor_codes(const char *text, int codes[NP_HP65_PROGRAM_STEPS]) {
  unsigned count;
  return parse_card_text(text, codes, &count, true) ? (int)count : -1;
}

bool np_hp65_snapshot_valid(const char *text) {
  unsigned count;
  int codes[NP_HP65_PROGRAM_STEPS];
  if (!strncmp(text, HP65_PROTECT_TAG, strlen(HP65_PROTECT_TAG))) text += strlen(HP65_PROTECT_TAG);
  return parse_card_text(text, codes, &count, false);
}

static bool parse_card(const char *path, int codes[NP_HP65_PROGRAM_STEPS], unsigned *count_out) {
  FILE *f = fopen(path, "rb");
  if (!f)
    return false;
  char *text = malloc(65537);
  bool ok = false;
  if (text) {
    size_t length = fread(text, 1, 65537, f);
    if (!ferror(f) && length <= 65536 && !memchr(text, 0, length)) {
      text[length] = 0;
      ok = parse_card_text(text, codes, count_out, false);
    }
    free(text);
  }
  return fclose(f) == 0 && ok;
}
/* Apply a parsed card to program memory (validated steps only). */
static bool apply_program(np_app *a, const int *codes, unsigned count) {
  chip_t *cpu = hp65_cpu(a);
  sim_t *sim = a->sim;
  if (!cpu || sim_find_register(sim, cpu, (char *)"hp65_program") < 0)
    return false;
  /* Load: end marker at slot 0, main pointer at slot 1, steps at
     slots 2.., unused steps zeroed, plain 102-slot layout. */
  if (!write_reg(sim, cpu, "hp65_program", 0, HP65_CODE_END_MARKER) ||
      !write_reg(sim, cpu, "hp65_program", 1, HP65_CODE_MAIN_POINTER))
    return false;
  for (unsigned i = 0; i < NP_HP65_PROGRAM_STEPS; i++) {
    uint64_t value = i < count ? (uint64_t)codes[i] : 0;
    if (!write_reg(sim, cpu, "hp65_program", 2 + (int)i, value))
      return false;
  }
  if (!write_reg(sim, cpu, "hp65_length", 0, 102))
    return false;
  uint64_t end = count == NP_HP65_PROGRAM_STEPS ? 1 : 0;
  if (!write_reg(sim, cpu, "hp65_end", 0, end) ||
      !write_reg(sim, cpu, "hp65_busy", 0, 0) ||
      !write_reg(sim, cpu, "hp65_buffer", 0, HP65_CODE_END_MARKER))
    return false;
  /* Raise the completion flag the firmware polls (reference: busy
     countdown sets flags[5]). */
  uint64_t flags = 0;
  read_reg(sim, cpu, "hp65_flags", 0, &flags);
  flags |= 1u << HP65_FLAG_DONE;
  return write_reg(sim, cpu, "hp65_flags", 0, flags);
}

bool np_hp65_card_read(np_app *a, const char *path) {
  if (!a || !a->sim || !path)
    return false;
  int codes[NP_HP65_PROGRAM_STEPS];
  unsigned count = 0;
  if (!parse_card(path, codes, &count))
    return false;
  return apply_program(a, codes, count);
}
/* Snapshot only the stored program words. The two pointers can be anywhere
   in the controller's slot array, including during a subroutine call. */
static bool read_program_codes(np_app *a, uint8_t code[NP_HP65_PROGRAM_STEPS]) {
  if (!a || !a->sim)
    return false;
  chip_t *cpu = hp65_cpu(a);
  sim_t *sim = a->sim;
  if (!cpu || sim_find_register(sim, cpu, (char *)"hp65_program") < 0)
    return false;
  uint64_t length;
  if (!read_reg(sim, cpu, "hp65_length", 0, &length) ||
      (length != 102 && length != 103))
    return false;
  uint64_t end_marker;
  if (!read_reg(sim, cpu, "hp65_program", 0, &end_marker) || end_marker != 63)
    return false;
  unsigned main_markers = 0, sub_markers = 0;
  /* The pointer markers (61, 57) move through the slot array as the
     controller runs; the end marker (63) anchors slot 0. Steps are every
     non-marker slot after slot 0, in slot order. */
  unsigned count = 0;
  for (unsigned slot = 1; slot < (unsigned)length;
       slot++) {
    uint64_t value = 0;
    if (!read_reg(sim, cpu, "hp65_program", (int)slot, &value))
      return false;
    if (value == HP65_CODE_MAIN_POINTER) { main_markers++; continue; }
    if (value == HP65_CODE_SUB_POINTER) { sub_markers++; continue; }
    if (value > 63 || !code_to_keycode[value])
      return false; /* unexpected marker inside the steps */
    if (count >= NP_HP65_PROGRAM_STEPS) return false;
    code[count++] = (uint8_t)value;
  }
  return count == NP_HP65_PROGRAM_STEPS && main_markers == 1 &&
         sub_markers == length - 102;
}

bool np_hp65_blank_erases(np_app *a, const char *path) {
  uint8_t position, current[NP_HP65_PROGRAM_STEPS];
  if (sim_get_switch(a->sim, 1, &position) && position == 1) return false;
  if (path) {
    int codes[NP_HP65_PROGRAM_STEPS];
    unsigned count;
    np_card_slot slot = {.side = 1};
    if (!parse_card(path, codes, &count)) return false;
    for (unsigned i = 0; i < count; i++)
      if (codes[i]) return false;  /* code zero is NOP, not the digit 0 */
    if (!np_hp65_card_lettering(path, &slot)) return false;
  }
  /* The ROM installs A through E at power-on (ncd/65/65.asm, lbl_a
     through resetp). Include the unused steps in both comparisons. */
  static const uint8_t startup[NP_HP65_PROGRAM_STEPS] = {
      43,30,8,20,42, 43,28,14,50,42, 43,27,8,19,42, 43,26,13,42, 43,24,17,42};
  static const uint8_t empty[NP_HP65_PROGRAM_STEPS] = {0};
  return !read_program_codes(a, current) ||
         (memcmp(current, empty, sizeof current) && memcmp(current, startup, sizeof current));
}

int np_hp65_load_program(np_app *a, const np_program *p, np_prog_report *r) {
  memset(r, 0, sizeof *r);
  r->first_bad_step = -1;
  r->status = NP_PROG_BAD_CODE;
  if (!a || !a->sim || !a->kml || !p || strcmp(a->kml->model, "65") || strcmp(p->model, "65") ||
      p->count <= 0 || p->count > NP_HP65_PROGRAM_STEPS) {
    snprintf(r->message, sizeof r->message, "The listing does not fit the HP-65's 100 program steps.");
    return r->status;
  }
  uint8_t position = 0;
  if (!sim_get_switch(a->sim, 1, &position) || position != 0) {
    r->status = NP_PROG_MODE;
    snprintf(r->message, sizeof r->message, "Switch the HP-65 to RUN to replace its program.");
    return r->status;
  }
  int codes[NP_HP65_PROGRAM_STEPS];
  for (int i = 0; i < p->count; i++) {
    const np_prog_step *step = &p->step[i];
    char text[16] = "";
    if (step->count == 1)
      snprintf(text, sizeof text, "%s", step->code[0]);
    else if (step->count == 2)
      snprintf(text, sizeof text, "%s %s", step->code[0], step->code[1]);
    codes[i] = keycode_to_code(text);
    if (step->user || codes[i] < 0) {
      r->first_bad_step = i;
      snprintf(r->message, sizeof r->message, "Invalid HP-65 stored code at step %d.", i + 1);
      return r->status;
    }
  }
  np_release(a);
  uint8_t readback[NP_HP65_PROGRAM_STEPS];
  if (!apply_program(a, codes, (unsigned)p->count)) {
    snprintf(r->message, sizeof r->message, "The HP-65 program could not be loaded.");
    return r->status;
  }
  a->dirty = true;
  r->steps_loaded = p->count;
  if (!read_program_codes(a, readback)) {
    snprintf(r->message, sizeof r->message, "The HP-65 program could not be loaded and read back.");
    return r->status;
  }
  size_t used = 0;
  for (int i = 0; i < p->count; i++) {
    used += (size_t)snprintf(r->readback + used, sizeof r->readback - used,
                            "%03d  %s\n", i + 1, code_to_keycode[readback[i]]);
    if (readback[i] != codes[i]) {
      r->status = NP_PROG_MISMATCH;
      r->first_bad_step = i;
      snprintf(r->message, sizeof r->message, "The program read back from the HP-65 differs at step %d.", i + 1);
      return r->status;
    }
    r->steps_verified++;
  }
  r->status = NP_PROG_OK;
  return r->status;
}

char *np_hp65_program_view(np_app *a) {
  uint8_t code[NP_HP65_PROGRAM_STEPS];
  if (!read_program_codes(a, code))
    return NULL;
  /* Step ordinals, then key codes as SST displays them. A cleared word is a
     NOP and is indistinguishable from an explicitly programmed NOP. */
  size_t size = NP_HP65_PROGRAM_STEPS * sizeof "000  00 00\n" + 1;
  char *text = malloc(size);
  if (!text) return NULL;
  size_t at = 0;
  for (unsigned i = 0; i < NP_HP65_PROGRAM_STEPS; i++)
    at += (size_t)snprintf(text + at, size - at, "%03u  %s\n", i + 1,
                           code_to_keycode[code[i]]);
  return text;
}

/* Serialize the current program memory to canonical card text. Caller
   frees *text. The display-only aliases have no unique card encoding. */
bool np_hp65_card_text(np_app *a, char **text) {
  uint8_t code[NP_HP65_PROGRAM_STEPS];
  if (!read_program_codes(a, code))
    return false;
  for (unsigned i = 0; i < NP_HP65_PROGRAM_STEPS; i++)
    if (code[i] == 39 || code[i] == 40)
      return false;
  unsigned count = NP_HP65_PROGRAM_STEPS;
  /* Unused trailing steps read back as zeros; drop them. */
  while (count && code[count - 1] == 0)
    count--;
  size_t capacity = 32 + count * 8;
  char *out = malloc(capacity);
  if (!out)
    return false;
  size_t used = (size_t)snprintf(out, capacity, "PROG %u\n", count);
  for (unsigned i = 0; i < count && used < capacity; i++)
    used += (size_t)snprintf(out + used, capacity - used, "%s\n",
                             code_to_keycode[code[i]]);
  *text = out;
  return true;
}

bool np_hp65_card_write(np_app *a, const char *path) {
  if (!path)
    return false;
  char *text = NULL;
  if (!np_hp65_card_text(a, &text))
    return false;
  bool ok = np_write_file_atomic(path, text, strlen(text));
  free(text);
  return ok;
}

/* Snapshot helper: attach a retained card text to a->card, optionally
   marked write-protected with a leading PROTECT line so the flag
   travels with the card without new app fields (the app frees a->card
   on close/reconfigure). */
static bool retain_snapshot(np_app *a, char *snapshot, bool protect) {
  if (!snapshot)
    return false;
  if (protect) {
    size_t n = strlen(HP65_PROTECT_TAG) + strlen(snapshot) + 1;
    char *tagged = malloc(n);
    if (!tagged) {
      free(snapshot);
      return false;
    }
    snprintf(tagged, n, "%s%s", HP65_PROTECT_TAG, snapshot);
    free(snapshot);
    snapshot = tagged;
  }
  free(a->card);
  a->card = snapshot;
  return true;
}

bool np_hp65_card_insert(np_app *a, const char *path, bool blank,
                         bool protect) {
  if (!a || !a->sim)
    return false;
  uint8_t position = 0;
  bool w_mode = sim_get_switch(a->sim, 1, &position) && position == 1;
  if (w_mode) {
    /* Inserting in W/PRGM records onto the card: capture the program as
       it stands. A protected card cannot be written. blank or not, the
       captured content is the current program. */
    if (protect)
      return false;
    char *snapshot = NULL;
    if (!np_hp65_card_text(a, &snapshot))
      return false;
    if (!retain_snapshot(a, snapshot, false))
      return false;
    a->card_completed++;
    return true;
  }
  /* RUN mode: the card is read. blank loads an empty program. */
  if (blank) {
    if (!apply_program(a, NULL, 0))
      return false;
    char *snapshot = malloc(32);
    if (!snapshot)
      return false;
    snprintf(snapshot, 32, "%sPROG 0\n",
             protect ? HP65_PROTECT_TAG : "");
    free(a->card);
    a->card = snapshot;
    a->card_completed++;
    return true;
  }
  if (!path)
    return false;
  if (!np_hp65_card_read(a, path))
    return false;
  char *snapshot = NULL;
  if (!np_hp65_card_text(a, &snapshot))
    return false;
  if (!retain_snapshot(a, snapshot, protect))
    return false;
  a->card_completed++;
  return true;
}

/* PROG readers already skip trailing CARD sections. */
#define LABEL_SECTION "CARD NP-LABEL\n"
bool np_hp65_card_lettering(const char *path, np_card_slot *slot) {
  char line[256];
  FILE *f = path ? fopen(path,"rb") : NULL;
  if (!f) return false;
  bool ok = true;
  while (fgets(line,sizeof line,f)) {
    if (ftell(f)>65536) { ok=false; break; }
    if (strcmp(line,LABEL_SECTION) && strcmp(line,"CARD NP-LABEL\r\n")) continue;
    char xml[8192];
    size_t n = fread(xml,1,sizeof xml,f);
    xmlDoc *doc = n < sizeof xml ? xmlReadMemory(xml,(int)n,NULL,NULL,XML_PARSE_NONET) : NULL;
    xmlNode *node = doc ? xmlDocGetRootElement(doc) : NULL;
    ok = node && !doc->intSubset && !doc->extSubset &&
         !xmlStrcmp(node->name,BAD_CAST "card-slot") && np_card_slot_read(node,slot);
    xmlFreeDoc(doc);
    break;
  }
  if (ferror(f)) ok = false;
  fclose(f);
  return ok;
}

bool np_hp65_card_save(np_app *a, const char *path) {
  if (!a || !a->card || !path)
    return false;
  /* Saving exports the retained snapshot (a read-only card's content is
     still exportable; the protect tag is transport state, not content). */
  const char *text = a->card;
  size_t tag = strlen(HP65_PROTECT_TAG);
  if (!strncmp(text, HP65_PROTECT_TAG, tag))
    text += tag;
  if (!a->slot.labelled && !*a->slot.id && !a->slot.clipped) return np_write_file_atomic(path, text, strlen(text));
  xmlBufferPtr label = np_card_slot_xml(a,false);
  if (!label) return false;
  atomic_file file;
  bool ok = np_atomic_begin(&file,path);
  if (ok) {
    ok = fprintf(file.stream,"%s%s%s\n",text,LABEL_SECTION,xmlBufferContent(label)) >= 0;
    ok = np_atomic_finish(&file,path,ok);
  }
  xmlBufferFree(label);
  return ok;
}

bool np_hp65_import_text(np_app *a, const char *text, char *error, size_t size) {
  unsigned count;
  int codes[NP_HP65_PROGRAM_STEPS];
  uint8_t position;
  bool ok = parse_card_text(text, codes, &count, false);
  if (!ok || !sim_get_switch(a->sim, 1, &position) || position != 0 || a->card_busy) {
    snprintf(error, size,
             "Use a valid HP-65 PROG listing with the calculator in RUN and the card reader idle.");
    return false;
  }
  chip_t *cpu = hp65_cpu(a);
  uint64_t words[102], controller[5];
  static const char *const registers[] = {"hp65_length", "hp65_end", "hp65_busy", "hp65_buffer", "hp65_flags"};
  snprintf(error, size, "Could not update HP-65 program memory.");
  if (!cpu) return false;
  /* Preserve the physical pointer markers as well as the program words. */
  for (int i = 0; i < 102; i++)
    if (!read_reg(a->sim, cpu, "hp65_program", i, &words[i])) return false;
  for (int i = 0; i < 5; i++)
    if (!read_reg(a->sim, cpu, registers[i], 0, &controller[i])) return false;
  if (!apply_program(a, codes, count)) {
    for (int i = 0; i < 102; i++) write_reg(a->sim, cpu, "hp65_program", i, words[i]);
    for (int i = 0; i < 5; i++) write_reg(a->sim, cpu, registers[i], 0, controller[i]);
    return false;
  }
  a->dirty = true;
  return true;
}
