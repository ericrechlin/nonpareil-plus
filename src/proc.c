/*
Copyright 1995, 2004-2008, 2010, 2022 Eric Smith <spacewar@gmail.com>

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

#include "lite_features.h"
#include <inttypes.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef NP_NATIVE
#include <glib.h>
#else
typedef void *gpointer;
#endif

#include <libxml/parser.h>

#include "util.h"
#include "display.h"
#include "keyboard.h"
#include "chip.h"
#include "calcdef.h"
#include "proc.h"
#include "arch.h"
#include "platform.h"
#include "mod1_file.h"
#include "proc_int.h"
#ifndef NP_NATIVE
#include "glib_async_queue_source.h"
#endif
#ifdef NP_NATIVE
#include "panamatik.h"
#endif
#include "digit_ops.h"
#include "proc_woodstock.h"
#include "elapsed_time_us.h"
#include "helios.h"
#include "phineas.h"
#include "printer.h"


// We try to schedule execution in "jiffies".
#define JIFFY_PER_SEC 30

#define JIFFY_USEC (1.0e6 / JIFFY_PER_SEC)


// Don't try to execute more than MAX_INST_BURST instructions per
// jiffy.  If we can't, we'll just fall behind.
#define MAX_INST_BURST 5000


struct chip_t
{
  chip_t *next;
  chip_t *prev;

  sim_t *sim;

  plugin_module_t *module;

  const chip_detail_t *chip_detail;
  void *chip_data;

  chip_callback_fn_t *callback_fn;
  void               *callback_ref;
};


// Messages sent from GUI thread to simulator thread, and
// sent back as replies.

typedef enum
{
  CMD_NONE,
  CMD_ADD_CHIP,
  CMD_REMOVE_CHIP,
  CMD_EVENT,
  CMD_QUIT,
  CMD_GET_IO_PAUSE_FLAG,
  CMD_SET_IO_PAUSE_FLAG,
  CMD_WRITE_REGISTER,
  CMD_READ_REGISTER,
  CMD_SET_BANK_GROUP,
  CMD_WRITE_ROM,
  CMD_READ_ROM,
  CMD_SET_ROM_WRITE_ENABLE,
  CMD_WRITE_RAM,
  CMD_READ_RAM,
  CMD_GET_CYCLE_COUNT,
  CMD_SET_CYCLE_COUNT,
  CMD_SET_RUN_FLAG,
  CMD_GET_RUN_FLAG,
  CMD_SET_DEBUG_FLAG,
  CMD_GET_DEBUG_FLAG,
  CMD_SINGLE_CYCLE,
  CMD_SINGLE_INST,
  CMD_SET_BREAKPOINT,
  CMD_GET_DISPLAY_UPDATE
} sim_cmd_t;

typedef enum
{
  OK,
  UNIMPLEMENTED,
  BAD_CMD,
  ARG_RANGE_ERROR
} sim_reply_t;


typedef struct
{
  sim_cmd_t       cmd;
  sim_reply_t     reply;
  bool            b;
  uint64_t        cycle_count;
  addr_t          addr;
  plugin_module_t *module;
  chip_type_t     chip_type;
  chip_t          *chip;
  event_id_t      event;
  int32_t         arg1;   // reg_num, keycode, flag number, bank, bank group, etc.
  int32_t         arg2;   // index (in read/write register)
  void            *data;  // register value, memory value, etc.
} sim_msg_t;


// Messages sent from simulator thread to GUI thread, for display
// updates, breakpoint notification, and the like.  There are no replies,
// though the messages get recycled through a free queue.

typedef enum
{
  CMD_DISPLAY_UPDATE,
  CMD_CHIP_ASYNC_MSG,
  CMD_DEBUG_TRACE_MSG,
  CMD_BREAKPOINT_HIT
} gui_cmd_t;

typedef struct
{
  sim_t            *sim;
  gui_cmd_t        cmd;
  chip_t           *chip;
  void             *data;
  union
  {
    struct
    {
      int              display_digits;
      segment_bitmap_t display_segments [MAX_DIGIT_POSITION];
    };
  };
} gui_msg_t;



struct sim_thread_vars_t
{
  #ifndef NP_NATIVE
  GThread  *gthread;

  // The cmd_q and reply_q are simulator thread specific.
  GAsyncQueue *cmd_q;          // commands from GUI to sim
  GAsyncQueue *reply_q;        // replies from sim to GUI

  // The gui_cmd_q and qui_cmd_free_q could be shared between multiple
  // simulator threads, but currently are not.
  GAsyncQueue *gui_cmd_q;      // output from sim to GUI
  GAsyncQueue *gui_cmd_free_q; // free messsage blocks for use on gui_cmd_q

  GAsyncQueueSource *gui_cmd_q_source;

  #endif
  uint64_t last_run_time_us;
};


static bool sim_load_mod1_rom_word (sim_t *sim,
				    bank_t bank,
				    addr_t addr,
				    rom_word_t data)
{
  if (! sim_write_rom (sim, bank, addr, & data))
    {
      fprintf (stderr, "Can't load ROM word at bank %d address %o\n", bank, addr);
      return false;
    }
  return true;
}


static int bank_group [MAX_BANK_GROUP + 1];  // index from 1 .. MAX_BANK_GROUP,
                                             // entry 0 not used


#ifdef NP_NATIVE
/* HEPAX memory modules (HEP-MEM 8K, HEP-2MEM 16K) carry the HEPAX hardware
   code but only RAM pages. V41 R9O LoadMOD loads them as ordinary HEPAX RAM
   pages (fHEPAX && fRAM, first-fit like any page group) with no HEPAX ROM or
   controller of their own; HEPAX's WPTOG/WMLDL then use them wherever they
   are. Returns the number of ROM pages, or -1 on a read error; *min_fixed
   receives the lowest explicit page 8-F (16 if none). */
static int mod1_rom_page_count(FILE *f, const mod1_file_header_t *header, unsigned *min_fixed)
{
  long position=ftell(f);
  int roms=0;
  unsigned lowest=16;
  if(position<0)return -1;
  for(unsigned i=0;i<header->NumPages;i++) {
    mod1_file_page_t p;
    if(!(header->FileFormat[3]=='2'?mod2_read_page(f,&p):mod1_read_page(f,&p))){roms=-1;break;}
    if(!p.RAM)roms++;
    if(p.Page>=8 && p.Page<16 && p.Page<lowest)lowest=p.Page;
  }
  if(min_fixed)*min_fixed=lowest;
  if(fseek(f,position,SEEK_SET))return -1;
  return roms;
}
#endif

#ifdef NP_NATIVE
/* The page a MOD page fixed inside the calculator (04-07) takes in sim: its
   own, unless the module is documented with another for a calculator that
   already uses that page. Forth-41's file puts its two pages at 04 and 05,
   and the HP-41CX's Time module holds 05: there its second page goes to 07,
   the placement the ROM is documented with for the CX.
   The same ROM words with that page record are the Clonix-41 project's
   CX-Forth file, and the FORTH 41+ ROM blueprint of the upper page on
   hp41.org says "this rom was supposed to be plugged in page #7". Whether
   the target page is free is for the caller, as for any fixed page. title is
   the MOD header's Title (50 bytes, not necessarily NUL-terminated). */
unsigned sim_fixed_page_target(sim_t *sim, const char *title, unsigned page)
{
  if (page == 5 && !strncmp(title, "FORTH 41", 50))
    for (bank_t bank = 0; bank < sim_get_max_rom_bank(sim); bank++)
      if (sim_get_page_info(sim, bank, page, NULL, NULL, NULL))
        return 7;
  return page;
}
/* Plan the complete module before installing any pages. Group offsets come
   from the MOD format: LOWER/UPPER are adjacent, EVEN/ODD also constrain
   parity, ORDERED consumes one consecutive page per image regardless of bank.
   V41 LoadMOD keeps independent Lower/Upper, Even/Odd and Ordered anchors
   within each PageGroup; a mixed group therefore contains multiple families.
   Keep the GTK loader unchanged until it adopts the same placement contract. */
static bool native_module_placement(sim_t *sim, FILE *f,
                                   const mod1_file_header_t *header, int port,
                                   uint8_t result[255])
{
  struct page_spec { unsigned page, group, bank, ram; } spec[255];
  bool used[5][16] = {{false}}, is_ram[5][16] = {{false}};
  bool assigned[255] = {false}, cover[5][16]={{false}};
  bool own_rom[16]={false};
  unsigned start = port < 1 ? 8 : 8 + 2 * (port - 1);
  if (start > 14) return false;
  bool rambox_present=false;
  for (unsigned b=0;b<5;b++) for (unsigned p=0;p<16;p++) {
    used[b][p]=sim_get_page_info(sim,b,p,NULL,&is_ram[b][p],NULL);
    cover[b][p]=sim_page_is_rambox(sim,b,p);
    if(cover[b][p]){rambox_present=true;if(is_ram[b][p])used[b][p]=false;}
  }
  if(rambox_present)start=8;
  long position=ftell(f);
  if (position<0) return false;
  unsigned min_fixed=16;
  int rom_pages=mod1_rom_page_count(f,header,&min_fixed);
  if (rom_pages<0) return false;
  /* A HEPAX memory module wider than one port (HEP-2MEM, 4 pages) continues
     into the following port, as when it is placed by its ORDERED code; its
     first explicit page must still be in its own port. */
  bool spill=header->Hardware==HARDWARE_HEPAX && rom_pages==0 && port>0 &&
             min_fixed<16 && (min_fixed-8)/2==(unsigned)(port-1);
  for (unsigned i=0;i<header->NumPages;i++) {
    mod1_file_page_t p;
    if (!(header->FileFormat[3]=='2' ? mod2_read_page(f,&p) : mod1_read_page(f,&p)) ||
        !mod1_validate_page(&p)) return false;
    spec[i]=(struct page_spec){p.Page,p.PageGroup,p.Bank-1,p.RAM};
    if (p.Page<16) {
      if (p.Page>=8 && port>0 && (p.Page-8)/2!=(unsigned)(port-1) &&
          header->Hardware!=HARDWARE_WWRAMBOX &&
          !(header->Hardware==HARDWARE_HEPAX && rambox_present) &&
          !(spill && p.Page>=min_fixed) &&
          !cover[p.Bank-1][p.Page]) return false;
      unsigned bank=p.Bank-1, at=p.Page<8 ? sim_fixed_page_target(sim,header->Title,p.Page) : p.Page;
      /* RAMBOX must be installed first; it never uses the HEPAX hidden-RAM exception. */
      if(header->Hardware==HARDWARE_WWRAMBOX && used[bank][at])return false;
      if (!bank && p.RAM && used[0][at] && !is_ram[0][at] && !cover[0][at]) bank=4;
      if (used[bank][at] && !cover[bank][at]) return false;
      cover[bank][at]=false;used[bank][at]=true; is_ram[bank][at]=p.RAM;
      if(!bank && !p.RAM)own_rom[at]=true;
      result[i]=at; assigned[i]=true;
    } else if (p.Page!=POSITION_ANY && p.Page!=POSITION_LOWER &&
               p.Page!=POSITION_UPPER && p.Page!=POSITION_EVEN &&
               p.Page!=POSITION_ODD && p.Page!=POSITION_ORDERED) return false;
  }
  /* Place groups before unconstrained images, so ANY cannot fragment a group. */
  for (unsigned i=0;i<header->NumPages;i++) {
    if (assigned[i] || !spec[i].group) continue;
    unsigned offsets[255]={0}, count=0;
    unsigned kind=spec[i].page==POSITION_ORDERED ? 1 :
                  (spec[i].page==POSITION_EVEN || spec[i].page==POSITION_ODD) ? 2 : 3;
    bool member[255]={false};
    bool lower=false, upper=false;
    for (unsigned j=0;j<header->NumPages;j++) if(spec[j].group==spec[i].group) {
      unsigned k=spec[j].page==POSITION_ORDERED ? 1 :
                 (spec[j].page==POSITION_EVEN || spec[j].page==POSITION_ODD) ? 2 : 3;
      if (kind!=k) continue;
      member[j]=true;
      lower |= spec[j].page==POSITION_LOWER;
      upper |= spec[j].page==POSITION_UPPER;
      offsets[j]= k==1 ? count++ :
                  (spec[j].page==POSITION_UPPER || spec[j].page==POSITION_ODD);
    }
    if (kind==3 && upper && !lower)
      for(unsigned j=0;j<header->NumPages;j++) offsets[j]=0;
    bool found=false;
    for(unsigned base=start;base<16 && !found;base++) {
      if(kind==2 && (base&1)) continue;
      bool trial[5][16], trial_ram[5][16], trial_rom[16];
      memcpy(trial_rom,own_rom,sizeof trial_rom);
      memcpy(trial,used,sizeof trial); memcpy(trial_ram,is_ram,sizeof trial_ram);
      bool ok=true;
      for(unsigned j=0;j<header->NumPages && ok;j++) if(member[j]) {
        unsigned p=base+offsets[j], b=spec[j].bank;
        if(p>=16) {ok=false;break;}
        /* Only this module's ROM can hide its RAM. Existing ROMs
           (including RAMBOX OS and foreign overlays) occupy the address. */
        if(!b && spec[j].ram && trial[0][p] && !trial_ram[0][p] && trial_rom[p]) b=4;
        if(trial[b][p]) {ok=false;break;}
        trial[b][p]=true; trial_ram[b][p]=spec[j].ram;
        if(!b && !spec[j].ram)trial_rom[p]=true;
      }
      if(ok) {
        memcpy(used,trial,sizeof used); memcpy(is_ram,trial_ram,sizeof is_ram);
        memcpy(own_rom,trial_rom,sizeof own_rom);found=true;
        for(unsigned j=0;j<header->NumPages;j++) if(member[j]) {
          result[j]=base+offsets[j]; assigned[j]=true;
        }
      }
    }
    if(!found) return false;
  }
  for(unsigned i=0;i<header->NumPages;i++) if(!assigned[i]) {
    unsigned p=start;
    while(p<16 && used[spec[i].bank][p]) p++;
    if(p==16) return false;
    used[spec[i].bank][p]=true; result[i]=p;
  }
  if(header->Hardware==HARDWARE_HEPAX) {
    unsigned rom_page=16, banks=0;
    for(unsigned i=0;i<header->NumPages;i++) if(!spec[i].ram) {
      if(spec[i].bank>=4 || (banks&(1u<<spec[i].bank)))return false;
      if(rom_page==16)rom_page=result[i];
      if(result[i]!=rom_page)return false;
      banks|=1u<<spec[i].bank;
    }
    /* All four ROM banks, or none at all (HEPAX memory module). */
    if(banks!=15 && !(banks==0 && rom_page==16))return false;
  }
  return !fseek(f,position,SEEK_SET);
}
#endif


