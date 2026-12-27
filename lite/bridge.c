/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "back_diagram.h"
#include "browser_paste.h"
#include "lite_features.h"
#include "face.h"
#include "audio.h"
#include "crc.h"
#include "hp41_ports.h"
#include "hp41_program.h"
#include "hp41_power.h"
#include "hp41_wand.h"
#include "mod1_file.h"
#include "paper_render.h"
#include "paper_text.h"
#include "program_editor.h"
#include "program_loader.h"
#include "user_registers.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <emscripten/emscripten.h>

const bool np_lite_watch =
#ifdef NP_LITE_WATCH
  true;
#else
  false;
#endif

const bool np_lite_printer =
#ifdef NP_LITE_PRINTER
  true;
#else
  false;
#endif

const bool np_lite_hp75 =
#ifdef NP_LITE_HP75
  true;
#else
  false;
#endif

const bool np_lite_hp41 =
#ifdef NP_LITE_HP41
  true;
#else
  false;
#endif
const bool np_lite_nut =
#ifdef NP_LITE_NUT
  true;
#else
  false;
#endif

static np_app *app;
#ifdef NP_LITE_HP75
#include "hp75_bridge.h"
#endif
static np_program_editor editor;
static char message[512];
#ifdef NP_LITE_CARDS
np_app *lite_card_app(void) { return app; }
char *lite_card_message(size_t *capacity) {
  *capacity = sizeof message;
  return message;
}
#endif
static char *listing;
static char *registers;
static int16_t samples[1024];
static char module_title[128];
static bool printer_font;

EM_JS(int, lite_paper_coverage, (unsigned first, int lines, int samples,
                                int width, uint8_t *out), {
  return Module['paperFontCoverage']?.(first, lines, samples, width, out) || 0;
});

static bool render_paper_font(const np_app *a, unsigned first, int lines, int samples,
                              uint32_t *pixels) {
  size_t size = (size_t)NP_PAPER_WIDTH * lines * NP_PAPER_SLOT_ROWS * samples * samples;
  uint8_t *coverage = malloc(size);
  bool ok = coverage && lite_paper_coverage(first, lines, samples, NP_PAPER_WIDTH, coverage);
  if (ok) np_paper_font_compose(a, first, lines, samples, coverage, pixels);
  free(coverage);
  return ok;
}

/* restore: 0 a new calculator, 1 the one in /session.nst, 2 only whether that one opens. */
EMSCRIPTEN_KEEPALIVE
int lite_open(const char *kml, int restore) {
  message[0] = 0;
  np_app *candidate = np_open(kml);
  if (!candidate) {
    snprintf(message, sizeof message, "%s", np_open_error());
    return 0;
  }
  if (np_lite_printer && printer_font && np_paper_font_applies(candidate))
    candidate->paper_font_raster = render_paper_font;
  if (restore && !np_state_restore(candidate, "/session.nst")) {
    const char *why = np_state_notice();
    snprintf(message, sizeof message, "%s", *why ? why : "This state could not be opened.");
    np_close(candidate);
    return 0;
  }
  if (restore == 2) {
    np_close(candidate);
    return 1;
  }
  if (np_lite_hp75 && restore)
    snprintf(message, sizeof message, "%s", np_state_notice());
  if (restore) np_set_saved(candidate);   /* stored as it is, unless a program runs in it */
#ifndef NP_LITE_NO_PROGRAMS
  np_editor_close(&editor);
#endif
  np_audio_silence();
  np_app *previous = app;
  app = candidate;
  if (previous)
    np_close(previous);
  return 1;
}

EMSCRIPTEN_KEEPALIVE
int lite_save(void) { return np_state_save(app, "/session.nst"); }

/* The session is stored as the calculator is now; and whether a program, or anything else, changed it since. */
EMSCRIPTEN_KEEPALIVE
void lite_kept(void) { np_set_saved(app); }

EMSCRIPTEN_KEEPALIVE
int lite_changed(void) { return np_changed(app); }

EMSCRIPTEN_KEEPALIVE
const char *lite_error(void) { return message; }

EMSCRIPTEN_KEEPALIVE
int lite_design_width(void) { return np_face_design_width(app->face); }

EMSCRIPTEN_KEEPALIVE
int lite_design_height(void) { return np_face_design_height(app->face); }

EMSCRIPTEN_KEEPALIVE
int lite_resize(int w, int h) { return np_set_render_size(app, w, h); }

static bool overlaps(np_face_box box, kml_offset_t offset, kml_size_t size) {
  return size.width > 0 && size.height > 0 &&
         box.x < offset.x + size.width && box.x + box.w > offset.x &&
         box.y < offset.y + size.height && box.y + box.h > offset.y;
}

