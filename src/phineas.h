/*
$Id$
Copyright 1995, 2005, 2008 Eric Smith <eric@brouhaha.com>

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

// Phineas clock chip in Time Module and 41CX

#define PFADDR_PHINEAS 0xfb

chip_t *phineas_install (sim_t           *sim,
			 plugin_module_t *module,
			 chip_type_t     type,
			 int32_t         index,
			 int32_t         flags);

#ifdef NP_NATIVE
/* Advance only the timer oscillator; no CPU instructions or host clock reads.
 * O(1), including clock wrap and multiple interval expirations. A missing chip
 * is a no-op. The native scheduler calls this only while running. */
void phineas_advance_cycles (sim_t *sim, uint64_t cycles);
/* On: the oscillator ignores the CPU's cycles, and the host advances it with
 * phineas_advance_cycles by the real time that passed (a speed other than 1x).
 * Off: it counts the CPU's cycles. A missing chip is a no-op. */
void phineas_set_real_time (sim_t *sim, bool on);
bool phineas_one_centisecond_interval (sim_t *sim);
#endif
