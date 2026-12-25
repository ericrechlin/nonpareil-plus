/*
$Id$
Copyright 2008, 2010 Eric Smith <eric@brouhaha.com>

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


#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "arch.h"
#include "util.h"
#include "display.h"
#include "keyboard.h"
#include "chip.h"
#include "calcdef.h"
#include "proc.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_nut.h"
#include "hepax.h"
#ifdef NP_NATIVE
#include "mod1_file.h"
#include "lite_features.h"
#endif


#undef HEPAX_DEBUG


typedef struct
{
  uint8_t port;
#ifdef NP_NATIVE
  uint8_t home_page;
  plugin_module_t *owner;
#endif
  uint8_t rom_page;  // The HEPAX ROM is at a dynamic address, rather than
                     // port-based.
} hepax_reg_t;


#define PR(name, field, bits, radix, get, set, arg)        \
    {{ name, bits, 1, radix },                             \
     offsetof (hepax_reg_t, field),                        \
     FIELD_SIZE_OF (hepax_reg_t, field),                  \
     get, set, arg } 


static reg_accessor_t hepax_restore_rom_page;

static const reg_detail_t hepax_reg_detail [] =
{
  //    name        field       bits radix  get   set                     arg
  PR   ("rom_page", rom_page,   4,   16,    NULL, hepax_restore_rom_page, 0)
};


static chip_event_fn_t hepax_event_fn;


static const chip_detail_t hepax_chip_detail =
{
  {
    "HEPAX",
    CHIP_HEPAX,
    false  // There can only be one HEPAX on the bus.
  },
  sizeof (hepax_reg_detail) / sizeof (reg_detail_t),
  hepax_reg_detail,
  hepax_event_fn
};


#ifndef NP_NATIVE
static bool nut_move_rom_page (sim_t *sim,
			       uint8_t from_page,
			       bank_t  from_bank,
			       uint8_t to_page,
			       bank_t  to_bank,
			       bool    preflight)  // if true, don't actually move
{
  nut_reg_t *nut_reg = get_chip_data (sim->first_chip);

  if (! nut_get_page_info (sim, from_bank, from_page, NULL, NULL, NULL))
    {
      fprintf (stderr, "HEPAX ROMBLK source bank %d page %x not allocated\n", from_bank, from_page);
      return false;
    }
  if (nut_get_page_info (sim, to_bank, to_page, NULL, NULL, NULL))
    {
      fprintf (stderr, "HEPAX ROMBLK dest bank %d page %x already allocated\n", to_bank, to_page);
      return false;
    }
  if (preflight)
    return true;

#ifdef HEPAX_DEBUG
  printf ("HEPAX restore: before moving ROM:\n");
  debug_nut_show_pages (sim);
#endif

  nut_reg->prog_mem_page [to_bank][to_page] = nut_reg->prog_mem_page [from_bank][from_page];
  nut_reg->prog_mem_page [from_bank][from_page] = NULL;

#ifdef HEPAX_DEBUG
  printf ("HEPAX restore: after moving ROM:\n");
  debug_nut_show_pages (sim);
#endif

  return true;
}


static bool hepax_move_rom_to_page (sim_t   *sim,
				    uint8_t new_page)
{
  nut_reg_t *nut_reg = get_chip_data (sim->first_chip);
  hepax_reg_t *hepax_reg = get_chip_data (nut_reg->hepax_chip);

  bank_t bank;

#ifdef HEPAX_DEBUG
  fprintf (stderr, "HEPAX moving its ROM from page %x to page %x\n",
	   hepax_reg->rom_page, new_page);
#endif

  if (new_page == hepax_reg->rom_page)
    {
#ifdef HEPAX_DEBUG
      fprintf (stderr, "HEPAX not moved!\n");
#endif
      return false;
    }

  // If we're moving the ROM back to the port it came from,
  // hide the RAM.
  if (new_page == (8 + 2 * (hepax_reg->port - 1)))
    {
      nut_move_rom_page (sim,
			 new_page, 0,
			 new_page, HIDDEN_BANK,
			 false);
    }
  else
    {
      // preflight HEPAX ROM move
      for (bank = 0; bank < 4; bank++)
	if (! nut_move_rom_page (sim,
				 hepax_reg->rom_page, bank,
				 new_page, bank,
				 true))
	  {
	    fprintf (stderr, "HEPAX ROMBLK instruction failed\n");
	    return false;
	  }
    }


  // more HEPAX ROM
  for (bank = 0; bank < 4; bank++)
    nut_move_rom_page (sim,
		       hepax_reg->rom_page, bank,
		       new_page, bank,
		       false);

  // is there a hidden RAM page?
  if (nut_get_page_info (sim, HIDDEN_BANK, hepax_reg->rom_page, NULL, NULL, NULL))
    {
      // yes, unhide
      nut_move_rom_page (sim,
			 hepax_reg->rom_page, HIDDEN_BANK,
			 hepax_reg->rom_page, 0,
			 false);
    }

  hepax_reg->rom_page = new_page;

  return true;
}


#else
/* V41 HepaxROMBLK moves only each ROM head, leaving its alternate chain
   at the original physical address. Preflight the complete four-bank move
   before hiding RAM or changing any pointer. */
