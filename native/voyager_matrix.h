/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Where the HP-15C keeps its matrices, for the Nut RAM Editor and the Stack
 * and Registers screen.
 *   RAM 015 bytes 6..0: data base, then the end of matrices A..E.
 *   RAM 019 and 01A: rows and columns, one byte each, A-C and D-E.
 *   RAM 01A nibble 5: the RESULT matrix, A..E.
 * A matrix's elements are consecutive registers, row by row. */
#ifndef NP_VOYAGER_MATRIX_H
#define NP_VOYAGER_MATRIX_H
#include <stdbool.h>
#include <stdint.h>

/* end[0] is the end of the numbered data and end[m + 1] the end of matrix m
 * (exclusive). False unless the pointers make sense: pool is the lowest RAM
 * register, program the lowest program register or 0. */
static inline bool np_15c_bounds(uint64_t r15, unsigned pool, unsigned program, unsigned end[6]) {
  unsigned base = (unsigned)(r15 >> 48) & 255;
  for (int i = 0; i < 6; i++) {
    unsigned v = (unsigned)(r15 >> (8 * (5 - i))) & 255;
    end[i] = v ? v : 0x100; /* the end of RAM wraps to 00 */
  }
  bool valid = base >= pool && base <= end[0];
  for (int i = 0; i < 5; i++)
    valid = valid && end[i] <= end[i + 1];
  return valid && end[5] <= 0x100 && (!program || program >= end[5]);
}
static inline void np_15c_size(uint64_t r19, uint64_t r1a, int m, unsigned *rows, unsigned *cols) {
  unsigned both = (unsigned)((m < 3 ? r19 : r1a) >> (40 - 16 * (m % 3))) & 0xffff;
  *rows = both >> 8;
  *cols = both & 255;
}
/* The RESULT matrix, 0 (A) to 4 (E), or -1. */
static inline int np_15c_result(uint64_t r1a) {
  int m = (int)((r1a >> 20) & 15) - 10;
  return m >= 0 && m < 5 ? m : -1;
}
/* A matrix in LU form (the calculator shows "A--") keeps each row's pivot
 * index where a number has its exponent sign: 0-7 for a positive exponent,
 * 8-F for a negative one. A plain number has 0 or 9 there. */
static inline uint64_t np_15c_lu_element(uint64_t v) {
  unsigned sign = (unsigned)(v >> 8) & 15;
  return (v & ~(UINT64_C(15) << 8)) | ((uint64_t)(sign < 8 ? 0 : 9) << 8);
}
/* Whether the square matrix of two or more rows ending in last is in LU
 * form: the last row's pivot index is never zero. */
static inline bool np_15c_lu(unsigned rows, unsigned cols, uint64_t last) {
  unsigned sign = (unsigned)(last >> 8) & 15;
  return rows == cols && rows > 1 && sign != 0 && sign != 9;
}
#endif
