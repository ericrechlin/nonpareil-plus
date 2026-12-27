/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The one place the Qt front end meets the core (qt_bridge.h). */
#include <ctype.h>
#include "file_claim.h"
#include "qt_bridge.h"
#include <strings.h>
#include "../audio.h"
#include "../overlay.h"
#include "../paper_text.h"
#include "../paper_render.h"
#include "../back_diagram.h"
#include "../hp41_module_browser.h"
#include "../hp41_wand.h"
#include "../app.h"
#include "../face.h"
#include "../about_text.h"
#include "../program_editor.h"
#include "../user_registers.h"
#include "../skin_switch.h"
#include "../firmware.h"
#include "../panamatik.h"
#include "../win32_paste.h"
#include "../paper_render.h"
#include "../paper_text.h"
#include "../headless.h"
#include "../hp41_ports.h"
#include "../hp41_power.h"
#include "../module_info.h"
#include "../hp_docs.h"
#include "../card_library.h"
#include "../program_library.h"
#include "../program_loader.h"
#include "../debug_view.h"
#include "../register_rows.h"
#include "../debug_capricorn.h"
#include "../trace.h"
#include "../breakpoint.h"
#include "../hpil.h"
#include "../hp75_ports.h"
#include "../hp75_load.h"
#include "../hp75_load_list.h"
#include "proc_capricorn.h"
#include "../hpil_tcp.h"
#include "../hpil_serial.h"
#include "../infrared.h"
#include "../infrared_udp.h"
#include "../thermal_serial.h"
#include "../card_catalog_limits.h"
#include <dirent.h>
#include "../hp41_font.h"
#include "../hp75_screen_fonts.h"
#include "../nut_ram.h"
#include "../memory_edit.h"
#include "../flag_info.h"
#include "../program_formats.h"
#include "../program_mnemonic_catalog.h"
#include "../hp41_program.h"
#include "../firmware.h"
#include "../win32_calculators.h"
#include "../aspect_sizing.h"
#include "../icon_raster.h"
#include "../win32_ux.h"
#include "../win32_settings.h"
#include "../resample.h"
#include "../hp75_hpil.h"
#include <limits.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

_Static_assert(NPQ_EDIT_PAUSE == NP_UX_EDIT_PAUSE && NPQ_EDIT_RESET == NP_UX_EDIT_RESET &&
               NPQ_EDIT_COPY_VALUE == NP_UX_EDIT_COPY_VALUE && NPQ_EDIT_COPY_TEXT == NP_UX_EDIT_COPY_TEXT &&
               NPQ_EDIT_COPY_IMAGE == NP_UX_EDIT_COPY_IMAGE && NPQ_EDIT_PASTE == NP_UX_EDIT_PASTE &&
               NPQ_EDIT_FACTORY_RESET == NP_UX_EDIT_FACTORY_RESET, "Edit menu commands");
_Static_assert(NPQ_VIEW_ROTATE == NP_UX_VIEW_ROTATE && NPQ_VIEW_LOCK == NP_UX_VIEW_LOCK &&
               NPQ_VIEW_PROPORTIONS == NP_UX_VIEW_PROPORTIONS && NPQ_VIEW_MAGNIFY == NP_UX_VIEW_MAGNIFY &&
               NPQ_VIEW_COMPACT == NP_UX_VIEW_COMPACT && NPQ_VIEW_BACK == NP_UX_VIEW_BACK, "View menu commands");
_Static_assert(NPQ_ZOOM_IN == NP_UX_ZOOM_IN && NPQ_ZOOM_OUT == NP_UX_ZOOM_OUT && NPQ_ZOOM_DEFAULT == NP_UX_ZOOM_DEFAULT,
               "Zoom menu commands");
_Static_assert(NPQ_SEPARATOR == NP_UX_VIEW_SEPARATOR && NPQ_POPUP_SPEED == NP_UX_VIEW_POPUP_SPEED &&
               NPQ_POPUP_VARIANT == NP_UX_VIEW_POPUP_VARIANT && NPQ_POPUP_ZOOM == NP_UX_VIEW_POPUP_ZOOM &&
               NPQ_ZOOM_SIZES == NP_UX_ZOOM_SIZES && NPQ_TOOL_COUNT == NP_UX_TOOL_COUNT &&
               NPQ_TOOL_HP75_HPIL == NP_UX_HP75_HPIL && NPQ_TOOL_STACK == NP_UX_STACK, "menu codes");

_Static_assert(NPQ_EDGE_RIGHT == NP_SZ_RIGHT && NPQ_EDGE_BOTTOM == NP_SZ_BOTTOM && NPQ_EDGE_BOTTOMRIGHT == NP_SZ_BOTTOMRIGHT,
               "sizing edges");
_Static_assert(NPQ_CAP_PROGRAM_MEMORY == NP_CAP_PROGRAM_MEMORY, "capability bits");
_Static_assert(NPQ_PM_HP41 == (int)NP_PROGMEM_HP41_CATALOG && NPQ_PM_HP95C == (int)NP_PROGMEM_HP95C_SLOTS &&
               NPQ_PM_HP65 == (int)NP_PROGMEM_HP65_MEMORY, "catalog kinds");
_Static_assert(NPQ_OPT_TOP == NP_WS_TOP && NPQ_OPT_EXIT_SAVE == NP_WS_EXIT_SAVE && NPQ_OPT_MENU == NP_WS_MENU && NPQ_OPT_TITLE == NP_WS_TITLE &&
               NPQ_OPT_SINGLE == NP_WS_SINGLE && NPQ_OPT_AUTOSAVE == NP_WS_AUTOSAVE &&
               NPQ_OPT_KNOWN_RESUME == NP_WS_KNOWN_RESUME && NPQ_OPT_KNOWN_FRESH == NP_WS_KNOWN_FRESH && NPQ_OPT_SINGLE_MODEL == NP_WS_SINGLE_MODEL,
               "settings bits");

#define APP(a) ((np_app *)(a))
#define CAPP(a) ((const np_app *)(a))

bool npq_ux_menu(int menu, int index, int *command, const char **label) {
  const np_ux_menu_item *items = NULL;
  int count = 0;
  if (menu == NPQ_MENU_EDIT) { items = np_ux_edit_menu; count = NP_UX_EDIT_COUNT; }
  else if (menu == NPQ_MENU_VIEW) { items = np_ux_view_menu; count = NP_UX_VIEW_ITEMS; }
  else if (menu == NPQ_MENU_ZOOM) { items = np_ux_zoom_menu; count = NP_UX_ZOOM_MENU_ITEMS; }
  if (!items || index < 0 || index >= count) return false;
  *command = items[index].command;
  *label = items[index].label;
  return true;
}
int npq_speed_count(void) { return NP_UX_SPEED_COUNT; }
const char *npq_speed_label(int i) { return i >= 0 && i < NP_UX_SPEED_COUNT ? np_ux_speed_labels[i] : ""; }
double npq_speed_value(int i) { return i >= 0 && i < NP_UX_SPEED_COUNT ? np_ux_speed_values[i] : 1.0; }
int npq_speed_default(void) { return NP_UX_SPEED_DEFAULT; }
const char *npq_tool_label(int tool) { return tool >= 0 && tool < NP_UX_TOOL_COUNT ? np_ux_tools[tool].menu : ""; }

static np_known_calculators catalog;
size_t npq_catalog_scan(const char *root) {
  np_known_scan(root, &catalog);
  return catalog.count;
}
const npq_known *npq_catalog_item(size_t index) {
  static npq_known view;
  if (index >= catalog.count) return NULL;
  const np_known_calculator *c = &catalog.item[index];
  view = (npq_known){c->id, c->title, c->label, c->family, c->path, c->adaptive};
  return &view;
}

bool npq_catalog_menu_entry(size_t index, char *label, size_t size) {
  if (index >= catalog.count) return false;
  const np_known_calculator *item = &catalog.item[index];
  if (np_known_find(&catalog, item->id) != item) return false;   /* one entry per model: its default face */
  np_known_menu_label(item, label, size);
  return true;
}

bool npq_model_icons(const char *model, const int *sizes, int count, uint32_t *const *argb) {
  const np_known_calculator *item = model && *model ? np_known_find(&catalog, model) : NULL;
  if (!item || strcasecmp(item->id, model) || !np_known_file(item->path)) return false;
  np_app *a = np_open(item->path);
  bool ok = a && np_render(a);
  for (int i = 0; ok && i < count; i++) ok = np_icon_fit(a->pixels, a->width, a->height, sizes[i], argb[i]);
  if (a) np_close(a);
  return ok;
}

bool npq_keep_proportions(bool adaptive, bool keep_setting, bool ctrl) {
  return np_keep_proportions(adaptive, keep_setting, ctrl);
}

bool npq_aspect_fit(int edge, long *width, long *height, long frame_w, long frame_h, long content_w,
                    long content_h, long min_w, long min_h) {
  np_sizing_rect r = {0, 0, *width, *height};
  if (!np_aspect_sizing_snap(edge, &r, frame_w, frame_h, 0, content_w, content_h, min_w, min_h, 0)) return false;
  *width = r.right - r.left;
  *height = r.bottom - r.top;
  return true;
}

npq_app *npq_open(const char *kml_path) {
  np_app *a = np_open(kml_path);
  if (a) {
    np_known_firmware_faces(&catalog, a);
    np_render(a);
  }
  return (npq_app *)a;
}
const char *npq_open_error(void) { return np_open_error(); }
void npq_close(npq_app *a) { if (a) np_close(APP(a)); }
int npq_width(const npq_app *a) { return CAPP(a)->width; }
int npq_height(const npq_app *a) { return CAPP(a)->height; }
const uint32_t *npq_pixels(const npq_app *a) { return CAPP(a)->pixels; }
bool npq_adaptive(const npq_app *a) { return np_is_adaptive(CAPP(a)); }
bool npq_fit(npq_app *a, int width, int height) {
  if (!np_is_adaptive(APP(a)) || width < 1 || height < 1) return false;
  return np_set_render_size_fitted(APP(a), width, height);
}
bool npq_fit_stretched(npq_app *a, int width, int height) {
  if (!np_is_adaptive(APP(a)) || width < 1 || height < 1) return false;
  return np_set_render_size(APP(a), width, height);
}
bool npq_draw(npq_app *a) { return np_needs_draw(APP(a)) && np_render(APP(a)); }
const char *npq_model(const npq_app *a) { return np_active_model(CAPP(a)); }
const char *npq_loaded_model(const npq_app *a) { return CAPP(a)->kml->model; }
const char *npq_display_text(npq_app *a) { const char *t = np_display_text(APP(a)); return t ? t : ""; }
int npq_display_value(npq_app *a, char *out, size_t size) { return a ? (int)np_display_value(APP(a), out, size) : -1; }
unsigned npq_capabilities(npq_app *a) { return np_capabilities(APP(a)); }
void npq_audio_unmute(void) { np_audio_mute(false); }
void npq_audio_silence(void) { np_audio_silence(); }
void npq_audio_render(int16_t *samples, size_t frames, unsigned rate) { np_audio_render(samples, frames, rate); }

bool npq_beep_supported(npq_app *a) { return a && np_beep_supported(APP(a)); }
bool npq_is_hp75(const npq_app *a) { return np_is_hp75(CAPP(a)); }

void npq_tick(npq_app *a, double seconds) { np_tick(APP(a), seconds); }
void npq_pointer(npq_app *a, int x, int y, bool down) { np_pointer(APP(a), x, y, down); }
void npq_input_time(npq_app *a, double ms) { np_input_time(APP(a), ms / 1000); }
void npq_key(npq_app *a, int source, int host, bool down) { np_key_identity(APP(a), source, host, down); }
void npq_key_release(npq_app *a, int source) {
  if (np_has_rollover(APP(a))) np_key_identity(APP(a), source, 0, false);
  else np_release(APP(a));
}
bool npq_set_speed(npq_app *a, double ratio) { return np_set_speed(APP(a), ratio); }
double npq_speed(const npq_app *a) { return a ? CAPP(a)->speed_ratio : 0; }
void npq_reset(npq_app *a) {
  if (np_has_rollover(APP(a))) np_release(APP(a));
  sim_reset(APP(a)->sim);
}
bool npq_pause(npq_app *a) {
  bool paused = sim_running(APP(a)->sim);
  if (paused) { np_release(APP(a)); sim_stop(APP(a)->sim); }
  else sim_debug_resume(APP(a)->sim);
  return paused;
}
bool npq_paused(const npq_app *a) { return !sim_running(CAPP(a)->sim); }

npq_claim *npq_claim_keeper(const char *model) {
  char name[96];
  snprintf(name, sizeof name, "keeper:%s", model);
  return np_claim_name(name);
}
void npq_claim_release(npq_claim *claim) { np_claim_release(claim); }
bool npq_state_save(npq_app *a, const char *path) { np_release(APP(a)); return np_state_save(APP(a), path); }
bool npq_state_restore(npq_app *a, const char *path) {
  return npq_state_restore_copy(a, path, path);
}
bool npq_state_restore_copy(npq_app *a, const char *copy, const char *original) {
  const bool ok = np_state_restore_copy(APP(a), copy, original);
  if (ok) np_set_saved(APP(a));
  return ok;
}
bool npq_changed(const npq_app *a) { return np_changed(CAPP(a)); }
void npq_set_unchanged(npq_app *a) { np_set_changed(APP(a), false); }
void npq_set_saved(npq_app *a) { np_set_saved(APP(a)); }
bool npq_used(const npq_app *a) { return np_used(CAPP(a)); }
bool npq_blank(const npq_app *a) { return np_blank(CAPP(a)); }
const char *npq_state_notice(void) { const char *t = np_state_notice(); return t ? t : ""; }
bool npq_state_calculator(const char *state_path, char *kml, size_t size) {
  char name[64];
  if (!np_firmware_named_by_state(state_path, name, sizeof name)) return false;
  for (;;) {   /* "15c", or a model's other firmware: "15c-192" */
    const np_known_calculator *item = np_known_find(&catalog, name);
    if (item && !strcasecmp(item->id, name)) return snprintf(kml, size, "%s", item->path) < (int)size;
    char *dash = strrchr(name, '-');
    if (!dash) return false;
    *dash = 0;
  }
}

size_t npq_keyboard_help(npq_app *a, char *text, size_t size) {
  size_t used = np_keyboard_intro(APP(a), np_get_keymap_scheme(), text, size);
  if (used < size) used += np_keyboard_help(APP(a), np_get_keymap_scheme(), text + used, size - used);
  return used;
}
bool npq_keymap_labels_available(const npq_app *a) { return np_has_keymap_labels(CAPP(a)); }
bool npq_keymap_labels(const npq_app *a) { return np_keymap_labels(CAPP(a)); }
void npq_set_keymap_labels(npq_app *a, bool on) { np_set_keymap_labels(APP(a), on); }

bool npq_magnify(const npq_app *a) { return np_magnify(CAPP(a)); }
void npq_set_magnify(npq_app *a, bool on) { np_set_magnify(APP(a), on); }
void npq_set_magnify_orientation(npq_app *a, char orientation, bool on) { np_set_magnify_orientation(APP(a), orientation, on); }
bool npq_has_compact(const npq_app *a) { return np_has_compact(CAPP(a)); }
bool npq_compact(const npq_app *a) { return np_compact(CAPP(a)); }
void npq_set_compact(npq_app *a, bool on) { np_set_compact(APP(a), on); }

