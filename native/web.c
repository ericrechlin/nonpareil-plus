/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Emscripten/WebAssembly bridge for the Nonpareil native core.
 *
 * Mirrors the Android JNI bridge (native/android.c): a thin, single-
 * instance facade over the portable core in native/app.c.  The page owns
 * the single simulator; all entry points run on the JS thread.
 *
 * Conventions:
 *  - Paths name files in Emscripten MEMFS; the frontend stages uploads
 *    with FS.writeFile and reads results with FS.readFile, so no byte
 *    copies are marshalled through this bridge.
 *  - Text results point at bridge-owned storage and stay valid only
 *    until the next bridge call; the frontend copies them immediately.
 *  - Integer returns are C booleans unless documented otherwise.
 */
#include "hp41_font.h"
#include "app.h"
#include "browser_paste.h"
#include "back_diagram.h"
#include "hp41_ports.h"
#include "hp41_module_browser.h"
#include "hp41_card.h"
#include "hp41_rom.h"
#include "keymap.h"
#include "program_loader.h"
#include "program_library.h"
#include "hp_docs.h"
#include "program_editor.h"
#include "program_mnemonic_catalog.h"
#include "face.h"
#include "overlay.h"
#include "firmware.h"
#include "panamatik.h"
#include "paper_render.h"
#include "resample.h"
#include "paper_text.h"
#include "audio.h"
#include "card_library.h"
#include "card_presentation.h"
#include "card_text.h"
#include "card_vector.h"
#include "card_catalog_limits.h"
#include "register_rows.h"
#include "breakpoint.h"
#include "debug.h"
#include "user_registers.h"
#include "nut_ram.h"
#include "flag_info.h"
#include "debug_view.h"
#include "dis_dialect.h"
#include "hp41_power.h"
#include "hp41_program.h"
#include "memory_edit.h"
#include "mod1_file.h"
#include "module_info.h"
#include "pause_notice.h"
#include "skin_switch.h"
#include "state_io.h"
#include "trace.h"
#include <emscripten/emscripten.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Checked before any frontend simulator/FS call. Old or mispaired generated
 * wrappers must not silently dispatch through a different minified ABI. */
EMSCRIPTEN_KEEPALIVE
int npw_bridge_abi(void) { return 0x4e505711; }

static char open_bridge_error[640];

static np_app *app;
static np_program_editor editor;
/* Bumped whenever the running core changes (open, open-with-state, an
   in-place state restore): paper revisions are per-core and repeat, so the
   page keys its decoded-paper caches on this too. */
static unsigned core_generation;

/* The same skin-coordinate geometry used by Win32. Reject custom layouts
 * whose proposed band covers any actual control or the LCD. No added strip. */
EMSCRIPTEN_KEEPALIVE
const char *npw_card_band_geometry(void) {
  static char result[2048];
  np_card_geometry geometry;
  np_card_rect keys[5];
  if (!app) return "null";
  for (int i = 0; i < 5; i++) {
    kml_button_t *key = NULL;
    for (int j = 0; j < app->kml->button_count; j++)
      if (app->kml->button[j] && app->kml->button[j]->user_keycode == 11 + i) {
        key = app->kml->button[j]; break;
      }
    if (!key) return "null";
    keys[i] = (np_card_rect){key->offset.x, key->offset.y,
                           key->size.width, key->size.height};
  }
  if (!np_card_geometry_make_skin(app, keys, &geometry)) return "null";
  for (int j = 0; j < app->kml->button_count; j++) {
    kml_button_t *key = app->kml->button[j];
    if (key && np_card_rect_overlap(geometry.band, (np_card_rect){
        key->offset.x, key->offset.y, key->size.width, key->size.height})) return "null";
  }
  for (int j = 0; j < KML_MAX_SWITCH; j++) {
    kml_switch_t *key = app->kml->kswitch[j];
    if (key && np_card_rect_overlap(geometry.band, (np_card_rect){
        key->offset.x, key->offset.y, key->size.width, key->size.height})) return "null";
  }
  if (np_card_rect_overlap(geometry.band, (np_card_rect){
      app->kml->display_offset.x, app->kml->display_offset.y,
      app->kml->display_size.width, app->kml->display_size.height})) return "null";
  np_card_rect boxes[12] = {geometry.band, geometry.title};
  for (int i = 0; i < 5; i++) { boxes[2+i] = geometry.label[i]; boxes[7+i] = keys[i]; }
  char *out = result;
  *out++ = '[';
  for (int i = 0; i < 12; i++) {
    np_card_rect r = boxes[i];
    out += sprintf(out, "%s[%d,%d,%d,%d]", i ? "," : "", r.x, r.y, r.w, r.h);
  }
  const int *clip = geometry.insets;
  if (geometry.clip.stock) {
    out += sprintf(out, ",null,[");
    for (int i = 0; i < geometry.clip.count; i++)
      out += sprintf(out, "%s[%.3f,%.3f]", i ? "," : "",
                     geometry.clip.point[i].x, geometry.clip.point[i].y);
    *out++ = ']';
  } else if (clip[0] || clip[1] || clip[2] || clip[3])
    out += sprintf(out, ",[%d,%d,%d,%d]", clip[0], clip[1], clip[2], clip[3]);
  strcpy(out, "]");
  return result;
}

static np_register_rows web_registers;
static uint64_t register_topology, register_generation = 1;
static void register_invalidate(void) {
  free(web_registers.rows);
  web_registers.rows = NULL;
  web_registers.count = 0;
  register_topology = 0;
  /* Exhaustion disables handles instead of ever reusing an old identity. */
  if (register_generation) ++register_generation;
}
static bool register_sync(void) {
  uint64_t topology = np_rr_topology(app);
  if (topology != register_topology) {
    register_invalidate();
    if (!np_rr_build(app, &web_registers)) return false;
    register_topology = topology;
  }
  return app && register_generation;
}
static bool register_address_valid(const np_register_row *r) {
  if (!app || r->bits < 1 || r->bits > 64 || r->index < 0) return false;
  if (r->kind == NP_RR_RAM) { uint64_t value; return np_rr_read(app, r, &value); }
  if (r->kind != NP_RR_REGISTER || r->chip < 0 || r->reg < 0) return false;
  chip_t *chip = np_rr_chip(app, r->chip);
  if (!chip || r->reg >= sim_get_reg_count(app->sim, chip)) return false;
  const reg_info_t *info = sim_get_register_info(app->sim, chip, r->reg);
  return info && info->element_bits == r->bits && r->index < info->array_element_count;
}

/* Scratch text storage: one buffer, realloc'ed on demand, returned to JS
 * as a pointer the caller copies out before the next bridge call. */
static char *scratch;
static size_t scratch_size;
static char *scratch_text(size_t need) {
  if (need > scratch_size) {
    char *grown = realloc(scratch, need);
    if (!grown)
      return NULL;
    scratch = grown;
    scratch_size = need;
  }
  if (scratch)
    scratch[0] = '\0';
  return scratch;
}

int npw_open_skin(const char *kml_path, const char *state_path,
                  const char *skin_path);

/* Transactional: the candidate is fully opened first; the previous
 * calculator is closed only on success, so a failed load (bad KML,
 * missing ROM) leaves the running calculator untouched. */
EMSCRIPTEN_KEEPALIVE
int npw_open(const char *kml_path) {
  return npw_open_skin(kml_path, NULL, NULL);
}

/* Transactional open with the candidate's own saved state applied, and
 * (the New on a loaded skin) an optional presentation skin
 * attached, all BEFORE the previous calculator is replaced: a corrupt or
 * rejected state, or a skin the calculator refuses, discards only the
 * candidate, and the old calculator, its skin and its session continue
 * untouched. */
/* The page's "Blue Print Color" setting (on by default). Every calculator
 * opened afterward takes it, so the printer drawn on the faceplate (the
 * moving paper in np_paper_render) prints in the same ink as the Printer
 * tab, as Win32 does from its window setting. */
static bool paper_blue = true;

EMSCRIPTEN_KEEPALIVE
void npw_set_paper_blue(int on) {
  paper_blue = on != 0;
  if (app && app->paper_blue != paper_blue) {
    app->paper_blue = paper_blue;
    app->paper_dirty = true;
  }
}

/* The page's printer font, on the paper the printhead of a Default face
 * moves over (np_paper_render), as on the Printer tab: the page rasterizes the font's
 * coverage (Module.paperFontCoverage, app.js) and the ROM dots stay where it draws
 * nothing. The page turns it on only once HPprinter.ttf has loaded. */
static bool paper_font;

EM_JS(int, web_paper_font_js, (unsigned first, int lines, int samples, uint8_t *out, int size), {
  const coverage = Module['paperFontCoverage'];
  if (typeof coverage !== 'function') return 0;
  const values = coverage(first, lines, samples);
  if (!values || values.length !== size) return 0;
  HEAPU8.set(values, out);
  return 1;
});
static bool web_paper_font(const np_app *a, unsigned first, int lines, int samples,
                           uint32_t *pixels) {
  if (!a->paper || lines <= 0 || samples <= 0)
    return false;
  int size = NP_PAPER_WIDTH * samples * NP_PAPER_SLOT_ROWS * samples * lines;
  uint8_t *font = malloc((size_t)size);
  bool ok = font && web_paper_font_js(first, lines, samples, font, size);
  if (ok)
    np_paper_font_compose(a, first, lines, samples, font, pixels);
  free(font);
  return ok;
}

EMSCRIPTEN_KEEPALIVE
void npw_set_paper_font(int on) {
  paper_font = on != 0;
  if (app && (app->paper_font_raster != NULL) != paper_font) {
    app->paper_font_raster = paper_font ? web_paper_font : NULL;
    app->paper_dirty = true;
  }
}

EMSCRIPTEN_KEEPALIVE
int npw_open_state(const char *kml_path, const char *state_path) {
  return npw_open_skin(kml_path, state_path, NULL);
}

EMSCRIPTEN_KEEPALIVE
int npw_open_skin(const char *kml_path, const char *state_path,
                  const char *skin_path) {
  np_app *candidate = np_open(kml_path);
  if (!candidate) {
    snprintf(open_bridge_error, sizeof open_bridge_error, "%s",
             np_open_error());
    return 0;
  }
  if (state_path && *state_path &&
      !np_state_restore(candidate, state_path)) {
    const char *notice = np_state_notice();
    snprintf(open_bridge_error, sizeof open_bridge_error,
             "Saved state rejected: %s", *notice ? notice : state_path);
    np_close(candidate);
    return 0;
  }
  if (skin_path && *skin_path) {
    char skin_error[512];
    if (!np_select_skin(candidate, skin_path, skin_error, sizeof skin_error)) {
      snprintf(open_bridge_error, sizeof open_bridge_error,
               "Skin rejected: %s",
               skin_error[0] ? skin_error : skin_path);
      np_close(candidate);
      return 0;
    }
  }
  open_bridge_error[0] = '\0';
  np_editor_close(&editor);
  if (app)
    np_close(app);
  app = candidate;
  app->paper_blue = paper_blue;
  app->paper_font_raster = paper_font ? web_paper_font : NULL;
  core_generation++;
  register_invalidate();
  return 1;
}

EMSCRIPTEN_KEEPALIVE
const char *npw_open_error(void) { return open_bridge_error; }

EMSCRIPTEN_KEEPALIVE
void npw_close(void) {
  np_editor_close(&editor);
  if (app) {
    np_close(app);
    app = NULL;
    register_invalidate();
  }
}

/* Diagnostic from the most recent open/restore transaction. */
EMSCRIPTEN_KEEPALIVE
const char *npw_error(void) { return open_bridge_error; }

EMSCRIPTEN_KEEPALIVE
const char *npw_active_model(void) { return np_active_model(app); }
EMSCRIPTEN_KEEPALIVE
const char *npw_model(void) { return app && app->kml ? app->kml->model : ""; }

EMSCRIPTEN_KEEPALIVE
const char *npw_title(void) { return app && app->kml && app->kml->title ? app->kml->title : ""; }

/* 1 while a magnetic-card chip or the HP-65 program-card controller is
 * present, so the frontend can show only the panels the model supports;
 * future HP-10/HP-01 worker models surface through the same flags. */
EMSCRIPTEN_KEEPALIVE
int npw_has_card(void) { return (np_capabilities(app) & NP_CAP_CARD) != 0; }
EMSCRIPTEN_KEEPALIVE
int npw_has_hp41_card(void) { return (np_capabilities(app) & NP_CAP_HP41_CARD_READER) != 0; }
EMSCRIPTEN_KEEPALIVE
const char *npw_hp41_data_track(const char *path, int write) {
  static char result[257];
  result[0] = np_hp41_data_track(app, path, write != 0, result + 1, sizeof result - 1) ? '1' : '0';
  return result;
}
/* The HP-75C takes typed text, capitals as typed, not KML scancodes. */
EMSCRIPTEN_KEEPALIVE
int npw_types_text(void) { return np_is_hp75(app) ? 1 : 0; }
EMSCRIPTEN_KEEPALIVE
int npw_has_printer(void) { return (np_capabilities(app) & NP_CAP_PRINTER) != 0; }
/* 1 while the HP printer font setting is for the
 * open model's printer, which decodes to text (the 19C, 91, 92, 95C, 97 and
 * HP-10) and, now, the HP-41's thermal 82143A as
 * an option off by default (npw_paper_font_optional). The 82240A/B have no
 * on-screen tape: the page leaves the setting out. */
EMSCRIPTEN_KEEPALIVE
int npw_has_paper_text(void) { return (np_capabilities(app) & NP_CAP_PAPER_TEXT) != 0; }
/* 1 while the font is only an option on the open model (the HP-41's thermal
 * 82143A): the page stores and reads its choice apart from the built-in
 * printers' paper style, and draws the font only when it was chosen. */
EMSCRIPTEN_KEEPALIVE
int npw_paper_font_optional(void) { return (np_capabilities(app) & NP_CAP_PAPER_FONT_OPTIONAL) != 0; }
EMSCRIPTEN_KEEPALIVE
int npw_has_module_ports(void) { return (np_capabilities(app) & NP_CAP_HP41) != 0; }

EMSCRIPTEN_KEEPALIVE
int npw_width(void) { return app ? app->width : 0; }

