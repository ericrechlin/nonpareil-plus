/*
Copyright 2023 Eric Smith <spacewar@gmail.com>
SPDX-License-Identifier: GPL-3.0-only

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License version 3 as
published by the Free Software Foundation.

Note that permission is NOT granted to redistribute and/or modify
this porogram under the terms of any other version, earlier or
later, of the GNU General Public License.

This program is distributed in the hope that it will be useful, but
WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
General Public License version 3 for more details.

You should have received a copy of the GNU General Public License
version 3 along with this program (in the file "gpl-3.0.txt"); if not,
see <https://www.gnu.org/licenses/>.
*/

#include <stdbool.h>
#include <stdint.h>

#include "symtab.h"
#include "util.h"
#include "asm.h"
#include "wasm.h"


void pseudo_check(addr_t addr)
{
  if (pass != PASS_FINAL)
  {
    emit(0);  // placeholder
    return;
  }

  // The check word is the value that makes the CRC of the whole quad,
  // this word included, come out at 0x078: what the Spice ROM self-test
  // (and rom_selftest_done in proc_woodstock.c) checks. This used to emit
  // the CRC of the quad with the word taken as 0, which is not that value:
  // the 1820-2162 CPU ROM (34C, 38C) then failed its self-test with
  // Error 9. The CRC is a 10-bit LFSR, so try every 10-bit value.
  addr_t base = addr & ~0x3ff;
  for (addr_t a = base; a < base + 0x400; a++)
  {
    if ((asm_memory[a] == 0xffff) && (a != addr))
    {
      fatal(2, "can't compute CRC because data at @%05o is undefined (@%06o)\n", a, asm_memory[a]);
    }
  }
  for (uint16_t word = 0; word < 0x400; word++)
  {
    uint16_t crc = 0x3ff;
    for (addr_t a = base; a < base + 0x400; a++)
    {
      uint16_t data = (a == addr) ? word : (asm_memory[a] & 0x03ff);
      for (int i = 0; i < 10; i++)
      {
	int b = crc & 1;
	crc >>= 1;
	if (b ^ (data & 1))
	  crc ^= 0x331;
	data >>= 1;
      }
    }
    if (crc == 0x078)
    {
      emit(word);
      return;
    }
  }
  fatal(2, "no check word at @%05o gives CRC 0x078\n", addr);
}
