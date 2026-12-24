/* SPDX-License-Identifier: GPL-2.0-or-later */
typedef struct {
  char hash[65];
  unsigned verdict, examples;
  const char *example_file, *code, *reason;
} hp41_card_verdict;

#include "hp65_hp41_card_verdicts.inc"

static int hp41_card_hash_order(const void *hash, const void *row) {
  return strcmp(hash, ((const hp41_card_verdict *)row)->hash);
}

static const hp41_card_verdict *hp41_card_audit(const char *hash) {
  return bsearch(hash, hp41_card_verdicts,
                 sizeof hp41_card_verdicts / sizeof hp41_card_verdicts[0],
                 sizeof hp41_card_verdicts[0], hp41_card_hash_order);
}

static const char *hp65_reader_example_notice(const char *hash, bool bundled) {
  static const struct {
    const char *hash;
    const char *message;
    bool bundled, fresh;
  } examples[] = {
    {"bb3ad8b524a1e410ba9b808401283cdcc848379726018c00788e2c644486b5e2",
     "The bundled translation gives 8.00 instead of -22.21 in the first worked example.", true, false},
    {"98d314fee41e2850a909919172146dc9d7c2c606907df23cd172700f7f52dd38",
     "The bundled translation gives zero instead of 75,026.36 in the first worked example.", true, false},
    {"08aa8bb403d745ff8200609256496e0d1d1095983c847ad07445ea904954c703",
     "The bundled translation gives zero instead of 49.38 in the first worked example.", true, false},
    {"8e51ddaa28f63907128ef04a87bd755254e0ddeacebb1f576ede85597715b982",
     "The reader stops at an earlier division result, 0.0587, in the worked example that should give 34.07.", true, true},
    {"e94a00620f8f9c0b32624243d6d5ecef5f48cdb0ce614a926ee228a71a17e135",
     "The reader reaches the polar conversion with different inputs. The first worked example gives 49.9391 instead of 35.36.", true, true},
    {"adc21c94eca5e76be4b76094a2035042589ba7d1df5d3d20a22fbd3030f6ee19",
     "This reader translation gives 65.2526 instead of 66.53 at the fifth check in the worked example.", false, true},
    {"d5aae3887772a36d11d164622c0fa6b88eead827e44082bbdd541954d0d80246",
     "This reader translation gives 6 instead of 5 at the first counter check in the worked example.", false, true},
  };
  for (size_t i = 0; i < sizeof examples / sizeof examples[0]; i++)
    if ((bundled ? examples[i].bundled : examples[i].fresh) && !strcmp(hash, examples[i].hash))
      return examples[i].message;
  return NULL;
}

struct np_card_hp41_job {
  np_app *target, *source;
  np_program listing;
  char result[NP_CARD_HP41_PROOF_SIZE];
  char source_hash[65], reader_hash[65];
};

static void card_sha_hex(const uint8_t digest[32], char hash[65]) {
  for (unsigned i = 0; i < 32; i++)
    snprintf(hash + 2*i, 3, "%02x", digest[i]);
}

static bool read_hp65_card(const char *path, char text[65537], size_t *length, char hash[65]) {
  FILE *file = fopen(path, "rb");
  if (!file) return false;
  *length = fread(text, 1, 65536, file);
  bool read = feof(file) && !ferror(file);
  if (fclose(file) || !read || memchr(text, 0, *length)) return false;
  text[*length] = 0;
  uint8_t digest[32];
  calc_sha_256(digest, text, *length);
  card_sha_hex(digest, hash);
  return true;
}

bool np_card_hp65_read_program(const np_card_library *library, size_t index, np_program *program) {
  const np_card_entry *entry = np_card_entry_at(library, index);
  char path[4200], input[65537], hash[65];
  size_t length;
  if (!entry || entry->kind != NP_CARD_HP65_PROG ||
      !np_card_data_path(library, index, path, sizeof path) ||
      !read_hp65_card(path, input, &length, hash) || !np_hp65_card_program(input, program))
    return false;
  program->hp65_entry_hints = np_card_entry_keys(entry) |
                             (entry->hp65_radian_hms ? NP_HP65_RADIAN_HMS : 0) |
                             (entry->hp65_raw_start ? NP_HP65_RAW_START : 0);
  return true;
}

