/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Capricorn processor (HP-75C) for Nonpareil+: the simulator side of the
 * HP-75 core ported from J-F Garnier's Emu75 (src/hp75/).
 * Copyright (c) 2026 the Nonpareil+ authors. GPL version 2 or later.
 */
#ifndef PROC_CAPRICORN_H
#define PROC_CAPRICORN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hp75/hp75.h"
#include "ilvideo/ilvideo.h"
#include "hp75/hp75_ildev.h"
#include "hp75/hp75_ilper.h"

struct sim_t;

/* The HP-IL devices' state in the state file: the printer, then the drives
   and DOSLINK (proc_capricorn.c). */
enum { CAPRICORN_DEV_DISC1, CAPRICORN_DEV_PRINTER, CAPRICORN_DEV_DOSLINK, CAPRICORN_DEV_DISC2 };
#define CAPRICORN_DEV_BYTES 1692

/* The HP-75 ROM files, looked for beside the model's NCD, in its roms/
   subfolder, then in NP_HP75_ROMS. */
#define CAPRICORN_SYSROM "SYSROM_D.BIN"
/* The HP-75C's three front ports for plug-in ROMs. */
#define CAPRICORN_PORTS 3
#define CAPRICORN_PORT_PATH 260
/* The Expansion Pod (HP 82718A) takes the right-hand front port: its ROM. */
#define CAPRICORN_POD_PORT 3
#define CAPRICORN_POD_ROM "EXPPOD.BIN"

typedef struct {
  hp75_t m;
  bool rom_ok;
  char rom_error[200];
  bool shift_latch, ctl_latch;  /* SHIFT and CTL clicked on a face */
  bool shift_held, ctl_held;    /* held down (pointer or PC keyboard) */
  /* when the next key was typed, in the host's event time, and at what speed
     (capricorn_key_time); when the last one was. 0: not known */
  double key_time, key_speed, last_key_time;
  double cycle_seconds;         /* real time per simulator cycle */
  bool real_time;                /* the host advances the timer (capricorn_set_real_time) */
  uint32_t slice_left;           /* cycles until the next slice (execute_cycle) */
  uint32_t clock_left;           /* cycles already credited to the timer at 1x */
  bool awake;                    /* the last slice left the HP-75 running */
  uint32_t slice_steps;          /* instructions the slice being spread over
                                    its cycles may still run (execute_cycle) */
  bool stepping;                 /* in execute_instruction */
  /* Host audio follows the ROM's BUZZ writes. This is transient playback
     state, independent of the saved CPU and RTC registers. */
  int speaker_voice;
  bool speaker_prepared, speaker_tone;
  uint64_t speaker_start, speaker_ticks;
  unsigned siren_half_waves;
  uint64_t siren_last_edge;
  char rom_dir[4096];            /* where the ROMs were found */
  /* The front ports' ROM modules (1-3), saved with the state as registers:
     the module file (a name in rom_dir, or a full path), or empty. */
  char port_file[CAPRICORN_PORTS][CAPRICORN_PORT_PATH];
  /* Normal RAM and I/O page, saved before the diagnostic's startup RAM test. */
  bool diagnostic_saved;
  uint8_t diagnostic_memory[HP75_RAM_KB * 1024 + 256];
  uint32_t diagnostic_timer[4]; /* timer and comparator, high and low parts */
  /* The Large Screen: an HP-92198 video interface on the loop, before
     the host's link (Emu71+'s "internal display first"). video_image is
     the device as the state file has it, after the RAM. */
  np_ilvideo video;
  bool video_on, video_restoring;
  uint8_t video_image[4 + NP_ILVIDEO_STATE_MAX];
  /* The HP-IL devices after the video on the loop: the drive HDRIVE1,
     the printer LPRTER1 (Emu75's, hp75_ildev.c; its lines go to the paper),
     DOSLINK and the drive HDRIVE2 (ILPer's, hp75_ilper.c). dev_image is
     their state as the state file has it, after the video's: the printer's
     bytes, then HDRIVE1's, HDRIVE2's and DOSLINK's. */
  hp75_ilper disc[2], doslink;
  hp75_ildev printer;
  uint64_t disc_used[2];  /* 1 + the cycle of the last frame for the drive, 0: none yet */
  bool disc_on[2], printer_on, doslink_on, devices_restoring;
  unsigned devices_restored;  /* bit i: dev_image had device i (CAPRICORN_DEV_*) */
  /* Load Program's drive (capricorn_loader): last on the loop while a load
     runs, never in a state */
  hp75_ilper loader;
  bool loader_on;
  uint8_t dev_image[CAPRICORN_DEV_BYTES];
  char print_line[24];
  int print_column;
  bool print_cr;              /* the last character was CR */
  /* the host's HP-IL loop (native/hpil.c), if one is attached */
  hp75_hpil_send_fn hpil_send;
  void *hpil_ref;
  uint32_t display_countdown;
  uint32_t display_serial;
  unsigned shown_video_serial;   /* last Large Screen change sent to the app */
  /* a cold start whose clock prompt nobody has answered yet: the app may
     answer it from the computer's clock (native/app.c) */
  bool cold_start;
  hp75_display_t shown;
  /* why a write watch stopped the run (src/proc_capricorn.c) */
  char watch_reason[112];
} capricorn_reg_t;

