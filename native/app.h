/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_APP_H
#define NP_APP_H
#include "core.h"
#include "dm_display.h"
#include "face.h"
#include "hp75_hpil.h"
#include "hp75_load.h"
#include <limits.h>
#define NP_NO_KEY INT_MIN
#define NP_PAPER_WIDTH 168
#define NP_PAPER_LINES 1024
struct _xmlNode;
typedef struct {
  char pac[32], id[24], file[256], name[32], title[80], labels[5][40];
  unsigned side;       /* 1 or 2, the physical track in the reader */
  unsigned clipped;    /* one bit per track */
  bool labelled;       /* user lettering replaces the printed face */
  bool source_hp65;    /* an HP-65 card shown on an HP-67 or HP-97 */
} np_card_slot;

typedef struct np_app {
  sim_t *sim;
  char *saved_registers;        /* see np_set_saved */
  bool used;   /* np_used, from before the last np_set_changed or np_set_saved */
  struct _xmlNode *listing_notes;
  struct np_trace *trace;
  chip_t *card_chip, *printer_chip, *hpil_chip, *infrared_chip;
  struct np_infrared_udp *infrared_link, *thermal_link;
  struct np_hpil_tcp *hpil_link;
  struct np_hpil_serial *hpil_serial_link;
  struct np_thermal_serial *thermal_serial_link;
  void *card;
  np_card_slot slot;
  /* A library card shown on the band without being read
     (np_card_show); its id is empty when none is shown. */
  np_card_slot shown;
  bool card_busy;
  unsigned card_completed, card_revision;
  unsigned programs_read;   /* programs that cards brought into memory: an open program editor reads again */
  /* HP-75C Large Screen: the grid chosen (0 for the face's) and the key
     hints (np_hp75_set_screen_size, np_hp75_set_key_hints) */
  int hp75_cols, hp75_rows;
  bool hp75_hints;
  int hp75_blink_phase;          /* the cursor blink half last painted (hp75_blink_tick) */
  struct { int source, keys[2]; bool modifier; } hp75_typed[8];  /* PC keys held: their face keys,
                                                     Shift, Ctrl and Caps Lock (hp75_type) */
  unsigned hp75_typed_count;
  int hp75_auto_display;         /* the Large Screen's ASSIGN IO and DISPLAY IS: 0 to do, 1 done;
                                    0 again at each switch to the face, reset and restore */
  char hp75_still_lcd[32];       /* a result the LCD shows, and for how long (hp75_auto_display) */
  double hp75_still;
  /* HP-75C HP-IL devices (np_hp75_set_hpil): which are on the loop, and
     their files */
  np_hp75_hpil hp75_hpil;
  /* the claims on the drives' images and DOSLINK's output (file_claim.h),
     and the devices left off the loop because another process holds them */
  struct np_claim *hp75_disc_claim[2], *hp75_dos_claim;
  unsigned hp75_refused;
  uint8_t *paper;
  unsigned paper_lines, paper_revision;
  np_face_printer printer;
  unsigned paper_pending;  /* unplayed lines at the end of the retained tape */
  double paper_elapsed;    /* wall time in the current carriage cycle */
  bool paper_dirty, paper_blue;
  /* Optional frontend rasterizer for the selected printer font. Supplies
     opaque grayscale (white paper, black ink) at samples pixels per dot. */
  bool (*paper_font_raster)(const struct np_app *, unsigned first, int lines,
                            int samples, uint32_t *pixels);
  kml_t *kml;
  char ncd[4096];
  struct np_firmware_files *firmware_files;
  uint32_t *base, *pixels, *segments, *ann, *segment_masks;
  struct np_segment_coverage *segment_coverage;
  np_face_box dm_matrix;
  np_dm_frame dm_frame;
  struct np_stack_y *stack_y;
  /* X as last set in Stack and Registers on an LED calculator, and the display then: it keeps showing the old X
     until the next key (user_registers.c). */
  struct { bool valid; uint64_t word; char screen[64]; } set_x;
  struct np_dm41 *dm41;          /* the DM Style HP-41's tall screen (dm41.h), else NULL */
  unsigned dm41_views;           /* its chosen views, kept for a face without that screen */
  bool dm41_key;            /* its DISP key is held */
  int dm41_key_source;
  unsigned layout_serial; /* counts the layouts install() made: anything cached by layout keys on it */
  struct np_card_band_cache *band_cache; /* np_card_geometry_make_skin_cached; freed by np_close */
  struct np_face *face;   /* adaptive face (native/face.c), NULL for bitmap skins */
  struct np_face *face_alt; /* the KML's other face (other orientation), or NULL */
  /* The KML's first face (one of face, face_alt): the model's standard
   * orientation. orientation_lock is 0 when the window's shape chooses the
   * face, else 'L' or 'P' (0.16; np_set_orientation_lock). */
  const struct np_face *face_standard;
  char orientation_lock;
  /* View > Magnify Display: the digits draw grown
   * inside the display glass (np_set_magnify, native/face.h). magnify is
   * the choice for the face shown; magnify_by[0] the landscape and [1] the
   * portrait orientation's. */
  bool magnify;
  bool magnify_by[2];
  struct np_overlay *overlay; /* the HP-41 keyboard overlay shown (native/overlay.h), or NULL */
  /* Panamatik: a default face dressed as the calculator its board runs
   * (np_lp_guise_update, native/face.c). */
  char *guise_root;              /* the faceplates folder of a default face, else NULL */
  struct np_face *guise_face[2]; /* the guest's default face, portrait and landscape (NULL: label only) */
  char guise_label[40];
  int guise_shown;               /* the board's calculator the face is dressed as + 1, 0 none */
  int guise_key_model;           /* running board model + 1 used for the keyboard labels */
  int guise_shift;               /* np_face_guise's row_shift and top_letters (the HP-67E) */
  const char *guise_letters;
  char guise_missing[16];        /* the guest's face folder was not there (the web stages it) */
  /* Help > Show Keyboard Mappings, the computer keys printed over the keys'
   * legends (np_set_keymap_labels, native/face.h). Off for a newly opened face. */
  bool keymap_shown;
  bool keymap_offered;             /* a painted face with keys (np_face_open) */
  /* The faceplate as painted at the size shown before the last resize, kept
   * so that going back to that size (a phone rotated back) reuses the paint (native/face.c). */
  struct {
    uint32_t *base;
    const struct np_face *face;
    const struct np_overlay *overlay;
    int width, height;
    bool magnify;
    /* The faceplate of the other orientation being painted ahead in the background
     * (np_paint_ahead); base stays NULL until a resize takes it. */
    struct np_face_job *job;
    bool ahead;                 /* painted ahead, not left by a resize */
  } kept;
  bool overlay_from_module;
  int overlay_choice;         /* 0 the plain faceplate, i + 1 the library's overlay i, -1 one the user browsed to */
  uint32_t *key_press_images[KML_MAX_BUTTON]; /* Adaptive press artwork, by KML button slot. */
  /* What an adaptive key's press artwork is painted from when the key is first held
   * (native/face.c np_face_press_art); NULL for bitmap skins. */
  struct np_face_key_art *key_art;
  uint32_t *switch_images[KML_MAX_SWITCH][KML_MAX_SWITCH_POSITION];
  int switch_width[KML_MAX_SWITCH][KML_MAX_SWITCH_POSITION];
  int switch_height[KML_MAX_SWITCH][KML_MAX_SWITCH_POSITION];
  /* Where a switch image goes, relative to its kswitch offset: 0 for bitmap
   * skins; an adaptive face's switch may repaint an area beyond its hit box
   * (native/face.c "switch ... area"). */
  int switch_dx[KML_MAX_SWITCH], switch_dy[KML_MAX_SWITCH];
  int width, height, sw, sh, aw, ah;
  /* A bitmap skin's declared digit block (x, y, cell w, h): magnify
   * recomputes the kml_t's digit geometry from it (np_bitmap_magnify). */
  int skin_digit[4];
  bool dirty;
  uint64_t hp75_painted;   /* what the HP-75 last painted (hp75_picture in app.c) */
  bool keyboard_only; /* Private ROM reader, excluded from the app's LP clock. */
  uint32_t bitmap_ground;  /* opaque RGB, or zero to retain PNG alpha */
  bool touch_key_gutters;   /* Android touch can reach into gaps between keys. */
  uint64_t rendered_frames;
  segment_bitmap_t display[15];
  int pressed;
  /* since: the press's cycle; at: its rollover_clock; keeps: the HP-75's SHIFT or CTL under a pointer
     that makes it a latch as it lifts (1); 2 once another key was typed with it, which lets it go */
  struct { int source, key; uint64_t since; double at; char keeps; } held_input[128];
  unsigned held_input_count;
  bool save_waits;            /* np_state_save_free: something is held, since save_waits_from */
  uint64_t save_waits_from;
  /* The seconds np_tick has been given (the frontend's real time), the
     time a user's key timing is measured in; when the last key went up, in it. */
  double input_clock, key_released_at;
  /* Sources whose key a later press ended (end_others in app.c), until the user lets go. */
  int ended_input[32];
  unsigned ended_input_count;
  bool stopwatch_waits;   /* the HP-45's stopwatch: a digit waits for its pair (hp45_stopwatch_key) */
  int stopwatch_source, stopwatch_key;
  double stopwatch_since; /* CHS went down, in input_clock */
  int chord_waits;        /* the source whose key a chord's second key waits for, or 0 (chord_waits_for) */
  int chord_source, chord_key;
  double rollover_clock;  /* input_clock with each np_tick counted as 0.05 s at most */
  double input_time;   /* np_input_time: when the press now coming in was made */
  bool debug_key_held;
  int debug_key_source;
  uint64_t key_started, key_released;
  uint32_t paper_button_pointers;
  bool paper_button_key_held;
  int paper_button_key_source;
  uint64_t paper_button_started;
  /* The paper advance clicks the printer chip once per carriage cycle while
     a pointer or host key is held (native/app.c): requested is a click
     whose flag is still up; wait is the wall time left before the next, counted
     from the arrival of the line the last click fed. */
  bool paper_button_requested;
  double paper_button_wait;
  bool has_released;
  double remainder;
  /* At a speed other than 1x the clock chips keep real time
     (np_tick); the fraction of a Phineas cycle not yet given. */
  bool clocks_real_time;
  double clock_remainder;
  uint64_t hpil_wait_start;   /* wall time when the outstanding HP-IL frame was first awaited */
  unsigned hpil_idle_slices;  /* 4-instruction slices since the TCP link was last polled */
  double speed_ratio;
  /* The HP-41's clock chip (a 41CX's, or a Time module's) was
     seen fresh from power-up; np_tick sets it from the computer's clock once
     the ROM has initialized it. */
  bool hp41_clock_pending;
  bool hp41_clock_catch_up;   /* Activated; run through the missed time first */
  /* An OFF/ON power switch being slid (native/power_switch.h): the switch
     (-1 none), the pointer that grabbed it, where the slide last moved it
     (or began) and on which side of the switch's middle the pointer was. */
  struct { int sw, id, from, side; } slide;
} np_app;
np_app *np_open(const char *kml_path);
/* For ROM tools that use keys but do not render. Keep the normal KML and
   simulator setup. PNG bitmap skins omit image loading and display surfaces. */
