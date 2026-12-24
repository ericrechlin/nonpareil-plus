/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Standard reflected CRC-32, using a 64-byte nibble table. */
#include <stddef.h>
unsigned lodepng_crc32(const unsigned char *data, size_t size) {
  static const unsigned table[16] = {
      0x0u,        0x1db71064u, 0x3b6e20c8u, 0x26d930acu,
      0x76dc4190u, 0x6b6b51f4u, 0x4db26158u, 0x5005713cu,
      0xedb88320u, 0xf00f9344u, 0xd6d6a3e8u, 0xcb61b38cu,
      0x9b64c2b0u, 0x86d3d2d4u, 0xa00ae278u, 0xbdbdf21cu};
  unsigned crc = 0xffffffffu;
  while (size--) {
    crc ^= *data++;
    crc = table[crc & 15] ^ (crc >> 4);
    crc = table[crc & 15] ^ (crc >> 4);
  }
  return ~crc;
}