bool npq_option_label(unsigned bit, const char **label) {
  for (size_t i = 0; i < sizeof np_ws_options / sizeof np_ws_options[0]; i++)
    if (np_ws_options[i].bit == bit) { *label = np_ws_options[i].label; return true; }
  return false;
}

/* ---- Program Memory ---- */
#define ED(p) ((np_program_editor *)(p))
#define CED(p) ((const np_program_editor *)(p))
bool npq_has_capability(npq_app *a, unsigned capability) { return np_capabilities(APP(a)) & capability; }
npq_pm *npq_pm_create(void) { return (npq_pm *)calloc(1, sizeof(np_program_editor)); }
void npq_pm_reset(npq_pm *p) { np_editor_close(ED(p)); }
void npq_pm_destroy(npq_pm *p) { if (p) { np_editor_close(ED(p)); free(p); } }
int npq_pm_kind(const npq_app *a) { return (int)np_progmem_catalog_for(CAPP(a)); }
size_t npq_pm_catalog(npq_app *a, char *labels, size_t each, size_t capacity) {
  size_t count = np_progmem_catalog(APP(a), NULL, 0);
  if (!labels || !count) return count;
  np_program_info *entries = malloc(count * sizeof *entries);
  if (!entries) return 0;
  np_progmem_catalog(APP(a), entries, count);
  for (size_t i = 0; i < count && i < capacity; i++) {
    if (entries[i].bytes) snprintf(labels + i * each, each, "%s (%zu bytes)", entries[i].name, entries[i].bytes);
    else snprintf(labels + i * each, each, "%s", entries[i].name);
  }
  free(entries);
  return count;
}
bool npq_pm_open(npq_pm *p, npq_app *a, int index) { return np_editor_open(ED(p), APP(a), index); }
const char *npq_pm_message(const npq_pm *p) { return CED(p)->message; }
const char *npq_pm_errors(const npq_pm *p) { return np_editor_errors(CED(p)); }
int npq_pm_index(const npq_pm *p) { return np_editor_draft_index(CED(p)); }
int npq_pm_rows(const npq_pm *p) { return CED(p)->draft ? CED(p)->draft->count : 0; }
const char *npq_pm_row_number(const npq_pm *p, int row) {
  static char number[24];
  np_editor_step_number(CED(p), row, number, sizeof number);
  return number;
}
const char *npq_pm_row_codes(const npq_pm *p, int row) {
  return CED(p)->draft && row >= 0 && row < CED(p)->draft->count ? CED(p)->draft->row[row].codes : "";
}
const char *npq_pm_row_label(const npq_pm *p, int row) {
  static char shifted[96];
  const np_program_editor *e = CED(p);
  if (!e->draft || row < 0 || row >= e->draft->count) return "";
  /* The HP-55's shift keys are steps of their own: the step after one is named with it. */
  if (!strcmp(e->model, "55") && row > 0) {
    const char *before = e->draft->row[row - 1].codes;
    if ((!strcmp(before, "31") || !strcmp(before, "32")) &&
        np_progmem_hp55_shift_label(e->draft->row[row].codes, before, shifted, sizeof shifted))
      return shifted;
  }
  return e->draft->row[row].mnemonic;
}
int npq_pm_choices(const npq_pm *p) { return CED(p)->choices.count; }
const char *npq_pm_choice_codes(const npq_pm *p, int i) { return CED(p)->choices.row[i].codes; }
const char *npq_pm_choice_label(const npq_pm *p, int i) { return CED(p)->choices.row[i].mnemonic; }
bool npq_pm_edit(npq_pm *p, const char *action, int row, const char *value) {
  return np_editor_edit(ED(p), action, row, value);
}
bool npq_pm_history(npq_pm *p, bool redo) { return np_editor_history(ED(p), redo); }
bool npq_pm_has_edits(const npq_pm *p) { return np_editor_has_edits(CED(p)); }
const char *npq_pm_history_label(const npq_pm *p, bool redo) { return np_editor_action(CED(p), redo); }
bool npq_pm_apply(npq_pm *p, const char *snapshot_path) { return np_editor_apply(ED(p), snapshot_path); }
bool npq_pm_snapshot_retained(const npq_pm *p) { return CED(p)->snapshot_retained; }
const char *npq_pm_new_name(const npq_pm *p) { return np_editor_new_name(CED(p)); }
bool npq_pm_new_program(npq_pm *p, const char *name) { return np_editor_new_program(ED(p), name); }
bool npq_pm_import(npq_pm *p, const char *text) { return np_editor_import(ED(p), text); }
bool npq_pm_convert(npq_pm *p, const char *text) { return np_editor_convert(ED(p), text); }
char *npq_pm_text(const npq_pm *p) { return np_editor_text(CED(p)); }
char *npq_pm_export_file(const npq_pm *p) { return np_editor_export_file(CED(p)); }
char *npq_pm_export_as(npq_pm *p, const char *format) { return np_editor_export_as(ED(p), format); }
char *npq_pm_export_edited_as(npq_pm *p, const char *format, const char *text) {
  return np_editor_export_edited_as(ED(p), format, text);
}
char *npq_pm_export_edited_text(npq_pm *p, const char *text) { return np_editor_export_edited_text(ED(p), text); }
const char *npq_pm_unread_message(const npq_pm *p) { return np_editor_unread_message(CED(p)); }
void npq_free(void *p) { free(p); }
int npq_pm_formats(npq_app *a, npq_format *out, int capacity) {
  np_program_format list[NP_PROGRAM_FORMATS];
  int count = np_program_formats(np_firmware_listing_model(APP(a)), list);
  for (int i = 0; i < count && i < capacity; i++)
    out[i] = (npq_format){list[i].id, list[i].label, list[i].extension, list[i].utf16};
  return count < capacity ? count : capacity;
}
char *npq_listing_decode(const void *bytes, size_t length, char *error, size_t size) {
  return np_listing_decode(bytes, length, error, size);
}
bool npq_hp41_import_raw(npq_app *a, const unsigned char *code, size_t length, char *message, size_t size) {
  return np_hp41_import_raw_report(APP(a), code, length, message, size);
}
size_t npq_hp41_program_bytes(npq_app *a, size_t index, unsigned char *out, size_t capacity) {
  np_release(APP(a));
  return np_hp41_program_bytes(APP(a), index, out, capacity);
}
size_t npq_hp41_all_program_bytes(npq_app *a, unsigned char *out, size_t capacity) {
  np_release(APP(a));
  return np_hp41_all_program_bytes(APP(a), out, capacity);
}

/* ---- Stack and Registers ---- */
char *npq_reg_fields(npq_app *a) { return np_register_fields(APP(a)); }
char *npq_reg_writable(npq_app *a) { return np_register_writable(APP(a)); }
bool npq_reg_set(npq_app *a, char kind, const char *label, const char *text, char *message, size_t size) {
  return np_register_set(APP(a), kind, label, text, message, size);
}
char *npq_reg_clipboard(npq_app *a) { return np_register_clipboard(APP(a)); }
bool npq_flag_tip(npq_app *a, const char *label, char *purpose, size_t size) {
  np_flag_info info;
  if (!np_flag_describe(APP(a), np_flag_number(label), &info)) return false;
  snprintf(purpose, size, "%s", info.purpose);
  return true;
}
bool npq_flag_question(npq_app *a, const char *label, bool set, char *question, size_t size) {
  return np_flag_question(APP(a), np_flag_number(label), set, question, size);
}
bool npq_is_hp75_calculator(const npq_app *a) { return np_is_hp75(CAPP(a)); }

/* ---- pointer feel ---- */
bool npq_hover_control(npq_app *a, int x, int y) {
  const np_app *app = CAPP(a);
  return app && app->kml && np_cursor_hand(APP(a), x, y, 0, 0, app->width, app->height, false);
}
bool npq_skin_control(npq_app *a, int x, int y) { return APP(a)->kml && np_skin_control(APP(a)->kml, x, y); }
bool npq_skin_drag(npq_app *a, int x, int y) { return APP(a)->kml && np_skin_drag(APP(a)->kml, x, y); }
void npq_pointer_move(npq_app *a, int x, int y) { np_pointer_move(APP(a), 0, x, y); }
void npq_pointer_release(npq_app *a) {
  if (np_has_rollover(APP(a))) np_pointer_id(APP(a), 0, 0, 0, false);
  else np_release(APP(a));
}
size_t npq_about_windows(char *text, size_t size) { return np_about_windows(text, size); }
int npq_power_switch_at(npq_app *a, int x, int y) { return np_power_switch_at(APP(a), x, y); }
bool npq_switch_position(npq_app *a, int index, int *position) {
  uint8_t value = 0;
  if (!sim_get_switch(APP(a)->sim, (unsigned)index, &value)) return false;
  *position = value;
  return true;
}
bool npq_switch_rect(npq_app *a, int index, int *x, int *y, int *w, int *h) {
  const kml_t *k = APP(a)->kml;
  if (!k || index < 0 || index >= KML_MAX_SWITCH || !k->kswitch[index]) return false;
  const kml_switch_t *sw = k->kswitch[index];
  *x = sw->offset.x; *y = sw->offset.y; *w = sw->size.width; *h = sw->size.height;
  return true;
}
int npq_key_centers(npq_app *a, int *x, int *y, int cap) {
  const kml_t *k = a ? APP(a)->kml : NULL;
  int n = 0;
  if (!k || !x || !y || cap <= 0) return 0;
  for (unsigned i = 0; i < KML_MAX_BUTTON && n < cap; i++) {
    const kml_button_t *b = k->button[i];
    if (!b || b->virtual || k->paper_button_slot == (int)i + 1 || b->size.width <= 0 || b->size.height <= 0)
      continue;
    x[n] = b->offset.x + b->size.width / 2;
    y[n] = b->offset.y + b->size.height / 2;
    n++;
  }
  return n;
}
/* ---- skins and orientation ---- */
void npq_catalog_pacs(const char *folder) { np_known_pacs(folder, &catalog); }
size_t npq_catalog_count(void) { return catalog.count; }

bool npq_same_file(const char *a, const char *b) { return np_same_file(a, b); }
bool npq_same_path(const char *a, const char *b) {
  char x[PATH_MAX], y[PATH_MAX];
  if (!realpath(a, x)) snprintf(x, sizeof x, "%s", a);
  if (!realpath(b, y)) snprintf(y, sizeof y, "%s", b);
  return !strcmp(x, y);
}
void npq_recent_name(const char *path, char *out, size_t size) {
  for (unsigned i = 0; i < catalog.count; i++) {
    const np_known_calculator *item = &catalog.item[i];
    if (!item->title[0] || !npq_same_path(item->path, path)) continue;
    const char *face = item->pac_title[0] ? item->pac_title : item->label;
    if (*face && strcasecmp(face, "Default")) snprintf(out, size, "%s%s (%s)", np_model_title_prefix(item->title), item->title, face);
    else snprintf(out, size, "%s%s", np_model_title_prefix(item->title), item->title);
    return;
  }
  const char *base = strrchr(path, '/');
  snprintf(out, size, "%s", base ? base + 1 : path);
}
static const char *current_pack(const np_app *a, const char *current_skin) {
  for (unsigned i = 0; a && a->kml && i < catalog.count; i++) {
    const np_known_calculator *item = &catalog.item[i];
    if (item->pac[0] && !strcmp(item->id, a->kml->model) && npq_same_path(item->path, current_skin)) return item->pac;
  }
  return "";
}
static int variant_count(const np_app *a, const char *pack) {
  int n = 0;
  for (unsigned i = 0; a && i < catalog.count; i++) {
    const np_known_calculator *v = &catalog.item[i];
    if (strcmp(v->id, a->kml->model) || strcmp(v->pac, pack)) continue;
    if (*pack ? v->pac_variant[0] != 0 : np_known_kind_of(v) == NP_KNOWN_SKIN) n++;
  }
  return n;
}
/* The menus' rule is the Windows front end's (appearance_refresh in win32.c). */
size_t npq_skin_choices(npq_app *an, const char *current_skin, bool select_menu, npq_skin_choice *out, size_t capacity) {
  const np_app *a = CAPP(an);
  size_t n = 0;
  if (!a || !a->kml) return 0;
  const np_known_calculator *standard = np_known_find(&catalog, a->kml->model);
  const char *pack = current_pack(a, current_skin);
  for (unsigned i = 0; i < catalog.count && n < capacity; i++) {
    const np_known_calculator *v = &catalog.item[i];
    if (strcmp(v->id, a->kml->model)) continue;
    const bool base = v == standard;
    const char *name = v->label[0] ? v->label : v->title;
    bool checked = npq_same_path(current_skin, v->path);
    char caption[384];
    if (select_menu) {
      if ((!base && !v->pac[0]) || v->pac_variant[0]) continue;
      if (base) { name = "Default"; checked = !*pack; }
      else {
        if (v->pac_title[0]) name = v->pac_title;
        checked = !strcmp(v->pac, pack);
      }
      const int count = variant_count(a, v->pac);
      char variants[32] = "";
      if (count) snprintf(variants, sizeof variants, ", %d Variants", count + 1);
      snprintf(caption, sizeof caption, "%s (%s, %s%s)", name, v->adaptive ? "Adaptive" : "Bitmap",
               v->rotates ? "Follows Rotation" : v->orientation == KML_ORIENTATION_HORIZONTAL ? "Horizontal" : "Vertical", variants);
      name = caption;
    } else {
      if (strcmp(v->pac, pack) || (!base && np_known_kind_of(v) != NP_KNOWN_SKIN)) continue;
      if (*pack && !v->pac_variant[0] && !v->label[0]) name = "Default";
    }
    snprintf(out[n].caption, sizeof out[n].caption, "%s", name);
    snprintf(out[n].path, sizeof out[n].path, "%s", v->path);
    out[n].checked = checked;
    out[n].base = base;
    n++;
  }
  return n;
}
bool npq_select_skin(npq_app *a, const char *kml, char *error, size_t size) { return np_select_skin(APP(a), kml, error, size); }
bool npq_skin_folder(const char *kml, char *folder, size_t size) {
  for (unsigned i = 0; i < catalog.count; i++) {
    const np_known_calculator *item = &catalog.item[i];
    if (!npq_same_path(item->path, kml)) continue;
    if (item->pac[0]) { np_known_pac_skin_name(item, folder, size); return true; }
    const char *end = strrchr(item->path, '/'), *start = end;
    if (!end) return false;
    while (start > item->path && start[-1] != '/') start--;
    snprintf(folder, size, "%.*s", (int)(end - start), start);
    return true;
  }
  return false;
}
bool npq_variant_path(const char *model, const char *folder, char *kml, size_t size) {
  const np_known_calculator *item = np_known_folder(&catalog, folder);
  if (!item || strcmp(item->id, model) || np_known_kind_of(item) != NP_KNOWN_SKIN) return false;
  snprintf(kml, size, "%s", item->path);
  return true;
}
bool npq_default_skin(const char *model, char *kml, size_t size) {
  const np_known_calculator *item = np_known_find(&catalog, model);
  if (!item) return false;
  snprintf(kml, size, "%s", item->path);
  return true;
}
bool npq_has_two_orientations(const npq_app *a) { return np_has_two_orientations(CAPP(a)); }
bool npq_has_alt_face(const npq_app *a) { return np_is_adaptive(CAPP(a)) && CAPP(a)->face_alt; }
bool npq_alt_design_size(const npq_app *a, int *width, int *height) {
  if (!npq_has_alt_face(a)) return false;
  *width = np_face_design_width(CAPP(a)->face_alt);
  *height = np_face_design_height(CAPP(a)->face_alt);
  return true;
}
bool npq_shown_design_size(const npq_app *a, int *width, int *height) {
  if (!CAPP(a)->face) return false;
  *width = np_face_design_width(CAPP(a)->face);
  *height = np_face_design_height(CAPP(a)->face);
  return *width > 0 && *height > 0;
}
char npq_orientation_lock(const npq_app *a) { return np_orientation_lock(CAPP(a)); }
char npq_shown_orientation(const npq_app *a) { return np_shown_orientation(CAPP(a)); }
void npq_set_orientation_lock(npq_app *a, char lock) { np_set_orientation_lock(APP(a), lock); }
bool npq_show_locked_face(npq_app *a) { return np_show_locked_face(APP(a)); }
bool npq_show_orientation(npq_app *a, char orientation) { return np_show_orientation(APP(a), orientation); }
bool npq_paired_orientation(npq_app *an, const char *current_skin, char *kml, size_t size) {
  np_app *a = APP(an);
  char root[4096];
  snprintf(root, sizeof root, "%s", current_skin);
  for (int up = 0; up < 2; up++) { char *slash = strrchr(root, '/'); if (slash) *slash = 0; }
  kml_orientation_t orientation = a->kml->orientation;
  if (!orientation) orientation = a->width >= a->height ? KML_ORIENTATION_HORIZONTAL : KML_ORIENTATION_VERTICAL;
  return root[0] && np_known_pair(root, a->kml->model, orientation, kml, size);
}