EMSCRIPTEN_KEEPALIVE
int npw_height(void) { return app ? app->height : 0; }

EMSCRIPTEN_KEEPALIVE
const uint8_t *npw_pixels(void) {
  return app ? (const uint8_t *)app->pixels : NULL;
}

EMSCRIPTEN_KEEPALIVE
int npw_render(void) { return app ? np_render(app) : 0; }

/* Adaptive faces (doc/native/adaptive-skins-poc.md): the page renders them at
 * the canvas's device-pixel size instead of scaling with CSS. */
EMSCRIPTEN_KEEPALIVE
int npw_adaptive(void) { return np_is_adaptive(app); }

EMSCRIPTEN_KEEPALIVE
int npw_design_width(void) { return np_is_adaptive(app) ? np_face_design_width(app->face) : 0; }

EMSCRIPTEN_KEEPALIVE
int npw_design_height(void) { return np_is_adaptive(app) ? np_face_design_height(app->face) : 0; }

/* 0.16: lock 0 (the canvas's shape chooses), 76 'L' or 80 'P';
 * the locked face is shown at its design size. */
EMSCRIPTEN_KEEPALIVE
void npw_set_orientation_lock(int lock) {
  if (!app) return;
  np_set_orientation_lock(app, (char)lock);
  np_show_locked_face(app);
}
/* The orientation a model was last shown in, 76 'L' or 80 'P', without a lock. */
EMSCRIPTEN_KEEPALIVE
int npw_show_orientation(int orientation) { return np_show_orientation(app, (char)orientation); }
EMSCRIPTEN_KEEPALIVE
int npw_orientation_lock(void) { return np_orientation_lock(app); }
EMSCRIPTEN_KEEPALIVE
int npw_standard_orientation(void) { return np_standard_orientation(app); }
EMSCRIPTEN_KEEPALIVE
int npw_two_orientations(void) { return np_has_two_orientations(app); }
/* The Rotate menu shows the orientation shown, 'L' or 'P'. */
EMSCRIPTEN_KEEPALIVE
int npw_shown_orientation(void) { return np_shown_orientation(app); }
/* Compact mode (np_set_compact). */
EMSCRIPTEN_KEEPALIVE
int npw_has_compact(void) { return np_has_compact(app); }
EMSCRIPTEN_KEEPALIVE
int npw_compact(void) { return np_compact(app); }
EMSCRIPTEN_KEEPALIVE
void npw_set_compact(int on) { if (app) np_set_compact(app, on != 0); }
/* View > Magnify Display, as Nonpareil+ offers it: every model but the HP-75, whose line already
 * fills its glass; one choice for each orientation ('L' or 'P'). */
EMSCRIPTEN_KEEPALIVE
int npw_has_magnify(void) { return app && !np_is_hp75(app); }
EMSCRIPTEN_KEEPALIVE
int npw_magnify(void) { return np_magnify(app); }
EMSCRIPTEN_KEEPALIVE
void npw_set_magnify_orientation(int orientation, int on) {
  np_set_magnify_orientation(app, (char)orientation, on != 0);
}
/* Show keyboard mappings (np_set_keymap_labels). */
EMSCRIPTEN_KEEPALIVE
int npw_has_keymap_labels(void) { return np_has_keymap_labels(app); }
EMSCRIPTEN_KEEPALIVE
int npw_keymap_labels(void) { return np_keymap_labels(app); }
EMSCRIPTEN_KEEPALIVE
void npw_set_keymap_labels(int on) { if (app) np_set_keymap_labels(app, on != 0); }

EMSCRIPTEN_KEEPALIVE
int npw_set_render_size(int width, int height) {
  return app && np_set_render_size(app, width, height);
}

/* View > Overlay. The overlays are files: the page
 * fetches overlays/overlays.xml and the files it lists into the virtual file system, then opens
 * the index here; the page builds its menu from the open calculator's overlays (its keyboard's
 * family, its model) and shows it while a calculator with overlays is open. */
static char overlay_error[512];
EMSCRIPTEN_KEEPALIVE
int npw_overlay_library_open(const char *index_path) {
  return np_overlay_library_open(index_path, overlay_error, sizeof overlay_error) ? (int)np_overlay_count() : -1;
}
EMSCRIPTEN_KEEPALIVE
int npw_overlay_available(void) { return np_overlay_available(app); }
EMSCRIPTEN_KEEPALIVE
int npw_overlay_count(void) { return (int)np_overlay_count(); }
EMSCRIPTEN_KEEPALIVE
const char *npw_overlay_name(int i) { return i >= 0 && np_overlay_entry_at((size_t)i) ? np_overlay_entry_at((size_t)i)->name : ""; }
EMSCRIPTEN_KEEPALIVE
const char *npw_overlay_group(int i) {   /* "" at the top level of the menu */
  const np_overlay_entry *e = i >= 0 ? np_overlay_entry_at((size_t)i) : NULL;
  return e && e->group ? e->group : "";
}
EMSCRIPTEN_KEEPALIVE
int npw_overlay_fits(int i) { return i >= 0 && np_overlay_entry_fits(app, (size_t)i); }   /* for the calculator open */
EMSCRIPTEN_KEEPALIVE
int npw_overlay_group_fits(int g) { return g >= 0 && np_overlay_group_fits(app, (size_t)g); }
EMSCRIPTEN_KEEPALIVE
int npw_overlay_menu_grouped(void) { return np_overlay_menu_grouped(app); }
EMSCRIPTEN_KEEPALIVE
int npw_overlay_group_count(void) { return (int)np_overlay_group_count(); }
EMSCRIPTEN_KEEPALIVE
const char *npw_overlay_group_name(int g) { return g >= 0 ? np_overlay_group_name((size_t)g) : ""; }
/* The overlays made for the HP-41 modules plugged in: library index k of them, -1 past the last. */
EMSCRIPTEN_KEEPALIVE
int npw_overlay_module_entry(int k) {
  int items[16];
  size_t n = app ? np_overlay_module_entries(app, items, 16) : 0;
  return k >= 0 && (size_t)k < n ? items[k] : -1;
}
EMSCRIPTEN_KEEPALIVE
int npw_overlay_choice(void) { return np_overlay_choice(app); }
EMSCRIPTEN_KEEPALIVE
int npw_overlay_choose(int index) { return np_overlay_choose(app, index, overlay_error, sizeof overlay_error); }
EMSCRIPTEN_KEEPALIVE
int npw_overlay_choose_text(const char *text, int length) {
  return length >= 0 && np_overlay_choose_text(app, text, (size_t)length, overlay_error, sizeof overlay_error);
}
EMSCRIPTEN_KEEPALIVE
const char *npw_overlay_error(void) { return overlay_error; }

EMSCRIPTEN_KEEPALIVE
const char *npw_paste_number(const char *text) { return np_browser_paste(app, text); }

EMSCRIPTEN_KEEPALIVE
const char *npw_copy_value(void) { return np_browser_copy(app); }

EMSCRIPTEN_KEEPALIVE
void npw_tick(double seconds) {
  if (app)
    np_tick(app, seconds);
}

EMSCRIPTEN_KEEPALIVE
int npw_set_speed(double ratio) { return np_set_speed(app, ratio); }

/* The speed in force (remembered per model by the page; this lets
 * the browser tests read what the core actually received). */
EMSCRIPTEN_KEEPALIVE
double npw_speed(void) { return app ? app->speed_ratio : 1.0; }

EMSCRIPTEN_KEEPALIVE
void npw_pointer(int x, int y, int down) { np_pointer(app, x, y, down); }

EMSCRIPTEN_KEEPALIVE
void npw_key(int key, int down) {
  if (!app)
    return;
  if (down || np_has_rollover(app))
    np_key(app, key, down != 0);
  else
    np_release(app);
}

EMSCRIPTEN_KEEPALIVE
int npw_rollover(void) { return np_has_rollover(app); }

EMSCRIPTEN_KEEPALIVE
void npw_input_time(double ms) { np_input_time(app, ms / 1000); }

EMSCRIPTEN_KEEPALIVE
void npw_key_identity(int source, int key, int down) {
  if (down || np_has_rollover(app)) np_key_identity(app, source, key, down != 0);
  else np_release(app);
}

EMSCRIPTEN_KEEPALIVE
void npw_pointer_id(unsigned source, int x, int y, int down) {
  np_pointer_id(app, source, x, y, down != 0);
}

/* Shared keyboard map and multi-key input (doc/native/keyboard-mapping.md). */
EMSCRIPTEN_KEEPALIVE
int npw_pointer_latch(int x, int y) { return np_pointer_latch(app, x, y); }

EMSCRIPTEN_KEEPALIVE
void npw_pointer_move(unsigned source, int x, int y) { np_pointer_move(app, source, x, y); }

/* An OFF/ON switch at (x,y), which moves only by a
   slide, so the page sends every move of a pointer that went down on it. */
EMSCRIPTEN_KEEPALIVE
int npw_power_switch_at(int x, int y) { return np_power_switch_at(app, x, y) >= 0; }

/* Settings > Expand Key Hit Areas: a press in the gap between two keys reaches the nearer one,
   as on Android (native/android.c). */
EMSCRIPTEN_KEEPALIVE
void npw_set_key_gutters(int on) { if (app) app->touch_key_gutters = on != 0; }

/* The page shows a hand over actionable controls, including sliders. */
EMSCRIPTEN_KEEPALIVE
int npw_control_at(int x, int y) { return np_hover_control_at(app, x, y); }

EMSCRIPTEN_KEEPALIVE
int npw_key_at(int x, int y) {
  if (!app || !app->kml) return 0;
  for (unsigned i = 0; i < KML_MAX_BUTTON; i++) {
    kml_button_t *b = app->kml->button[i];
    if (b && !b->virtual && x >= b->offset.x && y >= b->offset.y &&
        x < b->offset.x + b->size.width && y < b->offset.y + b->size.height)
      return 1;
  }
  return 0;
}

EMSCRIPTEN_KEEPALIVE
int npw_pointer_hold(unsigned source) { return np_pointer_hold(app, source); }

EMSCRIPTEN_KEEPALIVE
unsigned npw_latched(void) { return np_latched_count(app); }

EMSCRIPTEN_KEEPALIVE
int npw_inputs_idle(void) { return np_inputs_idle(app); }

EMSCRIPTEN_KEEPALIVE
void npw_set_keymap_scheme(int scheme) {
  if (app) np_release(app);
  np_set_keymap_scheme(scheme);
  if (app) np_keymap_labels_refresh(app);   /* the names on the keys follow the map */
}

EMSCRIPTEN_KEEPALIVE
int npw_keymap_scheme(void) { return np_get_keymap_scheme(); }

EMSCRIPTEN_KEEPALIVE
int npw_key_mapped(int key) {
  int code;
  return app && np_key_lookup(app, key, &code);
}

static char keymap_text[16384];
EMSCRIPTEN_KEEPALIVE
const char *npw_keymap_intro(void) {
  np_keyboard_intro(app, np_get_keymap_scheme(), keymap_text, sizeof keymap_text);
  return keymap_text;
}

EMSCRIPTEN_KEEPALIVE
const char *npw_keymap_help(void) {
  np_keyboard_help(app, np_get_keymap_scheme(), keymap_text, sizeof keymap_text);
  return keymap_text;
}

/* Semantic and Alphabetic give this model different keys, so there is a map to choose. */
EMSCRIPTEN_KEEPALIVE
int npw_keymap_two_schemes(void) {
  static char other[sizeof keymap_text];
  np_keyboard_help(app, NP_KEYMAP_SEMANTIC, keymap_text, sizeof keymap_text);
  np_keyboard_help(app, NP_KEYMAP_ALPHABETIC, other, sizeof other);
  return strcmp(keymap_text, other) != 0;
}

/* Program listings (native/program_loader.h): hooks for the web
   owner. npw_program_load returns the result message; npw_program_status
   the NP_PROG_* status of the last load; npw_program_readback the steps read
   back from the calculator. */
static np_program program_listing;
static np_prog_report program_result;
/* The Program Library (HP-41 RAW programs included) is offered on this model. */
EMSCRIPTEN_KEEPALIVE
int npw_program_library_supported(void) {
  return (np_capabilities(app) & NP_CAP_PROGRAM_LIBRARY) != 0;
}
EMSCRIPTEN_KEEPALIVE
const char *npw_program_load(const char *text, int clear) {
  char error[256];
  memset(&program_result, 0, sizeof program_result);
  if (!np_program_read_listing(text, np_firmware_listing_model(app), false, &program_listing, error, sizeof error)) {
    program_result.status = NP_PROG_BAD_CODE;
    snprintf(program_result.message, sizeof program_result.message, "%s", error);
    return program_result.message;
  }
  np_prog_options options = {.clear = clear != 0, .recover = true};
  np_program_load(app, &program_listing, &options, &program_result);
  return program_result.message;
}
EMSCRIPTEN_KEEPALIVE
int npw_program_status(void) { return program_result.status; }
EMSCRIPTEN_KEEPALIVE
const char *npw_program_readback(void) { return program_result.readback; }

/* Program Memory (native/program_memory.h): hooks for the
   web Programs tab, as the Win32 Tools window and Android's Debug > Program
   memory. npw_progmem_supported gates the tab; npw_progmem_caps gives
   "max_steps\tbranches\tnote"; npw_progmem_read returns the bridge rows
   ("NN\tcodes\tmnemonic[\tu]", status and message through
   npw_progmem_status/npw_progmem_message); npw_progmem_mnemonic names one
   step's codes; npw_progmem_shift renumbers absolute branch targets after an
   edit ("ok\trows" or "error\tmessage"); npw_progmem_apply parses the rows,
   snapshots the state to the MEMFS path, keys the program in through the
   calculator's keyboard and restores the snapshot when verification fails. */