np_app *np_open_for_keyboard(const char *kml_path);
/* A fresh simulator for a ROM preflight, with the same keyboard and modules. */
np_app *np_open_hp41_preflight(const np_app *live);
void np_close_hp41_preflight(np_app *scratch);
/* Diagnostic from the most recent np_open; callers serialize simulator loads. */
const char *np_open_error(void);
typedef struct {
  char model[64];
  uint64_t decoded_bytes;
  bool adaptive, follows_rotation;
  kml_orientation_t orientation;
  int width, height;
} np_skin_info;
/* Import-only policy: parse KML without opening a simulator or decoding PNGs.
   All image references must be flat filenames. The conservative 64 MiB budget
   counts repeated references, decoder/output buffers and generated buffers.
   On failure info is zeroed and error is NUL-terminated when size > 0.
   Like read_kml_file/np_open, calls must be serialized. */
bool np_skin_preflight(const char *path, np_skin_info *info,
                       char *error, size_t error_size);
void np_close(np_app *a);
bool np_apps_open(void);
/* np_open, using rom when the KML has no <name>.ncd beside it (a skin from
   outside the package; 0.16). */
np_app *np_open_rom(const char *path, const char *rom);
/* A temporary skin for np_select_skin must leave the running LP clock alone. */
np_app *np_open_skin_candidate(const char *path, const char *rom);
bool np_reconfigure(np_app *a, bool (*load)(sim_t *,void *),void *ref);
bool np_write_file_atomic(const char *path,const void *bytes,size_t length);
bool np_hp41_export_lod(np_app *a,const char *path);
bool np_hp41_import_lod(np_app *a,const char *path);
/* Reason for the last rejected LOD import, or "" when none is known. */
const char *np_hp41_lod_error(void);
bool np_state_save(np_app *a, const char *path);
/* The same without letting go of the keys: for a save nobody asked for, when one stays down. Opened again, none is down. */
bool np_state_save_held(np_app *a, const char *path);
/* For a save nobody asked for, on every platform: whether it can be made now. While a key, the paper button or a
   switch is held it waits, but NP_SAVE_HELD_MS at most, counted from the first time it is asked: a key whose release
   was lost would hold it up for ever. Never during a card transaction. now: any clock in milliseconds. */
