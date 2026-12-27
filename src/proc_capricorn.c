/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Capricorn processor (HP-75C) for Nonpareil+: the simulator side of the
 * HP-75 core ported from J-F Garnier's Emu75 (src/hp75/).
 * Copyright (c) 2026 the Nonpareil+ authors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * One simulator cycle is worth one Capricorn instruction: the model's clock
 * sets how many run per second, in slices (execute_cycle). The HP-75's
 * timer follows real time, as in Emu75.
 */

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <stdbool.h>
#include <stdint.h>

#include "util.h"
#include "display.h"
#include "keyboard.h"
#include "chip.h"
#include "calcdef.h"
#include "proc.h"
#include "arch.h"
#include "platform.h"
#include "proc_int.h"

#include "proc_capricorn.h"
#include "dis_capricorn.h"
#include "printer.h"
#include "helios.h"
#include "audio.h"
#include "sound.h"

/* How often (in cycles) the display is compared and sent to the GUI. */
#define DISPLAY_INTERVAL 2048

#define HP75_RTC_MASK UINT64_C(0xffffffffff)

static uint64_t speaker_clock(const hp75_t *m)
{
  return ((uint64_t)m->timer << 8) | (unsigned)m->timer_l;
}

static uint64_t speaker_rom_time(const hp75_t *m)
{
  uint64_t ticks = 0;
  for (int reg = 047; reg >= 043; reg--)
    ticks = (ticks << 8) | m->regCPU.byt[reg];
  return ticks;
}

static void speaker_reset(capricorn_reg_t *r)
{
  stop_sound(r->speaker_voice);
  r->speaker_voice = -1;
  r->speaker_prepared = false;
  r->speaker_tone = false;
  r->siren_half_waves = 0;
}

/* Service Manual 2-121 and 2-131. MELROM_D's BEEPR' at 7DBB converts
   duration to RTC ticks and flips the BUZZ bit in FF80. ALTROM1D has
   its own FF80 loop for appointment sirens. The PC at an I/O access
   points to the last operand byte of the instruction. */
static void speaker_rtc_access(void *ref, uint16_t address, uint8_t value)
{
  capricorn_reg_t *r = ref;
  const hp75_t *m = &r->m;
  unsigned pc = m->regCPU.reg.pc;
  unsigned delay = m->regCPU.byt[020] | (unsigned)m->regCPU.byt[021] << 8;
  bool buzz_edge = (value ^ m->compstat) & 1;
  if (m->regROMslt == 0x4e) {
    if (address == 0xff81 && pc == 0x7e59 && !r->speaker_tone) {
      /* ADMD R42,=FF81 replaces the relative duration with a deadline.
         Keep the requested length even if a short tone crosses a slice. */
      r->speaker_ticks = speaker_rom_time(m);
      r->speaker_start = speaker_clock(m);
      r->speaker_prepared = true;
    } else if (address == 0xff80 && pc == 0x7dd4 &&
               buzz_edge && !r->speaker_tone) {
      if (!r->speaker_prepared) {
        /* A state can resume partway through the delay loop. */
        r->speaker_start = speaker_clock(m);
        r->speaker_ticks = (speaker_rom_time(m) - r->speaker_start) & HP75_RTC_MASK;
        if (r->speaker_ticks > HP75_RTC_MASK / 2)
          r->speaker_ticks = 0;
      }
      /* DCM/JCY takes 11 clocks per extra count. The steady loop also
         takes 171 fixed clocks, with seven U2 bytes read at divide-by-7
         instead of divide-by-6. See the Capricorn instruction timings. */
      double frequency = NP_AUDIO_HP75_CLOCK_HZ /
                         (2 * (171 + 7.0 / 6 + 11 * delay));
      /* A zero duration still drives one half-wave, heard as a click. */
      uint64_t ticks = r->speaker_ticks ? r->speaker_ticks
                                        : (uint64_t)ceil(8192 / frequency);
      r->speaker_voice = np_audio_hp75_tone((float)frequency, ticks);
      r->siren_half_waves = 0;
      r->speaker_prepared = false;
      r->speaker_tone = true;
    } else if (address == 0xff80 && pc == 0x7dec) {
      uint64_t elapsed = (speaker_clock(m) - r->speaker_start) & HP75_RTC_MASK;
      /* At a normal deadline the PCM finishes its own sample count.
         Leave it intact even if the output callback has yet to start. */
      if (r->speaker_tone && (elapsed < r->speaker_ticks ||
                              r->speaker_ticks > NP_AUDIO_HP75_MAX_TICKS))
        stop_sound(r->speaker_voice);
      r->speaker_prepared = false;
      r->speaker_tone = false;
    }
  } else if (m->regROMslt == 0x46 && address == 0xff80 &&
             pc == 0x7289 && buzz_edge) {
    if (!r->siren_half_waves)
      r->speaker_voice = np_audio_hp75_siren(delay);
    r->siren_half_waves = delay;
    r->siren_last_edge = m->instructions;
  }
}

static void speaker_check_siren(capricorn_reg_t *r)
{
  /* No edge after the longest possible ROM half-wave (799 instructions)
     means ATTN interrupted the sweep or it finished its last half-wave. */
  if (r->siren_half_waves &&
      (r->m.light_sleep || r->m.deep_sleep ||
       r->m.instructions - r->siren_last_edge > 800)) {
    if (r->siren_half_waves > 1)
      stop_sound(r->speaker_voice);
    r->siren_half_waves = 0;
  }
}

static capricorn_reg_t *reg_of(sim_t *sim)
{
  if (!sim || sim->arch != ARCH_CAPRICORN || !sim->first_chip)
    return NULL;
  return get_chip_data(sim->first_chip);
}

capricorn_reg_t *capricorn_reg(sim_t *sim) { return reg_of(sim); }

hp75_t *capricorn_machine(sim_t *sim)
{
  capricorn_reg_t *r = reg_of(sim);
  return r ? &r->m : NULL;
}

/* ---------------------------------------------------------------- */
/* registers (saved and restored by the native state code)          */
/* ---------------------------------------------------------------- */

#define FIELD(name, field, bits, count, radix)                                 \
  {{name, bits, count, radix},                                                 \
   offsetof(capricorn_reg_t, field),                                           \
   sizeof(((capricorn_reg_t *)0)->field) / (count),                            \
   NULL,                                                                       \
   NULL,                                                                       \
   0}

static void rebuild_loop(capricorn_reg_t *r);
static void drive_init(capricorn_reg_t *r, int i);
static int video_frame(void *ref, int frame)
{
  return np_ilvideo_frame(ref, (uint16_t)frame);
}

static const reg_detail_t registers[] = {
    FIELD("r", m.regCPU.byt, 8, 72, 16),
    FIELD("arp", m.regARP, 8, 1, 8),
    FIELD("drp", m.regDRP, 8, 1, 8),
    FIELD("e", m.regE, 4, 1, 16),
    FIELD("flags", m.regFlags, 8, 1, 2),
    FIELD("rom_slot", m.regROMslt, 8, 1, 16),
    FIELD("len_dr", m.lenDR, 32, 1, 10),
    FIELD("timer_status", m.timerstat, 32, 1, 16),
    FIELD("comparator_status", m.compstat, 32, 1, 16),
    FIELD("timer", m.timer, 32, 1, 16),
    FIELD("timer_low", m.timer_l, 32, 1, 16),
    FIELD("comparator", m.tcomp, 32, 1, 16),
    FIELD("comparator_low", m.tcomp_l, 32, 1, 16),
    FIELD("interrupts", m.fintr, 32, 1, 10),
    FIELD("lcd", m.regLCD, 8, 34, 16),
    FIELD("key", m.regKey, 32, 1, 16),
    FIELD("hpil", m.hpil_reg, 8, 10, 16),
    FIELD("deep_sleep", m.deep_sleep, 1, 1, 2),
    FIELD("light_sleep", m.light_sleep, 1, 1, 2),
    FIELD("ram_module", m.ram_module, 1, 1, 2),
    FIELD("port_files", port_file, 8, CAPRICORN_PORTS * CAPRICORN_PORT_PATH, 16),
    FIELD("diagnostic_timer", diagnostic_timer, 32, 4, 16),
    FIELD("pod_kb", m.pod_kb, 32, 1, 10),
    FIELD("pod_registers", m.pod_reg, 8, 16, 16),
    FIELD("pod_status", m.pod_sts, 8, 4, 16),
    FIELD("pod_memic", m.pod_memic, 32, 1, 10),
    FIELD("timer_due", m.timer_due, 1, 1, 2),
};

