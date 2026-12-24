/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_PROGRAM_TRANSLATE_H
#define NP_PROGRAM_TRANSLATE_H
#include "program_loader.h"
#include <stdint.h>

/* Translate storable commands, with file step numbers mapped across merged
   and unmerged instructions. A refusal leaves the input listing intact. */
/* Phase-one PRTX bridge. Zero means no RAW bytes. A nonempty report
   identifies a refusal for a listing containing PRTX. */
#define NP_HP41_PRINT_BYTES (3 * NP_PROG_MAX_STEPS + 3)
#define NP_HP41_BRIDGE_BYTES 4096
#define NP_HP41_CAVEATS 1024
size_t np_program_translate_hp41(const np_program *program, np_app *app, const char *label,
                                uint8_t bytes[NP_HP41_BRIDGE_BYTES], int *registers,
                                char caveats[NP_HP41_CAVEATS], np_prog_report *report);
size_t np_program_translate_hp41_print(const np_program *program, np_app *a,
                                      uint8_t out[NP_HP41_PRINT_BYTES], int *registers,
                                      np_prog_report *report);

bool np_hp95c_label(const np_prog_step *step, char label[72]);
bool np_program_translate(np_program *program, const char *target, np_prog_report *report);
void np_program_translation_digest(const np_program *program, char hex[65]);
bool np_program_check_translation(const np_program *program, const char *target, np_prog_report *report);
/* Preserve the HP-25's implicit GTO 00 padding on a cleared HP-29C. */
void np_program_hp25_wrap(np_program *program);
bool np_program_has_shared_registers(const char *model);
bool np_program_check_registers(np_app *app, const np_program *program, np_prog_report *report);
#define NP_HP65_NUMBER_PROMPT 128
#define NP_HP65_RADIAN_HMS 32u
#define NP_HP65_RAW_START 64u
/* HP-65 to 67/97 translation with optional source-word liveness for the
   ROM audit. Supply at least program->count bytes for X/Y/Z/T/LAST X bits
   and the NP_HP65_NUMBER_PROMPT marker. Entry key bits map A–E from bit 0. */
bool np_program_translate_hp65(np_program *program, const char *target,
                               np_prog_report *report, uint8_t *stack_live_after, unsigned entry_keys);

/* Complete universal commands and the stored steps that encode them for
   MODEL. For alternate encodings, the first entry is the one translation
   selects. The visitor borrows the name and steps for the duration of
   the call. Return false to stop the visit. */
typedef bool (*np_program_command_visitor)(const char *name, const np_prog_step *steps,
                                          int count, void *context);
bool np_program_visit_commands(const char *model, np_program_command_visitor visit, void *context);

/* Decode an existing listing using merged instructions and canonical names.
   Unknown stored words are visited with a null name. */
bool np_program_visit_listing(const np_program *program, np_program_command_visitor visit,
                              void *context);

#endif