enum { NP_SAVE_HELD_MS = 10000 };
bool np_state_save_free(np_app *a, uint64_t now);
/* Makes that save. What is held stays held here and is not down in the file. */
bool np_state_save_auto(np_app *a, const char *path);
/* Whether anything was done with the calculator since it was opened: a key, a card, a module, a value, a program or a
   state (sim_changed in proc.h). A new calculator that only runs is unused. */
bool np_used(const np_app *a);
/* Nothing in it that a state file would keep: unused, no overlay chosen and no breakpoint set. */
bool np_blank(const np_app *a);
/* Whether the calculator was changed since it was opened or last saved, by the user (sim_changed in proc.h) or by a
   program that was running then (np_set_saved) or that an HP-41's alarm started since. A new calculator is unchanged. The program that restores a state or
   saves one for the user clears it: the core cannot tell such a save from a copy it makes for itself. */
bool np_changed(const np_app *a);
void np_set_changed(np_app *a, bool changed);
/* The user has it in a file: saved just now, or opened from one. A program that is running goes on changing it without
   another key. The HP-41, the Voyagers and the HP-75C tell that they are running, and stay changed. On the others the
   registers are kept here and compared by np_changed. A calculator that is unused stays so. */
void np_set_saved(np_app *a);
/* Convert a MOD title to the UTF-8 representation used in state files. */
char *np_state_module_title(const char *value);
bool np_state_save_sim(sim_t *sim, const char *path);
/* Replace the active calculator's memory only after its cold state is
   saved. The current firmware, skin and running/paused choice are retained. */
