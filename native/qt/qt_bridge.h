/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The Qt front end's whole view of the calculator core, in plain C types. The Qt code (C++) never
   includes the core's headers (app.h and kml.h use C-only constructs) and the core never sees a Qt
   type: this file and qt_bridge.c are the one border, so another front end or a merge with another
   Qt conversion of the core touches this layer alone. */
#ifndef NPQ_BRIDGE_H
#define NPQ_BRIDGE_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct npq_app npq_app;   /* the core's np_app */

/* ---- the presentation tables shared with the Windows front end (native/win32_ux.h) ---- */
enum { NPQ_MENU_EDIT, NPQ_MENU_VIEW, NPQ_MENU_ZOOM };
/* A menu command: its place in the shared enum; NPQ_SEPARATOR and the popups below are not commands. */
enum { NPQ_SEPARATOR = -1, NPQ_POPUP_SPEED = -2, NPQ_POPUP_VARIANT = -3, NPQ_POPUP_ZOOM = -4, NPQ_ZOOM_SIZES = -2 };
/* The index-th entry of a menu (label with & accelerators and a TAB before its shortcut, or NULL);
   false past the end. */
bool npq_ux_menu(int menu, int index, int *command, const char **label);
int npq_speed_count(void);
const char *npq_speed_label(int index);
double npq_speed_value(int index);
int npq_speed_default(void);
/* The commands of the shared Edit, View and Zoom menus (win32_ux.h's NP_UX_*; qt_bridge.c checks them). */
enum { NPQ_EDIT_PAUSE, NPQ_EDIT_RESET, NPQ_EDIT_COPY_VALUE, NPQ_EDIT_COPY_TEXT, NPQ_EDIT_COPY_IMAGE, NPQ_EDIT_PASTE,
       NPQ_EDIT_FACTORY_RESET };
enum { NPQ_VIEW_ROTATE, NPQ_VIEW_LOCK, NPQ_VIEW_PROPORTIONS, NPQ_VIEW_MAGNIFY, NPQ_VIEW_COMPACT, NPQ_VIEW_BACK };
enum { NPQ_ZOOM_IN, NPQ_ZOOM_OUT, NPQ_ZOOM_DEFAULT };
/* Tools menu labels by the shared tool numbers (NPQ_TOOL_*, the order of win32_ux.h's NP_UX_*). */
enum { NPQ_TOOL_REGISTERS, NPQ_TOOL_TRACE, NPQ_TOOL_BREAKPOINTS, NPQ_TOOL_DISASSEMBLY, NPQ_TOOL_EDIT_REGISTER,
       NPQ_TOOL_HPIL, NPQ_TOOL_INFRARED, NPQ_TOOL_MODULES, NPQ_TOOL_ROM_PAGES, NPQ_TOOL_MODULE_INFO,
       NPQ_TOOL_MEMORY_EDITOR, NPQ_TOOL_THERMAL_UDP, NPQ_TOOL_PILBOX_SERIAL, NPQ_TOOL_THERMAL_SERIAL,
       NPQ_TOOL_CARD_LIBRARY, NPQ_TOOL_PAPER, NPQ_TOOL_PROGRAM_LIBRARY, NPQ_TOOL_PROGRAM_MEMORY,
       NPQ_TOOL_STACK, NPQ_TOOL_NUT_RAM, NPQ_TOOL_HP75_MODULES, NPQ_TOOL_HP75_HPIL, NPQ_TOOL_COUNT };
const char *npq_tool_label(int tool);
/* "Nonpareil+ <version>" and the About body for this front end (np_about_text). */
const char *npq_version(void);
size_t npq_about(char *text, size_t size, const char *frontend);

/* ---- settings the Windows Settings dialog has and this front end keeps (win32_settings.h's bits and labels) ---- */
enum { NPQ_OPT_TOP = 1, NPQ_OPT_SINGLE = 4, NPQ_OPT_AUTOSAVE = 8, NPQ_OPT_KNOWN_RESUME = 256, NPQ_OPT_KNOWN_FRESH = 512, NPQ_OPT_EXIT_SAVE = 16, NPQ_OPT_TITLE = 32, NPQ_OPT_MENU = 64, NPQ_OPT_SINGLE_MODEL = 2048 };
bool npq_option_label(unsigned bit, const char **label);   /* false when the shared table has no such option */

/* ---- the catalog of installed calculators (Choose Calculator) ---- */
typedef struct {
  const char *id, *title, *label, *family, *path;
  bool adaptive;
} npq_known;
/* Scan a faceplates folder; returns how many calculators were found (kept until the next scan). */
size_t npq_catalog_scan(const char *root);
const npq_known *npq_catalog_item(size_t index);
/* The Choose Calculator entry of the Windows menu: one per model (its default face), labelled as Windows
   labels it. Fills label and returns true; false for a variant the menu leaves out. */
bool npq_catalog_menu_entry(size_t index, char *label, size_t size);
/* The model's icon as Windows draws it for the title bar: its default face fitted into size x size squares, one
   buffer of size*size words (0xAARRGGBB, a transparent border) per entry of sizes. false when the model has no
   default face. */
bool npq_model_icons(const char *model, const int *sizes, int count, uint32_t *const *argb);
/* The resize rule of the Windows window: whether a drag keeps the face's proportions (a bitmap face always;
   an adaptive one when Keep Proportions is set, switched while Ctrl is held), and the window size that has
   them. edge is NPQ_EDGE_*; width and height go in as the proposed window size and come out as the fitted one. */
enum { NPQ_EDGE_RIGHT = 2, NPQ_EDGE_BOTTOM = 6, NPQ_EDGE_BOTTOMRIGHT = 8 };
bool npq_keep_proportions(bool adaptive, bool keep_setting, bool ctrl);
bool npq_aspect_fit(int edge, long *width, long *height, long frame_w, long frame_h, long content_w,
                    long content_h, long min_w, long min_h);

/* ---- one open calculator ---- */
npq_app *npq_open(const char *kml_path);           /* NULL on failure: see npq_open_error */
const char *npq_open_error(void);
void npq_close(npq_app *a);
int npq_width(const npq_app *a);                    /* the face's pixels as painted */
int npq_height(const npq_app *a);
const uint32_t *npq_pixels(const npq_app *a);       /* 0xAARRGGBB, width x height */
bool npq_adaptive(const npq_app *a);                /* the face can be painted at another size */
/* Paint an adaptive face for a canvas of this many pixels, keeping its aspect; false for a bitmap skin. */
bool npq_fit(npq_app *a, int width, int height);
/* As npq_fit, but drawn at exactly width x height with each axis scaled on its own (an adaptive face that is stretched, not kept in its
   proportions): the faceplate is rendered at that size, so it stays sharp instead of being resampled afterwards. */
