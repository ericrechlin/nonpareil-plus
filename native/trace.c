/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "trace.h"
#include "debug_capricorn.h"
#include "module_info.h"
#include "v41_format.h"
#include "arch.h"
#include "platform.h"
#include "proc_int.h"
#include <inttypes.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

typedef struct np_trace {
  FILE *file;
  sim_t *sim;
  np_app *app;
  chip_t *cpu;
  int pc, group, rom, carry;
  unsigned options;
  int bank;
  addr_t first, last;
  size_t bytes, limit;
  uint64_t instructions;
  char status[160];
  addr_t row_at, row_next;   /* the HP-75: the listing row last written */
} np_trace;

static void finish(np_trace *t, const char *reason) {
  bool ok=true;
  sim_set_instruction_hook(t->sim,NULL,NULL);
  if(t->file) {ok=fclose(t->file)==0;t->file=NULL;}
  snprintf(t->status,sizeof t->status,"%s (%" PRIu64 " instructions, %zu bytes)",
           ok?reason:"Trace write failed",t->instructions,t->bytes);
}
static bool emit(np_trace *t, const char *fmt, ...) {
  if(!t->file)return false;
  char line[4096];va_list ap;va_start(ap,fmt);
  int n=vsnprintf(line,sizeof line,fmt,ap);va_end(ap);
  if(n<0||(size_t)n>=sizeof line){finish(t,"Trace line too long");return false;}
  if((size_t)n>t->limit-t->bytes){finish(t,"Trace size limit reached");return false;}
  if(fwrite(line,1,(size_t)n,t->file)!=(size_t)n){finish(t,"Trace write failed");return false;}
  t->bytes+=(size_t)n;return true;
}
static uint64_t reg(np_trace *t,int index) {
  uint64_t v=0;if(index>=0)sim_read_register(t->sim,t->cpu,index,0,&v);return v;
}
static void registers(np_trace *t,chip_t *chip) {
  const chip_info_t *info=sim_get_chip_info(t->sim,chip);
  if(!emit(t,"  [%s]",info->name))return;
  for(int r=0;r<sim_get_reg_count(t->sim,chip)&&t->file;r++) {
    const reg_info_t *ri=sim_get_register_info(t->sim,chip,r);
    for(int i=0;i<ri->array_element_count&&t->file;i++) {
      uint64_t v=0;
      if(sim_read_register(t->sim,chip,r,i,&v))emit(t," %s[%d]=%" PRIX64,ri->name,i,v);
    }
  }
  emit(t,"\n");
}
/* The HP-75's Capricorn: its PC is R4-R5, and a row of its listing may
   fold a pointer byte into the instruction that uses it, as HP's listings
   do; the row is written once, when its first byte runs. */
#ifndef NP_LITE_CORE
static bool capricorn_instruction(np_trace *t,sim_t *sim) {
  addr_t pc=0;
  if(!sim_current_pc(sim,&pc))return false;
  if(pc>t->row_at && pc<t->row_next)return true;
  if(pc<t->first || pc>t->last)return true;
  np_instruction row;
  if(!np_capricorn_code(t->app,pc,&row,1))return true;
  t->row_at=pc;t->row_next=row.next;
  char where[16];
  np_capricorn_location(t->app,pc,where,sizeof where);
  const char *name=np_capricorn_symbol(t->app,pc);
  if(!emit(t,"%" PRIu64 " %s %-23s %s%s%s\n",sim_get_cycle_count(sim),where,row.words,row.mnemonic,
           *name&&(t->options&NP_TRACE_LABELS)?"\t;":"",(t->options&NP_TRACE_LABELS)?name:""))return true;
  t->instructions++;
  return false;
}
#endif