static plugin_module_t *hp41_reader(const np_app *app) {
  if (!app || !(np_capabilities((np_app *)app) & NP_CAP_HP41)) return NULL;
  plugin_module_t *reader = plugin_module_get_by_port(app->sim, 4);
  return reader && plugin_module_get_hardware(reader) == HARDWARE_CARDREADER ? reader : NULL;
}

const char *np_card_hp41_reader_path(const np_app *app) {
  plugin_module_t *reader = hp41_reader(app);
  return reader ? plugin_module_get_path(reader) : "";
}

bool np_card_hp41_is_program(const np_card_library *library, size_t index) {
  const np_card_entry *entry = np_card_entry_at(library, index);
  if (!entry) return false;
  if (entry->kind == NP_CARD_HP65_PROG) return true;
  char path[4200];
  crc_card_side_t side;
  if (!np_card_data_path(library, index, path, sizeof path) || !np_magcard_read(path, true, &side))
    return false;
  unsigned type = side.word[0] >> 24;
  return type == 3 || type == 4;
}

void np_card_hp41_job_free(np_card_hp41_job *job) {
  if (!job) return;
  if (job->source) np_close(job->source);
  if (job->target) np_close(job->target);
  free(job);
}

np_card_hp41_job *np_card_hp41_job_create(np_app *live, const char *path) {
  np_card_hp41_job *job = calloc(1, sizeof *job);
  if (!job) return NULL;
  plugin_module_t *reader = hp41_reader(live);
  if (!reader) {
    snprintf(job->result, sizeof job->result, "\rPlug the HP-41 Card Reader into port 4.");
    return job;
  }
  char text[65537];
  size_t length;
  np_prog_report report;
  if (!read_hp65_card(path, text, &length, job->source_hash)) {
    snprintf(job->result, sizeof job->result, "\nThe card does not contain a readable HP-65 program.");
    return job;
  }
  const hp41_card_verdict *audited = hp41_card_audit(job->source_hash);
  if (audited && !audited->verdict) {
    snprintf(job->result, sizeof job->result, "\n%s", audited->reason);
    return job;
  }
  if (np_hp65_card_preflight(text, length, false, "67", 0, &job->listing, &report) ==
      NP_HP65_CARD_INCOMPATIBLE) {
    snprintf(job->result, sizeof job->result, "\n%s", report.message);
    return job;
  }
  /* The KML parser belongs to the caller's thread. Prepare two independent
     calculators before handing the CPU work to a background thread. */
  job->source = np_hp41_card_open_model(live, "67");
  job->target = np_hp41_card_open_model(live, live->kml->model);
  if (!job->source || !job->target ||
      !np_module_load(job->target, plugin_module_get_path(reader))) {
    snprintf(job->result, sizeof job->result, "\rThe card reader preview could not start.");
    return job;
  }
  plugin_module_t *loaded = hp41_reader(job->target);
  if (!loaded || strcmp(plugin_module_get_digest(reader), plugin_module_get_digest(loaded))) {
    snprintf(job->result, sizeof job->result, "\rThe card reader changed. Select the card again.");
    return job;
  }
  snprintf(job->reader_hash, sizeof job->reader_hash, "%s", plugin_module_get_digest(loaded));
  return job;
}

const char *np_card_hp41_job_run(np_card_hp41_job *job) {
  if (!job) return "\rThe card reader preview could not start.";
  if (*job->result) return job->result;
  crc_card_side_t sides[2];
  uint8_t bytes[8192];
  size_t length = 0;
  np_prog_report report;
  size_t count = np_magcard_stamp_program(job->source, &job->listing, sides, &report);
  if (!count || !np_hp41_card_program_scratch(job->target, sides, count, bytes, sizeof bytes,
                                             &length, NULL, &report)) {
    snprintf(job->result, sizeof job->result, "\nThe HP-41 card reader could not translate this program. %s",
             report.message);
    return job->result;
  }
  snprintf(job->result, sizeof job->result, "%s%s", job->source_hash, job->reader_hash);
  for (size_t i = 0; i < length; i++)
    snprintf(job->result + 128 + 2*i, 3, "%02x", bytes[i]);
  return job->result;
}