/* RAM as the state code sees it: 0000-5FFF is the HP-75's 8000-DFFF,
   6000-60FF its I/O page FF00-FFFF. */
#define RAM_SIZE (HP75_RAM_KB * 1024)
#define CAP_VIDEO_BASE (RAM_SIZE + 256)
/* then the Large Screen's device and screen: a 4-byte length (0: none) and
   np_ilvideo_save's bytes */
#define CAP_VIDEO_BYTES (4 + NP_ILVIDEO_STATE_MAX)
/* then the HP-IL devices' state: the printer's (hp75_ildev_save), then
   HDRIVE1's, HDRIVE2's and DOSLINK's (hp75_ilper_save); a state without it
   leaves them as they are */
#define CAP_DEV_BASE (CAP_VIDEO_BASE + CAP_VIDEO_BYTES)
#define CAP_DEV_BYTES CAPRICORN_DEV_BYTES
#define CAP_DEV_ILPER(i) (HP75_ILDEV_STATE_BYTES + (i) * HP75_ILPER_STATE_BYTES)
/* The unfinished printer line uses spare bytes after DOSLINK, all zero in 1.0. */
#define CAP_PRINT_LINE CAP_DEV_ILPER(3)
_Static_assert(CAP_PRINT_LINE + 2 + sizeof(((capricorn_reg_t *)0)->print_line) <= CAP_DEV_BYTES,
               "the HP-IL devices' state fits");
/* then the Expansion Pod's electronic disc: a byte that is always there
   (its size in KB / 8), then the memory, of which only the bytes that are
   not 0 are in the file. The first byte clears the disc when a state is
   restored, so the bytes left out are 0 again. */
#define CAP_POD_BASE (CAP_DEV_BASE + CAP_DEV_BYTES)
#define CAP_POD_BYTES (1 + HP75_POD_MAX_KB * 1024)
#define CAP_DIAGNOSTIC_BASE (CAP_POD_BASE + CAP_POD_BYTES)
#define CAP_MAX_RAM (CAP_DIAGNOSTIC_BASE + RAM_SIZE + 256)

/* ---------------------------------------------------------------- */
/* ROMs                                                             */
/* ---------------------------------------------------------------- */

static uint8_t *read_file(const char *path, size_t *len)
{
  FILE *f = fopen(path, "rb");
  if (!f)
    return NULL;
  uint8_t *buf = NULL;
  if (fseek(f, 0, SEEK_END) == 0) {
    long n = ftell(f);
    if (n > 0 && n <= 0x10000 && fseek(f, 0, SEEK_SET) == 0) {
      buf = malloc((size_t)n);
      if (buf && fread(buf, 1, (size_t)n, f) == (size_t)n)
        *len = (size_t)n;
      else {
        free(buf);
        buf = NULL;
      }
    }
  }
  fclose(f);
  return buf;
}

static bool rom_dir_has(const char *dir, char *out, size_t outlen)
{
  char path[4096];
  snprintf(path, sizeof path, "%s/%s", dir, CAPRICORN_SYSROM);
  FILE *f = fopen(path, "rb");
  if (!f)
    return false;
  fclose(f);
  snprintf(out, outlen, "%s", dir);
  return true;
}

/* The folder holding the ROMs: beside the NCD, its roms/ subfolder, or
   NP_HP75_ROMS. */
static bool find_rom_dir(const char *ncd, char *dir, size_t len)
{
  char base[4096] = ".";
  if (ncd) {
    snprintf(base, sizeof base, "%s", ncd);
    char *s = strrchr(base, '/'), *b = strrchr(base, '\\');
    if (b && (!s || b > s))
      s = b;
    if (s)
      *s = 0;
    else
      strcpy(base, ".");
  }
  /* The prepared tree stages them in calculators/75c/roms; a face is a
     sibling folder of it (calculators/75c-adaptive, ...). */
  char sub[4200], model[4200];
  snprintf(sub, sizeof sub, "%s/roms", base);
  snprintf(model, sizeof model, "%s/../75c/roms", base);
  const char *env = getenv("NP_HP75_ROMS");
  return rom_dir_has(base, dir, len) || rom_dir_has(sub, dir, len) ||
         rom_dir_has(model, dir, len) || (env && *env && rom_dir_has(env, dir, len));
}

static void load_roms(const char *ncd, capricorn_reg_t *r)
{
  char dir[4096], path[4200], err[200];
  size_t len = 0;
  if (!find_rom_dir(ncd, dir, sizeof dir)) {
    snprintf(r->rom_error, sizeof r->rom_error,
             "HP-75 ROMs missing (roms/hp75)");
    return;
  }
  snprintf(r->rom_dir, sizeof r->rom_dir, "%s", dir);
  snprintf(path, sizeof path, "%s/%s", dir, CAPRICORN_SYSROM);
  uint8_t *sys = read_file(path, &len);
  if (!sys || !hp75_load_sysrom(&r->m, sys, len, NULL, 0, err, sizeof err)) {
    snprintf(r->rom_error, sizeof r->rom_error, "HP-75 system ROM unreadable");
    free(sys);
    return;
  }
  free(sys);
  /* the internal ROMs Emu75's emu75.ini names at port 0 */
  static const char *const internal[] = {"ALTROM1D.BIN", "MELROM_D.BIN"};
  for (size_t i = 0; i < sizeof internal / sizeof internal[0]; i++) {
    snprintf(path, sizeof path, "%s/%s", dir, internal[i]);
    uint8_t *data = read_file(path, &len);
    if (data)
      hp75_add_module(&r->m, 0, 'O', internal[i], data, len, err, sizeof err);
    free(data);
  }
  hp75_map_modules(&r->m);
  r->rom_error[0] = 0;
  r->rom_ok = true;
}

static void set_clock_now(capricorn_reg_t *r)
{
  time_t now = time(NULL);
  struct tm *t = localtime(&now);
  if (t)
    hp75_set_clock(&r->m, t->tm_year + 1900, t->tm_mon + 1, t->tm_mday,
                   t->tm_hour, t->tm_min, t->tm_sec);
}

static void leave_diagnostic(capricorn_reg_t *r)
{
  if (r->diagnostic_saved) {
    memcpy(r->m.ram, r->diagnostic_memory, RAM_SIZE);
    memcpy(r->m.sysrom + 0x7f00, r->diagnostic_memory + RAM_SIZE, 256);
    r->m.timer = r->diagnostic_timer[0];
    r->m.timer_l = r->diagnostic_timer[1];
    r->m.tcomp = r->diagnostic_timer[2];
    r->m.tcomp_l = r->diagnostic_timer[3];
    hp75_wake(&r->m);
  } else {
    hp75_cold_start(&r->m);
    set_clock_now(r);
    r->cold_start = true;
  }
  r->diagnostic_saved = false;
  r->m.keyq_head = r->m.keyq_tail = 0;
  r->shift_latch = r->ctl_latch = false;
  r->slice_steps = r->slice_left = r->display_countdown = 0;
}

/* ---------------------------------------------------------------- */
/* front ports                                                      */
/* ---------------------------------------------------------------- */

static bool absolute(const char *f)
{
  return f[0] == '/' || f[0] == '\\' || (f[0] && f[1] == ':');
}

static uint8_t *port_image(capricorn_reg_t *r, const char *file, size_t *len)
{
  char path[4400];
  if (absolute(file))
    snprintf(path, sizeof path, "%s", file);
  else
    snprintf(path, sizeof path, "%s/%s", r->rom_dir, file);
  return read_file(path, len);
}

/* The modules again from port_file, in port order (Emu75 gives slots in
   the order of its emu75.ini, internal ROMs first). false names the first
   file that could not be plugged in. */