bool npq_fit_stretched(npq_app *a, int width, int height);
bool npq_draw(npq_app *a);                          /* true when the pixels changed and were repainted */
const char *npq_model(const npq_app *a);         /* running model, including an LP guest */
const char *npq_loaded_model(const npq_app *a);  /* model that owns the window and saved files */
const char *npq_display_text(npq_app *a);           /* never NULL */
/* Edit > Copy Display as Value, as Windows copies it: the display read as a number ('.' for the radix, E before an
   exponent, no digit grouping), or its text when it shows text. Returns 1 for a number, 2 for text, 0 for an empty
   display and -1 when the display cannot be read as a value; out is empty for the last two. */
int npq_display_value(npq_app *a, char *out, size_t size);
unsigned npq_capabilities(npq_app *a);
bool npq_beep_supported(npq_app *a);                   /* the model has a beeper (Settings > Allow Beep) */
bool npq_is_hp75(const npq_app *a);

/* ---- time and input ---- */
void npq_tick(npq_app *a, double seconds);
void npq_pointer(npq_app *a, int x, int y, bool down);
/* A host key (native/keymap.h NP_HOST_* or a character) from the keyboard `source` (the scan code plus
   0x10000), up when `down` is false. */
void npq_input_time(npq_app *a, double ms);         /* the next press's own time stamp (np_input_time) */
void npq_key(npq_app *a, int source, int host, bool down);
void npq_key_release(npq_app *a, int source);       /* the key `source` came up */
bool npq_host_key_mapped(npq_app *a, int host);
bool npq_set_speed(npq_app *a, double ratio);
double npq_speed(const npq_app *a);                 /* the ratio the calculator runs at now; 0 is Maximum */
void npq_reset(npq_app *a);                         /* Edit > Reset */
bool npq_pause(npq_app *a);                         /* toggles; true when now paused */
bool npq_paused(const npq_app *a);

/* ---- view ---- */
bool npq_magnify(const npq_app *a);
void npq_set_magnify(npq_app *a, bool on);
void npq_set_magnify_orientation(npq_app *a, char orientation, bool on);   /* 'L' or 'P': each keeps its own choice */
bool npq_has_compact(const npq_app *a);
bool npq_compact(const npq_app *a);
void npq_set_compact(npq_app *a, bool on);

/* ---- state ---- */
bool npq_state_save(npq_app *a, const char *path);
bool npq_state_restore(npq_app *a, const char *path);
bool npq_state_restore_copy(npq_app *a, const char *copy, const char *original);
bool npq_changed(const npq_app *a);                     /* np_changed: since it was opened, restored or saved for the user */
void npq_set_unchanged(npq_app *a);
void npq_set_saved(npq_app *a);   // a program that is running goes on changing it
bool npq_used(const npq_app *a);   /* np_used */
const char *npq_state_notice(void);
/* The calculator a saved state was made on, from the firmware its first line names: the default face of that model in
   the catalog. false for a file that is no state, or a model that is not installed. */
bool npq_state_calculator(const char *state_path, char *kml, size_t size);

/* ---- help text (the shared keyboard map) ---- */
size_t npq_keyboard_help(npq_app *a, char *text, size_t size);
bool npq_keymap_labels_available(const npq_app *a);
bool npq_keymap_labels(const npq_app *a);
void npq_set_keymap_labels(npq_app *a, bool on);

/* ---- sound through Qt Multimedia on Linux and macOS ---- */
bool npq_audio_start(void);
void npq_audio_stop(void);
void npq_audio_pump(void);
void npq_audio_unmute(void);
void npq_audio_silence(void);
void npq_audio_render(int16_t *samples, size_t frames, unsigned rate);


/* ---- Program Memory (tools > Program Memory...): the core's program editor ---- */
typedef struct npq_pm npq_pm;                       /* one editor over the open calculator's program memory */
enum { NPQ_CAP_PROGRAM_MEMORY = 1024 };
bool npq_has_capability(npq_app *a, unsigned capability);
npq_pm *npq_pm_create(void);
void npq_pm_destroy(npq_pm *p);
/* The catalog (HP-41 programs, HP-95C slots, HP-65 memory) lists the programs one at a time: kind 0 has none. */
int npq_pm_kind(const npq_app *a);
enum { NPQ_PM_NO_CATALOG = 0, NPQ_PM_HP41 = 1, NPQ_PM_HP95C = 2, NPQ_PM_HP65 = 3 };
size_t npq_pm_catalog(npq_app *a, char *labels, size_t each, size_t capacity);   /* the item labels, each bytes apart */
bool npq_pm_open(npq_pm *p, npq_app *a, int index);   /* reads the program; false: see npq_pm_message */
const char *npq_pm_message(const npq_pm *p);
const char *npq_pm_errors(const npq_pm *p);   /* every bad line of the last text, or "" */
int npq_pm_index(const npq_pm *p);
int npq_pm_rows(const npq_pm *p);
const char *npq_pm_row_number(const npq_pm *p, int row);  /* the step number as an exported listing writes it */
const char *npq_pm_row_codes(const npq_pm *p, int row);
const char *npq_pm_row_label(const npq_pm *p, int row);   /* the mnemonic as the Windows list shows it */
int npq_pm_choices(const npq_pm *p);
const char *npq_pm_choice_codes(const npq_pm *p, int i);
const char *npq_pm_choice_label(const npq_pm *p, int i);
/* action: "insert", "replace" or "delete" at a 0-based row (insert at the row count appends). */
bool npq_pm_edit(npq_pm *p, const char *action, int row, const char *value);
bool npq_pm_history(npq_pm *p, bool redo);
const char *npq_pm_history_label(const npq_pm *p, bool redo);   /* "" when there is nothing to undo or redo */
bool npq_pm_apply(npq_pm *p, const char *snapshot_path);   /* snapshot_path is "" for a catalog */
bool npq_pm_snapshot_retained(const npq_pm *p);
const char *npq_pm_new_name(const npq_pm *p);              /* the name of a program not yet applied, or "" */
bool npq_pm_new_program(npq_pm *p, const char *name);
bool npq_pm_import(npq_pm *p, const char *text);           /* a listing, as the steps */
bool npq_pm_convert(npq_pm *p, const char *text);          /* Edit as Text's Convert Text to Steps */
/* These return malloc'd text (free with npq_free) or NULL with npq_pm_message set. */
char *npq_pm_text(const npq_pm *p);                        /* Edit as Text and Copy */
char *npq_pm_export_file(const npq_pm *p);                 /* the listing file */
char *npq_pm_export_as(npq_pm *p, const char *format);
char *npq_pm_export_edited_as(npq_pm *p, const char *format, const char *text);
char *npq_pm_export_edited_text(npq_pm *p, const char *text);
const char *npq_pm_unread_message(const npq_pm *p);
void npq_free(void *p);
typedef struct { const char *id, *label, *extension; bool utf16; } npq_format;
int npq_pm_formats(npq_app *a, npq_format *out, int capacity);   /* ours first, then the other programs' */
char *npq_listing_decode(const void *bytes, size_t length, char *error, size_t size);   /* a file's bytes as UTF-8 */
/* The HP-41 .raw files. */
bool npq_hp41_import_raw(npq_app *a, const unsigned char *code, size_t length, char *message, size_t size);
size_t npq_hp41_program_bytes(npq_app *a, size_t index, unsigned char *out, size_t capacity);
size_t npq_hp41_all_program_bytes(npq_app *a, unsigned char *out, size_t capacity);


