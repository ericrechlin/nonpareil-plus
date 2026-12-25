/*
Copyright 2008, 2010, 2022 Eric Smith <spacewar@gmail.com>

Nonpareil is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License version 3 as
published by the Free Software Foundation.  Note that permission is NOT
granted to redistribute or modify Nonpareil under the terms of any other
version, earlier or later, of the General Public License.

Nonpareil is distributed in the hope that it will be useful, but
WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program (in the file "COPYING"); if not, write to the
Free Software Foundation, Inc., 59 Temple Place - Suite 330, Boston,
MA 02111, USA.
*/

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#include "arch.h"
#include "util.h"
#include "display.h"
#include "keyboard.h"
#include "chip.h"
#include "calcdef.h"
#include "proc.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_woodstock.h"
#include "crc.h"


#undef DEBUG_CRC


#define MAX_CRC_FLAG 12

#define CRC_FLAG_BUFFER_READY            0
#define CRC_FLAG_SWITCH_PROGRAM_MODE     1
#define CRC_FLAG_SWITCH_PRINTER_MAN      2 // 97, different use in 67?
#define CRC_FLAG_SWITCH_PRINTER_NORM     3 // 97, unused in 67
#define CRC_FLAG_DEFAULT_FUNCTION_ENABLE 4
#define CRC_FLAG_MERGE                   5
#define CRC_FLAG_PAUSE                   6
// flag 7 function unknown
// flag 8 function unknown
#define CRC_FLAG_MOTOR_ENABLE            9
#define CRC_FLAG_CARD_INSERTED          10
#define CRC_FLAG_WRITE_MODE             11

typedef struct
{
  bool flag        [MAX_CRC_FLAG];

  bool ext_flag    [MAX_CRC_FLAG];
  // Some flags can be overridden by hardware, e.g., by a slide switch
  // wired to a flag input.

  crc_card_side_t *card_side;  // card side image - storage owned by caller
  int head_position;  // head position on card, from 0 to CRC_MAX_WORD
                      // (CRC_MAX_WORD means card is done)
#ifdef NP_NATIVE
  /* Snapshot backing for the medium owned by the frontend during transport. */
  bool saved_inserted;
  crc_card_side_t saved_side;
#endif
} crc_reg_t;


static reg_detail_t crc_reg_detail [] =
{
#ifdef NP_NATIVE
  {{"flags", MAX_CRC_FLAG, 1, 2}, offsetof(crc_reg_t, flag), sizeof(((crc_reg_t *)0)->flag),
   get_bools, set_bools, MAX_CRC_FLAG},
  {{"position", 6, 1, 10}, offsetof(crc_reg_t, head_position), sizeof(int)},
  {{"inserted", 1, 1, 2}, offsetof(crc_reg_t, saved_inserted), sizeof(bool)},
  {{"write_protect", 1, 1, 2}, offsetof(crc_reg_t, saved_side.write_protect), sizeof(bool)},
  {{"write_blocked", 1, 1, 2}, offsetof(crc_reg_t, saved_side.write_blocked), sizeof(bool)},
  {{"dirty", 1, 1, 2}, offsetof(crc_reg_t, saved_side.dirty), sizeof(bool)},
  {{"word", CRC_WORD_SIZE, CRC_MAX_WORD, 16}, offsetof(crc_reg_t, saved_side.word), sizeof(uint32_t)},
#endif
};


static chip_event_fn_t crc_event_fn;


static chip_detail_t crc_chip_detail =
{
  {
    "CRC",
    CHIP_WOODSTOCK_CRC,
    false
  },
  sizeof (crc_reg_detail) / sizeof (reg_detail_t),
  crc_reg_detail,
  crc_event_fn
};


static void crc_return_card(sim_t *sim, chip_t *chip, crc_reg_t *reg)
{
  crc_card_side_t *side = reg->card_side;
#ifdef NP_NATIVE
  /* A standalone simulator can finish a restored card before a frontend
     claims it. The message recipient takes ownership of the returned side. */
  if (side == &reg->saved_side)
    {
      side = alloc(sizeof *side);
      *side = reg->saved_side;
    }
#endif
  sim_send_chip_msg_to_gui(sim, chip, side);
  reg->card_side = NULL;
  reg->head_position = 0;
}