bool np_factory_reset(np_app *a, const char *state_path);
bool np_state_restore(np_app *a, const char *path);
/* The XML document in a state file, also of a compressed one; the caller frees it. NULL when it cannot be read. */
char *np_state_document(const char *path, long *length);
/* Restore a protected copy, looking up moved modules beside the original state. */
bool np_state_restore_copy(np_app *a, const char *copy, const char *original);
/* After a successful state restore or document open: adaptations such as
   re-placed memory modules or omitted conflicting peripherals. Empty when
   no adaptation was needed. */
const char *np_state_notice(void);
void np_state_notice_set(const char *text);  /* for importers (V41 LOD) */
bool np_register_value_valid(sim_t *sim, chip_t *chip, const char *name, uint64_t value);
void np_tick(np_app *a, double seconds);
/* ratio 0 selects Maximum (host-time quantum, no emulated-frequency cap). */
bool np_set_speed(np_app *a, double ratio);
enum { NP_CAP_HP41=1, NP_CAP_CARD=2, NP_CAP_PRINTER=4, NP_CAP_HPIL=8,
       NP_CAP_INFRARED=16, NP_CAP_PRINTER82143=32, NP_CAP_MEMORY=64,
       /* An 82104A Card Reader module is plugged into the HP-41 (its ROM;
          the reader hardware itself is not emulated, see hp41_ports.h). */
       NP_CAP_HP41_CARD_READER=128, NP_CAP_HP41_WAND=256,
       /* The Program Library is offered: the listing models and the HP-41s
          (RAW programs, native/program_library.h). */
       NP_CAP_PROGRAM_LIBRARY=512,
       /* The Program Memory editor or read-only catalog is offered
          (native/program_memory.h). */
       NP_CAP_PROGRAM_MEMORY=1024,
       /* The HP printer font paper style is for this calculator
          (np_paper_font_applies, native/paper_text.h): it has one of the
          built-in printers (the 19C, 91, 92, 95C, 97 and HP-10), where the
          font is the default, or the HP-41's thermal 82143A, where it is an
          option that is off by default. The 82240A/B
          have no on-screen tape and never set it. */
       NP_CAP_PAPER_TEXT=2048,
       /* The font is only an option on this calculator's printer, drawn
          only when chosen there (np_paper_font_optional): the HP-41's
          thermal 82143A. */
       NP_CAP_PAPER_FONT_OPTIONAL=4096,
       /* The Nut RAM Editor applies: the HP-41 series and the Voyagers
          (native/nut_ram.h). */
       NP_CAP_NUT_RAM=16384,
       /* The HP-75C's plug-in ROM modules (native/hp75_ports.h). */
       NP_CAP_HP75=32768,
       /* an HP-75C face with the Large Screen (np_hp75_large_screen) */
       NP_CAP_HP75_LARGE_SCREEN=65536 };
