/* SPDX-License-Identifier: GPL-2.0-or-later
 * Blinky infrared interface adapted from V41 R9O HP41Infrared.cpp.
 * Copyright (c) 2023-2024 Thomas Fänge and Christoph Giesselink.
 * Nonpareil integration added here. See LICENSES/GPL-2.txt. No warranty.
 */
#include "infrared.h"
#include "panamatik.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_nut.h"
#include <stddef.h>
#include <string.h>
#define CLOCK 0x10
#define RAM 0x40
#define ENABLE 0x80
#define BUSY 0x800
#define ALARM 0x1000
typedef struct {
  uint16_t flags;
  uint32_t alarm_cycles, busy_cycles;
  uint8_t transmitter;
  bool selected;
  void (*old_data)(sim_t *, int);
  np_infrared_send_fn send;
  void *ref;
} infrared;
#define FIELD(name, field, bits)                                               \
  {{name, bits, 1, 16},                                                        \
   offsetof(infrared, field),                                                  \
   sizeof(((infrared *)0)->field),                                             \
   NULL,                                                                       \
   NULL,                                                                       \
   0}
static const reg_detail_t regs[] = {
    FIELD("flags", flags, 13), FIELD("alarm_cycles", alarm_cycles, 32),
    FIELD("busy_cycles", busy_cycles, 32), FIELD("transmitter", transmitter, 8),
    FIELD("selected", selected, 1)};