/* ---- Stack and Registers ---- */
/* One record per line, kind TAB label TAB value: S stack and display, F flag, R storage register, N note,
   M a matrix (label: its columns, value: its title) followed by its E elements. The caller frees both. */
char *npq_reg_fields(npq_app *a);
char *npq_reg_writable(npq_app *a);   /* one '1' (Set can change the record) or '0' per record */
bool npq_reg_set(npq_app *a, char kind, const char *label, const char *text, char *message, size_t size);
char *npq_reg_clipboard(npq_app *a);
bool npq_flag_tip(npq_app *a, const char *label, char *purpose, size_t size);
bool npq_flag_question(npq_app *a, const char *label, bool set, char *question, size_t size);
bool npq_is_hp75_calculator(const npq_app *a);   /* the HP-75C has no stack */


/* ---- pointer feel: the hand over a control, sliding a switch, moving the window by the display ---- */
bool npq_hover_control(npq_app *a, int x, int y);   /* a key, a switch or the printed paper is under the point */
bool npq_skin_control(npq_app *a, int x, int y);    /* a key or a switch (the right-click menu is not offered there) */
bool npq_skin_drag(npq_app *a, int x, int y);       /* the display glass without a control: it moves a window with no title bar */
void npq_pointer_move(npq_app *a, int x, int y);    /* the pointer moved with the button held; (-1, -1) outside the face */
int npq_power_switch_at(npq_app *a, int x, int y);   /* the OFF/ON slide switch under the point, or -1 */
bool npq_switch_position(npq_app *a, int index, int *position);
bool npq_switch_rect(npq_app *a, int index, int *x, int *y, int *w, int *h);
/* Face-pixel centers of the skin's keys. Tests tap ON wherever this orientation put it. */
int npq_key_centers(npq_app *a, int *x, int *y, int cap);
void npq_pointer_release(npq_app *a);               /* the button was let go, as the Windows front end releases it */
size_t npq_about_windows(char *text, size_t size);  /* the Windows About text, with the credits */
/* ---- skins (File > Select skin, View > Variant) and orientation ---- */
/* Faceplate pacs (a folder named faceplate-pacs, as beside the Windows program) join the catalog. */
void npq_catalog_pacs(const char *folder);
size_t npq_catalog_count(void);   /* the catalog's size after the pacs were added */
/* A Recent Calculators entry as Windows names it: the calculator's full name ("HP-15C Programmable Scientific
   Calculator"), with its face's name when that is not the default one; a file that is no calculator of the catalog
   (a skin of the user's own, a configuration, a saved state) by its file name. */
void npq_recent_name(const char *path, char *out, size_t size);
typedef struct {
  char caption[384];   /* the menu text */
  char path[4096];     /* the skin's KML */
  bool checked;        /* the skin shown now */
  bool base;           /* the model's default face */
} npq_skin_choice;
/* The entries of File > Select skin (select_menu: packs of faces) or View > Variant (the faces of the pack shown),
   for the open calculator whose skin is current_skin. Returns how many were written. */
size_t npq_skin_choices(npq_app *a, const char *current_skin, bool select_menu, npq_skin_choice *out, size_t capacity);
/* Show the calculator with another skin, keeping the machine. false with the reason in error. */
bool npq_select_skin(npq_app *a, const char *kml, char *error, size_t size);
/* A variant is remembered by its folder name; these convert between it and the skin's KML. */
bool npq_skin_folder(const char *kml, char *folder, size_t size);
bool npq_variant_path(const char *model, const char *folder, char *kml, size_t size);   /* a remembered folder that is still a skin of the model */
bool npq_default_skin(const char *model, char *kml, size_t size);
bool npq_same_path(const char *a, const char *b);
/* Rotate and Lock Orientation. */
bool npq_has_two_orientations(const npq_app *a);
bool npq_has_alt_face(const npq_app *a);                       /* an adaptive face with another orientation */
bool npq_alt_design_size(const npq_app *a, int *width, int *height);
bool npq_shown_design_size(const npq_app *a, int *width, int *height);
char npq_orientation_lock(const npq_app *a);                   /* 0, 'L' or 'P' */
char npq_shown_orientation(const npq_app *a);
void npq_set_orientation_lock(npq_app *a, char lock);
bool npq_show_locked_face(npq_app *a);
bool npq_show_orientation(npq_app *a, char orientation);   /* the face of 'L' or 'P' at its design size, without a lock */
bool npq_paired_orientation(npq_app *a, const char *current_skin, char *kml, size_t size);   /* a bitmap skin's other orientation */


/* ---- firmware, Factory Reset and Paste ---- */
int npq_firmware_count(npq_app *a);
const char *npq_firmware_name(npq_app *a, int i);
const char *npq_firmware_label(npq_app *a, int i);
const char *npq_firmware_current(npq_app *a);
const char *npq_firmware_label_of(const char *name);
bool npq_firmware_select(npq_app *a, const char *name);   /* clears the memory and starts afresh */
bool npq_lp_present(npq_app *a);                          /* a Panamatik calculator runs */
bool npq_lp_keep_awake(void);
void npq_lp_set_keep_awake(bool on);
bool npq_lp_guise(void);
void npq_lp_set_guise(bool on);
bool npq_lp_guise_update(npq_app *a);                     /* true when the face changed */
const char *npq_lp_guise_label(npq_app *a);               /* the name shown under the keys of the board's calculator, "" for its own */
bool npq_lp_switch_for_test(npq_app *a, const char *entry, bool backward);   /* the firmware's model menu (hold 1, then + or - and ENTER), as the core's test does it */
bool npq_factory_reset(npq_app *a, const char *recovery_state_path);
bool npq_known_model(const char *model);
/* Paste as entry into X: the text is typed with physical key presses at the firmware's own pace. */
typedef struct npq_paste npq_paste;
enum { NPQ_PASTE_IDLE, NPQ_PASTE_ACTIVE, NPQ_PASTE_COMPLETE, NPQ_PASTE_CANCELLED };
size_t npq_paste_max_text(void);
npq_paste *npq_paste_begin(npq_app *a, const char *text, uint64_t now_ms, char *error, size_t size);   /* NULL with the reason */
int npq_paste_tick(npq_paste *p, npq_app *a, uint64_t now_ms);
void npq_paste_cancel(npq_paste *p, npq_app *a, const char *reason);
const char *npq_paste_reason(const npq_paste *p);
void npq_paste_free(npq_paste *p);


