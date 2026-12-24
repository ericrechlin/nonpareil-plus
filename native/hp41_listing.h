/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_HP41_LISTING_H
#define NP_HP41_LISTING_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* Assemble the library's UTF-8 printer listing, including BYTES escapes. */
size_t np_hp41_assemble(const char *text, uint8_t *code, size_t capacity, char *error,
                        size_t error_size);
/* Program Memory accepts edited row numbers and distinguishes the permanent .END. */
size_t np_hp41_assemble_editor(const char *text, uint8_t *code, size_t capacity, char *error,
                               size_t error_size);
/* Newly allocated listing. Noncanonical encodings use the library's BYTES directive. */
char *np_hp41_disassemble(const uint8_t *code, size_t length);
size_t np_hp41_assemble_editor_lines(const char *text, uint8_t *code, size_t capacity, char *error,
                                     size_t size, int *source_lines);
/* Stored instruction bytes for one lossless editor mnemonic, without an implicit END. */
int np_hp41_encode_row(const char *mnemonic, uint8_t bytes[1024]);
const char *np_hp41_picker_name(size_t index);
#endif