static void crc_update_flags (sim_t *sim)
{
  act_reg_t *act_reg = get_chip_data (sim->first_chip);
  crc_reg_t *crc_reg = get_chip_data (act_reg->crc_chip);

  crc_reg->flag [CRC_FLAG_BUFFER_READY] = 
    (crc_reg->card_side &&
     crc_reg->flag [CRC_FLAG_MOTOR_ENABLE]);

  if (crc_reg->card_side &&
      crc_reg->head_position >= CRC_MAX_WORD)
    {
      crc_reg->flag [CRC_FLAG_CARD_INSERTED] = false;
      // notify GUI of completion
      crc_return_card(sim, act_reg->crc_chip, crc_reg);
    }
}


#ifdef NP_NATIVE
/* Move the restored medium into the frontend's normal ownership before the
   candidate simulator replaces the current session. */
bool crc_claim_restored_card(sim_t *sim, crc_card_side_t **side)
{
  chip_t *chip = sim_find_chip(sim, "CRC", 0);
  if (!chip) return true;
  crc_reg_t *reg = get_chip_data(chip);
  if (!reg->card_side) return true;
  *side = malloc(sizeof **side);
  if (!*side) return false;
  **side = *reg->card_side;
  reg->card_side = *side;
  return true;
}

/* Called by the synchronous native frontend on the simulation owner thread. */
bool crc_can_insert (chip_t *chip)
{
  crc_reg_t *reg = get_chip_data (chip);
  return !reg->card_side && !reg->flag[CRC_FLAG_MOTOR_ENABLE];
}
#endif

static void crc_insert_card (sim_t *sim,
			     crc_card_side_t *card_side)
{
  act_reg_t *act_reg = get_chip_data (sim->first_chip);
  crc_reg_t *crc_reg = get_chip_data (act_reg->crc_chip);

  if (crc_reg->card_side)
    fatal (3, "crc: card already inserted\n");

  if (crc_reg->flag [CRC_FLAG_MOTOR_ENABLE])
    fatal (3, "crc: card inserted while motor running\n");

  card_side->write_blocked = false;
  crc_reg->card_side = card_side;
  crc_reg->head_position = 0;
  crc_reg->flag [CRC_FLAG_CARD_INSERTED] = true;

  crc_update_flags (sim);
}


static bool crc_read (sim_t *sim)
{
  act_reg_t *act_reg = get_chip_data (sim->first_chip);
  crc_reg_t *crc_reg = get_chip_data (act_reg->crc_chip);
  int i;
  uint32_t w;

  /* Older snapshots can resume at this port with no medium. */
  if (!crc_reg->card_side || crc_reg->flag[CRC_FLAG_WRITE_MODE] ||
      !crc_reg->flag[CRC_FLAG_MOTOR_ENABLE] ||
      (unsigned)crc_reg->head_position >= CRC_MAX_WORD)
    {
      reg_zero(act_reg->c, 0, WSIZE - 1);
      return false;
    }

  reg_zero (act_reg->c, 0, WSIZE - 1);

  w = crc_reg->card_side->word [crc_reg->head_position++];
  for (i = 0; i < 7; i++)
    {
      int d = w & 0xf;
      w >>= 4;
      act_reg->c [7 + i] = d;
      act_reg->c [0 + i] = d;
    }

  crc_update_flags (sim);

  return true;
}


static bool crc_write (sim_t *sim)
{
  act_reg_t *act_reg = get_chip_data (sim->first_chip);
  crc_reg_t *crc_reg = get_chip_data (act_reg->crc_chip);
  int i;
  uint32_t w = 0;

  if (!crc_reg->card_side || !crc_reg->flag[CRC_FLAG_WRITE_MODE] ||
      !crc_reg->flag[CRC_FLAG_MOTOR_ENABLE] ||
      (unsigned)crc_reg->head_position >= CRC_MAX_WORD)
    return false;

  for (i = 6; i >= 0; i--)
    {
      w <<= 4;
      w |= act_reg->c [7 + i];
    }
  /* A clipped side still travels past the head with writing inhibited. */
  if (crc_reg->card_side->write_protect)
    crc_reg->card_side->write_blocked = true;
  else
    {
      crc_reg->card_side->word [crc_reg->head_position] = w;
      crc_reg->card_side->dirty = true;
    }
  crc_reg->head_position++;

  crc_update_flags (sim);

  return true;
}