/* The calculator's title as the Windows window shows it before " - Nonpareil+": its full name, with "HP-" before a
   number (HP-15C, HP-41CV). Falls back to the model id; "" without a calculator. */
size_t npq_model_title(const npq_app *a, char *out, size_t size);
/* ---- what the open calculator offers (np_capabilities) ---- */
enum { NPQ_CAP_HP41 = 1, NPQ_CAP_CARD = 2, NPQ_CAP_PRINTER = 4, NPQ_CAP_HPIL = 8, NPQ_CAP_INFRARED = 16,
       NPQ_CAP_PRINTER82143 = 32, NPQ_CAP_MEMORY = 64, NPQ_CAP_HP41_CARD_READER = 128, NPQ_CAP_PROGRAM_LIBRARY = 512,
       NPQ_CAP_PAPER_TEXT = 2048, NPQ_CAP_NUT_RAM = 16384, NPQ_CAP_HP75 = 32768, NPQ_CAP_HP75_LARGE_SCREEN = 65536 };

/* ---- HP-41: new session, V41 configurations (.lod) and DM41 dumps (.d41) ---- */
bool npq_hp41_new(npq_app *a, bool remove_modules);
bool npq_hp41_export_lod(npq_app *a, const char *path);
bool npq_hp41_import_lod(npq_app *a, const char *path);   /* into an app just opened; "" gives the default configuration */
const char *npq_hp41_lod_error(void);
bool npq_hp41_import_dump(npq_app *a, const char *path);
bool npq_hp41_export_dump(npq_app *a, const char *path);


/* ---- the printer's paper (Tools > Printer Paper and its exports) ---- */
unsigned npq_paper_lines(const npq_app *a);
unsigned npq_paper_revision(const npq_app *a);
int npq_paper_roll_pixels(unsigned lines, int width);   /* the roll's height when it is `width` pixels wide */
int npq_paper_line_pixels(int width);                   /* one printed line's height at that width (a scroll step) */
/* The dots of the roll, rows scroll .. scroll+height of the roll at `width`, as ARGB words (white paper, black or blue ink). */
void npq_paper_render(npq_app *a, int width, int scroll, int height, uint32_t *out, bool blue);
char *npq_paper_text(npq_app *a, size_t *length);     /* the paper as UTF-8 text with \n line ends; free with npq_free; NULL without paper */
bool npq_paper_save_png(npq_app *a, const char *path, bool blue);
bool npq_paper_save_pbm(npq_app *a, const char *path);
void npq_paper_clear(npq_app *a);
bool npq_paper_file(npq_app *a, const char *path, bool save);   /* the roll's own file: 168 bytes a line */
bool npq_has_paper(const npq_app *a);   /* the calculator has a printer's roll now */
/* One window keeps each calculator model's saved files, as on Windows (file_claim.h): NULL when another window has the claim. */
typedef struct np_claim npq_claim;
npq_claim *npq_claim_keeper(const char *model);
void npq_claim_release(npq_claim *claim);
int npq_printer_mode(npq_app *a, int change);          /* the 82143A's switch: -1 asks; 0 MAN, 1 TRACE, 2 NORM */


/* ---- HP-41 modules (Tools > HP-41 Modules): the four ports ---- */
typedef struct { bool present; char label[96]; char part[24]; } npq_port;
typedef struct { char label[96]; char path[4096]; bool here; bool accepted; char why[200]; } npq_module_choice;
bool npq_module_ports(npq_app *a, npq_port out[4]);
/* The bundled modules (the `modules` folder beside the calculators) listed for port 1..4: those it takes, and with
   accepted = false a printer or HP-IL module in conflict, so installing it can say why. A module already in the port is
   left out when it is HP's. Returns the count. */
size_t npq_module_choices(npq_app *a, const char *calculators_root, int port, const char *recents, const char *pending_file,
                          npq_module_choice *out, size_t capacity);
/* The drop-down is HP's modules, the module in the port, and the recent third-party ones (`recents`: bundled file names, one per
   line, most recent first); `pending_file` is a module just picked in the browser, kept even when the port does not take it. An entry
   that is the module already in the port from a file that is not bundled has the path "*inport". */
size_t npq_module_recents_add(npq_app *a, const char *path, const char *in, char *out, size_t size);   /* path used: it becomes the most recent */
void npq_module_recents_file(const char *file, const char *in, char *out, size_t size);              /* a bundled file picked in the browser */
/* The browser's catalog: every bundled module and the ones known but not available. */
typedef struct { char name[96]; char file[64]; char author[96]; char description[160]; bool hp; bool available; } npq_module_info_row;
size_t npq_module_catalog_count(void);
bool npq_module_catalog_row(size_t i, npq_module_info_row *out);
bool npq_module_catalog_shows(size_t i, int filter, const char *search);   /* filter: 0 all, 1 HP's, 2 third-party */
size_t npq_module_catalog_details(size_t i, char *out, size_t size);
bool npq_module_install(npq_app *a, const char *path, int port, char *why, size_t size);
bool npq_module_remove(npq_app *a, int port, char *why, size_t size);
bool npq_module_move_to(npq_app *a, int from, int to, char *why, size_t size);
enum { NPQ_MODULE_INSTALL, NPQ_MODULE_REMOVE, NPQ_MODULE_MOVE };
/* The question to ask before the change (what it loses); an empty text when there is nothing to ask. False: the refusal. */
bool npq_module_question(npq_app *a, int op, int port, int to, const char *path, char *text, size_t size);