/* ---- firmware, Factory Reset and Paste ---- */
int npq_firmware_count(npq_app *a) { return np_firmware_count(APP(a)); }
const char *npq_firmware_name(npq_app *a, int i) { return np_firmware_name(APP(a), i); }
const char *npq_firmware_label(npq_app *a, int i) { return np_firmware_label(APP(a), i); }
const char *npq_firmware_current(npq_app *a) { return np_firmware_current(APP(a)); }
const char *npq_firmware_label_of(const char *name) { return np_firmware_label_of(name); }
bool npq_firmware_select(npq_app *a, const char *name) { return np_firmware_select(APP(a), name); }
bool npq_lp_present(npq_app *a) { return APP(a)->sim && np_lp_present(APP(a)->sim); }
bool npq_lp_keep_awake(void) { return np_lp_keep_awake(); }
void npq_lp_set_keep_awake(bool on) { np_lp_set_keep_awake(on); }
bool npq_lp_guise(void) { return np_lp_guise(); }
void npq_lp_set_guise(bool on) { np_set_lp_guise(on); }
bool npq_lp_guise_update(npq_app *a) { return np_lp_guise_update(APP(a)); }
bool npq_factory_reset(npq_app *a, const char *path) { return np_factory_reset(APP(a), path); }
bool npq_known_model(const char *model) { return np_known_id(model); }

struct npq_paste { np_win_paste p; };
size_t npq_paste_max_text(void) { return NP_PASTE_MAX_TEXT; }
npq_paste *npq_paste_begin(npq_app *a, const char *text, uint64_t now, char *error, size_t size) {
  npq_paste *q = calloc(1, sizeof *q);
  if (!q) { snprintf(error, size, "Out of memory."); return NULL; }
  if (!np_wp_begin(&q->p, APP(a), text, 1, now, error, size)) { free(q); return NULL; }
  return q;
}
int npq_paste_tick(npq_paste *q, npq_app *a, uint64_t now) { return np_wp_tick(&q->p, APP(a), 1, now); }
void npq_paste_cancel(npq_paste *q, npq_app *a, const char *reason) { np_wp_cancel(&q->p, APP(a), reason); }
const char *npq_paste_reason(const npq_paste *q) { return q->p.reason; }
void npq_paste_free(npq_paste *q) { free(q); }

size_t npq_model_title(const npq_app *a, char *out, size_t size) {
  if (!size) return 0;
  out[0] = 0;
  if (!a || !CAPP(a)->kml) return 0;
  const char *title = CAPP(a)->kml->title;
  if (!title || !*title) title = CAPP(a)->kml->model;
  if (!title) return 0;
  return (size_t)snprintf(out, size, "%s%s", np_model_title_prefix(title), title);
}
/* ---- HP-41 files ---- */
_Static_assert(NPQ_CAP_HP41 == NP_CAP_HP41 && NPQ_CAP_CARD == NP_CAP_CARD && NPQ_CAP_PRINTER == NP_CAP_PRINTER &&
               NPQ_CAP_HPIL == NP_CAP_HPIL && NPQ_CAP_INFRARED == NP_CAP_INFRARED &&
               NPQ_CAP_PRINTER82143 == NP_CAP_PRINTER82143 && NPQ_CAP_MEMORY == NP_CAP_MEMORY &&
               NPQ_CAP_HP41_WAND == NP_CAP_HP41_WAND && NPQ_CAP_HP41_CARD_READER == NP_CAP_HP41_CARD_READER && NPQ_CAP_PROGRAM_LIBRARY == NP_CAP_PROGRAM_LIBRARY &&
               NPQ_CAP_PAPER_TEXT == NP_CAP_PAPER_TEXT && NPQ_CAP_NUT_RAM == NP_CAP_NUT_RAM && NPQ_CAP_HP75 == NP_CAP_HP75 && NPQ_CAP_HP75_LARGE_SCREEN == NP_CAP_HP75_LARGE_SCREEN,
               "the bridge's capability numbers are the core's");
bool npq_hp41_new(npq_app *a, bool remove_modules) { return np_hp41_new(APP(a), remove_modules); }
bool npq_hp41_export_lod(npq_app *a, const char *path) { return np_hp41_export_lod(APP(a), path); }
bool npq_hp41_import_lod(npq_app *a, const char *path) { return np_hp41_import_lod(APP(a), path); }
const char *npq_hp41_lod_error(void) { return np_hp41_lod_error(); }
bool npq_hp41_import_dump(npq_app *a, const char *path) { return np_hp41_import_dump(APP(a), path); }
bool npq_hp41_export_dump(npq_app *a, const char *path) { return np_hp41_export_dump(APP(a), path); }

/* ---- the printer's paper ---- */
unsigned npq_paper_lines(const npq_app *a) { return CAPP(a)->paper_lines; }
unsigned npq_paper_revision(const npq_app *a) { return CAPP(a)->paper_revision; }
static int paper_edge(int dots, int width) { return (int)(((int64_t)dots * width + NP_PAPER_WIDTH / 2) / NP_PAPER_WIDTH); }
int npq_paper_roll_pixels(unsigned lines, int width) { return paper_edge(np_paper_tape_rows(lines), width); }
int npq_paper_line_pixels(int width) { return paper_edge(NP_PAPER_SLOT_ROWS, width); }
void npq_paper_render(npq_app *an, int width, int scroll, int height, uint32_t *out, bool blue) {
  const np_app *a = CAPP(an);
  const uint32_t ink = blue ? 0xff000000u | NP_PAPER_BLUE_RGB : 0xff000000u;
  for (size_t i = 0; i < (size_t)width * height; i++) out[i] = 0xffffffffu;
  if (!a || !a->paper) return;
  for (unsigned l = 0; l < a->paper_lines; l++) {
    const int row = np_paper_line_row(l) + NP_PAPER_FEED_ROWS;
    if (paper_edge(row + NP_PAPER_INK_ROWS, width) <= scroll) continue;
    if (paper_edge(row, width) - scroll >= height) break;
    for (int x = 0; x < NP_PAPER_WIDTH; x++)
      for (int y = 0; y < NP_PAPER_INK_ROWS; y++) {
        if (!(a->paper[l * NP_PAPER_WIDTH + x] & (1u << y))) continue;
        const int x0 = paper_edge(x, width), x1 = paper_edge(x + 1, width);
        int y0 = paper_edge(row + y, width) - scroll, y1 = paper_edge(row + y + 1, width) - scroll;
        if (y0 < 0) y0 = 0;
        if (y1 > height) y1 = height;
        for (int yy = y0; yy < y1; yy++)
          for (int xx = x0; xx < x1 && xx < width; xx++) out[(size_t)yy * width + xx] = ink;
      }
  }
}
char *npq_paper_text(npq_app *a, size_t *length) { return np_paper_text(CAPP(a), "\n", length); }
bool npq_paper_save_png(npq_app *a, const char *path, bool blue) {
#ifdef NP_PNG_ENCODER
  return np_paper_save_png(APP(a), path, blue);
#else
  (void)a; (void)path; (void)blue;
  return false;
#endif
}
bool npq_paper_save_pbm(npq_app *a, const char *path) { return np_paper_save(APP(a), path); }
void npq_paper_clear(npq_app *a) { np_paper_clear(APP(a)); }
int npq_printer_mode(npq_app *a, int change) { return np_printer_mode(APP(a), change); }
bool npq_paper_file(npq_app *a, const char *path, bool save) { return np_paper_file(APP(a), path, save); }
bool npq_has_paper(const npq_app *a) { return a && CAPP(a)->paper; }

/* ---- HP-41 modules ---- */
bool npq_module_ports(npq_app *a, npq_port out[4]) {
  np_port_module ports[4];
  if (!np_ports_current(APP(a), ports)) return false;
  for (int i = 0; i < 4; i++) {
    out[i].present = ports[i].present;
    np_port_module_label(&ports[i], out[i].label, sizeof out[i].label);
    snprintf(out[i].part, sizeof out[i].part, "%s", ports[i].part);
  }
  return true;
}
static bool module_path(const char *root, const np_standard_module *m, char *out, size_t size) {
  snprintf(out, size, "%s/../modules/%s", root, m->file);
  if (np_known_file(out)) return true;
  snprintf(out, size, "%s/modules/%s", root, m->file);
  return np_known_file(out);
}
size_t npq_module_choices(npq_app *a, const char *root, int port, const char *recents, const char *pending_file,
                          npq_module_choice *out, size_t capacity) {
  np_port_module ports[4];
  if (!a || port < 1 || port > 4 || !np_ports_current(APP(a), ports)) return 0;
  const np_hp41_model model = np_hp41_model_of(APP(a)->kml->model);
  int menu[128];
  size_t count = np_module_menu(&ports[port - 1], recents ? recents : "", menu, 127);
  int pending = -1;
  for (unsigned i = 0; pending_file && *pending_file && i < np_standard_module_count; i++)
    if (!strcasecmp(np_standard_modules[i].file, pending_file)) pending = (int)i;
  bool listed = false;
  for (size_t k = 0; k < count; k++) listed |= menu[k] == pending;
  if (pending >= 0 && !listed) menu[count++] = pending;
  size_t n = 0;
  for (size_t k = 0; k < count && n < capacity; k++) {
    const int i = menu[k];
    if (i == NP_MODULE_MENU_IN_PORT) {
      np_port_module_label(&ports[port - 1], out[n].label, sizeof out[n].label);
      snprintf(out[n].path, sizeof out[n].path, "*inport");
      out[n].here = true; out[n].accepted = true; out[n].why[0] = 0;
      n++;
      continue;
    }
    char path[4096];
    np_port_module candidate;
    if (!module_path(root, &np_standard_modules[i], path, sizeof path) || !np_port_module_cached(path, &candidate)) continue;
    const bool here = ports[port - 1].present && np_same_module(&ports[port - 1], &candidate);
    if (here && np_module_infos[i].hp) continue;   /* HP's module already there */
    const bool accepted = np_port_accepts(model, ports, port, &candidate, NULL, 0);
    /* A conflicting peripheral stays so Load can say why; so does a module just picked in the browser. */
    if (!here && i != pending && !accepted && !np_ports_peripheral_conflict(ports, &candidate, port, NULL, 0)) continue;
    np_port_module_label(&candidate, out[n].label, sizeof out[n].label);
    snprintf(out[n].path, sizeof out[n].path, "%s", path);
    out[n].here = here;
    out[n].accepted = accepted;
    out[n].why[0] = 0;
    n++;
  }
  return n;
}
size_t npq_module_recents_add(npq_app *a, const char *path, const char *in, char *out, size_t size) {
  np_port_module candidate;
  const int index = a && np_port_module_cached(path, &candidate) ? np_standard_module_index(&candidate) : -1;
  if (index < 0) { snprintf(out, size, "%s", in ? in : ""); return strlen(out); }
  return np_module_recents_add(in ? in : "", np_standard_modules[index].file, out, size);
}
void npq_module_recents_file(const char *file, const char *in, char *out, size_t size) {
  np_module_recents_add(in ? in : "", file, out, size);
}
size_t npq_module_catalog_count(void) { return np_module_info_count; }
bool npq_module_catalog_row(size_t i, npq_module_info_row *out) {
  if (i >= np_module_info_count) return false;
  const np_module_info *m = &np_module_infos[i];
  snprintf(out->name, sizeof out->name, "%s", m->name);
  snprintf(out->file, sizeof out->file, "%s", m->file);
  snprintf(out->author, sizeof out->author, "%s", m->author);
  np_module_description_short(m->description, 70, out->description, sizeof out->description);
  out->hp = m->hp;
  out->available = m->available;
  return true;
}
bool npq_module_catalog_shows(size_t i, int filter, const char *search) {
  return np_module_browser_shows((unsigned)i, (np_module_filter)filter, search);
}
size_t npq_module_catalog_details(size_t i, char *out, size_t size) { return np_module_details((unsigned)i, out, size); }
bool npq_module_install(npq_app *a, const char *path, int port, char *why, size_t size) { return np_module_install(APP(a), path, port, why, size); }
bool npq_module_remove(npq_app *a, int port, char *why, size_t size) { return np_module_remove_checked(APP(a), port, why, size); }
bool npq_module_move_to(npq_app *a, int from, int to, char *why, size_t size) { return np_module_move_to(APP(a), from, to, why, size); }
/* The question before a change of modules, as on Windows: what the change loses. False with the refusal in text when the
   port rules do not allow it; true with the question, or with an empty text when nothing is replaced and nothing is lost. */
bool npq_module_question(npq_app *an, int op, int port, int to, const char *path, char *text, size_t size) {
  np_app *a = APP(an);
  char loss[700] = "", label[96] = "";
  if (size) *text = 0;
  if (!a || !a->sim) { snprintf(text, size, "No calculator."); return false; }
  if (op == NPQ_MODULE_INSTALL) {
    np_port_module candidate;
    if (!path || !np_port_module_read(path, &candidate)) {
      snprintf(text, size, "This file is not an HP-41 module (MOD1 or MOD2).");
      return false;
    }
    np_port_module_label(&candidate, label, sizeof label);
  }
  if (!np_module_change_preview(a, op == NPQ_MODULE_INSTALL ? NP_MODULE_INSTALL : op == NPQ_MODULE_REMOVE ? NP_MODULE_REMOVE : NP_MODULE_MOVE,
                                port, to, op == NPQ_MODULE_INSTALL ? path : NULL, loss, sizeof loss)) {
    snprintf(text, size, "%s", loss);
    return false;
  }
  const char *tail = "The calculator is turned off for the change and on again, as on a real HP-41.";
  if (op == NPQ_MODULE_INSTALL) {
    const bool replacing = plugin_module_get_by_port(a->sim, port) != NULL;
    if (!replacing && !strcmp(loss, "Nothing in memory is lost.")) return true;
    if (replacing) snprintf(text, size, "Replace the module in port %d with %s?\n\n%s\n\n%s", port, label, loss, tail);
    else snprintf(text, size, "Plug %s into port %d?\n\n%s\n\n%s", label, port, loss, tail);
  } else if (op == NPQ_MODULE_REMOVE) {
    snprintf(text, size, "Remove the module in port %d?\n\n%s\n\n%s", port, loss, tail);
  } else {
    snprintf(text, size, "Move the module in port %d to port %d%s?\n\n%s\n\n%s", port, to,
             plugin_module_get_by_port(a->sim, to) ? " (the two modules swap ports)" : "", loss, tail);
  }
  return true;
}

