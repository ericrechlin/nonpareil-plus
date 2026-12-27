/* SPDX-License-Identifier: GPL-2.0-or-later
 * Structured register addresses, independent of Win32 and report formatting.
 * Logical mappings mirror the firmware-verified mappings in debug.c. */
#ifndef NP_REGISTER_ROWS_H
#define NP_REGISTER_ROWS_H
#include "app.h"
#include "debug.h"
#include "arch.h"
#include "platform.h"
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <ctype.h>

typedef struct {
  char label[160];
  int chip, reg, index, bits;
  enum { NP_RR_REGISTER, NP_RR_RAM, NP_RR_DISPLAY } kind;
  bool gap, decode, alpha;
} np_register_row;
typedef struct { np_register_row *rows; size_t count; } np_register_rows;
static chip_t *np_rr_chip(np_app *a,int index) {
  if(!a || !a->sim)return NULL;
  chip_t *c=NULL;
  for(int i=0;i<=index;i++) { c=sim_get_next_chip(a->sim,c);if(!c)return NULL; }
  return c;
}
/* A row is an address, never a cached chip pointer. Detect topology changes
 * even when a frontend adds/removes hardware without replacing np_app. */
static uint64_t np_rr_hash(uint64_t h,uint64_t value) {
  for(int i=0;i<8;i++){h^=(unsigned char)value;h*=UINT64_C(1099511628211);value>>=8;}
  return h;
}
static uint64_t np_rr_topology(np_app *a) {
  if(!a || !a->sim)return 0;
  uint64_t h=np_rr_hash(UINT64_C(14695981039346656037),(uintptr_t)a->sim);
  for(const unsigned char *p=(const unsigned char*)np_active_model(a);*p;p++)h=np_rr_hash(h,*p);
  for(chip_t *c=sim_get_next_chip(a->sim,NULL);c;c=sim_get_next_chip(a->sim,c)) {
    h=np_rr_hash(h,(uintptr_t)c);h=np_rr_hash(h,sim_get_chip_info(a->sim,c)->type);
    int count=sim_get_reg_count(a->sim,c);h=np_rr_hash(h,(unsigned)count);
    for(int r=0;r<count;r++) {
      const reg_info_t *info=sim_get_register_info(a->sim,c,r);
      h=np_rr_hash(h,(unsigned)info->element_bits);h=np_rr_hash(h,(unsigned)info->array_element_count);
      for(const unsigned char *p=(const unsigned char*)info->name;*p;p++)h=np_rr_hash(h,*p);
    }
  }
  return h;
}
#define NP_RR_MAX_ROWS 65536u
static bool np_rr_add(np_register_rows *rs,np_register_row row) {
  if(rs->count>=NP_RR_MAX_ROWS)return false;
  void *p=realloc(rs->rows,(rs->count+1)*sizeof(row));
  if(!p)return false;
  rs->rows=p;rs->rows[rs->count++]=row;return true;
}
static bool np_rr_logical(np_app *a,np_register_rows *rs,const char *label,
                          int ram,const char *reg,bool gap,bool decode,bool alpha) {
  np_register_row row={0};row.bits=56;row.gap=gap;row.decode=decode;row.alpha=alpha;
  snprintf(row.label,sizeof row.label,"%s",label);
  if(ram>=0) { row.kind=NP_RR_RAM;row.index=ram; }
  else if(reg) {
    chip_t *cpu=NULL;row.kind=NP_RR_REGISTER;
    for(int ci=0;(cpu=np_rr_chip(a,ci));ci++) {
      chip_type_t type=sim_get_chip_info(a->sim,cpu)->type;
      if(type==CHIP_CLASSIC_CTC || type==CHIP_CLASSIC_ARC || type==CHIP_WOODSTOCK_ACT ||
         type==CHIP_SPICE_ACT || type==CHIP_NUT_CPU || type==CHIP_CRICKET_ACT) {row.chip=ci;break;}
    }
    if(!cpu)return true;
    row.reg=sim_find_register(a->sim,cpu,(char*)reg);
    if(row.reg<0)return true;
    const reg_info_t *info=sim_get_register_info(a->sim,cpu,row.reg);
    row.bits=info->element_bits;
  } else {row.kind=NP_RR_DISPLAY;row.bits=0;}
  return np_rr_add(rs,row);
}
static bool np_rr_build(np_app *a,np_register_rows *rs) {
  free(rs->rows);rs->rows=NULL;rs->count=0;
  if(!a || !a->sim)return true;
  arch_t arch=calcdef_get_arch(sim_get_calcdef(a->sim));
  int platform=calcdef_get_platform(sim_get_calcdef(a->sim));
  const char *model=a->kml->model;
#define LOG(label,ram,reg,gap,decode,alpha) \
  do { if(!np_rr_logical(a,rs,label,ram,reg,gap,decode,alpha))goto fail; }while(0)
  if(arch==ARCH_NUT) {
    int addresses[5]={2,1,0,4,3};
    bool coconut=platform==PLATFORM_COCONUT;
    bool integer=!strncmp(model,"16c",3);
    if(coconut) {for(int i=0;i<5;i++)addresses[i]=i;}
    else if(!strcmp(model,"10c")) {
      int ten[]={0xfe,0xfd,0xfc,1,0xff};memcpy(addresses,ten,sizeof ten);
    }
    const char *names[]={"T","Z","Y","X","Last X"};
    for(int i=0;i<(integer?4:5);i++) {
      /* Voyager X uses a display-format encoding, not a normal BCD word. */
      LOG(names[i],addresses[i],NULL,i==4,!integer && (i!=3 || coconut),coconut && i>=3);
    }
  } else if(arch==ARCH_CLASSIC || (arch==ARCH_WOODSTOCK && platform!=PLATFORM_KISS)) {
    bool classic=arch==ARCH_CLASSIC;
    LOG("T",-1,classic?"f":"t",false,true,false);
    LOG("Z",-1,classic?"e":"z",false,true,false);
    LOG("Y",-1,classic?"d":"y",false,true,false);
    LOG("X (display, rounded; read-only)",-1,NULL,false,false,false);
    if(!strcmp(model,"65"))LOG("Last X",0,NULL,true,true,false);
    else if(!strcmp(model,"25") || !strcmp(model,"25c"))LOG("Last X",8,NULL,true,true,false);
    else if(!strcmp(model,"27"))LOG("Last X",15,NULL,true,true,false);
    else if(!strcmp(model,"67") || !strcmp(model,"97"))LOG("Last X",-1,"m2",true,true,false);
  } else LOG("Display (algebraic; no RPN stack)",-1,NULL,false,false,false);
#undef LOG
  /* Refuse a configuration that cannot fit before building any of it: the Panamatik LP board
   * has half a million register elements (its flash and RAM), and a refused build that first
   * grew the table one row at a time kept an Android phone's main thread busy for minutes. */
  size_t elements=rs->count;
  for(chip_t *c=sim_get_next_chip(a->sim,NULL);c;c=sim_get_next_chip(a->sim,c))
    for(int r=0;r<sim_get_reg_count(a->sim,c);r++) {
      const reg_info_t *info=sim_get_register_info(a->sim,c,r);
      elements+=info->array_element_count>0?(size_t)info->array_element_count:0;
      if(elements>NP_RR_MAX_ROWS)goto fail;
    }
  int ci=0;
  for(chip_t *c=sim_get_next_chip(a->sim,NULL);c;c=sim_get_next_chip(a->sim,c),ci++) {
    const chip_info_t *chip=sim_get_chip_info(a->sim,c);
    /* Put return-stack registers first without omitting them or any array element. */
    for(int pass=0;pass<2;pass++)for(int r=0;r<sim_get_reg_count(a->sim,c);r++) {
      const reg_info_t *info=sim_get_register_info(a->sim,c,r);
      bool stack=!strcmp(info->name,"stack") || !strcmp(info->name,"ret_pc");
      if(stack!=(pass==0))continue;
      for(int i=0;i<info->array_element_count;i++) {
        np_register_row row={0};row.kind=NP_RR_REGISTER;
        row.chip=ci;row.reg=r;row.index=i;row.bits=info->element_bits;
        row.gap=i==0 && (stack || (pass==1 && r==0));
        snprintf(row.label,sizeof row.label,"%s: %s[%d]%s",chip->name,info->name,i,stack?" (return)":"");
        if(!np_rr_add(rs,row))goto fail;
      }
    }
  }
  return true;
fail: free(rs->rows);rs->rows=NULL;rs->count=0;return false;
}
static bool np_rr_read(np_app *a,const np_register_row *r,uint64_t *value) {
  if(!a || !a->sim)return false;
  if(r->kind==NP_RR_RAM)return sim_read_ram(a->sim,r->index,value);
  chip_t *c=np_rr_chip(a,r->chip);
  return r->kind==NP_RR_REGISTER && c && sim_read_register(a->sim,c,r->reg,r->index,value);
}
static bool np_rr_write(np_app *a,const np_register_row *r,const char *text) {
  if(!a || !a->sim || !text || !*text || r->kind==NP_RR_DISPLAY)return false;
  /* No signs/whitespace/trailing text; reject overflow even for 64-bit registers. */
  const char *digits=text;
  if(digits[0]=='0' && (digits[1]=='x' || digits[1]=='X'))digits+=2;
  if(!*digits)return false;
  for(const char *p=digits;*p;p++)if(!isxdigit((unsigned char)*p))return false;
  errno=0;char *end;uint64_t value=strtoull(text,&end,16);
  if(errno==ERANGE || *end || r->bits<=0 || r->bits>64 ||
      (r->bits<64 && (value>>r->bits)))return false;
  bool ok=false;
  if(r->kind==NP_RR_RAM)ok=sim_write_ram(a->sim,r->index,&value);
  else {
    chip_t *c=np_rr_chip(a,r->chip);
    const reg_info_t *info=c?sim_get_register_info(a->sim,c,r->reg):NULL;
    if(info && np_register_value_valid(a->sim,c,info->name,value))
      ok=sim_write_register(a->sim,c,r->reg,r->index,&value);
  }
  if(ok)a->dirty=true;
  return ok;
}
#endif
