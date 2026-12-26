/* SPDX-License-Identifier: GPL-2.0-or-later
 * HP-41 module changes with the power off (see hp41_power.h).
 */
#include "hp41_power.h"
#include "hp41_ports.h"
#include "memory_edit.h"
#include "arch.h"
#include "platform.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_nut.h"
#include "mod1_file.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static unsigned cycles_per_second(sim_t *sim) {
  calcdef_t *d = sim_get_calcdef(sim);
  return (unsigned)(calcdef_get_clock_frequency(d) / get_arch_info(calcdef_get_arch(d))->word_length);
}
static nut_reg_t *nut(sim_t *sim) {
  chip_t *c = sim_get_next_chip(sim, NULL);
  return c && sim_get_chip_info(sim, c)->type == CHIP_NUT_CPU ? get_chip_data(c) : NULL;
}
static bool is_off(nut_reg_t *n) { return !n->awake && !n->display_enable; }
bool np_hp41_is_off(sim_t *sim) {
  nut_reg_t *n = nut(sim);
  return n && is_off(n);
}
/* Presses ON (user keycode 1, hardware 0x18) until the ROM has turned the
   calculator off, or on and idle with its display lit. The simulator runs
   for this alone, with breakpoints held off. */
static bool power(sim_t *sim, bool on) {
  nut_reg_t *n = nut(sim);
  unsigned second = cycles_per_second(sim);
  if (!n || !second) return false;
  bool running = sim_running(sim), breaks = sim_breakpoints_enabled(sim), pause = sim_get_io_pause_flag(sim);
  sim_breakpoints_enable(sim, false);
  sim_set_io_pause_flag(sim, false);
  sim_start(sim);
  for (int press = 0; press < 3; press++) {
    if (on ? n->display_enable : is_off(n)) break;
    sim_key(sim, 1, true);
    sim_advance(sim, second / 20);
    sim_key(sim, 1, false);
    for (int i = 0; i < 60 && (on ? n->awake || !n->display_enable : !is_off(n)); i++)
      sim_advance(sim, second / 20);
  }
  if (on) sim_advance(sim, second / 4);  /* let the wake-up routine settle */
  if (!running) sim_stop(sim);
  sim_breakpoints_enable(sim, breaks);
  sim_set_io_pause_flag(sim, pause);
  return on ? n->display_enable : is_off(n);
}

/* A module of old that stays: the same file in the same port of next. */
static plugin_module_t *kept(sim_t *next, plugin_module_t *m) {
  int port = plugin_module_get_port(m);
  for (plugin_module_t *n = sim_get_next_module(next, NULL); n; n = sim_get_next_module(next, n))
    if (plugin_module_get_port(n) == port && !strcmp(plugin_module_get_path(n), plugin_module_get_path(m)))
      return n;
  return NULL;
}
/* The chip of next that corresponds to chip c of old (same module, type and
   position among that module's chips of that type), or NULL. */
static chip_t *counterpart(sim_t *old, chip_t *c, sim_t *next) {
  plugin_module_t *om = chip_get_module(c), *nm = NULL;
  if (om && !(nm = kept(next, om))) return NULL;
  chip_type_t type = sim_get_chip_info(old, c)->type;
  unsigned rank = 0;
  for (chip_t *x = sim_get_next_chip(old, NULL); x && x != c; x = sim_get_next_chip(old, x))
    rank += chip_get_module(x) == om && sim_get_chip_info(old, x)->type == type;
  for (chip_t *y = sim_get_next_chip(next, NULL); y; y = sim_get_next_chip(next, y))
    if (chip_get_module(y) == nm && sim_get_chip_info(next, y)->type == type && !rank--) return y;
  return NULL;
}
static void copy_registers(sim_t *old, chip_t *c, sim_t *next, chip_t *d) {
  int count = sim_get_reg_count(old, c);
  if (count != sim_get_reg_count(next, d)) return;
  for (int r = 0; r < count; r++) {
    const reg_info_t *info = sim_get_register_info(old, c, r);
    for (int i = 0; info && i < info->array_element_count; i++) {
      uint64_t value;
      if (sim_read_register(old, c, r, i, &value)) sim_write_register(next, d, r, i, &value);
    }
  }
}
/* RAM blocks owned by old's modules, and those of the modules that stay. */
static unsigned owned_blocks(sim_t *sim) {
  unsigned mask = 0;
  for (plugin_module_t *m = sim_get_next_module(sim, NULL); m; m = sim_get_next_module(sim, m))
    mask |= plugin_module_get_ram_blocks(m);
  return mask;
}
static unsigned kept_blocks(sim_t *old, sim_t *next) {
  unsigned mask = 0;
  for (plugin_module_t *m = sim_get_next_module(old, NULL); m; m = sim_get_next_module(old, m)) {
    plugin_module_t *n = kept(next, m);
    if (n) mask |= plugin_module_get_ram_blocks(m) & plugin_module_get_ram_blocks(n);
  }
  return mask;
}
static int block_of(unsigned address) {
  for (int b = 0; b < SIM_HP41_RAM_BLOCKS; b++)
    if (address >= sim_hp41_ram_block_base[b] && address < sim_hp41_ram_block_base[b] + sim_hp41_ram_block_size[b])
      return b;
  return -1;
}

