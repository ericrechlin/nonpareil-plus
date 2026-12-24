/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "state_io.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x)                                                               \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x);             \
      return 1;                                                                \
    }                                                                          \
  } while (0)
static void press(np_app *a, int key) {
  np_key(a, key, true);
  sim_advance(a->sim, 5000);
  np_key(a, key, false);
  sim_advance(a->sim, 5000);
}
int main(int argc, char **argv) {
  CHECK(argc >= 2);
  np_app *a = np_open(argv[1]);
  CHECK(a);
  CHECK(a->width > 100);
  CHECK(a->height > 100);
  sim_advance(a->sim, 10000);
  sim_key(a->sim, 41, true);
  sim_advance(a->sim, 5000);
  sim_key(a->sim, 41, false);
  sim_advance(a->sim, 10000);
  press(a, 8);
  press(a, '2');
  press(a, 13);
  press(a, '3');
  press(a, '+');
  int digit = !strcmp(a->kml->model, "16c") ? 8 : 1;
  CHECK((a->display[digit] & 0x7f) == 0x6d); /* 2 ENTER 3 + -> 5 */
  if (digit == 1)
    CHECK((a->display[2] & 0x7f) == 0x3f);
  CHECK(np_state_save(a, "native-test.nst"));
  press(a, '9');
  CHECK((a->display[digit] & 0x7f) == 0x6f);
  CHECK(np_state_restore(a, "native-test.nst"));
  sim_advance(a->sim, 10000);
  CHECK((a->display[digit] & 0x7f) == 0x6d);
  /* Break at an instruction boundary, then clear and resume. */
  sim_stop(a->sim);sim_single_inst(a->sim);
  chip_t *cpu=sim_get_next_chip(a->sim,NULL);uint64_t pc=0;
  for(int r=0;r<sim_get_reg_count(a->sim,cpu);r++)
    if(!strcmp(sim_get_register_info(a->sim,cpu,r)->name,"pc"))CHECK(sim_read_register(a->sim,cpu,r,0,&pc));
  sim_set_breakpoint(a->sim,(addr_t)pc);
  sim_start(a->sim);uint64_t break_cycles=sim_get_cycle_count(a->sim);
  sim_advance(a->sim,100);CHECK(!sim_running(a->sim));CHECK(sim_get_cycle_count(a->sim)==break_cycles);
  sim_clear_breakpoint(a->sim,(addr_t)pc);sim_start(a->sim);
  sim_key(a->sim,17,true);sim_advance(a->sim,5000);sim_key(a->sim,17,false);
  CHECK(sim_get_cycle_count(a->sim)>break_cycles);
  remove("native-test.nst");
  CHECK(np_render(a));
  uint64_t frames = a->rendered_frames;
  for (int i = 0; i < 1000; i++)
    CHECK(!np_render(a));
  CHECK(a->rendered_frames == frames);
  CHECK(memcmp(a->base, a->pixels, (size_t)a->width * a->height * 4) != 0);
  char debug[8192];
  np_debug(a, debug, sizeof debug);
  CHECK(strstr(debug, "stack[3]"));
  CHECK(strstr(debug, "pc[0]"));
  const int quick_keys[]={8,'2',13,'3','+'};
  for(unsigned i=0;i<sizeof(quick_keys)/sizeof(quick_keys[0]);i++) {
    np_key(a,quick_keys[i],true);np_key(a,quick_keys[i],false);
  }
  sim_advance(a->sim,20000);
  bool quick_five=false;
  for(int i=0;i<15;i++)quick_five|=(a->display[i]&0x7f)==0x6d;
  CHECK(quick_five);
  np_pointer(a, 350, 250, true);
  np_release(a);
  CHECK(a->pressed == NP_NO_KEY);

  sim_stop(a->sim);
  uint64_t before, after;
  before = sim_get_cycle_count(a->sim);
  np_tick(a, 0.05);
  after = sim_get_cycle_count(a->sim);
  CHECK(before == after);
  if (argc > 2) {
    FILE *f = fopen(argv[2], "wb");
    CHECK(f);
    fprintf(f, "P6\n%d %d\n255\n", a->width, a->height);
    for (int i = 0; i < a->width * a->height; i++) {
      unsigned char p[3] = {a->pixels[i] >> 16, a->pixels[i] >> 8,
                            a->pixels[i]};
      fwrite(p, 1, 3, f);
    }
    fclose(f);
  }
  np_close(a);
  for (int repeat = 0; repeat < 3; repeat++) {
    a = np_open(argv[1]);
    CHECK(a);
    np_tick(a, 0.05);
    np_render(a);
    np_close(a);
  }
  puts("PASS: ROM arithmetic, state round trip, KML input, rendering, "
       "debugger, pause");
  return 0;
}