/* ---- the magnetic card reader (HP-65, HP-67, HP-97, and the HP-41's 82104A) ---- */
bool npq_card_insert(npq_app *a, const char *path, bool blank);
bool npq_card_present(npq_app *a);                        /* a card is on the band */
bool npq_card_remove(npq_app *a);
bool npq_card_record(npq_app *a);                         /* Write to Card: needs W/PRGM and a writable card */
bool npq_card_label(npq_app *a, const char *title, const char *keys[5]);
bool npq_card_save(npq_app *a, const char *path);
unsigned npq_programs_read(const npq_app *a);             /* counts the programs that cards brought into memory */
const char *npq_card_field(npq_app *a, unsigned field);   /* 0 title, 2..6 the keys A-E; NULL without a card */
bool npq_is_hp65(npq_app *a);                             /* the HP-65's card formats */


/* ---- the HP-41's memory tools: ROM pages, module report, nut RAM tree, memory editor ---- */
char *npq_module_text(npq_app *a, bool full);           /* ROM pages (false) or the module report (true), UTF-8; free with npq_free */
bool npq_nut_ram_supported(npq_app *a);
char *npq_nut_ram_text(npq_app *a);                      /* "depth<TAB>kind<TAB>address<TAB>bytes<TAB>label" lines; free with npq_free */
bool npq_nut_ram_set(npq_app *a, unsigned address, const char *text, char *why, size_t size);
/* The memory editor. Each returns "" on success or the core's reason. */
const char *npq_mem_read_register(npq_app *a, unsigned index, uint64_t *value);
const char *npq_mem_write_register(npq_app *a, unsigned index, uint64_t value);
const char *npq_mem_max_register(npq_app *a, unsigned *count);
const char *npq_mem_flag_read(npq_app *a, unsigned flag, bool *set);
const char *npq_mem_flag_write(npq_app *a, unsigned flag, bool set);
const char *npq_mem_alpha_read(npq_app *a, char out[25]);
const char *npq_mem_alpha_write(npq_app *a, const char *text);


/* ---- Help > HP Documentation, View > HP-41 Display Font and HP-75 Large Screen ---- */
typedef struct { int menu; int submenu; bool separator; const char *title; const char *url; } npq_doc;
size_t npq_docs(npq_app *a, npq_doc *out, size_t capacity);   /* the entries for the open calculator, in the core's order */
const char *npq_docs_submenu_title(int submenu);
bool npq_hp41_font_applies(npq_app *a);
const char *npq_hp41_font_name(int font);                    /* NULL past the last */
int npq_hp41_font(void);
void npq_hp41_set_font(npq_app *a, int font);
int npq_hp41_font_find(const char *name);
const char *npq_hp75_font_name(int font);                    /* NULL past the last */
int npq_hp75_font(void);
void npq_hp75_set_font(npq_app *a, int font);
int npq_hp75_font_find(const char *name);
size_t npq_hp75_size_count(void);
void npq_hp75_size(size_t index, int *cols, int *rows);
int npq_hp75_size_choice(npq_app *a);                        /* 1 + the index shown; 0 or -1 as the core says */
bool npq_hp75_set_size(npq_app *a, int cols, int rows);
bool npq_hp75_key_hints(npq_app *a);
void npq_hp75_set_key_hints(npq_app *a, bool on);


/* ---- the Card Library (Tools > Card Library): the card collections of the cards folder ---- */
typedef struct npq_card_catalog npq_card_catalog;
/* Every folder of cards_dir with a manifest.xml is a collection; the ones models.json lists (inventory, may be NULL) first.
   notes says what was left out and why ("" when nothing). NULL when there is no folder. */
npq_card_catalog *npq_cards_open(const char *cards_dir, const char *inventory, char *notes, size_t notes_size);
void npq_cards_close(npq_card_catalog *c);
size_t npq_cards_total(const npq_card_catalog *c);
typedef struct { int library, index; char pac[160]; char card[40]; char title[80]; char kind[12]; char search[640]; } npq_card_row;
/* The cards the open calculator can load (or translate), or every card with all_models, in the order every list shows. */
size_t npq_cards_rows(npq_card_catalog *c, npq_app *a, bool all_models, npq_card_row *out, size_t capacity);
typedef struct { bool ready, can_show; char action[24]; char status[400]; } npq_card_state;
/* What the Load button says and does for a card, and the text under the list. For a user's HP-65 card on an HP-41 with
   the card reader this runs the card in a copy of the calculator first, which takes a moment. */
void npq_cards_state(npq_card_catalog *c, npq_app *a, int library, int index, npq_card_state *out);
/* Load: a translation or an HP-41 load asks for confirmation (offer returns the text to confirm), then loads. */
typedef enum { NPQ_CARD_LOAD = 0, NPQ_CARD_TRANSLATE = 1 } npq_card_action;
npq_card_action npq_cards_action(npq_card_catalog *c, npq_app *a, int library, int index);
bool npq_cards_offer(npq_card_catalog *c, npq_app *a, int library, int index, char *text, size_t size);   /* the text to confirm; false: why not */
bool npq_cards_load(npq_card_catalog *c, npq_app *a, int library, int index, char *message, size_t size);  /* after the confirmation */
bool npq_cards_show(npq_card_catalog *c, npq_app *a, int library, int index, char *message, size_t size);


/* ---- the Program Library (Tools > Program Library): the books of programs in programs/library.xml ---- */
typedef struct npq_program_lib npq_program_lib;
npq_program_lib *npq_programs_open(const char *manifest);   /* NULL when the manifest is missing or malformed */
void npq_programs_close(npq_program_lib *p);
/* The entries the open calculator is offered (every entry with every_model) as the core's JSON (np_program_library_json);
   free with npq_free. */
char *npq_programs_json(npq_program_lib *p, npq_app *a, bool every_model);
typedef enum {
  NPQ_PROGRAM_REFUSED = 0,   /* too large for the calculator as it is, or not loadable now: `text` says why; nothing to ask */
  NPQ_PROGRAM_CLEAR,         /* a listing keyed in: ask whether to clear program memory first (Yes/No/Cancel) */
  NPQ_PROGRAM_CONFIRM,       /* ask OK/Cancel with `text` (an HP-41 import, an HP-75 file, an HP-65 card, a conversion for the HP-41) */
  NPQ_PROGRAM_DUPLICATE,     /* an HP-41 program whose global label is already in memory: Yes replaces it, No keeps both (Yes/No/Cancel) */
} npq_program_plan_kind;
typedef struct { npq_program_plan_kind kind; char title[200]; char text[1600]; } npq_program_plan;
void npq_programs_plan(npq_program_lib *p, npq_app *a, int index, npq_program_plan *out);
/* Key the program in; true when it went in. `message` is the core's text (with the read-back when it failed). */
bool npq_programs_load(npq_program_lib *p, npq_app *a, int index, bool clear, char *message, size_t size);
/* As above for an HP-41 program with a label already in memory: `replace` takes the old program out first, else both stay. */
bool npq_programs_load_dup(npq_program_lib *p, npq_app *a, int index, bool replace, char *message, size_t size);