/* Current installed hardware, including module changes. */
/* The model whose ROM is running on the selected face. */
const char *np_active_model(const np_app *a);
unsigned np_capabilities(np_app *a);
bool np_beep_supported(np_app *a);
bool np_render(np_app *a);
/* Whether the next np_render would change the frame (the display, an annunciator, the key
   look, the card or the paper moved since the last one). Nothing is consumed. */
bool np_needs_draw(np_app *a);
void np_set_bitmap_ground(np_app *a, bool dark);

/* Visible display as text (chargen-decoded, radix-aware); NULL when
   no calculator is loaded.  Result is valid until the next call. */
const char *np_display_text(np_app *a);
void np_pointer(np_app *a, int x, int y, bool down);
void np_key(np_app *a, int key, bool down);
/* When the next press was made: the host event's own time stamp in seconds,
   from any zero point but one for keys and pointers; 0 when it has none. Only
   the HP-75C uses it: keys typed apart that a slow host hands over together
   stay apart in the calculator's time. Used up by that press, or by the
   next np_tick when it met no key. */
void np_input_time(np_app *a, double seconds);
void np_key_identity(np_app *a, int source, int key, bool down);
void np_pointer_id(np_app *a, unsigned id, int x, int y, bool down);
/* True when (x, y) in skin coordinates is on a calculator key. */
bool np_point_on_key(np_app *a, int x, int y);
/* True when (x, y) is on the printer's own button (an adaptive face's
   "paperbutton"). */
bool np_paper_button_at(np_app *a, int x, int y);
static inline bool np_paper_button_held(const np_app *a) {
  return a->paper_button_pointers || a->paper_button_key_held;
}
bool np_host_key_mapped(np_app *a, int key);
/* True when a pointer press at skin pixel (x,y) acts on a key or a switch
   (np_point_on_key plus the switches np_pointer toggles). */
bool np_control_at(np_app *a, int x, int y);
bool np_hover_control_at(np_app *a, int x, int y);
/* True whenever a calculator is loaded: frontends pass physical sources
   (np_key_identity, np_pointer_id) and every model tracks keys held together. */
bool np_has_rollover(np_app *a);
/* The HP-75C (Capricorn): it takes typed characters, not mapped keys. */
bool np_is_hp75(const np_app *a);
/* The dots its LCD shows now: a row of 5 (bit 4 at the left) per row and
   character cell, without the cursor. A cell is an apparent 5 x 9 matrix
   (HP75_LCD_ROWS, src/hp75/hp75_lcd_font.h): rows 0-6 the character, 7 the
   descenders, 8 the underline. */
bool np_hp75_lcd_dots(np_app *a, uint8_t dots[32][9]);
/* The cell the cursor is in (-1 when none) and its dots while the cursor
   flashes on. */
int np_hp75_lcd_cursor(np_app *a, uint8_t dots[9]);
/* Which half of the cursor's blink it is now (0: shown), every 257 ms. */
int np_hp75_blink_half(void);
/* For tests that compare frames: hold the blink at a half (0 or 1), or -1 to
   follow the clock again. */