static np_progmem_report progmem_result;
static char progmem_text[NP_PROG_MAX_STEPS * 96];
EMSCRIPTEN_KEEPALIVE
int npw_progmem_supported(void) {
  np_progmem_caps caps;
  return (np_capabilities(app) & NP_CAP_PROGRAM_MEMORY) &&
         np_progmem_caps_for(np_active_model(app), &caps) && caps.supported;
}
EMSCRIPTEN_KEEPALIVE
const char *npw_progmem_caps(void) {
  progmem_text[0] = 0;
  np_progmem_caps caps;
  if (app && app->kml && np_progmem_caps_for(np_active_model(app), &caps) &&
      caps.supported)
    snprintf(progmem_text, sizeof progmem_text, "%d\t%s\t%s", caps.max_steps, caps.branches,
             caps.note);
  return progmem_text;
}
EMSCRIPTEN_KEEPALIVE
const char *npw_progmem_read(void) {
  static np_progmem_program program;
  memset(&progmem_result, 0, sizeof progmem_result);
  progmem_text[0] = 0;
  if (np_progmem_read(app, &program, &progmem_result) >= 0)
    np_progmem_rows(&program, progmem_text, sizeof progmem_text);
  return progmem_text;
}
EMSCRIPTEN_KEEPALIVE
int npw_progmem_status(void) { return progmem_result.status; }
EMSCRIPTEN_KEEPALIVE
const char *npw_progmem_message(void) { return progmem_result.message; }
/* Exact keyboard-enterable instruction codes, one per line. */
EMSCRIPTEN_KEEPALIVE
const char *npw_progmem_exact_picker_codes(void) {
  progmem_text[0] = 0;
  if (!app || !app->kml) return progmem_text;
  const char *model = np_active_model(app);
  size_t used = 0;
  size_t count = np_progmem_mnemonic_catalog_count(model);
  for (size_t i = 0; i < count; i++) {
    np_progmem_step step;
    if (!np_progmem_mnemonic_catalog_step(model, i, &step)) continue;
    size_t length = step.count + (step.user ? 2 : 0);
    for (int j = 0; j < step.count; j++) length += strlen(step.code[j]);
    if (length >= sizeof progmem_text - used) break;
    for (int j = 0; j < step.count; j++) {
      if (j) progmem_text[used++] = ' ';
      size_t token = strlen(step.code[j]);
      memcpy(progmem_text + used, step.code[j], token);
      used += token;
    }
    if (step.user) {
      progmem_text[used++] = ' ';
      progmem_text[used++] = 'u';
    }
    progmem_text[used++] = '\n';
    progmem_text[used] = 0;
  }
  return progmem_text;
}

EMSCRIPTEN_KEEPALIVE
const char *npw_progmem_mnemonic(const char *codes, int picker_label) {
  static char mnemonic[72];
  mnemonic[0] = 0;
  if (!app || !app->kml || !codes) return mnemonic;
  const char *tokens[NP_PROG_MAX_CODES];
  char buf[64];
  int count = 0;
  snprintf(buf, sizeof buf, "%s", codes);
  for (char *t = strtok(buf, " ,"); t && count < NP_PROG_MAX_CODES;
       t = strtok(NULL, " ,"))
    tokens[count++] = t;
  if (picker_label) {
    np_progmem_step step = {.count = count};
    for (int i = 0; i < count; i++) {
      if (strlen(tokens[i]) >= sizeof step.code[i]) return mnemonic;
      strcpy(step.code[i], tokens[i]);
    }
    np_progmem_mnemonic_label(np_active_model(app), &step, mnemonic, sizeof mnemonic);
  } else {
    np_progmem_mnemonic(np_active_model(app), tokens, count, mnemonic, sizeof mnemonic);
  }
  return mnemonic;
}
EMSCRIPTEN_KEEPALIVE
const char *npw_progmem_hp55_shift_label(const char *code, const char *previous) {
  static char mnemonic[72];
  np_progmem_hp55_shift_label(code, previous, mnemonic, sizeof mnemonic);
  return mnemonic;
}
EMSCRIPTEN_KEEPALIVE
const char *npw_progmem_shift(const char *rows, int at, int delta) {
  static np_progmem_program program;
  char error[256];
  error[0] = 0;
  bool ok = app && app->kml &&
            np_progmem_parse_rows(np_active_model(app), rows, &program, error,
                                  sizeof error) &&
            np_progmem_shift_branches(np_active_model(app), program.step,
                                      program.count, at, delta, error,
                                      sizeof error);
  if (ok) {
    snprintf(progmem_text, sizeof progmem_text, "ok\t");
    np_progmem_rows(&program, progmem_text + 3, sizeof progmem_text - 3);
  } else
    snprintf(progmem_text, sizeof progmem_text, "error\t%s",
             error[0] ? error : "cannot edit these steps");
  return progmem_text;
}
EMSCRIPTEN_KEEPALIVE
const char *npw_progmem_apply(const char *rows) {
  static np_progmem_program program;
  char error[256];
  memset(&progmem_result, 0, sizeof progmem_result);
  snprintf(progmem_result.message, sizeof progmem_result.message,
           "No calculator is loaded.");
  if (np_progmem_parse_rows("", rows, &program, error, sizeof error)) {
    static unsigned snapshot_id;
    char path[64];
    snprintf(path, sizeof path, "/nonpareil-program-memory-%u.state", ++snapshot_id);
    np_progmem_apply(app, &program, path, &progmem_result);
  } else {
    progmem_result.status = NP_PROG_BAD_CODE;
    snprintf(progmem_result.message, sizeof progmem_result.message, "%s", error);
  }
  return progmem_result.message;
}

/* Read-only Program Memory uses the same catalog as the native frontends.
   Text preserves the HP-41's Latin-1 calculator characters. */
EMSCRIPTEN_KEEPALIVE
const char *npw_progmem_catalog_model(void) {
  switch (np_progmem_catalog_for(app)) {
    case NP_PROGMEM_HP41_CATALOG: return "hp41";
    case NP_PROGMEM_HP95C_SLOTS: return "hp95c";
    case NP_PROGMEM_HP65_MEMORY: return "hp65";
    default: return "";
  }
}

EMSCRIPTEN_KEEPALIVE
const char *npw_progmem_view(int index) {
  if (index < 0) return NULL;
  char *listing = np_progmem_view(app, (size_t)index);
  if (!listing) return NULL;
  size_t size = strlen(listing) + 1;
  char *out = scratch_text(size);
  if (out) memcpy(out, listing, size);
  free(listing);
  return out;
}

/* Program Library (native/program_library.h): hooks for the web
   owner. Put the packaged programs/ tree (library.xml and the listings it
   names) into the virtual filesystem, then npw_program_library_open(path)
   returns the number of listings (0: not loaded). npw_program_library_json
   gives the books and listings the current calculator is offered, each with
   what it lacks if it is too large (JSON in
   program_library.h), or every listing when every is set; npw_program_library_load
   keys in the requested entry, translating compatible stored commands, after
   CLEAR PRGM when clear, and returns the message (status and readback via
   npw_program_status and npw_program_readback). */
static np_program_library *program_library;
static char *program_library_text;
EMSCRIPTEN_KEEPALIVE
int npw_program_library_open(const char *path) {
  np_program_library_close(program_library);
  program_library = np_program_library_open(path);
  return (int)np_program_library_count(program_library);
}
EMSCRIPTEN_KEEPALIVE
const char *npw_program_library_json(int every) {
  free(program_library_text);
  program_library_text = np_program_library_json(program_library, app, every != 0);
  return program_library_text ? program_library_text : "{\"model\":\"\",\"books\":[]}";
}
/* The entry's listing file, relative to library.xml, so the page can fetch
   only the listing it is about to load ("" for a bad index). */
EMSCRIPTEN_KEEPALIVE
const char *npw_program_library_file(int index) {
  const np_program_entry *e = index < 0 ? NULL : np_program_library_entry(program_library, (size_t)index);
  return e ? e->file : "";
}
/* Help > HP Documentation: the open calculator's entries,
   one line each (np_docs_text, hp_docs.h). */
EMSCRIPTEN_KEEPALIVE
const char *npw_docs(void) {
  static char docs[NP_DOCS_TEXT_MAX];
  np_docs_text(app, docs, sizeof docs);
  return docs;
}
EMSCRIPTEN_KEEPALIVE
const char *npw_program_library_preview(int index) {
  static char preview[1500];
  bool ok = np_program_library_hp41_preview(app, program_library, (size_t)index,
                                            preview + 1, sizeof preview - 1);
  preview[0] = ok ? '1' : '0';
  return preview;
}
EMSCRIPTEN_KEEPALIVE
int npw_hp41_program_count(void) {
  return app && app->kml ? (int)np_hp41_programs(app, NULL, 0) : 0;
}
EMSCRIPTEN_KEEPALIVE
const char *npw_program_library_duplicates(int index) {
  static char names[128];
  names[0] = 0;
  if (index >= 0 && app && app->kml)
    np_program_library_duplicates(app, program_library, (size_t)index, names, sizeof names);
  return names;
}
/* An HP-41 entry, with the program that carries its global label taken out first when REPLACE. */
EMSCRIPTEN_KEEPALIVE
const char *npw_program_library_load_dup(int index, int replace) {
  if (index < 0 || !app || !app->kml) {
    memset(&program_result, 0, sizeof program_result);
    program_result.status = NP_PROG_MODEL_MISMATCH;
    snprintf(program_result.message, sizeof program_result.message, "No calculator is loaded for this listing.");
    return program_result.message;
  }
  np_program_library_load_dup(app, program_library, (size_t)index, false,
                              replace ? NP_DUP_REPLACE : NP_DUP_KEEP_BOTH, &program_result);
  return program_result.message;
}
EMSCRIPTEN_KEEPALIVE
const char *npw_program_library_load(int index, int clear) {
  if (index < 0 || !app || !app->kml) {
    memset(&program_result, 0, sizeof program_result);
    program_result.status = NP_PROG_MODEL_MISMATCH;
    snprintf(program_result.message, sizeof program_result.message, "No calculator is loaded for this listing.");
    return program_result.message;
  }
  np_program_library_load(app, program_library, (size_t)index, clear != 0, &program_result);
  return program_result.message;
}

/* Input diagnostics distinguish host owners from shared hardware keys. */
EMSCRIPTEN_KEEPALIVE
unsigned npw_input_owners(void) { return app ? app->held_input_count : 0; }

EMSCRIPTEN_KEEPALIVE
unsigned npw_physical_keys(void) {
  if (!app || !np_has_rollover(app)) return 0;
  chip_t *cpu = sim_get_next_chip(app->sim, NULL);
  int reg = sim_find_register(app->sim, cpu, "held_keys");
  if (reg < 0) return 0;
  unsigned count = 0;
  for (unsigned i = 0; i < 256; i++) {
    uint64_t value = 0;
    if (sim_read_register(app->sim, cpu, reg, i, &value) && value) count++;
  }
  return count;
}

EMSCRIPTEN_KEEPALIVE
void npw_release(void) { np_release(app); }

EMSCRIPTEN_KEEPALIVE
void npw_pause(int paused) {
  if (!app)
    return;
  np_release(app);
  if (paused)
    sim_stop(app->sim);
  else if (!sim_running(app->sim))
    sim_debug_resume(app->sim);
}

EMSCRIPTEN_KEEPALIVE
int npw_running(void) { return app && sim_running(app->sim); }

/* Paused notice, the rule Win32 and Android share in
   pause_notice.h: a press on a calculator key (np_point_on_key, the same
   hit test as np_pointer) or a keyboard key the skin maps
   (np_host_key_mapped, as np_key_identity) shows the notice, only while
   paused. The page keeps its own 2.5 s timer and words. */
static np_pause_notice web_pause_notice;
EMSCRIPTEN_KEEPALIVE
int npw_pause_notice_pointer(int x, int y) {
  return app && np_pause_notice_key(&web_pause_notice, !sim_running(app->sim),
                                    np_point_on_key(app, x, y), 0);
}
EMSCRIPTEN_KEEPALIVE
int npw_pause_notice_key(int key) {
  return app && np_pause_notice_key(&web_pause_notice, !sim_running(app->sim),
                                    np_host_key_mapped(app, key), 0);
}
/* Back faceplate, from the shared core as on Win32:
   the label the core draws (every back since 0.16). Since 0.16
   it is painted at the size the page shows it (np_back_diagram_render_view),
   not as a fixed bitmap the browser scales. Pixels stay valid until
   npw_back_diagram_free or the next render. */
static uint32_t *back_pixels;
static int back_width, back_height;
static bool back_portrait;      /* The label's regions stacked for a tall page */
/* The label to show: a Voyager's regions-stacked portrait label when the
   page is tall (np_back_diagram_orient picks it; other labels unchanged). */
static const char *back_id(void) { return np_back_diagram_id(app->kml->model, app->kml->title); }
static const char *back_model(void) { return np_back_diagram_orient(back_id(), back_portrait); }
EMSCRIPTEN_KEEPALIVE
void npw_back_set_portrait(int portrait) { back_portrait = portrait; }
EMSCRIPTEN_KEEPALIVE
int npw_back_diagram_available(void) {
  return app && app->kml && np_back_diagram_available(back_id());
}
EMSCRIPTEN_KEEPALIVE
int npw_back_diagram_reflowable(void) {
  if (!npw_back_diagram_available()) return 0;
  const char *model = back_id();
  return strcmp(model, np_back_diagram_orient(model, true)) != 0;
}
EMSCRIPTEN_KEEPALIVE
void npw_back_diagram_free(void) {
  free(back_pixels);
  back_pixels = NULL;
  back_width = back_height = 0;
}
/* The label's design size (its proportions; scale 1). */
EMSCRIPTEN_KEEPALIVE
int npw_back_design_width(void) {
  int w = 0, h = 0;
  return npw_back_diagram_available() && np_back_diagram_size(back_model(), &w, &h) ? w : 0;
}
EMSCRIPTEN_KEEPALIVE
int npw_back_design_height(void) {
  int w = 0, h = 0;
  return npw_back_diagram_available() && np_back_diagram_size(back_model(), &w, &h) ? h : 0;
}
/* The width x height window at (x, y) of the label painted at scale times
   its design size (device pixels), or NULL. */
EMSCRIPTEN_KEEPALIVE
const uint32_t *npw_back_view(double scale, int x, int y, int width, int height) {
  npw_back_diagram_free();
  if (!npw_back_diagram_available()) return NULL;
  back_pixels = np_back_diagram_render_view(back_model(), scale, x, y, width, height);
  if (back_pixels) { back_width = width; back_height = height; }
  return back_pixels;
}
EMSCRIPTEN_KEEPALIVE
int npw_back_width(void) { return back_width; }
EMSCRIPTEN_KEEPALIVE
int npw_back_height(void) { return back_height; }