static inline int crc_flag_num_from_opcode (int opcode)
{
  return (opcode >> 7) + ((opcode & 020) >> 1);
}


static void crc_op_set_flag (sim_t *sim,
			     int opcode)
{
  act_reg_t *act_reg = get_chip_data (sim->first_chip);
  crc_reg_t *crc_reg = get_chip_data (act_reg->crc_chip);
  int flag = crc_flag_num_from_opcode (opcode);

  crc_reg->flag [flag] = true;
  crc_update_flags (sim);
}


static void crc_op_test_flag_and_clear (sim_t *sim,
					int opcode)
{
  act_reg_t *act_reg = get_chip_data (sim->first_chip);
  crc_reg_t *crc_reg = get_chip_data (act_reg->crc_chip);
  int flag = crc_flag_num_from_opcode (opcode);

  if (crc_reg->flag [flag] || crc_reg->ext_flag [flag])
    chip_event (sim,
		sim->first_chip,  // ACT only
		event_pulse_flag,
		EXT_FLAG_ACT_F2,
		0,                // arg2 unused
		NULL);
  crc_reg->flag [flag] = false;
  crc_update_flags (sim);
}


static void crc_reset (sim_t *sim)
{
  act_reg_t *act_reg = get_chip_data (sim->first_chip);
  crc_reg_t *crc_reg = get_chip_data (act_reg->crc_chip);
  int i;

#ifdef NP_NATIVE
  /* A reset returns partially transported media rather than stranding it. */
  if (crc_reg->card_side)
    crc_return_card(sim, act_reg->crc_chip, crc_reg);
  crc_reg->head_position = 0;
#endif
  crc_reg->flag [CRC_FLAG_WRITE_MODE] = false;
  crc_reg->flag [CRC_FLAG_BUFFER_READY] = false;
  for (i = 0; i < MAX_CRC_FLAG; i++)
    crc_reg->flag [i] = false;
}


static void crc_event_fn (sim_t      *sim,
			  chip_t     *chip UNUSED,
			  event_id_t event,
			  int        arg1,
			  int        arg2 UNUSED,
			  void       *data)
{
  act_reg_t *act_reg = get_chip_data (sim->first_chip);
  crc_reg_t *crc_reg = get_chip_data (act_reg->crc_chip);

  switch (event)
    {
    case event_reset:
    case event_wake:
#ifndef NP_NATIVE
    case event_restore_completed:
#endif
       crc_reset (sim);
       break;
#ifdef NP_NATIVE
    case event_save_starting:
      crc_reg->saved_inserted = crc_reg->card_side != NULL;
      crc_reg->saved_side = crc_reg->card_side ? *crc_reg->card_side : (crc_card_side_t){0};
      break;
    case event_restore_completed:
      crc_reg->card_side = crc_reg->saved_inserted ? &crc_reg->saved_side : NULL;
      break;
#endif
    case event_cycle:
    case event_sleep:
      break;
    case event_flag_out_change:
      break;
    case event_crc_card_inserted:
      crc_insert_card (sim, data);
      break;
    case event_set_flag:
      crc_reg->ext_flag [arg1] = arg2;
      break;
    default:
      // warning ("crc: unknown event %d\n", event);
      break;
    }
}

