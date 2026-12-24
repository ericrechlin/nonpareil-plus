/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "trace.h"
#include "breakpoint.h"
#include "debug_record.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "elapsed_time_us.h"
static size_t contents(const char *path,char *buffer,size_t cap) {
 FILE *f=fopen(path,"rb");assert(f);size_t n=fread(buffer,1,cap-1,f);
 assert(!ferror(f));fclose(f);buffer[n]=0;return n;
}
int main(int argc,char **argv) {
 assert(argc==2);np_app *a=np_open(argv[1]);assert(a);
 char path[100];snprintf(path,sizeof path,"trace-%s-test.log",a->kml->model);
 if(!strcmp(a->kml->model,"01")) {
  sim_debug_record *record = sim_record_open(a->sim);
  assert(record && sim_profile_start(a->sim));
  sim_single_inst(a->sim);
  assert(!record->count && record->sleep_ticks == 1);
  /* The production watch idles in SLEEP until a key or clock event. */
  assert(np_debug_steps(a,1)==0);
  assert(np_trace_start(a,path,false,0,4096));
  np_key(a,'7',true);
  assert(np_debug_steps(a,1)==1);
  np_trace_stop(a);
  assert(strstr(np_trace_status(a),"1 instructions"));
  char watch[4096];
  contents(path,watch,sizeof watch);
  assert(strstr(watch,"1#"));
  np_close(a);remove(path);
  puts("PASS HP-01 sleep, key wake and one traced ROM instruction");
  return 0;
 }
 assert(!np_set_speed(a,-1)&&!np_set_speed(a,17));
 assert(!np_set_speed(a,NAN)&&!np_set_speed(a,INFINITY));
 if(!strcmp(a->kml->model,"35")) {
  sim_start(a->sim);uint64_t before=sim_get_cycle_count(a->sim);
  np_tick(a,0.01);uint64_t normal=sim_get_cycle_count(a->sim)-before;
  assert(np_set_speed(a,4));before=sim_get_cycle_count(a->sim);np_tick(a,0.01);
  uint64_t fast=sim_get_cycle_count(a->sim)-before;
  assert(normal>0&&fast>=normal*4-4&&fast<=normal*4+4);
  assert(np_set_speed(a,0));before=sim_get_cycle_count(a->sim);
  uint64_t start=get_elapsed_time_us();np_tick(a,0.01);
  uint64_t maximum=sim_get_cycle_count(a->sim)-before;
  assert(maximum>0 && get_elapsed_time_us()-start<250000);
  printf("Maximum: %llu cycles versus normal %llu in 10ms quantum\n",
         (unsigned long long)maximum,(unsigned long long)normal);
  assert(np_breakpoint_set(a,""));before=sim_get_cycle_count(a->sim);
  np_tick(a,0.01);assert(!sim_running(a->sim));
  assert(sim_get_cycle_count(a->sim)==before);
  addr_t bp;int bank;bool enabled;
  assert(sim_breakpoint_get(a->sim,0,&bp,&bank,&enabled));
  sim_clear_breakpoint(a->sim,bp);sim_start(a->sim);
  before=sim_get_cycle_count(a->sim);np_tick(a,NAN);np_tick(a,INFINITY);
  assert(sim_get_cycle_count(a->sim)==before);
  sim_stop(a->sim);before=sim_get_cycle_count(a->sim);np_tick(a,0.01);
  assert(sim_get_cycle_count(a->sim)==before);assert(np_set_speed(a,1));
 }
 assert(!np_trace_start(a,"/path/which/does/not/exist/trace",false,0,4096));
 assert(np_trace_start(a,path,false,NP_TRACE_CPU|NP_TRACE_OCTAL|NP_TRACE_HPIL,100000));
 assert(!np_trace_start(a,path,false,0,4096));
 sim_debug_record *record = sim_record_open(a->sim);
 assert(record && sim_profile_start(a->sim));
 uint64_t first_cycle = sim_get_cycle_count(a->sim);
 assert(np_debug_steps(a,20)==20);assert(!sim_running(a->sim));
 assert(record->count == 20 && record->profiling);
 uint64_t instructions = 0, cycles = 0;
 for (unsigned i = 0; i < SIM_PROFILE_SLOTS; i++) {
   instructions += record->profile[i].instructions;
   cycles += record->profile[i].cycles;
 }
 assert(instructions == 20 && cycles == sim_get_cycle_count(a->sim) - first_cycle);
 for (unsigned i = 0; i < 20; i++) {
   sim_history_entry e = record->history[i];
   rom_word_t word;
   bool mapped = sim_read_rom(a->sim, e.bank, e.address, &word);
   /* A Nut fetch in an empty module slot returns zero. */
   assert(e.cycles && !e.marker && (mapped ? word == e.words[0] : e.words[0] == 0));
 }
 np_trace_frame(a->sim,true,0x123);np_trace_frame(a->sim,false,0x456);
 np_trace_stop(a);char buffer[100001];size_t n=contents(path,buffer,sizeof buffer);
 assert(n>200&&strstr(buffer,"HPIL RX 123")&&strstr(buffer,"HPIL TX 456"));
 assert(strstr(buffer,"a[0]="));
 assert(np_trace_start(a,path,true,0,4096));assert(np_debug_steps(a,3)==3);
 np_trace_stop(a);assert(contents(path,buffer,sizeof buffer)>n);
 assert(np_trace_start(a,path,false,NP_TRACE_CPU,256));
 np_debug_steps(a,30);assert(strstr(np_trace_status(a),"limit"));
 np_trace_stop(a);assert(contents(path,buffer,sizeof buffer)<=256);
 assert(np_debug_steps(a,0)==0&&np_debug_steps(a,100001)==0);
 addr_t pc;
 assert(np_debug_pc(a,&pc));
 bank_t bank=sim_effective_rom_bank(a->sim,pc);
 /* A private run target still works with all user breakpoints disabled. */
 sim_set_breakpoint_bank(a->sim,pc,bank);
 sim_breakpoints_enable(a->sim,false);
 sim_run_to(a->sim,bank,pc);
 sim_advance(a->sim,2);
 assert(!sim_running(a->sim) && !sim_breakpoint_matches_current(a->sim));
 assert(sim_breakpoint_count(a->sim)==1 && !sim_breakpoints_enabled(a->sim));
 sim_run_to(a->sim,bank,pc);
 sim_stop(a->sim);
 assert(!sim_breakpoint_matches_current(a->sim));
 assert(np_trace_start_filtered(a,path,false,0,4096,bank,pc,pc));
 assert(np_debug_steps(a,1)==1);
 np_trace_stop(a);assert(strstr(np_trace_status(a),"1 instructions"));
 assert(np_trace_start_filtered(a,path,false,0,4096,(bank+1)%4,0,0xffff));
 assert(np_debug_steps(a,1)==1);
 np_trace_stop(a);assert(strstr(np_trace_status(a),"0 instructions"));
 if (!strcmp(a->kml->model, "35")) {
   assert(np_debug_steps(a, SIM_HISTORY_SIZE + 1) == SIM_HISTORY_SIZE + 1);
   assert(record->count == SIM_HISTORY_SIZE);
   for (unsigned i = 1; i < SIM_HISTORY_SIZE; i++)
     assert(record->history[(record->next+i)%SIM_HISTORY_SIZE].cycle >
            record->history[(record->next+i-1)%SIM_HISTORY_SIZE].cycle);
 }
 if (!strcmp(a->kml->model, "41cv")) {
   chip_t *cpu = sim_get_next_chip(a->sim, NULL);
   uint64_t pc_value = 0x03f5;
   assert(sim_write_register(a->sim, cpu, sim_find_register(a->sim,cpu,"pc"), 0, &pc_value));
   assert(!record->profiling && record->history[(record->next + SIM_HISTORY_SIZE-1)%SIM_HISTORY_SIZE].marker);
   assert(sim_profile_start(a->sim) && np_debug_steps(a,1)==1);
   sim_history_entry e = record->history[(record->next + SIM_HISTORY_SIZE-1)%SIM_HISTORY_SIZE];
   rom_word_t second;
   assert(e.address == 0x03f5 && e.cycles == 2);
   assert(sim_read_rom(a->sim,e.bank,e.address+1,&second) && e.words[1] == second);
 }
 sim_reset(a->sim);
 assert(!record->profiling && record->history[(record->next + SIM_HISTORY_SIZE-1)%SIM_HISTORY_SIZE].marker);
 np_close(a);remove(path);puts("PASS instruction traces, options, append, bounded output, paused multistep");
 return 0;
}
