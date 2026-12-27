/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "paper_render.h"
#include "magcard.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_woodstock.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x);                     \
      np_close(a);                                                             \
      return 1;                                                                \
    }                                                                          \
  } while (0)
int main(int argc, char **argv) {
  if (argc != 2)
    return 2;
  np_app *a = np_open(argv[1]);
  if (!a)
    return 1;
  sim_advance(a->sim, 100000);
  if (a->card_chip) {
    int program_switch = !strcmp(a->kml->model, "67") ? 1 : 2;
    CHECK(!np_card_erase_warning(a, NULL));
    sim_set_switch(a->sim, program_switch, 0);
    sim_advance(a->sim, 10000);
    CHECK(np_card_insert(a, NULL, true, false));
    CHECK(!np_card_insert(a, NULL, true, false));
    /* Blank media is written with the calculator in program mode. */
    for (int i = 0; i < 100 && a->card_busy; i++)
      sim_advance(a->sim, 10000);
    CHECK(!a->card_busy);
    CHECK(a->card_completed == 1);
    CHECK(a->programs_read == 0);
    CHECK(((crc_card_side_t *)a->card)->dirty);
    sim_set_switch(a->sim, program_switch, 1);
    sim_advance(a->sim, 10000);
    CHECK(np_card_save(a, "test-card.xml"));
    /* An empty program recorded by the ROM is a single track (3).
       Reopening it clears both blocks of 112 program steps. */
    uint64_t one = 1, word;
    CHECK(sim_write_ram(a->sim, 0x2f, &one) && sim_write_ram(a->sim, 0x10, &one));
    CHECK(np_card_erase_warning(a, "test-card.xml"));
    CHECK(sim_read_ram(a->sim, 0x2f, &word) && word == one);
    CHECK(np_card_insert(a, "test-card.xml", false, true));
    for (int i = 0; i < 100 && a->card_busy; i++)
      sim_advance(a->sim, 10000);
    CHECK(!a->card_busy);
    CHECK(((crc_card_side_t *)a->card)->write_protect);
    CHECK(a->programs_read == 1);
    CHECK(sim_read_ram(a->sim, 0x2f, &word) && !word);
    CHECK(sim_read_ram(a->sim, 0x10, &word) && !word);
    CHECK(!np_card_erase_warning(a, "test-card.xml"));
    remove("test-card.xml");
    sim_advance(a->sim, 20000);
    /* A completely unrecorded card has header zero. The ROM handles
       that as track 4, leaving the first 112 steps alone. */
    crc_card_side_t blank = {0};
    CHECK(np_magcard_write("zero-card.xml", &blank));
    CHECK(sim_write_ram(a->sim, 0x2f, &one));
    CHECK(!np_card_erase_warning(a, NULL) && !np_card_erase_warning(a, "zero-card.xml"));
    CHECK(sim_write_ram(a->sim, 0x10, &one));
    CHECK(np_card_erase_warning(a, NULL) && np_card_erase_warning(a, "zero-card.xml"));
    sim_set_switch(a->sim, program_switch, 0);
    CHECK(!np_card_erase_warning(a, NULL) && !np_card_erase_warning(a, "zero-card.xml"));
    sim_set_switch(a->sim, program_switch, 1);
    CHECK(np_card_insert(a, "zero-card.xml", false, false));
    for (int i = 0; i < 100 && a->card_busy; i++)
      sim_advance(a->sim, 10000);
    CHECK(!a->card_busy);
    CHECK(a->programs_read == 2);
    CHECK(sim_read_ram(a->sim, 0x2f, &word) && word == one);
    CHECK(sim_read_ram(a->sim, 0x10, &word) && !word);
    remove("zero-card.xml");
    printf("PASS HP-%s blank media clears 113-224, recorded empty program clears 1-224\n", a->kml->model);
    CHECK(np_card_insert(a, NULL, true, false));
    sim_reset(a->sim);
    CHECK(!a->card_busy);
    CHECK(crc_can_insert(a->card_chip));
    sim_advance(a->sim, 100000);
  }
  if (a->printer_chip) {
    // Drive the shipped firmware, not the PICK callback. 19C uses a different
    // keyboard matrix: PRx is key 65 (19c.asm @0413); Topcat PRINTx is -14.
    bool sting = !strcmp(a->kml->model, "19c");
    sim_set_switch(a->sim, sting ? 2 : 1, 0); // MAN
    const int keys[] = {'0', '2', 13, '3', '+'};
    np_paper_clear(a);
    for (unsigned i=0; i<sizeof keys/sizeof keys[0]; i++) {
      np_key(a,keys[i],true); sim_advance(a->sim,1000);
      np_key(a,keys[i],false); sim_advance(a->sim,100000);
    }
    CHECK(strchr(np_display_text(a),'5'));
    CHECK(a->paper_lines == 0); // MAN does not print every arithmetic key.
    int print_key = sting ? 65 : -14;
    sim_key(a->sim, print_key, true);
    sim_advance(a->sim, 1000);
    sim_key(a->sim, print_key, false);
    sim_advance(a->sim, 200000);
    CHECK(a->paper_lines > 0);
    bool dots = false;
    for (unsigned i = 0; i < a->paper_lines * NP_PAPER_WIDTH; i++)
      dots |= a->paper[i] != 0;
    CHECK(dots);
    CHECK(np_paper_save(a, "test-paper.pbm"));
    FILE *paper = fopen("test-paper.pbm", "rb");
    CHECK(paper);
    char magic[3]; unsigned width, height;
    int header = fscanf(paper, "%2s %u %u", magic, &width, &height);
    fclose(paper);
    /* The export is the roll - one blank lead line above the printed lines (the feed-before slots). */
    CHECK(header == 3 && !strcmp(magic,"P1") && width == NP_PAPER_WIDTH &&
          height == (unsigned)np_paper_tape_rows(a->paper_lines));
    remove("test-paper.pbm");
    np_paper_clear(a);
    CHECK(a->paper_lines == 0);
    // TRACE (19C) / ALL (Topcat) must produce paper from ordinary key entry.
    sim_set_switch(a->sim, sting ? 2 : 1, 1);
    np_key(a,'8',true);sim_advance(a->sim,1000);
    np_key(a,'8',false);sim_advance(a->sim,100000);
    np_key(a,13,true);sim_advance(a->sim,1000);
    np_key(a,13,false);sim_advance(a->sim,200000);
    CHECK(a->paper_lines > 0);
    np_paper_clear(a);
    sim_set_switch(a->sim, sting ? 2 : 1, 2); // NORM
    np_key(a,'+',true);sim_advance(a->sim,1000);
    np_key(a,'+',false);sim_advance(a->sim,200000);
    CHECK(a->paper_lines > 0);
    // Controller robustness, separately from the unmodified-ROM tests above:
    // no terminator in C must consume only its finite serial-register bits.
    act_reg_t *cpu=get_chip_data(sim_get_next_chip(a->sim,NULL));
    const int ops[]={01720,01660};
    for(unsigned n=0;n<2;n++) {
      sim_event(a->sim,a->printer_chip,event_reset,0,0,NULL);
      np_paper_clear(a); memset(cpu->c,0,sizeof cpu->c);
      // Six-bit code3 maps to numeral0 on every PICK character generator;
      // code0 is blank on some Topcat variants.
      if(n){uint64_t bits=0;for(int j=0;j<9;j++)bits|=UINT64_C(3)<<(6*j);binary_to_reg(bits,cpu->c,WSIZE);}
      cpu->op_fcn[ops[n]](a->sim,ops[n]);
      for(int i=0;i<2000;i++)sim_event(a->sim,a->printer_chip,event_cycle,0,0,NULL);
      CHECK(a->paper_lines==1);
      unsigned cells=sting?21:20, occupied=0;
      for(unsigned cell=0;cell<cells;cell++) {
        bool ink=false;for(unsigned x=0;x<7;x++)ink|=a->paper[cell*7+x]!=0;
        occupied+=ink;
      }
      CHECK(occupied==(n?9:14));
      for(unsigned x=cells*7;x<NP_PAPER_WIDTH;x++)CHECK(a->paper[x]==0);
      sim_event(a->sim,a->printer_chip,event_reset,0,0,NULL);
      np_paper_clear(a); memset(cpu->c,15,sizeof cpu->c);
      cpu->op_fcn[ops[n]](a->sim,ops[n]);
      for(int i=0;i<2000;i++)sim_event(a->sim,a->printer_chip,event_cycle,0,0,NULL);
      CHECK(a->paper_lines==0);
    }
  }
  np_close(a);
  return 0;
}