/* ---- the card reader ---- */
const char *npq_card_erase_warning(npq_app *a, const char *path) { return np_card_erase_warning(APP(a), path); }
bool npq_card_insert(npq_app *a, const char *path, bool blank) { return np_card_insert(APP(a), path, blank, false); }
bool npq_card_present(npq_app *a) { return np_card_band(CAPP(a)) != NULL; }
bool npq_card_remove(npq_app *a) { return np_card_remove(APP(a)); }
bool npq_card_record(npq_app *a) { return np_card_record(APP(a)); }
bool npq_card_label(npq_app *a, const char *title, const char *keys[5]) { return np_card_label(APP(a), title, keys); }
bool npq_card_save(npq_app *a, const char *path) { return np_card_save(APP(a), path); }
unsigned npq_programs_read(const npq_app *a) { return CAPP(a)->programs_read; }
const char *npq_card_field(npq_app *a, unsigned field) { return np_card_slot_field(CAPP(a), field); }
bool npq_is_hp65(npq_app *a) { return APP(a)->kml && !strcmp(APP(a)->kml->model, "65"); }

/* ---- the HP-41's memory tools ---- */
char *npq_wand_tree(npq_app *a, const char *search, int powers) {
  return np_wand_tree_for_font(APP(a), search, powers != 0);
}
bool npq_wand_number_valid(const char *data) { return np_wand_number(data).count != 0; }
const char *npq_wand_send(npq_app *a, const char *action, const char *data) {
  return np_wand_send(APP(a), action, data);
}
char *npq_module_text(npq_app *a, bool full) {
  const size_t need = full ? np_module_report(APP(a), NULL, 0) : np_module_pages(APP(a), NULL, 0);
  if (need > 4u * 1024u * 1024u) return NULL;
  char *text = malloc(need + 1);
  if (!text) return NULL;
  if (full) np_module_report(APP(a), text, need + 1); else np_module_pages(APP(a), text, need + 1);
  return text;
}
bool npq_nut_ram_supported(npq_app *a) { return np_nut_ram_supported(APP(a)); }
char *npq_nut_ram_text(npq_app *a) { return np_nut_ram_text(APP(a)); }
bool npq_nut_ram_set(npq_app *a, unsigned address, const char *text, char *why, size_t size) {
  return np_nut_ram_set(APP(a), address, text, why, size);
}
#define MEM(call) do { np_mem_status st = (call); return st == NP_MEM_OK ? "" : np_mem_status_text(st); } while (0)
const char *npq_mem_read_register(npq_app *a, unsigned index, uint64_t *value) { MEM(np_mem_read_register(APP(a), index, value)); }
const char *npq_mem_write_register(npq_app *a, unsigned index, uint64_t value) { MEM(np_mem_write_register(APP(a), index, value)); }
const char *npq_mem_flag_read(npq_app *a, unsigned flag, bool *set) { MEM(np_mem_flag_read(APP(a), flag, set)); }
const char *npq_mem_flag_write(npq_app *a, unsigned flag, bool set) { MEM(np_mem_flag_write(APP(a), flag, set)); }
const char *npq_mem_alpha_read(npq_app *a, char out[25]) { MEM(np_mem_alpha_read(APP(a), out)); }
const char *npq_mem_alpha_write(npq_app *a, const char *text) { MEM(np_mem_alpha_write(APP(a), text)); }

/* ---- documentation, fonts and the HP-75 large screen ---- */
size_t npq_docs(npq_app *a, npq_doc *out, size_t capacity) {
  np_doc_link links[NP_DOCS_MAX];
  size_t n = np_docs_links(APP(a), links, NP_DOCS_MAX);
  if (n > capacity) n = capacity;
  for (size_t i = 0; i < n; i++)
    out[i] = (npq_doc){links[i].menu, links[i].submenu, links[i].separator, links[i].title, links[i].url};
  return n;
}
bool npq_hp41_font_applies(npq_app *a) { return np_hp41_font_applies(CAPP(a)); }
const char *npq_hp41_font_name(int font) { return np_hp41_font_name(font); }
int npq_hp41_font(void) { return np_hp41_font(); }
void npq_hp41_set_font(npq_app *a, int font) { np_hp41_set_font(a ? APP(a) : NULL, font); }
int npq_hp41_font_find(const char *name) { return np_hp41_font_find(name); }
const char *npq_hp75_font_name(int font) { return np_hp75_screen_font_name(font); }
int npq_hp75_font(void) { return np_hp75_screen_font(); }
void npq_hp75_set_font(npq_app *a, int font) { np_hp75_set_screen_font(a ? APP(a) : NULL, font); }
int npq_hp75_font_find(const char *name) { return np_hp75_screen_font_find(name); }
size_t npq_hp75_size_count(void) { return np_hp75_screen_size_count; }
void npq_hp75_size(size_t index, int *cols, int *rows) { *cols = np_hp75_screen_sizes[index].cols; *rows = np_hp75_screen_sizes[index].rows; }
int npq_hp75_size_choice(npq_app *a) { return np_hp75_screen_choice(CAPP(a)); }
bool npq_hp75_set_size(npq_app *a, int cols, int rows) { return np_hp75_set_screen_size(APP(a), cols, rows); }
bool npq_hp75_key_hints(npq_app *a) { return np_hp75_key_hints(CAPP(a)); }
void npq_hp75_set_key_hints(npq_app *a, bool on) { np_hp75_set_key_hints(APP(a), on); }

/* ---- the Card Library ---- */
#define CAT_COLLECTIONS NP_CARD_CATALOG_COLLECTIONS
#define CAT_FOLDERS 4096
#define CAT_INVENTORY_IDS 256
struct npq_card_catalog {
  np_card_library *libraries[CAT_COLLECTIONS];
  char paths[CAT_COLLECTIONS][4096];
  bool bundled[CAT_COLLECTIONS];
  unsigned count;
  /* The last offer: what a confirmation was shown for, and what loads it. */
  char ticket[NP_CARD_TRANSLATION_TICKET];
  void *offer_sim;
  int offer_library, offer_index;
  /* A user's HP-65 card on an HP-41: the card run in a copy of the calculator, its result. */
  char *proof;
  void *proof_sim;
  int proof_library, proof_index;
};
struct folder { char name[260]; bool bundled; };
static int folder_order(const void *x, const void *y) {
  const struct folder *a = x, *b = y;
  if (a->bundled != b->bundled) return a->bundled ? -1 : 1;
  return strcasecmp(a->name, b->name);
}
static void note_name(char *list, size_t size, const char *name, bool *full) {
  size_t used = strlen(list), need = strlen(name) + (used ? 2 : 0);
  if (*full) return;
  if (used + need + 16 >= size) { strcat(list, used ? ", and more" : "and more"); *full = true; return; }
  if (used) strcat(list, ", ");
  strcat(list, name);
}
static int inventory_ids(const char *inventory, char ids[][64]) {
  FILE *f = inventory ? fopen(inventory, "rb") : NULL;
  if (!f) return 0;
  long size = fseek(f, 0, SEEK_END) ? -1 : ftell(f);
  char *text = size > 0 && size < (64l << 20) && !fseek(f, 0, SEEK_SET) ? malloc((size_t)size) : NULL;
  size_t n = text ? fread(text, 1, (size_t)size, f) : 0;
  const bool whole = text && !ferror(f) && n == (size_t)size;
  fclose(f);
  const int listed = whole ? np_card_inventory_collections(text, n, ids, CAT_INVENTORY_IDS) : 0;
  free(text);
  return listed < 0 ? 0 : listed > CAT_INVENTORY_IDS ? CAT_INVENTORY_IDS : listed;
}
npq_card_catalog *npq_cards_open(const char *dir, const char *inventory, char *notes, size_t notes_size) {
  if (notes_size) notes[0] = 0;
  DIR *d = dir ? opendir(dir) : NULL;
  npq_card_catalog *c = calloc(1, sizeof *c);
  char (*ids)[64] = calloc(CAT_INVENTORY_IDS, sizeof *ids);
  struct folder *folders = calloc(CAT_FOLDERS, sizeof *folders);
  if (!d || !c || !ids || !folders) { if (d) closedir(d); free(c); free(ids); free(folders); return NULL; }
  const int bundled = inventory_ids(inventory, ids);
  size_t count = 0;
  bool many = false;
  struct dirent *entry;
  while ((entry = readdir(d))) {
    if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..") || strlen(entry->d_name) >= sizeof folders->name) continue;
    char path[4096];
    const int n = snprintf(path, sizeof path, "%s/%s/manifest.xml", dir, entry->d_name);
    if (n < 0 || (size_t)n >= sizeof path) continue;
    FILE *manifest = fopen(path, "rb");   /* no manifest: not a collection */
    if (!manifest) continue;
    fclose(manifest);
    if (count == CAT_FOLDERS) { many = true; break; }
    snprintf(folders[count].name, sizeof folders[count].name, "%s", entry->d_name);
    for (int i = 0; i < bundled; i++) if (!strcasecmp(ids[i], entry->d_name)) folders[count].bundled = true;
    count++;
  }
  closedir(d);
  qsort(folders, count, sizeof *folders, folder_order);
  char unreadable[320] = "", over[320] = "";
  bool unreadable_full = false, over_full = false;
  size_t cards = 0;
  for (size_t i = 0; i < count; i++) {
    char path[4096];
    const int n = snprintf(path, sizeof path, "%s/%s/manifest.xml", dir, folders[i].name);
    if (n < 0 || (size_t)n >= sizeof path) { note_name(unreadable, sizeof unreadable, folders[i].name, &unreadable_full); continue; }
    np_card_library *library = np_card_library_open(path);
    if (!library) { note_name(unreadable, sizeof unreadable, folders[i].name, &unreadable_full); continue; }
    if (c->count == CAT_COLLECTIONS || cards + np_card_count(library) > NP_CARD_CATALOG_CARDS) {
      np_card_library_close(library);
      note_name(over, sizeof over, folders[i].name, &over_full);
      continue;
    }
    cards += np_card_count(library);
    snprintf(c->paths[c->count], sizeof c->paths[c->count], "%s", path);
    c->bundled[c->count] = folders[i].bundled;
    c->libraries[c->count++] = library;
  }
  if (many) note_name(over, sizeof over, "folders past the first 4096", &over_full);
  if ((*unreadable || *over) && notes_size) {
    char skipped[360] = "", beyond[400] = "";
    if (*unreadable) snprintf(skipped, sizeof skipped, "%s (manifest.xml can't be read)", unreadable);
    if (*over) snprintf(beyond, sizeof beyond, "%s (over the limit of %d collections or %d cards)", over, CAT_COLLECTIONS, NP_CARD_CATALOG_CARDS);
    snprintf(notes, notes_size, "Not loaded from the cards folder: %s%s%s", skipped, *skipped && *beyond ? "; " : "", beyond);
  }
  free(ids);
  free(folders);
  return c;
}
void npq_cards_close(npq_card_catalog *c) {
  if (!c) return;
  for (unsigned i = 0; i < c->count; i++) np_card_library_close(c->libraries[i]);
  free(c->proof);
  free(c);
}
size_t npq_cards_total(const npq_card_catalog *c) {
  size_t total = 0;
  for (unsigned i = 0; c && i < c->count; i++) total += np_card_count(c->libraries[i]);
  return total;
}
/* np_cl_kind: which kind of card list the calculator has. */
static int card_kind(np_app *a) {
  if (!a || !a->kml) return -1;
  if (!strcmp(a->kml->model, "65")) return NP_CARD_HP65_PROG;
  if (np_capabilities(a) & NP_CAP_HP41_CARD_READER) return 3;
  if (np_capabilities(a) & NP_CAP_HP41) return 4;
  if (!strcmp(a->kml->model, "67")) return NP_CARD_HP67_XML;
  if (!strcmp(a->kml->model, "97")) return 5;   /* the two models share a card format but each lists its own Standard Pac */
  return -1;
}
struct row_key { unsigned packed; };
static npq_card_catalog *sort_catalog;
static const char *sort_model;
static int row_order(const void *x, const void *y) {
  const unsigned a = *(const unsigned *)x, b = *(const unsigned *)y;
  const int c = np_card_entry_order(np_card_entry_at(sort_catalog->libraries[a >> 16], a & 65535),
                                    np_card_entry_at(sort_catalog->libraries[b >> 16], b & 65535), sort_model);
  return c ? c : (a < b ? -1 : a > b);
}
size_t npq_cards_rows(npq_card_catalog *c, npq_app *an, bool all_models, npq_card_row *out, size_t capacity) {
  np_app *a = APP(an);
  if (!c || !a || !a->kml) return 0;
  const size_t total = npq_cards_total(c);
  unsigned *rows = malloc((total ? total : 1) * sizeof *rows);
  if (!rows) return 0;
  const char *model = !all_models ? a->kml->model : NULL;
  char pac[NP_CARD_PAC_LABEL_SIZE];
  size_t n = 0;
  for (unsigned l = 0; l < c->count; l++)
    for (size_t i = 0; i < np_card_count(c->libraries[l]); i++) {
      const np_card_entry *e = np_card_entry_at(c->libraries[l], i);
      if ((all_models || card_kind(a) == 4 || np_card_compatible(a, e) || np_card_translation_candidate(a, e)) &&
          np_card_pac_label(e, model, pac, sizeof pac))
        rows[n++] = (l << 16) | (unsigned)i;
    }
  sort_catalog = c;
  sort_model = model;
  qsort(rows, n, sizeof *rows, row_order);
  if (n > capacity) n = capacity;
  for (size_t k = 0; k < n; k++) {
    const unsigned l = rows[k] >> 16, i = rows[k] & 65535;
    const np_card_entry *e = np_card_entry_at(c->libraries[l], i);
    out[k].library = (int)l;
    out[k].index = (int)i;
    np_card_pac_label(e, model, out[k].pac, sizeof out[k].pac);
    snprintf(out[k].card, sizeof out[k].card, "%s", np_card_display_name(e));
    snprintf(out[k].title, sizeof out[k].title, "%s", e->title);
    snprintf(out[k].kind, sizeof out[k].kind, "%s", e->kind == NP_CARD_HP65_PROG ? "HP-65" : "HP-67/97");
    char abbreviated[NP_CARD_PAC_LABEL_SIZE];
    np_card_pac_label(e, "", abbreviated, sizeof abbreviated);   /* the source-qualified name the search reads */
    snprintf(out[k].search, sizeof out[k].search, "%s %s %s %s %s", e->pac_name, abbreviated, e->card, np_card_display_name(e), e->title);
  }
  free(rows);
  return n;
}
static bool valid_card(npq_card_catalog *c, int library, int index) {
  return c && library >= 0 && (unsigned)library < c->count && index >= 0 && (size_t)index < np_card_count(c->libraries[library]);
}
/* A user's HP-65 card on an HP-41 with the card reader is run in a copy of the calculator before it is offered. */
static const char *card_proof(npq_card_catalog *c, np_app *a, int library, int index) {
  if (c->proof && c->proof_sim == a->sim && c->proof_library == library && c->proof_index == index) return c->proof;
  free(c->proof);
  c->proof = NULL;
  char path[4200];
  if (!np_card_data_path(c->libraries[library], index, path, sizeof path)) return NULL;
  np_card_hp41_job *job = np_card_hp41_job_create(a, path);
  const char *result = job ? np_card_hp41_job_run(job) : NULL;
  c->proof = result ? strdup(result) : NULL;
  c->proof_sim = a->sim;
  c->proof_library = library;
  c->proof_index = index;
  np_card_hp41_job_free(job);
  return c->proof;
}
void npq_cards_state(npq_card_catalog *c, npq_app *an, int library, int index, npq_card_state *out) {
  np_app *a = APP(an);
  memset(out, 0, sizeof *out);
  snprintf(out->action, sizeof out->action, "Load card");
  if (!valid_card(c, library, index) || !a) return;
  const np_card_entry *e = np_card_entry_at(c->libraries[library], index);
  const unsigned caps = np_capabilities(a);
  const bool native = np_card_compatible(a, e);
  const bool owns_hp65 = (caps & NP_CAP_HP41_CARD_READER) && e->kind == NP_CARD_HP65_PROG && !c->bundled[library];
  out->can_show = np_card_can_show(a, e);
  bool ready = native;
  char detail[384], ticket[NP_CARD_TRANSLATION_TICKET];
  snprintf(out->status, sizeof out->status, "%s", e->provenance);
  if (caps & NP_CAP_HP41) {
    snprintf(out->action, sizeof out->action, "%s", np_card_hp41_is_program(c->libraries[library], index) ? "Translate card" : "Load card");
    const char *proof = owns_hp65 ? card_proof(c, a, library, index) : NULL;
    const np_card_hp41_status status = np_card_hp41_preview(a, c->libraries[library], index, c->bundled[library], proof, ticket, detail, sizeof detail);
    ready = status == NP_CARD_HP41_READY;
    if (status == NP_CARD_HP41_INCOMPATIBLE) snprintf(out->action, sizeof out->action, "Incompatible");
    if (!ready) snprintf(out->status, sizeof out->status, "%s", detail);
  } else if (np_card_translation_candidate(a, e)) {
    ready = np_card_translation_offer(a, c->libraries[library], index, c->bundled[library], ticket, detail, sizeof detail);
    snprintf(out->action, sizeof out->action, "%s", ready ? "Translate card" : "Incompatible");
    if (!ready) snprintf(out->status, sizeof out->status, "%s", detail);
  } else if (!native) {
    snprintf(out->action, sizeof out->action, "Incompatible");
    snprintf(out->status, sizeof out->status, "This card is incompatible with the current calculator.");
  }
  out->ready = ready;
}
bool npq_cards_offer(npq_card_catalog *c, npq_app *an, int library, int index, char *text, size_t size, bool *erases) {
  *erases = false;
  np_app *a = APP(an);
  if (!valid_card(c, library, index) || !a) { snprintf(text, size, "No card is selected."); return false; }
  const np_card_entry *e = np_card_entry_at(c->libraries[library], index);
  const bool hp41 = (np_capabilities(a) & NP_CAP_HP41) != 0;
  if (np_card_translation_candidate(a, e)) {
    const char *proof = hp41 && !c->bundled[library] ? card_proof(c, a, library, index) : NULL;
    if (hp41 && !c->bundled[library] && !proof) { snprintf(text, size, "The card has not been checked yet."); return false; }
    const bool ready = hp41 ? np_card_hp41_offer(a, c->libraries[library], index, c->bundled[library], proof, c->ticket, text, size)
                            : np_card_translation_offer(a, c->libraries[library], index, c->bundled[library], c->ticket, text, size);
    c->offer_sim = ready ? a->sim : NULL;
    c->offer_library = library;
    c->offer_index = index;
    return ready;
  }
  if (!np_card_compatible(a, e)) { snprintf(text, size, "This card is not compatible with the current calculator."); return false; }
  c->offer_sim = NULL;
  if (np_capabilities(a) & NP_CAP_HP41_CARD_READER) return np_card_preview_hp41(a, c->libraries[library], index, text, size);
  char path[4200];
  const char *warning = np_card_data_path(c->libraries[library], index, path, sizeof path) ? np_card_erase_warning(a, path) : NULL;
  *erases = warning != NULL;
  snprintf(text, size, "%s", warning ? warning : "");
  return true;
}
bool npq_cards_load(npq_card_catalog *c, npq_app *an, int library, int index, char *message, size_t size) {
  np_app *a = APP(an);
  if (!valid_card(c, library, index) || !a) { snprintf(message, size, "No card is selected."); return false; }
  const np_card_entry *e = np_card_entry_at(c->libraries[library], index);
  const bool hp41 = (np_capabilities(a) & NP_CAP_HP41) != 0;
  if (np_card_translation_candidate(a, e)) {
    if (c->offer_sim != a->sim || c->offer_library != library || c->offer_index != index) {
      snprintf(message, size, "Calculator memory or modules changed. Select the card again.");
      return false;
    }
    const char *proof = hp41 && !c->bundled[library] ? c->proof : NULL;
    return hp41 ? np_card_hp41_load(a, c->libraries[library], index, c->bundled[library], proof, c->ticket, message, size)
                : np_card_translation_load(a, c->libraries[library], index, c->bundled[library], c->ticket, message, size);
  }
  np_release(a);
  const bool running = sim_running(a->sim);
  if (!running) sim_start(a->sim);
  const bool loaded = np_card_load_report(a, c->libraries[library], index, message, size);
  if (!running) sim_stop(a->sim);
  return loaded;
}
bool npq_cards_show(npq_card_catalog *c, npq_app *an, int library, int index, char *message, size_t size) {
  if (!valid_card(c, library, index) || !an) { snprintf(message, size, "No card is selected."); return false; }
  return np_card_show(APP(an), c->libraries[library], (size_t)index, message, size);
}

