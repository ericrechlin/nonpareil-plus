/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "arch.h"
#include "platform.h"
#include "display.h"
#include "keyboard.h"
#include "chip.h"
#include "calcdef.h"
#include "proc.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_nut.h"
#include "crc.h"
#include "hyster.h"

enum {
  CARD_READER_ADDRESS = 0xfc,
  BUFFER_RESET = 0,
  SELECT_WRITE = 1,
  STOP_WRITE = 2,
  SELECT_READ = 3,
  TEST_WRITE_PROTECT = 5,
  START_MOTOR = 7,
  TEST_CARD_PRESENT = 9,
  TEST_BUFFER_NOT_READY = 11,
  STOP_MOTOR = 12,
  CLEAR_FLAG = 13,
};

typedef struct {
  uint32_t words[CRC_MAX_WORD];
  unsigned position;
  bool inserted, motor, reading, writable, writing, write_pulse;
  bool flag; /* Level on FI 1 after the last command. */
} hyster;

static nut_reg_t *cpu(sim_t *sim) {
  return get_chip_data(sim->first_chip);
}

static hyster *reader(sim_t *sim) {
  if (!sim || sim->arch != ARCH_NUT) return NULL;
  chip_t *chip = cpu(sim)->hyster_chip;
  return chip ? get_chip_data(chip) : NULL;
}

static bool read_word(sim_t *sim, int reg) {
  nut_reg_t *nut = cpu(sim);
  hyster *card = get_chip_data(nut->hyster_chip);
  if (reg == 0 && card->inserted && card->motor && card->reading && card->position < CRC_MAX_WORD) {
    uint32_t word = card->words[card->position++];
    /* A 28-bit CRC word appears in both halves of the 56-bit Nut bus.
       The 82104A ROM takes alternating halves for consecutive reads. */
    for (unsigned digit = 0; digit < 7; digit++, word >>= 4)
      nut->c[digit] = nut->c[digit + 7] = word & 15u;
    if (card->position == CRC_MAX_WORD) card->inserted = false;
  }
  return true;
}

static bool write_word(sim_t *sim) {
  nut_reg_t *nut = cpu(sim);
  hyster *card = get_chip_data(nut->hyster_chip);
  /* The 82104A fills the three-word header buffer before starting the motor. */
  if (card->position < CRC_MAX_WORD && card->inserted && card->writable &&
      ((!card->motor && card->position < 3) || (card->motor && card->writing))) {
    uint32_t word = 0;
    /* The write serializer takes the high half. The ROM rotates C when
       transferring the other half of a data register. */
    for (int digit = 13; digit >= 7; digit--)
      word = (word << 4) | nut->c[digit];
    card->words[card->position++] = word;
    card->write_pulse = true;
    if (card->position == CRC_MAX_WORD) card->inserted = false;
  }
  return true;
}

static bool command(sim_t *sim, int reg) {
  nut_reg_t *nut = cpu(sim);
  hyster *card = get_chip_data(nut->hyster_chip);
  bool flag = false;
  /* These strobes select the source of FI 1. In particular the ROM tests
     presence high, then polls buffer readiness low on the same FI bit.
     The image supplies complete words by the time the ROM polls the head. */
  switch (reg) {
  case START_MOTOR:
    card->motor = card->inserted;
    flag = card->motor;
    break;
  case SELECT_READ:
    card->reading = true;
    card->writing = false;
    break;
  case TEST_CARD_PRESENT:
    flag = card->inserted;
    break;
  case TEST_BUFFER_NOT_READY:
    if (card->writing) {
      flag = card->write_pulse;
      card->write_pulse = false;
    } else
      flag = !card->inserted || !card->motor || !card->reading;
    break;
  case STOP_MOTOR:
    card->motor = false;
    card->inserted = false;
    break;
  case TEST_WRITE_PROTECT:
    flag = card->inserted && !card->writable;
    break;
  case SELECT_WRITE:
    card->reading = false;
    card->writing = true;
    card->write_pulse = card->inserted && card->motor;
    break;
  case BUFFER_RESET:
  case STOP_WRITE:
    card->reading = false;
    card->writing = false;
    break;
  case CLEAR_FLAG:
    break;
  default:
    return false;
  }
  card->flag = flag;
  nut->ext_flag[EF_CARD_READER] = flag;
  return true;
}