static void hepax_sync_page(nut_reg_t *n, unsigned page)
{
  if (!n->prog_mem_page[n->active_bank[page]][page]) n->active_bank[page]=0;
  prog_mem_page_t *p=n->prog_mem_page[n->active_bank[page]][page];
  n->bank_group[page]=p?p->bank_group:0;
}

bool hepax_can_move_rom_to_page(sim_t *sim, unsigned dest)
{
  if (!sim || sim->arch != ARCH_NUT || !sim->first_chip) return false;
  nut_reg_t *n=get_chip_data(sim->first_chip);
  if (!n->hepax_chip) return false;
  hepax_reg_t *h=get_chip_data(n->hepax_chip);
  unsigned src=h->rom_page;
  if(dest>=MAX_PAGE) return false;
  if(dest==src) return true;
  if(src>=MAX_PAGE) return false;
  for(unsigned b=0;b<4;b++) {
    prog_mem_page_t *rom=n->prog_mem_page[b][src];
    if(!rom || rom->ram || rom->module!=h->owner) return false;
  }
  return true;
}

static bool hepax_move_rom_to_page(sim_t *sim, uint8_t dest)
{
  if (!hepax_can_move_rom_to_page(sim, dest)) return false;
  nut_reg_t *n=get_chip_data(sim->first_chip);
  hepax_reg_t *h=get_chip_data(n->hepax_chip);
  unsigned src=h->rom_page;
  if(dest==src) return true;
  /* Hidden bank 4 is the original Nonpareil representation of the first
     HEPAX RAM page. It never travels with the ROM or its RAMBOX backing. */
  prog_mem_page_t *hidden=n->prog_mem_page[HIDDEN_BANK][src];
  if(hidden && (hidden->module!=h->owner || !hidden->ram)) hidden=NULL;
  prog_mem_page_t *home_ram=n->prog_mem_page[0][dest];
  bool hide=dest==h->home_page && home_ram && home_ram->ram &&
    home_ram->module==h->owner && !n->prog_mem_page[HIDDEN_BANK][dest];
  if(hide) {
    n->prog_mem_page[0][dest]=home_ram->underlying;
    home_ram->underlying=NULL;
    n->prog_mem_page[HIDDEN_BANK][dest]=home_ram;
  }
  for(unsigned b=0;b<4;b++) {
    prog_mem_page_t *rom=n->prog_mem_page[b][src];
    n->prog_mem_page[b][src]=rom->underlying;
    rom->underlying=n->prog_mem_page[b][dest];
    n->prog_mem_page[b][dest]=rom;
  }
  if(hidden) {
    n->prog_mem_page[HIDDEN_BANK][src]=NULL;
    hidden->underlying=n->prog_mem_page[0][src];
    n->prog_mem_page[0][src]=hidden;
  }
  h->rom_page=dest;
  hepax_sync_page(n,src);hepax_sync_page(n,dest);
  return true;
}
#endif


// During a restore, the HEPAX ROM needs to be moved from the port
// space back to the save state's ROM page.
static bool hepax_restore_rom_page (sim_t    *sim,
				    chip_t   *chip,
				    void     *data,
				    size_t   size,
				    uint64_t *p,
				    int      arg)
{
#ifndef NP_NATIVE
  bool status = false;
  hepax_reg_t *hepax_reg = get_chip_data (chip);
  uint8_t restored_rom_page;
#endif

#ifdef NP_NATIVE
  (void)data;(void)size;(void)arg;
  if(*p>=MAX_PAGE) return false;
  return hepax_move_rom_to_page(sim,(uint8_t)*p);
#else
  // first call the standard set function
  status = set_reg (sim, chip, data, size, p, arg);
  if (! status)
    return false;

  // now move the ROM page
  restored_rom_page = hepax_reg->rom_page;
  hepax_reg->rom_page = 8 + 2 * (hepax_reg->port - 1);
  hepax_move_rom_to_page (sim, restored_rom_page);

#endif
  return true;
}


static void hepax_op_move_hepax_rom (sim_t *sim,
				     int opcode UNUSED)
{
  nut_reg_t *nut_reg = get_chip_data (sim->first_chip);

  hepax_move_rom_to_page (sim, nut_reg->c [0]);
}


