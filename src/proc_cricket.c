/* Parts from proc_woodstock.c and proc_tmc1500.c, Copyright 2004-2010, 2022 Eric Smith <spacewar@gmail.com>
Copyright 2026 Nonpareil native port contributors
SPDX-License-Identifier: GPL-3.0-only

Cricket processor (HP-01 LED wristwatch calculator) — core and watch
hardware.  See proc_cricket.h for the provenance statement: semantics
follow Eric Smith's cricket definition (ncd/01/patent/01.def, from US
Patent 4,158,285) and were cross-checked against the publicly
distributed panamatik HP-01 emulator; none of its code is copied.

Nonpareil is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License version 3 as
published by the Free Software Foundation.  Note that permission is NOT
granted to redistribute or modify Nonpareil under the terms of any other
version, earlier or later, of the General Public License.

This program is distributed in the hope that it will be useful, but
WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
General Public License version 3 for more details.

You should have received a copy of the GNU General Public License
version 3 along with this program; if not, see
<https://www.gnu.org/licenses/>.
*/

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <time.h>

#include "arch.h"
#include "platform.h"
#include "util.h"
#include "display.h"
#include "keyboard.h"
#include "chip.h"
#include "calcdef.h"
#include "proc.h"
#include "proc_int.h"
#include "digit_ops.h"
#include "proc_cricket.h"
#include "sound.h"  // alarm/countdown beep
#include "elapsed_time_us.h"

#define W  CRICKET_WSIZE
#define G  CRICKET_GUARD
#define EX CRICKET_EXPSIZE

#define REG(x) (r->x)

// ---- time model ----------------------------------------------------
//
// Watch time flows with the host: watch_seconds() is the monotonic
// wall clock plus the user-settable offset written by atocl.  The
// stopwatch anchors to watch time so it also keeps running while the
// core sleeps, exactly like the hardware counters.

/* Watch-time policy: the HP-01 is a watch, so its time follows the
 * host's WALL clock plus the initial local timezone/user-set correction (clock_offset_us,
 * adjusted by atocl).  A restart therefore continues the time like a
 * real watch; no monotonic anchors are persisted.  Inside a process
 * the monotonic clock only serves the LED duty-timeout math. */
#ifdef MS_WINDOWS
#include <windows.h>
static double realtime_now (void)
{
  FILETIME ft;
  ULARGE_INTEGER u;
  GetSystemTimeAsFileTime (& ft);
  u.LowPart = ft.dwLowDateTime;
  u.HighPart = ft.dwHighDateTime;
  /* 100 ns ticks since 1601-01-01 -> Unix seconds */
  return (double) (u.QuadPart - 116444736000000000ULL) / 1e7;
}
#else
#include <time.h>
static double realtime_now (void)
{
  struct timespec ts;
  if (clock_gettime (CLOCK_REALTIME, & ts) != 0)
    return 0.0;
  return (double) ts.tv_sec + (double) ts.tv_nsec / 1e9;
}
#endif

static double host_now (void)
{
  return get_elapsed_time_us () / 1000000.0;
}

static double watch_seconds (sim_t *sim, cricket_cpu_reg_t *r)
{
  if (r->frozen_time)
    return r->frozen_base_seconds +
           (double) (sim->cycle_count - r->frozen_base_cycle) /
	       (double) CRICKET_IPS;
  return realtime_now () + r->clock_offset_us / 1000000.0;
}

/* whole watch seconds since 1970-01-01 local-independent; the
 * day/hour split uses days since 1900-01-01 like the watch */