/* ---- HP-41 program cards (Tools > Read Card, Write Card): a card dump (.raw) moves a program in or out of program memory ---- */
typedef enum { NPQ_CARD41_FAILED = 0, NPQ_CARD41_READ = 1, NPQ_CARD41_READ_FOREIGN = 2 } npq_card41_result;
/* Read a program card dump into program memory; message says what happened or why not. */
npq_card41_result npq_card41_read(npq_app *a, const char *path, char *message, size_t size);
size_t npq_card41_programs(npq_app *a);   /* the programs in memory (Write Card writes the only one) */
bool npq_card41_write(npq_app *a, const char *path);


/* ---- the Program Debugger and the Internal Debugger (Tools menu): the core's text reports and commands ---- */
/* The reports, as np_debug_report_text names them. */
enum { NPQ_DB_STATE, NPQ_DB_ROWS, NPQ_DB_CATALOG, NPQ_DB_MARKS, NPQ_DB_BROWSE, NPQ_DB_HISTORY, NPQ_DB_TRANSFERS, NPQ_DB_PROFILE,
       NPQ_DB_MEMORY, NPQ_DB_OPTIONS, NPQ_DB_HISTORY_ADDRESS, NPQ_DB_RETURNS, NPQ_DB_CHIPS, NPQ_DB_REGISTERS, NPQ_DB_FORMATS };
/* The commands: the bit of each in the state's action mask is 1 << the command. */
enum { NPQ_DB_RUN, NPQ_DB_BREAK, NPQ_DB_INTO, NPQ_DB_OVER, NPQ_DB_OUT, NPQ_DB_CURSOR, NPQ_DB_BREAKPOINT, NPQ_DB_MASTER, NPQ_DB_SET_PC,
       NPQ_DB_PROFILE_RECORD,   /* address 1 starts a new profile, 0 stops it */
       NPQ_DB_EVENT };          /* scope: the event bit (see the options report), address 1 stops on it, 0 does not */
bool npq_debug_supported(npq_app *a, bool program);
char *npq_debug_report(npq_app *a, bool program, int report, unsigned scope, int selected, bool has_rows);   /* npq_free; NULL when unavailable */
bool npq_debug_command(npq_app *a, bool program, int command, unsigned scope, int address);
/* Edit one CPU register element (ram false: chip, id as the registers report numbers it) or one RAM word (ram true: id is its address): its label,
   its value in hex, and its width in bits; then write a new hex value. Only while the machine is stopped. */
bool npq_debug_edit_read(npq_app *a, bool ram, int chip, int id, bool all, char *label, size_t label_size, char *hex, size_t hex_size, int *bits);
bool npq_debug_edit_write(npq_app *a, bool ram, int chip, int id, bool all, const char *hex);
bool npq_debug_write_bytes(npq_app *a, int address, const char *hex);   /* the HP-75's RAM: hex bytes at an address */
bool npq_debug_capricorn(npq_app *a);   /* the HP-75 (its debugger has watches and names) */
/* The HP-75's write watches: text is an address, a name or a range ("82CE+2, EDFILE, R52"), or "clear"; message says what is armed, or why not. */
bool npq_debug_watch(npq_app *a, const char *text, char *message, size_t size);
/* ---- the HP-75's HP-IL devices: Tools > HP-75 HP-IL Devices (hp75_hpil.h's type, by the same layout) ---- */
enum { NPQ_HPIL_DISC = 1, NPQ_HPIL_PRINTER = 2, NPQ_HPIL_DOSLINK = 4, NPQ_HPIL_DISC2 = 8 };
#define NPQ_HPIL_PATH 1024
typedef struct {
  unsigned devices;
  char disc[2][NPQ_HPIL_PATH];
  bool read_only[2];
  char dos_in[NPQ_HPIL_PATH];
  char dos_out[NPQ_HPIL_PATH];
} npq_hpil_devices;
void npq_hpil_devices_get(const npq_app *a, npq_hpil_devices *h);
void npq_hpil_devices_set(npq_app *a, const npq_hpil_devices *h);   /* this HP-75 and every one opened after */
void npq_hpil_devices_defaults(const npq_hpil_devices *h);           /* for HP-75s opened from now on (startup) */
unsigned npq_hpil_devices_refused(const npq_app *a);                 /* devices left off because their file is in use */
bool npq_same_file(const char *a, const char *b);
bool npq_hpil_check_image(const char *path, char *about, size_t size);
bool npq_hpil_new_image(const char *path, unsigned medium, char *error, size_t size);
size_t npq_hpil_media(char *names, size_t each, size_t capacity, unsigned *default_index);
void npq_hpil_doslink_clear(npq_app *a);
bool npq_hpil_doslink_error(npq_app *a);

/* --debug-pacs: the lines About adds, naming where the faceplate packs were searched and the manifest of each one found. */
size_t npq_debug_pacs(const char *root, char *out, size_t size);
bool npq_save_ready(const npq_app *a);                  /* no card is on its way */
bool npq_save_free(npq_app *a, unsigned long long now);  /* np_state_save_free */
bool npq_state_save_auto(npq_app *a, const char *path);
void npq_release(npq_app *a);                           /* every key, latch and the paper button */
/* Smooth scaling (Settings): the core's Lanczos resampler, as the Windows front end uses it. 0 = Lanczos, 1 = Halftone, 2 = Nearest neighbor. */
typedef struct npq_scaler npq_scaler;
npq_scaler *npq_scaler_new(void);
void npq_scaler_free(npq_scaler *s);
/* The picture (0xAARRGGBB, width x height, a new revision whenever the pixels change) scaled to out_w x out_h; NULL when it cannot be done. */
const uint32_t *npq_scale(npq_scaler *s, const uint32_t *pixels, int width, int height, uint64_t revision, int out_w, int out_h);

