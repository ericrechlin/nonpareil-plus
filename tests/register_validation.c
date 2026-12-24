/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Compare shared preflight with real custom setters without running the CPU. */
#include "app.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "hepax.h"
#include "mod1_file.h"
#include <assert.h>
#include <string.h>

static void audit_setters(np_app *a) {
  for (chip_t *c=sim_get_next_chip(a->sim,NULL); c; c=sim_get_next_chip(a->sim,c)) {
    const chip_detail_t *chip=get_chip_detail(c);
    for (int r=0;r<chip->reg_count;r++) {
      reg_accessor_t *setter=chip->reg_detail[r].set;
      if (!setter || setter==set_reg || setter==set_digits || setter==set_bools) continue;
      /* Fail closed if another constrained custom setter joins these fixtures. */
      assert(chip->info.type==CHIP_WOODSTOCK_PICK || chip->info.type==CHIP_HEPAX);
    }
  }
}
static uint64_t registers_hash(np_app *a) {
  uint64_t h=14695981039346656037ULL;
  for(chip_t *c=sim_get_next_chip(a->sim,NULL);c;c=sim_get_next_chip(a->sim,c))
    for(int r=0;r<sim_get_reg_count(a->sim,c);r++) {
      const reg_info_t *info=sim_get_register_info(a->sim,c,r);
      for(int i=0;i<info->array_element_count;i++) {
        uint64_t value;assert(sim_read_register(a->sim,c,r,i,&value));
        h=(h^value)*1099511628211ULL;
      }
    }
  return h;
}
static void pick(const char *model) {
  np_app *a=np_open(model);assert(a);sim_stop(a->sim);audit_setters(a);
  chip_t *c=sim_find_chip(a->sim,"PICK",0);assert(c);
  unsigned checked=0;
  for(int r=0;r<sim_get_reg_count(a->sim,c);r++) {
    const reg_info_t *info=sim_get_register_info(a->sim,c,r);
    assert(info->element_bits<=12);
    for(int index=0;index<info->array_element_count;index++) {
      uint64_t original;assert(sim_read_register(a->sim,c,r,index,&original));
      for(uint64_t v=0;v<=(UINT64_C(1)<<info->element_bits);v++) {
        uint64_t before,after;assert(sim_read_register(a->sim,c,r,index,&before));
        uint64_t hash=registers_hash(a);
        bool valid=np_register_value_valid(a->sim,c,info->name,v);
        assert(hash==registers_hash(a));
        bool written=sim_write_register(a->sim,c,r,index,&v);
        assert(valid==written);
        assert(sim_read_register(a->sim,c,r,index,&after));
        assert(after==(written?v:before));
        checked++;
      }
      assert(sim_write_register(a->sim,c,r,index,&original));
    }
  }
  printf("PASS %s: %u PICK values/array positions, preflight matches setter without mutation\n",a->kml->model,checked);
  np_close(a);
}
static void fixture(const char *path) {
  FILE *f=fopen(path,"wb");assert(f);
  mod1_file_header_t h={0};memcpy(h.FileFormat,"MOD1",5);
  strcpy(h.Title,"Register HEPAX validation fixture");h.Hardware=HARDWARE_HEPAX;h.NumPages=4;
  assert(fwrite(&h,1,sizeof h,f)==sizeof h);
  for(int i=0;i<4;i++) {
    mod1_file_page_t p={0};p.PageGroup=1;p.Page=POSITION_EVEN;p.Bank=i+1;p.BankGroup=1;p.Image[0]=i+1;
    assert(fwrite(&p,1,sizeof p,f)==sizeof p);
  }
  assert(!fclose(f));
}
static uint64_t rom_hash(np_app *a) {
  uint64_t h=14695981039346656037ULL;
  for(unsigned bank=0;bank<4;bank++)for(unsigned address=0;address<65536;address++) {
    rom_word_t value;
    if(sim_read_rom(a->sim,bank,address,&value))h=(h^((uint64_t)address<<16)^((uint64_t)bank<<32)^value)*1099511628211ULL;
  }
  return h;
}
static void hepax(const char *model) {
  const char *path="register-validation-hepax.mod";fixture(path);
  np_app *a=np_open(model);assert(a);assert(np_module_load(a,path));sim_stop(a->sim);audit_setters(a);
  chip_t *c=sim_find_chip(a->sim,"HEPAX",0);assert(c);
  int r=sim_find_register(a->sim,c,"rom_page");assert(r>=0);
  uint64_t home;assert(sim_read_register(a->sim,c,r,0,&home));
  for(uint64_t dest=0;dest<=16;dest++) {
    uint64_t words=rom_hash(a),regs=registers_hash(a);
    bool valid=np_register_value_valid(a->sim,c,"rom_page",dest);
    assert(valid==(dest<16));assert(valid==hepax_can_move_rom_to_page(a->sim,(unsigned)dest));
    assert(words==rom_hash(a) && regs==registers_hash(a));
    assert(sim_write_register(a->sim,c,r,0,&dest)==valid);
    assert(sim_write_register(a->sim,c,r,0,&home));
    assert(words==rom_hash(a) && regs==registers_hash(a));
  }
  /* A missing source bank makes an otherwise in-width destination invalid.
   * Actual setter and preflight both leave all remaining ROM/registers intact. */
  assert(sim_destroy_page(a->sim,3,(unsigned)home));
  uint64_t words=rom_hash(a),regs=registers_hash(a),dest=home==7?6:7;
  assert(!np_register_value_valid(a->sim,c,"rom_page",dest));
  assert(!hepax_can_move_rom_to_page(a->sim,(unsigned)dest));
  assert(!sim_write_register(a->sim,c,r,0,&dest));
  assert(words==rom_hash(a) && regs==registers_hash(a));
  /* Existing same-page no-op behavior is preserved, even with a missing bank. */
  assert(np_register_value_valid(a->sim,c,"rom_page",home));
  assert(sim_write_register(a->sim,c,r,0,&home));
  np_close(a);remove(path);
  puts("PASS HEPAX dynamic preflight: all pages, missing-bank rejection, unchanged ROM/registers");
}
int main(int argc,char **argv) {
  assert(argc==4);pick(argv[1]);pick(argv[2]);hepax(argv[3]);return 0;
}