EMSCRIPTEN_KEEPALIVE
const char *npw_pause_notice_text(void) { return NP_PAUSE_NOTICE_TEXT; }
EMSCRIPTEN_KEEPALIVE
unsigned npw_pause_notice_ms(void) { return NP_PAUSE_NOTICE_MS; }

EMSCRIPTEN_KEEPALIVE
void npw_reset(void) {
  if (!app)
    return;
  np_release(app);
  sim_reset(app->sim);
  register_invalidate();
}

EMSCRIPTEN_KEEPALIVE
const char *npw_display_text(void) { return app ? np_display_text(app) : ""; }

/* Copy Display as Image (Win32 copy_display_image): the
 * display's rectangle in the rendered face, "x y width height" in face
 * pixels (an adaptive face's layout updates them), or "" when it lies outside
 * the face. The page crops its canvas, which holds exactly these pixels. */
EMSCRIPTEN_KEEPALIVE
const char *npw_display_box(void) {
  static char box[64];
  box[0] = '\0';
  if (!app || !app->kml) return box;
  kml_t *k = app->kml;
  int x = k->display_offset.x, y = k->display_offset.y;
  int w = k->display_size.width, h = k->display_size.height;
  if (w > 0 && h > 0 && x >= 0 && y >= 0 && x + w <= app->width && y + h <= app->height)
    snprintf(box, sizeof box, "%d %d %d %d", x, y, w, h);
  return box;
}

/* The session kept without being asked: np_state_save_free and np_state_save_auto. */
EMSCRIPTEN_KEEPALIVE
int npw_state_save_free(double now) { return np_state_save_free(app, (uint64_t)now); }

EMSCRIPTEN_KEEPALIVE
int npw_state_save_auto(const char *path) { return np_state_save_auto(app, path); }

/* The session is stored as the calculator is now; and whether a program, or anything else, changed it since. */
EMSCRIPTEN_KEEPALIVE
void npw_session_kept(void) { np_set_saved(app); }

EMSCRIPTEN_KEEPALIVE
int npw_session_changed(void) { return np_changed(app); }

EMSCRIPTEN_KEEPALIVE
int npw_state_save(const char *path) { return np_state_save(app, path); }

/* The firmware a state file names, such as "15c" or "15c-192"; "" when it is no state file. */
EMSCRIPTEN_KEEPALIVE
const char *npw_state_firmware(const char *path) {
  static char name[256];
  if (!np_firmware_named_by_state(path, name, sizeof name)) name[0] = 0;
  return name;
}

EMSCRIPTEN_KEEPALIVE
int npw_state_restore(const char *path) {
  int ok = np_state_restore(app, path);
  if (ok) {
    core_generation++;
    register_invalidate();
  }
  return ok;
}

/* The page's cache invalidation key: 0 until the first core opens. */
EMSCRIPTEN_KEEPALIVE
unsigned npw_core_generation(void) { return core_generation; }

/* ---- Debugger ------------------------------------------------------- */
EMSCRIPTEN_KEEPALIVE
void npw_debug_hide_program(void) {
  sim_debug_record *r=app ? sim_record_current(app->sim) : NULL;
  if (r) r->program_view=false;
}
EMSCRIPTEN_KEEPALIVE
unsigned npw_debug_stop_event(void) { return np_debug_stop_event(app); }
EMSCRIPTEN_KEEPALIVE
int npw_debug_write_ram(int address,const char *value) { return np_debug_write_ram(app,address,value); }
/* the HP-75's write watches: arm one from text, or "clear"; says what */
EMSCRIPTEN_KEEPALIVE
const char *npw_debug_watch(const char *text) {
  static char msg[320];
  if (!app) return "";
  np_debug_watch_command(app, text, msg, sizeof msg);
  return msg;
}
/* the inspector's address: hex, or on the HP-75 a name; -1 if neither */
EMSCRIPTEN_KEEPALIVE
int npw_debug_resolve(const char *value) {
  unsigned address;
  return app && np_debug_resolve(app, value, &address) ? (int)address : -1;
}
EMSCRIPTEN_KEEPALIVE
int npw_debug_program_supported(void) { return app && sim_debug_user_step_limit(app->sim); }

EMSCRIPTEN_KEEPALIVE
const char *npw_debug_view(int program,int report,unsigned scope,int selected,int has_rows) {
  static char *result;
  free(result);
  result=np_debug_report_text(app,program,report,scope,selected,has_rows);
  return result;
}

EMSCRIPTEN_KEEPALIVE
int npw_debug_action(int program,int action,unsigned scope,int address) {
  return np_debug_action(app,program,action,scope,address);
}


EMSCRIPTEN_KEEPALIVE
const char *npw_user_registers(void) {
  static char *report;
  free(report);
  report = np_user_registers(app);
  return report ? report : "";
}

EMSCRIPTEN_KEEPALIVE
const char *npw_register_fields(void) {
  static char *report;
  free(report);
  report = np_register_fields(app);
  return report ? report : "";
}

/* One '1'/'0' per register_fields record (Set allowed);
   Set returns "" or the reason it was refused; the clipboard text. */
EMSCRIPTEN_KEEPALIVE
const char *npw_register_writable(void) {
  static char *mask;
  free(mask);
  mask = np_register_writable(app);
  return mask ? mask : "";
}

EMSCRIPTEN_KEEPALIVE
const char *npw_register_set(int kind, const char *label, const char *text) {
  static char message[256];
  if (np_register_set(app, (char)kind, label, text, message, sizeof message))
    message[0] = 0;
  else if (!message[0])
    snprintf(message, sizeof message, "This value can't be changed.");
  return message;
}

/* The Nut RAM Editor's tree (np_nut_ram_text rows:
   depth, kind, address, bytes, label) and its Set, which returns "" or
   the reason the value was refused. */
EMSCRIPTEN_KEEPALIVE
int npw_nut_ram_supported(void) { return np_nut_ram_supported(app); }

EMSCRIPTEN_KEEPALIVE
const char *npw_nut_ram_text(void) {
  static char *text;
  free(text);
  text = np_nut_ram_text(app);
  return text ? text : "";
}

EMSCRIPTEN_KEEPALIVE
const char *npw_nut_ram_set(int address, const char *bytes) {
  static char message[256];
  if (np_nut_ram_set(app, (unsigned)address, bytes, message, sizeof message))
    message[0] = 0;
  else if (!message[0])
    snprintf(message, sizeof message, "This register can't be changed.");
  return message;
}

/* A row of module RAM (word rows' "block:address"). */
EMSCRIPTEN_KEEPALIVE
const char *npw_nut_ram_set_words(int block, int address, const char *words) {
  static char message[256];
  if (np_nut_ram_set_words(app, block, (unsigned)address, words, message, sizeof message))
    message[0] = 0;
  else if (!message[0])
    snprintf(message, sizeof message, "This row can't be changed.");
  return message;
}

/* Each flag's tooltip and Yes/No questions
   (np_flag_table: number, kind, tooltip, question if set, if cleared). */
EMSCRIPTEN_KEEPALIVE
const char *npw_flag_table(void) {
  static char *text;
  free(text);
  text = np_flag_table(app);
  return text ? text : "";
}

EMSCRIPTEN_KEEPALIVE
const char *npw_register_clipboard(void) {
  static char *text;
  free(text);
  text = np_register_clipboard(app);
  return text ? text : "";
}

EMSCRIPTEN_KEEPALIVE
const char *npw_debug(void) {
  char *out = scratch_text(128 * 1024);
  if (app && out)
    np_debug(app, out, 128 * 1024);
  return out ? out : "";
}

EMSCRIPTEN_KEEPALIVE
const char *npw_memory_debug(void) {
  char *out = scratch_text(256 * 1024);
  if (app && out)
    np_memory_debug(app, out, 256 * 1024);
  return out ? out : "";
}

EMSCRIPTEN_KEEPALIVE
const char *npw_disassembly(void) {
  char *out = scratch_text(16 * 1024);
  if (app && out)
    np_debug_disassembly(app, out, 16 * 1024);
  return out ? out : "";
}

EMSCRIPTEN_KEEPALIVE
void npw_stop(void) {
  if (app)
    sim_stop(app->sim);
}

EMSCRIPTEN_KEEPALIVE
void npw_start(void) {
  if (app)
    sim_debug_resume(app->sim);
}

EMSCRIPTEN_KEEPALIVE
void npw_step(void) {
  if (!app)
    return;
  np_release(app);
  sim_single_inst(app->sim);
}

EMSCRIPTEN_KEEPALIVE
unsigned npw_steps(unsigned count) {
  return app && count >= 1 && count <= 100000 ? np_debug_steps(app, count) : 0;
}

EMSCRIPTEN_KEEPALIVE
unsigned npw_max_rom_addr(void) {
  return app ? (unsigned)sim_get_max_rom_addr(app->sim) : 0;
}

EMSCRIPTEN_KEEPALIVE
int npw_breakpoint_set(const char *text) {
  return app && np_breakpoint_set(app, text);
}

EMSCRIPTEN_KEEPALIVE
int npw_breakpoint_count(void) {
  return app ? sim_breakpoint_count(app->sim) : 0;
}

EMSCRIPTEN_KEEPALIVE
const char *npw_breakpoint_list(void) {
  if (!app)
    return "";
  int count = sim_breakpoint_count(app->sim);
  char *out = scratch_text((size_t)(count > 0 ? count : 1) * 192 + 1);
  if (!out)
    return "";
  char *p = out;
  for (int i = 0; i < count; i++) {
    char text[160], line[192];
    bool enabled;
    np_breakpoint_format(app, i, text, sizeof text);
    sim_breakpoint_get(app->sim, i, NULL, NULL, &enabled);
    snprintf(line, sizeof line, "[%c] %s\n", enabled ? 'x' : ' ', text);
    size_t used = strlen(p);
    snprintf(p + used, scratch_size - used, "%s", line);
  }
  return out;
}

EMSCRIPTEN_KEEPALIVE
void npw_breakpoint_action(int index, int remove) {
  if (!app)
    return;
  addr_t address;
  int bank;
  bool enabled;
  if (!sim_breakpoint_get(app->sim, index, &address, &bank, &enabled))
    return;
  if (remove)
    sim_clear_breakpoint_bank(app->sim, address, bank);
  else
    sim_breakpoint_set_enabled(app->sim, index, !enabled);
}

EMSCRIPTEN_KEEPALIVE
int npw_breakpoints_enabled(int change) {
  if (!app)
    return 0;
  if (change >= 0)
    sim_breakpoints_enable(app->sim, change != 0);
  return sim_breakpoints_enabled(app->sim);
}

EMSCRIPTEN_KEEPALIVE
int npw_dialect_count(void) { return np_dialect_count(); }

EMSCRIPTEN_KEEPALIVE
const char *npw_dialect_name(int dialect) {
  if (dialect < 0 || dialect >= (int)NP_DIALECT_MAX)
    return "";
  return np_dialect_name((np_dialect_t)dialect);
}

EMSCRIPTEN_KEEPALIVE
const char *npw_dialect_description(int dialect) {
  if (dialect < 0 || dialect >= (int)NP_DIALECT_MAX)
    return "";
  return np_dialect_description((np_dialect_t)dialect);
}

EMSCRIPTEN_KEEPALIVE
int npw_dialect_supported(int dialect) {
  if (!app || dialect < 0 || dialect >= (int)NP_DIALECT_MAX)
    return 0;
  arch_t arch = (arch_t)calcdef_get_arch(sim_get_calcdef(app->sim));
  return np_dialect_supported(arch, (np_dialect_t)dialect);
}

EMSCRIPTEN_KEEPALIVE
void npw_dialect_set(int dialect) {
  if (dialect >= 0 && dialect < (int)NP_DIALECT_MAX)
    np_dialect_set((np_dialect_t)dialect);
}

EMSCRIPTEN_KEEPALIVE
int npw_dialect_get(void) { return (int)np_dialect_get(); }

/* Bounded trace into a MEMFS path; the frontend downloads the file
 * after npw_trace_stop. Flags: NP_TRACE_* (see native/trace.h). */
EMSCRIPTEN_KEEPALIVE
int npw_trace_filtered(const char *path,int append,unsigned flags,int bank,int first,int last) {
  return app && np_trace_start_filtered(app,path,append,flags,64u*1024u*1024u,bank,first,last);
}
EMSCRIPTEN_KEEPALIVE
int npw_trace_start(const char *path, int append, unsigned flags) {
  return app && np_trace_start(app, path, append != 0, flags,
                               64u * 1024u * 1024u);
}

EMSCRIPTEN_KEEPALIVE
const char *npw_trace_stop(void) {
  if (!app)
    return "";
  np_trace_stop(app);
  return np_trace_status(app);
}

EMSCRIPTEN_KEEPALIVE
const char *npw_trace_status(void) { return app ? np_trace_status(app) : ""; }

static bool register_separate_apply(const np_register_row *r) {
  if (r->kind != NP_RR_REGISTER) return false;
  chip_t *chip = np_rr_chip(app, r->chip);
  return chip && sim_get_chip_info(app->sim, chip)->type == CHIP_HEPAX;
}

/* JSON strings avoid delimiter ambiguities and keep all 64-bit values and
 * generation tokens out of JavaScript Number. Capacity is bounded per row. */
static char *register_json_string(char *out, const char *value) {
  *out++ = '"';
  for (const unsigned char *p = (const unsigned char *)value; *p; ++p) {
    if (*p == '"' || *p == '\\') { *out++ = '\\'; *out++ = *p; }
    else if (*p < 32 || *p >= 127) {
      out += sprintf(out, "\\u%04x", *p);
    } else *out++ = *p;
  }
  *out++ = '"'; *out = 0;
  return out;
}
/* Canvas supplies actual glyph metrics; shared card_text.c owns fitting.
 * No JS font-size loop, wrapping or truncation is involved. */
