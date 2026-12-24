/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_PANAMATIK_H
#define NP_PANAMATIK_H
/* sim_t, chip_t and segment_bitmap_t come from proc_int.h and display.h. */

/* sim_init calls this for a Woodstock definition with arch_variant bit 7 set:
   the calculator gets Panamatik's Low Power board instead of the ACT. */
bool np_lp_install(sim_t *sim);
bool np_lp_present(sim_t *sim);
bool np_lp_asleep(sim_t *sim);
bool np_lp_powered(sim_t *sim);
/* The next simulator of this family starts with this board's clock.
   Its flash belongs to the individual calculator and its saved state. */
void np_lp_publish(sim_t *sim);
/* The board as it left the factory: programs, registers and settings gone. */
void np_lp_factory_reset(sim_t *sim);
/* False when a restored state does not fit this board. */
bool np_lp_state_valid(sim_t *sim);
/* A user keycode to the board's keyboard; false when the definition has no
   such key. */
bool np_lp_key(sim_t *sim, int key, bool down);
/* Power and slide switches to the board; false when the switch is unknown. */
bool np_lp_switch(sim_t *sim, unsigned sw, unsigned position);
/* Where the infrared diode's bytes go (the printer). */
void np_lp_transport(chip_t *chip, void (*send)(void *, uint8_t), void *ref);
/* The board's twelve digits in the display frame. */
bool np_lp_display(sim_t *sim, segment_bitmap_t *frame);
/* Copy the running board into an independent simulator for program readback. */
bool np_lp_copy_for_readback(sim_t *dest, sim_t *source);
/* The ACT's packed 56-bit words in the board's PIC RAM. */
uint64_t np_lp_act_ram(sim_t *sim, unsigned reg);
uint64_t np_lp_act_m(sim_t *sim, bool second);
/* State files: true when a register element still has its factory value, so
   the file need not list it (the restore starts from the factory image). */
bool np_lp_factory_value(sim_t *sim, chip_t *chip, int reg, int index, uint64_t value);
/* This session's copy of the board's flash (LP_FLASH_SIZE bytes), for tests
   and tools; NULL without a board. */
uint8_t *np_lp_flash(sim_t *sim);
/* The board itself (struct lp_board, lp_board.h), for tests; NULL without one. */
struct lp_board *np_lp_board(sim_t *sim);
/* Identity (FNV-1a) of the firmware and flash image the board runs. */
uint64_t np_lp_image_id(sim_t *sim);
/* Whether the board's firmware has calculator `type` in its menu: the Woodstock board's 0-16
   (its Woodstock, Spice, HP-67E and Classic calculators), the Spice board's 5-10. Each runs on
   the face that is open: the app never changes face for the firmware's calculator. */
bool np_lp_type_valid(sim_t *sim, uint64_t type);
/* The calculator the firmware runs now (it changes at once on the model menu), -1 without a
   board; the one this face is for (0-4 Woodstock, 5-10 Spice). */
int np_lp_running(sim_t *sim);
int np_lp_own_type(sim_t *sim);
/* Stock model identifier for the running ROM, or "" while its identity is unknown. */
const char *np_lp_active_model(sim_t *sim);
/* The shipped Woodstock image runs the 55E ROM without the optional HP-55
   RAM and PRGM-switch support. The remaining Classic ROMs never had programs. */
bool np_lp_hp55_without_ram(sim_t *sim);
/* Map a key from the running ROM's stock layout onto the board's face.
   The return value is the number of keys; for an HP-67E chord, press in order. */
unsigned np_lp_model_keys(sim_t *sim, int code, int keys[2]);
bool np_lp_program_mode(sim_t *sim);
void np_lp_run_slide(sim_t *sim, bool run);
bool np_lp_run_slide_right(sim_t *sim);
uint64_t np_lp_act_register(sim_t *sim, const char *name);
/* The model whose default face shows calculator `type` ("21" ... "38e"), NULL for the HP-67E
   and the Classics (11-16), which have none. */
const char *np_lp_face_model(unsigned type);
/* The default face a face dressed as calculator `type` takes its keys from (np_face_apply_guise),
   NULL for none (the Classics): np_lp_face_model's, and for the Woodstock board's HP-67E the
   HP-67's, its keys one row down (*row_shift 1) and A-E above the top row (*top_letters). */
const char *np_lp_guise_face(sim_t *sim, unsigned type, int *row_shift, const char **top_letters);
/* The firmware's own name for calculator `type`, from its flash, as its logo shows it:
   "HP-27E LP" (the Woodstock board), "HP-34E SLP" (the Spice board). */
bool np_lp_model_name(sim_t *sim, unsigned type, char *name, size_t size);
/* App-wide: keep every Panamatik board awake. The firmware's own Sleep mode flag stays off,
   so it never goes to sleep by itself; the divide key held, the menu and the power switch
   still put it to sleep. */
void np_lp_set_keep_awake(bool on);
bool np_lp_keep_awake(void);
/* App-wide: the supply voltage and temperature the boards measure (their voltage and
   temperature displays). Values out of range give the defaults, 3.00 V and 20 degrees. */
void np_lp_set_host_sensors(double volts, double celsius);

#endif
