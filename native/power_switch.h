/* SPDX-License-Identifier: GPL-2.0-or-later */
/* OFF/ON power switches.
 *
 * A KML switch is a power switch when one of its NCD positions sets the CPU's
 * simulator power input (the Woodstock ACT's or the Classic CTC's
 * "power_off" flag). Such a switch changes only by an actual slide, never by a
 * click on one side (native/app.c), so memory is not cleared by accident. */
#ifndef NP_POWER_SWITCH_H
#define NP_POWER_SWITCH_H
#include "core.h"
#include "arch.h"
#include "proc_classic_ext_flags.h"
#include "proc_woodstock_ext_flags.h"

/* The CPU's power flag number, or -1 when the architecture has none. */
static inline int np_power_flag_number(sim_t *sim) {
  switch (calcdef_get_arch(sim_get_calcdef(sim))) {
  case ARCH_CLASSIC: return EXT_FLAG_CTC_POWER_OFF;
  case ARCH_WOODSTOCK: return EXT_FLAG_ACT_POWER_OFF;
  default: return -1;
  }
}

/* True when switch sw is a power switch; *off and *on are its OFF and ON
 * positions. */
static inline bool np_power_switch(sim_t *sim, int sw, int *off, int *on) {
  int number = sim ? np_power_flag_number(sim) : -1;
  if (number < 0 || sw < 0 || sw >= KML_MAX_SWITCH)
    return false;
  calcdef_t *cd = sim_get_calcdef(sim);
  chip_t *cpu = sim_get_next_chip(sim, NULL);
  int o = -1, n = -1;
  for (int p = 0; p < KML_MAX_SWITCH_POSITION; p++)
    for (int i = 0;; i++) {
      chip_t *chip = NULL;
      int flag, value;
      if (!calcdef_get_switch_position_flag(cd, sw, p, i, &chip, &flag, &value))
        break;
      if ((!chip || chip == cpu) && flag == number) {
        if (value) o = p;
        else n = p;
      }
    }
  if (o < 0 || n < 0)
    return false;
  if (off) *off = o;
  if (on) *on = n;
  return true;
}

/* The CPU's power flag as the registers hold it (false when unreadable). */
static inline bool np_power_is_off(sim_t *sim) {
  int number = np_power_flag_number(sim);
  chip_t *cpu = sim_get_next_chip(sim, NULL);
  int reg = number < 0 ? -1 : sim_find_register(sim, cpu, (char *)"ext_flag");
  uint64_t bits = 0;
  if (reg < 0 || !sim_read_register(sim, cpu, reg, 0, &bits))
    return false;
  return (bits >> number) & 1;
}

/* The ON position of power switch sw whose other flags (on the CPU) all equal
 * what the CPU's flag register holds; n when none does, or with one ON
 * position. */
static inline int np_power_on_position(sim_t *sim, int sw, int o, int n) {
  int number = np_power_flag_number(sim);
  calcdef_t *cd = sim_get_calcdef(sim);
  chip_t *cpu = sim_get_next_chip(sim, NULL);
  int reg = sim_find_register(sim, cpu, (char *)"ext_flag");
  uint64_t bits = 0;
  if (reg < 0 || !sim_read_register(sim, cpu, reg, 0, &bits))
    return n;
  for (int p = 0; p < KML_MAX_SWITCH_POSITION; p++) {
    if (p == o)
      continue;
    bool any = false, match = true, on = false;
    for (int i = 0;; i++) {
      chip_t *chip = NULL;
      int flag, value;
      if (!calcdef_get_switch_position_flag(cd, sw, p, i, &chip, &flag, &value))
        break;
      any = true;
      if (chip && chip != cpu)
        continue;
      if (flag == number)
        on = !value;
      else if (((bits >> flag) & 1) != (uint64_t)(value != 0))
        match = false;
    }
    if (any && on && match && p != n)
      return p;
  }
  return n;
}

/* After a state restore: put each power switch where the restored power flag
 * says, so a state saved before a model had a power switch (its switch 0
 * recorded at position 0, which is now OFF) comes back ON as it was. Setting
 * the matching position changes no flag. */
static inline void np_power_switch_sync(sim_t *sim) {
  if (!sim || np_power_flag_number(sim) < 0)
    return;
  bool off = np_power_is_off(sim);
  for (int sw = 0; sw < KML_MAX_SWITCH; sw++) {
    int o, n;
    if (!np_power_switch(sim, sw, &o, &n))
      continue;
    /* A switch with more ON positions than one (the HP-19C's PRGM and RUN)
     * keeps the one it is at when the calculator is on; recorded at OFF (a
     * state from the stock skin, or from before the switch existed) it takes
     * the ON position whose other flags the restored registers hold, so a
     * restored PRGM stays PRGM. */
    uint8_t at = 0;
    sim_get_switch(sim, (uint8_t)sw, &at);
    if (!off && at != o)
      continue;
    sim_set_switch(sim, (uint8_t)sw, (uint8_t)(off ? o : np_power_on_position(sim, sw, o, n)));
  }
}
#endif