/* ---- the Program Library ---- */
struct npq_program_lib {
  np_program_library *library;
  char preview[1500];   /* what a conversion for the HP-41 showed when it was offered */
  void *preview_sim;
  int preview_index;
};
npq_program_lib *npq_programs_open(const char *manifest) {
  np_program_library *library = manifest ? np_program_library_open(manifest) : NULL;
  if (!library) return NULL;
  npq_program_lib *p = calloc(1, sizeof *p);
  if (!p) { np_program_library_close(library); return NULL; }
  p->library = library;
  return p;
}
void npq_programs_close(npq_program_lib *p) {
  if (!p) return;
  np_program_library_close(p->library);
  free(p);
}
char *npq_programs_json(npq_program_lib *p, npq_app *a, bool every) {
  return p ? np_program_library_json(p->library, APP(a), every) : NULL;
}
static bool converts(np_app *a, const np_program_entry *e) {
  return e && !np_program_entry_hp41(e) && !np_program_entry_hp75(e) && (np_capabilities(a) & NP_CAP_HP41);
}
void npq_programs_plan(npq_program_lib *p, npq_app *an, int index, npq_program_plan *out) {
  np_app *a = APP(an);
  memset(out, 0, sizeof *out);
  out->kind = NPQ_PROGRAM_REFUSED;
  if (!p || !a || !a->kml || index < 0 || (size_t)index >= np_program_library_count(p->library)) {
    snprintf(out->text, sizeof out->text, "No program is selected.");
    return;
  }
  const np_program_entry *e = np_program_library_entry(p->library, (size_t)index);
  np_program_capacity cap;
  np_program_library_capacity(p->library, (size_t)index, a, &cap);
  char same[128] = "";
  const bool duplicate = !converts(a, e) && np_program_entry_hp41(e) && np_program_library_duplicates(a, p->library, (size_t)index, same, sizeof same);
  /* it may fit once the program of the same name is replaced: the question comes first, and the core says what is still missing */
  if (cap.lacking > 0 && !duplicate) {   /* too large for the memory as it is: refused with the reason before any question */
    snprintf(out->title, sizeof out->title, "Program Library");
    snprintf(out->text, sizeof out->text, "%s", cap.text);
    return;
  }
  out->kind = NPQ_PROGRAM_CONFIRM;
  snprintf(out->title, sizeof out->title, "Program Library");
  if (converts(a, e)) {
    char preview[sizeof p->preview];
    const bool ready = np_program_library_hp41_preview(a, p->library, (size_t)index, preview, sizeof preview);
    snprintf(out->text, sizeof out->text, "%s", preview);
    if (!ready) { out->kind = NPQ_PROGRAM_REFUSED; return; }
    snprintf(out->title, sizeof out->title, "Load into HP-41");
    memcpy(p->preview, preview, sizeof preview);
    p->preview_sim = a->sim;
    p->preview_index = index;
  } else if (duplicate) {   /* the HP-41 takes two programs of one name but runs only the last one */
    out->kind = NPQ_PROGRAM_DUPLICATE;
    snprintf(out->text, sizeof out->text, "%s already in program memory.\n\nThe HP-41 runs only one of two programs with the same name.\n\nYes: replace it with \"%s\".  No: keep both.", same, e->title);
  } else if (np_program_entry_hp41(e)) {   /* a RAW program imports into program memory; CLEAR PRGM does not apply */
    snprintf(out->text, sizeof out->text, "Import \"%s\" into program memory?\n\nSIZE %s; the program is appended to the catalog.",
             e->title, *e->size ? e->size : "none");
  } else if (np_program_entry_hp75_raw(e)) {   /* an HP-75 file goes in as the file it names */
    snprintf(out->text, sizeof out->text, "Load \"%s\" into the HP-75 as the file %s?\n\nA file named %s in the HP-75 is replaced.",
             e->title, e->name, e->name);
  } else if (np_program_entry_hp75(e)) {   /* BASIC is typed in as a file */
    snprintf(out->text, sizeof out->text, "Type \"%s\" into the HP-75 as the file %s?\n\nA file named %s in the HP-75 is replaced.",
             e->title, e->name, e->name);
  } else if (!strcmp(np_firmware_listing_model(a), "65")) {
    snprintf(out->text, sizeof out->text, "Load \"%s\" on the HP-65?\n\nSet the calculator to RUN. Loading replaces its entire program memory.", e->title);
  } else {
    out->kind = NPQ_PROGRAM_CLEAR;
    snprintf(out->text, sizeof out->text,
             "Key in \"%s\"?\n\nClear program memory before keying in the listing?\n\nYes: clear first.  No: key it in at the top of program memory.", e->title);
  }
}
bool npq_programs_load(npq_program_lib *p, npq_app *an, int index, bool clear, char *message, size_t size) {
  np_app *a = APP(an);
  if (!p || !a || index < 0 || (size_t)index >= np_program_library_count(p->library)) {
    snprintf(message, size, "No program is selected.");
    return false;
  }
  const np_program_entry *e = np_program_library_entry(p->library, (size_t)index);
  if (converts(a, e)) {   /* what was confirmed must still be what would be loaded */
    char current[sizeof p->preview];
    if (p->preview_sim != a->sim || p->preview_index != index ||
        !np_program_library_hp41_preview(a, p->library, (size_t)index, current, sizeof current) || strcmp(p->preview, current)) {
      snprintf(message, size, "Calculator memory or modules changed. Review the listing again.");
      return false;
    }
    clear = false;
  }
  /* The HP-65's one question ("Loading replaces its entire program memory", OK or Cancel) is the confirmation the core
     asks for; a call arrives here only after OK. */
  if (!strcmp(np_firmware_listing_model(a), "65")) clear = true;
  np_prog_report *result = calloc(1, sizeof *result);
  if (!result) { snprintf(message, size, "Out of memory."); return false; }
  const int status = np_program_library_load(a, p->library, (size_t)index, clear, result);
  snprintf(message, size, "%s%s%s", result->message, status != NP_PROG_OK && *result->readback ? "\n\nRead back from the calculator:\n" : "",
           status == NP_PROG_OK ? "" : result->readback);
  free(result);
  return status == NP_PROG_OK;
}

bool npq_programs_load_dup(npq_program_lib *p, npq_app *an, int index, bool replace, char *message, size_t size) {
  np_app *a = APP(an);
  if (!p || !a || index < 0 || (size_t)index >= np_program_library_count(p->library)) {
    snprintf(message, size, "No program is selected.");
    return false;
  }
  np_prog_report *result = calloc(1, sizeof *result);
  if (!result) { snprintf(message, size, "Out of memory."); return false; }
  const int status = np_program_library_load_dup(a, p->library, (size_t)index, false, replace ? NP_DUP_REPLACE : NP_DUP_KEEP_BOTH, result);
  snprintf(message, size, "%s%s%s", result->message, status != NP_PROG_OK && *result->readback ? "\n\nRead back from the calculator:\n" : "",
           status == NP_PROG_OK ? "" : result->readback);
  free(result);
  return status == NP_PROG_OK;
}

/* ---- HP-41 program cards ---- */
const char *npq_card41_warning(npq_app *a) { return np_hp41_card_warning(APP(a)); }
npq_card41_result npq_card41_read(npq_app *an, const char *path, char *message, size_t size) {
  np_app *a = APP(an);
  if (!a || !(np_capabilities(a) & NP_CAP_HP41)) { snprintf(message, size, "This is not an HP-41."); return NPQ_CARD41_FAILED; }
  np_raw_info info;
  const bool read = np_hp41_read_card(a, path, &info);
  if (info.kind == NP_RAW_INVALID) {
    snprintf(message, size, "This file holds no complete HP-41 program. Only program cards can be read.");
    return NPQ_CARD41_FAILED;
  }
  if (info.missing_registers > 0) {
    snprintf(message, size, "Not enough program memory: %d more register(s) needed.", info.missing_registers);
    return NPQ_CARD41_FAILED;
  }
  if (!read) { snprintf(message, size, "The program could not be added to memory."); return NPQ_CARD41_FAILED; }
  if (info.kind == NP_RAW_FOREIGN) {
    snprintf(message, size, "Read a program written by another calculator or tool; its jump offsets were normalized.");
    return NPQ_CARD41_READ_FOREIGN;
  }
  snprintf(message, size, "Program card read into program memory.");
  return NPQ_CARD41_READ;
}
size_t npq_card41_programs(npq_app *a) { return np_hp41_programs(APP(a), NULL, 0); }
bool npq_card41_write(npq_app *a, const char *path) {
  np_release(APP(a));
  return np_hp41_export_program(APP(a), path, 0);
}

/* ---- the debuggers ---- */
_Static_assert((int)NPQ_DB_STATE == (int)NP_DB_STATE && (int)NPQ_DB_ROWS == (int)NP_DB_ROWS && (int)NPQ_DB_CATALOG == (int)NP_DB_CATALOG &&
               (int)NPQ_DB_MARKS == (int)NP_DB_MARKS && (int)NPQ_DB_BROWSE == (int)NP_DB_BROWSE && (int)NPQ_DB_HISTORY == (int)NP_DB_HISTORY &&
               (int)NPQ_DB_TRANSFERS == (int)NP_DB_TRANSFERS && (int)NPQ_DB_PROFILE == (int)NP_DB_PROFILE && (int)NPQ_DB_MEMORY == (int)NP_DB_MEMORY &&
               (int)NPQ_DB_OPTIONS == (int)NP_DB_OPTIONS && (int)NPQ_DB_HISTORY_ADDRESS == (int)NP_DB_HISTORY_ADDRESS &&
               (int)NPQ_DB_RETURNS == (int)NP_DB_RETURNS && (int)NPQ_DB_CHIPS == (int)NP_DB_CHIPS && (int)NPQ_DB_REGISTERS == (int)NP_DB_REGISTERS &&
               (int)NPQ_DB_FORMATS == (int)NP_DB_FORMATS, "the debugger reports of the bridge and the core differ");