EM_JS(int, web_card_measure_js, (const char *value, int px, double *metrics), {
  const measure = Module['cardTextMeasure'];
  if (typeof measure !== 'function') return 0;
  const values = measure(UTF8ToString(value), px);
  if (!values || values.length !== 6 || !values.every(Number.isFinite)) return 0;
  for (let i = 0; i < 6; i++) HEAPF64[(metrics >> 3) + i] = values[i];
  return 1;
});
static bool web_card_measure(void *context, const char *value, int px,
                             np_card_text_metrics *out) {
  (void)context;
  double values[6];
  if (!web_card_measure_js(value, px, values)) return false;
  *out = (np_card_text_metrics){values[0], values[1], values[2],
                               values[3], values[4], values[5]};
  return true;
}
/* Card labels are UTF-8, unlike the byte-oriented register label encoder. */
static char *web_card_json_string(char *out, const char *value) {
  *out++ = '"';
  for (const unsigned char *p = (const unsigned char *)value; *p; p++) {
    if (*p == '"' || *p == '\\') { *out++ = '\\'; *out++ = *p; }
    else if (*p < 32) out += sprintf(out, "\\u%04x", *p);
    else *out++ = *p;
  }
  *out++ = '"'; *out = 0;
  return out;
}
/* The drawn card: <card>.vector beside the card data. */
static np_card_vector web_drawn;
static bool web_drawn_ok;
static uint32_t *web_drawn_pixels;
EMSCRIPTEN_KEEPALIVE
void npw_card_drawn_free(void) {
  np_card_vector_free(&web_drawn);
  web_drawn_ok = false;
  free(web_drawn_pixels);
  web_drawn_pixels = NULL;
}
/* 1 when the card has a drawn card beside it. */
EMSCRIPTEN_KEEPALIVE
int npw_card_drawn_load(const char *card_path) {
  npw_card_drawn_free();
  web_drawn_ok = card_path && np_card_vector_load_sidecar(card_path, &web_drawn);
  const np_card_slot *band = np_card_band(app);   /* the shown card first (548c) */
  if (band && (web_drawn_ok || band->labelled || !*band->id || band->source_hp65)) {
    if (band->labelled) { np_card_vector_free(&web_drawn); web_drawn_ok=false; }
    np_card_vector_slot(app,&web_drawn,web_drawn_ok);
    web_drawn_ok=true;
  }
  return web_drawn_ok;
}
/* A complete inserted card in the device-pixel card window. */
EMSCRIPTEN_KEEPALIVE
const uint32_t *npw_card_drawn_picture(int w, int h, double key_a, double key_e,
                                       double tl, double tr, double br, double bl,
                                       const double *contour, int count) {
  free(web_drawn_pixels);
  web_drawn_pixels = NULL;
  if (!app || !web_drawn_ok || w < 1 || h < 1 || w > 4096 || h > 4096 ||
      (count && (!contour || count < 3 || count > NP_CARD_CLIP_MAX_POINTS))) return NULL;
  web_drawn_pixels = malloc((size_t)w * h * sizeof *web_drawn_pixels);
  bool handheld = strcmp(app->kml->model, "97") != 0;
  web_drawn.inserted_scale = app->kml->card_scale;
  np_card_clip clip = {.count=4,.point={{tl,0},{w-tr,0},{w-br,h},{bl,h}}};
  if (count) {
    clip.count = count;
    clip.stock = true;
    for (int i = 0; i < count; i++) {
      clip.point[i].x = contour[2*i];
      clip.point[i].y = contour[2*i+1];
    }
  }
  if (web_drawn_pixels && !np_card_vector_inserted_in_holder(&web_drawn, web_drawn_pixels, w, h, handheld,
      key_a, key_e, count || web_drawn.source_hp65 ? &clip : NULL)) {
    free(web_drawn_pixels);
    web_drawn_pixels = NULL;
  }
  return web_drawn_pixels;
}

/* The Card Library's selected card (as the Win32 library's
 * preview): its own drawing, kept apart from the loaded card's, painted whole. */
static np_card_vector web_preview;
static bool web_preview_ok;
static uint32_t *web_preview_pixels;
EMSCRIPTEN_KEEPALIVE
void npw_card_preview_free(void) {
  np_card_vector_free(&web_preview);
  web_preview_ok = false;
  free(web_preview_pixels);
  web_preview_pixels = NULL;
}
/* 1 when the card has a drawing beside it. */
EMSCRIPTEN_KEEPALIVE
int npw_card_preview_load(const char *card_path) {
  npw_card_preview_free();
  web_preview_ok = card_path && np_card_vector_load_sidecar(card_path, &web_preview);
  return web_preview_ok;
}
/* The whole card in w x h ARGB pixels (w / h about NP_CARD_VECTOR_ASPECT);
 * the cut corners take `background`. */
EMSCRIPTEN_KEEPALIVE
const uint32_t *npw_card_preview_picture(int w, int h, uint32_t background) {
  free(web_preview_pixels);
  web_preview_pixels = NULL;
  if (!web_preview_ok || w < 1 || h < 1 || w > 4096 || h > 4096) return NULL;
  web_preview_pixels = malloc((size_t)w * h * sizeof *web_preview_pixels);
  if (web_preview_pixels && !np_card_vector_paint(&web_preview, web_preview_pixels, w, h, background)) {
    free(web_preview_pixels);
    web_preview_pixels = NULL;
  }
  return web_preview_pixels;
}
EMSCRIPTEN_KEEPALIVE
double npw_card_vector_aspect(void) { return NP_CARD_VECTOR_ASPECT; }

EMSCRIPTEN_KEEPALIVE
const double *npw_card_outline(double width, double height, int hp65, unsigned clipped) {
  static double result[1 + 2 * NP_CARD_OUTLINE_POINTS];
  double points[NP_CARD_OUTLINE_POINTS][2];
  int n = np_card_vector_outline(width, height, hp65 != 0, clipped, points);
  result[0] = n;
  memcpy(result + 1, points, (size_t)n * sizeof points[0]);
  return result;
}

EMSCRIPTEN_KEEPALIVE
uint32_t npw_card_yellow(void) { return NP_CARD_VECTOR_YELLOW & 0xffffff; }

EMSCRIPTEN_KEEPALIVE
uint32_t npw_card_stock(void) { return NP_CARD_STOCK & 0xffffff; }

static char card_text_json[32768];
static char *web_card_layout_json(char *p, const np_card_text_layout *layout,
                                  np_card_text_box box) {
  p += sprintf(p, "{\"font\":%d,\"ellipsized\":%s,\"box\":[%.8g,%.8g,%.8g,%.8g],\"runs\":[",
      layout->font_px, layout->ellipsized ? "true" : "false", box.x, box.y, box.w, box.h);
  for (unsigned i = 0; i < layout->count; i++) {
    const np_card_text_run *run = &layout->runs[i];
    p += sprintf(p, "%s{\"text\":", i ? "," : "");
    p = web_card_json_string(p, run->text);
    p += sprintf(p, ",\"gold\":%s,\"x\":%.8g,\"baseline\":%.8g,\"ink\":[%.8g,%.8g,%.8g,%.8g],\"box\":[%.8g,%.8g,%.8g,%.8g]}",
        run->gold ? "true" : "false", run->x, run->baseline, run->ink.x, run->ink.y, run->ink.w, run->ink.h,
        run->box.x, run->box.y, run->box.w, run->box.h);
  }
  p += sprintf(p, "]}");
  return p;
}
EMSCRIPTEN_KEEPALIVE
const char *npw_card_text_fit(const char *value, double x, double y, double w,
    double h, int desired, int minimum, unsigned lines, int align) {
  np_card_text_layout layout;
  np_card_text_box box = {x,y,w,h};
  /* A card label: "UPPER; f: LOWER" lays out shifted-first in gold. */
  if (!np_card_text_fit_shifted(value, box, desired, minimum, lines,
      (np_card_text_align)align, web_card_measure, NULL, &layout)) return "null";
  web_card_layout_json(card_text_json, &layout, box);
  return card_text_json;
}
EMSCRIPTEN_KEEPALIVE
const char *npw_card_text_heading(const char *name, const char *id, double x,
    double y, double w, double h, int desired, int minimum) {
  np_card_text_heading_layout layout;
  np_card_text_box box = {x,y,w,h};
  if (!np_card_text_heading(name, id, box, desired, minimum,
      web_card_measure, NULL, &layout)) return "null";
  char *p = card_text_json;
  *p++ = '[';
  p = web_card_layout_json(p, &layout.name, box);
  *p++ = ',';
  p = web_card_layout_json(p, &layout.id, box);
  strcpy(p, "]");
  return card_text_json;
}

EMSCRIPTEN_KEEPALIVE
const char *npw_register_snapshot(void) {
  if (!register_sync()) return "{\"generation\":\"\",\"rows\":[]}";
  char *out = scratch_text(web_registers.count * 4096 + 128);
  if (!out) return "{\"generation\":\"\",\"rows\":[]}";
  char *p = out;
  p += sprintf(p, "{\"generation\":\"%016llX\",\"rows\":[", (unsigned long long)register_generation);
  for (size_t i = 0; i < web_registers.count; ++i) {
    const np_register_row *r = &web_registers.rows[i];
    uint64_t value = 0;
    char raw[256] = "unreadable", decoded[64] = "";
    bool valid = register_address_valid(r);
    bool read = valid && np_rr_read(app, r, &value);
    if (r->kind == NP_RR_DISPLAY) snprintf(raw, sizeof raw, "%s", np_display_text(app));
    else if (read) {
      snprintf(raw, sizeof raw, "%0*llX", (r->bits + 3) / 4, (unsigned long long)value);
      if (r->decode) np_debug_value(value, r->alpha, decoded);
    }
    p += sprintf(p, "%s{\"id\":%u,\"chip\":%d,\"reg\":%d,\"index\":%d,\"bits\":%d,\"kind\":%d,\"gap\":%s,\"editable\":%s,\"separateApply\":%s,\"label\":",
      i ? "," : "", (unsigned)i, r->chip, r->reg, r->index, r->bits, r->kind,
      r->gap ? "true" : "false", read ? "true" : "false",
      register_separate_apply(r) ? "true" : "false");
    p = register_json_string(p, r->label); p += sprintf(p, ",\"value\":");
    p = register_json_string(p, raw); p += sprintf(p, ",\"decoded\":");
    p = register_json_string(p, decoded); *p++ = '}';
  }
  strcpy(p, "]}");
  return out;
}
static const np_register_row *register_target(const char *generation, int row) {
  if (!register_sync() || !generation || row < 0 || (size_t)row >= web_registers.count) return NULL;
  char expected[17];
  snprintf(expected, sizeof expected, "%016llX", (unsigned long long)register_generation);
  if (strcmp(generation, expected)) return NULL;
  const np_register_row *r = &web_registers.rows[row];
  return register_address_valid(r) ? r : NULL;
}
/* Nonmutating preflight for Apply-all transitions. The shared writer remains
 * authoritative and repeats validation at the actual write boundary. */
EMSCRIPTEN_KEEPALIVE
int npw_register_validate(const char *generation, int row, const char *hex) {
  const np_register_row *r = register_target(generation, row);
  if (!r || !hex || !*hex) return 0;
  const char *digits = hex;
  if (digits[0] == '0' && (digits[1] == 'x' || digits[1] == 'X')) digits += 2;
  if (!*digits) return 0;
  for (const char *p = digits; *p; ++p) if (!isxdigit((unsigned char)*p)) return 0;
  errno = 0; char *end;
  uint64_t value = strtoull(hex, &end, 16);
  if (errno == ERANGE || *end || (r->bits < 64 && (value >> r->bits))) return 0;
  if (r->kind == NP_RR_RAM) return 1;
  chip_t *chip = np_rr_chip(app, r->chip);
  const reg_info_t *info = sim_get_register_info(app->sim, chip, r->reg);
  return np_register_value_valid(app->sim, chip, info->name, value);
}
EMSCRIPTEN_KEEPALIVE
int npw_register_write(const char *generation, int row, const char *hex) {
  const np_register_row *r = register_target(generation, row);
  /* Shared parser checks exact uint64 range, width and chip-specific limits.
   * No pause/start or private simulator memory access is needed on the UI thread. */
  if (!r) return 0;
  bool separate = register_separate_apply(r);
  int ok = np_rr_write(app, r, hex);
  if (ok && separate) register_invalidate();
  return ok;
}

/* ---- Structured memory tools (HP-41; graceful elsewhere) ------------ */

EMSCRIPTEN_KEEPALIVE
const char *npw_mem_report(void) {
  char *out = scratch_text(96 * 1024);
  if (!out)
    return "";
  if (!app) {
    out[0] = '\0';
    return out;
  }
  np_mem_status status = np_mem_report(app, out, scratch_size);
  if (status != NP_MEM_OK && status != NP_MEM_NO_ROOM)
    snprintf(out, scratch_size, "%s", np_mem_status_text(status));
  return out;
}

EMSCRIPTEN_KEEPALIVE
const char *npw_mem_blocks(int hide_zero) {
  if (!app)
    return "";
  size_t need = np_mem_blocks(app, hide_zero != 0, NULL, 0);
  if (need > 4u * 1024u * 1024u)
    return "Memory report is too large.";
  char *out = scratch_text(need + 1);
  if (!out)
    return "";
  np_mem_blocks(app, hide_zero != 0, out, scratch_size);
  return out;
}

EMSCRIPTEN_KEEPALIVE
const char *npw_mem_read_register(unsigned index) {
  char *out = scratch_text(32);
  if (!out)
    return "";
  uint64_t value;
  if (!app || np_mem_read_register(app, index, &value) != NP_MEM_OK) {
    snprintf(out, scratch_size, "error");
    return out;
  }
  snprintf(out, scratch_size, "%014llX", (unsigned long long)value);
  return out;
}

EMSCRIPTEN_KEEPALIVE
int npw_mem_write_register(unsigned index, const char *hex) {
  if (!app || !hex)
    return 0;
  char *end;
  uint64_t value = strtoull(hex, &end, 16);
  if (end == hex || *end)
    return 0;
  np_release(app);
  sim_stop(app->sim);
  return np_mem_write_register(app, index, value) == NP_MEM_OK;
}

EMSCRIPTEN_KEEPALIVE
int npw_mem_flag_write(unsigned flag, int set) {
  if (!app)
    return 0;
  np_release(app);
  sim_stop(app->sim);
  return np_mem_flag_write(app, flag, set != 0) == NP_MEM_OK;
}