static unsigned byte(nut_reg_t *n, unsigned r) {
  return n->ram[0x20 + r][0] | (n->ram[0x20 + r][1] << 4);
}
static void put(nut_reg_t *n, unsigned r, unsigned value) {
  n->ram[0x20 + r][0] = value & 15;
  n->ram[0x20 + r][1] = (value >> 4) & 15;
}
static void flags(nut_reg_t *n, infrared *h) {
  if (h->selected) {
    n->ext_flag[11] = (h->flags & BUSY) != 0;
    n->ext_flag[12] = (h->flags & ALARM) != 0;
  }
}
static unsigned period(nut_reg_t *n) { return byte(n, 8) & 0x40 ? 825 : 75; }
static void deselect(nut_reg_t *n, infrared *h) {
  if (h->selected)
    n->ext_flag[11] = n->ext_flag[12] = false;
  h->selected = false;
}
static void data_write(sim_t *sim, int opcode) {
  nut_reg_t *n = get_chip_data(sim->first_chip);
  infrared *h = get_chip_data(n->blinky_chip);
  if (n->ram_addr == 0x20)
    put(n, 14, (n->c[13] << 4) | n->c[12]);
  else
    h->old_data(sim, opcode);
}
static void read_ram(nut_reg_t *n, int address, reg_t *reg) {
  if (byte(n, 14) & RAM)
    memcpy(*reg, n->ram[address], sizeof(reg_t));
  else
    memset(*reg, 0, sizeof(reg_t));
}
static void write_ram(nut_reg_t *n, int address, reg_t *reg) {
  if (byte(n, 14) & RAM) {
    memcpy(n->ram[address], *reg, sizeof(reg_t));
    if (address >= 0x28)
      memset(n->ram[address] + 2, 0, 12);
  }
}
static bool peripheral(sim_t *sim, rom_word_t opcode) {
  nut_reg_t *n = get_chip_data(sim->first_chip);
  infrared *h = get_chip_data(n->blinky_chip);
  unsigned r = (opcode >> 6) & 15, cmd = (opcode >> 1) & 3;
  n->carry = false;
  if (cmd == 0) {
    if (r < 8)
      memcpy(n->ram[0x20 + r], n->c, sizeof(reg_t));
    else {
      memset(n->ram[0x20 + r] + 2, 0, 12);
      if (r != 14)
        put(n, r, n->c[0] | (n->c[1] << 4));
    }
    if (r == 8) {
      if (byte(n, 8) & ENABLE)
        put(n, 14, byte(n, 14) | ENABLE);
      put(n, 9, byte(n, 8));
    }
    if (r == 10) {
      if (byte(n, 10) && (byte(n, 14) & CLOCK))
        put(n, 10, byte(n, 10) - 1);
      h->flags &= ~ALARM;
      h->alarm_cycles = period(n);
    }
    if (r == 11 && (byte(n, 14) & CLOCK))
      h->flags |= BUSY;
  } else if (cmd == 1)
    memcpy(n->c, n->ram[0x20 + r], sizeof(reg_t));
  else if (cmd == 2) {
    switch (r) {
    case 1:
      put(n, 14, CLOCK | 0x20);
      break;
    case 2:
      put(n, 14, byte(n, 14) | CLOCK);
      put(n, 9, byte(n, 14));
      break;
    case 3:
      put(n, 14, byte(n, 14) & ~CLOCK);
      break;
    case 4:
      put(n, 14, byte(n, 14) | RAM);
      break;
    case 5:
      put(n, 14, byte(n, 14) & ~RAM);
      deselect(n, h);
      break;
    case 7:
      put(n, 14, 0);
      h->flags = 0;
      break;
    case 8:
      deselect(n, h);
      break;
    }
  }
  flags(n, h);
  return false;
}
void np_infrared_transport(chip_t *chip, np_infrared_send_fn send, void *ref) {
  if (sim_get_chip_info(NULL,chip)->type==CHIP_PANAMATIK) {
    np_lp_transport(chip,send,ref);
    return;
  }
  infrared *h = get_chip_data(chip);
  h->send = send;
  h->ref = ref;
}
static void event(sim_t *sim, chip_t *chip, event_id_t event, int arg1,
                  int arg2, void *data) {
  nut_reg_t *n = get_chip_data(sim->first_chip);
  infrared *h = get_chip_data(chip);
  if (event == event_reset) {
    h->flags = 0;
    h->alarm_cycles = h->busy_cycles = 0;
    deselect(n, h);
  }
  if (event == event_smart_periph_select) {
    if (arg1 == 9) {
      h->selected = true;
      flags(n, h);
    } else
      deselect(n, h);
  }
  if (event == event_ram_select || event == event_periph_select)
    deselect(n, h);
  if (event == event_cycle) {
    if (h->alarm_cycles && (byte(n, 14) & CLOCK) && !--h->alarm_cycles) {
      if (!byte(n, 10)) {
        if (byte(n, 14) & RAM) {
          h->flags |= ALARM;
          n->awake = true;
        }
      } else {
        put(n, 10, byte(n, 10) - 1);
        h->alarm_cycles = period(n);
      }
    }
    if (h->busy_cycles && !--h->busy_cycles && h->send)
      h->send(h->ref, h->transmitter);
    if ((h->flags & BUSY) && !h->busy_cycles) {
      h->transmitter = byte(n, 11);
      h->flags &= ~BUSY;
      h->busy_cycles = 78;
    }
    flags(n, h);
  }
  if (event == event_restore_completed)
    flags(n, h);
}
static const chip_detail_t detail = {{"Blinky infrared", CHIP_BLINKY, false},
                                     sizeof regs / sizeof regs[0],
                                     regs,
                                     event};
chip_t *blinky_install(sim_t *sim, plugin_module_t *module, chip_type_t type,
                       int32_t index, int32_t flags_arg) {
  if (sim->arch != ARCH_NUT)
    return NULL;
  nut_reg_t *n = get_chip_data(sim->first_chip);
  if (n->blinky_chip || n->helios_chip)
    return NULL;
  infrared *h = alloc(sizeof *h);
  chip_t *chip = install_chip(sim, module, &detail, h);
  n->blinky_chip = chip;
  sim_create_ram(sim, 0x20, 16);
  for (unsigned i = 0x20; i < 0x30; i++) {
    n->ram_read_fn[i] = read_ram;
    n->ram_write_fn[i] = write_ram;
  }
  h->old_data = n->op_fcn[0x2f0];
  n->op_fcn[0x2f0] = data_write;
  n->selpf_fcn[9] = peripheral;
  event(sim, chip, event_reset, 0, 0, NULL);
  return chip;
}