static bool hp41_card_hex(const char *code, uint8_t *bytes, size_t capacity, size_t *length) {
  size_t count = strlen(code);
  if (!count || (count & 1) || count / 2 > capacity) return false;
  for (size_t i = 0; i < count; i += 2) {
    if (!isxdigit((unsigned char)code[i]) || !isxdigit((unsigned char)code[i + 1])) return false;
    char part[3] = {code[i], code[i + 1], 0};
    bytes[i / 2] = (uint8_t)strtoul(part, NULL, 16);
  }
  *length = count / 2;
  return true;
}

static bool hp41_card_ticket(np_app *app, const char *source_hash, const char *reader_hash,
                             const uint8_t *code, size_t length,
                             char ticket[NP_CARD_TRANSLATION_TICKET]) {
  uint64_t control;
  if (!sim_read_ram(app->sim, 13, &control)) return false;
  uint8_t digest[32];
  struct Sha_256 sha;
  sha_256_init(&sha, digest);
  sha_256_write(&sha, source_hash, 64);
  if (reader_hash) sha_256_write(&sha, reader_hash, 64);
  sha_256_write(&sha, code, length);
  sha_256_write(&sha, &control, sizeof control);
  unsigned curtain = (control >> 12) & 0xfff;
  for (unsigned address = 0xc0; address < curtain && address < 0x200; address++) {
    uint64_t word;
    if (sim_read_snapshot_ram(app->sim, address, &word))
      sha_256_write(&sha, &word, sizeof word);
  }
  sha_256_close(&sha);
  card_sha_hex(digest, ticket);
  return true;
}

static np_card_hp41_status staged_card_offer(np_app *app, const np_card_library *library, size_t index,
                                uint8_t code[8192], size_t *length, char ticket[NP_CARD_TRANSLATION_TICKET],
                                char *message, size_t size) {
  if (strcmp(app->kml->model, "41cx") ||
      np_card_entry_at(library, index)->kind != NP_CARD_HP65_PROG) {
    snprintf(message, size, "Plug the HP-41 Card Reader into port 4.");
    return NP_CARD_HP41_BLOCKED;
  }
  np_program *listing = malloc(sizeof *listing);
  if (!listing || !np_card_hp65_read_program(library, index, listing)) {
    free(listing);
    snprintf(message, size, "The card does not contain a readable HP-65 program.");
    return NP_CARD_HP41_INCOMPATIBLE;
  }
  char label[8], digest[65], caveats[NP_HP41_CAVEATS];
  int registers;
  np_prog_report report = {.first_bad_step = -1};
  np_program_translation_digest(listing, digest);
  np_hp41_free_label(app, "CRD", (unsigned)strtoul(digest + 60, NULL, 16), label);
  *length = np_program_translate_hp41(listing, app, label, code, &registers, caveats, &report);
  free(listing);
  if (!*length || !report.staged) {
    snprintf(message, size, "Plug the HP-41 Card Reader into port 4.%s%s",
             report.message[0] ? " " : "", report.message);
    return NP_CARD_HP41_BLOCKED;
  }
  np_hp41_room room;
  if (!np_hp41_room_for(app, (int)*length, &room) || room.size < registers) {
    snprintf(message, size, "Set SIZE %03d or higher before loading the card.", registers);
    return NP_CARD_HP41_BLOCKED;
  }
  if ((int)*length > room.room) {
    snprintf(message, size, "The translated card needs %zu bytes and %d are free.", *length, room.room);
    return NP_CARD_HP41_BLOCKED;
  }
  if (!np_hp41_append_program(app, code, *length, false, message, size)) return NP_CARD_HP41_BLOCKED;
  if (!hp41_card_ticket(app, digest, NULL, code, *length, ticket)) {
    snprintf(message, size, "The calculator's program memory could not be read.");
    return NP_CARD_HP41_BLOCKED;
  }
  snprintf(message, size,
           "Append the translated HP-65 program (%zu bytes). Run with XEQ \"%s\". "
           "For letter entries, position with GTO \"%s\" and use XEQ 10–14 for A–E. %s",
           *length, label, label, caveats);
  return NP_CARD_HP41_READY;
}