EMSCRIPTEN_KEEPALIVE
const char *npw_mem_alpha_read(void) {
  char *out = scratch_text(NP_MEM_ALPHA_CAPACITY + 2);
  if (!out)
    return "";
  if (!app || np_mem_alpha_read(app, out) != NP_MEM_OK)
    out[0] = '\0';
  return out;
}

EMSCRIPTEN_KEEPALIVE
int npw_mem_alpha_write(const char *text) {
  if (!app || !text)
    return 0;
  np_release(app);
  sim_stop(app->sim);
  return np_mem_alpha_write(app, text) == NP_MEM_OK;
}

EMSCRIPTEN_KEEPALIVE
int npw_mem_xm_repair(unsigned address) {
  if (!app)
    return 0;
  np_release(app);
  sim_stop(app->sim);
  return np_mem_xm_repair_checksum(app, address) == NP_MEM_OK;
}

/* ---- HP-41 modules, programs, dumps, LOD ---------------------------- */

static char module_message[1024];

EMSCRIPTEN_KEEPALIVE
int npw_module_load(const char *path) {
  int ok = np_module_load_checked(app, path, module_message, sizeof module_message);
  if (ok) register_invalidate();
  return ok;
}

EMSCRIPTEN_KEEPALIVE
int npw_module_remove(int port) { int ok = np_module_remove(app, port);
  if (ok) register_invalidate();
  return ok;
}

/* Up/Down swaps a module with the neighbouring port (delta -1/+1). */
EMSCRIPTEN_KEEPALIVE
int npw_module_move(int port, int delta) { int ok = np_module_move(app, port, delta);
  if (ok) register_invalidate();
  return ok;
}

/* 0.16 (doc/native/hp41-module-memory.md): module changes are made with the
 * calculator off and keep Continuous Memory as the hardware does. The page
 * asks npw_module_preview (op 0 install path in port, 1 remove port, 2 move
 * port to `to`) for what a change loses, words its confirmation with it, then
 * makes the change through the shared port rules. Each call leaves its text
 * (what is lost, or why the change is refused) in npw_module_message. */
_Static_assert(NP_MODULE_INSTALL == 0 && NP_MODULE_REMOVE == 1 && NP_MODULE_MOVE == 2,
               "npw_module_preview op codes");

EMSCRIPTEN_KEEPALIVE
const char *npw_module_message(void) { return module_message; }

/* The SHA-256 and the title of the module file at PATH, a line each, as a state names a module; empty when it is
 * no module. */
EMSCRIPTEN_KEEPALIVE
const char *npw_module_identity(const char *path) {
  static char identity[65 + 256];
  char digest[65];
  np_port_module module;
  FILE *file = fopen(path, "rb");
  bool valid = file && mod1_image_digest(file, digest) && np_port_module_read(path, &module);
  if (file) fclose(file);
  char *title = valid ? np_state_module_title(module.title) : NULL;
  identity[0] = 0;
  if (valid) snprintf(identity, sizeof identity, "%s\n%s", digest, title ? title : "");
  free(title);
  return identity;
}

EMSCRIPTEN_KEEPALIVE
int npw_module_preview(int op, int port, int to, const char *path) {
  module_message[0] = '\0';
  if (!app || op < NP_MODULE_INSTALL || op > NP_MODULE_MOVE) {
    snprintf(module_message, sizeof module_message, "Modules plug into an HP-41.");
    return 0;
  }
  return np_module_change_preview(app, (np_module_op)op, port, to, path, module_message,
                                  sizeof module_message);
}

EMSCRIPTEN_KEEPALIVE
int npw_module_install(const char *path, int port) {
  module_message[0] = '\0';
  int ok = app && np_module_install(app, path, port, module_message, sizeof module_message);
  if (ok) register_invalidate();
  return ok;
}

/* "From file..." with a .ROM image. The image staged at path (the
 * user's file name: name) is converted into dir (native/hp41_rom.h) with
 * hint (0 infer, 1 separate pages, 2 banks). 1: converted, npw_module_message
 * is the MOD file's path; 2: the layout is ambiguous, npw_module_message is
 * the question, the separate-pages answer and the banks answer, a line each;
 * 0: refused, npw_module_message says why. */
EMSCRIPTEN_KEEPALIVE
int npw_rom_convert(const char *path, const char *name, const char *dir, int hint) {
  module_message[0] = '\0';
  np_rom_plan plan;
  char out[512], why[600] = "";
  int r = np_hp41_rom_convert_file(path, name, dir, hint == 1 ? NP_ROM_HINT_PAGES : hint == 2 ? NP_ROM_HINT_BANKS
                                   : NP_ROM_HINT_AUTO, out, sizeof out, &plan, why, sizeof why);
  if (r == NP_ROM_CONVERTED) snprintf(module_message, sizeof module_message, "%s", out);
  else if (r == NP_ROM_ASK)
    snprintf(module_message, sizeof module_message, "%s\n%s\n%s", plan.question, plan.pages_answer, plan.banks_answer);
  else snprintf(module_message, sizeof module_message, "%s", why);
  return r;
}

EMSCRIPTEN_KEEPALIVE
int npw_module_remove_checked(int port) {
  module_message[0] = '\0';
  int ok = app && np_module_remove_checked(app, port, module_message, sizeof module_message);
  if (ok) register_invalidate();
  return ok;
}

EMSCRIPTEN_KEEPALIVE
int npw_module_move_to(int from, int to) {
  module_message[0] = '\0';
  int ok = app && np_module_move_to(app, from, to, module_message, sizeof module_message);
  if (ok) register_invalidate();
  return ok;
}

/* What the last restore, saved-state open or V41 import had to adapt (a V41
 * configuration's modules re-placed to keep their addresses), or "". */
EMSCRIPTEN_KEEPALIVE
const char *npw_state_notice(void) { return np_state_notice(); }

/* V41 File/New, keeping (0) or removing (1) the plug-in modules. */
EMSCRIPTEN_KEEPALIVE
int npw_hp41_new(int remove_modules) { int ok = np_hp41_new(app, remove_modules != 0);
  if (ok) register_invalidate();
  return ok;
}

EMSCRIPTEN_KEEPALIVE
const char *npw_lod_error(void) { return np_hp41_lod_error(); }

EMSCRIPTEN_KEEPALIVE
const char *npw_module_names(void) {
  char *out = scratch_text(1024);
  if (!out)
    return "";
  if (!app) {
    out[0] = '\0';
    return out;
  }
  char *p = out;
  /* The shared label, as the Win32 and Android Modules views show it
     ("HP 82143A Printer", "PPC ROM"). */
  np_port_module ports[4];
  np_ports_current(app, ports);
  for (int port = 1; port <= 4; port++) {
    char name[96] = "empty";
    if (ports[port - 1].present)
      np_port_module_label(&ports[port - 1], name, sizeof name);
    int written =
        snprintf(p, scratch_size - (size_t)(p - out), "Port %d: %s\n", port, name);
    if (written > 0)
      p += written;
  }
  return out;
}

/* The HP-41 Modules Browser and the port drop-down
   (hp41_module_browser.h). recents is the page's list of recently used
   third-party modules (localStorage). */

/* What port's drop-down offers, one entry a line, "value\tlabel": a bundled
   module's file, or "@in-port" for the module in the port when it is not a
   bundled one. HP's module already in the port is left out, as on Win32. */
EMSCRIPTEN_KEEPALIVE
const char *npw_module_menu(int port, const char *recents) {
  char *out = scratch_text(16 * 1024);
  if (!out || !app || port < 1 || port > 4)
    return "";
  np_port_module ports[4];
  if (!np_ports_current(app, ports))
    return out;
  const np_port_module *here = &ports[port - 1];
  int menu[128];
  size_t n = np_module_menu(here, recents, menu, 128), used = 0;
  for (size_t k = 0; k < n; k++) {
    char label[96];
    const char *value;
    if (menu[k] == NP_MODULE_MENU_IN_PORT) {
      np_port_module_label(here, label, sizeof label);
      value = "@in-port";
    } else {
      if (np_module_infos[menu[k]].hp && here->present && np_standard_module_index(here) == menu[k])
        continue;
      snprintf(label, sizeof label, "%s", np_standard_modules[menu[k]].name);
      value = np_standard_modules[menu[k]].file;
    }
    int written = snprintf(out + used, scratch_size - used, "%s\t%s\n", value, label);
    if (written > 0 && (size_t)written < scratch_size - used)
      used += (size_t)written;
  }
  return out;
}

/* list with file made the most recent (np_module_recents_add). */
EMSCRIPTEN_KEEPALIVE
const char *npw_module_recents_add(const char *list, const char *file) {
  static char out[1024];
  np_module_recents_add(list, file, out, sizeof out);
  return out;
}

static size_t json_string(char *out, size_t size, size_t used, const char *s) {
  char buf[8];
  #define PUT(text) do { size_t l = strlen(text); if (used + l < size) memcpy(out + used, text, l); used += l; } while (0)
  PUT("\"");
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    if (*p == '"' || *p == '\\') { buf[0] = '\\'; buf[1] = (char)*p; buf[2] = 0; }
    else if (*p < 0x20) snprintf(buf, sizeof buf, "\\u%04x", *p);
    else { buf[0] = (char)*p; buf[1] = 0; }
    PUT(buf);
  }
  PUT("\"");
  #undef PUT
  if (used < size) out[used] = '\0';
  return used;
}
/* The browser's rows, as JSON: [{"file","hp","available","name","author",
   "date","description" (shortened for the list),"manual","manual_url"}, ...]
   in np_module_infos order: the bundled modules, then those not available
   yet (UTF-8). */
EMSCRIPTEN_KEEPALIVE
const char *npw_module_catalog(void) {
  size_t size = 64 * 1024;
  for (;;) {
    char *out = scratch_text(size);
    if (!out)
      return "[]";
    size_t used = 0;
    #define RAW(text) do { size_t l = strlen(text); if (used + l < size) memcpy(out + used, text, l); used += l; } while (0)
    RAW("[");
    for (unsigned i = 0; i < np_module_info_count; i++) {
      const np_module_info *m = &np_module_infos[i];
      char brief[512];
      np_module_description_short(m->description, 70, brief, sizeof brief);
      RAW(i ? ",{\"file\":" : "{\"file\":");
      used = json_string(out, size, used, m->file);
      RAW(m->hp ? ",\"hp\":true" : ",\"hp\":false");
      RAW(m->available ? ",\"available\":true,\"name\":" : ",\"available\":false,\"name\":");
      used = json_string(out, size, used, m->name);
      RAW(",\"author\":");
      used = json_string(out, size, used, m->author);
      RAW(",\"date\":");
      used = json_string(out, size, used, m->date);
      RAW(",\"description\":");
      used = json_string(out, size, used, brief);
      RAW(",\"manual\":");
      used = json_string(out, size, used, m->manual);
      RAW(",\"manual_url\":");
      used = json_string(out, size, used, m->manual_url);
      RAW("}");
    }
    RAW("]");
    #undef RAW
    if (used < size) {
      out[used] = '\0';
      return out;
    }
    size = used + 1;
  }
}

/* Whether row i shows under filter (0 all, 1 HP, 2 third party) and search. */
EMSCRIPTEN_KEEPALIVE
int npw_module_browser_shows(int i, int filter, const char *search) {
  np_module_filter f = filter == 1 ? NP_MODULE_FILTER_HP : filter == 2 ? NP_MODULE_FILTER_THIRD_PARTY : NP_MODULE_FILTER_ALL;
  return i >= 0 && np_module_browser_shows((unsigned)i, f, search);
}

/* Everything known about row i, for the details pane (UTF-8). */
EMSCRIPTEN_KEEPALIVE
const char *npw_module_details(int i) {
  if (i < 0 || (unsigned)i >= np_module_info_count)
    return "";
  size_t n = np_module_details((unsigned)i, NULL, 0);
  char *out = scratch_text(n + 1);
  if (!out)
    return "";
  np_module_details((unsigned)i, out, n + 1);
  return out;
}

/* The display name of a bundled module file (np_standard_modules), for the
   module list before the file is fetched; "" when it is not a standard one. */
EMSCRIPTEN_KEEPALIVE
const char *npw_standard_module_label(const char *file) {
  static char label[96];
  label[0] = '\0';
  const np_standard_module *m = np_standard_module_by_file(file);
  if (m)
    snprintf(label, sizeof label, "%s", m->name);
  return label;
}

EMSCRIPTEN_KEEPALIVE
const char *npw_module_report(int full) {
  if (!app)
    return "";
  size_t need = full ? np_module_report(app, NULL, 0) : np_module_pages(app, NULL, 0);
  if (need > 4u * 1024u * 1024u)
    return "Module report is too large.";
  char *out = scratch_text(need + 1);
  if (!out)
    return "";
  if (full)
    np_module_report(app, out, scratch_size);
  else
    np_module_pages(app, out, scratch_size);
  return out;
}

/* UTF-8 "bytes TAB name" lines. */
EMSCRIPTEN_KEEPALIVE
const char *npw_progmem_catalog(void) {
  size_t count = np_progmem_catalog(app, NULL, 0);
  np_program_info *items = count ? calloc(count, sizeof *items) : NULL;
  char *out = scratch_text(count * 96 + 1);
  if (!out || (count && !items)) {
    free(items);
    return out ? out : "";
  }
  if (count)
    np_progmem_catalog(app, items, count);
  size_t at = 0;
  for (size_t i = 0; i < count; i++)
    at += (size_t)snprintf(out + at, scratch_size - at, "%zu\t%s\n",
                           items[i].bytes, items[i].name);
  free(items);
  return out;
}

EMSCRIPTEN_KEEPALIVE
const char *npw_programs(void) {
  return np_progmem_catalog_for(app) == NP_PROGMEM_HP41_CATALOG ?
         npw_progmem_catalog() : "";
}

EMSCRIPTEN_KEEPALIVE
int npw_export_program(const char *path, int index) {
  return np_hp41_export_program(app, path, (size_t)index);
}

EMSCRIPTEN_KEEPALIVE
const char *npw_raw_import(const char *path) {
  char *out = scratch_text(256);
  if (!out)
    return "";
  out[0] = '\0';
  if (app)
    np_hp41_import_raw_file_report(app, path, out, scratch_size);
  return out;
}