_Static_assert((int)NPQ_DB_RUN == (int)NP_DB_RUN && (int)NPQ_DB_BREAK == (int)NP_DB_BREAK && (int)NPQ_DB_INTO == (int)NP_DB_INTO &&
               (int)NPQ_DB_OVER == (int)NP_DB_OVER && (int)NPQ_DB_OUT == (int)NP_DB_OUT && (int)NPQ_DB_CURSOR == (int)NP_DB_CURSOR &&
               (int)NPQ_DB_BREAKPOINT == (int)NP_DB_BREAKPOINT && (int)NPQ_DB_MASTER == (int)NP_DB_MASTER && (int)NPQ_DB_SET_PC == (int)NP_DB_SET_PC,
               "the debugger commands of the bridge and the core differ");
_Static_assert((int)NPQ_DB_PROFILE_RECORD == (int)NP_DB_PROFILE_RECORD && (int)NPQ_DB_EVENT == (int)NP_DB_EVENT &&
               (int)NPQ_TRACE_CPU == (int)NP_TRACE_CPU && (int)NPQ_TRACE_CLOCK == (int)NP_TRACE_CLOCK && (int)NPQ_TRACE_IR == (int)NP_TRACE_IR &&
               (int)NPQ_TRACE_OCTAL == (int)NP_TRACE_OCTAL && (int)NPQ_TRACE_HPIL == (int)NP_TRACE_HPIL && (int)NPQ_TRACE_OPCODE == (int)NP_TRACE_OPCODE &&
               (int)NPQ_TRACE_LABELS == (int)NP_TRACE_LABELS, "the debugger events and trace bits of the bridge and the core differ");
bool npq_debug_supported(npq_app *an, bool program) {
  np_app *a = APP(an);
  if (!a || !a->sim) return false;
  return program ? (sim_program_open(a->sim) && sim_debug_user_step_limit(a->sim)) : sim_record_open(a->sim) != NULL;
}
char *npq_debug_report(npq_app *a, bool program, int report, unsigned scope, int selected, bool has_rows) {
  return np_debug_report_text(APP(a), program, report, scope, selected, has_rows);
}
bool npq_debug_command(npq_app *a, bool program, int command, unsigned scope, int address) {
  return np_debug_action(APP(a), program, command, scope, address);
}
bool npq_debug_resolve(npq_app *an, const char *text, unsigned *address) {
  np_app *a = APP(an);
  return a && np_debug_resolve(a, text, address);
}
static bool edit_row(np_app *a, bool ram, int chip, int id, bool all, np_register_row *row) {
  if (!a || !a->sim || sim_running(a->sim) || id < 0) return false;
  if (ram) {
    *row = (np_register_row){.kind = NP_RR_RAM, .bits = 56, .index = id};
    snprintf(row->label, sizeof row->label, "RAM %03X (hex)", id);
    return true;
  }
  chip_t *c = np_rr_chip(a, chip);
  const int reg = id & 0xffff, element = id >> 16;
  if (!c || reg >= sim_get_reg_count(a->sim, c)) return false;
  const reg_info_t *info = sim_get_register_info(a->sim, c, reg);
  if (!info || element >= info->array_element_count || (!chip && !strcmp(info->name, "ext_flag") && !all)) return false;
  *row = (np_register_row){.kind = NP_RR_REGISTER, .bits = info->element_bits, .chip = chip, .reg = reg, .index = element};
  snprintf(row->label, sizeof row->label, "%s[%d] (hex)", info->name, element);
  return true;
}
bool npq_debug_edit_read(npq_app *an, bool ram, int chip, int id, bool all, char *label, size_t label_size, char *hex, size_t hex_size, int *bits) {
  np_app *a = APP(an);
  np_register_row row;
  uint64_t value;
  if (!edit_row(a, ram, chip, id, all, &row) || !np_rr_read(a, &row, &value)) return false;
  if (label && label_size) snprintf(label, label_size, "%s", row.label);
  if (hex && hex_size) snprintf(hex, hex_size, "%0*llX", (row.bits + 3) / 4, (unsigned long long)value);
  if (bits) *bits = row.bits;
  return true;
}
bool npq_debug_edit_write(npq_app *an, bool ram, int chip, int id, bool all, const char *hex) {
  np_app *a = APP(an);
  np_register_row row;
  return hex && edit_row(a, ram, chip, id, all, &row) && np_rr_write(a, &row, hex);
}
bool npq_debug_write_bytes(npq_app *an, int address, const char *hex) {
  np_app *a = APP(an);
  return a && hex && np_debug_write_ram(a, address, hex);
}
bool npq_debug_capricorn(npq_app *an) {
  np_app *a = APP(an);
  return a && np_capricorn(a);
}
bool npq_debug_watch(npq_app *an, const char *text, char *message, size_t size) {
  np_app *a = APP(an);
  return a && text && np_debug_watch_command(a, text, message, size);
}
unsigned npq_debug_steps(npq_app *an, unsigned count) {
  np_app *a = APP(an);
  return a && count >= 1 && count <= 100000 ? np_debug_steps(a, count) : 0;
}
int npq_bp_count(npq_app *an) {
  np_app *a = APP(an);
  return a && a->sim ? sim_breakpoint_count(a->sim) : 0;
}
bool npq_bp_get(npq_app *an, int index, char *label, size_t size, bool *enabled) {
  np_app *a = APP(an);
  if (!a || !a->sim || index < 0 || index >= sim_breakpoint_count(a->sim)) return false;
  bool on = false;
  if (!sim_breakpoint_get(a->sim, index, NULL, NULL, &on)) return false;
  if (enabled) *enabled = on;
  return !label || !size || np_breakpoint_format(a, index, label, size);
}
bool npq_bp_set(npq_app *an, const char *text) {
  np_app *a = APP(an);
  return a && text && np_breakpoint_set(a, text);
}
bool npq_bp_clear(npq_app *an, const char *text) {
  np_app *a = APP(an);
  int bank;
  addr_t address;
  if (!a || !text || !np_breakpoint_parse(a, text, &bank, &address)) return false;
  sim_clear_breakpoint_bank(a->sim, address, bank);
  return true;
}
bool npq_bp_toggle(npq_app *an, int index) {
  np_app *a = APP(an);
  bool on;
  if (!a || !a->sim || !sim_breakpoint_get(a->sim, index, NULL, NULL, &on)) return false;
  sim_breakpoint_set_enabled(a->sim, index, !on);
  return true;
}
bool npq_bp_remove(npq_app *an, int index) {
  np_app *a = APP(an);
  addr_t address;
  int bank;
  if (!a || !a->sim || !sim_breakpoint_get(a->sim, index, &address, &bank, NULL)) return false;
  sim_clear_breakpoint_bank(a->sim, address, bank);
  return true;
}
bool npq_bp_enabled(npq_app *an) {
  np_app *a = APP(an);
  return a && a->sim && sim_breakpoints_enabled(a->sim);
}
bool npq_trace_start(npq_app *an, const char *path, bool append, unsigned options, int bank, unsigned first, unsigned last) {
  np_app *a = APP(an);
  return a && path && np_trace_start_filtered(a, path, append, options, 64u * 1024u * 1024u, bank < 0 ? SIM_BP_ANY_BANK : bank, first, last);
}
void npq_trace_stop(npq_app *an) {
  np_app *a = APP(an);
  if (a) np_trace_stop(a);
}
const char *npq_trace_status(npq_app *an) {
  np_app *a = APP(an);
  return a ? np_trace_status(a) : "";
}
unsigned long npq_debug_sim_id(npq_app *an) {
  np_app *a = APP(an);
  return a ? (unsigned long)(uintptr_t)a->sim : 0;
}

/* ---- the links ---- */
static chip_t *link_chip(np_app *a, npq_link kind) {
  switch (kind) {
    case NPQ_LINK_HPIL: case NPQ_LINK_PILBOX_SERIAL: return a->hpil_chip;
    case NPQ_LINK_INFRARED: return a->infrared_chip;
    default: return a->printer_chip;
  }
}
bool npq_link_ready(npq_app *an, npq_link kind) {
  np_app *a = APP(an);
  return a && link_chip(a, kind) != NULL;
}
void npq_link_status(npq_app *an, npq_link kind, char *out, size_t size) {
  np_app *a = APP(an);
  if (!a) { snprintf(out, size, "No calculator"); return; }
  switch (kind) {
    case NPQ_LINK_HPIL: snprintf(out, size, "Incoming port %u. %s", np_hpil_tcp_port(a->hpil_link), np_hpil_tcp_status(a->hpil_link)); break;
    case NPQ_LINK_PILBOX_SERIAL: snprintf(out, size, "%s", np_hpil_serial_status(a->hpil_serial_link)); break;
    case NPQ_LINK_INFRARED: snprintf(out, size, "%s", np_infrared_udp_status(a->infrared_link)); break;
    case NPQ_LINK_THERMAL_UDP: snprintf(out, size, "%s", np_infrared_udp_status(a->thermal_link)); break;
    default: snprintf(out, size, "%s", np_thermal_serial_status(a->thermal_serial_link)); break;
  }
}
void npq_link_disconnect(npq_app *an, npq_link kind) {
  np_app *a = APP(an);
  if (!a) return;
  switch (kind) {
    case NPQ_LINK_HPIL: np_hpil_tcp_close(a->hpil_link); a->hpil_link = NULL; break;
    case NPQ_LINK_PILBOX_SERIAL: np_hpil_serial_close(a->hpil_serial_link); a->hpil_serial_link = NULL; break;
    case NPQ_LINK_INFRARED: np_infrared_udp_close(a->infrared_link); a->infrared_link = NULL; break;
    case NPQ_LINK_THERMAL_UDP: np_infrared_udp_close(a->thermal_link); a->thermal_link = NULL; break;
    default: np_thermal_serial_close(a->thermal_serial_link); a->thermal_serial_link = NULL; break;
  }
}
bool npq_link_connect(npq_app *an, npq_link kind, const char *host, unsigned out, unsigned in, char *message, size_t size) {
  np_app *a = APP(an);
  if (!a || !link_chip(a, kind)) {
    snprintf(message, size, "%s", kind == NPQ_LINK_HPIL || kind == NPQ_LINK_PILBOX_SERIAL ? "Load an HP-41 and its HP-IL module first."
             : kind == NPQ_LINK_INFRARED ? "Load the infrared printer module first." : "Load the 82143A printer module first.");
    return false;
  }
  if (kind == NPQ_LINK_HPIL) {
    if (!out || out > 65535 || in > 65535) {
      snprintf(message, size, "Enter valid TCP ports from 1 to 65535 (incoming 0 chooses a free port).");
      return false;
    }
    np_hpil_tcp_close(a->hpil_link);
    np_hpil_serial_close(a->hpil_serial_link);
    a->hpil_serial_link = NULL;
    a->hpil_link = np_hpil_tcp_open(a->sim, a->hpil_chip, host, out, in);
    if (!a->hpil_link) { snprintf(message, size, "Cannot connect. Check the IPv4 address, peer, and incoming port availability."); return false; }
  } else if (kind == NPQ_LINK_INFRARED || kind == NPQ_LINK_THERMAL_UDP) {
    if (!out || out > 65535) { snprintf(message, size, "Enter a valid UDP port (1-65535)."); return false; }
    const bool thermal = kind == NPQ_LINK_THERMAL_UDP;
    np_infrared_udp **link = thermal ? &a->thermal_link : &a->infrared_link;
    np_infrared_udp_close(*link);
    if (thermal) { np_thermal_serial_close(a->thermal_serial_link); a->thermal_serial_link = NULL; }
    *link = thermal ? np_thermal_udp_open(link_chip(a, kind), host, out) : np_infrared_udp_open(link_chip(a, kind), host, out);
    if (!*link) { snprintf(message, size, "Cannot connect. Check the IPv4 address and port."); return false; }
  } else {
    const bool thermal = kind == NPQ_LINK_THERMAL_SERIAL;
    const unsigned rate = out;
    const bool supported = thermal ? (rate == 1200 || rate == 2400 || rate == 4800 || rate == 9600 || rate == 19200 || rate == 38400 || rate == 57600 || rate == 115200)
                                   : (rate == 115200 || rate == 230400);
    if (!host || !*host || !supported) { snprintf(message, size, "Enter a serial device and a supported baud rate."); return false; }
    bool connected;
    if (thermal) {
      np_thermal_serial_close(a->thermal_serial_link);
      a->thermal_serial_link = NULL;
      np_infrared_udp_close(a->thermal_link);
      a->thermal_link = NULL;
      a->thermal_serial_link = np_thermal_serial_open(a->printer_chip, host, rate);
      connected = a->thermal_serial_link != NULL;
    } else {
      np_hpil_serial_close(a->hpil_serial_link);
      a->hpil_serial_link = NULL;
      np_hpil_tcp_close(a->hpil_link);
      a->hpil_link = NULL;
      a->hpil_serial_link = np_hpil_serial_open(a->sim, a->hpil_chip, host, rate);
      connected = a->hpil_serial_link != NULL;
    }
    if (!connected) { snprintf(message, size, "Cannot open serial device. Check its name, baud rate and availability."); return false; }
  }
  message[0] = 0;
  return true;
}
bool npq_hpil_auto_idy_available(npq_app *an) {
  np_app *a = APP(an);
  return a && a->hpil_chip && !np_is_hp75(a);
}
bool npq_hpil_auto_idy_get(npq_app *an) {
  np_app *a = APP(an);
  return a && a->hpil_chip && np_hpil_auto_idy_enabled(a->hpil_chip);
}
void npq_hpil_auto_idy_set(npq_app *an, bool on) {
  np_app *a = APP(an);
  if (a && a->hpil_chip) np_hpil_auto_idy(a->hpil_chip, on);
}

/* ---- the HP-75 ---- */
unsigned npq_hp75_module_count(void) { return np_hp75_module_count; }
const char *npq_hp75_module_name(unsigned i) { return i < np_hp75_module_count ? np_hp75_modules[i].name : ""; }
const char *npq_hp75_module_file(unsigned i) { return i < np_hp75_module_count ? np_hp75_modules[i].file : ""; }
bool npq_hp75_module_available(npq_app *a, unsigned i) { return APP(a) && np_hp75_module_available(APP(a), i); }
void npq_hp75_port_label(npq_app *a, int port, char *out, size_t size) { np_hp75_port_label(APP(a), port, out, size); }
bool npq_hp75_diagnostic(npq_app *an, int port, const char *file) {
  np_app *a = APP(an);
  if (file) return hp75_is_diagnostic_rom(file);
  return a && a->sim && hp75_is_diagnostic_rom(capricorn_port(a->sim, port));
}
bool npq_hp75_port_change(npq_app *a, int port, const char *file, char *why, size_t size) { return np_hp75_port_change(APP(a), port, file, why, size); }
bool npq_hp75_ram_module(npq_app *a) { return np_hp75_ram_module(APP(a)); }
bool npq_hp75_ram_change(npq_app *a, bool in, char *why, size_t size) { return np_hp75_ram_change(APP(a), in, why, size); }
int npq_hp75_pod(npq_app *a) { return np_hp75_pod(APP(a)); }
bool npq_hp75_pod_available(npq_app *a) { return np_hp75_pod_available(APP(a)); }
bool npq_hp75_pod_change(npq_app *a, int kb, char *why, size_t size) { return np_hp75_pod_change(APP(a), kb, why, size); }