static int64_t days_from_civil (int64_t y, int m, int d)
{
  /* Howard Hinnant's civil-from-days inverse */
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = (unsigned) (y - era * 400);
  const unsigned doy = (153u * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + (int64_t) doe - 719468;  /* days since 1970-01-01 */
}

static void civil_from_days (int64_t z, int *y, int *m, int *d)
{
  z += 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const unsigned doe = (unsigned) (z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int64_t yy = (int64_t) yoe + era * 400;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  *d = (int) (doy - (153 * mp + 2) / 5 + 1);
  *m = (int) (mp + (mp < 10 ? 3 : -9));
  *y = (int) (yy + (*m <= 2));
}

#define DAYS_1900_TO_1970 25567  /* days between 1900-01-01 and 1970-01-01 */

/* read the watch time into cl: HHMMSS (digits 0..5) and days since
 * 1900-01-01 (digits 6..11); returns days*24+hour for wakeup checks */
static int write_clock (cricket_cpu_reg_t *r, int64_t second)
{
  int64_t days = second / 86400;
  int64_t rem = second % 86400;
  if (rem < 0) { rem += 86400; days--; }
  int hour = (int) (rem / 3600), minute = (int) ((rem / 60) % 60),
      sec = (int) (rem % 60);
  int t[3] = { sec, minute, hour };
  for (int i = 0; i < 3; i++)
    {
      REG (cl) [2 * i] = t [i] % 10;
      REG (cl) [2 * i + 1] = t [i] / 10;
    }
  int64_t rest = days + DAYS_1900_TO_1970;
  if (rest < 0)
    rest = 0;
  for (int i = 6; i < 12; i++)
    {
      REG (cl) [i] = (digit_t) (rest % 10);
      rest /= 10;
    }
  return (int) ((days + DAYS_1900_TO_1970) * 24 + hour);
}

/* cl -> whole seconds since 1970-01-01 (fields may carry overflow,
 * which the firmware uses while setting; normalize like the emulator:
 * build the civil date, then add H/M/S as-is) */
static int64_t read_clock (const cricket_cpu_reg_t *r)
{
  int64_t days = 0;
  for (int i = 11; i >= 6; i--)
    days = days * 10 + (REG (cl) [i] % 10);
  int64_t hour = 0, minute = 0, sec = 0;
  for (int i = 5; i >= 4; i--) hour = hour * 10 + REG (cl) [i] % 10;
  for (int i = 3; i >= 2; i--) minute = minute * 10 + REG (cl) [i] % 10;
  for (int i = 1; i >= 0; i--) sec = sec * 10 + REG (cl) [i] % 10;
  int64_t unix_days = days - DAYS_1900_TO_1970;
  int64_t base = unix_days * 86400;
  /* allow hour/min/sec overflow to roll into the next day naturally */
  return base + hour * 3600 + minute * 60 + sec;
}

/* stopwatch: sw digits 0..7 = HH MM SS CC with sexagesimal carries */
static int64_t stopwatch_value (const cricket_cpu_reg_t *r)
{
  int64_t t = 0, k = 1;
  for (int i = 0; i < 8; i++)
    {
      t += REG (sw) [i] * k;
      k *= (i == 3 || i == 5) ? 6 : 10;
    }
  return t;
}

static void write_stopwatch (cricket_cpu_reg_t *r, int64_t value)
{
  int64_t t = value % (100LL * 3600 * 100);  /* 99:59:59.99 max */
  if (t < 0)
    t = 0;
  for (int i = 0; i < 8; i++)
    {
      int k = (i == 3 || i == 5) ? 6 : 10;
      REG (sw) [i] = (digit_t) (t % k);
      t /= k;
    }
}

// ---- display decode -------------------------------------------------

static void cricket_display_scan (sim_t *sim)
{
  cricket_cpu_reg_t *r = get_chip_data (sim->first_chip);

  for (int i = 0; i < CRICKET_DISPLAY_CELLS; i++)
    {
      int digit = 11 - i;                 /* dsp[11] leftmost */
      segment_bitmap_t segs = 0;
      int code = REG (dsp) [digit] & 0x0f;
      bool lit = r->display_on &&
	         (host_now () < r->display_until ||
                  (r->stopwatch_keeps_display && r->c[11] == 2));
      if (r->blink)
	{
	  int phase = (int) (host_now () * 4.0);
	  lit = lit && (phase % 2 == 0);
	}
      if (!lit || code >= 0x0f || code == CRICKET_CELL_BLANK1)
	segs = 0;
      else
	{
	  static const segment_bitmap_t digit_segs [10] = {
	    0x3f, 0x06, 0x5b, 0x4f, 0x66,
	    0x6d, 0x7d, 0x07, 0x7f, 0x6f
	  };
	  if (code <= 9)
	    segs = digit_segs [code];
	  else if (code == CRICKET_CELL_MPOINTS)
            segs = SEGMENTS_PERIOD | 0x40;
          else if (code == CRICKET_CELL_POINT)
	    segs = SEGMENTS_PERIOD;
	  else if (code == CRICKET_CELL_MINUS || code == CRICKET_CELL_MPOINTS)
	    segs |= 0x40;
	  else if (code == CRICKET_CELL_COLON)
	    segs = SEGMENTS_COLON;
	}
      if (segs != sim->display_segments [i])
	{
	  sim->display_segments [i] = segs;
	  sim->display_changed = true;
	}
    }

  if (sim->display_changed)
    {
      sim_send_display_update_to_gui (sim);
      sim->display_changed = false;
    }
}

/* alarm and countdown-expired beep through the shared audio API;
 * counted so acceptance tests observe the event exactly */
static void cricket_beep (sim_t *sim)
{
  cricket_cpu_reg_t *r = get_chip_data (sim->first_chip);
  if (r->beep_count != 0xffffffffu)
    r->beep_count++;
  /* HP-01 Owner's Guide: the alarm buzzer sounds for 2.5 seconds
   * (the modern repair-kit replacement hardware beeps ~5 s; that is
   * not the original specification and is deliberately not used) */
  synth_sound (4000.0, 0.4, 2.5,
	       squarewave_waveform_table,
	       squarewave_waveform_table_length);
}

// ---- field / register helpers ---------------------------------------

static void set_field (cricket_cpu_reg_t *r)
{
  const int w = W, e = EX;
  switch ((REG (opcode) >> 2) & 7)
    {
    case 0:  REG (first) = REG (p);    REG (last) = REG (p);    break;  /* p  */
    case 1:  REG (first) = e;          REG (last) = w - 2;      break;  /* m  */
    case 2:  REG (first) = 0;          REG (last) = e - 1;      break;  /* x  */
    case 3:  REG (first) = 0;          REG (last) = w - 1;      break;  /* w  */
    case 4:  REG (first) = 0;          REG (last) = REG (p);    break;  /* wp */
    case 5:  REG (first) = e;          REG (last) = w - 1;      break;  /* ms */
    case 6:  REG (first) = e - 1;      REG (last) = e - 1;      break;  /* xs */
    default: REG (first) = w - 1;      REG (last) = w - 1;      break;  /* s  */
    }
}

static void cr_zero (cricket_cpu_reg_t *r, digit_t *d)
{
  for (int i = REG (first); i <= REG (last); i++)
    d [i] = 0;
}

static void cr_copy (cricket_cpu_reg_t *r, const digit_t *s, digit_t *d)
{
  for (int i = REG (first); i <= REG (last); i++)
    d [i] = s [i];
}

static void cr_exch (cricket_cpu_reg_t *r, digit_t *x, digit_t *w)
{
  for (int i = REG (first); i <= REG (last); i++)
    {
      digit_t t = x [i];
      x [i] = w [i];
      w [i] = t;
    }
}

/* dest = dest + src + carry, decimal */
static void cr_add (cricket_cpu_reg_t *r, digit_t *d, const digit_t *s)
{
  for (int i = REG (first); i <= REG (last); i++)
    {
      int res = d [i] + (s ? s [i] : 0) + (REG (carry) ? 1 : 0);
      if (res >= 10) { res -= 10; REG (carry) = true; }
      else REG (carry) = false;
      d [i] = (digit_t) res;
    }
}

static void cr_inc (cricket_cpu_reg_t *r, digit_t *d)
{
  REG (carry) = true;
  cr_add (r, d, NULL);
}

/* dest = s1 - s2 - carry; dest NULL for comparisons */
static void cr_sub (cricket_cpu_reg_t *r, digit_t *d, const digit_t *s1,
		     const digit_t *s2)
{
  for (int i = REG (first); i <= REG (last); i++)
    {
      int diff = (s1 ? s1 [i] : 0) - (s2 ? s2 [i] : 0) -
	         (REG (carry) ? 1 : 0);
      if (diff < 0) { diff += 10; REG (carry) = true; }
      else REG (carry) = false;
      if (d)
	d [i] = (digit_t) diff;
    }
}

static void cr_test_equal (cricket_cpu_reg_t *r, const digit_t *s)
{
  REG (carry) = true;   /* carry set when the field is zero */
  for (int i = REG (first); i <= REG (last); i++)
    if (s [i]) { REG (carry) = false; break; }
}

static void cr_test_nonequal (cricket_cpu_reg_t *r, const digit_t *s)
{
  REG (carry) = false;  /* carry set when the field is nonzero */
  for (int i = REG (first); i <= REG (last); i++)
    if (s [i]) { REG (carry) = true; break; }
}

// ---- arithmetic class -----------------------------------------------

static void op_arith (sim_t *sim, int opcode)
{
  cricket_cpu_reg_t *r = get_chip_data (sim->first_chip);
  digit_t *a = REG (a), *b = REG (b), *c = REG (c);
  (void) opcode;
  set_field (r);
  REG (carry) = false;
  switch (REG (opcode) >> 5)
    {
    case 0x00: cr_test_nonequal (r, c); break;              /* if c[f] = 0  */
    case 0x01: cr_zero (r, c); break;                       /* 0 -> c[f]    */
    case 0x02: cr_inc (r, c); break;                        /* c + 1 -> c   */
    case 0x03: REG (carry) = true; cr_sub (r, c, c, NULL); break;
    case 0x04: cr_test_equal (r, c); break;                 /* if c[f] # 0  */
    case 0x05: cr_add (r, c, c); break;                     /* c + c -> c   */
    case 0x06: cr_sub (r, c, NULL, c); break;               /* 0 - c -> c   */
    case 0x07: REG (carry) = true; cr_sub (r, c, NULL, c); break;
    case 0x08: cr_exch (r, a, c); break;                    /* a exch c     */
    case 0x09: cr_copy (r, c, a); break;                    /* c -> a       */
    case 0x0a: cr_add (r, a, c); break;                     /* a + c -> a   */
    case 0x0b: cr_sub (r, a, a, c); break;                  /* a - c -> a   */
    case 0x0c: cr_sub (r, NULL, a, c); break;               /* if a >= c    */
    case 0x0d: cr_test_equal (r, a); break;                 /* if a[f] # 0  */
    case 0x0e: cr_add (r, c, a); break;                     /* a + c -> c   */
    case 0x0f: cr_sub (r, c, a, c); break;                  /* a - c -> c   */
    case 0x10: cr_sub (r, NULL, a, b); break;               /* if a >= b    */
    case 0x11: cr_zero (r, a); break;                       /* 0 -> a       */
    case 0x12: cr_inc (r, a); break;                        /* a + 1 -> a   */
    case 0x13: REG (carry) = true; cr_sub (r, a, a, NULL); break;
    case 0x14: cr_copy (r, a, b); break;                    /* a -> b       */
    case 0x15: cr_exch (r, a, b); break;                    /* a exch b     */
    case 0x16: cr_add (r, a, b); break;                     /* a + b -> a   */
    case 0x17: cr_sub (r, a, a, b); break;                  /* a - b -> a   */
    case 0x18: cr_zero (r, b); break;                       /* 0 -> b       */
    case 0x19: cr_test_nonequal (r, b); break;              /* if b[f] = 0  */
    case 0x1a: cr_copy (r, b, c); break;                    /* b -> c       */
    case 0x1b: cr_exch (r, b, c); break;                    /* b exch c     */
    case 0x1c: /* shift right a[f] */
      for (int i = REG (first); i <= REG (last); i++)
	a [i] = (i == REG (last)) ? 0 : a [i + 1];
      break;
    case 0x1d: /* shift left a[f] */
      for (int i = REG (last); i >= REG (first); i--)
	a [i] = (i == REG (first)) ? 0 : a [i - 1];
      break;
    case 0x1e: /* shift right b[f] */
      for (int i = REG (first); i <= REG (last); i++)
	b [i] = (i == REG (last)) ? 0 : b [i + 1];
      break;
    default:   /* shift right c[f] */
      for (int i = REG (first); i <= REG (last); i++)
	c [i] = (i == REG (last)) ? 0 : c [i + 1];
      break;
    }
}

// ---- pointer maps ----------------------------------------------------

static const int p_set_map [16] =
  { -1, 11, 8, 0, 5, -1, 9, 1, 4, 2, -1, 3, 7, 6, 10, -1 };

static const int p_test_map [16] =
  { 1, 11, 8, 0, 5, -1, 9, -1, 4, 2, -1, 3, 7, 6, 10, -1 };

static void op_dec_p (cricket_cpu_reg_t *r)
{
  REG (p) = REG (p) == 0 ? W - 1 : REG (p) - 1;
}

static void op_inc_p (cricket_cpu_reg_t *r)
{
  REG (p)++;
  if (REG (p) >= W)
    REG (p) = 0;
}

// ---- hardware register operations (opcode column 15) ----------------

static void full (const digit_t *src, digit_t *dest)
{
  memcpy (dest, src, W);
}

/* minutes+seconds only; the firmware supplies the hours (12/24 h) */
static void clock_to_display (cricket_cpu_reg_t *r)
{
  REG (dsp) [4] = REG (cl) [0];
  REG (dsp) [5] = REG (cl) [1];
  REG (dsp) [7] = REG (cl) [2];
  REG (dsp) [8] = REG (cl) [3];
}

/* under one hour MM:SS.CC, otherwise HH:MM:SS */
static void stopwatch_to_display (cricket_cpu_reg_t *r)
{
  int k = ((REG (sw) [6] | REG (sw) [7])) == 0 ? 0 : 2;
  int j = 3;
  for (int i = 0; i < 6; i++)
    {
      REG (dsp) [j] = REG (sw) [i + k];
      j++;
      if (i & 1)
	j++;
    }
}

static void alarm_to_display (cricket_cpu_reg_t *r)
{
  if (REG (alarm_active))
    REG (dsp) [3] = (REG (dsp) [3] == CRICKET_CELL_POINT) ?
		      CRICKET_CELL_MPOINTS : CRICKET_CELL_MINUS;
  REG (dsp) [4] = REG (al) [0];
  REG (dsp) [5] = REG (al) [1];
  REG (dsp) [7] = REG (al) [2];
  REG (dsp) [8] = REG (al) [3];
}

static void refresh_stopwatch (sim_t *sim, cricket_cpu_reg_t *r)
{
  if (! REG (sw_started))
    return;
  int64_t elapsed =
    (int64_t) ((watch_seconds (sim, r) - REG (sw_anchor)) * 100.0);
  if (elapsed < 0)
    elapsed = 0;   /* host clock stepped back: hold */
  int64_t t = REG (sw_decrement) ? REG (sw_base) - elapsed
			         : REG (sw_base) + elapsed;
  if (REG (sw_decrement) && t <= 0)
    {
      /* Even after a pause, count up from the deadline itself. */
      REG (sw_decrement) = false;
      REG (sw_anchor) += REG (sw_base) / 100.0;
      REG (sw_base) = 0;
      t = -t;
      cricket_beep (sim);
    }
  /* Original Owner's Guide p.25: running stopwatch wraps at 24h;
     a preset countdown may still start anywhere below 100h. */
  if (!r->sw_decrement) t %= 24LL * 3600 * 100;
  write_stopwatch (r, t);
}

static void op_hardware (sim_t *sim, int row)
{
  cricket_cpu_reg_t *r = get_chip_data (sim->first_chip);
  switch (row)
    {
    case 0:  full (REG (cl), REG (a)); break;                       /* cltoa   */
    case 1: /* atoclrs resets the fraction; atocl preserves it. */
    case 2:
      {
        double before = watch_seconds (sim, r);
        full (REG (a), REG (cl));
        double target = (double) read_clock (r);
        if (row == 2)
          target += before - floor (before);
        if (r->frozen_time)
          {
            r->frozen_base_seconds = target;
            r->frozen_base_cycle = sim->cycle_count;
          }
        else
          r->clock_offset_us = (int64_t) ((target - realtime_now ()) * 1000000.0);
        /* Setting the clock must not change elapsed stopwatch time. */
        if (r->sw_started)
          r->sw_anchor += target - before;
        r->last_second = (int64_t) floor (target);
        r->clock_initialized = true;
        r->last_hour = write_clock (r, r->last_second);
      }
      break;
    case 3:  write_clock (r, (int64_t) floor (watch_seconds (sim, r)));
             clock_to_display (r); break;                           /* cltodsp */
    case 4:  full (REG (a), REG (al)); REG (alarm_active) = ! REG (alarm_active); break;
    case 5:  refresh_stopwatch (sim, r); full (REG (sw), REG (a)); break;/* swtoa   */
    case 6:  full (REG (a), REG (sw));
             REG (sw_base) = stopwatch_value (r);
             if (REG (sw_started))
	       REG (sw_anchor) = watch_seconds (sim, r);
             break;                                                 /* atosw  */
    case 7:  refresh_stopwatch (sim, r); stopwatch_to_display (r); break;/* swtodsp */
    case 8:  REG (sw_decrement) = true; break;                      /* swdec  */
    case 9:  alarm_to_display (r); break;                           /* altodsp */
    case 10: REG (sw_decrement) = false; break;                     /* swinc  */
    case 11: full (REG (a), REG (dsp)); break;                      /* atodsp */
    case 12: full (REG (al), REG (a)); break;                       /* altoa  */
    case 13: REG (sw_base) = stopwatch_value (r);
             REG (sw_anchor) = watch_seconds (sim, r);
             REG (sw_started) = true; break;                        /* swstrt */
    case 14: refresh_stopwatch (sim, r);
             REG (sw_started) = false; REG (sw_anchor) = -1.0; break; /* swstop */
    default: REG (alarm_active) = ! REG (alarm_active); break;      /* altog  */
    }
}

// ---- special class ---------------------------------------------------

static void op_special (sim_t *sim, int opcode)
{
  cricket_cpu_reg_t *r = get_chip_data (sim->first_chip);
  int row = REG (op6);
  uint16_t mask = (uint16_t) (1 << row);

  switch ((opcode >> 2) & 15)
    {
    case 1:  REG (s) |= mask; break;                    /* 1 -> s n       */
    case 3:  if (p_set_map [row] >= 0) REG (p) = p_set_map [row]; break;
    case 4:
      switch (row)
	{
	case 0: REG (s) &= 0xff00; break;                /* clear s 0..7   */
	case 1: REG (s) &= 0x00ff; break;                /* clear s 8..15  */
	case 2: REG (pc) = (uint16_t) ((REG (rom_page) << 8) | REG (key_buf)); break;
	case 3: op_inc_p (r); break;
	case 4: op_dec_p (r); break;
	case 5: /* return */
	  REG (sp) = (REG (sp) + 1) & 1;
#ifdef NP_NATIVE
	  if (sim->record) sim->record->pending.flow = SIM_FLOW_RETURN;
#endif
	  REG (pc) = REG (stack) [REG (sp)];
	  REG (rom_page) = (uint8_t) (REG (pc) >> 8);
	  break;
	case 6: REG (sleeping) = true; break;            /* sleep          */
	}
      break;
    case 5:  REG (carry) = (REG (s) & mask) != 0; break; /* if s n = 0 (carry on clear) */
    case 6:  /* load constant: a[p] = n, then p - 1 */
      if (REG (p) < W)
	REG (a) [REG (p)] = (digit_t) row;
      op_dec_p (r);
      break;
    case 7:
      switch (row)
	{
	case 0:  /* clear registers */
	  for (int i = 0; i < W; i++)
	    REG (a) [i] = REG (b) [i] = REG (c) [i] = REG (d) [i] = 0;
	  break;
	case 1:  /* c exchange d */
	  for (int i = 0; i < W; i++)
	    {
	      digit_t t = REG (c) [i];
	      REG (c) [i] = REG (d) [i];
	      REG (d) [i] = t;
	    }
	  break;
	case 2:  full (REG (m), REG (c)); break;
	case 3:  full (REG (d), REG (c)); break;
	case 4:  full (REG (c), REG (m)); break;
	case 7:  REG (display_on) = true; break;
	case 8:  REG (display_on) = false; REG (blink) = false; break;
	case 9:  REG (blink) = true; break;
	case 10: REG (a) [REG (p)] = REG (f); break;
	case 11: REG (f) = (uint8_t) REG (a) [REG (p)]; break;
	case 12: REG (scwp) = true; break;
	case 13: REG (scwp) = false; break;
	case 15: full (REG (dsp), REG (a)); break;
	}
      break;
    case 8:  /* select rom n */
      if (row < CRICKET_MAX_PAGE)
	{
	  REG (rom_page) = (uint8_t) row;
	  REG (pc) = (uint16_t) ((REG (rom_page) << 8) | (REG (pc) & 0xff));
	}
      break;
    case 9:  REG (s) &= (uint16_t) ~mask; break;        /* 0 -> s n       */
    case 11: REG (carry) = p_test_map [row] >= 0 &&
			  REG (p) == p_test_map [row]; break; /* if p # n */
    case 13: REG (rom_page) = (uint8_t) row; break;     /* delayed select */
    case 15: op_hardware (sim, row); break;
    default: break;                                     /* nop / reserved */
    }
}

static void op_jsb (sim_t *sim, int opcode)
{
  cricket_cpu_reg_t *r = get_chip_data (sim->first_chip);
#ifdef NP_NATIVE
  if (sim->record) sim->record->pending.flow = SIM_FLOW_CALL;
#endif
  REG (stack) [REG (sp)] = REG (pc);
  REG (sp) = (REG (sp) + 1) & 1;
  REG (pc) = (uint16_t) ((REG (rom_page) << 8) | (opcode >> 2));
}

static void op_goto (sim_t *sim, int opcode)
{
  cricket_cpu_reg_t *r = get_chip_data (sim->first_chip);
  if (! REG (prev_carry))
    REG (pc) = (uint16_t) ((REG (rom_page) << 8) | (opcode >> 2));
}

// ---- per-instruction hardware update ---------------------------------

/* The last occurrence of the daily alarm must lie in (previous, now].
   A pause can skip its exact second, even across midnight. */
static bool alarm_due (const cricket_cpu_reg_t *r, int64_t previous, int64_t now)
{
  for (int i = 0; i < 6; i++)
    if (r->al[i] > 9)
      return false;
  int hour = 10 * r->al[5] + r->al[4];
  int minute = 10 * r->al[3] + r->al[2];
  int second = 10 * r->al[1] + r->al[0];
  if (hour >= 24 || minute >= 60 || second >= 60)
    return false;
  int64_t since = (now - (hour * 3600 + minute * 60 + second)) % 86400;
  if (since < 0)
    since += 86400;
  return now - since > previous;
}

/* runs every cycle: keeps the clock, wakeup, alarm compare and
 * stopwatch live even while the core sleeps */
static void cricket_update_hardware (sim_t *sim)
{
  cricket_cpu_reg_t *r = get_chip_data (sim->first_chip);

  if (REG (clock_initialized))
    {
      int64_t second = (int64_t) floor (watch_seconds (sim, r));
      if (second != REG (last_second))
	{
	  /* On the first sample after setting a test clock or restoring a
	     watch there is no earlier sample to compare. */
	  int64_t previous = REG (last_hour) == -1 ? second - 1 : REG (last_second);
	  REG (last_second) = second;
	  /* keep the serialized frozen origin current so a state save
           mid-run resumes from this second, not the original freeze */
	  if (REG (frozen_time))
	    REG (frozen_start_us) = (int64_t) (second * 1000000.0);
	  int hour = write_clock (r, second);
	  if (hour != REG (last_hour))
	    {
	      REG (last_hour) = hour;
	      REG (wakeup_pending) = true;   /* hour rollover: WAKEUP */
	    }
	  if (REG (scwp))
	    REG (wakeup_pending) = true;    /* armed: WAKEUP every second */
	  if (REG (c) [11] == 3)
	    clock_to_display (r);           /* clock displayed: refresh */
	  if (REG (alarm_active) && alarm_due (r, previous, second))
	    {
	      REG (alarm_active) = false;
#ifdef NP_NATIVE
	      sim_debug_event(sim, SIM_WATCH_ALARM);
#endif
	      cricket_beep (sim);
	    }
	}
    }

  if (REG (sw_started))
    {
      refresh_stopwatch (sim, r);
      if (REG (c) [11] == 2)
	stopwatch_to_display (r);
    }

  if (REG (sleeping) && REG (wakeup_pending))
    {
      REG (wakeup_pending) = false;
#ifdef NP_NATIVE
      sim_debug_event(sim, SIM_WATCH_WAKE);
#endif
      REG (sleeping) = false;
      REG (key_buf) = CRICKET_WAKEUP_KEY;
    }
}

void cricket_set_frozen_clock (sim_t *sim, double seconds)
{
  if (!sim || !sim->first_chip ||
      calcdef_get_arch (sim_get_calcdef (sim)) != ARCH_CRICKET ||
      !isfinite (seconds) || seconds > 80000000000.0)
    return;
  cricket_cpu_reg_t *r = get_chip_data (sim->first_chip);
  if (seconds < 0)
    {
      if (!r->frozen_time) return;
      r->frozen_time = false;
      /* re-anchor the host clock to the frozen watch time so the
         transition is seamless */
      r->clock_offset_us =
	(int64_t) (((r->frozen_base_seconds +
		     (double) (sim->cycle_count - r->frozen_base_cycle) /
			 CRICKET_IPS) - realtime_now ()) * 1000000.0);
      r->last_second = 0;
      r->last_hour = -1;
      return;
    }
  r->frozen_time = true;
  r->frozen_base_seconds = seconds;
  r->frozen_base_cycle = sim->cycle_count;
  r->frozen_start_us = (int64_t) (seconds * 1000000.0);
  r->last_second = -1;
  r->last_hour = -1;
}

// ---- execution --------------------------------------------------------

static void bad_op (sim_t *sim, int opcode)
{
  cricket_cpu_reg_t *cpu_reg = get_chip_data (sim->first_chip);
  printf ("illegal opcode %04o at %04o\n", opcode, cpu_reg->prev_pc);
}

static void init_ops (cricket_cpu_reg_t *cpu_reg)
{
  for (int i = 0; i < 1024; i++)
    cpu_reg->op_fcn [i] = bad_op;
  /* classes are decoded live; op_fcn routes by low two bits */
}

static bool cricket_execute_instruction (sim_t *sim)
{
  cricket_cpu_reg_t *r = get_chip_data (sim->first_chip);

  cricket_update_hardware (sim);

  if (REG (sleeping))
    {
      cricket_display_scan (sim);
#ifdef NP_NATIVE
      if (sim->record && sim->record->profiling) sim->record->sleep_ticks++;
#endif
      sim->cycle_count++;
      return true;
    }

#ifdef NP_NATIVE
  if (sim->instruction_hook) sim->instruction_hook(sim, sim->instruction_hook_ref);
#endif
  REG (prev_pc) = REG (pc);
  uint16_t opcode = REG (rom) [REG (pc) & (CRICKET_ROM_SIZE - 1)];

#ifdef NP_NATIVE
  if (sim->record) sim_record_fetch(sim, true, 0, REG (pc), opcode);
#endif
  /* debounce idiom: sleep followed by "p = 5" must not sleep */
  if (opcode == 00620 &&
      REG (rom) [(REG (pc) + 1) & (CRICKET_ROM_SIZE - 1)] == 00414)
    opcode = 0;

  REG (opcode) = opcode;
  REG (op6) = opcode >> 6;
  REG (prev_carry) = REG (carry);
  REG (carry) = false;
  REG (pc) = (uint16_t) ((REG (pc) + 1) & (CRICKET_ROM_SIZE - 1));
  if ((REG (pc) & 0xff) == 0)
    REG (rom_page) = (uint8_t) (REG (pc) >> 8);

  switch (opcode & 3)
    {
    case 0: op_special (sim, opcode); break;
    case 1: op_jsb (sim, opcode); break;
    case 2: op_arith (sim, opcode); break;
    default: op_goto (sim, opcode); break;
    }

  cricket_display_scan (sim);
  sim->cycle_count++;
#ifdef NP_NATIVE
  if (sim->record) sim_record_retire(sim, REG (pc));
#endif
  return true;
}

// ---- keyboard ---------------------------------------------------------

static void cricket_key_event (sim_t *sim, int keycode, bool state)
{
  cricket_cpu_reg_t *r = get_chip_data (sim->first_chip);

  if (state)
    {
      REG (display_until) = host_now () +
	(keycode == CRICKET_KEY_TIME ? CRICKET_DISPLAY_TIMEOUT_TIME
				     : CRICKET_DISPLAY_TIMEOUT);
      REG (stopwatch_keeps_display) =
	keycode == CRICKET_KEY_STOPWATCH || keycode == CRICKET_KEY_READ;
      if (REG (patent_rom))
	REG (s) |= 1;      /* prototype firmware: s0 follows the key */
      REG (key_buf) = (uint8_t) keycode;
#ifdef NP_NATIVE
      if (REG (sleeping)) sim_debug_event(sim, SIM_WATCH_WAKE);
#endif
      REG (sleeping) = false;
    }
  else if (REG (patent_rom))
    REG (s) &= (uint16_t) ~1;
}

// ---- ROM access --------------------------------------------------------

static bool cricket_read_rom (sim_t *sim, bank_t bank, addr_t addr,
			      rom_word_t *val)
{
  cricket_cpu_reg_t *r = get_chip_data (sim->first_chip);
  if (bank != 0 || addr >= CRICKET_ROM_SIZE)
    return false;
  if (! REG (rom_exists) [addr])
    return false;
  *val = REG (rom) [addr];
  return true;
}

static bool cricket_write_rom (sim_t *sim, bank_t bank, addr_t addr,
			       rom_word_t *val)
{
  cricket_cpu_reg_t *r = get_chip_data (sim->first_chip);
  if (!val || *val > 1023 || bank != 0 || addr >= CRICKET_ROM_SIZE)
    return false;
  REG (rom_exists) [addr] = true;
  REG (rom) [addr] = *val;
  return true;
}

static bank_t cricket_get_max_rom_bank (sim_t *sim) { return CRICKET_MAX_BANK; }
static int cricket_get_rom_page_size (sim_t *sim) { return CRICKET_PAGE_SIZE; }
static int cricket_get_max_rom_addr (sim_t *sim) { return CRICKET_ROM_SIZE; }

static bool cricket_get_page_info (sim_t           *sim,
				   bank_t           bank,
				   uint8_t          page,
				   plugin_module_t **module,
				   bool            *ram,
				   bool            *write_enable)
{
  cricket_cpu_reg_t *r = get_chip_data (sim->first_chip);
  if (bank != 0 || page >= CRICKET_MAX_PAGE)
    return false;
  addr_t base = (addr_t) page * CRICKET_PAGE_SIZE;
  for (int i = 0; i < CRICKET_PAGE_SIZE; i++)
    if (REG (rom_exists) [base + i])
      {
	/* the HP-01 has no writable pages and no module owner */
	if (module)
	  *module = NULL;
	if (ram)
	  *ram = false;
	if (write_enable)
	  *write_enable = false;
	return true;
      }
  return false;
}

/* no data RAM: a zero address space keeps the state writer's RAM
 * loop empty and the debugger honest (also removes the NULL-dispatch
 * crash in np_state_save's RAM section) */
static int cricket_get_max_ram_addr (sim_t *sim)
{
  (void) sim;
  return 0;
}

// ---- chip lifecycle -----------------------------------------------------

static void cricket_reset (sim_t *sim)
{
  cricket_cpu_reg_t *r = get_chip_data (sim->first_chip);
  int64_t saved_offset = r->clock_offset_us;
  double saved_time = watch_seconds (sim, r);
  bool was_frozen = r->frozen_time;

  REG (carry) = REG (prev_carry) = REG (display_on) = false;
  REG (sleeping) = REG (blink) = REG (scwp) = false;
  REG (sw_decrement) = REG (sw_started) = REG (alarm_active) = false;
  REG (rom_page) = 0;
  REG (sp) = 0;
  REG (key_buf) = 0;
  REG (pc) = 0;
  REG (p) = 0;
  REG (s) = 0;
  REG (f) = 0;
  REG (stack) [0] = REG (stack) [1] = 0;
  for (int i = 0; i < W; i++)
    REG (a) [i] = REG (b) [i] = REG (c) [i] = REG (d) [i] = 0;
  memset (REG (m), 0, sizeof REG (m));
  memset (REG (dsp), 0, sizeof REG (dsp));
  memset (REG (sw), 0, sizeof REG (sw));
  memset (REG (al), 0, sizeof REG (al));
  REG (sw_base) = 0;
  REG (sw_anchor) = -1.0;
  REG (wakeup_pending) = false;
  REG (display_until) = host_now () + CRICKET_DISPLAY_TIMEOUT;
  REG (stopwatch_keeps_display) = false;
  REG (clock_initialized) = false;

  if (!r->rom_exists[0]) return; /* ROMs are installed after new_processor. */

  /* run the firmware power-on code until it first sleeps */
  for (int count = 0; ! REG (sleeping) && count < 200000; count++)
    cricket_execute_instruction (sim);

  /* Firmware initialization clears its clock registers. Cold launch uses
     the host time; subsequent CPU resets preserve the user's watch clock. */
  r->clock_offset_us = saved_offset;
  r->frozen_time = was_frozen;
  if (was_frozen) {
    r->frozen_base_seconds = saved_time;
    r->frozen_base_cycle = sim->cycle_count;
  }
  r->clock_initialized = true;
  r->last_second = (int64_t) floor (watch_seconds (sim, r));
  r->last_hour = write_clock (r, r->last_second);
}

#define WR(name, field, bits, radix, get, set, arg) \
    {{ name, bits, 1, radix }, offsetof (cricket_cpu_reg_t, field), \
      FIELD_SIZE_OF (cricket_cpu_reg_t, field), get, set, arg }
#define WRD(name, field, digits) \
    { { name, digits * 4, 1, 16 }, offsetof (cricket_cpu_reg_t, field), \
      FIELD_SIZE_OF (cricket_cpu_reg_t, field), get_digits, set_digits, digits }
#define WRA(name, field, bits, radix, get, set, arg, array) \
    { { name, bits, array, radix }, offsetof (cricket_cpu_reg_t, field[0]), \
      FIELD_SIZE_OF (cricket_cpu_reg_t, field[0]), get, set, arg }

static reg_detail_t cricket_cpu_reg_detail [] =
{
  WRD ("a",   a,   W),
  WRD ("b",   b,   W),
  WRD ("c",   c,   W),
  WRD ("d",   d,   W),
  WRD ("m",   m,   W),
  WRD ("dsp", dsp, W),
  WRD ("cl",  cl,  W),
  WRD ("sw",  sw,  W),
  WRD ("al",  al,  W),
  WR  ("s",  s,  16, 2,  NULL, NULL, 0),
  WR  ("p",  p,   4, 10, NULL, NULL, 0),
  WR  ("f",  f,   4, 16, NULL, NULL, 0),
  WR  ("pc", pc, 12,  8, NULL, NULL, 0),
  WR  ("key_buf", key_buf, 6,  8, NULL, NULL, 0),
  WR  ("carry", carry, 1, 2, NULL, NULL, 0),
  WR  ("prev_carry", prev_carry, 1, 2, NULL, NULL, 0),
  WR  ("sleeping", sleeping, 1, 2, NULL, NULL, 0),
  WR  ("display_on", display_on, 1, 2, NULL, NULL, 0),
  WR  ("stopwatch_keeps_display", stopwatch_keeps_display, 1, 2, NULL, NULL, 0),
  WR  ("blink", blink, 1, 2, NULL, NULL, 0),
  WR  ("alarm_active", alarm_active, 1, 2, NULL, NULL, 0),
  WR  ("sw_started", sw_started, 1, 2, NULL, NULL, 0),
  WR  ("sw_decrement", sw_decrement, 1, 2, NULL, NULL, 0),
  WR  ("scwp", scwp, 1, 2, NULL, NULL, 0),
  WR  ("wakeup_pending", wakeup_pending, 1, 2, NULL, NULL, 0),
  WR  ("rom_page", rom_page, 4, 8, NULL, NULL, 0),
  WR  ("sp", sp, 1, 2, NULL, NULL, 0),
  WR  ("key_down", key_down, 1, 2, NULL, NULL, 0),
  WR  ("clock_offset_us", clock_offset_us, 64, 16, NULL, NULL, 0),
  WR  ("last_second", last_second, 64, 16, NULL, NULL, 0),
  WR  ("last_hour", last_hour, 64, 16, NULL, NULL, 0),
  WR  ("sw_base", sw_base, 64, 16, NULL, NULL, 0),
  WR  ("sw_saved_at_us", sw_saved_at_us, 64, 16, NULL, NULL, 0),
  WR  ("frozen_time", frozen_time, 1, 2, NULL, NULL, 0),
  WR  ("frozen_start_us", frozen_start_us, 64, 16, NULL, NULL, 0),
  WR  ("beep_count", beep_count, 32, 10, NULL, NULL, 0),
  WR  ("patent_rom", patent_rom, 1, 2, NULL, NULL, 0),
  WRA ("stack", stack, 12, 8, NULL, NULL, 0, CRICKET_STACK_SIZE),
};

static chip_event_fn_t cricket_event_fn;

static chip_detail_t cricket_cpu_chip_detail =
{
  {
    "Cricket CPU (HP-01)",
    CHIP_CRICKET_ACT,
    false
  },
  sizeof (cricket_cpu_reg_detail) / sizeof (reg_detail_t),
  cricket_cpu_reg_detail,
  cricket_event_fn
};

static void cricket_new_processor (sim_t *sim)
{
  cricket_cpu_reg_t *r = alloc (sizeof (cricket_cpu_reg_t));
  /* Start with the host's local civil time. Store its UTC correction so
     later timezone/DST changes do not silently reset the user's watch. */
  time_t stamp = time(NULL);
  struct tm *local = localtime(&stamp);
  if (local) {
    int64_t civil = days_from_civil(local->tm_year+1900,local->tm_mon+1,local->tm_mday)*86400 +
      local->tm_hour*3600 + local->tm_min*60 + local->tm_sec;
    r->clock_offset_us = (civil-(int64_t)stamp)*1000000;
  }
  r->sw_anchor = -1.0;
  r->last_hour = -1;
  r->display_until = host_now () + CRICKET_DISPLAY_TIMEOUT;
  /* arch_variant bit 0 marks the patent (prototype) microcode: its
   * keyboard handling wants s0 set while a key is held */
  r->patent_rom = (sim->arch_flags & 1) != 0;

  install_chip (sim, NULL, & cricket_cpu_chip_detail, r);

  sim->display_digits = CRICKET_DISPLAY_CELLS;
  /* the cricket display scan emits segment bitmaps directly
     (digits, point, colon, minus); no character generator needed */

  init_ops (r);

  chip_event (sim, NULL, event_reset, 0, 0, NULL);
}

static void cricket_free_processor (sim_t *sim)
{
  /* chip.h keeps chip_t opaque here; the block was allocated by
   * cricket_new_processor and is freed through chip internals */
  free (get_chip_data (sim->first_chip));
  remove_chip (sim->first_chip);
}

/* after a state restore the register image is authoritative, but
 * process-lifetime anchors are not transferable: rebase the frozen
 * clock onto the fresh cycle counter, re-anchor a running stopwatch
 * to the restored wall time, and restart the display duty window.
 * Raw-double fields are never restored from the XML image. */
static void cricket_restore_completed (sim_t *sim)
{
  cricket_cpu_reg_t *r = get_chip_data (sim->first_chip);
  if (! isfinite (r->frozen_base_seconds))
    r->frozen_time = false;
  if (r->frozen_time)
    {
      /* resume from the saved origin: the frozen clock is a
       * deterministic oracle, so it restarts at the saved start */
      r->frozen_base_seconds = (double) r->frozen_start_us / 1000000.0;
      r->frozen_base_cycle = sim->cycle_count;
    }
  REG (sw_base) = stopwatch_value (r);
  if (REG (sw_started))
    REG (sw_anchor) = !r->frozen_time && r->sw_saved_at_us
      ? (double)r->sw_saved_at_us / 1000000.0 : watch_seconds (sim, r);
  else
    REG (sw_anchor) = -1.0;
  REG (display_until) = host_now () + CRICKET_DISPLAY_TIMEOUT;
  REG (last_second) = -1;
  REG (last_hour) = -1;
  REG (clock_initialized) = true;
  cricket_display_scan (sim);
}

static void cricket_event_fn (sim_t      *sim,
			      chip_t     *chip UNUSED,
			      event_id_t event,
			      int        arg1,
			      int        arg2,
			      void       *data UNUSED)
{
  cricket_cpu_reg_t *r = get_chip_data (sim->first_chip);

  switch (event)
    {
    case event_reset:
      cricket_reset (sim);
      break;
    case event_save_starting:
      refresh_stopwatch (sim, r);
      r->sw_saved_at_us = (int64_t) (watch_seconds (sim, r) * 1000000.0);
      if (r->frozen_time)
        r->frozen_start_us = (int64_t) (watch_seconds (sim, r) * 1000000.0);
      break;
    case event_restore_completed:
      cricket_restore_completed (sim);
      break;
    case event_key:
      if (arg2)
	{
	  REG (display_until) = host_now () +
	    (arg1 == CRICKET_KEY_TIME ? CRICKET_DISPLAY_TIMEOUT_TIME
				      : CRICKET_DISPLAY_TIMEOUT);
	  REG (stopwatch_keeps_display) =
	    arg1 == CRICKET_KEY_STOPWATCH || arg1 == CRICKET_KEY_READ;
	  if (REG (patent_rom))
	    REG (s) |= 1;
	  REG (key_buf) = (uint8_t) arg1;
#ifdef NP_NATIVE
	  if (REG (sleeping)) sim_debug_event(sim, SIM_WATCH_WAKE);
#endif
	  REG (sleeping) = false;
	}
      else if (REG (patent_rom))
	REG (s) &= (uint16_t) ~1;
      break;
    default:
      break;
    }
}

// ---- disassembly -----------------------------------------------------------

#include "dis_cricket.c"

// ---- dispatch table ---------------------------------------------------------

#ifdef NP_NATIVE
static bool debug_boundary(sim_t *sim) {
  (void)sim;
  return true;
}
static void debug_set_pc(sim_t *sim, addr_t pc) {
  cricket_cpu_reg_t *r = get_chip_data(sim->first_chip);
  r->pc = pc; r->rom_page = pc >> 8;
}
static bool debug_target(sim_t *sim, rom_word_t op, addr_t *target) {
  cricket_cpu_reg_t *r = get_chip_data(sim->first_chip);
  if (op == 00520) *target = r->stack[(r->sp + 1) & 1];
  else if (op == 00220) {
    unsigned next = (r->pc + 1) & (CRICKET_ROM_SIZE - 1);
    *target = ((next & 255 ? r->rom_page : next >> 8) << 8) | r->key_buf;
  } else return false;
  return true;
}
#endif

processor_dispatch_t cricket_processor =
  {
#ifdef NP_NATIVE
    .debug_boundary = debug_boundary, .debug_set_pc = debug_set_pc, .debug_target = debug_target,
#endif
    .new_processor       = cricket_new_processor,
    .free_processor      = cricket_free_processor,

    .parse_object_line   = NULL,
    .parse_listing_line  = NULL,

    .execute_cycle       = cricket_execute_instruction,
    .execute_instruction = cricket_execute_instruction,

    .set_bank_group      = NULL,
    .get_max_rom_bank    = cricket_get_max_rom_bank,
    .get_rom_page_size   = cricket_get_rom_page_size,
    .get_max_rom_addr    = cricket_get_max_rom_addr,
    .get_page_info       = cricket_get_page_info,
    .get_max_ram_addr    = cricket_get_max_ram_addr,

    .read_rom            = cricket_read_rom,
    .write_rom           = cricket_write_rom,

#ifndef NP_LITE_CORE
    .disassemble         = cricket_disassemble,
    .print_state         = NULL
#endif
  };