void np_hp75_blink_hold(int half);
/* Answer a cold start's clock prompt from the computer's clock, behind the
   scenes, then EDIT: on by default; off shows the HP-75's
   own prompt. One setting for every HP-75 the app opens. */
/* The face key that types an HP-75 key-buffer code: (1 SHIFT, 2 CTL) << 8
   | matrix code, or 0. */
int np_hp75_face_key(int code);
/* Help > Keyboard: np_keymap_intro and np_keymap_help for the model, or the
   HP-75C's own PC keys (legend TAB host keys, a line each). */
size_t np_keyboard_intro(np_app *a, int scheme, char *text, size_t size);
size_t np_keyboard_help(np_app *a, int scheme, char *text, size_t size);
/* The Large Screen's font, for every window: an NP_HP75_FONT_ value
   (hp75_screen_fonts.h; names: np_hp75_screen_font_name). a, if not NULL,
   is redrawn. */
int np_hp75_screen_font(void);
void np_hp75_set_screen_font(np_app *a, int font);
/* Types a BASIC program into the HP-75 as the file NAME, hidden and at full
   speed (the Program Library's HP-75 listings): EDIT 'NAME' after PURGE 'NAME'
   (a file of that name is replaced), then each of LINES ("10 ! CROUT ...")
   and RTN, stopping at the first the HP-75 refuses (ERROR). Returns the lines
   typed, or -1 with the reason in MESSAGE (also the success text). */
int np_hp75_type_file(np_app *a, const char *name, const char *const *lines, size_t count,
                      char *message, size_t size);
/* Load Program (hp75_load.h): the chosen files of SET (CHOSEN[i], or every
   loadable one when CHOSEN is NULL) into the HP-75's memory, hidden and at
   full speed: its own COPY from a drive put last on the loop for the load,
   with its ASSIGN IO put back after; a BASIC listing typed in. A file of the
   same name is replaced (the frontend asked). Returns the files loaded, or
   -1; MESSAGE says what went in, or why not. The drive's image is written
   in TMPDIR, TEMP, TMP or /tmp. */
int np_hp75_load(np_app *a, const np_hp75_load_set *set, const bool *chosen, char *message, size_t size);
/* Is there a file NAME (in capitals, 1-8 characters) in the HP-75's memory? */
bool np_hp75_has_file(np_app *a, const char *name);
void np_hp75_set_host_clock(bool on);
bool np_hp75_host_clock(void);
/* The calculator was activated (switched to, its state
   restored, the app back in front after a pause): with its "Clock from the
   Computer" on, its clock takes the computer's time (an HP-41's once the
   ROM idles). np_state_restore calls it; a frontend that resumes a paused
   calculator calls it too. False when nothing is set. */
bool np_clocks_activated(np_app *a);
/* The Large Screen: puts the HP-IL video interface on the HP-75's loop when
   the face has one ("terminal COLS ROWS"). */
void np_hp75_screen_sync(np_app *a);
/* The Large Screen's grid: the face's ("terminal COLS ROWS") or one of the
   sizes of Emu71+'s View > Large Screen, columns by rows, the HP-75's own
   line included. Frontends keep the choice and set it after opening. */
typedef struct { int cols, rows; } np_hp75_size;
extern const np_hp75_size np_hp75_screen_sizes[];
extern const unsigned np_hp75_screen_size_count;
bool np_hp75_large_screen(const np_app *a);
void np_hp75_screen_size(const np_app *a, int *cols, int *rows);
/* cols or rows 0: the face's grid, as is the face's own size. Unknown sizes
   are refused. */
bool np_hp75_set_screen_size(np_app *a, int cols, int rows);
/* The grid shown, as 1 + its index in np_hp75_screen_sizes (the face's own
   grid included); 0 for a grid not in the list, -1 without a Large Screen.
   The menus offer the sizes only, NP_HP75_SCREEN_SIZE_DEFAULT (80 x 25, the
   Large Screen faces' own grid) marked as the default. */
int np_hp75_screen_choice(const np_app *a);
#define NP_HP75_SCREEN_SIZE_DEFAULT 1
/* Key hints: two rows of the PC keys (Emu75/DOS's, doc/native/hp75.md) above the
   HP-75's own line on the Large Screen. */