struct npq_hp75_set { np_hp75_load_set set; };
npq_hp75_set *npq_hp75_load_read(const char *path, char *why, size_t size) {
  npq_hp75_set *s = calloc(1, sizeof *s);
  if (!s) { snprintf(why, size, "Out of memory."); return NULL; }
  if (!np_hp75_load_read_file(path, &s->set, why, size)) { np_hp75_load_free(&s->set); free(s); return NULL; }
  return s;
}
void npq_hp75_load_free(npq_hp75_set *s) {
  if (!s) return;
  np_hp75_load_free(&s->set);
  free(s);
}
size_t npq_hp75_load_count(const npq_hp75_set *s) { return s ? s->set.count : 0; }
const char *npq_hp75_load_source(const npq_hp75_set *s) { return s ? s->set.source : ""; }
bool npq_hp75_load_file(npq_app *an, const npq_hp75_set *s, size_t i, npq_hp75_file *out) {
  np_app *a = APP(an);
  if (!s || i >= s->set.count) return false;
  const np_hp75_load_file *f = &s->set.files[i];
  memset(out, 0, sizeof *out);
  snprintf(out->name, sizeof out->name, "%s", f->name);
  snprintf(out->type, sizeof out->type, "%s", f->kind ? np_hp75_kind_name(f->kind) : "-");
  out->bytes = f->kind ? f->bytes : 0;
  np_hp75_load_date(f->date, out->date, sizeof out->date);
  snprintf(out->note, sizeof out->note, "%s", f->note);
  out->loadable = f->loadable;
  out->present = f->loadable && a && np_hp75_has_file(a, f->name);
  return true;
}
int npq_hp75_load_files(npq_app *a, const npq_hp75_set *s, const bool *chosen, char *message, size_t size) {
  return s ? np_hp75_load(APP(a), &s->set, chosen, message, size) : 0;
}

/* ---- the card band (a port of native/win32_cards.h: the geometry, the drawn card, the holder's contour) ---- */
#include "../card_presentation.h"
#include "../card_vector.h"
#include "../card_text.h"
struct npq_card_band {
  np_card_vector drawn;
  bool has_drawn, active, show_text;
  void *active_sim;
  unsigned active_revision;
};
npq_card_band *npq_band_new(void) { return calloc(1, sizeof(npq_card_band)); }
void npq_band_free(npq_card_band *b) {
  if (!b) return;
  np_card_vector_free(&b->drawn);
  free(b);
}
unsigned long long npq_band_revision(const npq_app *a) {
  return np_card_band(CAPP(a)) ? (unsigned long long)CAPP(a)->card_revision + 1 : 0;
}
extern const unsigned char np_card_font_heros[];
extern const size_t np_card_font_heros_size;
const unsigned char *npq_card_font_heros(size_t *size) {
  *size = np_card_font_heros_size;
  return np_card_font_heros;
}
uint32_t npq_card_stock_color(void) { return NP_CARD_STOCK & 0xffffff; }
uint32_t npq_card_gold_color(void) { return NP_CARD_VECTOR_YELLOW & 0xffffff; }

static bool band_geometry(np_app *a, np_card_geometry *g) {
  np_card_rect keys[5];
  for (int i = 0; i < 5; i++) {
    kml_button_t *key = NULL;
    for (int j = 0; j < a->kml->button_count; j++)
      if (a->kml->button[j] && a->kml->button[j]->user_keycode == 11 + i) { key = a->kml->button[j]; break; }
    if (!key) return false;
    keys[i] = (np_card_rect){key->offset.x, key->offset.y, key->size.width, key->size.height};
  }
  if (!np_card_geometry_make_skin_cached(a, keys, g)) return false;
  if (g->clip.count && !g->clip.stock) {   /* the raster takes the contour's whole width; the text cells stay inside the inscribed window */
    double left = g->clip.point[0].x, right = left;
    for (int i = 1; i < g->clip.count; i++) { left = fmin(left, g->clip.point[i].x); right = fmax(right, g->clip.point[i].x); }
    g->band.x = (int)floor(left);
    g->band.w = (int)ceil(right) - g->band.x;
  }
  for (int j = 0; j < a->kml->button_count; j++)   /* never cover a key, a switch or the display */
    if (a->kml->button[j]) {
      kml_button_t *k = a->kml->button[j];
      if (np_card_rect_overlap(g->band, (np_card_rect){k->offset.x, k->offset.y, k->size.width, k->size.height})) return false;
    }
  for (int j = 0; j < KML_MAX_SWITCH; j++)
    if (a->kml->kswitch[j]) {
      kml_switch_t *k = a->kml->kswitch[j];
      if (np_card_rect_overlap(g->band, (np_card_rect){k->offset.x, k->offset.y, k->size.width, k->size.height})) return false;
    }
  return !np_card_rect_overlap(g->band, (np_card_rect){a->kml->display_offset.x, a->kml->display_offset.y,
                                                       a->kml->display_size.width, a->kml->display_size.height});
}

/* The drawn card of the card on the band: its sidecar drawing from the cards folder, or one drawn from the slot's lettering. */
static void band_bind(npq_card_band *b, np_app *a, npq_card_catalog *c) {
  if (b->active && a->sim == b->active_sim && b->active_revision == a->card_revision) return;
  np_card_vector_free(&b->drawn);
  memset(&b->drawn, 0, sizeof b->drawn);
  b->active = true;
  b->active_sim = a->sim;
  b->active_revision = a->card_revision;
  b->has_drawn = false;
  b->show_text = false;
  const np_card_slot *s = np_card_band(a);
  if (!s) return;
  if (!s->labelled && *s->id && c)
    for (unsigned l = 0; l < c->count; l++)
      for (size_t i = 0; i < np_card_count(c->libraries[l]); i++) {
        const np_card_entry *e = np_card_entry_at(c->libraries[l], i);
        if (strcmp(e->pac, s->pac) || strcmp(e->card, s->id) || strcmp(e->file, s->file)) continue;
        char path[4096];
        if (np_card_data_path(c->libraries[l], i, path, sizeof path)) b->has_drawn = np_card_vector_load_sidecar(path, &b->drawn);
        goto ready;
      }
ready:
  if (b->has_drawn || s->labelled || !*s->id || s->source_hp65) {
    np_card_vector_slot(a, &b->drawn, b->has_drawn);
    b->has_drawn = true;
  }
}

bool npq_band_info_get(npq_card_band *b, npq_app *an, npq_card_catalog *c, npq_band_info *out) {
  np_app *a = APP(an);
  np_card_geometry g;
  const np_card_slot *s = np_card_band(a);
  if (!b || !s || !a->kml || !band_geometry(a, &g)) return false;
  band_bind(b, a, c);
  memset(out, 0, sizeof *out);
  const np_card_rect *r[] = {&g.band, &g.title, &g.label[0], &g.label[1], &g.label[2], &g.label[3], &g.label[4]};
  int *to[] = {out->band, out->title, out->label[0], out->label[1], out->label[2], out->label[3], out->label[4]};
  for (int i = 0; i < 7; i++) { to[i][0] = r[i]->x; to[i][1] = r[i]->y; to[i][2] = r[i]->w; to[i][3] = r[i]->h; }
  out->clip_count = g.clip.count;
  out->clip_stock = g.clip.stock;
  for (int i = 0; i < g.clip.count; i++) { out->clip[i][0] = g.clip.point[i].x; out->clip[i][1] = g.clip.point[i].y; }
  memcpy(out->insets, g.insets, sizeof out->insets);
  out->has_picture = b->has_drawn;
  out->show_text = b->show_text;
  out->hp65 = np_card_band_hp65(a);
  out->clipped = s->clipped;
  snprintf(out->title_text, sizeof out->title_text, "%s", s->title);
  snprintf(out->name, sizeof out->name, "%s", s->name);
  for (int i = 0; i < 5; i++) snprintf(out->labels[i], sizeof out->labels[i], "%s", s->labels[i]);
  return true;
}

static np_card_clip band_device_clip(const npq_band_info *info, const int content[4], const np_app *a, const int band[4]) {
  np_card_clip result = {.count = info->clip_count, .stock = info->clip_stock};
  const double sx = content[2] / (double)a->width, sy = content[3] / (double)a->height;
  for (int i = 0; i < info->clip_count; i++) {
    result.point[i].x = content[0] + info->clip[i][0] * sx - band[0];
    result.point[i].y = content[1] + info->clip[i][1] * sy - band[1];
  }
  return result;
}

bool npq_band_click(npq_card_band *b, const npq_band_info *info, int x, int y) {
  if (!b || !b->has_drawn || !info) return false;
  if (x < info->band[0] || x >= info->band[0] + info->band[2] || y < info->band[1] || y >= info->band[1] + info->band[3]) return false;
  if (info->clip_count) {   /* inside the holder's contour (even-odd is enough for a simple polygon) */
    bool inside = false;
    for (int i = 0, j = info->clip_count - 1; i < info->clip_count; j = i++)
      if (((info->clip[i][1] > y) != (info->clip[j][1] > y)) &&
          (x < (info->clip[j][0] - info->clip[i][0]) * (y - info->clip[i][1]) / (info->clip[j][1] - info->clip[i][1]) + info->clip[i][0]))
        inside = !inside;
    if (!inside) return false;
  }
  b->show_text = !b->show_text;
  return true;
}

/* The opening the card shows through: the holder's contour, or (a tray, an HP-65 card in another holder) the face's insets. */
static bool band_opening(const npq_card_band *b, np_app *a, const npq_band_info *info, const int content[4], const int band[4],
                         np_card_clip *opening, uint8_t **mask) {
  const int w = band[2], h = band[3];
  const bool handheld = strcmp(a->kml->model, "97") != 0;
  *mask = NULL;
  memset(opening, 0, sizeof *opening);
  if (info->clip_count) {
    *opening = band_device_clip(info, content, a, band);
    *mask = malloc((size_t)w * h);
    if (!*mask || !np_card_clip_mask(opening, w, h, *mask)) { free(*mask); *mask = NULL; return false; }
  } else if (!handheld || b->drawn.source_hp65) {
    const double scale = b->drawn.source_hp65 ? w / (double)info->band[2] : 0;
    *opening = (np_card_clip){.count = 4, .point = {{lround(info->insets[0] * scale), 0}, {w - lround(info->insets[1] * scale), 0},
                                                      {w - lround(info->insets[2] * scale), h}, {lround(info->insets[3] * scale), h}}};
  }
  return true;
}

/* Straight ARGB in, the opening's coverage applied, premultiplied out (what QImage::Format_ARGB32_Premultiplied holds). */
static void band_premultiply(uint32_t *pixels, int w, int h, const uint8_t *mask) {
  for (size_t i = 0; i < (size_t)w * h; i++) {
    const uint32_t p = pixels[i];
    unsigned alpha = p >> 24;
    if (mask) alpha = (alpha * mask[i] + 127) / 255;
    uint32_t out = alpha << 24;
    for (int shift = 0; shift < 24; shift += 8) out |= ((((p >> shift) & 255) * alpha + 127) / 255) << shift;
    pixels[i] = out;
  }
}

bool npq_band_picture(npq_card_band *b, npq_app *an, const npq_band_info *info, const int content[4], const int band[4], uint32_t *out) {
  np_app *a = APP(an);
  const int w = band[2], h = band[3];
  if (!b || !b->has_drawn || b->show_text || w < 1 || h < 1 || w > 16384 || h > 16384) return false;
  const bool handheld = strcmp(a->kml->model, "97") != 0;
  const double key_a = content[0] + (info->label[0][0] + info->label[0][2] * 0.5) * content[2] / (double)a->width - band[0];
  const double key_e = content[0] + (info->label[4][0] + info->label[4][2] * 0.5) * content[2] / (double)a->width - band[0];
  np_card_clip opening;
  uint8_t *mask;
  if (!band_opening(b, a, info, content, band, &opening, &mask)) return false;
  memset(out, 0, (size_t)w * h * sizeof *out);
  b->drawn.inserted_scale = a->kml->card_scale;
  const bool ok = np_card_vector_inserted_in_holder(&b->drawn, out, w, h, handheld, key_a, key_e, opening.count ? &opening : NULL);
  if (ok) band_premultiply(out, w, h, opening.stock ? NULL : mask);
  free(mask);
  return ok;
}

bool npq_band_text_finish(npq_card_band *b, npq_app *an, const npq_band_info *info, const int content[4], const int band[4], uint32_t *pixels) {
  np_app *a = APP(an);
  const int w = band[2], h = band[3];
  if (!b || w < 1 || h < 1) return false;
  np_card_clip opening;
  uint8_t *mask;
  if (!band_opening(b, a, info, content, band, &opening, &mask)) return false;
  const bool ok = np_card_vector_clip(pixels, w, h, info->hp65, info->clipped, 0);
  if (ok) band_premultiply(pixels, w, h, mask);
  free(mask);
  return ok;
}

bool npq_card_preview(npq_card_catalog *c, int library, int index, int width, int height, uint32_t background, uint32_t *out) {
  if (!valid_card(c, library, index) || width < 8 || height < 2) return false;
  char path[4096];
  np_card_vector v;
  memset(&v, 0, sizeof v);
  if (!np_card_data_path(c->libraries[library], (size_t)index, path, sizeof path) || !np_card_vector_load_sidecar(path, &v)) return false;
  const bool ok = np_card_vector_paint(&v, out, width, height, 0xff000000u | background);
  np_card_vector_free(&v);
  return ok;
}

struct text_adapter { npq_text_measure measure; void *context; };
static bool text_measure_thunk(void *o, const char *t, int px, np_card_text_metrics *m) {
  struct text_adapter *ad = o;
  npq_text_metrics q;
  if (!ad->measure(ad->context, t, px, &q)) return false;
  *m = (np_card_text_metrics){q.advance, q.ink_left, q.ink_right, q.ascent, q.descent, q.line_height};
  return true;
}
int npq_card_text_runs(const char *text, double x, double y, double w, double h, int desired_px, npq_text_measure measure, void *context,
                       npq_text_run *runs, int max, int *font_px) {
  np_card_text_layout layout;
  struct text_adapter ad = {measure, context};
  if (desired_px < 8) desired_px = 8;
  if (desired_px > 128) desired_px = 128;
  if (!np_card_text_fit_shifted(text, (np_card_text_box){x + 1, y + 1, w - 2, h - 2}, desired_px, 8, NP_CARD_TEXT_LINES, NP_CARD_TEXT_CENTER,
                                text_measure_thunk, &ad, &layout)) return 0;
  int n = 0;
  if (font_px) *font_px = layout.font_px;
  for (unsigned i = 0; i < layout.count && n < max; i++) {
    snprintf(runs[n].text, sizeof runs[n].text, "%s", layout.runs[i].text);
    runs[n].x = layout.runs[i].x;
    runs[n].baseline = layout.runs[i].baseline;
    runs[n].gold = layout.runs[i].gold;
    n++;
  }
  return n;
}