static bool rebuild_ports(capricorn_reg_t *r, char *why, size_t size)
{
  hp75_t *m = &r->m;
  bool ok = true;
  /* Keep the mapped images until every file has loaded. A file in an
     unchanged port may have moved, so a second read cannot undo a failure. */
  hp75_module_t old[HP75_MAX_MODULES];
  memcpy(old, m->device75, sizeof old);
  for (int i = 0; i < HP75_MAX_MODULES; i++)
    if (old[i].port > 0)
      m->device75[i] = (hp75_module_t){0};
  for (int p = 1; p <= CAPRICORN_PORTS; p++) {
    const char *file = r->port_file[p - 1];
    if (p == CAPRICORN_POD_PORT && m->pod_kb) {
      /* the Expansion Pod is in port 3: its ROM */
      size_t len = 0;
      char err[200] = "";
      uint8_t *data = port_image(r, CAPRICORN_POD_ROM, &len);
      if (!data || !hp75_add_module(m, p, 'O', CAPRICORN_POD_ROM, data, len, err, sizeof err)) {
        if (ok && why)
          snprintf(why, size, "The Expansion Pod's ROM (%s) cannot be read.", CAPRICORN_POD_ROM);
        ok = false;
      }
      free(data);
      continue;
    }
    if (!file[0])
      continue;
    size_t len = 0;
    char err[200] = "";
    uint8_t *data = port_image(r, file, &len);
    const char *base = file;
    for (const char *c = file; *c; c++)
      if (*c == '/' || *c == '\\')
        base = c + 1;
    if (!data || !hp75_add_module(m, p, 'O', base, data, len, err, sizeof err)) {
      if (ok && why)
        snprintf(why, size, "Port %d: %s", p,
                 err[0] ? err : "the module file cannot be read");
      ok = false;
    }
    free(data);
  }
  hp75_module_t *discard = ok ? old : m->device75;
  for (int i = 0; i < HP75_MAX_MODULES; i++)
    if (discard[i].port > 0)
      free(discard[i].data);
  if (ok)
    hp75_map_modules(m);
  else
    memcpy(m->device75, old, sizeof old);
  return ok;
}

bool capricorn_is_off(sim_t *sim)
{
  capricorn_reg_t *r = reg_of(sim);
  return r && r->rom_ok && r->m.deep_sleep;
}

void capricorn_power_on(sim_t *sim)
{
  capricorn_reg_t *r = reg_of(sim);
  if (r && r->rom_ok && r->m.deep_sleep) {
    hp75_wake(&r->m);
    r->slice_left = 0;
    r->display_countdown = 0;
  }
}

const char *capricorn_port(sim_t *sim, int port)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r || port < 1 || port > CAPRICORN_PORTS)
    return "";
  return r->port_file[port - 1];
}

const char *capricorn_rom_dir(sim_t *sim)
{
  capricorn_reg_t *r = reg_of(sim);
  return r ? r->rom_dir : "";
}

bool capricorn_port_set(sim_t *sim, int port, const char *file, char *why,
                        size_t size)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r || !r->rom_ok || port < 1 || port > CAPRICORN_PORTS) {
    snprintf(why, size, "There is no HP-75 port %d.", port);
    return false;
  }
  bool replacing_diagnostic = r->m.fdiag && hp75_is_diagnostic_rom(r->port_file[port - 1]);
  bool inserting_diagnostic = hp75_is_diagnostic_rom(file);
  if (replacing_diagnostic && inserting_diagnostic && !strcmp(r->port_file[port - 1], file))
    return true;
  if (!r->m.deep_sleep && !replacing_diagnostic) {
    snprintf(why, size, "Turn the HP-75 off before changing its modules.");
    return false;
  }
  if (port == CAPRICORN_POD_PORT && r->m.pod_kb) {
    snprintf(why, size, "The Expansion Pod is in port %d. Take the Pod away first.", port);
    return false;
  }
  if (file && strlen(file) >= CAPRICORN_PORT_PATH) {
    snprintf(why, size, "The module's path is too long.");
    return false;
  }
  if (file && *file) {
    /* check the image before anything changes */
    size_t len = 0;
    uint8_t *data = port_image(r, file, &len);
    free(data);
    if (!data) {
      snprintf(why, size, "The module file cannot be read.");
      return false;
    }
    if (inserting_diagnostic && len != 8192) {
      snprintf(why, size, "The HP-75 Diagnostic ROM must be 8 KB.");
      return false;
    }
    if (len == 0 || len > 32 * 1024 || len % 8192) {
      snprintf(why, size,
               "An HP-75 ROM module is 8, 16, 24 or 32 KB; this file is %zu bytes.",
               len);
      return false;
    }
    for (int p = 1; p <= CAPRICORN_PORTS; p++)
      if (p != port && (!strcmp(r->port_file[p - 1], file) ||
                        (inserting_diagnostic && hp75_is_diagnostic_rom(r->port_file[p - 1])))) {
        snprintf(why, size, "That module is already in port %d.", p);
        return false;
      }
  }
  char old[CAPRICORN_PORT_PATH];
  memcpy(old, r->port_file[port - 1], sizeof old);
  snprintf(r->port_file[port - 1], CAPRICORN_PORT_PATH, "%s", file ? file : "");
  if (!rebuild_ports(r, why, size)) {
    memcpy(r->port_file[port - 1], old, sizeof old);
    return false;
  }
  if (replacing_diagnostic) {
    if (inserting_diagnostic) {
      r->m.keyq_head = r->m.keyq_tail = 0;
      r->m.deep_sleep = true;
      r->slice_steps = 0;
    } else {
      /* The diagnostic destroys RAM at power-on and can poll forever. */
      leave_diagnostic(r);
    }
  } else if (inserting_diagnostic && !replacing_diagnostic) {
    memcpy(r->diagnostic_memory, r->m.ram, RAM_SIZE);
    memcpy(r->diagnostic_memory + RAM_SIZE, r->m.sysrom + 0x7f00, 256);
    r->diagnostic_timer[0] = r->m.timer;
    r->diagnostic_timer[1] = r->m.timer_l;
    r->diagnostic_timer[2] = r->m.tcomp;
    r->diagnostic_timer[3] = r->m.tcomp_l;
    r->diagnostic_saved = true;
  }
  return true;
}

int capricorn_pod(sim_t *sim)
{
  capricorn_reg_t *r = reg_of(sim);
  return r ? r->m.pod_kb : 0;
}

bool capricorn_pod_set(sim_t *sim, int kb, char *why, size_t size)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r || !r->rom_ok) {
    snprintf(why, size, "The HP-75 has no ROMs.");
    return false;
  }
  if (kb != 0 && kb != 32 && kb != 64) {
    snprintf(why, size, "The Expansion Pod has 32 or 64 KB of memory.");
    return false;
  }
  if (!r->m.deep_sleep) {
    snprintf(why, size, "Turn the HP-75 off before changing its modules.");
    return false;
  }
  if (kb && r->port_file[CAPRICORN_POD_PORT - 1][0]) {
    snprintf(why, size, "The Expansion Pod goes in port %d: take the module out of port %d first.",
             CAPRICORN_POD_PORT, CAPRICORN_POD_PORT);
    return false;
  }
  if (kb) {
    size_t len = 0;
    uint8_t *data = port_image(r, CAPRICORN_POD_ROM, &len);
    free(data);
    if (!data || len != 16384) {
      snprintf(why, size, "The Expansion Pod's ROM (%s) is not in the ROM folder.", CAPRICORN_POD_ROM);
      return false;
    }
  }
  if (kb == r->m.pod_kb)
    return true;
  int old_kb = r->m.pod_kb;
  r->m.pod_kb = kb;
  if (!rebuild_ports(r, why, size)) {
    r->m.pod_kb = old_kb;
    return false;
  }
  hp75_set_pod(&r->m, kb); /* only clear the Pod after its ROM is in place */
  return true;
}

bool capricorn_ram_module(sim_t *sim)
{
  capricorn_reg_t *r = reg_of(sim);
  return r && r->m.ram_module;
}

bool capricorn_ram_module_set(sim_t *sim, bool in, char *why, size_t size)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r || !r->rom_ok) {
    snprintf(why, size, "The HP-75 has no ROMs.");
    return false;
  }
  if (!r->m.deep_sleep) {
    snprintf(why, size, "Turn the HP-75 off before changing its modules.");
    return false;
  }
  if (in != r->m.ram_module)
    hp75_set_ram_module(&r->m, in);
  return true;
}

/* ---------------------------------------------------------------- */
/* display                                                          */
/* ---------------------------------------------------------------- */

bool capricorn_display(sim_t *sim, hp75_display_t *d)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r) {
    memset(d, 0, sizeof *d);
    memset(d->lcd, ' ', HP75_LCD_CHARS);
    return false;
  }
  if (!r->rom_ok) {
    memset(d, 0, sizeof *d);
    snprintf(d->lcd, sizeof d->lcd, "%-32.32s", r->rom_error);
    d->cursor = -1;
    return false;
  }
  hp75_get_display(&r->m, d);
  if (r->m.deep_sleep) {
    /* the LCD is off */
    memset(d->lcd, ' ', HP75_LCD_CHARS);
    d->cursor = -1;
    d->annunciators = 0;
  }
  return true;
}