EMSCRIPTEN_KEEPALIVE
int npw_raw_export(const char *path) { return np_hp41_export_raw(app, path); }

EMSCRIPTEN_KEEPALIVE
int npw_dump_import(const char *path) { int ok = np_hp41_import_dump(app, path);
  if (ok) register_invalidate();
  return ok;
}

EMSCRIPTEN_KEEPALIVE
int npw_dump_export(const char *path) { return np_hp41_export_dump(app, path); }

EMSCRIPTEN_KEEPALIVE
int npw_lod_import(const char *path) { int ok = np_hp41_import_lod(app, path);
  if (ok) register_invalidate();
  return ok;
}

EMSCRIPTEN_KEEPALIVE
int npw_lod_export(const char *path) { return np_hp41_export_lod(app, path); }

/* ---- Magnetic cards -------------------------------------------------- */

EMSCRIPTEN_KEEPALIVE
int npw_card_insert(const char *path, int blank, int protect) {
  return np_card_insert(app, path, blank != 0, protect != 0);
}

EMSCRIPTEN_KEEPALIVE
int npw_card_record(void) { return np_card_record(app); }
EMSCRIPTEN_KEEPALIVE
int npw_card_remove(void) { return np_card_remove(app); }
EMSCRIPTEN_KEEPALIVE
/* The card on the band (np_card_band): 1, its clipped corners << 1, 8 lettered,
   16 the reader's card is writable, 32 a shown card that wasn't read (548c). */
int npw_card_flags(void) {
  const np_card_slot *band = np_card_band(app);
  return band ? 1 | (band->clipped<<1) | (band->labelled?8:0) | (np_card_writable(app)?16:0) |
                (band == &app->shown ? 32 : 0) : 0;
}
EMSCRIPTEN_KEEPALIVE
const char *npw_card_field(unsigned field) { return np_card_slot_field(app,field); }
EMSCRIPTEN_KEEPALIVE
int npw_card_label(const char *title,const char *a,const char *b,const char *c,const char *d,const char *e) {
  const char *labels[]={a,b,c,d,e};
  return np_card_label(app,title,labels);
}

EMSCRIPTEN_KEEPALIVE
int npw_card_save(const char *path) { return np_card_save(app, path); }

/* Monotonic counter of completed synchronous card operations; the
 * frontend polls it to refresh card UI state. */
EMSCRIPTEN_KEEPALIVE
unsigned npw_card_completed(void) { return app ? app->card_completed : 0; }

/* Library handles are checked integers, never caller-supplied C pointers.
 * Catalogs outlive calculator switches; the page owns their staged files. */
#define WEB_LIBRARIES NP_CARD_CATALOG_COLLECTIONS
static np_card_library *card_libraries[WEB_LIBRARIES];
static np_card_library *web_library(int handle) {
  return handle > 0 && handle <= WEB_LIBRARIES ? card_libraries[handle - 1] : NULL;
}
/* Shared with packaging and frontend admission; unknown selectors fail closed. */
EMSCRIPTEN_KEEPALIVE
int npw_library_limit(int which) {
  const int limits[] = {NP_CARD_LIBRARY_CARDS, NP_CARD_CATALOG_COLLECTIONS,
    NP_CARD_CATALOG_CARDS, NP_CARD_LIBRARY_BYTES, NP_CARD_CATALOG_BYTES,
    NP_CARD_FILE_BYTES, NP_CARD_LIBRARY_FILES};
  return which >= 0 && which < (int)(sizeof limits / sizeof *limits) ? limits[which] : 0;
}
static char library_error[160];
EMSCRIPTEN_KEEPALIVE
const char *npw_library_error(void) { return library_error; }
static size_t web_card_count(void) {
  size_t count = 0;
  for (int i = 0; i < WEB_LIBRARIES; i++) count += np_card_count(card_libraries[i]);
  return count;
}
static int web_library_slot(void) {
  for (int i = 0; i < WEB_LIBRARIES; i++) if (!card_libraries[i]) return i;
  snprintf(library_error, sizeof library_error, "Session limit: %d collections.", WEB_LIBRARIES);
  return -1;
}
static bool web_library_fits(size_t count) {
  if (count <= NP_CARD_CATALOG_CARDS - web_card_count()) return true;
  snprintf(library_error, sizeof library_error, "Session limit: %d cards.", NP_CARD_CATALOG_CARDS);
  return false;
}
EMSCRIPTEN_KEEPALIVE
int npw_library_open(const char *path) {
  library_error[0] = 0;
  int slot = web_library_slot();
  if (slot < 0) return 0;
  np_card_library *library = np_card_library_open(path);
  if (!library) {
    snprintf(library_error, sizeof library_error,
      "Invalid card manifest (maximum %d cards per library).", NP_CARD_LIBRARY_CARDS);
    return 0;
  }
  if (!web_library_fits(np_card_count(library))) { np_card_library_close(library); return 0; }
  card_libraries[slot] = library;
  return slot + 1;
}
EMSCRIPTEN_KEEPALIVE
void npw_library_close(int handle) {
  if (!web_library(handle)) return;
  np_card_library_close(card_libraries[handle - 1]);
  card_libraries[handle - 1] = NULL;
}
EMSCRIPTEN_KEEPALIVE
int npw_library_count(int handle) { return (int)np_card_count(web_library(handle)); }
/* Fields 0..5: pac, id, title, file, provenance, kind; 6..10: A..E;
   11: printed card name; 12: All models pac label; 13: qualified pac name. */
EMSCRIPTEN_KEEPALIVE
const char *npw_library_field(int handle, int index, int field) {
  const np_card_entry *e = np_card_entry_at(web_library(handle), (size_t)index);
  if (!e) return "";
  switch (field) {
    case 0: return e->pac;
    case 1: return e->card;
    case 2: return e->title;
    case 3: return e->file;
    case 4: return e->provenance;
    case 5: return e->kind == NP_CARD_HP65_PROG ? "65" : "67/97";
    case 11: return np_card_display_name(e);
    case 12: case 13: {
      static char label[NP_CARD_PAC_LABEL_SIZE];
      np_card_pac_label(e, field == 12 ? NULL : "", label, sizeof label);
      return label;
    }
    default: return field >= 6 && field <= 10 ? e->key_labels[field - 6] : "";
  }
}
EMSCRIPTEN_KEEPALIVE
const char *npw_library_pac_label(int handle, int index) {
  const np_card_entry *e = np_card_entry_at(web_library(handle), (size_t)index);
  static char label[NP_CARD_PAC_LABEL_SIZE];
  const char *model = app && app->kml ? app->kml->model : NULL;
  return e && np_card_pac_label(e, model, label, sizeof label) ? label : "";
}
static char library_message[256];

EMSCRIPTEN_KEEPALIVE
const char *npw_library_card_preview(int handle, int index) {
  static char preview[257];
  preview[0] = np_card_preview_hp41(app, web_library(handle), (size_t)index,
                                    preview + 1, sizeof preview - 1) ? '1' : '0';
  return preview;
}
EMSCRIPTEN_KEEPALIVE
const char *npw_library_message(void) { return library_message; }
EMSCRIPTEN_KEEPALIVE
const char *npw_library_translation(int handle, int index, int bundled) {
  static char result[512];
  char ticket[NP_CARD_TRANSLATION_TICKET], detail[384];
  bool ready = np_card_translation_offer(app, web_library(handle), (size_t)index,
                                         bundled != 0, ticket, detail, sizeof detail);
  snprintf(result, sizeof result, "%s\n%s", ready ? ticket : "", detail);
  return result;
}
EMSCRIPTEN_KEEPALIVE
int npw_library_translate(int handle, int index, int bundled, const char *ticket) {
  return np_card_translation_load(app, web_library(handle), (size_t)index, bundled != 0,
                                  ticket, library_message, sizeof library_message);
}
EMSCRIPTEN_KEEPALIVE
int npw_library_is_program(int handle, int index) {
  return np_card_hp41_is_program(web_library(handle), index);
}
EMSCRIPTEN_KEEPALIVE
const char *npw_library_hp41_file(int handle, int index) {
  static char path[4200];
  return np_card_data_path(web_library(handle), index, path, sizeof path) ? path : "";
}
EMSCRIPTEN_KEEPALIVE
const char *npw_library_hp41_reader(void) {
  return np_card_hp41_reader_path(app);
}
EMSCRIPTEN_KEEPALIVE
const char *npw_library_hp41_offer(int handle, int index, int bundled, const char *proof) {
  static char result[512];
  char ticket[NP_CARD_TRANSLATION_TICKET], detail[384];
  np_card_hp41_status status = np_card_hp41_preview(app, web_library(handle), index, bundled != 0,
                                                    proof, ticket, detail, sizeof detail);
  snprintf(result, sizeof result, "%c%s\n%s", status, ticket, detail);
  return result;
}
EMSCRIPTEN_KEEPALIVE
const char *npw_library_hp41_environment(void) {
  static char value[24];
  snprintf(value, sizeof value, "%llx", (unsigned long long)np_card_hp41_environment(app));
  return value;
}
EMSCRIPTEN_KEEPALIVE
int npw_library_hp41_load(int handle, int index, int bundled, const char *proof, const char *ticket) {
  return np_card_hp41_load(app, web_library(handle), index, bundled != 0, proof, ticket,
                           library_message, sizeof library_message);
}
/* This entry point runs in the worker's private WASM instance. */
EMSCRIPTEN_KEEPALIVE
const char *npw_library_hp41_validate(const char *kml, const char *reader, const char *path) {
  static char proof[NP_CARD_HP41_PROOF_SIZE];
  np_app *target = np_open_for_keyboard(kml);
  np_card_hp41_job *job = target && np_module_load(target, reader) ?
      np_card_hp41_job_create(target, path) : NULL;
  snprintf(proof, sizeof proof, "%s", np_card_hp41_job_run(job));
  np_card_hp41_job_free(job);
  if (target) np_close(target);
  return proof;
}
EMSCRIPTEN_KEEPALIVE
int npw_library_load(int handle, int index) {
  if (!app) return 0;
  bool running = sim_running(app->sim);
  np_release(app);
  /* Card transport executes ROM cycles even when the UI was paused. */
  if (!running) sim_start(app->sim);
  int ok = np_card_load_report(app, web_library(handle), (size_t)index,
                              library_message, sizeof library_message);
  if (!running) sim_stop(app->sim);
  return ok;
}
/* The selected card on the band, without a read; library_message says so. */
EMSCRIPTEN_KEEPALIVE
int npw_library_show(int handle, int index) {
  return app && np_card_show(app, web_library(handle), (size_t)index, library_message, sizeof library_message);
}
EMSCRIPTEN_KEEPALIVE
int npw_library_write(int handle, const char *path) {
  np_card_library *library = web_library(handle);
  /* Exclusive creation prevents even a mistaken export path from replacing
   * a manifest or recorded card. The caller must use a fresh staging file. */
  if (!library || !path) return 0;
  FILE *f = fopen(path, "wx");
  if (!f) return 0;
  bool ok = np_card_library_write(library, f);
  if (fclose(f)) ok = false;
  if (!ok) remove(path);
  return ok;
}

/* Publish a new, isolated recorded-card library. No existing path is ever
 * replaced; cleanup is limited to files this call successfully reserved. */
EMSCRIPTEN_KEEPALIVE
int npw_library_capture(const char *manifest, const char *title,
                        const char *a, const char *b, const char *c,
                        const char *d, const char *e) {
  library_error[0] = 0;
  if (!app || !manifest || !title || !app->kml) return 0;
  bool hp65 = !strcmp(app->kml->model, "65");
  if (!hp65 && strcmp(app->kml->model, "67") && strcmp(app->kml->model, "97")) return 0;
  int slot = web_library_slot();
  if (slot < 0 || !web_library_fits(1)) return 0;
  np_card_entry entry = {0};
  entry.kind = hp65 ? NP_CARD_HP65_PROG : NP_CARD_HP67_XML;
  strcpy(entry.pac, "user-created");
  strcpy(entry.card, "USER001");
  strcpy(entry.file, hp65 ? "recorded.prog" : "recorded.xml");
  strcpy(entry.provenance, "Captured card snapshot; original source not recorded");
  if (!*title || strlen(title) >= sizeof entry.title) return 0;
  strcpy(entry.title, title);
  const char *labels[5] = {a, b, c, d, e};
  for (int i = 0; i < 5; ++i) {
    if (!labels[i] || strlen(labels[i]) >= sizeof entry.key_labels[i]) return 0;
    strcpy(entry.key_labels[i], labels[i]);
  }
  const char *slash = strrchr(manifest, '/');
  if (!slash) return 0;
  char path[4096];
  size_t prefix = (size_t)(slash - manifest) + 1;
  if (prefix + strlen(entry.file) >= sizeof path) return 0;
  memcpy(path, manifest, prefix);
  strcpy(path + prefix, entry.file);
  np_card_library *lib = np_card_library_create(manifest, "user-created", "My card snapshots");
  if (!lib) return 0;
  if (!np_card_library_add(lib, &entry)) { np_card_library_close(lib); return 0; }
  FILE *reserved = fopen(path, "wx");
  if (!reserved) { np_card_library_close(lib); return 0; }
  bool ok = fclose(reserved) == 0 && np_card_save(app, path);
  card_libraries[slot] = lib;
  if (ok) ok = npw_library_write(slot + 1, manifest);
  if (!ok) {
    remove(path);
    npw_library_close(slot + 1);
    return 0;
  }
  return slot + 1;
}

/* ---- On-screen printer paper ---------------------------------------- */

EMSCRIPTEN_KEEPALIVE
int npw_paper_width(void) { return NP_PAPER_WIDTH; }

EMSCRIPTEN_KEEPALIVE
int npw_paper_lines(void) { return app ? (int)app->paper_lines : 0; }

EMSCRIPTEN_KEEPALIVE
unsigned npw_paper_revision(void) { return app ? app->paper_revision : 0; }

/* The printed roll to or from its per-model file (np_paper_file): the page keeps each model's
 * roll in IndexedDB between sessions. */
EMSCRIPTEN_KEEPALIVE
int npw_paper_file(const char *path, int save) { return app && np_paper_file(app, path, save != 0); }

