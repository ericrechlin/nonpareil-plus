/* SPDX-License-Identifier: GPL-2.0-or-later
 * HP-IL controller logic adapted from V41 R9O HP41Hpil.cpp.
 * Copyright (c) 2009 Jean-Francois Garnier; 2018 Christoph Giesselink.
 * Native synchronous transport and Nonpareil chip integration added here.
 * See LICENSES/GPL-2.txt. No warranty.
 */
#include "hpil.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_nut.h"
#include "proc_capricorn.h"
#include <stddef.h>
#include <string.h>
typedef struct {
  uint8_t reg[9], mode;
  uint16_t last_frame, last_cmd;
  uint32_t idy_cycles;
  bool loop_closed, auto_idy;
  np_hpil_send_fn send;
  void *ref;
} hpil;
#define FIELD(name, field, bits, count)                                        \
  {{name, bits, count, 16},                                                    \
   offsetof(hpil, field),                                                      \
   sizeof(((hpil *)0)->field) / (count),                                       \
   NULL,                                                                       \
   NULL,                                                                       \
   0}
static const reg_detail_t registers[] = {
    FIELD("register", reg, 8, 9),
    FIELD("mode", mode, 8, 1),
    FIELD("last_frame", last_frame, 11, 1),
    FIELD("last_command", last_cmd, 11, 1),
    FIELD("idy_cycles", idy_cycles, 32, 1),
    FIELD("loop_closed", loop_closed, 1, 1),
    FIELD("auto_idy", auto_idy, 1, 1)};
static void flags(sim_t *sim, hpil *h) {
  nut_reg_t *n = get_chip_data(sim->first_chip);
  unsigned active = (h->reg[8] & 1) ? h->reg[1] : 0;
  for (unsigned i = 0; i < 5; i++)
    n->ext_flag[10 - i] = (active >> i) & 1;
}
static void send_frame(sim_t *sim, chip_t *chip, uint16_t frame) {
  hpil *h = get_chip_data(chip);
  if (h->send) {
    /* Apart from the existing 0x623 exception, frames such as an automatic
       IDY, must wait until the external loop has returned the previous one. */
    if (!h->loop_closed && frame != 0x623)
      return;
    if (!h->mode)
      h->mode = 1;
    else if (h->mode == 2)
      h->mode = 0;
    h->loop_closed = false;
    if (frame != 0x500) {
      h->last_frame = frame;
      h->reg[1] &= 0xf8;
      flags(sim, h);
    }
    if (h->send(h->ref, frame))
      return;
  }
  /* Disconnected interface behaves as a closed loop with no devices. */
  h->mode = 0;
  h->loop_closed = true;
  h->reg[1] = (h->reg[1] & 0x18) | (h->reg[8] & 0xe0) | 5;
  h->reg[2] = frame;
  flags(sim, h);
}
#ifdef NP_LITE_CORE
#define capricorn_is_chip(chip) false
#endif