static np_card_hp41_status hp41_card_offer(np_app *app, const np_card_library *library, size_t index,
                            bool bundled, const char *proof, uint8_t code[8192], size_t *length,
                            char ticket[NP_CARD_TRANSLATION_TICKET], char *message, size_t size) {
  ticket[0] = 0;
  plugin_module_t *reader = hp41_reader(app);
  if (!reader) {
    if (app && app->kml && np_card_entry_at(library, index))
      return staged_card_offer(app, library, index, code, length, ticket, message, size);
    snprintf(message, size, "Select a calculator and card first.");
    return NP_CARD_HP41_BLOCKED;
  }
  char path[4200], text[65537], source_hash[65];
  size_t text_length;
  if (!np_card_data_path(library, index, path, sizeof path) ||
      !read_hp65_card(path, text, &text_length, source_hash)) {
    snprintf(message, size, "The card does not contain a readable HP-65 program.");
    return NP_CARD_HP41_INCOMPATIBLE;
  }
  const char *reader_hash = plugin_module_get_digest(reader);
  const char *body;
  const char *notice = "Your own card: its answers have not been checked.";
  if (bundled) {
    if (strcmp(reader_hash, stock_reader)) {
      snprintf(message, size, "Use the bundled HP-41 Card Reader to translate this card.");
      return NP_CARD_HP41_BLOCKED;
    }
    const hp41_card_verdict *row = hp41_card_audit(source_hash);
    if (!row || !row->verdict) {
      snprintf(message, size, "%s", row ? row->reason : "This bundled card does not match an audited copy.");
      return NP_CARD_HP41_INCOMPATIBLE;
    }
    unsigned examples = !strcmp(np_card_entry_at(library, index)->file, row->example_file) ? row->examples : 0;
    notice = examples == 2 ?
      "The examples in HP's manual give the right answers on the HP-41. Other uses have not been checked." :
      examples == 1 ?
      "The examples tried so far give the right answers on the HP-41. Other uses have not been checked." :
      "This card has not been tested on the HP-41.";
    body = row->code;
  } else {
    if (!proof || strlen(proof) < 129 || strncmp(proof, source_hash, 64) ||
        strncmp(proof + 64, reader_hash, 64)) {
      snprintf(message, size, "%s", proof && (proof[0] == '\n' || proof[0] == '\r') ? proof + 1 :
               "Validate this card on the current calculator first.");
      return !proof || proof[0] != '\n' ? NP_CARD_HP41_BLOCKED : NP_CARD_HP41_INCOMPATIBLE;
    }
    body = proof + 128;
  }
  size_t prefix = NP_HP41_ENTRY_LABEL_BYTES;
  if (!hp41_card_hex(body, code + prefix, 8192 - prefix, length)) {
    snprintf(message, size, "The card reader result could not be read.");
    return NP_CARD_HP41_INCOMPATIBLE;
  }
  const char *caution = hp65_reader_example_notice(source_hash, bundled);
  if (caution) notice = caution;
  const char *keys = np_hp41_card_entry_keys(code + prefix, *length);
  char label[8];
  *length = card_entry_label(app, np_card_entry_at(library, index),
                            (unsigned)strtoul(source_hash + 56, NULL, 16), code, *length, label);
  np_hp41_room room;
  if (!np_hp41_room_for(app, (int)*length, &room) || room.size < 26) {
    snprintf(message, size, "Set SIZE 026 or higher before loading the card.");
    return NP_CARD_HP41_BLOCKED;
  }
  if ((int)*length > room.room) {
    snprintf(message, size, "The program needs %zu bytes and %d are free. Make room while keeping SIZE at least 026.",
             *length, room.room);
    return NP_CARD_HP41_BLOCKED;
  }
  if (!np_hp41_append_program(app, code, *length, false, message, size)) return NP_CARD_HP41_BLOCKED;
  if (!hp41_card_ticket(app, source_hash, reader_hash, code, *length, ticket)) {
    snprintf(message, size, "The calculator's program memory could not be read.");
    return NP_CARD_HP41_BLOCKED;
  }
  snprintf(message, size,
           "%s%s%sAppend an HP-41 program (%zu bytes, %d free). An open program gets an END first. "
           "Keep SIZE at 026 or higher. Running this program can change registers 00–25 and flags. "
           "To use it, GTO \"%s\", turn on USER, and press %s.%s%s",
           caution ? "Warning: " : "", caution ? caution : "", caution ? "\n\n" : "",
           *length, room.room, label, keys, caution ? "" : "\n\n", caution ? "" : notice);
  return NP_CARD_HP41_READY;
}