/* Whether unplugging these blocks takes main memory below the partition. */
static unsigned lowest_main(unsigned blocks) {
  for (int b = 0; b < 4; b++) if (blocks >> b & 1) return sim_hp41_ram_block_base[b];
  return 0x200;
}
static bool partition_unplugged(unsigned curtain, unsigned unplugged) {
  return curtain > lowest_main(unplugged);
}

typedef struct {
  np_app *a;
  const char *const *path;
  const int *port;
  unsigned count;
} rebuild;
static bool rebuild_load(sim_t *next, void *ref) {
  rebuild *r = ref;
  sim_t *old = r->a->sim;
  unsigned mainframe = sim_hp41_ram_present(next);
  for (unsigned i = 0; i < r->count; i++)
    if (!sim_install_module(next, (char *)r->path[i], r->port[i], false)) return false;
  sim_reset(next);
  nut_reg_t *on = nut(old), *nn = nut(next);
  if (!on || !nn) return false;
  /* Turn the calculator off, as HP's instructions require. The ROM saves
     its state and sleeps; nothing below runs an instruction until ON. */
  power(old, false);  /* best effort: a calculator that will not turn off is unplugged as it is */
  /* Extended memory created without a module (V41 and DM41 imports) stays. */
  unsigned loose = sim_hp41_ram_present(old) & ~owned_blocks(old) & ~mainframe;
  for (int b = 0; b < SIM_HP41_RAM_BLOCKS; b++)
    if (loose >> b & 1 && !(sim_hp41_ram_present(next) >> b & 1))
      sim_create_ram(next, sim_hp41_ram_block_base[b], sim_hp41_ram_block_size[b]);
  unsigned keep = mainframe | kept_blocks(old, next) | (loose & ~owned_blocks(next));
  /* A memory module unplugged with the partition (R00's address, status
     register c bits 12-21) or program memory in it clears Continuous Memory
     (00041-90328 p. 23), also when it is plugged back elsewhere: main memory
     and the status registers are not carried, and the ROM shows MEMORY LOST. */
  uint64_t c = 0;
  sim_read_ram(old, 0x00d, &c);
  bool cleared = partition_unplugged((unsigned)(c >> 12) & 0x3ff, owned_blocks(old) & ~kept_blocks(old, next));
  for (unsigned address = 0; address < (unsigned)sim_get_max_ram_addr(old); address++) {
    uint64_t value, unused;
    int b = block_of(address);
    if (cleared && (address < 0x010 || (address >= 0x0c0 && address < 0x200))) continue;
    if ((b < 0 || keep >> b & 1) && sim_read_ram(old, address, &value) && sim_read_ram(next, address, &unused))
      sim_write_ram(next, address, &value);
  }
  for (chip_t *c = sim_get_next_chip(old, NULL); c; c = sim_get_next_chip(old, c)) {
    chip_t *d = counterpart(old, c, next);
    if (d) copy_registers(old, c, next, d);
  }
  /* Off, as the ROM leaves it: deep sleep at the power-on address. */
  nn->display_enable = false;
  nn->awake = false;
  nn->pc = 0;
  /* Writable pages (HEPAX, RAMBOX) of the modules that stay. */
  for (plugin_module_t *m = sim_get_next_module(old, NULL); m; m = sim_get_next_module(old, m)) {
    plugin_module_t *n = kept(next, m);
    if (!n) continue;
    if (plugin_module_get_hardware(m) == HARDWARE_WWRAMBOX)
      plugin_module_set_rambox_bank(n, plugin_module_get_rambox_bank(m));
    for (unsigned origin = 0; origin < 255; origin++) {
      unsigned bank, page; bool ram, enable;
      if (!sim_module_page_info(old, m, origin, &bank, &page, &ram, &enable) || !ram) continue;
      for (unsigned offset = 0; offset < 4096; offset++) {
        rom_word_t word;
        if (sim_module_page_read(old, m, origin, offset, &word)) sim_module_page_write(next, n, origin, offset, &word);
      }
      sim_module_page_write_enable(next, n, origin, enable);
    }
  }
  /* Turn it on: the ROM checks memory and polls the modules. The change has
     been made either way; what the display shows is the ROM's. */
  power(next, true);
  return true;
}
bool np_hp41_rebuild_powered_off(np_app *a, const char *const *path, const int *port, unsigned count) {
  if (!a || !a->sim || calcdef_get_platform(sim_get_calcdef(a->sim)) != PLATFORM_COCONUT || !nut(a->sim))
    return false;
  rebuild r = {a, path, port, count};
  return np_reconfigure(a, rebuild_load, &r);
}