static void check_display(sim_t *sim, capricorn_reg_t *r)
{
  hp75_display_t d;
  capricorn_display(sim, &d);
  /* PRINT to the HP-IL video interface can scroll the Large Screen
     without changing the LCD or its cursor. */
  if (memcmp(d.lcd, r->shown.lcd, sizeof d.lcd) || d.cursor != r->shown.cursor ||
      d.cursor_type != r->shown.cursor_type ||
      d.annunciators != r->shown.annunciators ||
      (r->video_on && r->video.screen.serial != r->shown_video_serial)) {
    r->shown = d;
    r->shown_video_serial = r->video.screen.serial;
    /* The app reads both displays directly. The serial in the first
       cell only tells it that something changed. */
    sim->display_digits = 1;
    sim->display_segments[0] = ++r->display_serial;
    sim_send_display_update_to_gui(sim);
  }
}

/* ---------------------------------------------------------------- */
/* keyboard                                                         */
/* ---------------------------------------------------------------- */

void capricorn_key_time(sim_t *sim, double time, double speed, int repeat)
{
  capricorn_reg_t *r = reg_of(sim);
  if (r) {
    r->key_time = time;
    r->key_speed = speed;
    r->m.key_repeat = repeat;
  }
}

void capricorn_key_up(sim_t *sim, int source)
{
  capricorn_reg_t *r = reg_of(sim);
  if (r)
    hp75_key_drop_repeats(&r->m, source);
}

/* The next key's gap from the times the two were typed. After 2 s the ROM has
   long finished with a key; Maximum has no ratio and counts as 1x. */
#define LONGEST_KEY_GAP 2.0
static void take_key_time(capricorn_reg_t *r)
{
  double gap = r->key_time > 0 && r->last_key_time > 0
                   ? r->key_time - r->last_key_time : 0;
  if (!(gap > 0))
    gap = 0;
  if (gap > LONGEST_KEY_GAP)
    gap = LONGEST_KEY_GAP;
  r->m.key_gap = (uint32_t)(gap * (r->key_speed > 0 ? r->key_speed : 1) /
                            r->cycle_seconds);
  r->last_key_time = r->key_time;
  r->key_time = 0;
}

void capricorn_key(sim_t *sim, int code, bool down)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r || !r->rom_ok)
    return;
  r->cold_start = false;   /* the user answers the prompt on the face */
  if (code == HP75_KEY_SHIFT || code == HP75_KEY_SHIFT_R || code == HP75_KEY_CTL)
    r->key_time = 0;   /* no key of the ROM's queue */
  if (code == HP75_KEY_SHIFT || code == HP75_KEY_SHIFT_R) {
    if (down)
      r->shift_latch = !r->shift_latch;
    return;
  }
  if (code == HP75_KEY_CTL) {
    if (down)
      r->ctl_latch = !r->ctl_latch;
    return;
  }
  if (!down || code < 0 || code > 0x7f)
    return;
  take_key_time(r);
  if (r->m.deep_sleep) {   /* not queued: its gap and repeat go with it */
    r->m.key_gap = 0;
    r->m.key_repeat = 0;
    /* ATTN turns the HP-75 on */
    if (code == 0x70) {
      r->m.key_now = sim->cycle_count;
      hp75_wake(&r->m);
      r->display_countdown = 0;
    }
    return;
  }
  hp75_phys_key(&r->m, code, r->shift_latch || r->shift_held,
                r->ctl_latch || r->ctl_held);
  r->slice_left = 0;
  r->shift_latch = r->ctl_latch = false;
}

bool capricorn_cold_start(sim_t *sim)
{
  capricorn_reg_t *r = reg_of(sim);
  return r && r->rom_ok && r->cold_start;
}
void capricorn_cold_start_arm(sim_t *sim)
{
  capricorn_reg_t *r = reg_of(sim);
  if (r && r->rom_ok)
    r->cold_start = true;
}
void capricorn_cold_start_done(sim_t *sim)
{
  capricorn_reg_t *r = reg_of(sim);
  if (r)
    r->cold_start = false;
}
void capricorn_clock_back(sim_t *sim, double seconds)
{
  capricorn_reg_t *r = reg_of(sim);
  if (r && r->rom_ok)
    hp75_clock_back(&r->m, seconds);
}

double capricorn_clock_behind(sim_t *sim, int year, int month, int day, int hour, int min, int sec)
{
  capricorn_reg_t *r = reg_of(sim);
  return r && r->rom_ok ? hp75_clock_behind(&r->m, year, month, day, hour, min, sec) : NAN;
}

void capricorn_set_real_time(sim_t *sim, bool on)
{
  capricorn_reg_t *r = reg_of(sim);
  if (r)
    r->real_time = on;
}
void capricorn_advance_time(sim_t *sim, double seconds)
{
  capricorn_reg_t *r = reg_of(sim);
  if (r && r->rom_ok && seconds > 0)
    hp75_advance_time(&r->m, seconds);
}

void capricorn_type(sim_t *sim, int hp75_code)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r || !r->rom_ok)
    return;
  take_key_time(r);
  sim->changed = true;
  if (r->m.deep_sleep) {   /* not queued: its gap and repeat go with it */
    r->m.key_gap = 0;
    r->m.key_repeat = 0;
    if (hp75_code == 0x80) { /* ATTN */
      r->m.key_now = sim->cycle_count;
      hp75_wake(&r->m);
    }
    return;
  }
  hp75_key(&r->m, hp75_code);
  r->slice_left = 0;
}

void capricorn_hold(sim_t *sim, bool shift, bool ctl)
{
  capricorn_reg_t *r = reg_of(sim);
  if (r) {
    r->shift_held = shift;
    r->ctl_held = ctl;
  }
}

void capricorn_press(sim_t *sim, int code, bool shift, bool ctl)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r || !r->rom_ok || r->m.deep_sleep || code < 0 || code > 0x7f)
    return;
  take_key_time(r);
  sim->changed = true;
  hp75_phys_key(&r->m, code, shift, ctl);
  r->slice_left = 0;
}

bool capricorn_modifier_down(sim_t *sim, int code)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r)
    return false;
  if (code == HP75_KEY_SHIFT || code == HP75_KEY_SHIFT_R)
    return r->shift_latch || r->shift_held;
  if (code == HP75_KEY_CTL)
    return r->ctl_latch || r->ctl_held;
  return false;
}

/* ---------------------------------------------------------------- */
/* processor                                                        */
/* ---------------------------------------------------------------- */

static void reset(sim_t *sim)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r->rom_ok)
    return;
  speaker_reset(r);
  hp75_cold_start(&r->m);
  set_clock_now(r);
  r->display_countdown = 0;
  r->cold_start = true;
}

/* A definition beside a face can use the calculator's separate system
   ROMs. Never substitute another ROM for a file we found but could not load. */
bool capricorn_ensure_roms(sim_t *sim, const char *original_ncd)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r) return false;
  if (!r->rom_ok && !r->rom_dir[0]) {
    load_roms(original_ncd, r);
    reset(sim);
  }
  return r->rom_ok;
}