/* The model a skin (.kml) is for ("15c"), read without opening it; false for a file that is no skin. */
bool npq_kml_model(const char *kml, char *model, size_t size);
/* Step multiple: up to count (1..100000) whole instructions; stops at a breakpoint and leaves the machine paused. Returns how many ran. */
unsigned npq_debug_steps(npq_app *a, unsigned count);
/* The breakpoints (Tools > Internal Debugger > Breakpoints > Manage). Text is what the debugger takes: hex, octal (50400o), 2#5100, an HP-41 name or @moduleLabel. */
int npq_bp_count(npq_app *a);
bool npq_bp_get(npq_app *a, int index, char *label, size_t size, bool *enabled);
bool npq_bp_set(npq_app *a, const char *text);
bool npq_bp_clear(npq_app *a, const char *text);          /* false: the text is no address */
bool npq_bp_toggle(npq_app *a, int index);                /* enable or disable */
bool npq_bp_remove(npq_app *a, int index);
bool npq_bp_enabled(npq_app *a);
void npq_bp_enable(npq_app *a, bool on);
/* The instruction trace (Trace > Instruction trace): the NPQ_TRACE_* bits of options, bank 0-3 or -1 for all, an inclusive address range. */
enum { NPQ_TRACE_CPU = 1, NPQ_TRACE_CLOCK = 2, NPQ_TRACE_IR = 4, NPQ_TRACE_OCTAL = 8, NPQ_TRACE_HPIL = 16, NPQ_TRACE_OPCODE = 32, NPQ_TRACE_LABELS = 64 };
bool npq_trace_start(npq_app *a, const char *path, bool append, unsigned options, int bank, unsigned first, unsigned last);
void npq_trace_stop(npq_app *a);
const char *npq_trace_status(npq_app *a);
/* Which simulator the calculator is running: it changes when the calculator or session does. */
unsigned long npq_debug_sim_id(npq_app *a);
bool npq_debug_resolve(npq_app *a, const char *text, unsigned *address);   /* hex, or on the HP-75 a name */


/* ---- the links (Tools > Virtual HP-IL, PIL-Box Serial Connection, Infrared Printer UDP, 82143A Printer UDP and Serial Connection) ---- */
typedef enum { NPQ_LINK_HPIL, NPQ_LINK_PILBOX_SERIAL, NPQ_LINK_INFRARED, NPQ_LINK_THERMAL_UDP, NPQ_LINK_THERMAL_SERIAL } npq_link;
/* Whether the calculator has what the link talks to (the module is loaded). */
bool npq_link_ready(npq_app *a, npq_link kind);
/* The status line of the link, "" when there is no calculator. */
void npq_link_status(npq_app *a, npq_link kind, char *out, size_t size);
/* Connect: HP-IL host a TCP peer with out/in ports; UDP host and port (port in `out`); serial a device and baud (in `out`).
   False with the reason in message. */
bool npq_link_connect(npq_app *a, npq_link kind, const char *host, unsigned out, unsigned in, char *message, size_t size);
void npq_link_disconnect(npq_app *a, npq_link kind);
bool npq_hpil_auto_idy_get(npq_app *a);   /* the HP-41's HP-IL module sends IDY frames by itself */
bool npq_hpil_auto_idy_available(npq_app *a);
void npq_hpil_auto_idy_set(npq_app *a, bool on);


/* ---- the HP-75: Tools > HP-75 Modules and Load Program ---- */
#define NPQ_HP75_PORTS 3
#define NPQ_HP75_POD_PORT 3
unsigned npq_hp75_module_count(void);
const char *npq_hp75_module_name(unsigned i);    /* the bundled module's name for a list */
bool npq_hp75_module_available(npq_app *a, unsigned i);
const char *npq_hp75_module_file(unsigned i);    /* what to plug in for a bundled module */
void npq_hp75_port_label(npq_app *a, int port, char *out, size_t size);   /* "Empty" or the module */
bool npq_hp75_diagnostic(npq_app *a, int port, const char *file);        /* the module in port (file NULL), or file, is the Diagnostic ROM */
bool npq_hp75_port_change(npq_app *a, int port, const char *file, char *why, size_t size);   /* file NULL: empty the port */
bool npq_hp75_ram_module(npq_app *a);
bool npq_hp75_ram_change(npq_app *a, bool in, char *why, size_t size);
int npq_hp75_pod(npq_app *a);                    /* its memory in KB, 0 without a Pod */
bool npq_hp75_pod_available(npq_app *a);
bool npq_hp75_pod_change(npq_app *a, int kb, char *why, size_t size);   /* kb 0: take it away */
/* Load Program: the files of a LIF image or an HP-75 file, then the ones chosen. */
typedef struct npq_hp75_set npq_hp75_set;
npq_hp75_set *npq_hp75_load_read(const char *path, char *why, size_t size);   /* NULL with the reason */
void npq_hp75_load_free(npq_hp75_set *s);
size_t npq_hp75_load_count(const npq_hp75_set *s);
/* One file: name, type, bytes, date, note, whether it can be loaded, whether the HP-75 has a file of that name. */
typedef struct { char name[32]; char type[40]; unsigned bytes; char date[24]; char note[160]; bool loadable, present; } npq_hp75_file;
bool npq_hp75_load_file(npq_app *a, const npq_hp75_set *s, size_t i, npq_hp75_file *out);
const char *npq_hp75_load_source(const npq_hp75_set *s);
int npq_hp75_load_files(npq_app *a, const npq_hp75_set *s, const bool *chosen, char *message, size_t size);   /* how many went in */

/* ---- the card band: the card shown on the face (Windows' win32_cards.h, web and Android do the same) ---- */
typedef struct npq_card_band npq_card_band;
typedef struct {
  int band[4], title[4], label[5][4];       /* x, y, width, height in the face's own pixels */
  int clip_count; double clip[32][2]; bool clip_stock;   /* the holder's contour, in the face's own pixels */
  int insets[4];
  bool has_picture;                         /* the card has a drawing; a click switches it to its text and back */
  bool show_text;
  bool hp65; unsigned clipped;
  char title_text[80], name[32], labels[5][40];
} npq_band_info;
npq_card_band *npq_band_new(void);
void npq_band_free(npq_card_band *b);
/* false: the calculator shows no card, or its face has no room for the band. The catalog may be NULL (no sidecar drawings then). */
bool npq_band_info_get(npq_card_band *b, npq_app *a, npq_card_catalog *c, npq_band_info *out);
unsigned long long npq_band_revision(const npq_app *a);   /* changes when the card on the band does; 0: none */
/* A click at (x, y) in the face's pixels: switches the card between its drawing and its text; true when it did. */
bool npq_band_click(npq_card_band *b, const npq_band_info *info, int x, int y);
/* The face's rectangle on the widget (content) and the band's on it (band): x, y, width, height in device pixels.
   Fills out (width x height premultiplied ARGB32) with the drawing; false when the card is shown as text. */