/* ---- Confirmation text ------------------------------------------------- */

static void add(char *text, size_t size, const char *fmt, ...) {
  size_t used = strlen(text);
  if (used + 1 >= size) return;
  if (used) text[used++] = ' ', text[used] = 0;
  va_list args;
  va_start(args, fmt);
  vsnprintf(text + used, size - used, fmt, args);
  va_end(args);
}
static const char *part_of(const np_port_module *m) { return m->part[0] ? m->part : "module"; }
bool np_module_change_preview(np_app *a, np_module_op op, int port, int to, const char *path,
                              char *text, size_t size) {
  if (!text || !size) return false;
  text[0] = 0;
  if (!a || !a->sim || !a->kml || calcdef_get_platform(sim_get_calcdef(a->sim)) != PLATFORM_COCONUT) {
    snprintf(text, size, "Modules plug into an HP-41.");
    return false;
  }
  if (port < 1 || port > 4) { snprintf(text, size, "Choose a port from 1 to 4."); return false; }
  np_port_module before[4], after[4], candidate;
  np_ports_current(a, before);
  memcpy(after, before, sizeof after);
  np_hp41_model model = np_hp41_model_of(a->kml->model);
  bool leaving[4] = {false};  /* modules unplugged by the change, by their port now */
  if (op == NP_MODULE_INSTALL) {
    if (!np_port_module_read(path, &candidate)) { snprintf(text, size, "This file is not an HP-41 module (MOD1 or MOD2)."); return false; }
    if (!np_port_accepts(model, before, port, &candidate, text, size)) return false;
    leaving[port - 1] = before[port - 1].present;
    after[port - 1] = candidate;
  } else if (op == NP_MODULE_REMOVE) {
    if (!before[port - 1].present) { snprintf(text, size, "Port %d is empty.", port); return false; }
    after[port - 1] = (np_port_module){0};
    if (!np_ports_valid(model, after, text, size)) return false;
    leaving[port - 1] = true;
  } else {
    if (to < 1 || to > 4 || to == port || !before[port - 1].present) {
      snprintf(text, size, "Choose an occupied port and a different port to move it to.");
      return false;
    }
    after[to - 1] = before[port - 1]; after[port - 1] = before[to - 1];
    if (!np_ports_valid(model, after, text, size)) return false;
    leaving[port - 1] = true; leaving[to - 1] = before[to - 1].present;
  }
  text[0] = 0;
  /* RAM of unplugged modules comes back blank. */
  unsigned lost = 0;
  int lost_port[SIM_HP41_RAM_BLOCKS] = {0};
  for (int i = 0; i < 4; i++)
    if (leaving[i]) {
      unsigned blocks = plugin_module_get_ram_blocks(plugin_module_get_by_port(a->sim, i + 1));
      for (int b = 0; b < SIM_HP41_RAM_BLOCKS; b++) if (blocks >> b & 1) lost_port[b] = i + 1;
      lost |= blocks;
    }
  /* Main memory (HP-41C): R00's address, the partition, is in status
     register c bits 12-21 (.END. in bits 0-11; V41 R9O HP41File.cpp). */
  if (lost & 0x0f) {
    unsigned low = lowest_main(lost), old_top = 0x0ff, new_top = 0x0ff, after_blocks = 0;
    uint64_t c = 0, v;
    sim_read_ram(a->sim, 0x00d, &c);
    unsigned curtain = (unsigned)(c >> 12) & 0x3ff;
    for (unsigned address = 0x100; address < 0x200 && sim_read_ram(a->sim, address, &v); address++) old_top = address;
    for (int i = 0; i < 4; i++)
      if (after[i].present) after_blocks |= sim_hp41_ram_blocks(after[i].mem, after[i].xmem, after[i].part, i + 1, 0);
    for (int b = 0; b < 4 && after_blocks >> b & 1; b++) new_top = sim_hp41_ram_block_base[b] + 0x3f;
    int p = lost_port[block_of(low)];
    const char *part = part_of(&before[p - 1]);
    if (partition_unplugged(curtain, lost))
      add(text, size, "The program/data partition is in the %s in port %d: %s it gives MEMORY LOST. Unplugging "
          "it clears all of Continuous Memory (HP-41C/41CV Operating Manual p. 23)%s. To keep memory, execute "
          "SIZE %03u or more first.", part, p,
          op == NP_MODULE_MOVE ? "moving" : op == NP_MODULE_REMOVE ? "removing" : "replacing",
          op == NP_MODULE_MOVE ? ", even when it goes straight into another port" : "", old_top + 1 - low);
    else if (old_top >= low && new_top >= old_top)
      add(text, size, "Data registers R%02u to R%02u, held by the %s, come back cleared: a module loses its "
          "contents when it is unplugged (00041-90328 p. 23). Programs and the other registers are kept.",
          low - curtain, old_top - curtain, part);
    else if (old_top >= low)
      add(text, size, "Data registers R%02u to R%02u, held by the %s in port %d, are lost: SIZE becomes %03u. "
          "Programs and the other registers are kept.", low - curtain, old_top - curtain, part, p,
          new_top + 1 - curtain);
  }
  /* Extended memory. */
  if (lost & 1u << 4)
    add(text, size, "All extended memory is lost (82181A instructions 82181-90001 p. 1: removing the 82180A "
        "loses all information in extended memory).");
  else
    for (int b = 5; b <= 6; b++)
      if (lost >> b & 1) {
        /* Files are chained in creation order; one that reaches an
           unplugged module breaks the chain for itself and every file
           after it (82180A manual p. 20, files 5 and 6). */
        np_mem_xm_file files[64];
        unsigned count = 0;
        char names[200] = "";
        np_mem_xm_report(a, files, 64, &count);
        bool broken = false;
        unsigned named = 0;
        for (unsigned i = 0; i < count && i < 64; i++) {
          broken |= (files[i].blocks & lost) != 0;
          if (!broken) continue;
          size_t used = strlen(names);
          snprintf(names + used, sizeof names - used, "%s%s", used ? ", " : "", files[i].name);
          named++;
        }
        add(text, size, "The 238 extended-memory registers of the 82181A in port %d are lost%s%s%s "
            "(82180A manual p. 20).", lost_port[b],
            !named ? "" : named == 1 ? ", and with them the file " : ", and with them the files ", names,
            !named ? "" : named == 1 ? ", which reaches into it or follows one that does"
                                     : ", which reach into it or follow one that does");
      }
  for (int i = 0; i < 4; i++)
    if (leaving[i] && !strcmp(before[i].part, "82182A"))
      add(text, size, "The time module's clock and settings reset (82182A manual p. 7).");
  if (!text[0]) add(text, size, "Nothing in memory is lost.");
  return true;
}
bool np_module_remove_checked(np_app *a, int port, char *why, size_t size) {
  char text[600];
  if (!np_module_change_preview(a, NP_MODULE_REMOVE, port, 0, NULL, text, sizeof text)) {
    if (why && size) snprintf(why, size, "%s", text);
    return false;
  }
  if (np_module_remove(a, port)) return true;
  if (why && size) snprintf(why, size, "Cannot remove this module: a remaining module file is unavailable. Nothing changed.");
  return false;
}