/* ---- Settings that belong to the core ---- */
#include "../../src/dis_dialect.h"
#include "../keymap.h"
int npq_dialect_count(void) { return np_dialect_count(); }
int npq_dialect_get(void) { return (int)np_dialect_get(); }
bool npq_keymap_alphabetic(void) { return np_get_keymap_scheme() == NP_KEYMAP_ALPHABETIC; }
const char *npq_dialect_description(int dialect) { return np_dialect_description((np_dialect_t)dialect); }
bool npq_dialect_supported(const npq_app *a, int dialect) {
  if (!a || !CAPP(a)->sim) return true;
  const arch_t arch = (arch_t)calcdef_get_arch(sim_get_calcdef(CAPP(a)->sim));
  return arch == ARCH_MAX || np_dialect_supported(arch, (np_dialect_t)dialect);
}
void npq_dialect_set(int dialect) { np_dialect_set((np_dialect_t)dialect); }
void npq_set_keymap_scheme(npq_app *a, bool alphabetic) {
  np_set_keymap_scheme(alphabetic ? NP_KEYMAP_ALPHABETIC : NP_KEYMAP_SEMANTIC);
  if (a) np_keymap_labels_refresh(APP(a));   /* the names follow the map */
}
void npq_set_host_clock(bool on) {
  np_hp41_set_host_clock(on);
  np_hp75_set_host_clock(on);
}
bool npq_host_clock(void) { return np_hp41_host_clock(); }
void npq_set_paper_blue(npq_app *a, bool blue) {
  if (!a || APP(a)->paper_blue == blue) return;
  APP(a)->paper_blue = blue;
  APP(a)->paper_dirty = true;
}

/* ---- View > Back Label and View > Overlay ---- */
bool npq_back_available(const npq_app *a) { return a && CAPP(a)->kml && np_back_diagram_available(CAPP(a)->kml->model); }
static const char *back_model(const npq_app *a, bool portrait) {
  const char *base = np_back_diagram_id(CAPP(a)->kml->model, CAPP(a)->kml->title);
  return np_back_diagram_orient(base, portrait);
}
bool npq_back_size(const npq_app *a, bool portrait, int *w, int *h) {
  return npq_back_available(a) && np_back_diagram_size(back_model(a, portrait), w, h) && *w > 0 && *h > 0;
}
uint32_t *npq_back_render(const npq_app *a, int width, int height, int *w, int *h) {
  if (!npq_back_available(a) || width < 1 || height < 1) return NULL;
  const char *model = back_model(a, height > width);
  int dw = 0, dh = 0;
  if (!np_back_diagram_size(model, &dw, &dh) || dw <= 0 || dh <= 0) return NULL;
  double scale = (double)width / dw;
  if ((double)height / dh < scale) scale = (double)height / dh;
  if (scale < 1.0 / 64) scale = 1.0 / 64;
  if (scale > 16) scale = 16;
  *w = (int)(dw * scale + 0.5); *h = (int)(dh * scale + 0.5);
  if (*w < 1) *w = 1;
  if (*h < 1) *h = 1;
  return np_back_diagram_render_view(model, scale, 0, 0, *w, *h);
}
bool npq_overlay_open_library(const char *index_path, char *error, size_t size) { return np_overlay_library_open(index_path, error, size); }
bool npq_overlay_available(npq_app *a) { return a && np_overlay_available(APP(a)); }
size_t npq_overlay_count(void) { return np_overlay_count(); }
const char *npq_overlay_name(size_t i) { return np_overlay_entry_at(i)->name; }
const char *npq_overlay_group(size_t i) { return np_overlay_entry_at(i)->group; }
bool npq_overlay_fits(const npq_app *a, size_t i) { return a && np_overlay_entry_fits(CAPP(a), i); }
size_t npq_overlay_group_count(void) { return np_overlay_group_count(); }
const char *npq_overlay_group_name(size_t g) { return np_overlay_group_name(g); }
bool npq_overlay_group_fits(const npq_app *a, size_t g) { return a && np_overlay_group_fits(CAPP(a), g); }
bool npq_overlay_grouped(const npq_app *a) { return a && np_overlay_menu_grouped(CAPP(a)); }
size_t npq_overlay_module_entries(npq_app *a, int *out, size_t max) { return a ? np_overlay_module_entries(APP(a), out, max) : 0; }
int npq_overlay_choice(const npq_app *a) { return a ? np_overlay_choice(CAPP(a)) : -1; }
bool npq_overlay_choose(npq_app *a, int index, char *error, size_t size) { return a && np_overlay_choose(APP(a), index, error, size); }
bool npq_overlay_choose_text(npq_app *a, const char *text, size_t length, char *error, size_t size) {
  return a && np_overlay_choose_text(APP(a), text, length, error, size);
}

/* ---- the HP printer font on the paper ---- */
_Static_assert(NPQ_PAPER_COLUMNS == NP_PAPER_WIDTH && NPQ_PAPER_FEED == NP_PAPER_FEED_ROWS && NPQ_PAPER_SLOT == NP_PAPER_SLOT_ROWS &&
               NPQ_PAPER_LEAD == NP_PAPER_LEAD_ROWS, "the bridge's paper geometry is the core's");
_Static_assert(sizeof(npq_paper_cell) == sizeof(np_paper_cell), "the bridge's paper cell is the core's");
bool npq_paper_font_applies(const npq_app *a) { return a && np_paper_font_applies(CAPP(a)); }
bool npq_paper_font_optional(const npq_app *a) { return a && np_paper_font_optional(CAPP(a)); }
bool npq_paper_font_draw(const npq_app *a, bool font, bool font41) { return a && np_paper_font_draw(CAPP(a), font, font41); }
int npq_paper_cells(const npq_app *a, unsigned line, npq_paper_cell *cells, int max) {
  return a ? np_paper_line_cells(CAPP(a), line, (np_paper_cell *)cells, max) : -1;
}
const uint8_t *npq_paper_tape(const npq_app *a) { return a ? CAPP(a)->paper : NULL; }
static npq_paper_font_fn paper_font_fn;
static bool paper_font_trampoline(const np_app *a, unsigned first, int lines, int samples, uint32_t *pixels) {
  if (!paper_font_fn || !a->paper || lines <= 0 || samples <= 0) return false;
  uint8_t *cover = malloc((size_t)NP_PAPER_WIDTH * samples * NP_PAPER_SLOT_ROWS * samples * lines);
  if (!cover) return false;
  const bool ok = paper_font_fn((const npq_app *)a, first, lines, samples, cover);
  if (ok) np_paper_font_compose(a, first, lines, samples, cover, pixels);   /* the ROM dots stay where the font draws nothing */
  free(cover);
  return ok;
}
void npq_paper_font_use(npq_app *a, npq_paper_font_fn fn) {
  if (!a) return;
  paper_font_fn = fn;
  np_app *app = APP(a);
  if ((app->paper_font_raster != NULL) == (fn != NULL)) return;
  app->paper_font_raster = fn ? paper_font_trampoline : NULL;
  app->paper_dirty = true;
}

bool npq_face_paper(const npq_app *an, int rect[4], int *visible_rows, double *first_row) {
  const np_app *a = CAPP(an);
  if (!a || !a->kml || !a->kml->has_paper || a->printer.back || a->width <= 0 || a->height <= 0) return false;
  const int rows = np_paper_dot_rows(a->kml);
  if (rows <= 0 || rows > 4096) return false;
  const int visible = np_paper_visible_dot_rows(a);
  if (visible <= 0 || visible > rows) return false;
  rect[0] = a->kml->paper_offset.x; rect[1] = a->kml->paper_offset.y;
  rect[2] = a->kml->paper_size.width; rect[3] = a->kml->paper_size.height;
  *visible_rows = visible;
  const unsigned lines = a->paper_lines > NP_PAPER_LINES ? NP_PAPER_LINES : a->paper_lines;
  *first_row = (double)np_paper_tape_rows(lines) - visible;
  return true;
}

unsigned npq_layout_serial(const npq_app *a) { return a ? CAPP(a)->layout_serial : 0; }

bool npq_catalog_resolve(const char *name, char *path, size_t size) {
  if (!name || !*name || !size) return false;
  char want[64];
  snprintf(want, sizeof want, "%s", name);
  for (char *c = want; *c; c++) *c = (char)tolower((unsigned char)*c);
  const np_known_calculator *item = np_known_folder(&catalog, want);
  if (!item) item = np_known_find(&catalog, want);
  if (!item && want[0] == 'h' && want[1] == 'p') {   /* "hp97" for "97" */
    const char *rest = want + 2 + (want[2] == '-' || want[2] == '_');
    item = np_known_folder(&catalog, rest);
    if (!item) item = np_known_find(&catalog, rest);
  }
  if (!item) return false;
  snprintf(path, size, "%s", item->path);
  return true;
}

void npq_catalog_names(char *out, size_t size) {
  size_t used = 0;
  if (size) out[0] = 0;
  for (unsigned i = 0; i < catalog.count && size; i++) {
    const np_known_calculator *c = &catalog.item[i];
    if (np_known_find(&catalog, c->id) != c) continue;   /* one entry per model: its default face */
    const int n = snprintf(out + used, size - used, "%s%s", used ? " " : "", c->id);
    if (n < 0 || (size_t)n >= size - used) break;
    used += (size_t)n;
  }
}

bool npq_headless_requested(int argc, char *const *argv) { return np_headless_requested(argc, argv); }
int npq_headless_run(int argc, char *const *argv, const char *default_faces) {
  return np_headless_run(argc, argv, default_faces);
}
bool npq_startup_can_load(npq_app *a) { return a && np_startup_can_load(APP(a)); }
bool npq_mod_install(npq_app *a, const char *faces, const char *spec, char *why, size_t size) {
  return a && np_mod_install(APP(a), faces, spec, why, size);
}
bool npq_program_file_load(npq_app *a, const char *path, bool *changed, char *message, size_t size) {
  return a && np_program_file_load(APP(a), path, changed, message, size);
}

const char *npq_lp_guise_label(npq_app *a) { return a ? APP(a)->guise_label : ""; }

bool npq_lp_switch_for_test(npq_app *a, const char *entry, bool backward) {
  np_app *app = APP(a);
  if (!app || !np_lp_present(app->sim)) return false;
  sim_advance(app->sim, 6000);
  for (int i = 0; i < 2; i++) {   /* clears what a power-up leaves (the HP-29C shows Error until a key clears it) */
    sim_key(app->sim, 34, true);
    sim_advance(app->sim, 600);
    sim_key(app->sim, 34, false);
    sim_advance(app->sim, 1200);
  }
  const int step = backward ? 41 : 51;   /* the - and + keys of the HP-25 face */
  const int keys[] = {62, 31};   /* 1 (held), ENTER */
  sim_key(app->sim, keys[0], true);
  sim_advance(app->sim, 13000);
  sim_key(app->sim, keys[0], false);
  sim_advance(app->sim, 1500);
  for (int i = 0; i < 18 && !strstr(np_display_text(app), entry); i++) {
    sim_key(app->sim, step, true);
    sim_advance(app->sim, 600);
    sim_key(app->sim, step, false);
    sim_advance(app->sim, 1200);
  }
  if (!strstr(np_display_text(app), entry)) return false;
  sim_key(app->sim, keys[1], true);
  sim_advance(app->sim, 600);
  sim_key(app->sim, keys[1], false);
  sim_advance(app->sim, 12000);
  return true;
}

bool npq_kml_model(const char *kml, char *model, size_t size) {
  np_skin_info info;
  char error[256];
  if (!kml || !model || !size || !np_skin_preflight(kml, &info, error, sizeof error)) return false;
  snprintf(model, size, "%s", info.model);
  return true;
}

struct npq_scaler { np_resample_cache cache; };
npq_scaler *npq_scaler_new(void) { return (npq_scaler *)calloc(1, sizeof(npq_scaler)); }
void npq_scaler_free(npq_scaler *s) {
  if (!s) return;
  np_resample_free(&s->cache);
  free(s);
}
const uint32_t *npq_scale(npq_scaler *s, const uint32_t *pixels, int width, int height, uint64_t revision, int out_w, int out_h) {
  np_resample_options options = {false, false, 0, 0};   // keep the face's own transparency
  return s ? np_resample_get(&s->cache, pixels, width, height, revision, out_w, out_h, options) : NULL;
}

bool npq_save_ready(const npq_app *a) { return a && !CAPP(a)->card_busy; }
bool npq_save_free(npq_app *a, unsigned long long now) { return np_state_save_free(APP(a), now); }
bool npq_state_save_auto(npq_app *a, const char *path) { return np_state_save_auto(APP(a), path); }
void npq_release(npq_app *a) { np_release(APP(a)); }

static void parent_folder(char *path) { char *slash = strrchr(path, '/'); if (slash) *slash = 0; }
size_t npq_debug_pacs(const char *root, char *out, size_t size) {
  if (!out || !size) return 0;
  size_t used = 0;
  out[0] = 0;
  if (!root || !*root)
    return (size_t)snprintf(out, size, "\n\nCould not locate faceplates or calculators beside the executable or in the working directory.");
  used += (size_t)snprintf(out + used, size - used, "\n\nFaceplate pacs searched beside faceplates in %s\n(faceplate-pacs and */faceplate-pacs).", root);
  for (unsigned i = 0; i < catalog.count && used < size - 1; ++i) {
    const np_known_calculator *item = &catalog.item[i];
    if (!item->pac[0]) continue;
    unsigned j = 0;
    while (j < i && strcmp(item->pac, catalog.item[j].pac)) j++;
    if (j != i) continue;
    char path[4096];
    snprintf(path, sizeof path, "%s", item->path);
    parent_folder(path);
    parent_folder(path);
    used += (size_t)snprintf(out + used, size - used, "\n%s: %s/manifest.xml", item->pac_title[0] ? item->pac_title : item->label, path);
  }
  return used < size ? used : size - 1;
}

_Static_assert(sizeof(npq_hpil_devices) == sizeof(np_hp75_hpil) && NPQ_HPIL_PATH == NP_HP75_HPIL_PATH &&
               NPQ_HPIL_DISC == NP_HP75_DISC && NPQ_HPIL_PRINTER == NP_HP75_PRINTER && NPQ_HPIL_DOSLINK == NP_HP75_DOSLINK &&
               NPQ_HPIL_DISC2 == NP_HP75_DISC2, "npq_hpil_devices follows np_hp75_hpil");
void npq_hpil_devices_get(const npq_app *a, npq_hpil_devices *h) { np_hp75_get_hpil(CAPP(a), (np_hp75_hpil *)h); }
void npq_hpil_devices_set(npq_app *a, const npq_hpil_devices *h) {
  np_hp75_hpil_defaults((const np_hp75_hpil *)h);
  np_hp75_set_hpil(APP(a), (const np_hp75_hpil *)h);
}
void npq_hpil_devices_defaults(const npq_hpil_devices *h) { np_hp75_hpil_defaults((const np_hp75_hpil *)h); }
unsigned npq_hpil_devices_refused(const npq_app *a) { return np_hp75_hpil_refused(CAPP(a)); }
uint64_t npq_hp75_disc_stamp(const npq_app *a, unsigned drive) { return np_hp75_disc_stamp(CAPP(a), drive); }
bool npq_hpil_check_image(const char *path, char *about, size_t size) { return np_hp75_check_image(path, about, size); }
bool npq_hpil_new_image(const char *path, unsigned medium, char *error, size_t size) { return np_hp75_new_image(path, medium, error, size); }
size_t npq_hpil_media(char *names, size_t each, size_t capacity, unsigned *default_index) {
  if (default_index) *default_index = NP_HP75_MEDIUM_DEFAULT;
  for (unsigned i = 0; i < np_hp75_medium_count && i < capacity; i++) snprintf(names + i * each, each, "%s", np_hp75_media[i].name);
  return np_hp75_medium_count < capacity ? np_hp75_medium_count : capacity;
}
bool npq_hpil_doslink_error(npq_app *a) { return np_hp75_doslink_error(APP(a)); }
void npq_hpil_doslink_clear(npq_app *a) { np_hp75_doslink_clear(APP(a)); }
