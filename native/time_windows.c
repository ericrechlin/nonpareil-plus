/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "elapsed_time_us.h"
#include <stdint.h>
#include <windows.h>
static LARGE_INTEGER frequency;
bool elapsed_time_us_init(void) {
  return QueryPerformanceFrequency(&frequency) != 0;
}
uint64_t get_elapsed_time_us(void) {
  LARGE_INTEGER now;
  QueryPerformanceCounter(&now);
  /* Divide first: multiplying the uptime counter can overflow after days. */
  return (uint64_t)(now.QuadPart / frequency.QuadPart) * 1000000 +
         (uint64_t)((now.QuadPart % frequency.QuadPart) * 1000000 / frequency.QuadPart);
}