static void event_fn(sim_t *sim, chip_t *chip UNUSED, event_id_t event,
                     int arg1, int arg2, void *data UNUSED)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r)
    return;
  switch (event) {
  case event_reset:
  case event_clear_memory:
    reset(sim);
    break;
  case event_key:
    capricorn_key(sim, arg1, arg2);
    break;
  case event_restore_starting:
    speaker_reset(r);
    r->m.keyq_head = r->m.keyq_tail = 0;
    r->diagnostic_saved = false;
    break;
  case event_restore_completed:
    r->cold_start = false;
    /* registers and RAM are back: select the ROM page they name */
    if (r->rom_ok) {
      bool had_diagnostic = false;
      for (int p = 0; p < CAPRICORN_PORTS; p++) {
        r->port_file[p][CAPRICORN_PORT_PATH - 1] = 0;
        had_diagnostic |= hp75_is_diagnostic_rom(r->port_file[p]);
      }
      if (r->m.pod_kb != 0 && r->m.pod_kb != 32 && r->m.pod_kb != 64)
        hp75_set_pod(&r->m, 0);
      if (r->m.pod_kb)
        r->port_file[CAPRICORN_POD_PORT - 1][0] = 0;
      r->rom_error[0] = 0;
      if (!rebuild_ports(r, r->rom_error, sizeof r->rom_error))
        break; /* restore_xml rejects the replacement calculator */
      hp75_map_ram(&r->m);
      if (had_diagnostic && !r->m.fdiag)
        leave_diagnostic(r);
      else
        hp75_select_slot(&r->m, r->m.regROMslt);
    }
#ifndef NP_LITE_CORE
    /* the Large Screen, if the state has it */
    if (r->video_restoring) {
      r->video_restoring = false;
      size_t n = 0;
      for (int i = 0; i < 4; i++)
        n |= (size_t)r->video_image[i] << (8 * i);
      if (n && n <= sizeof r->video_image - 4) {
        np_ilvideo loaded = r->video;
        if (!r->video_on)
          np_ilvideo_init(&loaded, 80, 24);
        if (np_ilvideo_load(&loaded, r->video_image + 4, n)) {
          bool was_on = r->video_on;
          r->video = loaded;
          if (!was_on) {
            r->video_on = true;
            rebuild_loop(r);
          }
        }
      }
    }
#else
    r->video_restoring = false;
#endif
    /* the HP-IL devices, if the state has them */
    if (r->devices_restoring) {
      r->devices_restoring = false;
      r->devices_restored = 0;
      if (hp75_ildev_load(&r->printer, r->dev_image)) {
        r->devices_restored |= 1u << CAPRICORN_DEV_PRINTER;
        const uint8_t *line = r->dev_image + CAP_PRINT_LINE;
        unsigned count = line[0];
        /* CR flushes the whole line. Control characters never occupy a cell. */
        bool valid = count <= sizeof r->print_line && line[1] <= 1 && !(count && line[1]);
        for (unsigned i = 0; valid && i < count; i++)
          valid = line[2 + i] >= 32;
        r->print_column = valid ? count : 0;
        r->print_cr = valid && line[1];
        memcpy(r->print_line, line + 2, r->print_column);
      }
      if (hp75_ilper_load(&r->disc[0], r->dev_image + CAP_DEV_ILPER(0)))
        r->devices_restored |= 1u << CAPRICORN_DEV_DISC1;
      if (hp75_ilper_load(&r->disc[1], r->dev_image + CAP_DEV_ILPER(1)))
        r->devices_restored |= 1u << CAPRICORN_DEV_DISC2;
      if (hp75_ilper_load(&r->doslink, r->dev_image + CAP_DEV_ILPER(2)))
        r->devices_restored |= 1u << CAPRICORN_DEV_DOSLINK;
    }
    r->display_countdown = 0;
    break;
  default:
    break;
  }
}

static const chip_detail_t cpu_detail = {
    {"Capricorn CPU", CHIP_CAPRICORN_CPU, false},
    sizeof registers / sizeof registers[0],
    registers,
    event_fn};

static void new_processor(sim_t *sim)
{
  capricorn_reg_t *r = alloc(sizeof *r);
  hp75_init(&r->m);
  r->speaker_voice = -1;
  r->m.rtc_access = speaker_rtc_access;
  r->m.rtc_access_ref = r;
  /* the HP-IL devices know their kind before a state restores them */
  drive_init(r, 0);
  drive_init(r, 1);
  hp75_ildev_init(&r->printer, NULL, NULL);
  hp75_ilper_doslink_init(&r->doslink);
  install_chip(sim, NULL, &cpu_detail, r);
  r->cycle_seconds =
      sim->words_per_usec > 0 ? 1.0e-6 / sim->words_per_usec : 1.0e-5;
  load_roms(sim->ncd_fn, r);
  reset(sim);
}

static void free_processor(sim_t *sim)
{
  capricorn_reg_t *r = reg_of(sim);
  if (r) {
    speaker_reset(r);
    hp75_ilper_clear(&r->doslink);
    hp75_release(&r->m);
    free(r);
  }
  remove_chip(sim->first_chip);
}

/* The core runs in slices of SLICE instructions, as Emu75 runs between its
   looks at the keyboard and the timer: a key or timer interrupt is taken
   between slices only, never inside the ROM's handlers. A slice starts on
   one cycle in SLICE.

   Normally the whole slice runs on its first cycle. While a debugger is
   watching (breakpoints, Run to, stepping, the instruction history or a
   trace), the slice's instructions run one per cycle instead, so that the
   simulator sees every instruction boundary. Both run the same
   instructions in the same order with the same interrupts: a key that
   arrives in the middle of a spread slice starts the next slice only when
   this one has run its course, and the display is only sampled between
   slices. tests/hp75_debug.c checks the two give the same machine. */
#define SLICE 500

static bool debug_watching(sim_t *sim, capricorn_reg_t *r)
{
  return r->stepping || sim->record || sim->instruction_hook || sim->run_to_active ||
         sim->breakpoint_count || r->m.watch_count || r->m.reg_watch;
}

/* A write watch was hit: stop, saying what was written (head), and by what. */
static void watch_stop(sim_t *sim, capricorn_reg_t *r, const char *head, uint16_t by)
{
  hp75_t *m = &r->m;
  if (!sim->breakpoints_enabled)
    return;
  const char *by_name = by == 0xffff ? NULL : hp75_symbol(m, by);
  if (by == 0xffff)
    snprintf(r->watch_reason, sizeof r->watch_reason, "%s, as an interrupt was taken", head);
  else
    snprintf(r->watch_reason, sizeof r->watch_reason, "%s, by the instruction at %04X%s%s", head, by,
             by_name ? " " : "", by_name ? by_name : "");
  sim_debug_stop(sim, r->watch_reason);
}

static void memory_watch(sim_t *sim, capricorn_reg_t *r, uint16_t by)
{
  hp75_t *m = &r->m;
  if (!m->watch_hit)
    return;
  m->watch_hit = false;
  char head[64];
  const char *name = hp75_symbol(m, m->watch_addr);
  snprintf(head, sizeof head, "Wrote %02X to %04X%s%s", m->watch_value, m->watch_addr, name ? " " : "",
           name ? name : "");
  watch_stop(sim, r, head, by);
}

/* One instruction of a spread slice; true if it ran. */
static bool slice_step(sim_t *sim, capricorn_reg_t *r)
{
  hp75_t *m = &r->m;
  /* a store as the slice began: the interrupt's push */
  memory_watch(sim, r, 0xffff);
  addr_t pc = m->regCPU.reg.pc;
  uint8_t op = hp75_peek(m, pc);
  uint8_t before[64];
  if (m->reg_watch)
    memcpy(before, m->regCPU.byt, sizeof before);
  if (sim->record)
    sim_record_fetch(sim, true, 0, pc, op);
  if (sim->instruction_hook)
    sim->instruction_hook(sim, sim->instruction_hook_ref);
  r->slice_steps--;
  if (!hp75_slice_step(m))
    r->slice_steps = 0;
  speaker_check_siren(r);
  memory_watch(sim, r, (uint16_t)pc);
  for (int i = 0; m->reg_watch && i < 64; i++)
    if ((m->reg_watch >> i & 1) && m->regCPU.byt[i] != before[i]) {
      /* registers: a change of value (the CPU writes them all the time) */
      char head[32];
      snprintf(head, sizeof head, "Changed R%o to %02X", i, m->regCPU.byt[i]);
      watch_stop(sim, r, head, (uint16_t)pc);
      break;
    }
  if (sim->record) {
    sim->record->pending.flow = op == 0xCE || op == 0xC6 ? SIM_FLOW_CALL
                                : op == 0x9E           ? SIM_FLOW_RETURN
                                                       : SIM_FLOW_NONE;
    sim_record_retire(sim, m->regCPU.reg.pc);
  }
  r->awake = !m->light_sleep && !m->deep_sleep;
  return true;
}

/* True when an instruction ran on this cycle. */
static bool execute_cycle(sim_t *sim)
{
  capricorn_reg_t *r = reg_of(sim);
  sim->cycle_count++;
  if (r->display_countdown)
    r->display_countdown--;
  else if (!r->slice_steps) {
    r->display_countdown = DISPLAY_INTERVAL;
    check_display(sim, r);
  }
  if (!r->rom_ok)
    return false;
  /* A key or an HP-IL frame can cut slice_left short. The clock still
     gets just one advance per SLICE cycles, including while asleep. */
  if (!r->real_time) {
    if (!r->clock_left) {
      hp75_advance_time(&r->m, SLICE * r->cycle_seconds);
      r->clock_left = SLICE;
    }
    r->clock_left--;
  }
  bool start = !r->slice_left;
  if (!start)
    r->slice_left--;
  if (r->slice_steps)
    return slice_step(sim, r);
  if (!start)
    return false;
  r->slice_left = SLICE - 1;
  for (int i = 0; i < 2; i++)
    if (r->disc[i].used) {
      r->disc[i].used = false;
      r->disc_used[i] = sim->cycle_count + 1;
    }
  for (int i = 0; i < 2; i++)
    if ((r->disc[i].lost || (r->disc_on[i] && r->disc[i].may_have_written)) && !hp75_busy(&r->m))
      hp75_ilper_rest(&r->disc[i]);
  r->m.key_now = sim->cycle_count;
  if (r->m.deep_sleep) {
    r->awake = false;
    if (hp75_key_pending(&r->m) && hp75_keys_while_off(&r->m))
      r->display_countdown = 0;
    return false;
  }
  bool ran = hp75_slice_begin(&r->m, 0);
  if (ran && debug_watching(sim, r)) {
    r->slice_steps = SLICE;
    return slice_step(sim, r);
  }
  if (ran)
    for (int n = SLICE; n-- > 0 && hp75_slice_step(&r->m);)
      ;
  speaker_check_siren(r);
  r->awake = !r->m.light_sleep && !r->m.deep_sleep;
  return ran;
}