EMSCRIPTEN_KEEPALIVE
int lite_corner_clear(int x, int y, int w, int h) {
  np_face_box box = {x, y, w, h};
  const kml_t *kml = app->kml;
  if (overlaps(box, kml->display_offset, kml->display_size) ||
      (kml->has_paper_button && overlaps(box, kml->paper_button_offset, kml->paper_button_size)))
    return 0;
  for (int i = 0; i < kml->button_count; i++) {
    const kml_button_t *key = kml->button[i];
    if (key && overlaps(box, key->offset, key->size)) return 0;
  }
  for (int i = 0; i < KML_MAX_SWITCH; i++) {
    const kml_switch_t *sw = kml->kswitch[i];
    if (!sw) continue;
    if (overlaps(box, sw->offset, sw->size)) return 0;
    for (int j = 0; j < KML_MAX_SWITCH_POSITION; j++)
      if (sw->has_label[j] && overlaps(box, sw->label_offset[j], sw->label_size[j])) return 0;
  }
  return 1;
}

EMSCRIPTEN_KEEPALIVE
int lite_render(void) { return np_render(app); }

EMSCRIPTEN_KEEPALIVE
const void *lite_pixels(void) { return app->pixels; }

EMSCRIPTEN_KEEPALIVE
int lite_width(void) { return app->width; }

EMSCRIPTEN_KEEPALIVE
int lite_height(void) { return app->height; }

EMSCRIPTEN_KEEPALIVE
const char *lite_paste_number(const char *text) { return np_browser_paste(app, text); }

EMSCRIPTEN_KEEPALIVE
const char *lite_copy_value(void) { return np_browser_copy(app); }

EMSCRIPTEN_KEEPALIVE
void lite_tick(double seconds) { np_tick(app, seconds); }

EMSCRIPTEN_KEEPALIVE
int lite_speed(double ratio) { return np_set_speed(app, ratio); }

EMSCRIPTEN_KEEPALIVE
void lite_compact(int on) { np_set_compact(app, on); }

EMSCRIPTEN_KEEPALIVE
int lite_has_compact(void) { return np_has_compact(app); }

/* Magnify display, one choice for both orientations; not the HP-75's, whose line fills its glass. */
EMSCRIPTEN_KEEPALIVE
void lite_magnify(int on) {
  np_set_magnify_orientation(app, 'L', on);
  np_set_magnify_orientation(app, 'P', on);
}

EMSCRIPTEN_KEEPALIVE
void lite_labels(int on) { np_set_keymap_labels(app, on); }

EMSCRIPTEN_KEEPALIVE
int lite_mapped(int key) {
  int code;
  return np_key_lookup(app, key, &code);
}

EMSCRIPTEN_KEEPALIVE
void lite_input_time(double ms) { np_input_time(app, ms / 1000); }

EMSCRIPTEN_KEEPALIVE
void lite_key(int source, int key, int down) {
  if (down || np_has_rollover(app))
    np_key_identity(app, source, key, down);
  else
    np_release(app);
}

EMSCRIPTEN_KEEPALIVE
void lite_pointer(unsigned source, int x, int y, int down) {
  np_pointer_id(app, source, x, y, down);
}

EMSCRIPTEN_KEEPALIVE
void lite_move(unsigned source, int x, int y) {
  np_pointer_move(app, source, x, y);
}

EMSCRIPTEN_KEEPALIVE
int lite_power_switch(int x, int y) { return np_power_switch_at(app, x, y) >= 0; }

EMSCRIPTEN_KEEPALIVE
int lite_hover(int x, int y) { return np_hover_control_at(app, x, y); }

EMSCRIPTEN_KEEPALIVE
const char *lite_display(void) { return np_display_text(app); }

#if !defined(NP_LITE_WATCH) && !defined(NP_LITE_HP75)
EMSCRIPTEN_KEEPALIVE
const char *lite_back_model(void) { return np_back_diagram_id(app->kml->model, app->kml->title); }
#endif

EMSCRIPTEN_KEEPALIVE
void lite_mapping(int scheme) {
  if (scheme == np_get_keymap_scheme()) return;
  np_release(app);
  np_set_keymap_scheme(scheme);
  np_keymap_labels_refresh(app);
}

#if !defined(NP_LITE_WATCH) && !defined(NP_LITE_HP75)
EMSCRIPTEN_KEEPALIVE
const char *lite_registers(void) {
  free(registers);
  registers = np_register_fields(app);
  return registers ? registers : "";
}
#endif