static void hepax_op_write_protect_toggle (sim_t *sim,
					   int opcode UNUSED)
{
  nut_reg_t *nut_reg = get_chip_data (sim->first_chip);
  hepax_reg_t *hepax_reg = get_chip_data (nut_reg->hepax_chip);
  uint8_t ram_page = nut_reg->c [0];
  prog_mem_page_t *prog_mem_page;

#ifndef NP_NATIVE
  bank_t bank = ram_page == hepax_reg->rom_page ? HIDDEN_BANK : 0;
#endif

#ifdef NP_NATIVE
  /* Only HEPAX RAM responds to WPTOG; never toggle covered RAMBOX RAM.
     As in V41 (fHEPAX && fRAM), this includes the RAM of HEPAX memory
     modules (HEP-MEM/HEP-2MEM), not just the HEPAX module's own RAM. */
  prog_mem_page=nut_reg->prog_mem_page[0][ram_page];
  while(prog_mem_page && !(prog_mem_page->ram &&
        (prog_mem_page->module==hepax_reg->owner ||
         plugin_module_get_hardware(prog_mem_page->module)==HARDWARE_HEPAX)))
    prog_mem_page=prog_mem_page->underlying;
  if(!prog_mem_page) {
    prog_mem_page=nut_reg->prog_mem_page[HIDDEN_BANK][ram_page];
    if(prog_mem_page && prog_mem_page->module!=hepax_reg->owner)prog_mem_page=NULL;
  }
#else
  prog_mem_page = nut_reg->prog_mem_page [bank][ram_page];
#endif

  if ((! prog_mem_page) || ! (prog_mem_page->ram))
    {
#ifdef HEPAX_DEBUG
      fprintf (stderr, "HEPAX WPTOG to non-RAM page %x\n", ram_page);
#endif
      return;
    }

#ifdef HEPAX_DEBUG
  fprintf (stderr, "HEPAX WPTOG %s RAM page %x\n",
	   prog_mem_page->write_enable ? "disabling" : "enabling",
	   ram_page);
#endif
  prog_mem_page->write_enable ^= 1;
}


static void hepax_init_ops (sim_t *sim)
{
  nut_reg_t *nut_reg = get_chip_data (sim->first_chip);

  nut_reg->op_fcn [0x030] = hepax_op_move_hepax_rom;
  nut_reg->op_fcn [0x1f0] = hepax_op_write_protect_toggle;
}


static void hepax_reset (sim_t *sim)
{
  nut_reg_t *nut_reg = get_chip_data (sim->first_chip);
  hepax_reg_t *hepax_reg = get_chip_data (nut_reg->hepax_chip);

  uint8_t page;

#ifdef NP_NATIVE
  page = hepax_reg->home_page;
#else
  page = 8 + 2 * (hepax_reg->port - 1);
#endif
  if (hepax_reg->rom_page != page)
    hepax_move_rom_to_page (sim, page);
}


static void hepax_event_fn (sim_t      *sim,
			    chip_t     *chip UNUSED,
			    event_id_t event,
			    int        arg1 UNUSED,
			    int        arg2 UNUSED,
			    void       *data UNUSED)
{
  nut_reg_t *nut_reg = get_chip_data (sim->first_chip);

  switch (event)
    {
    case event_reset:
      hepax_reset (sim);
      break;
    case event_sleep:
    case event_wake:
      // going into deep sleep or waking up from deep sleep?
      if (! nut_reg->display_enable)
	hepax_reset (sim);
      break;
    default:
      // warning ("hepax: unknown event %d\n", event);
      break;
    }
}


chip_t *hepax_install (sim_t           *sim,
		       plugin_module_t *module,
		       chip_type_t     type  UNUSED,
		       int32_t         index,  // port number, 1-4
		       int32_t         flags UNUSED)
{
  nut_reg_t *nut_reg;
  hepax_reg_t *hepax_reg;

  if (!NP_HAS_HP41) return NULL;

  if (sim->arch != ARCH_NUT)
    {
      fprintf (stderr, "HEPAX only supports Nut architecture\n");
      return NULL;
    }

  nut_reg = get_chip_data (sim->first_chip);

  hepax_reg = alloc (sizeof (hepax_reg_t));

#ifdef HEPAX_DEBUG
  fprintf (stderr, "HEPAX in port %x\n", index);
#endif
  hepax_reg->port = index;
  hepax_reg->rom_page = 8 + 2 * (hepax_reg->port - 1);
#ifdef NP_NATIVE
  hepax_reg->owner=module;
  if(module) {
    bool found=false;
    unsigned first_ram=~0u;
    for(unsigned page=0;page<MAX_PAGE;page++) {
      prog_mem_page_t *p=nut_reg->prog_mem_page[0][page];
      if(p && p->module==module && !p->ram) {
        hepax_reg->rom_page=page;found=true;
      }
      for(unsigned bank=0;bank<MAX_BANK;bank++)
        for(p=nut_reg->prog_mem_page[bank][page];p;p=p->underlying)
          if(p->module==module && p->ram && p->module_file_page_plus_one<first_ram) {
            first_ram=p->module_file_page_plus_one;hepax_reg->home_page=page;
          }
    }
    if(!found) {free(hepax_reg);return NULL;}
    if(first_ram==~0u)hepax_reg->home_page=hepax_reg->rom_page;
  } else hepax_reg->home_page=hepax_reg->rom_page;
#endif


  nut_reg->hepax_chip = install_chip (sim,
				      module,
				      & hepax_chip_detail,
				      hepax_reg);

  hepax_init_ops (sim);
#ifndef NP_NATIVE
  hepax_reset (sim);
#endif

  return nut_reg->hepax_chip;
}