/* One instruction as the listing shows it: an ARP or DRP byte runs with
   the instruction that uses it (they are separate instructions to the CPU).
   Idle cycles are run until one does: a sleeping HP-75 runs none, and the
   step ends after two slices with nothing to do. */
static bool execute_instruction(sim_t *sim)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r || !r->rom_ok)
    return false;
  cap_dis_state st;
  cap_dis_row row;
  capricorn_debug_state(sim, &st);
  capricorn_debug_row(sim, r->m.regCPU.reg.pc, &st, &row);
  uint16_t end = (uint16_t)(row.addr + row.length);
  bool ran = false;
  r->stepping = true;
  for (int i = 0; i < 3; i++) {
    bool one = false;
    for (int n = 0; n < 2 * SLICE && !one; n++)
      one = execute_cycle(sim);
    ran |= one;
    uint16_t pc = r->m.regCPU.reg.pc;
    /* on to the rest of the row, unless something else came first */
    if (!one || row.flow == CAP_FLOW_DATA ||
        (uint16_t)(pc - row.addr) >= (uint16_t)(end - row.addr) || pc == row.addr)
      break;
  }
  r->stepping = false;
  return ran;
}

/* The Large Screen */
void capricorn_large_screen(sim_t *sim, int cols, int rows)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r || r->video_on)
    return;
  np_ilvideo_init(&r->video, cols, rows);
  r->video_on = true;
  rebuild_loop(r);
}

void capricorn_large_screen_resize(sim_t *sim, int cols, int rows)
{
  capricorn_reg_t *r = reg_of(sim);
  if (r && r->video_on)
    np_ilvideo_resize(&r->video, cols, rows);
}

const np_ilvideo *capricorn_video(sim_t *sim)
{
  capricorn_reg_t *r = reg_of(sim);
  return r && r->video_on ? &r->video : NULL;
}

void capricorn_loop_names(sim_t *sim, char *out, size_t size)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!size)
    return;
  out[0] = 0;
  if (!r)
    return;
  const struct { bool on; const char *name; } loop[] = {
      {r->video_on, ":TV"}, {r->disc_on[0], ":D1"}, {r->disc_on[1], ":D2"},
      {r->printer_on, ":PR"}, {r->doslink_on, ":DL"}};
  size_t n = 0;
  for (size_t i = 0; i < sizeof loop / sizeof loop[0]; i++)
    if (loop[i].on && n + 5 < size)
      n += (size_t)snprintf(out + n, size - n, "%s%s", n ? "," : "", loop[i].name);
}

/* The printer's characters: a line of 24 cells (the 82143A's, as the
   paper shows them), sent at CR or LF, or when it is full. */
static void print_flush(capricorn_reg_t *r, sim_t *sim)
{
  printer_line_data_t *line = calloc(1, sizeof *line + 24 * 7);
  if (!line)
    return;
  line->col_count = 24 * 7;
  for (int i = 0; i < r->print_column; i++) {
    unsigned char c = (unsigned char)r->print_line[i];
    memcpy(&line->columns[i * 7 + 1], helios_chargen[c < 128 ? c : '?'], 5);
  }
  r->print_column = 0;
  sim_send_chip_msg_to_gui(sim, sim->first_chip, line);
}
static void print_char(void *ref, int ch)
{
  sim_t *sim = ref;
  capricorn_reg_t *r = reg_of(sim);
  if (!r)
    return;
  if (ch == 13 || ch == 10) {
    /* CR LF ends a line; a lone LF after CR prints nothing more */
    if (ch == 13 || r->print_column > 0 || !r->print_cr)
      print_flush(r, sim);
    r->print_cr = ch == 13;
    return;
  }
  r->print_cr = false;
  if (ch == 12) { /* form feed: a blank line */
    if (r->print_column) print_flush(r, sim);
    print_flush(r, sim);
    return;
  }
  if (ch < 32)
    return;
  if (r->print_column == 24)
    print_flush(r, sim);
  r->print_line[r->print_column++] = (char)ch;
}

/* ILPer's drive as HDRIVE1 or HDRIVE2: a 16 MB disc (125 tracks, 8 sides,
   64 sectors a track, Emu75's HDRIVE1) until a LIF image says otherwise */
static void drive_init(capricorn_reg_t *r, int i)
{
  hp75_ilper_drive_init(&r->disc[i], i ? "HDRIVE2" : "HDRIVE1", 125, 8, 64);
}
static int ilper_frame(void *ref, int frame)
{
  return hp75_ilper_frame(ref, frame);
}

static void rebuild_loop(capricorn_reg_t *r)
{
  hp75_hpil_clear_devices(&r->m);
  if (r->video_on)
    hp75_hpil_add_device(&r->m, true, video_frame, &r->video);
  /* the drives together: HDRIVE1, HDRIVE2, then
     the printer and DOSLINK */
  for (int i = 0; i < 2; i++)
    if (r->disc_on[i])
      hp75_hpil_add_device(&r->m, true, ilper_frame, &r->disc[i]);
  if (r->printer_on)
    hp75_hpil_add_device(&r->m, true, hp75_ildev_frame, &r->printer);
  if (r->doslink_on)
    hp75_hpil_add_device(&r->m, true, ilper_frame, &r->doslink);
  if (r->loader_on)
    hp75_hpil_add_device(&r->m, true, ilper_frame, &r->loader);
}

bool capricorn_loader(sim_t *sim, const char *image)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r || (image && r->hpil_send))
    return false;
  if (image) {
    hp75_ilper_drive_init(&r->loader, "LOADER", 125, 8, 64);
    hp75_ilper_set_hdisc(&r->loader, image, true, false);
  } else
    hp75_ilper_clear(&r->loader);
  r->loader_on = image != NULL;
  rebuild_loop(r);
  return true;
}

int capricorn_loop_devices(sim_t *sim)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r || r->hpil_send)
    return -1;
  return r->video_on + r->disc_on[0] + r->disc_on[1] + r->printer_on + r->doslink_on;
}

/* A device that joins the loop starts as one just plugged in, unless a
   restored state brought its HP-IL state (its address above all). */
static bool device_joins(capricorn_reg_t *r, bool was_on, int index)
{
  bool kept = was_on || (r->devices_restored & (1u << index));
  r->devices_restored &= ~(1u << index);
  return !kept;
}

static bool same_path(const char *a, const char *b)
{
  return !strcmp(a ? a : "", b ? b : "");
}

/* Seconds of the calculator's own time: no command leaves a drive alone for so long. */
#define DISC_PAUSE 2.0
static const int disc_index[2] = {CAPRICORN_DEV_DISC1, CAPRICORN_DEV_DISC2};

static bool disc_in_use(const sim_t *sim, const capricorn_reg_t *r, int i)
{
  return r->disc[i].used || (r->disc_used[i] &&
         (double)(sim->cycle_count + 1 - r->disc_used[i]) * r->cycle_seconds < DISC_PAUSE);
}