/* One byte per paper column; bit y (0..7) marks a printed pixel. */
EMSCRIPTEN_KEEPALIVE
const uint8_t *npw_paper_data(void) { return app ? app->paper : NULL; }

EMSCRIPTEN_KEEPALIVE
bool npw_paper_scale(const uint32_t *dots,int rows,uint32_t *pixels,int width,int first,int height) {
  return np_resample_paper(dots,NP_PAPER_WIDTH,rows,pixels,width,first,height);
}

/* Embedded paper: the skin's paper rectangle (i = 0 x, 1 y,
   2 width, 3 height; -1 without paper) and the unscaled dot image
   (NP_PAPER_WIDTH x npw_paper_dot_rows(), 0xAARRGGBB), so the page can
   draw the paper at device resolution with smoothing instead of enlarging
   the core's nearest-sampled skin pixels. np_paper_render is unchanged. */
EMSCRIPTEN_KEEPALIVE
int npw_printed_paper_at(int x, int y) { return np_printed_paper_at(app, x, y); }

EMSCRIPTEN_KEEPALIVE
int npw_paper_rect(int i) {
  if (!app || !app->kml || !app->kml->has_paper || app->printer.back) return -1;
  switch (i) {
  case 0: return app->kml->paper_offset.x;
  case 1: return app->kml->paper_offset.y;
  case 2: return app->kml->paper_size.width;
  case 3: return app->kml->paper_size.height;
  default: return -1;
  }
}

EMSCRIPTEN_KEEPALIVE
int npw_paper_dot_rows(void) { return app ? np_paper_dot_rows(app->kml) : 0; }

/* The paper on the face grows from one line to the whole paper
   rectangle.  The visible rows are the bottom rows of the tape; the page
   draws only that part, bottom anchored, starting np_paper_visible_top()
   skin pixels below the top of the paper rectangle. */
EMSCRIPTEN_KEEPALIVE
int npw_paper_visible_rows(void) { return app ? np_paper_visible_dot_rows(app) : 0; }

EMSCRIPTEN_KEEPALIVE
int npw_paper_visible_top(void) {
  if (!app || !app->kml) return 0;
  return np_paper_visible_top(app->kml, np_paper_visible_dot_rows(app));
}

/* The visible dot rows (npw_paper_visible_rows() x NP_PAPER_WIDTH). */
EMSCRIPTEN_KEEPALIVE
const uint32_t *npw_paper_dots(void) {
  static uint32_t *image; static int capacity;
  int rows = npw_paper_visible_rows();
  if (rows <= 0) return NULL;
  if (rows > capacity) {
    uint32_t *next = realloc(image, (size_t)rows * NP_PAPER_WIDTH * sizeof *next);
    if (!next) return NULL;
    image = next; capacity = rows;
  }
  return np_paper_visible_dots(app, image, rows) ? image : NULL;
}

EMSCRIPTEN_KEEPALIVE
void npw_paper_clear(void) { np_paper_clear(app); }

/* The HP printer font (as Win32's "HP printer font (smooth)" paper style and
   Android's PaperFont): the tape decoded to text cells, {kind, lines, then
   per retained line the cell count, or -1 when the line is not text at all,
   followed by column, font code point and ROM dot count triples} into a
   static buffer the page reads directly. NULL unless the HP printer font
   setting is for this model's printer (np_paper_font_applies: a built-in
   printer, or the HP-41's thermal 82143A as an option now),
   when the page keeps the ROM dots. */
static int *npw_paper_text_flat;
static size_t npw_paper_text_capacity, npw_paper_text_written;
EMSCRIPTEN_KEEPALIVE
const int *npw_paper_text(void) {
  np_app *a = app;
  npw_paper_text_written = 0;
  if (!np_paper_font_applies(a))
    return NULL;
  np_paper_text_kind kind = np_paper_text_kind_of(a);
  unsigned lines = a->paper_lines > NP_PAPER_LINES ? NP_PAPER_LINES : a->paper_lines;
  size_t need = 2 + (size_t)lines * (1 + NP_PAPER_TEXT_CELLS * 3);
  if (need > npw_paper_text_capacity) {
    int *next = realloc(npw_paper_text_flat, need * sizeof *next);
    if (!next)
      return NULL;
    npw_paper_text_flat = next;
    npw_paper_text_capacity = need;
  }
  int *flat = npw_paper_text_flat;
  flat[0] = (int)kind;
  flat[1] = (int)lines;
  size_t n = 2;
  for (unsigned line = 0; line < lines; line++) {
    np_paper_cell cells[NP_PAPER_TEXT_CELLS];
    int c = np_paper_line_cells(a, line, cells, NP_PAPER_TEXT_CELLS);
    if (c < 0) {
      flat[n++] = -1;
      continue;
    }
    flat[n++] = c;
    const uint8_t *tape = a->paper + (size_t)line * NP_PAPER_WIDTH;
    for (int i = 0; i < c; i++) {
      int dots = 0;
      for (int x = 0; x < 5; x++)
        for (int y = 0; y < 8; y++)
          dots += (tape[cells[i].column + x] >> y) & 1;
      flat[n++] = cells[i].column;
      flat[n++] = (int)cells[i].glyph;
      flat[n++] = dots;
    }
  }
  npw_paper_text_written = n;
  return flat;
}
/* Words in npw_paper_text's buffer (0 with its NULL). */
EMSCRIPTEN_KEEPALIVE
int npw_paper_text_length(void) { return (int)npw_paper_text_written; }

EMSCRIPTEN_KEEPALIVE
int npw_paper_save(const char *path) { return np_paper_save(app, path); }

/* Printer paper as plain text (Copy as Text, Save as Text...; np_paper_text,
 * doc/native/printer-text.md): UTF-8 with LF line ends, kept until the next
 * call; NULL when there is no paper or no printer to read. */
static char *npw_paper_plain;
EMSCRIPTEN_KEEPALIVE
const char *npw_paper_plain_text(void) {
  free(npw_paper_plain);
  npw_paper_plain = np_paper_text(app, "\n", NULL);
  return npw_paper_plain;
}

/* The same tape as a PNG (np_paper_save_png, the
 * Win32 export's encoder: pixel for pixel the PBM above). The file is always
 * black ink, whatever the page's print color. */
EMSCRIPTEN_KEEPALIVE
int npw_paper_save_png(const char *path) { return np_paper_save_png(app, path, false); }

#include "web_hp75.h"

/* The HP-41's display font (np_hp41_set_font): change >= 0 sets it; returns it,
   or -1 when no HP-41 is open and nothing was to be set. */
EMSCRIPTEN_KEEPALIVE
int npw_hp41_font(int change) {
  if (change >= 0) np_hp41_set_font(app, change);
  else if (!np_hp41_font_applies(app)) return -1;
  return np_hp41_font();
}
EMSCRIPTEN_KEEPALIVE
const char *npw_hp41_font_name(int font) {
  const char *name = np_hp41_font_name(font);
  return name ? name : "";
}

/* 82143A physical switch: -1 query, 0 MAN, 1 TRACE, 2 NORM. */
EMSCRIPTEN_KEEPALIVE
int npw_printer_mode(int change) { return np_printer_mode(app, change); }

/* ---- Audio ----------------------------------------------------------- */
/* The WebAudio graph (AudioContext + node) lives in JS; these expose the
 * portable square-wave renderer in native/audio.c so the browser output
 * matches the Win32/Android tone generation exactly. */

EMSCRIPTEN_KEEPALIVE
void npw_audio_render(int16_t *samples, size_t count, unsigned rate) {
  np_audio_render(samples, count, rate);
}

EMSCRIPTEN_KEEPALIVE
void npw_audio_mute(int mute) { np_audio_mute(mute != 0); }

EMSCRIPTEN_KEEPALIVE
int npw_beep_supported(void) { return np_beep_supported(app); }

EMSCRIPTEN_KEEPALIVE
void npw_allow_beep(int allow) { np_audio_allow_beep(allow != 0); }

EMSCRIPTEN_KEEPALIVE
void npw_audio_silence(void) { np_audio_silence(); }

EMSCRIPTEN_KEEPALIVE
unsigned npw_audio_events(void) { return np_audio_events(); }

/* ---- Imported skin preflight ---------------------------------------- */
/* Import-only validation for eventual custom skins: parses the KML and
 * checks image references and the memory budget without opening a
 * simulator, mirroring np_skin_preflight from native/app.h.  Results
 * live in bridge-owned storage until the next call. */

static bool preflight_ok;
static np_skin_info preflight_info;
static char preflight_error[512] = "";

EMSCRIPTEN_KEEPALIVE
int npw_skin_preflight(const char *path) {
  memset(&preflight_info, 0, sizeof preflight_info);
  preflight_error[0] = '\0';
  preflight_ok =
      np_skin_preflight(path, &preflight_info,
                        preflight_error, sizeof preflight_error);
  return preflight_ok;
}

EMSCRIPTEN_KEEPALIVE
const char *npw_skin_preflight_model(void) {
  return preflight_ok ? preflight_info.model : "";
}

EMSCRIPTEN_KEEPALIVE
const char *npw_skin_preflight_error(void) { return preflight_error; }

/* ---- Same-model skin selection --------------------------------------- */
/* Presentation-only transaction from native/skin_switch.c: the sim,
 * state, peripherals and run flag keep their identity, and a failed
 * selection leaves the current skin and core untouched. */

static char skin_error[512] = "";

EMSCRIPTEN_KEEPALIVE
int npw_select_skin(const char *kml_path) {
  skin_error[0] = '\0';
  return np_select_skin(app, kml_path, skin_error, sizeof skin_error);
}

EMSCRIPTEN_KEEPALIVE
const char *npw_select_skin_error(void) { return skin_error; }

/* ---- Firmware choice (native/firmware.h; the Q2) ------------------- */
/* The page stages the model's sibling NCDs next to the open one first. */
EMSCRIPTEN_KEEPALIVE
int npw_firmware_count(void) { return app ? np_firmware_count(app) : 0; }
EMSCRIPTEN_KEEPALIVE
const char *npw_firmware_name(int i) {
  const char *s = app ? np_firmware_name(app, i) : NULL;
  return s ? s : "";
}
EMSCRIPTEN_KEEPALIVE
const char *npw_firmware_label(int i) {
  const char *s = app ? np_firmware_label(app, i) : NULL;
  return s ? s : "";
}
/* HP-41 clock from the computer, for every HP-41 (np_hp41_set_host_clock);
   -1 asks. */
EMSCRIPTEN_KEEPALIVE
int npw_hp41_host_clock(int on) {
  if (on >= 0) np_hp41_set_host_clock(on != 0);
  return np_hp41_host_clock();
}
/* Panamatik: a board runs this calculator; keep every board awake (app-wide). */
EMSCRIPTEN_KEEPALIVE
int npw_lp_present(void) { return app && np_lp_present(app->sim); }
EMSCRIPTEN_KEEPALIVE
void npw_lp_set_keep_awake(int on) { np_lp_set_keep_awake(on != 0); }
/* The default face shows the keys of the calculator the board runs (np_lp_guise_update): true
   when the face was laid out again; the page stages a guest face that was not there. */
EMSCRIPTEN_KEEPALIVE
void npw_lp_set_guise(int on) { np_set_lp_guise(on != 0); }
EMSCRIPTEN_KEEPALIVE
int npw_lp_guise_update(void) { return app && np_lp_guise_update(app); }
EMSCRIPTEN_KEEPALIVE
const char *npw_lp_guise_missing(void) {
  const char *m = np_lp_guise_missing(app);
  return m ? m : "";
}
EMSCRIPTEN_KEEPALIVE
void npw_lp_guise_retry(void) { np_lp_guise_retry(app); }

EMSCRIPTEN_KEEPALIVE
int npw_skin_sets_firmware_default(void) {
  return app && app->kml && app->kml->rom_fn;
}

EMSCRIPTEN_KEEPALIVE
const char *npw_firmware_current(void) {
  const char *s = app ? np_firmware_current(app) : NULL;
  return s ? s : "";
}
/* Cold start on the named firmware; 0 leaves the calculator unchanged. */
EMSCRIPTEN_KEEPALIVE
int npw_firmware_select(const char *name) { return app && np_firmware_select(app, name); }

EMSCRIPTEN_KEEPALIVE
const char *npw_progmem_export_text(int index, const char *rows) {
  static np_progmem_program draft;
  char error[128];
  if (!app || !app->kml || !np_progmem_parse_rows(np_active_model(app), rows, &draft, error, sizeof error))
    return NULL;
  char *listing = np_progmem_export_text(app, index, &draft);
  if (!listing)
    return NULL;
  size_t size = strlen(listing) + 1;
  char *result = scratch_text(size);
  if (result)
    memcpy(result, listing, size);
  free(listing);
  return result;
}

EMSCRIPTEN_KEEPALIVE
const char *npw_progmem_import_text(int index, const char *listing) {
  static np_progmem_program draft;
  char error[256] = "Cannot import the listing.";
  bool catalog = np_progmem_catalog_for(app) != NP_PROGMEM_NO_CATALOG;
  bool ok =
      app && app->kml &&
      (catalog ? np_progmem_import_catalog(app, index, listing, error, sizeof error)
               : np_progmem_import_listing(np_active_model(app), listing, &draft, error, sizeof error));
  progmem_result.status = ok ? NP_PROG_OK : NP_PROG_BAD_CODE;
  if (!ok)
    snprintf(progmem_text, sizeof progmem_text, "%s", error);
  else if (catalog)
    progmem_text[0] = 0;
  else
    np_progmem_rows(&draft, progmem_text, sizeof progmem_text);
  return progmem_text;
}

EMSCRIPTEN_KEEPALIVE
const char *npw_editor(const char *cmd, int at, const char *value) {
  static char *result;
  static unsigned snapshot_id;
  char path[64];
  if (!strcmp(cmd, "apply")) {
    snprintf(path, sizeof path, "/nonpareil-editor-%u.state", ++snapshot_id);
    value = path;
  }
  free(result);
  result = np_editor_command(&editor, app, cmd, at, value);
  if (!strcmp(cmd, "apply"))
    progmem_result.status = result ? NP_PROG_OK : NP_PROG_BAD_CODE;
  return result;
}