#ifdef NP_NATIVE
bool hepax_suspend_rom(sim_t *sim, hepax_rom_hold_t *hold)
{
  nut_reg_t *n=get_chip_data(sim->first_chip);
  if(!n->hepax_chip)return false;
  hepax_reg_t *h=get_chip_data(n->hepax_chip);
  unsigned src=h->rom_page;
  for(unsigned b=0;b<4;b++) {
    prog_mem_page_t *p=n->prog_mem_page[b][src];
    if(hold->pages[b] || !p || p->ram || p->module!=h->owner)return false;
  }
  hold->page=src;
  for(unsigned b=0;b<4;b++) {
    prog_mem_page_t *p=n->prog_mem_page[b][src];
    n->prog_mem_page[b][src]=p->underlying;
    p->underlying=NULL;hold->pages[b]=p;
  }
  prog_mem_page_t *ram=n->prog_mem_page[HIDDEN_BANK][src];
  if(ram && ram->ram && ram->module==h->owner) {
    n->prog_mem_page[HIDDEN_BANK][src]=NULL;
    ram->underlying=n->prog_mem_page[0][src];
    n->prog_mem_page[0][src]=ram;
  }
  hepax_sync_page(n,src);
  return true;
}

bool hepax_resume_rom(sim_t *sim, hepax_rom_hold_t *hold)
{
  nut_reg_t *n=get_chip_data(sim->first_chip);
  if(!n->hepax_chip || hold->page>=MAX_PAGE)return false;
  hepax_reg_t *h=get_chip_data(n->hepax_chip);
  unsigned dest=hold->page;
  for(unsigned b=0;b<4;b++) {
    prog_mem_page_t *p=hold->pages[b];
    if(!p || p->underlying || p->ram || p->module!=h->owner)return false;
  }
  prog_mem_page_t *ram=n->prog_mem_page[0][dest];
  if(dest==h->home_page && ram && ram->ram && ram->module==h->owner &&
     !n->prog_mem_page[HIDDEN_BANK][dest]) {
    n->prog_mem_page[0][dest]=ram->underlying;
    ram->underlying=NULL;n->prog_mem_page[HIDDEN_BANK][dest]=ram;
  }
  for(unsigned b=0;b<4;b++) {
    prog_mem_page_t *p=hold->pages[b];
    p->underlying=n->prog_mem_page[b][dest];
    n->prog_mem_page[b][dest]=p;hold->pages[b]=NULL;
  }
  h->rom_page=dest;
  hepax_sync_page(n,dest);
  return true;
}

void hepax_discard_rom(hepax_rom_hold_t *hold)
{
  for(unsigned b=0;b<4;b++){free(hold->pages[b]);hold->pages[b]=NULL;}
}

int hepax_home_page(sim_t *sim)
{
  nut_reg_t *n=get_chip_data(sim->first_chip);
  if(!n->hepax_chip)return -1;
  hepax_reg_t *h=get_chip_data(n->hepax_chip);
  return h->home_page;
}

bool hepax_exportable_home(sim_t *sim)
{
  nut_reg_t *n=get_chip_data(sim->first_chip);
  if(!n->hepax_chip)return true;
  hepax_reg_t *h=get_chip_data(n->hepax_chip);
  for(unsigned bank=0;bank<MAX_BANK;bank++)
    for(prog_mem_page_t *p=n->prog_mem_page[bank][h->home_page];p;p=p->underlying)
      if(p->module!=h->owner && plugin_module_get_hardware(p->module)!=HARDWARE_WWRAMBOX)
        return false;
  return true;
}

bool hepax_reconfigure(sim_t *sim, bool deep_sleep)
{
  nut_reg_t *n=get_chip_data(sim->first_chip);
  if(!n->hepax_chip || deep_sleep)return true;
  for(unsigned dest=5;dest<MAX_PAGE;dest++)
    if(!n->prog_mem_page[0][dest])return hepax_move_rom_to_page(sim,dest);
  return true;
}
#endif