void np_hpil_auto_idy(chip_t *chip, bool enabled) {
  if(chip && !capricorn_is_chip(chip)){hpil *h=get_chip_data(chip);h->auto_idy=enabled;h->idy_cycles=0;}
}
bool np_hpil_auto_idy_enabled(chip_t *chip) {
  if (capricorn_is_chip(chip)) return false;
  return chip && ((hpil *)get_chip_data(chip))->auto_idy;
}
bool np_hpil_transport_owned(chip_t *chip, np_hpil_send_fn send, void *ref) {
  if (!chip) return false;
  if (capricorn_is_chip(chip)) return capricorn_hpil_transport_owned(chip, send, ref);
  hpil *h=get_chip_data(chip);
  return h->send==send && h->ref==ref;
}
bool np_hpil_in_transfer(chip_t *chip) {
  if (!chip) return false;
  if (capricorn_is_chip(chip)) return capricorn_hpil_in_transfer(chip);
  hpil *h = get_chip_data(chip);
  return h->send && h->mode == 1 && !h->loop_closed;
}
void np_hpil_transport(chip_t *chip, np_hpil_send_fn send, void *ref) {
  /* The HP-75C's 1LB3 is part of its CPU chip. */
  if (capricorn_is_chip(chip)) { capricorn_hpil_transport(chip, send, ref); return; }
  hpil *h = get_chip_data(chip);
  h->send = send;
  h->ref = ref;
  h->loop_closed = true;
}
void np_hpil_receive(sim_t *sim, chip_t *chip, uint16_t frame) {
  if (frame > 0x7ff)
    return;
  if (capricorn_is_chip(chip)) { capricorn_hpil_receive(chip, frame); return; }
  hpil *h = get_chip_data(chip);
  h->loop_closed = true;
  if ((frame & 0x700) == 0x400 && (h->reg[0] & 0x40)) {
    h->last_cmd = frame;
    send_frame(sim, chip, 0x500);
    return;
  }
  if (!h->mode)
    h->mode = 2;
  else if (h->mode == 1)
    h->mode = 0;
  if ((h->reg[0] & 0x40) && frame == 0x500)
    frame = h->last_cmd;
  if (!(frame & 0x400)) {
    if (h->reg[0] & 0x10)
      h->reg[1] |= 5;
    else if (h->reg[0] & 0x20)
      h->reg[1] |= (h->last_frame & 255) != (frame & 255) ? 3 : 1;
    else
      send_frame(sim, chip, frame);
    if (frame & 0x100)
      h->reg[1] |= 8;
    else
      h->reg[1] &= ~8;
  } else if (frame & 0x200) {
    h->reg[1] |= (h->reg[0] & 0x30) == 0x30 ? 5 : 1;
    if (frame & 0x100)
      h->reg[1] |= 8;
    else
      h->reg[1] &= ~8;
  } else if (!(frame & 0x100)) {
    h->reg[1] |= (h->reg[0] & 0x30) == 0x30 ? 5
                 : h->last_frame == frame   ? 1
                                            : 3;
    if (frame == 0x490)
      h->reg[1] |= 16;
  } else {
    h->reg[1] |= ((h->reg[0] & 0x30) == 0x30 || (frame & 0xc0) == 0x40) ? 5
                 : h->last_frame == frame                               ? 1
                                                                        : 3;
  }
  if (h->reg[1] & 6) {
    h->reg[2] = frame;
    h->reg[1] = (h->reg[1] & 31) | ((frame & 0x700) >> 3);
  }
  flags(sim, h);
  nut_reg_t *n = get_chip_data(sim->first_chip);
  if (!n->awake && n->display_enable && (h->reg[3] & 0x40) &&
      ((h->reg[0] & 0x40) ? (h->reg[1] & 8) : (h->reg[1] & 0x16)))
    n->awake = true;
}
void np_hpil_write(sim_t *sim, chip_t *chip, unsigned reg, uint8_t value) {
  if (reg > 7)
    return;
  hpil *h = get_chip_data(chip);
  switch (reg) {
  case 0:
    if (value & 1) {
      h->reg[0] |= 0x80;
      h->reg[1] = (h->reg[1] & 0xe1) | 1;
      h->reg[8] &= ~1;
      h->mode = 0;
    }
    if (value & 2)
      h->reg[1] &= 0xef;
    h->reg[0] = value & 0xf9;
    flags(sim, h);
    break;
  case 1:
    h->reg[8] = value;
    flags(sim, h);
    break;
  case 2:
    send_frame(sim, chip, value | ((h->reg[8] & 0xe0) << 3));
    break;
  default:
    h->reg[reg] = value;
    break;
  }
}
uint8_t np_hpil_read(sim_t *sim, chip_t *chip, unsigned reg) {
  if (reg > 7)
    return 0;
  hpil *h = get_chip_data(chip);
  if (reg == 2) {
    unsigned status = h->reg[1] & 6;
    h->reg[1] &= 0xf9;
    if (status)
      h->reg[8] = (h->reg[8] & 31) | (h->reg[1] & 0xe0);
    flags(sim, h);
  }
  return h->reg[reg];
}
static void write_c(sim_t *sim, int opcode) {
  nut_reg_t *n = get_chip_data(sim->first_chip);
  np_hpil_write(sim, n->grapenuts_chip, (opcode >> 6) - 8,
                n->c[0] | (n->c[1] << 4));
}
static bool peripheral(sim_t *sim, rom_word_t opcode) {
  nut_reg_t *n = get_chip_data(sim->first_chip);
  if (!(opcode & 2))
    np_hpil_write(sim, n->grapenuts_chip, n->selpf, opcode >> 2);
  else if ((opcode & 0x3e) == 0x3a) {
    unsigned value = np_hpil_read(sim, n->grapenuts_chip, n->selpf);
    memset(n->c, 0, sizeof n->c);
    n->c[0] = value & 15;
    n->c[1] = value >> 4;
  }
  return false;
}
static void event(sim_t *sim, chip_t *chip, event_id_t event, int arg1,
                  int arg2, void *data) {
  hpil *h = get_chip_data(chip);
  nut_reg_t *n = get_chip_data(sim->first_chip);
  if (event == event_reset) {
    memset(h->reg, 0, sizeof h->reg);
    h->reg[0] = 0x81;
    h->reg[4] = h->reg[5] = h->reg[6] = 1;
    h->mode = 0;
    h->loop_closed = true;
    h->idy_cycles = 0;
    flags(sim, h);
  }
  if (event == event_restore_completed)
    flags(sim, h);
  if (event == event_cycle && h->auto_idy && !n->awake && n->display_enable &&
      (h->reg[3] & 0x40) && (h->reg[0] & 0x40)) {
    if (h->idy_cycles)
      h->idy_cycles--;
    else {
      send_frame(sim, chip, 0x6c0);
      h->idy_cycles =
          (uint32_t)(calcdef_get_clock_frequency(sim->calcdef) / 5600.0);
    }
  }
}
static const chip_detail_t detail = {
    {"HP-IL controller", CHIP_GRAPENUTS, false},
    sizeof registers / sizeof registers[0],
    registers,
    event};
chip_t *grapenuts_install(sim_t *sim, plugin_module_t *module, chip_type_t type,
                          int32_t index, int32_t flags_arg) {
  if (sim->arch != ARCH_NUT)
    return NULL;
  nut_reg_t *n = get_chip_data(sim->first_chip);
  if (n->grapenuts_chip)
    return NULL;
  hpil *h = alloc(sizeof *h);
  h->auto_idy = true;
  chip_t *chip = install_chip(sim, module, &detail, h);
  n->grapenuts_chip = chip;
  for (unsigned i = 0; i < 8; i++) {
    n->selpf_fcn[i] = peripheral;
    n->op_fcn[0x200 + (i << 6)] = write_c;
  }
  event(sim, chip, event_reset, 0, 0, NULL);
  return chip;
}