static bool insert(sim_t *sim, const uint32_t *words, size_t count, bool writable) {
  hyster *card = reader(sim);
  if (!card || card->inserted || card->motor || count != CRC_MAX_WORD)
    return false;
  if (words)
    for (size_t i = 0; i < count; i++)
      if (words[i] >> CRC_WORD_SIZE) return false;
  *card = (hyster){.inserted = true, .writable = writable, .flag = true};
  if (words) memcpy(card->words, words, sizeof card->words);
  nut_reg_t *nut = cpu(sim);
  nut->ext_flag[EF_CARD_READER] = true;
  if (!nut->awake) {
    nut->awake = true;
    chip_event(sim, NULL, event_wake, 0, 0, NULL);
  }
  return true;
}

bool hyster_insert(sim_t *sim, const uint32_t *words, size_t count) {
  return words && insert(sim, words, count, false);
}

bool hyster_insert_blank(sim_t *sim) {
  return insert(sim, NULL, CRC_MAX_WORD, true);
}

bool hyster_written_track(sim_t *sim, uint32_t *words, size_t count) {
  hyster *card = reader(sim);
  if (!card || card->inserted || card->motor || !card->writable ||
      card->position != CRC_MAX_WORD || count != CRC_MAX_WORD || !words)
    return false;
  memcpy(words, card->words, sizeof card->words);
  return true;
}

bool hyster_inserted(sim_t *sim) {
  hyster *card = reader(sim);
  return card && (card->inserted || card->motor);
}

unsigned hyster_words_read(sim_t *sim) {
  hyster *card = reader(sim);
  return card ? card->position : 0;
}

static void hyster_event(sim_t *sim, chip_t *chip, event_id_t event,
                         int arg1, int arg2, void *data) {
  (void)arg1;
  (void)arg2;
  (void)data;
  hyster *card = get_chip_data(chip);
  if (event == event_restore_completed) {
    cpu(sim)->ext_flag[EF_CARD_READER] = card->flag;
  } else if (event == event_reset) {
    *card = (hyster){0};
    cpu(sim)->ext_flag[EF_CARD_READER] = false;
  } else if (event == event_remove_chip) {
    nut_reg_t *nut = cpu(sim);
    nut->hyster_chip = NULL;
    nut->pf_exists[CARD_READER_ADDRESS] = false;
    nut->rd_n_fcn[CARD_READER_ADDRESS] = NULL;
    nut->wr_n_fcn[CARD_READER_ADDRESS] = NULL;
    nut->wr_fcn[CARD_READER_ADDRESS] = NULL;
    nut->ext_flag[EF_CARD_READER] = false;
    free(get_chip_data(chip));
  }
}

#define FIELD(field, bits) {{#field, bits, 1, 16}, offsetof(hyster, field), sizeof(((hyster *)0)->field)}
static const reg_detail_t registers[] = {
  {{"word", CRC_WORD_SIZE, CRC_MAX_WORD, 16}, offsetof(hyster, words), sizeof(uint32_t)},
  FIELD(position, 6), FIELD(inserted, 1), FIELD(motor, 1), FIELD(reading, 1),
  FIELD(writable, 1), FIELD(writing, 1), FIELD(write_pulse, 1), FIELD(flag, 1)
};
#undef FIELD

static const chip_detail_t detail = {
  {"Hyster card reader", CHIP_HYSTER, false}, sizeof registers / sizeof registers[0], registers, hyster_event
};

chip_t *hyster_install(sim_t *sim, plugin_module_t *module, chip_type_t type,
                       int32_t index, int32_t flags) {
  (void)type;
  (void)index;
  (void)flags;
  if (sim->arch != ARCH_NUT || cpu(sim)->hyster_chip) return NULL;
  hyster *card = calloc(1, sizeof *card);
  if (!card) return NULL;
  nut_reg_t *nut = cpu(sim);
  nut->hyster_chip = install_chip(sim, module, &detail, card);
  nut->pf_exists[CARD_READER_ADDRESS] = true;
  nut->rd_n_fcn[CARD_READER_ADDRESS] = read_word;
  nut->wr_n_fcn[CARD_READER_ADDRESS] = command;
  nut->wr_fcn[CARD_READER_ADDRESS] = write_word;
  return nut->hyster_chip;
}