static void crc_init_ops (sim_t *sim)
{
  act_reg_t *act_reg = get_chip_data (sim->first_chip);
  int i;

#if 1
  for (i = 0; i <= 7; i++)
    {
      if (i != 0)
	act_reg->op_fcn [i << 7] = crc_op_set_flag;
      act_reg->op_fcn [(i << 7) + 00100] = crc_op_test_flag_and_clear;
    }
  for (i = 0; i <= 3; i++)
    {
      act_reg->op_fcn [(i << 7) + 00060] = crc_op_set_flag;
      act_reg->op_fcn [(i << 7) + 00160] = crc_op_test_flag_and_clear;
    }
#endif

#if 0
  // CRC chip in 67/97
  // flag 0 is buffer ready flag
  act_reg->op_fcn [00100] = crc_op_teset_flag_and_clear;

  // flag 1 is the PROG/RUN switch.
  // act_reg->op_fcn [00200] = crc_op_unknown;  // not used, probably sets flag
  act_reg->op_fcn [00500] = crc_op_test_flag_and_clear;

  // flag 2 is ??? in 67
  // flag 2 is the MAN (?) printer mode switch in 97
  act_reg->op_fcn [00400] = crc_op_set_flag;
  act_reg->op_fcn [00500] = crc_op_test_flag_and_clear;

  // flag 3 is the TRACE (?) printer mode switch in 97
  act_reg->op_fcn [00600] = crc_op_unknown;
  act_reg->op_fcn [00700] = crc_op_unknown;

  // flag 4 used for default function enable
  act_reg->op_fcn [01000] = crc_op_set_flag;
  act_reg->op_fcn [01100] = crc_op_test_flag_and_clear;

  // flag 5 is the MERGE flag
  act_reg->op_fcn [01200] = crc_op_set_flag;
  act_reg->op_fcn [01300] = crc_op_test_flag_and_clear;

  // flag 6 is the PAUSE flag
  act_reg->op_fcn [01400] = crc_op_set_flag;
  act_reg->op_fcn [01500] = crc_op_test_flag_and_clear;

  // flag 7 is ???
  act_reg->op_fcn [01600] = crc_op_unknown;  // not used
  act_reg->op_fcn [01700] = crc_op_unknown;  // sometimes followed by test S3

  // flag 8 is ???
  act_reg->op_fcn [00060] = crc_op_unknown;  // no test
  act_reg->op_fcn [00160] = crc_op_unknown;  // no test

  // flag 9 is card reader motor enable
  act_reg->op_fcn [00260] = crc_op_unknown;  // set motor enable
  act_reg->op_fcn [00360] = crc_op_unknown;  // test and clear motor enable

  // flag 10 is card inserted switch
  act_reg->op_fcn [00460] = crc_op_unknown;  // unused
  act_reg->op_fcn [00560] = crc_op_unknown;  // test card inserted switch

  // flag 11 is write mode
  act_reg->op_fcn [00660] = crc_op_unknown;  // set write mode
  act_reg->op_fcn [00760] = crc_op_unknown;  // test and clear write mode
					     //   (not used as test)
#endif
}

chip_t *crc_install (sim_t           *sim,
		     plugin_module_t *module,
		     chip_type_t     type  UNUSED,
		     int32_t         index UNUSED,
		     int32_t         flags UNUSED)
{
  act_reg_t *act_reg;
  crc_reg_t *crc_reg;

  if (sim->arch != ARCH_WOODSTOCK)
    {
      fprintf (stderr, "CRC only supports Woodstock architecture\n");
      return NULL;
    }

  act_reg = get_chip_data (sim->first_chip);
  crc_reg = alloc (sizeof (crc_reg_t));

  act_reg->crc_chip = install_chip (sim,
				    module,
				    & crc_chip_detail,
				    crc_reg);

  crc_init_ops (sim);

  act_reg->ram_exists [RAMADDR_CRC_BUFFER_WRITE] = true;
  act_reg->ram_wr_fcn [RAMADDR_CRC_BUFFER_WRITE] = & crc_write;
  act_reg->ram_rd_fcn [RAMADDR_CRC_BUFFER_WRITE] = NULL;

  act_reg->ram_exists [RAMADDR_CRC_BUFFER_READ] = true;
  act_reg->ram_wr_fcn [RAMADDR_CRC_BUFFER_READ] = NULL;
  act_reg->ram_rd_fcn [RAMADDR_CRC_BUFFER_READ] = & crc_read;

  return act_reg->crc_chip;
}
