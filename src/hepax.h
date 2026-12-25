/*
$Id$
Copyright 2008 Eric Smith <eric@brouhaha.com>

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

// HEPAX module chip

chip_t *hepax_install (sim_t           *sim,
		       plugin_module_t *module,
		       chip_type_t     type,
		       int32_t         index,  // port number, 1-4
		       int32_t         flags);

#ifdef NP_NATIVE
/* Nonmutating predicate shared by register validation and the actual ROM move.
 * Valid only for the current configuration; a move is not a pure scalar write. */
bool hepax_can_move_rom_to_page(sim_t *sim, unsigned destination);
/* Held ROM heads during unpublished XML configuration assembly. Their
   backing chains always remain attached to their physical addresses. */
typedef struct { void *pages[4]; unsigned page; } hepax_rom_hold_t;
bool hepax_suspend_rom(sim_t *sim, hepax_rom_hold_t *hold);
bool hepax_resume_rom(sim_t *sim, hepax_rom_hold_t *hold);
void hepax_discard_rom(hepax_rom_hold_t *hold);
/* Physical home independent of the logical module slot; -1 without HEPAX. */
int hepax_home_page(sim_t *sim);
/* Whether canonical home installation can represent the live overlay layout. */
bool hepax_exportable_home(sim_t *sim);
/* Reconstruct V41's configured ROM mapping after loading a LOD snapshot. */
bool hepax_reconfigure(sim_t *sim, bool deep_sleep);
#endif