np_card_hp41_status np_card_hp41_preview(np_app *app, const np_card_library *library,
  size_t index, bool bundled, const char *proof, char ticket[NP_CARD_TRANSLATION_TICKET],
  char *message, size_t size) {
  ticket[0] = 0;
  const np_card_entry *entry = np_card_entry_at(library, index);
  if (!entry) {
    snprintf(message, size, "Select a card first.");
    return NP_CARD_HP41_BLOCKED;
  }
  if (entry->kind == NP_CARD_HP65_PROG) {
    uint8_t code[8192];
    size_t length;
    return hp41_card_offer(app, library, index, bundled, proof, code, &length, ticket, message, size);
  }
  if (!hp41_reader(app)) {
    snprintf(message, size, "Plug the HP-41 Card Reader into port 4.");
    return NP_CARD_HP41_BLOCKED;
  }
  char path[4200];
  if (!np_card_data_path(library, index, path, sizeof path)) {
    snprintf(message, size, "Could not read this card side.");
    return NP_CARD_HP41_INCOMPATIBLE;
  }
  bool blocked;
  if (load_82104a(app, library, entry, path, false, message, size, &blocked))
    return NP_CARD_HP41_READY;
  return blocked ? NP_CARD_HP41_BLOCKED : NP_CARD_HP41_INCOMPATIBLE;
}

/* Poll only the reader configuration and room. Previewing the same native
   card again would run the card reader ROM for every timer tick. */
uint64_t np_card_hp41_environment(np_app *app) {
  plugin_module_t *reader = hp41_reader(app);
  if (!reader && (!app || !app->kml || strcmp(app->kml->model, "41cx"))) return 0;
  np_hp41_room room = {0};
  np_hp41_room_for(app, 0, &room);
  uint64_t key = (uintptr_t)app->sim;
  const char *digest = reader ? plugin_module_get_digest(reader) : "";
  for (; *digest; digest++) key = key * 31 + (unsigned char)*digest;
  return (key * 31 + room.size) * 8192 + room.room;
}

bool np_card_hp41_offer(np_app *app, const np_card_library *library, size_t index, bool bundled,
                         const char *proof, char ticket[NP_CARD_TRANSLATION_TICKET],
                         char *message, size_t size) {
  uint8_t code[8192];
  size_t length;
  return hp41_card_offer(app, library, index, bundled, proof, code, &length, ticket, message, size) ==
         NP_CARD_HP41_READY;
}

bool np_card_hp41_load(np_app *app, const np_card_library *library, size_t index, bool bundled,
                        const char *proof, const char *ticket, char *message, size_t size) {
  uint8_t code[8192];
  size_t length;
  char current[NP_CARD_TRANSLATION_TICKET];
  if (hp41_card_offer(app, library, index, bundled, proof, code, &length, current, message, size) !=
      NP_CARD_HP41_READY)
    return false;
  if (!ticket || strcmp(current, ticket)) {
    snprintf(message, size, "The card, reader or program memory changed. Preview the translation again.");
    return false;
  }
  if (!np_hp41_append_program(app, code, length, true, message, size)) return false;
  app->programs_read++;
  app->dirty = true;
  const np_card_entry *entry = np_card_entry_at(library, index);
  snprintf(message, size, "Translated card appended to program memory.%s",
           entry && strstr(entry->title, "Random Number")
             ? " The random number sequence can differ for the same seed." : "");
  return true;
}