static bool sim_read_mod1_page (sim_t           *sim,
				plugin_module_t *module,
				FILE            *f,
				int port, bool mod2, int planned_page, int source_page)  // 1 to 4, -1 for not port-based
{
  mod1_file_page_t mod1_page;
  uint8_t page;
  bank_t bank;
  addr_t addr;
  int i;

  if (!(mod2 ? mod2_read_page(f, &mod1_page) : mod1_read_page (f, & mod1_page)))
    {
      fprintf (stderr, "Can't read MOD1 page\n");
      return false;
    }

  if (! mod1_validate_page (& mod1_page))
    {
      fprintf (stderr, "Unrecognized or inconsistent values in MOD1 page\n");
      return false;
    }

  bank = mod1_page.Bank - 1;

  if (planned_page >= 0)
    page = planned_page;
  else if (mod1_page.Page <= 0x07)
    page = mod1_page.Page;
  else if (mod1_page.Page <= 0x0f)
    {
      if ((port != -1) && (((mod1_page.Page - 8) / 2) != (port - 1)))
	{
	  fprintf (stderr, "Module not compatible with specified port\n");
	  return false;
	}
      page = mod1_page.Page;
    }
  else if (mod1_page.Page == POSITION_ANY)
    {
      if (port == -1)
	page = 8;
      else
	page = 8 + 2 * (port - 1);
      if (sim_get_page_info (sim, mod1_page.Bank - 1, page, NULL, NULL, NULL))
	page++;
    }
  else if ((mod1_page.Page == POSITION_EVEN) ||
	   (mod1_page.Page == POSITION_LOWER))
    {
      if (port == -1)
	page = 8;
      else
	page = 8 + 2 * (port - 1);
    }
  else if ((mod1_page.Page == POSITION_ODD) ||
	   (mod1_page.Page == POSITION_UPPER))
    {
      if (port == -1)
	page = 9;
      else
	page = 9 + 2 * (port - 1);
    }
  else
    {
      fprintf (stderr, "Unsupported ROM page location in MOD1 file\n");
      return false;
    }

  if ((bank == 0) &&
      mod1_page.RAM && 
      sim_get_page_info (sim, bank, page, NULL, NULL, NULL)
#ifdef NP_NATIVE
      && !sim_page_is_rambox(sim,bank,page)
#endif
      )
    {
      // HEPAX RAM overlaid by ROM
      bank = 4;  // HIDDEN_BANK, which isn't visible here, alas
    }

  if (! sim_create_page (sim, bank, page, mod1_page.RAM, module))
    {
      fprintf (stderr, "Can't load ROM page as bank %d page %x, address space occupied\n", bank + 1, page);
      return false;
    }

#ifdef NP_NATIVE
  if (!sim_set_rom_page_origin(sim, bank, page, (unsigned)source_page)) return false;
#endif

  addr = page << 12;

  if (mod1_page.BankGroup)
    {
      if (! bank_group [mod1_page.BankGroup])
	bank_group [mod1_page.BankGroup] = sim_create_bank_group (sim);
      sim_set_bank_group (sim, bank_group [mod1_page.BankGroup], addr);
    }

#ifdef NP_NATIVE
  sim_set_page_bank_group(sim,bank,page,mod1_page.BankGroup?bank_group[mod1_page.BankGroup]:0);
#endif

  for (i = 0; i < 5120; i += 5)
    {
      rom_word_t data;

      data = (((mod1_page.Image [i + 1] & 0x03) << 8) |
	      (mod1_page.Image [i]));
      if (! sim_load_mod1_rom_word (sim, bank, addr++, data))
				    
        return false;

      data = (((mod1_page.Image [i + 2] & 0x0f) << 6) |
	      ((mod1_page.Image [i + 1] & 0xfc) >> 2));
      if (! sim_load_mod1_rom_word (sim, bank, addr++, data))
				    
        return false;

      data = (((mod1_page.Image [i + 3] & 0x3f) << 4) |
	      ((mod1_page.Image [i + 2] & 0xf0) >> 4));
      if (! sim_load_mod1_rom_word (sim, bank, addr++, data))
				    
        return false;

      data = ((mod1_page.Image [i + 4] << 2) |
	      ((mod1_page.Image [i + 3] & 0xc0) >> 6));
      if (! sim_load_mod1_rom_word (sim, bank, addr++, data))
				    
        return false;
    }

  addr = page << 12;

  // write-enable the page only if page in mod1 file is marked as both RAM
  // and not write protected
  sim_set_rom_write_enable (sim,
			    bank,
			    addr,
			    mod1_page.RAM && ! mod1_page.WriteProtect);

  return true;
}


struct plugin_module_t
{
  struct plugin_module_t *next;
  struct plugin_module_t *prev;
  char *path;
  char *name;
  int port;
  chip_t *chip;
  mod1_file_header_t header;
#ifdef NP_NATIVE
  sim_private_label *labels;
  unsigned label_count;
  char digest[65];
  unsigned ram_blocks;  /* HP-41 RAM blocks this module created (sim_hp41_ram_blocks) */
#endif
};

#ifdef NP_NATIVE
/* HP-41 RAM supplied by plug-in modules, as blocks of the Nut data space.
   Blocks 0-3 are the four 64-register main-memory blocks; an 82106A Memory
   Module answers at its port's block (82106A guide 82106-90006: "if you
   insert a memory module into port 1 and then one into port 3, there will be
   a gap of 64 registers in memory"; HP-41C/41CV Operating Manual 00041-90328
   pp. 20-23), the 82170A Quad Memory Module at all four "in any port".
   Block 4 is the 82180A's 127 extended-memory registers (any port), blocks
   5 and 6 the two 82181A Extended Memory Modules, chosen by port column: the
   82180A manual p. 20 stores data "first ... in the extended memory module in
   calculator port 1 or 3", and two modules must not be stacked (p. 8,
   82181-90001 p. 1). Port addressing applies to MODs whose PartNumber is
   82106A or 82181A; all others (the 82180A, custom memory MODs, modules
   without a port) take the first free blocks in order as V41 R9O did. */
const addr_t sim_hp41_ram_block_base[SIM_HP41_RAM_BLOCKS]={0x100,0x140,0x180,0x1c0,0x040,0x201,0x301};
const addr_t sim_hp41_ram_block_size[SIM_HP41_RAM_BLOCKS]={0x40,0x40,0x40,0x40,0x80,0xef,0xef};
unsigned sim_hp41_ram_present(sim_t *sim) {
  unsigned mask=0;uint64_t unused;
  for(unsigned b=0;b<SIM_HP41_RAM_BLOCKS;b++)
    if(sim_read_ram(sim,sim_hp41_ram_block_base[b],&unused))mask|=1u<<b;
  return mask;
}
/* V41 R9O and Nonpareil 0.15: the next blocks after the contiguous ones. */
unsigned sim_hp41_ram_blocks_by_count(unsigned mem,unsigned xmem,unsigned present) {
  unsigned main=0,ext=0,mask=0;
  while(main<4 && present>>main&1)main++;
  while(ext<3 && present>>(4+ext)&1)ext++;
  if(main+mem>4 || ext+xmem>3)return 0;
  for(unsigned n=0;n<mem;n++)mask|=1u<<(main+n);
  for(unsigned n=0;n<xmem;n++)mask|=1u<<(4+ext+n);
  return mask;
}
/* part is the MOD PartNumber (not necessarily NUL-terminated within 20). */
static bool part_is(const char *part,const char *want) {
  return part && !strncmp(part,want,20) ;
}
unsigned sim_hp41_ram_blocks(unsigned mem,unsigned xmem,const char *part,int port,unsigned present) {
  if(!mem && !xmem)return 0;
  bool in_port=port>=1 && port<=4;
  unsigned mask;
  if(mem==4 && !xmem)mask=0x0fu;                                     /* 82170A, any port */
  else if(mem==1 && !xmem && in_port && part_is(part,"82106A"))mask=1u<<(port-1);
  else if(!mem && xmem==1 && in_port && part_is(part,"82181A"))mask=1u<<(port&1?5:6);
  else return sim_hp41_ram_blocks_by_count(mem,xmem,present);       /* as V41 R9O */
  return mask&present?0:mask;
}
#endif

static bool sim_read_mod1_file (sim_t              *sim,
				plugin_module_t    *module,
				FILE               *f,
				int port,   // 1..4, -1 for not port-based
				bool               mem_only,
				mod1_file_header_t *header)
{
  size_t file_size;
  int i;

  for (i = 1; i <= MAX_BANK_GROUP; i++)
    bank_group [i] = 0;

  fseek (f, 0, SEEK_END);
  file_size = ftell (f);
  fseek (f, 0, SEEK_SET);

  if (! mod1_read_file_header (f, header))
    {
      fprintf (stderr, "Can't read MOD1 file header\n");
      return false;
    }

  if (! mod1_validate_file_header (header, file_size))
    {
      fprintf (stderr, "Unrecognized or inconsistent values in MOD1 file header\n");
      return false;
    }

#ifdef NP_NATIVE
  if (!mod1_image_digest(f, module->digest)) return false;
  /* Preflight capabilities before changing ROM or RAM. */
  if (header->Hardware != HARDWARE_NONE && header->Hardware != HARDWARE_TIMER &&
      header->Hardware != HARDWARE_INFRARED && header->Hardware != HARDWARE_PRINTER && header->Hardware != HARDWARE_HPIL && header->Hardware != HARDWARE_HEPAX && header->Hardware != HARDWARE_WWRAMBOX &&
      header->Hardware != HARDWARE_CARDREADER && header->Hardware != HARDWARE_WAND)
    return false;
#ifdef NP_LITE_CORE
  if (header->Hardware == HARDWARE_INFRARED || header->Hardware == HARDWARE_HPIL)
    return false;
#endif
  if(header->Hardware==HARDWARE_WWRAMBOX) {
    if(header->HeaderCustom[0]>3)return false;
    for(plugin_module_t *m=sim_get_next_module(sim,NULL);m;m=sim_get_next_module(sim,m))
      if(plugin_module_get_hardware(m)==HARDWARE_WWRAMBOX)return false;
  }
  int rom_pages=mod1_rom_page_count(f,header,NULL);
  if(rom_pages<0)return false;
  bool hepax_memory=header->Hardware==HARDWARE_HEPAX && rom_pages==0;
  chip_type_t exclusive = hepax_memory ? CHIP_NUT_CPU :
                          header->Hardware == HARDWARE_HEPAX ? CHIP_HEPAX :
                          header->Hardware == HARDWARE_TIMER ? CHIP_PHINEAS :
                          header->Hardware == HARDWARE_PRINTER ? CHIP_HELIOS :
                          header->Hardware == HARDWARE_HPIL ? CHIP_GRAPENUTS :
                          header->Hardware == HARDWARE_INFRARED ? CHIP_BLINKY :
                          header->Hardware == HARDWARE_CARDREADER ? CHIP_HYSTER : CHIP_NUT_CPU;
  if (exclusive != CHIP_NUT_CPU)
    for (chip_t *chip=sim_get_next_chip(sim,NULL);chip;chip=sim_get_next_chip(sim,chip))
      if(sim_get_chip_info(sim,chip)->type==exclusive ||
         (exclusive==CHIP_BLINKY && sim_get_chip_info(sim,chip)->type==CHIP_HELIOS) ||
         (exclusive==CHIP_HELIOS && sim_get_chip_info(sim,chip)->type==CHIP_BLINKY))return false;
  char part[21]={0};memcpy(part,header->PartNumber,20);
  for(int k=19;k>=0 && (part[k]==' '||!part[k]);k--)part[k]=0;
  unsigned ram_blocks=sim_hp41_ram_blocks(header->MemModules,header->XMemModules,
                                          part,port,sim_hp41_ram_present(sim));
  if((header->MemModules || header->XMemModules) && !ram_blocks)return false;
#endif

#ifdef NP_NATIVE
  uint8_t placement[255];
  if (!native_module_placement(sim,f,header,port,placement)) return false;
#endif
  for (i = 0; i < header->NumPages; i++)
    if (! sim_read_mod1_page (sim, module, f, port, header->FileFormat[3] == '2',
#ifdef NP_NATIVE
                             placement[i]
#else
                             -1
#endif
                             , i))
      return false;

#ifdef NP_NATIVE
  for(unsigned b=0;b<SIM_HP41_RAM_BLOCKS;b++)
    if(ram_blocks>>b&1)sim_create_ram(sim,sim_hp41_ram_block_base[b],sim_hp41_ram_block_size[b]);
  module->ram_blocks=ram_blocks;
#endif
  if (mem_only)
    return true;

  switch (header->Hardware)
    {
    case HARDWARE_NONE:
#ifdef NP_NATIVE
    case HARDWARE_WWRAMBOX: /* page-local Nut bank latch; no separate chip */
    case HARDWARE_WAND:     /* Nut callback installed once the module is linked */
#endif
      break;

#ifdef NP_NATIVE
    case HARDWARE_CARDREADER:
      return sim_add_chip(sim,module,CHIP_HYSTER,0,0,NULL,NULL) != NULL;
    case HARDWARE_INFRARED:
      (void)sim_add_chip(sim,module,CHIP_BLINKY,0,0,NULL,NULL);
      break;
    case HARDWARE_HPIL:
      (void)sim_add_chip(sim,module,CHIP_GRAPENUTS,0,0,NULL,NULL);
      break;
#endif
    case HARDWARE_TIMER:
      (void) sim_add_chip (sim,
			   module,
			   CHIP_PHINEAS,
			   0,  // index
			   0,  // flags
			   NULL,
			   NULL);
      break;

    case HARDWARE_PRINTER:
      (void) gui_printer_install (sim,
				  module,
				  CHIP_HELIOS,
				  0,   // index
				  (HAS_PAPER_ADVANCE_BUTTON +
				   HAS_PRINT_BUTTON +
				   HAS_MODE_SWITCH));
      break;

    case HARDWARE_HEPAX:
#ifdef NP_NATIVE
      if (hepax_memory)
        break;  /* RAM only: the installed HEPAX (if any) drives it */
#endif
      (void) sim_add_chip (sim,
			   module,
			   CHIP_HEPAX,
			   port,  // index - use for HEPAX port #
			   0,  // flags
			   NULL,
			   NULL);
      break;

    default:
      if ((header->Hardware <= HARDWARE_MAX) &&
	  mod1_hardware_name [header->Hardware])
	fprintf (stderr, "Unsupported hardware: %s\n",
		 mod1_hardware_name [header->Hardware]);
      else
	fprintf (stderr, "Unsupported hardware type %d\n",
		 header->Hardware);
#if 1
      break;  // for debugging, allow unsupported hardware
#else
      return false;
#endif
    }

  return true;
}