#ifdef NP_LITE_PRINTER
EMSCRIPTEN_KEEPALIVE
void lite_print_color(int blue) {
  app->paper_blue = blue != 0;
  app->paper_dirty = true;
}

EMSCRIPTEN_KEEPALIVE
int lite_paper(int save) { return np_paper_file(app, "/paper", save != 0); }

EMSCRIPTEN_KEEPALIVE
int lite_paper_lines(void) { return app->paper_lines; }

EMSCRIPTEN_KEEPALIVE
int lite_printed_paper_at(int x, int y) { return np_printed_paper_at(app, x, y); }

EMSCRIPTEN_KEEPALIVE
void lite_paper_clear(void) { np_paper_clear(app); }

EMSCRIPTEN_KEEPALIVE
void lite_enable_printer_font(void) { printer_font = true; }

EMSCRIPTEN_KEEPALIVE
const int *lite_paper_cells(unsigned line) {
  static int glyphs[1 + 2 * NP_PAPER_TEXT_CELLS];
  np_paper_cell cells[NP_PAPER_TEXT_CELLS];
  int count = np_paper_line_cells(app, line, cells, NP_PAPER_TEXT_CELLS);
  glyphs[0] = count;
  for (int i = 0; i < count; i++) {
    glyphs[1 + 2 * i] = cells[i].column;
    glyphs[2 + 2 * i] = cells[i].glyph;
  }
  return glyphs;
}

#endif

EMSCRIPTEN_KEEPALIVE
unsigned lite_paper_revision(void) { return app->paper_revision; }

#ifdef NP_LITE_CARDS
EMSCRIPTEN_KEEPALIVE
int lite_card_busy(void) { return app->card_busy; }

EMSCRIPTEN_KEEPALIVE
int lite_card_written(void) {
  const crc_card_side_t *card = app->card;
  return card && (!app->card_chip || card->dirty);
}

EMSCRIPTEN_KEEPALIVE
int lite_card_insert(const char *path, int blank) {
  return np_card_insert(app, blank ? NULL : path, blank != 0, false);
}

EMSCRIPTEN_KEEPALIVE
int lite_card_record_mode(int sw, int write) {
  uint8_t position;
  return sim_get_switch(app->sim, sw, &position) && position == write;
}

EMSCRIPTEN_KEEPALIVE
int lite_card_save(void) { return np_card_save(app, "/saved-card"); }

#endif

EMSCRIPTEN_KEEPALIVE
int lite_beep_supported(void) { return np_beep_supported(app); }

EMSCRIPTEN_KEEPALIVE
void lite_allow_beep(int allow) { np_audio_allow_beep(allow != 0); }

EMSCRIPTEN_KEEPALIVE
unsigned lite_audio_events(void) { return np_audio_events(); }

EMSCRIPTEN_KEEPALIVE
const int16_t *lite_audio(unsigned rate) {
  np_audio_render(samples, sizeof samples / sizeof *samples, rate);
  return samples;
}

#ifdef NP_LITE_HP41
EMSCRIPTEN_KEEPALIVE
int lite_has_wand(void) { return app && sim_wand_present(app->sim); }

EMSCRIPTEN_KEEPALIVE
const char *lite_wand_tree(const char *query) {
  static char *rows;
  free(rows);
  rows = np_wand_tree(app, query);
  return rows ? rows : "";
}

EMSCRIPTEN_KEEPALIVE
const char *lite_wand_send(const char *action, const char *data) {
  return np_wand_send(app, action, data);
}

EMSCRIPTEN_KEEPALIVE
const char *lite_ports(void) {
  static char result[4 * 128];
  np_port_module ports[4] = {0};
  np_ports_current(app, ports);
  size_t offset = 0;
  for (int i = 0; i < 4; i++) {
    char label[112] = "";
    if (ports[i].present) np_port_module_label(&ports[i], label, sizeof label);
    offset += snprintf(result + offset, sizeof result - offset, "%s\n", label);
  }
  return result;
}

EMSCRIPTEN_KEEPALIVE
const char *lite_module_digest(const char *path) {
  static char digest[65];
  module_title[0] = 0;
  message[0] = 0;
  np_port_module module;
  FILE *file = fopen(path, "rb");
  bool valid = file && mod1_image_digest(file, digest) && np_port_module_read(path, &module);
  if (file) fclose(file);
  if (!valid) {
    snprintf(message, sizeof message, "Choose a valid .MOD file.");
    return "";
  }
  if (module.hardware == HARDWARE_HPIL || !strcmp(module.part, "82160A")) {
    snprintf(message, sizeof message, "HP-IL modules are unavailable in Lite.");
    return "";
  }
  if (module.hardware == HARDWARE_INFRARED) {
    snprintf(message, sizeof message, "Infrared printer modules are unavailable in Lite.");
    return "";
  }
  char *title = np_state_module_title(module.title);
  if (title) snprintf(module_title, sizeof module_title, "%s", title);
  free(title);
  return digest;
}