bool npq_band_picture(npq_card_band *b, npq_app *a, const npq_band_info *info, const int content[4], const int band[4], uint32_t *out);
/* The text version, painted by the caller as opaque ARGB32 into out: cut to the card's outline and the holder's contour. */
bool npq_band_text_finish(npq_card_band *b, npq_app *a, const npq_band_info *info, const int content[4], const int band[4], uint32_t *pixels);
/* The card drawing's own fonts (TeX Gyre Heros Bold, with the card arrows at U+2192 and U+E108): the bytes of a TrueType file. */
const unsigned char *npq_card_font_heros(size_t *size);
uint32_t npq_card_stock_color(void);        /* 0xrrggbb of the card stock */
uint32_t npq_card_gold_color(void);
/* The library's picture of a card (np_card_vector_paint): premultiplied ARGB32 width x height, the corners `background`;
   false: no drawing for this card. */
bool npq_card_preview(npq_card_catalog *c, int library, int index, int width, int height, uint32_t background, uint32_t *out);
/* The text of a card laid out in a box (card_text.c, the same lines as Windows and the web): measure is called for
   the width of a string at a font size. Returns the number of runs written (at most max). */
typedef struct { double advance, ink_left, ink_right, ascent, descent, line_height; } npq_text_metrics;
typedef bool (*npq_text_measure)(void *context, const char *text, int font_px, npq_text_metrics *out);
typedef struct { char text[256]; double x, baseline; bool gold; } npq_text_run;
int npq_card_text_runs(const char *text, double x, double y, double w, double h, int desired_px, npq_text_measure measure, void *context,
                       npq_text_run *runs, int max, int *font_px);

/* ---- Settings that belong to the core (Windows' Settings dialog) ---- */
int npq_dialect_count(void);                                  /* the disassembler's mnemonic styles */
const char *npq_dialect_description(int dialect);
bool npq_dialect_supported(const npq_app *a, int dialect);    /* a may be NULL: any */
void npq_dialect_set(int dialect);
int npq_dialect_get(void);
bool npq_keymap_alphabetic(void);
void npq_set_keymap_scheme(npq_app *a, bool alphabetic);       /* the PC keyboard's map: semantic or alphabetic; a may be NULL */
void npq_set_host_clock(bool on);                              /* the HP-41's and HP-75's clocks follow the computer's */
bool npq_host_clock(void);
void npq_set_paper_blue(npq_app *a, bool blue);                /* the paper on the face (HP-97 and the like) prints in blue */

/* ---- View > Back Label and View > Overlay ---- */
bool npq_back_available(const npq_app *a);
/* The back label of the open calculator drawn to fit width x height (as large as fits, centered by the caller): its size in
   *w, *h, as ARGB words; free with npq_free. portrait picks a Voyager's stacked layout. NULL when there is no label. */
uint32_t *npq_back_render(const npq_app *a, int width, int height, int *w, int *h);
bool npq_back_size(const npq_app *a, bool portrait, int *w, int *h);   /* the label's design size */
bool npq_back_reflowable(const npq_app *a);                            /* the window may take any shape */
bool npq_overlay_open_library(const char *index_path, char *error, size_t size);
bool npq_overlay_available(npq_app *a);                                 /* the model has overlays */
size_t npq_overlay_count(void);
const char *npq_overlay_name(size_t i);
const char *npq_overlay_group(size_t i);                                /* NULL at the top level */
bool npq_overlay_fits(const npq_app *a, size_t i);
size_t npq_overlay_group_count(void);
const char *npq_overlay_group_name(size_t g);
bool npq_overlay_group_fits(const npq_app *a, size_t g);
bool npq_overlay_grouped(const npq_app *a);
size_t npq_overlay_module_entries(npq_app *a, int *out, size_t max);    /* library indexes of the plugged-in modules' overlays */
int npq_overlay_choice(const npq_app *a);                               /* -1 plain faceplate, -2 browsed, else the library index */
bool npq_overlay_choose(npq_app *a, int index, char *error, size_t size);   /* -1: Default */
bool npq_overlay_choose_text(npq_app *a, const char *text, size_t length, char *error, size_t size);

/* ---- the HP printer font on the paper (Settings > Printer paper) ---- */
enum { NPQ_PAPER_COLUMNS = 168, NPQ_PAPER_FEED = 2, NPQ_PAPER_SLOT = 10, NPQ_PAPER_LEAD = 10 };
typedef struct { int column; int code; uint32_t glyph; } npq_paper_cell;   /* glyph: the font's code point; ' ' blank; 0 draw the dots */
bool npq_paper_font_applies(const npq_app *a);     /* the printer has the font as a paper style */
bool npq_paper_font_optional(const npq_app *a);    /* only when chosen (the HP-41's 82143A) */
bool npq_paper_font_draw(const npq_app *a, bool font, bool font41);   /* what to draw for the stored choices */
int npq_paper_cells(const npq_app *a, unsigned line, npq_paper_cell *cells, int max);   /* -1: the line is not text */
const uint8_t *npq_paper_tape(const npq_app *a);   /* the retained dot columns, 168 bytes a line */
/* The face's own paper (HP-97 and the other printers drawn on the faceplate) in the font: fn fills `cover` (168*samples wide,
   10*samples tall a line, 255 = full ink) for `lines` lines from line `first`; NULL goes back to the ROM dots. */
/* The paper drawn on the faceplate itself (HP-97, HP-19C...): its rectangle in the face's design pixels, how many dot rows show (the bottom
   rows of the roll) and the roll's dot row at the top of what shows. False for a model whose paper is not on its face. */
bool npq_face_paper(const npq_app *a, int rect[4], int *visible_rows, double *first_row);
typedef bool (*npq_paper_font_fn)(const npq_app *a, unsigned first, int lines, int samples, uint8_t *cover);
void npq_paper_font_use(npq_app *a, npq_paper_font_fn fn);

/* Counts the layouts the core made for the open calculator (a switch, a variant, a rotation, a zoom, compact): anything cached by the face's
   look keys on it. */
unsigned npq_layout_serial(const npq_app *a);

/* The calculator a name on the command line means, as the Windows front end reads it: a folder of the catalog ("41cx", "15c-adaptive") or a
   model, which opens its default face. A leading "hp" is dropped. false when nothing is called that. */
bool npq_catalog_resolve(const char *name, char *path, size_t size);
/* The models the catalog offers by name (their default faces), separated by spaces, for the help text. */
void npq_catalog_names(char *out, size_t size);

/* Headless flags (--keys, --show, …): run without a window. */
bool npq_headless_requested(int argc, char *const *argv);
void npq_headless_usage(void);
int npq_headless_run(int argc, char *const *argv, const char *default_faces);
bool npq_startup_can_load(npq_app *a);
bool npq_mod_install(npq_app *a, const char *faces, const char *spec, char *why, size_t size);
bool npq_program_file_load(npq_app *a, const char *path, bool *changed, char *message, size_t size);

#ifdef __cplusplus
}
#endif
#endif