/* The HP-75C's HP-IL devices (doc/native/hp75.md), on its loop after the
   Large Screen's video, in this order: the drive HDRIVE1, the printer
   LPRTER1 (its lines on the paper), DOSLINK, the drive HDRIVE2. The drives
   and DOSLINK are ILPer 2.43's (src/hp75/hp75_ilper.c), the printer
   Emu75's. None until a frontend asks. The type np_hp75_hpil is in
   hp75_hpil.h. */
void np_hp75_set_hpil(np_app *a, const np_hp75_hpil *h);
void np_hp75_get_hpil(const np_app *a, np_hp75_hpil *h);
unsigned np_hp75_hpil_devices(const np_app *a);
/* The drives and DOSLINK write files that a second window must not share:
   each is on the loop only while this process holds the claim on
   its file (file_claim.h); a write protected image is not written, so it is
   not claimed. A conflicting DOSLINK output also keeps DOSLINK off the
   loop. The HP-75 reports the refused NP_HP75_* devices as not found. */
unsigned np_hp75_hpil_refused(const np_app *a);
/* Changes after activity on HDRIVE1 or HDRIVE2 (drive 0 or 1).
   Zero while the drive is busy. Do not read its directory then. */
uint64_t np_hp75_disc_stamp(const np_app *a, unsigned drive);
/* What every HP-75C opened from now on gets (a frontend sets it at startup,
   and again when the user changes the devices). */
void np_hp75_hpil_defaults(const np_hp75_hpil *h);
/* DOSLINK's "C" (CLEAR :DOSLINK): the next read starts the input file
   again, the next write starts the output file over. */
void np_hp75_doslink_clear(np_app *a);
/* True once when DOSLINK could not write its output. Reading this warning
   leaves the error visible to the calculator until Clear or a new file. */
bool np_hp75_doslink_error(np_app *a);
void np_hp75_hpil_apply(np_app *a);  /* np_peripherals_bind's part */
bool np_hp75_key_hints(const np_app *a);
void np_hp75_set_key_hints(np_app *a, bool on);
void np_release(np_app *a);
/* Right click (Emu48 style): toggle a latch that holds the key under (x,y)
   down. The next key released by any other source releases latches first. */
bool np_pointer_latch(np_app *a, int x, int y);
/* Mouse drag-off: a pointer that slides off its key leaves that key latched
   (Win32, and the web for pointerType mouse). */
void np_pointer_move(np_app *a, unsigned id, int x, int y);
/* The OFF/ON power switch at (x,y), or -1. A power
   switch moves only when a pointer that went down on it slides across its
   middle (np_pointer_move, by a quarter of its length at least); a click on
   either side does nothing. Other switches still step on a click. Frontends
   send moves for such a pointer whatever its kind (mouse, pen or touch). */
int np_power_switch_at(np_app *a, int x, int y);
/* Touch long-press (about 500 ms). True if the key stays down after lift.
   On a running HP-41 only ON latches. */
bool np_pointer_hold(np_app *a, unsigned id);
unsigned np_latched_count(np_app *a);
/* No key is down, latched or waiting to be typed. np_state_save releases all of them, so a
   save the user did not ask for waits for this. */
bool np_inputs_idle(const np_app *a);
/* Shared keyboard map scheme (NP_KEYMAP_SEMANTIC / NP_KEYMAP_ALPHABETIC),
   process wide; see native/keymap.h. */
void np_set_keymap_scheme(int scheme);
int np_get_keymap_scheme(void);
/* Calculator key a host key selects on this skin under the current scheme. */
bool np_key_lookup(np_app *a, int key, int *keycode);
/* The host keys (NP_HOST_* or a character) that press calculator key `code`, at most max into
   hosts, the one to show first: found by the input path's own rule. */