EMSCRIPTEN_KEEPALIVE
const char *lite_module_title(void) { return module_title; }

EMSCRIPTEN_KEEPALIVE
int lite_module_change(int port, const char *path) {
  message[0] = 0;
  if (!path || !*path)
    return np_module_remove_checked(app, port, message, sizeof message);
  return *lite_module_digest(path) &&
         np_module_install(app, path, port, message, sizeof message);
}

EMSCRIPTEN_KEEPALIVE
int lite_port_owner(int port) {
  if (plugin_module_get_by_port(app->sim, port)) return port;
  for (int bank = 0; bank < sim_get_max_rom_bank(app->sim); bank++)
    for (int page = 8 + (port - 1) * 2; page <= 9 + (port - 1) * 2; page++) {
      plugin_module_t *owner = NULL;
      if (sim_get_page_info(app->sim, bank, page, &owner, NULL, NULL) && owner)
        return plugin_module_get_port(owner);
    }
  return 0;
}

EMSCRIPTEN_KEEPALIVE
const char *lite_installed_module(int port) {
  plugin_module_t *module = plugin_module_get_by_port(app->sim, port);
  return module ? plugin_module_get_digest(module) : "";
}

EMSCRIPTEN_KEEPALIVE
int lite_install_with_dependencies(int port, const char *path, int first, const char *first_path,
                                   int second, const char *second_path) {
  if (!np_state_save(app, "/module-undo.nst")) {
    snprintf(message, sizeof message, "Could not back up the current module configuration.");
    return 0;
  }
  if (!lite_module_change(first, first_path))
    return 0;
  if ((!second || lite_module_change(second, second_path)) && lite_module_change(port, path))
    return 1;
  if (!np_state_restore(app, "/module-undo.nst"))
    snprintf(message, sizeof message, "Could not restore the previous module configuration.");
  return 0;
}

#endif

#ifndef NP_LITE_NO_PROGRAMS
EMSCRIPTEN_KEEPALIVE
unsigned lite_program_count(void) {
  np_progmem_catalog_kind kind = np_progmem_catalog_for(app);
  return kind == NP_PROGMEM_HP41_CATALOG || kind == NP_PROGMEM_HP95C_SLOTS ?
    np_progmem_catalog(app, NULL, 0) : 0;
}

EMSCRIPTEN_KEEPALIVE
const char *lite_program_names(void) {
  unsigned count = lite_program_count();
  np_program_info *items = count ? calloc(count, sizeof *items) : NULL;
  free(listing);
  listing = items ? calloc(count + 1, 65) : NULL;
  if (listing) {
    np_progmem_catalog(app, items, count);
    size_t offset = 0;
    for (unsigned i = 0; i < count; i++)
      offset += snprintf(listing + offset, (count + 1) * 65 - offset, "%s\n", items[i].name);
  }
  free(items);
  return listing ? listing : "";
}

EMSCRIPTEN_KEEPALIVE
const char *lite_program_text(int index) {
  free(listing);
  listing = NULL;
  if (index < 0) return "";
  if (np_progmem_catalog_for(app) == NP_PROGMEM_HP41_CATALOG)
    listing = np_hp41_resident_text(app, index);
  else if (np_editor_open(&editor, app, index))
    listing = np_editor_text(&editor);
  return listing ? listing : "";
}

EMSCRIPTEN_KEEPALIVE
const char *lite_program_export(int index, const char *text) {
  free(listing);
  listing = NULL;
  message[0] = 0;
  if (index >= 0) {
    if (np_editor_open(&editor, app, index))
      listing = np_editor_export_edited_text(&editor, text);
    else
      snprintf(message, sizeof message, "%s", np_editor_unread_message(&editor));
  }
  return listing ? listing : "";
}

static bool lite_new_program(const char *name, const char *text) {
  if (!np_editor_open(&editor, app, 0) || !np_editor_new_program(&editor, name))
    return false;
  if (!text[strspn(text, " \t\r\n")])
    return true;
  if (!*name)
    return np_editor_import_text(&editor, text);

  /* Keep the shared draft's global label when pasting a program body. */
  char label[48];
  snprintf(label, sizeof label, "=%s", editor.draft->row[0].mnemonic);
  return np_editor_import_text(&editor, text) &&
         ((editor.draft->count && !strcmp(editor.draft->row[0].mnemonic, label + 1)) ||
          np_editor_edit(&editor, "insert", 0, label));
}