#if 0
bool sim_read_object_file (sim_t *sim, char *fn)
{
  FILE *f;
  bank_t bank;
  bank_mask_t bank_mask;
  addr_t addr;
  rom_word_t opcode;
  int count = 0;
  char buf [80];
  char magic [4];
  bool eof, error;

  f = fopen (fn, "rb");
  if (! f)
    {
      fprintf (stderr, "error opening object file\n");
      return (false);
    }

  if (fread_bytes (f, magic, sizeof (magic), & eof, & error) != sizeof (magic))
    {
      fprintf (stderr, "error reading object file\n");
      return (false);
    }

  if (strncmp (magic, "MOD1", sizeof (magic)) == 0)
    return sim_read_mod1_file (sim, f, -1, false);

  // switch from binary to text mode, and rewind

#if 0
  f = freopen (NULL, "r", f);
#else
  // Apparently many C libraries, including those from FreeBSD and Microsoft
  // have freopen() implementations that are non-compliant with the
  // C standard, which allows NULL for the filename if you're reopening an
  // existing file handle.
  f = freopen (fn, "r", f);
#endif
  if (! f)
    {
      fprintf (stderr, "error reopening object file\n");
      return (false);
    }

  while (fgets (buf, sizeof (buf), f))
    {
      trim_trailing_whitespace (buf);
      if (! buf [0])
	continue;
      if (sim->proc->parse_object_line (buf, & bank_mask, & addr, & opcode))
	{
	  for (bank = 0; bank < sim->proc->get_max_rom_bank (sim); bank++)
	    if (bank_mask & (1 << bank))
	      {
		if (! sim_write_rom (sim, bank, addr, & opcode))
		  fatal (3, "can't load ROM word at bank %d address %o\n", bank, addr);
	      }
	  count++;
	}
    }

#if 1
  fprintf (stderr, "read %d words from '%s'\n", count, fn);
#endif
  return (true);
}
#endif


bool sim_read_listing_file (sim_t *sim, char *fn)
{
  FILE *f;
  bank_t bank;
  bank_mask_t bank_mask;
  addr_t addr;
  rom_word_t opcode;
  rom_word_t obj_opcode;
  int count = 0;
  char buf [80];

  f = fopen (fn, "r");
  if (! f)
    {
      fprintf (stderr, "error opening listing file\n");
      return (false);
    }

  while (fgets (buf, sizeof (buf), f))
    {
      trim_trailing_whitespace (buf);
      if (sim->proc->parse_listing_line (buf, & bank_mask, & addr, & opcode))
	{
	  for (bank = 0; bank < sim->proc->get_max_rom_bank (sim); bank++)
	    if (bank_mask & (1 << bank))
	      {
		int i = bank * sim->proc->get_rom_page_size (sim) + addr;
		if (sim_read_rom (sim, bank, addr, & obj_opcode))
		  {
		    fprintf (stderr, "listing line for which there was no code in object file, bank %d address %o\n",
			     bank, addr);
		    fprintf (stderr, "src: %s\n", sim->source [i]);
		  }
		if (obj_opcode != opcode)
		  {
		    fprintf (stderr, "listing line for which object code does not match object file, bank %d address %o\n",
			     bank, addr);
		    fprintf (stderr, "src: %s\n", sim->source [i]);
		    fprintf (stderr, "object file: %04o\n", obj_opcode);
		  }
		sim->source   [i] = newstr (& buf [0]);
	      }
	  count++;
	}
    }

#if 0
  fprintf (stderr, "read %d words from '%s'\n", count, fn);
#endif
  return (true);
}



#ifdef NP_NATIVE
unsigned plugin_module_get_ram_blocks(plugin_module_t *m) {return m?m->ram_blocks:0;}
unsigned plugin_module_get_hardware(plugin_module_t *m) {return m?m->header.Hardware:HARDWARE_NONE;}
unsigned plugin_module_get_rambox_bank(plugin_module_t *m) {return m && m->header.Hardware==HARDWARE_WWRAMBOX?m->header.HeaderCustom[0]:0;}
bool plugin_module_set_rambox_bank(plugin_module_t *m,unsigned bank) {
  if(!m || m->header.Hardware!=HARDWARE_WWRAMBOX || bank>3)return false;
  m->header.HeaderCustom[0]=(uint8_t)bank;return true;
}
#endif

plugin_module_t *plugin_module_get_by_port (sim_t *sim,
					    int port)
{
  plugin_module_t *module;

  for (module = sim->first_module; module; module = module->next)
    {
      if (module->port == port)
	return module;
    }
  return NULL;
}

int plugin_module_get_port (plugin_module_t *module)
{
  return module->port;
}

char *plugin_module_get_path (plugin_module_t *module)
{
  return module->path;
}

#ifdef NP_NATIVE
const sim_private_label *plugin_module_labels(plugin_module_t *module, unsigned *count)
{
  *count = module->label_count;
  return module->labels;
}

/* The sidecar belongs to this installed image. Parse once, discard the
 * entire table on an invalid row, and release it with the module. */
