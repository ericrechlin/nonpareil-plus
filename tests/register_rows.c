/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "register_rows.h"
#include <assert.h>
int main(int argc,char **argv) {
  assert(argc>=2);
  for(int arg=1;arg<argc;arg++) {
    np_app *a=np_open(argv[arg]);assert(a);
    np_register_rows rows={0};assert(np_rr_build(a,&rows));assert(rows.count);
    uint64_t topology=np_rr_topology(a);assert(topology);
    size_t expected=0,actual=0;
    for(chip_t *c=sim_get_next_chip(a->sim,NULL);c;c=sim_get_next_chip(a->sim,c))
      for(int r=0;r<sim_get_reg_count(a->sim,c);r++)
        expected+=sim_get_register_info(a->sim,c,r)->array_element_count;
    for(size_t i=0;i<rows.count;i++) {
      np_register_row *row=&rows.rows[i];
      if(strstr(row->label,": "))actual++;
      uint64_t before,after;
      if(row->kind==NP_RR_DISPLAY) {assert(!np_rr_write(a,row,"0"));continue;}
      assert(np_rr_read(a,row,&before));
      assert(!np_rr_write(a,row,"10000000000000000"));
      assert(!np_rr_write(a,row,"-1"));assert(!np_rr_write(a,row," 1"));
      assert(!np_rr_write(a,row,"0x"));assert(!np_rr_write(a,row,"1g"));
      assert(np_rr_read(a,row,&after));assert(before==after);
    }
    assert(expected==actual);assert(topology==np_rr_topology(a));
    if(calcdef_get_arch(sim_get_calcdef(a->sim))==ARCH_NUT) {
      const char *labels[]={"T","Z","Y","X"};
      for(int i=0;i<4;i++)assert(!strcmp(rows.rows[i].label,labels[i]));
      if(strncmp(a->kml->model,"16c",3)) {assert(!strcmp(rows.rows[4].label,"Last X"));assert(rows.rows[4].gap);}
      assert(np_rr_write(a,&rows.rows[0],"123456789abcd"));
      uint64_t value;assert(np_rr_read(a,&rows.rows[0],&value));assert(value==UINT64_C(0x123456789abcd));
      for(size_t i=0;i<rows.count;i++) {
        np_register_row *row=&rows.rows[i];
        if(row->kind!=NP_RR_REGISTER)continue;
        chip_t *c=np_rr_chip(a,row->chip);
        const reg_info_t *info=sim_get_register_info(a->sim,c,row->reg);
        if(sim_get_chip_info(a->sim,c)->type==CHIP_NUT_CPU && !strcmp(info->name,"p")) {
          assert(!np_rr_write(a,row,"e"));assert(np_rr_write(a,row,"d"));
        }
      }
    }
    assert(topology==np_rr_topology(a));
    const char *module=getenv("NP_REGISTER_TEST_MODULE");
    if(module && !strcmp(a->kml->model,"41cv")) {
      size_t before=rows.count;
      assert(np_module_load(a,module));assert(topology!=np_rr_topology(a));
      topology=np_rr_topology(a);assert(np_rr_build(a,&rows));assert(rows.count>before);
      for(size_t i=0;i<rows.count;i++) {uint64_t value;assert(np_rr_read(a,&rows.rows[i],&value));}
      assert(np_module_remove(a,1));assert(topology!=np_rr_topology(a));
      assert(np_rr_build(a,&rows));assert(rows.count==before);
    }
    printf("PASS %s: %zu structured rows, %zu metadata elements\n",a->kml->model,rows.count,expected);
    free(rows.rows);np_close(a);
  }
  return 0;
}