unsigned np_key_bindings(const np_app *a, int code, int *hosts, unsigned max);
void np_memory_debug(np_app *a, char *text, size_t size);
void np_debug(np_app *a, char *text, size_t size);
bool np_hp41_import_dump(np_app *a, const char *path);
bool np_hp41_export_dump(np_app *a, const char *path);
typedef struct {
  char name[64];
  size_t bytes;
} np_program_info;
size_t np_hp41_programs(np_app *a, np_program_info *items, size_t capacity);
bool np_hp41_export_program(np_app *a, const char *path, size_t index);
bool np_hp41_import_raw(np_app *a, const char *path);
/* An HP-41's program memory as it is (native/hp41_program.c). */
typedef struct {
  int room;    /* bytes free for programs now: what SIZE, the buffers and the programs leave */
  int most;    /* bytes free with SIZE 000 and no other program: the memory's whole room */
  int size;    /* the registers SIZE allocates to data now */
  int taken;   /* the registers an import of LEN program bytes takes */
} np_hp41_room;
bool np_hp41_room_for(np_app *a, int len, np_hp41_room *out);
bool np_hp41_export_raw(np_app *a, const char *path);
bool np_module_load(np_app *a, const char *path);
bool np_module_load_checked(np_app *a, const char *path, char *why, size_t size);
/* Unplugs the module in port with the power off, keeping Continuous Memory
   except what the module held (hp41_power.h). No port-rule check: see
   np_module_remove_checked. */
bool np_module_remove(np_app *a, int port);
/* Swaps the HP-41 module in port with the neighbouring port (delta -1 = up,
   lower memory; +1 = down), occupied or empty, and rebuilds the configuration
   with cleared calculator memory. Fails, changing nothing, when a module's
   fixed pages do not allow the new port. */
bool np_module_move(np_app *a, int port, int delta);
/* V41 File/New: new HP-41 session with cleared memory, keeping the plug-in
   modules or removing them all. */
bool np_hp41_new(np_app *a, bool remove_modules);
/* As the HP-75's clock from the computer: when an HP-41's clock
   chip starts fresh (a 41CX's cold start, a new session, or a Time module
   plugged in), np_tick sets the time and date from the computer's local clock
   as soon as the ROM has initialized the chip. Only clock A changes: the
   Time module's own settings (12/24 hours, MDY/DMY, correction, alarms) stay
   the ROM's or the user's. A clock the user has set keeps its time across a
   module change and power off and on, but each activation (np_clocks_activated)
   sets the computer's again. On by default; one setting for every HP-41 the
   app opens. */
void np_hp41_set_host_clock(bool on);
bool np_hp41_host_clock(void);
/* Set the clock chip's time from the computer's clock now; false without
   one. Hundredths of a second since 1900-01-01 00:00, local time. */
bool np_hp41_clock_from_host(np_app *a);
void np_peripherals_bind(np_app *a);
/* 82143A physical switch: -1 query, 0 MAN, 1 TRACE, 2 NORM; -1 on failure. */
int np_printer_mode(np_app *a, int change);
void np_paper_clear(np_app *a);
/* On this thread, open adaptive faces as a thumbnail of their design (the longer
 * side 320 pixels), for a host that sets the render size before it draws (np_set_render_size),
 * so the full face is painted once. Off by default. */
void np_set_open_preview(bool on);
/* An adaptive key's press artwork, painted the first time it is asked for
 * (not at every layout); NULL when the key has none (it is drawn darkened). By KML button slot. */
const uint32_t *np_face_press_art(np_app *a, int slot);
struct np_face_key_art;
void np_face_key_art_free(struct np_face_key_art *art);
/* Save (or load) the printed roll to its per-model file (peripherals.c). */
bool np_paper_file(np_app *a, const char *path, bool save);
bool np_paper_save(np_app *a, const char *path);
#ifdef NP_PNG_ENCODER
/* PNG of the whole tape (NP_PNG_ENCODER builds only); *png is malloc'd. */
bool np_paper_png(const np_app *a, bool blue, unsigned char **png, size_t *size);
bool np_paper_save_png(np_app *a, const char *path, bool blue);
#endif
/* Ask before feeding a blank card in RUN. NULL path means new media.
   Returns a static message or NULL, without touching the reader or program. */
const char *np_card_erase_warning(np_app *a, const char *path);
bool np_card_insert(np_app *a, const char *path, bool blank, bool protect);
const char *np_card_slot_field(const np_app *a, unsigned field);
/* The card the band shows: the shown card, else the reader's,
   else NULL. */
const np_card_slot *np_card_band(const np_app *a);
bool np_card_band_hp65(const np_app *a);
bool np_card_writable(const np_app *a);
bool np_card_record(np_app *a);
bool np_card_remove(np_app *a);
bool np_card_label(np_app *a, const char *title, const char *labels[5]);
bool np_card_save(np_app *a, const char *path);
#endif
