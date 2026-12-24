/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "debug.h"
#include "program_memory.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { \
  fprintf(stderr,"HP65 line %d: %s\n",__LINE__,#x); np_close(a); return 1; \
} } while (0)
static void key(np_app *a, int k) {
  sim_key(a->sim, k, true); sim_advance(a->sim, 2000);
  sim_key(a->sim, k, false); sim_advance(a->sim, 20000);
}
static void sequence(np_app *a, const int *keys, size_t count) {
  for (size_t i = 0; i < count; i++) key(a, keys[i]);
}
#define KEYS(...) do { const int k[] = {__VA_ARGS__}; sequence(a,k,sizeof(k)/sizeof(k[0])); } while(0)
static uint64_t reg(np_app *a, char *name, unsigned index) {
  chip_t *c = sim_get_next_chip(a->sim,NULL); uint64_t v = UINT64_MAX;
  int r = sim_find_register(a->sim,c,name);
  if(r >= 0) sim_read_register(a->sim,c,r,index,&v);
  return v;
}
static bool put(np_app *a, char *name, unsigned index, uint64_t v) {
  chip_t *c = sim_get_next_chip(a->sim,NULL);
  int r = sim_find_register(a->sim,c,name);
  return r >= 0 && sim_write_register(a->sim,c,r,index,&v);
}
static bool display(np_app *a, unsigned digit) {
  static const unsigned segments[] = {0x3f,6,0x5b,0x4f,0x66,0x6d,0x7d,7,0x7f,0x6f};
  return !a->display[0] && a->display[1] == segments[digit] &&
         a->display[2] == 0x80 && a->display[3] == 0x3f && a->display[4] == 0x3f;
}
int main(int argc, char **argv) {
  if(argc != 2) return 2;
  np_app *a = np_open(argv[1]); CHECK(a);
  sim_advance(a->sim,100000); CHECK(display(a,0));
  // DSP twice reaches ROM L04313's 0->f7, formerly an unmapped opcode.
  KEYS(21,21,44); CHECK(display(a,0));
  KEYS(21,74,73,41,74,61); // DSP3; 2 ENTER 3 +
  CHECK(strstr(np_display_text(a),"5.000"));
  KEYS(21,73); CHECK(display(a,5)); // DSP2 restores normal formatting.
  sim_reset(a->sim);sim_advance(a->sim,100000);
  KEYS(73,41,74,61); CHECK(display(a,5));
  char report[32768]; np_debug(a,report,sizeof report);
  CHECK(strstr(report,"X       \"5.00\"  (display, rounded)"));
  CHECK(strstr(report,"Last X  3.000000000e+00"));
  KEYS(44,54,31,54); CHECK(display(a,3)); // sqrt(9)
  KEYS(32,54); CHECK(display(a,9)); // inverse sqrt = square
  KEYS(33,72,44,34,72); CHECK(display(a,9)); // STO 1, CLx, RCL 1
  CHECK(sim_set_switch(a->sim,1,1)); sim_advance(a->sim,10000);
  KEYS(31,44); // clear program
  CHECK(reg(a,"hp65_program",0)==63 && reg(a,"hp65_program",1)==61);
  for(unsigned i=2;i<102;i++) CHECK(reg(a,"hp65_program",i)==0);
  KEYS(23,11,73,41,74,61,24); // LBL A; 2 ENTER 3 +; RTN
  const unsigned program[]={63,43,30,3,62,2,22,42,61};
  for(unsigned i=0;i<sizeof(program)/sizeof(program[0]);i++)
    CHECK(reg(a,"hp65_program",i)==program[i]);
  CHECK(np_state_save(a,"hp65-program.nst"));
  KEYS(31,44); CHECK(reg(a,"hp65_program",2)==0);
  CHECK(np_state_restore(a,"hp65-program.nst"));
  for(unsigned i=0;i<sizeof(program)/sizeof(program[0]);i++)
    CHECK(reg(a,"hp65_program",i)==program[i]);
  CHECK(sim_set_switch(a->sim,1,0)); sim_advance(a->sim,10000);
  KEYS(44,11); CHECK(display(a,5));
  CHECK(np_state_save(a,"hp65-run.nst"));
  // Reject both unsafe lengths and cross-field pointer corruption atomically.
  CHECK(put(a,"hp65_length",0,0)); CHECK(np_state_save(a,"hp65-bad.nst"));
  sim_t *old=a->sim; CHECK(!np_state_restore(a,"hp65-bad.nst")); CHECK(a->sim==old);
  CHECK(np_state_restore(a,"hp65-run.nst"));
  CHECK(put(a,"hp65_program",8,0)); CHECK(np_state_save(a,"hp65-bad.nst"));
  old=a->sim; CHECK(!np_state_restore(a,"hp65-bad.nst")); CHECK(a->sim==old);
  CHECK(np_state_restore(a,"hp65-run.nst"));
  KEYS(44,11); CHECK(display(a,5));
  // Editing removes a complete preceding step and subsequent input replaces it.
  CHECK(sim_set_switch(a->sim,1,1)); sim_advance(a->sim,10000);
  KEYS(35,44); // g DEL deletes RTN immediately before pointer.
  CHECK(reg(a,"hp65_program",7)==61);
  KEYS(24); CHECK(reg(a,"hp65_program",7)==42);
  // A calls B using the controller's one-level return marker. Restore while
  // that marker is active, then finish the same calculation.
  KEYS(31,44,23,11,73,41,12,61,24,23,12,74,24);
  np_program_info catalog;
  CHECK((np_capabilities(a) & NP_CAP_PROGRAM_MEMORY) &&
        np_progmem_catalog_for(a)==NP_PROGMEM_HP65_MEMORY &&
        np_progmem_catalog(a,&catalog,1)==1 && !strcmp(catalog.name,"All steps"));
  CHECK(np_progmem_view(a,1)==NULL);
  char *program_view=np_progmem_view(a,0);
  CHECK(program_view);
  CHECK(sim_set_switch(a->sim,1,0)); sim_advance(a->sim,10000);
  key(a,44); sim_key(a->sim,11,true); sim_advance(a->sim,2000); sim_key(a->sim,11,false);
  unsigned cycles=0;
  while(reg(a,"hp65_length",0)!=103 && cycles++<100000) sim_advance(a->sim,1);
  CHECK(cycles<100000);
  sim_key(a->sim,11,false);
  sim_stop(a->sim);
  np_key(a,'2',true);
  CHECK(a->held_input_count==1);
  uint64_t before=sim_get_cycle_count(a->sim), pc=reg(a,"pc",0), slots[103];
  for(unsigned i=0;i<103;i++) slots[i]=reg(a,"hp65_program",i);
  char display_before[40];
  snprintf(display_before,sizeof display_before,"%s",np_display_text(a));
  char *in_subroutine=np_progmem_view(a,0);
  CHECK(in_subroutine && !strcmp(in_subroutine,program_view));
  free(in_subroutine); free(program_view);
  uint8_t mode=255;
  CHECK(!sim_running(a->sim) && a->held_input_count==1 && a->pressed==73 &&
        sim_get_cycle_count(a->sim)==before && reg(a,"pc",0)==pc &&
        sim_get_switch(a->sim,1,&mode) && mode==0 &&
        !strcmp(np_display_text(a),display_before));
  for(unsigned i=0;i<103;i++) CHECK(reg(a,"hp65_program",i)==slots[i]);
  np_key(a,'2',false);
  sim_start(a->sim);
  CHECK(np_state_save(a,"hp65-call.nst"));
  CHECK(np_state_restore(a,"hp65-call.nst"));
  sim_advance(a->sim,100000); CHECK(display(a,5));
  CHECK(reg(a,"hp65_length",0)==102);
  // Label search. A label key inside a program (subroutine call, controller
  // "mark and search") finds the first matching label from the top of memory;
  // keyboard A-E and GTO ("search for label") search forward from the
  // pointer and wrap. Duplicate labels make every path observable.
  CHECK(sim_set_switch(a->sim,1,1)); sim_advance(a->sim,10000);
  KEYS(31,44,
       23,12,72,24,      // LBL B  1 RTN   (first B, top of memory)
       23,72,54,84,      // LBL 1  9 R/S   (first label 1)
       23,73,64,84,      // LBL 2  6 R/S   (only label 2, near the top)
       23,11,12,84,      // LBL A  B R/S   (in-program call of B)
       23,12,73,24,      // LBL B  2 RTN   (second B)
       23,13,74,84,      // LBL C  3 R/S
       23,14,22,72,      // LBL D  GTO 1
       23,72,62,84,      // LBL 1  4 R/S   (second label 1)
       23,15,22,73);     // LBL E  GTO 2   (must wrap to the top)
  CHECK(sim_set_switch(a->sim,1,0)); sim_advance(a->sim,10000);
  KEYS(24); sim_advance(a->sim,200000);           // RTN: pointer to top
  KEYS(11); sim_advance(a->sim,400000);
  CHECK(display(a,1)); CHECK(reg(a,"hp65_length",0)==102); // call from top
  KEYS(12); sim_advance(a->sim,400000); CHECK(display(a,2)); // keyboard B forward
  KEYS(13); sim_advance(a->sim,400000); CHECK(display(a,3));
  KEYS(12); sim_advance(a->sim,400000); CHECK(display(a,1)); // keyboard B wraps
  KEYS(14); sim_advance(a->sim,400000); CHECK(display(a,4)); // GTO 1 forward
  KEYS(15); sim_advance(a->sim,400000); CHECK(display(a,6)); // GTO 2 wraps
  KEYS(13,11); sim_advance(a->sim,400000); CHECK(display(a,1)); // call from below
  CHECK(sim_set_switch(a->sim,1,1)); sim_advance(a->sim,10000);
  // Filling all 100 steps must never write beyond the controller array.
  KEYS(31,44);
  for(unsigned i=0;i<110;i++) key(a,72);
  CHECK(reg(a,"hp65_length",0)==102);
  CHECK(reg(a,"hp65_program",101)==61);
  for(unsigned i=1;i<101;i++) CHECK(reg(a,"hp65_program",i)==4);
  CHECK(np_state_save(a,"hp65-full.nst"));
  CHECK(np_state_restore(a,"hp65-full.nst"));
  CHECK(reg(a,"hp65_program",101)==61);
  char *full=np_progmem_view(a,0);
  CHECK(full && !strncmp(full,"001  01\n",8) && strstr(full,"100  01\n"));
  free(full);

  // Full memory, stopped in a subroutine called from the last step: a step
  // keyed there pushes the last step out, never the main program pointer.
  KEYS(31,44,23,12,84,24);                  // LBL B R/S RTN
  for(unsigned i=0;i<92;i++) key(a,72);
  KEYS(23,11,74,12);                        // LBL A 3 B
  CHECK(sim_set_switch(a->sim,1,0)); sim_advance(a->sim,10000);
  KEYS(24,11); sim_advance(a->sim,2000000);
  CHECK(reg(a,"hp65_length",0)==103 && reg(a,"hp65_program",102)==61);
  CHECK(sim_set_switch(a->sim,1,1)); sim_advance(a->sim,10000);
  KEYS(74,74);
  CHECK(reg(a,"hp65_program",102)==61 && reg(a,"hp65_program",6)==57);
  CHECK(np_state_save(a,"hp65-full.nst") && np_state_restore(a,"hp65-full.nst"));
  // Past the main pointer, g DEL deletes the step before that pointer.
  for(unsigned i=0;i<110 && reg(a,"hp65_program",101)!=61;i++) key(a,25);
  CHECK(reg(a,"hp65_program",101)==61 && reg(a,"hp65_program",102)==57);
  // The first one makes room (full memory does not take the g it deletes too).
  KEYS(35,44);
  unsigned main_at=100;
  while(main_at>96 && reg(a,"hp65_program",main_at)!=61) main_at--;
  CHECK(reg(a,"hp65_program",main_at)==61 && reg(a,"hp65_program",main_at+1)==57);
  KEYS(35,44);
  CHECK(reg(a,"hp65_program",main_at-1)==61 && reg(a,"hp65_program",main_at)==57);
  CHECK(np_state_save(a,"hp65-full.nst") && np_state_restore(a,"hp65-full.nst"));
  CHECK(sim_set_switch(a->sim,1,0)); sim_advance(a->sim,10000);
  KEYS(24); sim_advance(a->sim,100000);
  CHECK(sim_set_switch(a->sim,1,1)); sim_advance(a->sim,10000);

  // Compare each non-marker word, including both display-only aliases,
  // with the real PRGM/SST display. The rest of cleared memory shows NOP.
  KEYS(31,44);
  unsigned slot=2;
  for(unsigned word=0;word<64;word++)
    if(word!=57 && word!=61 && word!=63)
      CHECK(put(a,"hp65_program",slot++,word));
  char *decoded=np_progmem_view(a,0);
  CHECK(decoded);
  const char *line=decoded;
  for(unsigned step=1;step<=100;step++) {
    key(a,25);
    const char *shown=np_display_text(a);
    shown+=strspn(shown," -");
    size_t width=strlen(shown);
    while(width && (shown[width-1]==' ' || shown[width-1]=='-')) width--;
    char expected[40];
    snprintf(expected,sizeof expected,"%03u  %.*s\n",step,(int)width,shown);
    if(strncmp(line,expected,strlen(expected)))
      fprintf(stderr,"Step %u, ROM shows [%.*s], view [%.*s]\n",
              step,(int)width,shown,(int)strcspn(line,"\n"),line);
    CHECK(!strncmp(line,expected,strlen(expected)));
    line+=strlen(expected);
  }
  CHECK(!*line);
  free(decoded);
  // Group-commit semantics, verified instruction-pair by instruction-pair
  // against the original Java reference (bytecode + synthetic harness;
  // see tests/reference/hp65/). The HP-65 commits a pending delayed
  // group select at exactly: taken goto, jsb (rom), select rom,
  // "1 -> s 0" (opcode 0x004 only) and "c exchange m" (0x0a8) - and at
  // nothing else. These use the natural ROM sequences.
  CHECK(sim_set_switch(a->sim,1,0)); sim_advance(a->sim,10000);
  CHECK(put(a,"group",0,0) && put(a,"rom",0,0) && put(a,"pc",0,0));
  // ROM 0x0242: delayed select group 1 (0x2b4) then c exchange m (0x0a8).
  CHECK(put(a,"group",0,0) && put(a,"rom",0,2) && put(a,"pc",0,0x42));
  sim_single_inst(a->sim);
  CHECK(reg(a,"del_group",0)==1 && reg(a,"group",0)==0); // pending only
  sim_single_inst(a->sim);
  CHECK(reg(a,"group",0)==1); // committed at c exchange m
  // ROM 0x09E8: delayed select group 0 (0x234) then "1 -> s 0" (0x004).
  CHECK(put(a,"group",0,0) && put(a,"rom",0,9) && put(a,"pc",0,0xE8));
  sim_single_inst(a->sim);
  CHECK(reg(a,"del_group",0)==0);
  CHECK(put(a,"group",0,1)); // as if the sequence ran from group 1
  sim_single_inst(a->sim);
  CHECK(reg(a,"group",0)==0); // committed at "1 -> s 0"
  // ROM 0x00C1: delayed select group 1 then select rom 2 (0x110):
  // select rom also commits the pending group, per the reference.
  CHECK(put(a,"group",0,0) && put(a,"rom",0,0) && put(a,"pc",0,0xC1));
  sim_single_inst(a->sim);
  sim_single_inst(a->sim);
  CHECK(reg(a,"group",0)==1 && reg(a,"rom",0)==2 && reg(a,"del_rom",0)==2);
  // Negative controls with patched words (restored afterwards): neither
  // a nop nor "1 -> s 1" commits a pending select - the reference
  // commits at 0x004 only, never generically at the next instruction.
  rom_word_t orig40, orig41;
  CHECK(sim_read_rom(a->sim,0,0x40,&orig40) && sim_read_rom(a->sim,0,0x41,&orig41));
  rom_word_t w;
  const struct { unsigned w0, w1, start, want; const char *what; } syn[] = {
    {0x2b4, 0x000, 0, 0, "nop does not commit"},
    {0x2b4, 0x044, 0, 0, "1 -> s 1 does not commit"},
    {0x2b4, 0x004, 0, 1, "1 -> s 0 commits"},
  };
  for (unsigned i = 0; i < sizeof syn / sizeof syn[0]; i++) {
    w=(rom_word_t)syn[i].w0; CHECK(sim_write_rom(a->sim,0,0x40,&w));
    w=(rom_word_t)syn[i].w1; CHECK(sim_write_rom(a->sim,0,0x41,&w));
    CHECK(put(a,"group",0,syn[i].start) && put(a,"rom",0,0) && put(a,"pc",0,0x40));
    sim_single_inst(a->sim);
    sim_single_inst(a->sim);
    CHECK(reg(a,"group",0)==syn[i].want); // syn[i].what
  }
  CHECK(sim_write_rom(a->sim,0,0x40,&orig40) && sim_write_rom(a->sim,0,0x41,&orig41));
  // Execute the unchanged firmware's F7 instruction for all four input
  // states. Original JAR op_0f handler probe has this exact truth table;
  // its dispatch table had omitted opcode 992 (see reference README).
  sim_reset(a->sim);
  rom_word_t flag7;
  CHECK(sim_read_rom(a->sim,0,02313,&flag7) && flag7==01740);
  for(unsigned f7=0;f7<2;f7++)for(unsigned s11=0;s11<2;s11++) {
    CHECK(put(a,"group",0,0)&&put(a,"rom",0,4)&&put(a,"pc",0,0313));
    CHECK(put(a,"del_group",0,0)&&put(a,"del_rom",0,4));
    CHECK(put(a,"hp65_busy",0,0)&&put(a,"hp65_flags",0,0x3f|(f7<<7)));
    CHECK(put(a,"s",0,s11<<11));
    char listing[8192];np_debug_disassembly(a,listing,sizeof listing);
    CHECK(strstr(listing,"fs?c 7"));
    sim_single_inst(a->sim);
    CHECK(reg(a,"hp65_flags",0)==0x3f);
    CHECK(((reg(a,"s",0)>>11)&1)==(s11|f7));
  }
  remove("hp65-program.nst"); remove("hp65-run.nst");
  remove("hp65-bad.nst"); remove("hp65-full.nst");
  remove("hp65-call.nst");
  np_close(a);
  puts("PASS HP65 arithmetic, sqrt/square, storage, program execution/editing/capacity, label search and checked state");
  return 0;
}