void capricorn_hpil_devices(sim_t *sim, const capricorn_hpil_config *c)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r)
    return;
  const bool busy = r->rom_ok && hp75_busy(&r->m);
  for (int i = 0; i < 2; i++) {
    hp75_ilper *d = &r->disc[i];
    const bool restored = (r->devices_restored & (1u << disc_index[i])) != 0;
    if (c->disc_on[i] && device_joins(r, r->disc_on[i], disc_index[i]))
      drive_init(r, i);
    /* A program may wait for the user to change the disc, with KEY$ or WAIT: only a drive in use just now is in the
       middle of a command. */
    if (c->disc_on[i] && restored) {
      const bool interrupted = busy && !d->saved_idle;
      r->disc_used[i] = interrupted ? sim->cycle_count + 1 : 0;
      hp75_ilper_medium_back(d, c->disc[i], c->disc_read_only[i], interrupted);
    } else if (c->disc_on[i])
      hp75_ilper_update_hdisc(d, c->disc[i], c->disc_read_only[i], busy && (d->lost || disc_in_use(sim, r, i)));
    r->disc_on[i] = c->disc_on[i];
  }
  if (c->printer && device_joins(r, r->printer_on, CAPRICORN_DEV_PRINTER))
    hp75_ildev_init(&r->printer, print_char, sim);
  r->printer.print = print_char;
  r->printer.print_ref = sim;
  r->printer_on = c->printer;
  if (c->doslink && device_joins(r, r->doslink_on, CAPRICORN_DEV_DOSLINK) && !r->doslink.resume_output) {
    hp75_ilper_clear(&r->doslink);
    hp75_ilper_doslink_init(&r->doslink);
  }
  if (!same_path(r->doslink.in_path, c->dos_in))
    hp75_ilper_set_in_file(&r->doslink, c->dos_in);
  if (!same_path(r->doslink.out_path, c->dos_out))
    hp75_ilper_set_out_file(&r->doslink, c->dos_out);
  if (!c->doslink)
    hp75_ilper_doslink_pause(&r->doslink);
  r->doslink_on = c->doslink;
  rebuild_loop(r);
}

void capricorn_doslink_clear(sim_t *sim)
{
  capricorn_reg_t *r = reg_of(sim);
  if (r)
    hp75_ilper_clear(&r->doslink);
}

/* HP-IL to the outside: the host's TCP or PIL-Box loop sits between the
   HP-75's in-process devices (Emu75's hpil_first and hpil_last lists). */
bool capricorn_is_chip(chip_t *chip)
{
  return chip && get_chip_detail(chip) == &cpu_detail;
}

static bool hpil_out(void *ref, uint16_t frame)
{
  capricorn_reg_t *r = ref;
  r->slice_left = 0; /* the core stops and waits for the frame */
  return r->hpil_send && r->hpil_send(r->hpil_ref, frame);
}

void capricorn_hpil_transport(chip_t *chip, hp75_hpil_send_fn send, void *ref)
{
  if (!capricorn_is_chip(chip))
    return;
  capricorn_reg_t *r = get_chip_data(chip);
  r->hpil_send = send;
  r->hpil_ref = ref;
  hp75_hpil_set_external(&r->m, send ? hpil_out : NULL, r);
}

bool capricorn_hpil_transport_owned(chip_t *chip, hp75_hpil_send_fn send, void *ref)
{
  if (!capricorn_is_chip(chip))
    return false;
  capricorn_reg_t *r = get_chip_data(chip);
  return r->hpil_send == send && r->hpil_ref == ref;
}

void capricorn_hpil_receive(chip_t *chip, uint16_t frame)
{
  if (capricorn_is_chip(chip))
    hp75_hpil_external_return(&((capricorn_reg_t *)get_chip_data(chip))->m, frame);
}

bool capricorn_hpil_in_transfer(chip_t *chip)
{
  if (!capricorn_is_chip(chip))
    return false;
  capricorn_reg_t *r = get_chip_data(chip);
  return r->hpil_send && r->m.hpil_waiting;
}

static bool parse_line(char *buf UNUSED, bank_mask_t *bank_mask UNUSED,
                       addr_t *addr UNUSED, rom_word_t *opcode UNUSED)
{
  return false;
}

static bool set_bank_group(sim_t *sim UNUSED, int g UNUSED, addr_t a UNUSED)
{
  return false;
}
static bank_t get_max_rom_bank(sim_t *sim UNUSED) { return 1; }
static int get_rom_page_size(sim_t *sim UNUSED) { return 0x2000; }
static int get_max_rom_addr(sim_t *sim UNUSED) { return 0x10000; }
static bool create_page(sim_t *sim UNUSED, bank_t b UNUSED, uint8_t p UNUSED,
                        bool ram UNUSED, plugin_module_t *m UNUSED)
{
  return false;
}
static bool destroy_page(sim_t *sim UNUSED, bank_t b UNUSED, uint8_t p UNUSED)
{
  return false;
}
static bool get_page_info(sim_t *sim UNUSED, bank_t b UNUSED,
                          uint8_t p UNUSED, plugin_module_t **module,
                          bool *ram, bool *write_enable)
{
  if (module)
    *module = NULL;
  if (ram)
    *ram = false;
  if (write_enable)
    *write_enable = false;
  return false;
}
static bool read_rom(sim_t *sim, bank_t bank UNUSED, addr_t addr,
                     rom_word_t *val)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r || !r->rom_ok || addr > 0xffff)
    return false;
  *val = hp75_peek(&r->m, (uint16_t)addr);
  return true;
}
static bool write_rom(sim_t *sim UNUSED, bank_t b UNUSED, addr_t a UNUSED,
                      rom_word_t *v UNUSED)
{
  return false;
}
static bool set_rom_write_enable(sim_t *sim UNUSED, bank_t b UNUSED,
                                 addr_t a UNUSED, bool w UNUSED)
{
  return false;
}

static int get_max_ram_addr(sim_t *sim UNUSED) { return CAP_MAX_RAM; }
static bool create_ram(sim_t *sim UNUSED, addr_t a UNUSED, addr_t s UNUSED)
{
  return true;
}
static bool ram_installed(sim_t *sim UNUSED, addr_t addr)
{
  /* the Pod's memory is the state file's only */
  return addr < CAP_POD_BASE;
}
static void video_snapshot(capricorn_reg_t *r)
{
  size_t n = r->video_on ? np_ilvideo_save(&r->video, r->video_image + 4,
                                           sizeof r->video_image - 4)
                         : 0;
  for (int i = 0; i < 4; i++)
    r->video_image[i] = (uint8_t)(n >> (8 * i));
  memset(r->video_image + 4 + n, 0, sizeof r->video_image - 4 - n);
}

static bool read_ram(sim_t *sim, addr_t addr, uint64_t *val)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r || addr >= CAP_MAX_RAM)
    return false;
  if (addr >= CAP_DIAGNOSTIC_BASE) {
    if (!r->diagnostic_saved)
      return false;
    *val = r->diagnostic_memory[addr - CAP_DIAGNOSTIC_BASE];
    return true;
  }
  if (addr >= CAP_POD_BASE) {
    if (addr == CAP_POD_BASE) {
      *val = (uint64_t)(r->m.pod_kb / 8);
      return true;
    }
    size_t at = addr - CAP_POD_BASE - 1;
    if (at >= (size_t)r->m.pod_kb * 1024 || !r->m.pod_mem[at])
      return false;
    *val = r->m.pod_mem[at];
    return true;
  }
  if (addr >= CAP_DEV_BASE) {
    if (addr == CAP_DEV_BASE) {
      memset(r->dev_image, 0, sizeof r->dev_image);
      hp75_ildev_save(&r->printer, r->dev_image);
      /* A restored drive that has not joined the loop still belongs to the saved
         transfer. Carry its original medium sum and idle flag through another save. */
      for (int i = 0; i < 2; i++) {
        bool pending = (r->devices_restored & (1u << disc_index[i])) != 0;
        hp75_ilper_save(&r->disc[i], r->dev_image + CAP_DEV_ILPER(i), !disc_in_use(sim, r, i), pending);
      }
      hp75_ilper_save(&r->doslink, r->dev_image + CAP_DEV_ILPER(2), false, false);
      uint8_t *line = r->dev_image + CAP_PRINT_LINE;
      line[0] = (uint8_t)r->print_column;
      line[1] = r->print_cr;
      memcpy(line + 2, r->print_line, r->print_column);
    }
    *val = r->dev_image[addr - CAP_DEV_BASE];
    return true;
  }
  if (addr >= CAP_VIDEO_BASE) {
    /* the state code reads the RAM in order: the image is taken at its
       first byte */
    if (addr == CAP_VIDEO_BASE)
      video_snapshot(r);
    *val = r->video_image[addr - CAP_VIDEO_BASE];
    return true;
  }
  *val = addr < RAM_SIZE ? r->m.ram[addr]
                         : r->m.sysrom[0x7f00 + (addr - RAM_SIZE)];
  return true;
}
static bool write_ram(sim_t *sim, addr_t addr, uint64_t *val)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r || addr >= CAP_MAX_RAM)
    return false;
  if (addr >= CAP_DIAGNOSTIC_BASE) {
    r->diagnostic_memory[addr - CAP_DIAGNOSTIC_BASE] = (uint8_t)*val;
    if (addr == CAP_MAX_RAM - 1)
      r->diagnostic_saved = true;
    return true;
  }
  if (addr >= CAP_POD_BASE) {
    /* the registers (pod_kb) come before the memory in a state file */
    if (addr == CAP_POD_BASE) {
      memset(r->m.pod_mem, 0, sizeof r->m.pod_mem);
      return *val * 8 == (uint64_t)r->m.pod_kb;
    }
    size_t at = addr - CAP_POD_BASE - 1;
    if (at >= (size_t)r->m.pod_kb * 1024 || *val > 0xff)
      return false;
    r->m.pod_mem[at] = (uint8_t)*val;
    return true;
  }
  if (addr >= CAP_DEV_BASE) {
    if (addr == CAP_DEV_BASE)
      r->devices_restoring = true;
    r->dev_image[addr - CAP_DEV_BASE] = (uint8_t)*val;
    return true;
  }
  if (addr >= CAP_VIDEO_BASE) {
    if (addr == CAP_VIDEO_BASE)
      r->video_restoring = true;
    r->video_image[addr - CAP_VIDEO_BASE] = (uint8_t)*val;
    return true;
  }
  if (addr < RAM_SIZE)
    r->m.ram[addr] = (uint8_t)*val;
  else
    r->m.sysrom[0x7f00 + (addr - RAM_SIZE)] = (uint8_t)*val;
  return true;
}