static void instruction(sim_t *sim,void *ref) {
  np_trace *t=ref;if(!t->file)return;
#ifndef NP_LITE_CORE
  if(np_capricorn(t->app)) {
    if(capricorn_instruction(t,sim))return;
    goto chips;
  }
#endif
  addr_t pc=(addr_t)(reg(t,t->pc)|(reg(t,t->group)<<11)|(reg(t,t->rom)<<8));
  bank_t bank=sim_effective_rom_bank(sim,pc);
  if(pc < t->first || pc > t->last || (t->bank != SIM_BP_ANY_BANK && t->bank != bank))
    return;
  char line[512]="(unmapped)";rom_word_t word=0;
  sim_read_rom(sim,bank,pc,&word);
  sim_disassemble_runtime(sim,0,bank,pc,inst_normal,reg(t,t->carry)!=0,0,0,line,sizeof line);
  if(calcdef_get_platform(sim_get_calcdef(sim))==PLATFORM_COCONUT && np_v41_trace_line(t->app,bank,pc,(t->options&NP_TRACE_OCTAL)!=0,(t->options&NP_TRACE_OPCODE)!=0,line,sizeof line)) {
    char symbol[64];
    if ((t->options & NP_TRACE_LABELS) && np_module_symbol(t->app,bank,pc,symbol,sizeof symbol)) {
      size_t used = strlen(line);
      snprintf(line+used,sizeof line-used,"\t;%s",symbol);
    }
    if(!emit(t,bank?"%s\t;bank %u\n":"%s\n",line,bank+1))return;
    t->instructions++;
    goto chips;
  }
  char address[32];
  if(t->options&NP_TRACE_OCTAL)snprintf(address,sizeof address,"%u#%06oo",bank+1,pc);
  else snprintf(address,sizeof address,"%u#%04X",bank+1,pc);
  if(!emit(t,"%" PRIu64 " %s %03X %s\n",sim_get_cycle_count(sim),address,word,line))return;
  t->instructions++;
chips:
  for(chip_t *c=sim_get_next_chip(sim,NULL);c&&t->file;c=sim_get_next_chip(sim,c)) {
    chip_type_t type=sim_get_chip_info(sim,c)->type;
    if((c==t->cpu&&(t->options&NP_TRACE_CPU))||
       (type==CHIP_PHINEAS&&(t->options&NP_TRACE_CLOCK))||
       (type==CHIP_BLINKY&&(t->options&NP_TRACE_IR)))registers(t,c);
  }
}
bool np_trace_start(np_app *a,const char *path,bool append,unsigned options,size_t limit) {
  return np_trace_start_filtered(a,path,append,options,limit,SIM_BP_ANY_BANK,0,0xffff);
}
bool np_trace_start_filtered(np_app *a,const char *path,bool append,unsigned options,size_t limit,
                             int bank,addr_t first,addr_t last) {
  if(first>last || (bank!=SIM_BP_ANY_BANK && (bank<0 || bank>3)))return false;
  if(!a||!path||!limit||limit>1024u*1024u*1024u||(options&~127u))return false;
  if(a->trace&&a->trace->file)return false;
  np_trace *t=calloc(1,sizeof *t);if(!t)return false;
  t->file=fopen(path,append?"ab":"wb");if(!t->file){free(t);return false;}
  t->bank=bank;t->first=first;t->last=last;
  t->sim=a->sim;t->app=a;t->cpu=sim_get_next_chip(a->sim,NULL);t->limit=limit;t->options=options;
  t->pc=sim_find_register(a->sim,t->cpu,"pc");
  t->group=sim_find_register(a->sim,t->cpu,"group");
  t->rom=sim_find_register(a->sim,t->cpu,"rom");
  t->carry=sim_find_register(a->sim,t->cpu,"carry");
  np_trace_dispose(a);a->trace=t;
  sim_set_instruction_hook(a->sim,instruction,t);
  emit(t,"# Nonpareil instruction trace; model=%s; options=%u; addresses use bank 1..4\n",a->kml->model,options);
  if(bank!=SIM_BP_ANY_BANK || first!=0 || last!=0xffff)
    emit(t,"# Instruction filter %04X-%04X, bank %s\n",first,last,
         bank==SIM_BP_ANY_BANK?"any":(const char *[]){"1","2","3","4"}[bank]);
  return t->file!=NULL;
}
void np_trace_stop(np_app *a) {
  if(a&&a->trace) {
    if(a->trace->file)finish(a->trace,"Trace stopped");
    sim_set_instruction_hook(a->sim,NULL,NULL);
  }
}
void np_trace_dispose(np_app *a) {if(a){np_trace_stop(a);free(a->trace);a->trace=NULL;}}
const char *np_trace_status(np_app *a) {
  if(!a||!a->trace)return "Trace inactive";
  np_trace *t=a->trace;
  if(t->file)snprintf(t->status,sizeof t->status,"Tracing (%" PRIu64 " instructions, %zu bytes)",t->instructions,t->bytes);
  return t->status;
}
void np_trace_frame(sim_t *sim,bool incoming,unsigned frame) {
  if(sim->instruction_hook!=instruction)return;
  np_trace *t=sim->instruction_hook_ref;
  if(t->options&NP_TRACE_HPIL)emit(t,"%" PRIu64 " HPIL %s %03X\n",sim_get_cycle_count(sim),incoming?"RX":"TX",frame);
}
unsigned np_debug_steps(np_app *a,unsigned count) {
  if(!a||!count||count>100000)return 0;
  np_release(a);sim_stop(a->sim);
  /* Cricket advances its clock and scan cycles in SLEEP. A manual step
     counts ROM instructions; Run services timed wakeups. */
  chip_t *cpu=sim_get_next_chip(a->sim,NULL);
  int sleeping=calcdef_get_arch(sim_get_calcdef(a->sim))==ARCH_CRICKET
                 ? sim_find_register(a->sim,cpu,"sleeping") : -1;
  unsigned done=0;
  while(done<count) {
    uint64_t asleep;
    if(sleeping>=0 && sim_read_register(a->sim,cpu,sleeping,0,&asleep) && asleep)break;
    /* Explicit stepping can leave a breakpoint at the current PC. Subsequent
       instructions honor breakpoints, like repeated single-step then run. */
    if(done&&sim_breakpoint_matches_current(a->sim))break;
    uint64_t before=sim_get_cycle_count(a->sim);
    sim_single_inst(a->sim);
    if(sim_get_cycle_count(a->sim)==before)break;
    done++;
  }
  return done;
}