EMSCRIPTEN_KEEPALIVE
int lite_program_apply(int index, const char *text, const char *name) {
  message[0] = 0;
  if (index >= 0 && np_progmem_catalog_for(app) == NP_PROGMEM_HP41_CATALOG)
    return np_progmem_import_catalog(app, index, text, message, sizeof message) ? index + 1 : 0;

  bool draft = index < 0 ? lite_new_program(name, text) :
    np_editor_open(&editor, app, index) && np_editor_import_text(&editor, text);
  if (!draft || !np_editor_apply(&editor, "/program-undo.nst")) {
    snprintf(message, sizeof message, "%s", editor.message);
    return 0;
  }
  return editor.index + 1;
}

EMSCRIPTEN_KEEPALIVE
int lite_library_keyin(const char *text) {
  static np_program program;
  static np_prog_report report;
  const np_prog_options options = {.clear = true, .recover = true};
  if (!np_program_parse(text, &program, message, sizeof message))
    return 0;

  /* On models that share program memory with data, let the same ROM test
     whether the listing fits the current allocation before editing the live copy. */
  if (!np_program_max_steps(app->kml->model)) {
    const char *path = "/library-check.nst";
    char kml_path[32];
    snprintf(kml_path, sizeof kml_path, "/%s.kml", app->kml->model);
    np_app *trial = np_open_for_keyboard(kml_path);
    bool copied = trial && np_state_save_sim(app->sim, path) && np_state_restore(trial, path);
    if (copied)
      np_program_load(trial, &program, &options, &report);
    np_close(trial);
    remove(path);
    if (!copied || report.status != NP_PROG_OK) {
      snprintf(message, sizeof message, "%s", copied ? report.message :
               "Could not check the available program memory.");
      return 0;
    }
  }
  int status = np_program_load(app, &program, &options, &report);
  snprintf(message, sizeof message, "%s", report.message);
  if (status != NP_PROG_OK) return 0;
  return program.step[0].program ? program.step[0].program - 'A' + 1 : 1;
}

#ifdef NP_LITE_HP41
EMSCRIPTEN_KEEPALIVE
int lite_program_delete(int index) {
  return index >= 0 && np_hp41_delete_program(app, index, message, sizeof message);
}

EMSCRIPTEN_KEEPALIVE
int lite_library_has_module(const char *name) {
  unsigned caps = np_capabilities(app);
  if (!strcasecmp(name, "82143a.mod")) return (caps & NP_CAP_PRINTER82143) != 0;
  if (!strcasecmp(name, "CARD-RDR.MOD")) return (caps & NP_CAP_HP41_CARD_READER) != 0;
  for (plugin_module_t *mod = sim_get_next_module(app->sim, NULL); mod;
       mod = sim_get_next_module(app->sim, mod)) {
    const char *path = plugin_module_get_path(mod);
    const char *base = path ? strrchr(path, '/') : NULL;
    if (path && !strcasecmp(base ? base + 1 : path, name)) return 1;
  }
  return 0;
}

EMSCRIPTEN_KEEPALIVE
int lite_library_append(const uint8_t *code, unsigned length, int size, int check) {
  if (!np_lite_hp41) return 0;
  np_hp41_room room;
  np_raw_info info;
  if (!np_hp41_probe_bytes(app, code, length, &info) || info.kind == NP_RAW_INVALID) {
    snprintf(message, sizeof message, "The library entry is not valid HP-41 program code.");
    return 0;
  }
  if (!np_hp41_room_for(app, (int)info.program_bytes, &room)) {
    snprintf(message, sizeof message, "Program memory is unavailable. Turn on the HP-41 and clear any startup message.");
    return 0;
  }
  if ((int)info.program_bytes > room.room || info.missing_registers > 0) {
    snprintf(message, sizeof message, "This program needs %zu bytes of program memory. %d bytes are free. %s",
             info.program_bytes, room.room > 0 ? room.room : 0,
             (int)info.program_bytes > room.most && !strcmp(app->kml->model, "41c") ?
                "Install an HP 82106A memory module." : "Reduce SIZE or remove a stored program.");
    return 0;
  }
  if (check && size > room.size) {
    snprintf(message, sizeof message, "The book requires SIZE %03d. Current SIZE is %03d.", size, room.size);
    return 2;
  }
  if (check) return 1;
  if (!np_hp41_import_raw_bytes(app, code, length)) {
    snprintf(message, sizeof message, "Could not add the program to memory.");
    return 0;
  }
  return (int)np_hp41_programs(app, NULL, 0);
}

#endif

#endif