/* ---------------------------------------------------------------- */
/* the Internal Debugger                                            */
/* ---------------------------------------------------------------- */

static uint8_t debug_peek(void *ref, uint16_t addr)
{
  return hp75_peek(&((capricorn_reg_t *)ref)->m, addr);
}

static const char *debug_symbol(void *ref, uint16_t addr)
{
  return hp75_symbol(&((capricorn_reg_t *)ref)->m, addr);
}

void capricorn_debug_state(sim_t *sim, cap_dis_state *st)
{
  capricorn_reg_t *r = reg_of(sim);
  *st = (cap_dis_state){-1, -1, 0};
  if (r) {
    st->arp = r->m.regARP & 63;
    st->drp = r->m.regDRP & 63;
  }
}

bool capricorn_debug_row(sim_t *sim, uint16_t addr, cap_dis_state *st, cap_dis_row *row)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r || !r->rom_ok)
    return false;
  cap_disassemble(debug_peek, debug_symbol, r, addr, st, row);
  return true;
}

uint16_t capricorn_return_address(sim_t *sim, int age)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r || !r->rom_ok)
    return 0;
  uint16_t at = (uint16_t)(r->m.regCPU.reg.sp - 2 - 2 * age);
  return hp75_peek(&r->m, at) | hp75_peek(&r->m, (uint16_t)(at + 1)) << 8;
}

#ifdef NP_NATIVE
static void debug_set_pc(sim_t *sim, addr_t pc)
{
  capricorn_reg_t *r = reg_of(sim);
  if (r) {
    r->m.regCPU.reg.pc = (uint16_t)pc;
    r->slice_steps = 0;  /* a new start: the next instruction begins a slice */
  }
}

static bool debug_pc(sim_t *sim, addr_t *pc)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r || !r->rom_ok)
    return false;
  *pc = r->m.regCPU.reg.pc;
  return true;
}

static bool debug_stack_depth(sim_t *sim, uint32_t *depth)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r || !r->rom_ok)
    return false;
  *depth = r->m.regCPU.reg.sp;
  return true;
}

/* Where the instruction at the PC goes, when only running state says: an
   indexed JSB (AR plus its address) or RTN (the R6 stack's top). */
static bool debug_target(sim_t *sim, rom_word_t op UNUSED, addr_t *target)
{
  capricorn_reg_t *r = reg_of(sim);
  if (!r || !r->rom_ok)
    return false;
  cap_dis_state st;
  cap_dis_row row;
  capricorn_debug_state(sim, &st);
  capricorn_debug_row(sim, r->m.regCPU.reg.pc, &st, &row);
  uint8_t last = row.bytes[row.length > 3 ? row.length - 3 : 0];
  if (row.flow == CAP_FLOW_RETURN) {
    uint16_t sp = r->m.regCPU.reg.sp;
    *target = hp75_peek(&r->m, (uint16_t)(sp - 2)) | hp75_peek(&r->m, (uint16_t)(sp - 1)) << 8;
    return true;
  }
  if (row.flow == CAP_FLOW_CALL && !row.has_target && last == 0xc6) {
    int ar = st.arp == 1 ? r->m.regCPU.byt[0] & 63 : st.arp;
    uint16_t base = r->m.regCPU.byt[ar] | r->m.regCPU.byt[(ar + 1) & 63] << 8;
    *target = (uint16_t)(base + (row.bytes[row.length - 2] | row.bytes[row.length - 1] << 8));
    return true;
  }
  return false;
}
static bool debug_boundary(sim_t *sim UNUSED) { return true; }
#endif

/* The simulator's generic disassembler entry: the pointers are the live
   ones at the PC, unknown elsewhere. */
static bool disassemble(sim_t *sim, uint32_t flags UNUSED,
                        bank_t *bank UNUSED, addr_t *addr,
                        inst_state_t *inst_state UNUSED,
                        bool *carry_known_clear UNUSED,
                        addr_t *delayed_select_mask UNUSED,
                        addr_t *delayed_select_addr UNUSED,
                        flow_type_t *flow_type,
                        bank_t *target_bank, addr_t *target_addr,
                        char *buf, int len)
{
  capricorn_reg_t *r = reg_of(sim);
  if (buf && len > 0)
    buf[0] = 0;
  if (!r || !r->rom_ok || *addr > 0xffff)
    return false;
  cap_dis_state st = {-1, -1, 0};
  if (*addr == r->m.regCPU.reg.pc)
    capricorn_debug_state(sim, &st);
  cap_dis_row row;
  capricorn_debug_row(sim, (uint16_t)*addr, &st, &row);
  if (buf && len > 0)
    snprintf(buf, (size_t)len, "%s", row.text);
  static const flow_type_t flows[] = {
      [CAP_FLOW_NONE] = flow_no_branch,         [CAP_FLOW_JUMP] = flow_uncond_branch,
      [CAP_FLOW_BRANCH] = flow_cond_branch,     [CAP_FLOW_CALL] = flow_subroutine_call,
      [CAP_FLOW_RETURN] = flow_subroutine_return, [CAP_FLOW_DATA] = flow_no_branch};
  if (flow_type)
    *flow_type = row.has_target || row.flow == CAP_FLOW_RETURN ? flows[row.flow] : flow_no_branch;
  if (target_addr)
    *target_addr = row.target;
  if (target_bank)
    *target_bank = 0;
  *addr = (addr_t)((*addr + row.length) & 0xffff);
  return true;
}

static void print_state(sim_t *sim)
{
  capricorn_reg_t *r = reg_of(sim);
  if (r)
    printf("PC=%04X SP=%04X ARP=%02o DRP=%02o E=%X flags=%02X\n",
           r->m.regCPU.reg.pc, r->m.regCPU.reg.sp, r->m.regARP, r->m.regDRP,
           r->m.regE, r->m.regFlags);
}

processor_dispatch_t capricorn_processor = {
#ifdef NP_NATIVE
    .debug_boundary = debug_boundary,
    .debug_set_pc = debug_set_pc,
    .debug_target = debug_target,
    .debug_pc = debug_pc,
    .debug_stack_depth = debug_stack_depth,
#endif
    .new_processor = new_processor,
    .free_processor = free_processor,
    .parse_object_line = parse_line,
    .parse_listing_line = parse_line,
    .execute_cycle = execute_cycle,
    .execute_instruction = execute_instruction,
    .set_bank_group = set_bank_group,
    .get_max_rom_bank = get_max_rom_bank,
    .get_rom_page_size = get_rom_page_size,
    .get_max_rom_addr = get_max_rom_addr,
    .create_page = create_page,
    .destroy_page = destroy_page,
    .get_page_info = get_page_info,
    .read_rom = read_rom,
    .write_rom = write_rom,
    .set_rom_write_enable = set_rom_write_enable,
    .get_max_ram_addr = get_max_ram_addr,
    .create_ram = create_ram,
    .ram_installed = ram_installed,
    .read_ram = read_ram,
    .write_ram = write_ram,
    .disassemble = disassemble,
    .print_state = print_state};