static void read_private_labels(plugin_module_t *module)
{
  size_t size = strlen(module->path) + sizeof ".sym";
  char *path = malloc(size);
  if (!path) return;
  snprintf(path, size, "%s.sym", module->path);
  FILE *f = fopen(path, "r");
  free(path);
  if (!f) return;
  char line[180];
  sim_private_label *labels = NULL;
  unsigned count = 0, capacity = 0;
  if (!fgets(line, sizeof line, f)) goto done;
  line[strcspn(line, "\r\n")] = 0;
  if (strcmp(line, module->digest)) goto done;
  while (fgets(line, sizeof line, f)) {
    if (!strchr(line, '\n') && !feof(f)) goto done;
    if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
    sim_private_label entry;
    char origin[180], bank[180], offset[180], extra;
    if (sscanf(line, "%179s %179s %179s %63s %c", origin, bank, offset, entry.name, &extra) != 4 ||
        strlen(origin) > 3 || strspn(origin, "0123456789") != strlen(origin) ||
        strlen(bank) != 1 || !strchr("1234", bank[0]) ||
        strlen(offset) != 3 || strspn(offset, "0123456789abcdefABCDEF") != 3) goto done;
    entry.origin = strtoul(origin, NULL, 10);
    entry.bank = bank[0] - '1';
    entry.offset = strtoul(offset, NULL, 16);
    if (entry.origin >= module->header.NumPages || count >= 4096 ||
        strspn(entry.name,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.$-") != strlen(entry.name)) goto done;
    for (unsigned i=0;i<count;i++)
      if (labels[i].origin == entry.origin && labels[i].bank == entry.bank && labels[i].offset == entry.offset) goto done;
    if (count == capacity) {
      capacity = capacity ? capacity*2 : 16;
      sim_private_label *next = realloc(labels, capacity * sizeof *labels);
      if (!next) goto done;
      labels = next;
    }
    labels[count++] = entry;
  }
  if (!ferror(f)) {
    module->labels = labels;
    module->label_count = count;
    labels = NULL;
  }
done:
  free(labels);
  fclose(f);
}
const char *plugin_module_get_digest(plugin_module_t *module)
{
  return module->digest;
}
#endif

char *plugin_module_get_name (plugin_module_t *module)
{
  return module->name;
}


plugin_module_t *sim_install_module (sim_t *sim,
				     char *fn,
				     int port,
				     bool mem_only)
{
  FILE *f;
  plugin_module_t *module;

  if (!NP_HAS_HP41) return NULL;

  plugin_module_t *existing = plugin_module_get_by_port(sim,port);
  if(existing)return !strcmp(existing->path,fn)?existing:NULL;
  f = fopen (fn, "rb");
  if (! f)
    return false;

  module = alloc (sizeof (plugin_module_t));

  if (! sim_read_mod1_file (sim, module, f, port, mem_only, & module->header))
    {
      /* Exact ownership includes pages hidden beneath later modules. */
#ifdef NP_NATIVE
      if(sim->arch==ARCH_NUT)sim_remove_module_pages(sim,module);
      else
#endif
      for (int bank=0; bank<sim_get_max_rom_bank(sim); bank++)
        for (int page=0; page<sim_get_max_rom_addr(sim)/sim_get_rom_page_size(sim); page++) {
          plugin_module_t *owner=NULL;
          if (sim_get_page_info(sim,bank,page,&owner,NULL,NULL) && owner==module)
            sim_destroy_page(sim,bank,page);
        }
      free (module);
      fclose (f);
      return NULL;
    }

  fclose (f);

  module->path = newstr (fn);

  module->name = newstrn (module->header.Title,
			  sizeof (module->header.Title));

  module->port = port;

  // add module at tail of list
  if (sim->last_module)
    {
      module->prev = sim->last_module;
      sim->last_module->next = module;
    }
  else
    sim->first_module = module;

  sim->last_module = module;
#ifdef NP_NATIVE
  read_private_labels(module);
  sim_rambox_reconfigure(sim);
#ifndef NP_LITE_CORE
  if (module->header.Hardware == HARDWARE_WAND) sim_wand_reconfigure(sim);
#endif
  sim->changed = true;
#endif

  return module;
}


bool sim_remove_module (sim_t *sim,
			plugin_module_t *module)
{
  chip_t * chip;
  plugin_module_t *m2;
  int page, max_page;
  int page_size;
  int bank, max_bank;

#ifdef NP_NATIVE
  /* Main/X-memory ownership removal still needs a full configuration rebuild. */
  if(!module || module->header.MemModules || module->header.XMemModules)return false;
  if(sim->arch==ARCH_NUT) {
    /* Peripheral CPU callbacks outlive chip removal unless the simulator is
       rebuilt. Keep this primitive limited to page-only modules. */
    for(chip=sim->first_chip;chip;chip=chip->next)
      if(chip->module==module)return false;
    sim_program_remove_module(sim,module);
    sim_remove_module_pages(sim,module);
    sim_record_rom_changed(sim, "Module removed");
    sim->changed = true;
    if(module->prev)module->prev->next=module->next;else sim->first_module=module->next;
    if(module->next)module->next->prev=module->prev;else sim->last_module=module->prev;
#ifndef NP_LITE_CORE
    if (module->header.Hardware == HARDWARE_WAND) sim_wand_reconfigure(sim);
#endif
    free(module->labels);free(module->name);free(module->path);free(module);
    return true;
  }
#endif

  max_bank = sim_get_max_rom_bank (sim);
  page_size = sim_get_rom_page_size (sim);
  max_page = sim_get_max_rom_addr (sim) / page_size;

  for (chip = sim->first_chip; chip; chip = chip->next)
    {
      chip_t *next_chip = chip->next;
      if (chip->module != module)
	continue;
      sim_remove_chip (sim, chip);
      chip = next_chip;
    }

  // $$$ remove RAM

  // remove ROM
  for (page = 0; page < max_page; page++)
    for (bank = 0; bank < max_bank; bank++)
      if (sim_get_page_info (sim, bank, page, & m2, NULL, NULL) &&
	  (m2 == module))
	sim_destroy_page (sim, bank, page);

#ifdef NP_NATIVE
  free(module->labels);
#endif
  if (module->name)
    free (module->name);
  free (module);

  return false;  // $$$ not yet implemented
}


// Sends a command from the GUI thread to the sim thread, and waits
// for a reply.
#ifndef NP_NATIVE
static void send_cmd_to_sim_thread (sim_t *sim, gpointer msg)
{
  gpointer msg2;
  g_async_queue_push (sim->thread_vars->cmd_q, msg);
  msg2 = g_async_queue_pop (sim->thread_vars->reply_q);
  if (msg2 != msg)
    fatal (2, "async reply != msg\n");
}

#else
static void handle_sim_cmd (sim_t *, sim_msg_t *);
static void send_cmd_to_sim_thread(sim_t *sim, gpointer msg)
{
  handle_sim_cmd(sim, msg);
  if (sim->single_cycle_flag) { sim->single_cycle_flag = false; sim->proc->execute_cycle(sim); }
  if (sim->single_inst_flag) { sim->single_inst_flag = false; sim->proc->execute_instruction(sim); }
}
#endif


static void cmd_read_register (sim_t     *sim,
			       sim_msg_t *msg)
{
  const chip_detail_t *chip_detail;
  const reg_detail_t *reg_detail;
  uint8_t *addr;
  uint64_t *result_val;
  reg_accessor_t *get_fn;

  msg->reply = ARG_RANGE_ERROR;

  chip_detail = msg->chip->chip_detail;

  if (msg->arg1 >= chip_detail->reg_count)
    return;
  reg_detail = & chip_detail->reg_detail [msg->arg1];
  if (msg->arg2 >= reg_detail->info.array_element_count)
    return;

  addr = (((uint8_t *) msg->chip->chip_data) +
	  reg_detail->offset + msg->arg2 * reg_detail->size);
  result_val = msg->data;

  if (reg_detail->get)
    get_fn = reg_detail->get;
  else
    get_fn = & get_reg;

  if (get_fn (sim,
	      msg->chip,
	      addr,
	      reg_detail->size,
	      result_val,
	      reg_detail->accessor_arg))
    msg->reply = OK;
}


static void cmd_write_register (sim_t     *sim,
				sim_msg_t *msg)
{
  const chip_detail_t *chip_detail;
  const reg_detail_t *reg_detail;
  uint8_t *addr;
  uint64_t *source_val;
  reg_accessor_t *set_fn;

  msg->reply = ARG_RANGE_ERROR;

  chip_detail = msg->chip->chip_detail;

  if (msg->arg1 >= chip_detail->reg_count)
    return;
  reg_detail = & chip_detail->reg_detail [msg->arg1];
  if (msg->arg2 >= reg_detail->info.array_element_count)
    return;

  addr = (((uint8_t *) msg->chip->chip_data) +
	  reg_detail->offset + msg->arg2 * reg_detail->size);
  source_val = msg->data;

  if (reg_detail->set)
    set_fn = reg_detail->set;
  else
    set_fn = & set_reg;

  if (set_fn (sim,
	      msg->chip,
	      addr,
	      reg_detail->size,
	      source_val,
	      reg_detail->accessor_arg))
    msg->reply = OK;
}


static void cmd_set_bank_group (sim_t *sim, sim_msg_t *msg)
{
  if (! sim->proc->set_bank_group)
    msg->reply = UNIMPLEMENTED;
  else if (sim->proc->set_bank_group (sim, msg->arg1, msg->addr))
    msg->reply = OK;
  else
    msg->reply = ARG_RANGE_ERROR;
}

static void cmd_read_rom (sim_t *sim, sim_msg_t *msg)
{
  if (sim->proc->read_rom (sim, msg->arg1, msg->addr, msg->data))
    msg->reply = OK;
  else
    msg->reply = ARG_RANGE_ERROR;
}


static void cmd_write_rom (sim_t *sim, sim_msg_t *msg)
{
  if (sim->proc->write_rom (sim, msg->arg1, msg->addr, msg->data))
    msg->reply = OK;
  else
    msg->reply = ARG_RANGE_ERROR;
}


static void cmd_set_rom_write_enable (sim_t *sim, sim_msg_t *msg)
{
  if (! sim->proc->set_rom_write_enable)
    msg->reply = UNIMPLEMENTED;
  else if (sim->proc->set_rom_write_enable (sim, 
					    msg->arg1,   // bank
					    msg->addr,   // addr
					    msg->b))     // write_enable
    msg->reply = OK;
  else
    msg->reply = ARG_RANGE_ERROR;
}


static void cmd_read_ram (sim_t *sim, sim_msg_t *msg)
{
  if ((msg->b || !sim->proc->ram_installed || sim->proc->ram_installed (sim, msg->addr)) &&
      sim->proc->read_ram && sim->proc->read_ram (sim, msg->addr, msg->data))
    msg->reply = OK;
  else
    msg->reply = ARG_RANGE_ERROR;
}


static void cmd_write_ram (sim_t *sim, sim_msg_t *msg)
{
  if ((msg->b || !sim->proc->ram_installed || sim->proc->ram_installed (sim, msg->addr)) &&
      sim->proc->write_ram && sim->proc->write_ram (sim, msg->addr, msg->data))
    msg->reply = OK;
  else
    msg->reply = ARG_RANGE_ERROR;
}


static void cmd_event (sim_t *sim, sim_msg_t *msg)
{
  chip_event (sim,
	      msg->chip,
	      msg->event,
	      msg->arg1,
	      msg->arg2,
	      msg->data);
}


plugin_module_t *chip_get_module (chip_t *chip)
{
  return chip->module;
}


static void cmd_add_chip (sim_t *sim, sim_msg_t *msg)
{
  chip_type_info_t *chip_type_info;

  msg->reply = ARG_RANGE_ERROR;
  msg->chip = NULL;

  chip_type_info = get_chip_type_info (msg->chip_type);

  if (chip_type_info->chip_install_fn)
    {
      msg->chip = chip_type_info->chip_install_fn (sim,
						   msg->module,
						   msg->chip_type,
						   msg->arg1,  // index
						   msg->arg2); // flags
    }
  else
    fatal (3, "don't know how to add chip of type %d\n", msg->chip_type);

  if (msg->chip)
    msg->reply = OK;
}


static void cmd_remove_chip (sim_t *sim,
			     sim_msg_t *msg)
{
  // send chip event
  chip_event (sim, msg->chip, event_remove_chip, 0, 0, NULL);

  // free chip structure
  remove_chip (msg->chip);

  msg->reply = OK;
}


sim_cmd_t current_sim_cmd;  // debug


static void handle_sim_cmd (sim_t *sim, sim_msg_t *msg)
{
  current_sim_cmd = msg->cmd;
  msg->reply = UNIMPLEMENTED;
  switch (msg->cmd)
    {
    case CMD_ADD_CHIP:
      cmd_add_chip (sim, msg);
      break;
    case CMD_REMOVE_CHIP:
      cmd_remove_chip (sim, msg);
      break;
    case CMD_EVENT:
      cmd_event (sim, msg);
      msg->reply = OK;
      break;
    case CMD_QUIT:
      sim->quit_flag = true;
      msg->reply = OK;
      break;
    case CMD_SET_IO_PAUSE_FLAG:
      sim->io_pause_flag = msg->b;
      sim->thread_vars->last_run_time_us = get_elapsed_time_us();
      msg->reply = OK;
      break;
    case CMD_GET_IO_PAUSE_FLAG:
      msg->b = sim->io_pause_flag;
      msg->reply = OK;
      break;
    case CMD_READ_REGISTER:
      cmd_read_register (sim, msg);
      break;
    case CMD_WRITE_REGISTER:
      cmd_write_register (sim, msg);
      break;
    case CMD_SET_BANK_GROUP:
      cmd_set_bank_group (sim, msg);
      break;
    case CMD_READ_ROM:
      cmd_read_rom (sim, msg);
      break;
    case CMD_WRITE_ROM:
      cmd_write_rom (sim, msg);
      break;
    case CMD_SET_ROM_WRITE_ENABLE:
      cmd_set_rom_write_enable (sim, msg);
      break;
    case CMD_READ_RAM:
      cmd_read_ram (sim, msg);
      break;
    case CMD_WRITE_RAM:
      cmd_write_ram (sim, msg);
      break;
    case CMD_GET_CYCLE_COUNT:
      msg->cycle_count = sim->cycle_count;
      msg->reply = OK;
      break;
    case CMD_SET_CYCLE_COUNT:
      sim->cycle_count = msg->cycle_count;
      msg->reply = OK;
      break;
    case CMD_SET_RUN_FLAG:
#ifdef NP_NATIVE
      if (!msg->b) {
        sim_program_time_stop(sim);
        sim_cancel_run_to(sim);
        sim->resume_at_breakpoint = false;
      } else if (sim->record && !sim->run_flag) {
        if (sim->record->program_executing) sim_program_time_start(sim);
        sim->record->stop_reason = NULL;
        sim->record->event_hits = 0;
        sim->record->event_pending = false;
      }
#endif
      sim->run_flag = msg->b;
      sim->thread_vars->last_run_time_us = get_elapsed_time_us();
      msg->reply = OK;
      break;
    case CMD_GET_RUN_FLAG:
      msg->b = sim->run_flag;
      msg->reply = OK;
      break;
#if 1 || defined(HAS_DEBUGGER)
    case CMD_SET_DEBUG_FLAG:
      if (msg->b)
	sim->debug_flags |= (1 << msg->arg1);
      else
	sim->debug_flags &= ~ (1 << msg->arg1);
      msg->reply = OK;
      break;
    case CMD_GET_DEBUG_FLAG:
      msg->b = ((sim->debug_flags & (1 << msg->arg1)) != 0);
      msg->reply = OK;
      break;
#endif // HAS_DEBUGGER
    case CMD_SINGLE_CYCLE:
      // $$$ Allow step while runflag is true?
      sim->single_cycle_flag = true;
      msg->reply = OK;
      break;
    case CMD_SINGLE_INST:
      // $$$ Allow step while runflag is true?
      sim->single_inst_flag = true;
      msg->reply = OK;
      break;
    case CMD_SET_BREAKPOINT:
      break;
    case CMD_GET_DISPLAY_UPDATE:
      sim_send_display_update_to_gui (sim);
      msg->reply = OK;
      break;
    default:
      msg->reply = BAD_CMD;
    }
  #ifndef NP_NATIVE
  g_async_queue_push (sim->thread_vars->reply_q, msg);
  #endif
  current_sim_cmd = CMD_NONE;
}


void sim_run (sim_t *sim)
{
  int inst_count;

  /* compute how many microinstructions we want to execute */
  uint64_t now_us = get_elapsed_time_us();
  uint64_t usec = now_us - sim->thread_vars->last_run_time_us;
  inst_count = usec * sim->words_per_usec;
  if (inst_count > MAX_INST_BURST)
    inst_count = MAX_INST_BURST;
#if 0
  printf ("usec %" PRIu64 ", inst_count %d\n", used, inst_count);
#endif

  /* execute the microinstructions */
  while (inst_count--)
    {
      if (! sim->proc->execute_instruction (sim))
	break;
    }

  // Remember when we ran
  sim->thread_vars->last_run_time_us = now_us;
}


#ifndef NP_NATIVE
gpointer sim_thread_func (gpointer data)
{
  sim_t *sim = (sim_t *) data;
  sim_msg_t *msg;

  while (! sim->quit_flag)
    {
      if ((! sim->io_pause_flag) && sim->run_flag)
	msg = g_async_queue_timeout_pop (sim->thread_vars->cmd_q,
					 JIFFY_USEC);
      else
	msg = g_async_queue_pop (sim->thread_vars->cmd_q);

      if (msg)
	{
	  handle_sim_cmd (sim, msg);
	  continue;
	}

      if (sim->io_pause_flag)
	continue;

      if (sim->single_cycle_flag)
	{
	  sim->proc->execute_cycle (sim);
	  sim->single_cycle_flag = false;
	}
      else if (sim->single_inst_flag)
	{
	  sim->proc->execute_instruction (sim);
	  sim->single_inst_flag = false;
	}
      else if (sim->run_flag)
	sim_run (sim);

      // handle_io (sim);
    }

  return (NULL);  // Exit thread
}


static void prefill_gui_cmd_q (GAsyncQueue *q, int count)
{
  while (count--)
    {
      gui_msg_t *msg = alloc (sizeof (gui_msg_t));
      g_async_queue_push (q, msg);
    }
}


static gboolean gui_cmd_callback (gpointer data)
{
  gui_msg_t *msg = (gui_msg_t *) data;
  sim_t *sim = msg->sim;

  switch (msg->cmd)
    {
    case CMD_DISPLAY_UPDATE:
      sim->display_update_callback (sim->display_update_callback_ref,
				    msg->display_digits,
				    msg->display_segments);
      break;
    case CMD_CHIP_ASYNC_MSG:
      if (msg->chip->callback_fn)
	msg->chip->callback_fn (sim,
				msg->chip,
				msg->chip->callback_ref,
				msg->data);
      break;
    case CMD_DEBUG_TRACE_MSG:
      if (sim->debug_trace_callback)
	sim->debug_trace_callback (sim->debug_trace_callback_ref,
				   msg->data);
      break;
    case CMD_BREAKPOINT_HIT:
      break;
    }
  return (true);
}


#endif

#ifdef NP_NATIVE
/* Word addresses in the distributed firmware. Each marker belongs to the
 * pause path itself. In particular, watch the 41's outer PSE poll (not its
 * shared keyboard delay), and the 67/97's taken CRC pause-flag branch
 * (not their ordinary display/key scan). interval covers one pass including
 * conditional key/timer polls, in emulated word times. */
static void configure_pse(sim_t *sim)
{
  static const struct { const char *model; addr_t pc; bank_t bank; unsigned interval; } loops[] = {
    {"25",0x0c0,0,4}, {"25c",0x0c0,0,4},       /* pause2 */
    {"19c",0xbf6,0,2}, {"29c",0xbf6,0,2},
    {"33e",0x5c2,0,2}, {"33c",0x5c2,0,2}, {"34c",0x708,1,2},
    {"38e",0xd49,0,2}, {"38c",0x7ef,1,2},
    {"67",00263,0,24}, {"97",00244,0,24},
    {"95c",00240,0,20}, /* L0244 in 95c.asm, reached with s2 set */
    {"41c",0x19c,0,96}, {"41cv",0x19c,0,96}, {"41cx",0x19c,0,96},
    {"10c",0xc09,0,2}, {"11c",0xd14,0,2},
    {"12c",0xd9a,0,2}, {"12c-improved",0xd9a,0,2},
    {"15c",0xd7c,0,2}, {"15c-ce",0xd7c,0,2}, {"15c-192",0xd7c,0,2},
    {"16c",0xc6d,0,2}, {"16c-plus",0xc6d,0,2}, {"16c-extended",0xc6d,0,2}
  };
  sim->pse_pc = (addr_t)-1;
  sim->pse_last = UINT64_MAX; /* no pause instruction observed yet */
  sim->realtime_pc = (addr_t)-1;
  sim->realtime_tone = false;
  sim->realtime_until = 0;
  const char *model = calcdef_get_model_name(sim->calcdef);
  for (unsigned i = 0; i < sizeof loops / sizeof *loops; ++i)
    if (model && !strcasecmp(model,loops[i].model)) {
      sim->pse_pc = loops[i].pc;
      sim->pse_bank = loops[i].bank;
      sim->pse_interval = loops[i].interval;
      break;
    }
  /* The HP-41 catalogs (CAT 1-3, and the CX's) wait
     between entries in one mainframe loop (0B9F, the same address in the
     41C, CV and CX ROMs); BEEP and TONE toggle the beeper's FO output. */
  if (model && !strncasecmp(model, "41c", 3)) {
    sim->realtime_pc = 0x0b9f;
    sim->realtime_tone = true;
  }
}

bool sim_has_pse(sim_t *sim) { return sim->pse_interval != 0; }
bool sim_in_pse(sim_t *sim)
{
  return sim->pse_last <= sim->cycle_count && sim->cycle_count - sim->pse_last <= sim->pse_interval;
}
bool sim_has_realtime(sim_t *sim)
{
  return sim_has_pse(sim) || sim->realtime_pc != (addr_t)-1 || sim->realtime_tone;
}
bool sim_in_realtime(sim_t *sim)
{
  /* CLOCK uses a one-centisecond interval while it polls clock A for
     the start of a second. At fast speeds the host advances Phineas in
     batches, which can repeatedly skip the exact value the ROM needs.
     Run the CPU and the oscillator together until the ROM sets its
     normal one-second interval. */
  return sim_in_pse(sim) || sim->cycle_count <= sim->realtime_until ||
         (sim->arch == ARCH_NUT && phineas_one_centisecond_interval(sim));
}
#endif

// Called by GUI thread to create a simulator thread
// $$$ Some of the initialization here should be moved into
// the thread function.

sim_t *sim_init  (char *ncd_fn,
		  display_update_callback_fn_t *display_update_callback,
		  void *display_update_callback_ref)
{
  sim_t *sim;
  arch_info_t *arch_info;

  elapsed_time_us_init();

  sim = alloc (sizeof (sim_t));
  sim->thread_vars = alloc (sizeof (sim_thread_vars_t));

#ifndef NP_NATIVE
  sim->thread_vars->cmd_q = g_async_queue_new ();
  sim->thread_vars->reply_q = g_async_queue_new ();
  sim->thread_vars->gui_cmd_q = g_async_queue_new ();
  sim->thread_vars->gui_cmd_free_q = g_async_queue_new ();

  prefill_gui_cmd_q (sim->thread_vars->gui_cmd_free_q, 10);

  // add gui_cmd_q as a "source" for GUI thread.
  sim->thread_vars->gui_cmd_q_source = g_async_queue_source_add (sim->thread_vars->gui_cmd_q,
								 sim->thread_vars->gui_cmd_free_q,
								 NULL,  // use main context
								 gui_cmd_callback);

#endif
  // save display callback info
  sim->display_update_callback = display_update_callback;
  sim->display_update_callback_ref = display_update_callback_ref;

  sim->ncd_fn = ncd_fn;

  sim->calcdef = calcdef_load (sim, sim->ncd_fn);

#ifdef NP_NATIVE
  if (!sim->calcdef || calcdef_get_arch(sim->calcdef)<=ARCH_UNKNOWN ||
      calcdef_get_arch(sim->calcdef)>=ARCH_MAX ||
      !sim_processor_dispatch(calcdef_get_arch(sim->calcdef))) {
    if(sim->calcdef)calcdef_free(sim->calcdef);
    free(sim->thread_vars);free(sim);return NULL;
  }
#endif
  sim->platform = calcdef_get_platform (sim->calcdef);
  sim->arch = calcdef_get_arch (sim->calcdef);
  sim->arch_flags = calcdef_get_arch_variant (sim->calcdef);

#ifdef NP_NATIVE
  configure_pse(sim);
#endif
  sim->proc = sim_processor_dispatch(sim->arch);

  arch_info = get_arch_info (sim->arch);
  sim->words_per_usec = calcdef_get_clock_frequency (sim->calcdef) / (1.0e6 * arch_info->word_length);

  sim->proc->new_processor (sim);

  sim->cycle_count = 0;  // $$$ necessary?

  // $$$ sim->source = alloc (sim->proc->max_bank * sim->proc->max_rom * sizeof (char *));

#ifndef NP_NATIVE
  sim->thread_vars->gthread = g_thread_create (sim_thread_func, sim, TRUE, NULL);
#endif

  if (!calcdef_init_chips(sim->calcdef)) {
    sim_quit(sim);
    return NULL;
  }
#ifdef NP_NATIVE
  /* A definition with AV_LP has Panamatik's board run its ROM instead of the ACT. */
  if (sim->arch == ARCH_WOODSTOCK && (sim->arch_flags & AV_LP) && !np_lp_install(sim)) {
    sim_quit(sim);
    return NULL;
  }
#endif
  /* Cricket power-on microcode needs its ROM before it initializes the clock. */
  if (sim->arch == ARCH_CRICKET)
    sim_event(sim, NULL, event_reset, 0, 0, NULL);

  return (sim);
}


void sim_init_debug_trace_callback (sim_t *sim,
				    debug_trace_callback_fn_t *debug_trace_callback,
				    void *debug_trace_callback_ref)
{
  sim->debug_trace_callback_ref = debug_trace_callback_ref;
  sim->debug_trace_callback = debug_trace_callback;
}


calcdef_t *sim_get_calcdef (sim_t *sim)
{
  return sim->calcdef;
}

const char *sim_get_ncd_fn (sim_t *sim)
{
  return sim->ncd_fn;
}


#ifdef NP_NATIVE
bool sim_changed (const sim_t *sim) { return sim->changed; }
void sim_set_changed (sim_t *sim, bool changed) { sim->changed = changed; }
int sim_keys_pressed (const sim_t *sim, const int **keys)
{
  *keys = sim->keys_pressed;
  return sim->keys_pressed_count;
}
static void note_key (sim_t *sim, int keycode)
{
  const int room = sizeof (sim->keys_pressed) / sizeof (sim->keys_pressed [0]);
  if (sim->keys_pressed_count == room)
    memmove (sim->keys_pressed, sim->keys_pressed + 1, --sim->keys_pressed_count * sizeof (sim->keys_pressed [0]));
  sim->keys_pressed [sim->keys_pressed_count++] = keycode;
}
#endif


void sim_event (sim_t      *sim,
		chip_t     *chip,
		event_id_t event,
		int        arg1,
		int        arg2,
		void       *data)
{
  sim_msg_t msg;

  memset (& msg, 0, sizeof (sim_msg_t));
#ifdef NP_NATIVE
  if (event == event_reset || event == event_clear_memory) sim_record_mark(sim, "Reset");
  if (event == event_reset || event == event_clear_memory) sim->changed = true;
  if (event == event_reset || event == event_clear_memory || event == event_restore_completed) sim->keys_pressed_count = 0;
#endif
  msg.cmd = CMD_EVENT;
  msg.chip = chip;
  msg.event = event;
  msg.arg1 = arg1;
  msg.arg2 = arg2;
  msg.data = data;
  send_cmd_to_sim_thread (sim, (gpointer) & msg);
}


void sim_quit (sim_t *sim)
{
  sim_msg_t msg;

  memset (& msg, 0, sizeof (sim_msg_t));
  msg.cmd = CMD_QUIT;
  send_cmd_to_sim_thread (sim, (gpointer) & msg);

  // $$$ should remove all chips

  // $$$ should wait for thread exit here

  sim->proc->free_processor (sim);
#ifdef NP_NATIVE
  sim_record_close(sim);
  while(sim->first_chip) {free(sim->first_chip->chip_data);remove_chip(sim->first_chip);}
  calcdef_free(sim->calcdef);
  while(sim->first_module) {
    plugin_module_t *next=sim->first_module->next;
    free(sim->first_module->labels);free(sim->first_module->path);free(sim->first_module->name);free(sim->first_module);
    sim->first_module=next;
  }
  free(sim->thread_vars);free(sim->log_msg);
#endif
  free (sim);
}


void sim_reset (sim_t *sim)
{
#ifdef NP_NATIVE
  sim->run_to_active = false;
  sim->resume_at_breakpoint = false;
#endif
  sim_event (sim, NULL, event_reset, 0, 0, NULL);
}


void sim_clear_memory (sim_t *sim)
{
  sim_event (sim, NULL, event_clear_memory, 0, 0, NULL);
}


void sim_single_cycle (sim_t *sim)
{
  sim_msg_t msg;
  memset (& msg, 0, sizeof (sim_msg_t));
  msg.cmd = CMD_SINGLE_CYCLE;
  send_cmd_to_sim_thread (sim, (gpointer) & msg);
}


void sim_single_inst (sim_t *sim)
{
  sim_msg_t msg;
  memset (& msg, 0, sizeof (sim_msg_t));
  msg.cmd = CMD_SINGLE_INST;
  send_cmd_to_sim_thread (sim, (gpointer) & msg);
}


void sim_start (sim_t *sim)
{
  sim_msg_t msg;
  memset (& msg, 0, sizeof (sim_msg_t));
  msg.cmd = CMD_SET_RUN_FLAG;
  msg.b = true;
  send_cmd_to_sim_thread (sim, (gpointer) & msg);
}


void sim_stop (sim_t *sim)
{
  sim_msg_t msg;
  memset (& msg, 0, sizeof (sim_msg_t));
  msg.cmd = CMD_SET_RUN_FLAG;
  msg.b = false;
  send_cmd_to_sim_thread (sim, (gpointer) & msg);
}


bool sim_running (sim_t *sim)
{
  sim_msg_t msg;
  memset (& msg, 0, sizeof (sim_msg_t));
  msg.cmd = CMD_GET_RUN_FLAG;
  send_cmd_to_sim_thread (sim, (gpointer) & msg);
  return msg.b;
}


void sim_set_io_pause_flag (sim_t *sim, bool io_pause_flag)
{
  sim_msg_t msg;
  memset (& msg, 0, sizeof (sim_msg_t));
  msg.cmd = CMD_SET_IO_PAUSE_FLAG;
  msg.b = io_pause_flag;
  send_cmd_to_sim_thread (sim, (gpointer) & msg);
}


bool sim_get_io_pause_flag (sim_t *sim)
{
  sim_msg_t msg;
  memset (& msg, 0, sizeof (sim_msg_t));
  msg.cmd = CMD_GET_IO_PAUSE_FLAG;
  send_cmd_to_sim_thread (sim, (gpointer) & msg);
  return msg.b;
}


// Pass in NULL for module to get first module.
// Returns NULL if there are no more modules.
plugin_module_t *sim_get_next_module (sim_t *sim, plugin_module_t *module)
{
  if (module)
    return module->next;
  else
    return sim->first_module;
}


chip_t *sim_add_chip (sim_t              *sim,
		      plugin_module_t    *module,
		      chip_type_t        type,
		      int                index,
		      int                flags,
		      chip_callback_fn_t *callback_fn,
		      void               *callback_ref)
{
  sim_msg_t msg;

  memset (& msg, 0, sizeof (sim_msg_t));
  msg.cmd = CMD_ADD_CHIP;
  msg.module = module;
  msg.chip_type = type;
  msg.arg1 = index;
  msg.arg2 = flags;
  send_cmd_to_sim_thread (sim, (gpointer) & msg);
  if ((msg.reply == OK) && msg.chip)
    {
      msg.chip->callback_fn  = callback_fn;
      msg.chip->callback_ref = callback_ref;
      return (msg.chip);
    }
  return NULL;
}


bool sim_remove_chip (sim_t  *sim,
		      chip_t *chip)
{
  sim_msg_t msg;

  memset (& msg, 0, sizeof (sim_msg_t));
  msg.cmd = CMD_REMOVE_CHIP;
  msg.chip = chip;
  send_cmd_to_sim_thread (sim, (gpointer) & msg);
  return (msg.reply  == OK);
}


// Pass in NULL for chip to get first chip.
// Returns NULL if there are no more chips.
chip_t *sim_get_next_chip (sim_t *sim, chip_t *chip)
{
  if (chip)
    return chip->next;
  else
    return sim->first_chip;
}


// Returns NULL if it can't find a chip with the specified name
// (and address for chips that support multiple instances).
chip_t *sim_find_chip (sim_t *sim,
		       const char *name,
		       uint64_t addr UNUSED)
{
  chip_t *chip;

  for (chip = sim->first_chip; chip; chip = chip->next)
    if (strcmp (name, chip->chip_detail->info.name) == 0)
      {
        if (chip->chip_detail->info.multiple)
	  {
	    ; // $$$ need to check address here
	  }
	return chip;
      }

  return NULL;
}


const chip_info_t *sim_get_chip_info (sim_t *sim UNUSED,
				      chip_t *chip)
{
  return & chip->chip_detail->info;
}


int sim_get_reg_count (sim_t *sim UNUSED,
		       chip_t *chip)
{
  return chip->chip_detail->reg_count;
}


int sim_find_register (sim_t *sim UNUSED,
		       chip_t *chip,
		       const char *name)
{
  int reg_num;
  const chip_detail_t *chip_detail;

  chip_detail = chip->chip_detail;

  for (reg_num = 0; reg_num < chip_detail->reg_count; reg_num++)
    {
      if (strcmp (name, chip_detail->reg_detail [reg_num].info.name) == 0)
	return reg_num;
    }

  return -1;
}


const reg_info_t *sim_get_register_info (sim_t *sim UNUSED,
					 chip_t *chip,
					 int   reg_num)
{
  const chip_detail_t *chip_detail;

  chip_detail = chip->chip_detail;

  chip_detail = chip->chip_detail;

  if (reg_num >= chip_detail->reg_count)
    return NULL;

  return & chip_detail->reg_detail [reg_num].info;
}


bool sim_read_register (sim_t   *sim,
			chip_t  *chip,
			int     reg_num,
			int     index,
			uint64_t *val)
{
  sim_msg_t msg;
  const chip_detail_t *chip_detail;

  chip_detail = chip->chip_detail;

  if (reg_num >= chip_detail->reg_count)
    return false;

  *val = 0;

  memset (& msg, 0, sizeof (sim_msg_t));
  msg.chip = chip;
  msg.arg1 = reg_num;
  msg.arg2 = index;
  msg.data = val;
  msg.cmd = CMD_READ_REGISTER;
  send_cmd_to_sim_thread (sim, (gpointer) & msg);
  return (msg.reply == OK);
}


bool sim_write_register (sim_t   *sim,
			 chip_t  *chip,
			 int     reg_num,
			 int     index,
			 uint64_t *val)
{
  sim_msg_t msg;
  const chip_detail_t *chip_detail;

  chip_detail = chip->chip_detail;

  if (reg_num >= chip_detail->reg_count)
    return false;

  memset (& msg, 0, sizeof (sim_msg_t));
  msg.chip = chip;
  msg.arg1 = reg_num;
  msg.arg2 = index;
  msg.data = val;
  msg.cmd = CMD_WRITE_REGISTER;
  send_cmd_to_sim_thread (sim, (gpointer) & msg);
#ifdef NP_NATIVE
  if (msg.reply == OK) { sim_record_mark(sim, "Register write"); sim->changed = true; }
#endif
  return (msg.reply == OK);
}


// Bank switching routines
int sim_create_bank_group (sim_t *sim UNUSED)
{
  static int bank_group = 0;

  return ++bank_group;
}

bool sim_set_bank_group (sim_t  *sim,
			 int    bank_group,
			 addr_t addr)
{
  sim_msg_t msg;
  memset (& msg, 0, sizeof (sim_msg_t));
  msg.arg1 = bank_group;
  msg.addr = addr;
  msg.cmd = CMD_SET_BANK_GROUP;
  send_cmd_to_sim_thread (sim, (gpointer) & msg);
  return (msg.reply == OK);
}


// ROM access routines
int sim_get_max_rom_bank  (sim_t *sim)
{
  return sim->proc->get_max_rom_bank (sim);
}

int sim_get_rom_page_size (sim_t *sim)
{
  return sim->proc->get_rom_page_size (sim);
}

int sim_get_max_rom_addr  (sim_t *sim)
{
  return sim->proc->get_max_rom_addr (sim);
}

bool sim_create_page      (sim_t           *sim,
			   uint8_t         bank,
			   uint8_t         page,
			   bool            ram,
			   plugin_module_t *module)
{
  return sim->proc->create_page (sim, bank, page, ram, module);
}

bool sim_destroy_page      (sim_t           *sim,
			    uint8_t         bank,
			    uint8_t         page)
{
  return sim->proc->destroy_page (sim, bank, page);
}

bool sim_get_page_info    (sim_t           *sim,
			   uint8_t         bank,
			   uint8_t         page,
			   plugin_module_t **module,
			   bool            *ram,
			   bool            *write_enable)
{
  return sim->proc->get_page_info (sim, bank, page, module, ram, write_enable);
}

bool sim_read_rom  (sim_t      *sim,
		    uint8_t    bank,
		    addr_t     addr,
		    rom_word_t *val)
{
#if 1
  // Disgusting hack to avoid deadlock when simulation thread is tracing
  // and calls disassembler, which calls sim_read_rom().  Can't send
  // message to sim thread since we're it.  But by doing this, we've
  // potentially lost atomicity.
  return sim->proc->read_rom (sim, bank, addr, val);
#else
  sim_msg_t msg;
  memset (& msg, 0, sizeof (sim_msg_t));
  msg.arg1 = bank;
  msg.addr = addr;
  msg.data = val;
  msg.cmd = CMD_READ_ROM;
  send_cmd_to_sim_thread (sim, (gpointer) & msg);
  return (msg.reply == OK);
#endif
}


bool sim_write_rom (sim_t      *sim,
		    uint8_t    bank,
		    addr_t     addr,
		    rom_word_t *val)
{
  sim_msg_t msg;
  memset (& msg, 0, sizeof (sim_msg_t));
  msg.arg1 = bank;
  msg.addr = addr;
  msg.data = val;
  msg.cmd = CMD_WRITE_ROM;
  send_cmd_to_sim_thread (sim, (gpointer) & msg);
#ifdef NP_NATIVE
  if (msg.reply == OK) sim_record_rom_changed(sim, "ROM changed");
#endif
  return (msg.reply == OK);
}

bool sim_set_rom_write_enable (sim_t   *sim,
			       bank_t  bank,
			       addr_t  addr,
			       bool    write_enable)
{
  sim_msg_t msg;
  memset (& msg, 0, sizeof (sim_msg_t));
  msg.arg1 = bank;
  msg.addr = addr;
  msg.b = write_enable;
  msg.cmd = CMD_SET_ROM_WRITE_ENABLE;
  send_cmd_to_sim_thread (sim, (gpointer) & msg);
  return (msg.reply == OK);
}


addr_t sim_get_max_ram_addr (sim_t *sim)
{
  return sim->proc->get_max_ram_addr (sim);
}


bool sim_create_ram (sim_t *sim,
		     addr_t addr,
		     addr_t size)
{
#ifdef NP_NATIVE
  sim->changed = true;
#endif
  return sim->proc->create_ram (sim, addr, size);
}


static bool access_ram (sim_t *sim, addr_t addr, uint64_t *val, sim_cmd_t cmd,
                        bool snapshot)
{
  sim_msg_t msg;
  memset (& msg, 0, sizeof (sim_msg_t));
  msg.addr = addr;
  msg.data = val;
  msg.cmd = cmd;
  msg.b = snapshot;
  send_cmd_to_sim_thread (sim, (gpointer) & msg);
  return (msg.reply == OK);
}


bool sim_read_ram (sim_t *sim, addr_t addr, uint64_t *val)
{
  return access_ram (sim, addr, val, CMD_READ_RAM, false);
}

bool sim_write_ram (sim_t   *sim,
		    addr_t  addr,
		    uint64_t *val)
{
  bool ok = access_ram (sim, addr, val, CMD_WRITE_RAM, false);
#ifdef NP_NATIVE
  if (ok) { sim_record_mark(sim, "RAM write"); sim->changed = true; }
#endif
  return ok;
}

bool sim_read_snapshot_ram (sim_t *sim, addr_t addr, uint64_t *val)
{
  return access_ram (sim, addr, val, CMD_READ_RAM, true);
}

bool sim_write_snapshot_ram (sim_t *sim, addr_t addr, uint64_t *val)
{
  return access_ram (sim, addr, val, CMD_WRITE_RAM, true);
}


void sim_key (sim_t *sim, int keycode, bool state)
{
  hw_keycode_t hw_keycode;

  chip_t *chip = NULL;
  int ret_line;

  chip_t *extra_chip = NULL;
  int extra_ret_line;
#ifdef NP_NATIVE
  if (state) { sim->changed = true; note_key (sim, keycode); }
  if (sim->lp && np_lp_key(sim, keycode, state))
    return;
#endif

  /* The HP-75C's keys are its keyboard matrix codes (keymap.md), passed to
     the Capricorn processor as they are: its NCD has no key table. */
  if (sim->arch == ARCH_CAPRICORN)
    {
      sim_event (sim, sim->first_chip, event_key, keycode, state, NULL);
      return;
    }

  if (!calcdef_get_key (sim->calcdef,
		   keycode,
		   & hw_keycode,
		   & chip,
		   & ret_line,
		   & extra_chip,
		   & extra_ret_line))
    return;

  sim_event (sim,
	     chip ? chip : sim->first_chip,  // if NULL, first chip only
	     event_key,
	     hw_keycode,
	     state,
	     NULL);

  if (extra_chip)
    {
      sim_event(sim,
		extra_chip,
		event_set_flag,
		extra_ret_line,
		state,
		NULL);
    }
}


bool sim_set_switch (sim_t *sim,
		     uint8_t sw,
		     uint8_t position)
{
  int i;
  chip_t *chip;
  int flag;
  int value;

  if ((sw >= MAX_SWITCH) ||
      (position >= MAX_SWITCH_POSITION))
    return false;
#ifdef NP_NATIVE
  if (sim->switch_position[sw] != position) sim->changed = true;
  if (sim->lp && np_lp_switch(sim, sw, position)) {
    sim->switch_position[sw] = position;
    return true;
  }
#endif

  sim->switch_position [sw] = position;
  i = 0;
  while (calcdef_get_switch_position_flag (sim->calcdef,
					   sw,
					   position,
					   i++,
					   & chip,
					   & flag,
					   & value))
    {
      sim_event (sim,
		 chip ? chip : sim->first_chip,  // if NULL, first chip only
		 event_set_flag,
		 flag,
		 value,
		 NULL);
    }

  return true;
}


bool sim_get_switch (sim_t *sim,
		     uint8_t sw,
		     uint8_t *position)
{
  if (sw >= MAX_SWITCH)
    return false;

  *position = sim->switch_position [sw];
  return true;
}


void sim_get_display_update (sim_t *sim)
{
  sim_msg_t msg;
  memset (& msg, 0, sizeof (sim_msg_t));
  msg.cmd = CMD_GET_DISPLAY_UPDATE;
  send_cmd_to_sim_thread (sim, (gpointer) & msg);
}


#if 1 || defined(HAS_DEBUGGER)
void sim_set_debug_flag (sim_t *sim, int debug_flag, bool state)
{
  sim_msg_t msg;
  memset (& msg, 0, sizeof (sim_msg_t));
  msg.cmd = CMD_SET_DEBUG_FLAG;
  msg.arg1 = debug_flag;
  msg.b = state;
  send_cmd_to_sim_thread (sim, (gpointer) & msg);
}

bool sim_get_debug_flag (sim_t *sim, int debug_flag)
{
  sim_msg_t msg;
  memset (& msg, 0, sizeof (sim_msg_t));
  msg.cmd = CMD_GET_DEBUG_FLAG;
  msg.arg1 = debug_flag;
  send_cmd_to_sim_thread (sim, (gpointer) & msg);
  return (msg.b);
}
#endif // HAS_DEBUGGER


#ifndef NP_NATIVE
void sim_send_display_update_to_gui (sim_t *sim)
{
  gui_msg_t *msg;

  msg = g_async_queue_try_pop (sim->thread_vars->gui_cmd_free_q);
  if (! msg)
    msg = alloc (sizeof (gui_msg_t));

  msg->sim = sim;
  msg->cmd = CMD_DISPLAY_UPDATE;
  msg->display_digits = sim->display_digits;
  memcpy (msg->display_segments, sim->display_segments, sizeof (sim->display_segments));

  g_async_queue_source_push (sim->thread_vars->gui_cmd_q_source, msg);
}


void sim_send_chip_msg_to_gui (sim_t  *sim,
			       chip_t *chip,
			       void   *data)
{
  gui_msg_t *msg;

  msg = g_async_queue_try_pop (sim->thread_vars->gui_cmd_free_q);
  if (! msg)
    msg = alloc (sizeof (gui_msg_t));

  msg->sim = sim;
  msg->cmd = CMD_CHIP_ASYNC_MSG;
  msg->chip = chip;
  msg->data = data;

  g_async_queue_source_push (sim->thread_vars->gui_cmd_q_source, msg);
}

#else
void sim_send_display_update_to_gui(sim_t *sim)
{
  if (!sim->display_update_callback)
    return;
  segment_bitmap_t frame[MAX_DIGIT_POSITION];
  const segment_bitmap_t *segments = sim->display_segments;
  if (sim->lp && np_lp_display(sim, frame))
    segments = frame;
  sim->display_update_callback(sim->display_update_callback_ref, sim->display_digits, (segment_bitmap_t *)segments);
}
void sim_send_chip_msg_to_gui(sim_t *sim, chip_t *chip, void *data)
{
  if (chip->callback_fn) chip->callback_fn(sim, chip, chip->callback_ref, data);
  else free(data);
}
/* ----- Breakpoints (native) -------------------------------------- */

/* One-time discovery of the CPU registers needed to observe the program
 * counter, instruction state, address composition (Classic group/rom)
 * and the Nut active_bank array. */
static void breakpoint_init(sim_t *sim)
{
  if(sim->breakpoint_ready)return;
  sim->breakpoint_ready=true;
  sim->breakpoints_enabled=true;
  sim->breakpoint_pc_reg=sim->breakpoint_state_reg=-1;
  sim->breakpoint_group_reg=sim->breakpoint_rom_reg=-1;
  sim->breakpoint_bank_reg=-1;
  for(int r=0;r<sim_get_reg_count(sim,sim->first_chip);r++) {
    const reg_info_t *info=sim_get_register_info(sim,sim->first_chip,r);
    const char *name=info->name;
    if(!strcmp(name,"pc"))sim->breakpoint_pc_reg=r;
    else if(!strcmp(name,"inst_state"))sim->breakpoint_state_reg=r;
    else if(!strcmp(name,"group"))sim->breakpoint_group_reg=r;
    else if(!strcmp(name,"rom"))sim->breakpoint_rom_reg=r;
    else if(!strcmp(name,"active_bank"))
      sim->breakpoint_bank_reg=r;
  }
}

/* Compose the full ROM address of the current PC the way the debugger
 * views do: Classic keeps group/rom separately from an 8-bit PC, the
 * other families carry the page in the PC register itself. */
static addr_t breakpoint_current_address(sim_t *sim)
{
  uint64_t pc=0,group=0,rom=0;
  if(sim->proc->debug_pc) {
    addr_t at;
    return sim->proc->debug_pc(sim,&at) ? at : (addr_t)-1;
  }
  if(sim->breakpoint_pc_reg<0 ||
     !sim_read_register(sim,sim->first_chip,sim->breakpoint_pc_reg,0,&pc))
    return (addr_t)-1;
  if(calcdef_get_arch(sim->calcdef)==ARCH_CLASSIC) {
    if(sim->breakpoint_group_reg>=0)
      sim_read_register(sim,sim->first_chip,sim->breakpoint_group_reg,0,&group);
    if(sim->breakpoint_rom_reg>=0)
      sim_read_register(sim,sim->first_chip,sim->breakpoint_rom_reg,0,&rom);
    return (addr_t)((group<<11)|(rom<<8)|(pc&0xff));
  }
  return (addr_t)pc;
}

bool sim_current_pc(sim_t *sim, addr_t *pc)
{
  breakpoint_init(sim);
  addr_t at=breakpoint_current_address(sim);
  if(at==(addr_t)-1)return false;
  *pc=at;
  return true;
}

bank_t sim_effective_rom_bank(sim_t *sim, addr_t address)
{
  uint64_t bank=0;
  breakpoint_init(sim);
  switch(calcdef_get_arch(sim->calcdef)) {
  case ARCH_NUT:
    /* the active_bank register is already the zero-based bank index
     * used for ROM access (proc_nut.c, native/debug.c) */
    if(sim->breakpoint_bank_reg>=0) {
      unsigned page=(address>>12)&0xf;
      if(!sim_read_register(sim,sim->first_chip,sim->breakpoint_bank_reg,
                            (int)page,&bank))
        return 0;
      return (bank_t)bank;
    }
    return 0;
  case ARCH_WOODSTOCK:
    return woodstock_effective_rom_bank(sim, address);
  default:
    return 0;
  }
}

bool sim_debug_set_pc(sim_t *sim, bank_t bank, addr_t pc)
{
  rom_word_t word;
  if (pc >= sim_get_max_rom_addr(sim) || sim_running(sim) || !sim->proc->debug_boundary(sim) ||
      sim_effective_rom_bank(sim, pc) != bank || !sim_read_rom(sim, bank, pc, &word)) return false;
  sim_cancel_run_to(sim);
  sim->resume_at_breakpoint = false;
  sim->proc->debug_set_pc(sim, pc);
  sim_record_mark(sim, "PC set at cursor");
  return true;
}

bool sim_debug_live_target(sim_t *sim, addr_t *target)
{
  if (!target || !sim->proc->debug_boundary(sim) || sim_running(sim)) return false;
  breakpoint_init(sim);
  addr_t pc = breakpoint_current_address(sim);
  rom_word_t word;
  return sim_read_rom(sim, sim_effective_rom_bank(sim, pc), pc, &word) &&
         sim->proc->debug_target(sim, word, target);
}

bool sim_breakpoint_matches_current(sim_t *sim)
{
  bool user_step = sim->record && sim->record->step_count;
  if(!sim->run_to_active && (!user_step && (!sim->breakpoint_count || !sim->breakpoints_enabled)))
    return false;
  breakpoint_init(sim);
  uint64_t state=0;
  if(sim->breakpoint_state_reg>=0) {
    if(!sim_read_register(sim,sim->first_chip,sim->breakpoint_state_reg,0,&state))
      return false;
    if(state!=0)  /* mid-instruction (e.g. second word): not a boundary */
      return false;
  }
  addr_t address=breakpoint_current_address(sim);
  if(address==(addr_t)-1 || address>=sim_get_max_rom_addr(sim))
    return false;
  bank_t bank=sim_effective_rom_bank(sim,address);
  if(sim->run_to_active && sim->run_to_address==address && sim->run_to_bank==bank)
    return true;
  if(user_step && sim_debug_user_step_hit(sim, address)) return true;
  if(!sim->breakpoints_enabled)return false;
  for(int i=0;i<sim->breakpoint_count;i++) {
    const sim_breakpoint_t *e=&sim->breakpoint[i];
    if(!e->enabled || e->address!=address)
      continue;
    if(e->bank==SIM_BP_ANY_BANK || (int)bank==e->bank)
      return true;
  }
  return false;
}

/* kept ordered by (address, bank) with duplicates on (address,bank)
 * replaced, mirroring V41's ordered list */
void sim_set_breakpoint_bank(sim_t *sim, addr_t address, int bank)
{
  if(address>=sim_get_max_rom_addr(sim))return;
  if(bank!=SIM_BP_ANY_BANK && (bank<0 || bank>3))return;
  breakpoint_init(sim);
  int at=sim->breakpoint_count;
  for(int i=0;i<sim->breakpoint_count;i++) {
    sim_breakpoint_t *e=&sim->breakpoint[i];
    if(e->address==address && e->bank==bank) {  /* already present */
      e->enabled=true;
      return;
    }
    if(e->address>address ||
       (e->address==address && e->bank>bank)) {
      at=i;
      break;
    }
  }
  if(sim->breakpoint_count>=SIM_BP_MAX)return;
  memmove(&sim->breakpoint[at+1],&sim->breakpoint[at],
          (size_t)(sim->breakpoint_count-at)*sizeof(sim->breakpoint[0]));
  sim->breakpoint[at].address=address;
  sim->breakpoint[at].bank=bank;
  sim->breakpoint[at].enabled=true;
  sim->breakpoint_count++;
}

/* Removes exactly one entry: the wildcard entry when bank is
 * SIM_BP_ANY_BANK, else the (address,bank) entry.  This lets a UI
 * delete a single list row without touching bank-specific siblings. */
void sim_clear_breakpoint_bank(sim_t *sim, addr_t address, int bank)
{
  for(int i=0;i<sim->breakpoint_count;i++) {
    sim_breakpoint_t *e=&sim->breakpoint[i];
    if(e->address==address && e->bank==bank) {
      memmove(&sim->breakpoint[i],&sim->breakpoint[i+1],
              (size_t)(sim->breakpoint_count-1-i)*sizeof(sim->breakpoint[0]));
      sim->breakpoint_count--;
      return;
    }
  }
}

void sim_set_breakpoint(sim_t *sim, addr_t address)
{
  sim_set_breakpoint_bank(sim,address,SIM_BP_ANY_BANK);
}

/* Historical clear: every entry (all banks) at the address. */
void sim_clear_breakpoint(sim_t *sim, addr_t address)
{
  for(int i=0;i<sim->breakpoint_count;) {
    if(sim->breakpoint[i].address==address) {
      memmove(&sim->breakpoint[i],&sim->breakpoint[i+1],
              (size_t)(sim->breakpoint_count-1-i)*sizeof(sim->breakpoint[0]));
      sim->breakpoint_count--;
    } else
      i++;
  }
}

int sim_breakpoint_count(sim_t *sim)
{
  return sim->breakpoint_count;
}

bool sim_breakpoint_get(sim_t *sim,int index,addr_t *address,int *bank,bool *enabled)
{
  if(index<0 || index>=sim->breakpoint_count)return false;
  const sim_breakpoint_t *e=&sim->breakpoint[index];
  if(address)*address=e->address;
  if(bank)*bank=e->bank;
  if(enabled)*enabled=e->enabled;
  return true;
}

void sim_breakpoint_set_enabled(sim_t *sim,int index,bool enabled)
{
  if(index>=0 && index<sim->breakpoint_count)
    sim->breakpoint[index].enabled=enabled;
}

bool sim_breakpoints_enabled(sim_t *sim)
{
  breakpoint_init(sim);
  return sim->breakpoints_enabled;
}

void sim_breakpoints_enable(sim_t *sim,bool enabled)
{
  breakpoint_init(sim);
  sim->breakpoints_enabled=enabled;
}

void sim_set_instruction_hook(sim_t *sim,void (*hook)(sim_t *,void *),void *ref)
{
  sim->instruction_hook=hook;
  sim->instruction_hook_ref=ref;
}

void sim_debug_resume(sim_t *sim)
{
  sim_cancel_run_to(sim);
  sim->resume_at_breakpoint = (sim->record && sim->record->program_stopped) || sim_breakpoint_matches_current(sim);
  if (sim->record) sim->record->program_stopped = false;
  if (sim->resume_at_breakpoint) {
    sim->resume_address = breakpoint_current_address(sim);
    sim->resume_bank = sim_effective_rom_bank(sim, sim->resume_address);
  }
  sim_start(sim);
}

void sim_run_to(sim_t *sim, bank_t bank, addr_t address)
{
  sim_debug_resume(sim);
  sim->run_to_address = address;
  sim->run_to_bank = bank;
  sim->run_to_active = true;
}

uint64_t sim_debug_stop_count(sim_t *sim) { return sim->debug_stops; }

void sim_cancel_machine_run_to(sim_t *sim)
{
  sim->run_to_active = false;
  if (sim->record) sim->record->stepping_return = false;
}

void sim_cancel_run_to(sim_t *sim)
{
  sim_cancel_machine_run_to(sim);
  if (sim->record) {
    sim->record->program_command = SIM_PROGRAM_RUN;
    sim->record->step_prefix = false;
    sim->record->resume_sst = false;
  }
}

void sim_advance(sim_t *sim, unsigned cycles)
{
  if (!sim->run_flag || sim->io_pause_flag) return;
  while (cycles-- && sim->run_flag) {
    if (sim->resume_at_breakpoint &&
        (breakpoint_current_address(sim) != sim->resume_address ||
         sim_effective_rom_bank(sim, sim->resume_address) != sim->resume_bank))
      sim->resume_at_breakpoint = false;
    sim_debug_record *record = sim->record;
    if (!sim->resume_at_breakpoint) {
      bool observe = record && (record->program_view || record->step_count || record->program_command || record->program_executing || record->resume_sst);
      bool program_stop = observe && sim->proc->debug_boundary(sim) &&
                          sim_program_observe(sim, breakpoint_current_address(sim));
      if (program_stop || ((sim->run_to_active || sim->breakpoint_count) && sim_breakpoint_matches_current(sim))) {
        sim_cancel_run_to(sim);
        sim->debug_stops++;
        sim_program_time_stop(sim);
        sim->run_flag = false;
        break;
      }
    }
    sim->in_debug_cycle = true;
    if (sim->proc->execute_cycle(sim)) sim->resume_at_breakpoint = false;
    sim->in_debug_cycle = false;
    if (sim->record && sim->record->event_pending && sim->proc->debug_boundary(sim)) {
      sim->record->event_pending = false;
      sim->debug_stops++;
      sim_cancel_run_to(sim);
      sim_program_time_stop(sim);
      sim->run_flag = false;
    }
  }
}
#endif


extern processor_dispatch_t classic_processor;
extern processor_dispatch_t woodstock_processor;
extern processor_dispatch_t nut_processor;
extern processor_dispatch_t cricket_processor;
#ifdef NP_NATIVE
extern processor_dispatch_t capricorn_processor;
#endif

processor_dispatch_t *sim_processor_dispatch(arch_t arch)
{
#ifdef NP_LITE_CORE
  if (np_lite_hp75) return arch == ARCH_CAPRICORN ? &capricorn_processor : NULL;
  if (np_lite_watch) return arch == ARCH_CRICKET ? &cricket_processor : NULL;
  switch (arch) {
    case ARCH_CLASSIC: return np_lite_nut ? NULL : &classic_processor;
    case ARCH_WOODSTOCK: return np_lite_nut ? NULL : &woodstock_processor;
    case ARCH_CRICKET: return NULL;
    case ARCH_NUT: return np_lite_nut ? &nut_processor : NULL;
    default: return NULL;
  }
#else
  static processor_dispatch_t *const processor_dispatch[ARCH_MAX] =
  {
    [ARCH_UNKNOWN]   = NULL,
    [ARCH_CLASSIC]   = & classic_processor,
    [ARCH_WOODSTOCK] = & woodstock_processor,
    [ARCH_CRICKET]   = & cricket_processor,
    [ARCH_NUT]       = & nut_processor,
#if defined(NP_NATIVE) && !defined(NP_LITE_CORE)
    [ARCH_CAPRICORN] = & capricorn_processor,
#else
    [ARCH_CAPRICORN] = NULL,
#endif
    [ARCH_SATURN]    = NULL,
  };
  return arch > ARCH_UNKNOWN && arch < ARCH_MAX ? processor_dispatch[arch] : NULL;
#endif
}


// Standard accessor functions
bool get_reg (sim_t    *sim UNUSED,
	      chip_t   *chip UNUSED,
	      void     *data,
	      size_t   size,
	      uint64_t *p,
	      int      arg UNUSED)
{
  switch (size)
    {
    case 1: *p = *((uint8_t  *) data); break;
    case 2: *p = *((uint16_t *) data); break;
    case 4: *p = *((uint32_t *) data); break;
    case 8: *p = *((uint64_t *) data); break;
    default:
      fatal (3, "bad storage size %d\n", size);
    }
  return true;
}

bool set_reg (sim_t    *sim UNUSED,
	      chip_t   *chip UNUSED,
	      void     *data,
	      size_t   size,
	      uint64_t *p,
	      int      arg UNUSED)
{
  switch (size)
    {
    case 1: *((uint8_t  *) data) = *p; break;
    case 2: *((uint16_t *) data) = *p; break;
    case 4: *((uint32_t *) data) = *p; break;
    case 8: *((uint64_t *) data) = *p; break;
    default:
      fatal (3, "bad storage size %d\n", size);
    }
  return true;
}


// Common non-standard acccessor functions used for fields that
// are internally stored as an array of digits, one digit per byte.
// The external representation is packed into a single uint of an
// appropriate size.
bool get_digits (sim_t    *sim UNUSED,
		 chip_t   *chip UNUSED,
		 void     *data,
		 size_t   size UNUSED,
		 uint64_t *p,
		 int      arg)
{
  uint64_t val = 0;
  uint8_t *d;
  int i;

  d = ((uint8_t *) data) + arg;
  for (i = 0; i < arg; i++)
    val = (val << 4) + *(--d);

  *p = val;

  return true;
}


bool set_digits (sim_t    *sim UNUSED,
		 chip_t   *chip UNUSED,
		 void     *data,
		 size_t   size UNUSED,
		 uint64_t *p,
		 int      arg)
{
  uint64_t val = *p;
  uint8_t *d;
  int i;

  d = (uint8_t *) data;
  for (i = 0; i < arg; i++)
    {
      *(d++) = val & 0x0f;
      val >>= 4;
    }

  return true;
}


bool get_bit_digits (sim_t    *sim UNUSED,
		     chip_t   *chip UNUSED,
		     void     *data,
		     size_t   size UNUSED,
		     uint64_t *p,
		     int      arg)
{
  uint64_t val = 0;
  uint8_t *d;
  int i;

  d = ((uint8_t *) data) + arg;
  for (i = 0; i < arg; i++)
    val = (val << 1) + *(--d);

  *p = val;

  return true;
}


bool set_bit_digits (sim_t    *sim UNUSED,
		     chip_t   *chip UNUSED,
		     void     *data,
		     size_t   size UNUSED,
		     uint64_t *p,
		     int      arg)
{
  uint64_t val = *p;
  uint8_t *d;
  int i;

  d = (uint8_t *) data;
  for (i = 0; i < arg; i++)
    {
      *(d++) = val & 0x0f;
      val >>= 1;
    }

  return true;
}


bool get_bools (sim_t    *sim UNUSED,
		chip_t   *chip UNUSED,
		void     *data,
		size_t   size UNUSED,
		uint64_t *p,
		int      arg)
{
  uint64_t val;
  bool *d;
  int i;

  d = ((bool *) data) + arg;
  val = 0;
  for (i = 0; i < arg; i++)
    val = (val << 1) + *(--d);

  *p = val;

  return true;
}

bool set_bools (sim_t    *sim UNUSED,
		chip_t   *chip UNUSED,
		void     *data,
		size_t   size UNUSED,
		uint64_t *p,
		int      arg)
{
  uint64_t val;
  bool *d;
  int i;

  val = *p;
  d = (bool *) data;
  for (i = 0; i < arg; i++)
    {
      *(d++) = val & 0x01;
      val >>= 1;
    }

  return true;
}


chip_t *install_chip (sim_t *sim,
		      plugin_module_t *module,
		      const chip_detail_t *chip_detail,
		      void *chip_data)
{
  chip_t *chip;

  chip = alloc (sizeof (chip_t));

  chip->sim = sim;
  chip->module = module;

  chip->chip_detail   = chip_detail;
  chip->chip_data     = chip_data;

  // add chip at tail of list
  if (sim->last_chip)
    {
      chip->prev = sim->last_chip;
      sim->last_chip->next = chip;
    }
  else
    sim->first_chip = chip;

  sim->last_chip = chip;

  return chip;
}


// Only call this after the chip has been sent a remove event.  The chip
// should already have freed its private data.
void remove_chip (chip_t *chip)
{
  if (chip->prev)
    chip->prev->next = chip->next;
  else
    chip->sim->first_chip = chip->next;

  if (chip->next)
    chip->next->prev = chip->prev;
  else
    chip->sim->last_chip = chip->prev;

  free (chip);
}


void chip_event (sim_t      *sim,
		 chip_t     *chip,
		 event_id_t event,
		 int        arg1,
		 int        arg2,
		 void       *data)
{
  if (chip)
    {
      if (chip->chip_detail->chip_event_fn)
	chip->chip_detail->chip_event_fn (sim, chip, event, arg1, arg2, data);
    }
  else
    {
      for (chip = sim->first_chip; chip; chip = chip->next)
	if (chip->chip_detail->chip_event_fn)
	  chip->chip_detail->chip_event_fn (sim, chip, event, arg1, arg2, data);
    }
}


const chip_detail_t *get_chip_detail (chip_t *chip)
{
  return chip->chip_detail;
}


void *get_chip_data (chip_t *chip)
{
  return chip->chip_data;
}


bool sim_disassemble (sim_t        *sim,
		      uint32_t     flags,
		      // input and output:
		      bank_t       *bank,
		      addr_t       *addr,
		      inst_state_t *inst_state,
		      bool         *carry_known_clear,
		      addr_t       *delayed_select_mask,
		      addr_t       *delayed_select_addr,
		      // output:
		      flow_type_t  *flow_type,
		      bank_t       *target_bank,
		      addr_t       *target_addr,
		      char         *buf,
		      int          len)
{
  return sim->proc->disassemble (sim,
				 flags,
				 bank,
				 addr,
				 inst_state,
				 carry_known_clear,
				 delayed_select_mask,
				 delayed_select_addr,
				 flow_type,
				 target_bank,
				 target_addr,
				 buf,
				 len);
}

flow_type_info_t flow_type_info [MAX_FLOW_TYPE] =
{
  [flow_no_branch]              = { false, false },
  [flow_cond_branch]            = { true,  false },
  [flow_uncond_branch]          = { true,  true },
  [flow_uncond_branch_keycode]  = { false, true },
  [flow_uncond_branch_computed] = { false, true },
  [flow_subroutine_call]        = { true,  false },
  [flow_cond_subroutine_return] = { false, false },
  [flow_subroutine_return]      = { false, true },
  [flow_bank_switch]            = { true,  true }
};

bool sim_disassemble_runtime (sim_t        *sim,
			      uint32_t     flags,
			      bank_t       bank,
			      addr_t       addr,
			      inst_state_t inst_state,
			      bool         carry,
			      addr_t       delayed_select_mask,
			      addr_t       delayed_select_addr,
			      char         *buf,
			      int          len)
{
  bool stat;
  bool carry_known_clear = ! carry;
  bank_t target_bank;
  addr_t target_addr;
  flow_type_t flow_type;

  char target_str [10];
  char buf1 [80];

  stat = sim_disassemble (sim,
			  flags,
			  & bank,
			  & addr,
			  & inst_state,
			  & carry_known_clear,
			  & delayed_select_mask,
			  & delayed_select_addr,
			  & flow_type,
			  & target_bank,
			  & target_addr,
			  buf1,
			  sizeof (buf1));

  if (! stat)
    return false;

  if (flow_type_info [flow_type].has_target)
    {
      snprintf (target_str, sizeof (target_str), "%o-%04o", target_bank, target_addr);
      snprintf (buf, len, buf1, target_str);
    }
  else
    snprintf (buf, len, "%s", buf1);

  return true;
}


void log_printf (sim_t *sim, char *fmt, ...)
{
  va_list ap, copy;
  if(!sim->log_msg){sim->log_msg_index=0;sim->log_msg_space=0;}
  va_start(ap,fmt);va_copy(copy,ap);
  int count=vsnprintf(NULL,0,fmt,copy);va_end(copy);
  if(count>=0) {
    if(count>=sim->log_msg_space) {
      size_t capacity=(size_t)sim->log_msg_index+count+1;
      char *buffer=realloc(sim->log_msg,capacity);
      if(!buffer)fatal(2,"Memory allocation failed\n");
      sim->log_msg=buffer;sim->log_msg_space=count+1;
    }
    vsnprintf(sim->log_msg+sim->log_msg_index,sim->log_msg_space,fmt,ap);
    sim->log_msg_index+=count;sim->log_msg_space-=count;
  }
  va_end(ap);
}

#ifndef NP_NATIVE
void log_send (sim_t *sim)
{
  gui_msg_t *msg;

  if (! sim->log_msg)
    return;

  msg = g_async_queue_try_pop (sim->thread_vars->gui_cmd_free_q);
  if (! msg)
    msg = alloc (sizeof (gui_msg_t));

  msg->sim = sim;
  msg->cmd = CMD_DEBUG_TRACE_MSG;
  msg->data = sim->log_msg;

  g_async_queue_source_push (sim->thread_vars->gui_cmd_q_source, msg);

  sim->log_msg = NULL;
}

#else
void log_send(sim_t *sim)
{
  if (!sim->log_msg) return;
  if (sim->debug_trace_callback) sim->debug_trace_callback(sim->debug_trace_callback_ref, sim->log_msg);
  free(sim->log_msg); sim->log_msg = NULL;
}
#endif

/* Query through the same dispatcher used by both host modes. */
uint64_t sim_get_cycle_count(sim_t *sim)
{
  sim_msg_t msg = {0};
  msg.cmd = CMD_GET_CYCLE_COUNT;
  send_cmd_to_sim_thread(sim, &msg);
  return msg.cycle_count;
}

void sim_set_chip_callback(chip_t *chip, chip_callback_fn_t *callback, void *ref)
{
  chip->callback_fn = callback;
  chip->callback_ref = ref;
}