/* The Internal Debugger: the live ARP and DRP, and one listing row (with
   the HP-75's symbols, src/hp75/hp75_symbols.c). */
#include "dis_capricorn.h"
void capricorn_debug_state(struct sim_t *sim, cap_dis_state *st);
bool capricorn_debug_row(struct sim_t *sim, uint16_t addr, cap_dis_state *st, cap_dis_row *row);
/* A word of the R6 return stack: age 0 is the top (the return address of
   the routine running, unless it pushed data on R6 since). */
uint16_t capricorn_return_address(struct sim_t *sim, int age);

/* The machine of a Capricorn simulator, or NULL. */
hp75_t *capricorn_machine(struct sim_t *sim);
capricorn_reg_t *capricorn_reg(struct sim_t *sim);
/* What the LCD shows; false when the ROMs are missing (text then says so). */
bool capricorn_display(struct sim_t *sim, hp75_display_t *d);
/* A face key (keymap.md code) pressed or released. */
void capricorn_key(struct sim_t *sim, int code, bool down);
/* Before a key: when it was typed (seconds of the host's event clock, any
   zero point; 0 when not known), the speed set, and for a repeat of a key
   held down its host source, else 0. The key goes to the ROM no sooner after
   the one before it than it was typed, in the HP-75's own time. */
void capricorn_key_time(struct sim_t *sim, double time, double speed, int repeat);
/* That host key went up: its repeats still waiting are dropped. */
void capricorn_key_up(struct sim_t *sim, int source);
/* A character typed on the PC keyboard: Emu75's key-buffer path. */
void capricorn_type(struct sim_t *sim, int hp75_code);
/* A cold start since the last restored state, face key or call to
   capricorn_cold_start_done: the HP-75 asks for the date and time. */
bool capricorn_cold_start(struct sim_t *sim);
void capricorn_cold_start_done(struct sim_t *sim);
/* the clock prompt answered from the computer again, if it shows untouched
   (a restored state saved at it: Factory Reset's fresh state) */
void capricorn_cold_start_arm(struct sim_t *sim);
/* Set the HP-75's clock back by the seconds it ran ahead of real time. */
void capricorn_clock_back(struct sim_t *sim, double seconds);
/* How far the HP-75's clock is behind a local time, in seconds (negative:
   ahead); NAN without the ROM. */
double capricorn_clock_behind(struct sim_t *sim, int year, int month, int day, int hour, int min, int sec);
/* On: the timer ignores the simulator's cycles, and the host advances it by
   the real time that passed with capricorn_advance_time (a speed other than
   1x). Off: each slice advances it by its cycles' time. */
void capricorn_set_real_time(struct sim_t *sim, bool on);
void capricorn_advance_time(struct sim_t *sim, double seconds);
/* SHIFT/CTL latched or held, for the faces' pressed art. */
bool capricorn_modifier_down(struct sim_t *sim, int code);
/* SHIFT and CTL held down from the PC keyboard: a face key pressed
   meanwhile takes them, as on the HP-75 */
void capricorn_hold(struct sim_t *sim, bool shift, bool ctl);
/* a face key pressed with these SHIFT and CTL lines, whatever is held */
void capricorn_press(struct sim_t *sim, int code, bool shift, bool ctl);

/* Front ports. Modules change only while the HP-75 is off (deep sleep), as
   on the real machine; native/hp75_ports.c turns it off and on around a
   change. file is a name in the ROM folder or a full path. */
bool capricorn_is_off(struct sim_t *sim);
void capricorn_power_on(struct sim_t *sim);
/* The module in port (1..CAPRICORN_PORTS): its file, or "" when empty. */
const char *capricorn_port(struct sim_t *sim, int port);
bool capricorn_port_set(struct sim_t *sim, int port, const char *file,
                        char *why, size_t size);
/* The folder the ROMs came from (the bundled plug-in ROMs are there too). */
const char *capricorn_rom_dir(struct sim_t *sim);
bool capricorn_ensure_roms(struct sim_t *sim, const char *original_ncd);
/* The 8 KB memory module (HP 82700A), and putting it in or taking it out
   while the HP-75 is off (hp75_set_ram_module). */
bool capricorn_ram_module(struct sim_t *sim);
/* The Expansion Pod: its memory in KB (32 or 64), 0 without one. It goes
   on and off, like a module, only while the HP-75 is off; port 3 must be
   empty. A new Pod's memory is blank, and taking it away loses it. */
int capricorn_pod(struct sim_t *sim);
bool capricorn_pod_set(struct sim_t *sim, int kb, char *why, size_t size);
bool capricorn_ram_module_set(struct sim_t *sim, bool in, char *why, size_t size);

/* HP-IL to the outside (native/hpil.c dispatches here for the Capricorn
   CPU chip): attach or detach (send NULL) a loop; a frame coming back. */
struct chip_t;
bool capricorn_is_chip(struct chip_t *chip);
void capricorn_hpil_transport(struct chip_t *chip, hp75_hpil_send_fn send, void *ref);
bool capricorn_hpil_transport_owned(struct chip_t *chip, hp75_hpil_send_fn send, void *ref);
void capricorn_hpil_receive(struct chip_t *chip, uint16_t frame);
bool capricorn_hpil_in_transfer(struct chip_t *chip);
/* The Large Screen: put the video interface on the HP-75's loop with a
   COLS x ROWS screen (once; it stays for the session, as on Emu71+, whose
   display stays on the loop when another face is chosen). NULL until then. */
void capricorn_large_screen(struct sim_t *sim, int cols, int rows);
/* a new grid for the video interface already on the loop; it keeps its cells */
void capricorn_large_screen_resize(struct sim_t *sim, int cols, int rows);
const np_ilvideo *capricorn_video(struct sim_t *sim);
/* The device codes for an ASSIGN IO of the emulated loop, in its order:
   ":TV,:D1,:D2,:PR,:DL" for those on it (doc/native/hp75.md). Empty when none. */
void capricorn_loop_names(struct sim_t *sim, char *out, size_t size);
/* The HP-IL devices on the loop, after the video, in this order:
   - HDRIVE1 (disc_on[0]) and HDRIVE2 (disc_on[1]): ILPer's drive, with the
     image file disc[i] ("" or NULL: no medium), write protected when
     disc_read_only[i];
   - the printer (printer): its lines come to the frontend as the chip's
     printer_line_data_t messages, 24 columns of the 82143A's glyphs;
   - DOSLINK (doslink): ILPer's, reading dos_in and writing dos_out ("" or
     NULL: none).
   The order on the loop is HDRIVE1, HDRIVE2, the printer, DOSLINK. A device
   that stays on keeps its HP-IL address; a new medium or file is ILPer's
   disk or file change. */
typedef struct {
  bool disc_on[2];
  const char *disc[2];
  bool disc_read_only[2];
  bool printer;
  bool doslink;
  const char *dos_in, *dos_out;
} capricorn_hpil_config;
void capricorn_hpil_devices(struct sim_t *sim, const capricorn_hpil_config *c);
/* Load Program (np_hp75_load): a read-only drive holding IMAGE, put last on
   the loop after DOSLINK so that every other device keeps its place and
   address; NULL takes it away. False, and nothing changes, while the loop
   goes out to a host link (Virtual HP-IL, PIL-Box). */
bool capricorn_loader(struct sim_t *sim, const char *image);
/* The devices on the emulated loop, the loader's drive not counted; -1
   while the loop goes out to a host link. */
int capricorn_loop_devices(struct sim_t *sim);
/* DOSLINK's "C" button (CLEAR :DOSLINK): the next read starts the input
   file again, the next write starts the output file over */
void capricorn_doslink_clear(struct sim_t *sim);
#endif
