/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Load 1, PSE, 2 in each distributed firmware. Compare the visible pause at
   Maximum with the same ROM at its specified word rate.
    Pacing is permanent, and on the HP-41 also covers the catalogs and BEEP. */
#include "app.h"
#include "arch.h"
#include "firmware.h"
#include "hp41_program.h"
#include "keymap.h"
#include "program_loader.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static const char *root, *firmware;
static np_app *a;

#define CHECK(test) do { if (!(test)) { \
  fprintf(stderr,"%s line %d: %s (display [%s])\n",firmware,__LINE__,#test,a ? np_display_text(a) : ""); \
  exit(1); } } while (0)

static void open_model(const char *model) {
  char path[4096];
  snprintf(path,sizeof path,"%s/%s-adaptive/%s.kml",root,model,model);
  a=np_open(path);
  CHECK(a);
  if (strcmp(model,firmware)) CHECK(np_firmware_select(a,firmware));
  sim_advance(a->sim,300000);
}

static void press(int code) {
  sim_key(a->sim,code,true);
  sim_advance(a->sim,600);
  sim_key(a->sim,code,false);
  sim_advance(a->sim,3000);
}

static int legend(const char *model,const char *name) {
  const np_keymap_layout *layout=np_keymap_find(model);
  for (unsigned i=0;i<layout->count;i++)
    if (!strcmp(layout->keys[i].legend,name)) return layout->keys[i].code;
  return NP_NO_KEY;
}

static int prepare_program(const char *model,const char *codes) {
  if (!strncmp(model,"41",2)) {
    /* LBL "P", 1, PSE, 2, END. Execute P by name. */
    const unsigned char raw[]={0xc0,0,0xf2,0,'P',0x11,0x89,0x12,0xc0,0,0x0d};
    press(44);
    CHECK(np_hp41_import_raw_bytes(a,raw,sizeof raw));
    press(32); press(4);
    np_key(a,'p',true); sim_advance(a->sim,600);
    np_key(a,'p',false); sim_advance(a->sim,3000);
    return 4; /* closing ALPHA starts XEQ */
  }
  static np_program program;
  static np_prog_report report;
  char listing[256],error[256];
  snprintf(listing,sizeof listing,"model: %s\n01  1  1\n02  PSE  %s\n03  2  2\n",model,codes);
  CHECK(np_program_parse(listing,&program,error,sizeof error));
  CHECK(np_program_load(a,&program,NULL,&report)==NP_PROG_OK && report.steps_verified==3);
  if (!strcmp(model,"95c")) return 31; /* execute program A from its label */
  if (!strcmp(model,"11c") || !strcmp(model,"15c") || !strcmp(model,"16c")) {
    /* PRGM, GTO prefix 000, RUN. The loader leaves the final line selected. */
    press(43); press(31); press(22);
    press(!strcmp(model,"11c") ? legend(model,".") : !strcmp(model,"15c") ? 16 : 48);
    for (int i=0;i<3;i++) press(legend(model,"0"));
    press(43); press(31);
  }
  return legend(model,"R/S");
}

static bool shows_two(void) {
  const char *text=np_display_text(a);
  while (*text==' ') text++;
  if (*text++ != '2') return false;
  if (*text=='.') { text++; while (*text=='0') text++; }
  while (*text==' ') text++;
  if (*text=='h') text++;
  while (*text==' ') text++;
  return !*text;
}

static double duration(const char *model,const char *codes,double speed) {
  open_model(model);
  CHECK(sim_has_pse(a->sim));
  int run=prepare_program(model,codes);
  CHECK(run!=NP_NO_KEY);
  sim_key(a->sim,run,true);sim_advance(a->sim,155);sim_key(a->sim,run,false);
  CHECK(np_set_speed(a,speed));
  int visible=0,first=-1,last=-1;
  for (int frame=0;frame<1500;frame++) {
    np_tick(a,.004);
    const char *lcd=np_display_text(a);
    if (sim_in_pse(a->sim)) {
      if (first<0) first=frame;
      last=frame;
      if (strchr(lcd,'1')) visible++;
    }
    if (shows_two() && last>=0 && frame>last && !sim_in_pse(a->sim)) break;
  }
  CHECK(shows_two() && a->speed_ratio==speed);
  CHECK(first>=0 && visible>80);
  np_close(a); a=NULL;
  return first>=0 ? (last-first+1)*.004 : 0;
}

static void held_key(void) {
  firmware="41cx";
  open_model(firmware);
  press(44);
  CHECK(np_set_speed(a,0));
  press(74); press(82); /* 30 degrees */
  np_key(a,'h',true); /* HP-41 H is SIN */
  uint64_t start=sim_get_cycle_count(a->sim);
  bool nulled=false;
  for (int frame=0;frame<25;frame++) {
    np_tick(a,.016);
    nulled |= strstr(np_display_text(a),"NULL")!=NULL;
  }
  uint64_t held=sim_get_cycle_count(a->sim)-start;
  np_key(a,'h',false); np_tick(a,.016);
  printf("HP-41CX 400 ms held at Maximum: %llu word times, NULL %d, released [%s]\n",
         (unsigned long long)held,nulled,np_display_text(a));
  CHECK(held>=2679 && held<=2681 && strstr(np_display_text(a),"0.5000") && !nulled);
  np_close(a);a=NULL;
}

static double word_rate(void) {
  return calcdef_get_clock_frequency(sim_get_calcdef(a->sim)) /
         get_arch_info(calcdef_get_arch(sim_get_calcdef(a->sim)))->word_length;
}

/* CAT 3 lists the mainframe functions one at a time. Count the entries
   shown in two seconds of host time at the given speed. */
static int catalog_entries(const char *model,double speed,uint64_t *cycles) {
  firmware=model;
  open_model(model);
  CHECK(sim_has_realtime(a->sim));
  press(31); press(41); /* CAT */
  CHECK(np_set_speed(a,speed));
  sim_key(a->sim,74,true);sim_advance(a->sim,600);sim_key(a->sim,74,false); /* 3 */
  /* Each entry starts from a blank display, then scrolls in. */
  bool blank=false;
  int entries=0;
  uint64_t start=sim_get_cycle_count(a->sim);
  for (int frame=0;frame<125;frame++) {
    np_tick(a,.016);
    const char *lcd=np_display_text(a);
    bool now=strspn(lcd," ")==strlen(lcd);
    entries+=blank && !now;
    blank=now;
  }
  *cycles=sim_get_cycle_count(a->sim)-start;
  np_close(a);a=NULL;
  return entries;
}

/* XEQ "BEEP": four tones. Time how long the beeper sounds. */
static double beep(const char *model,double speed) {
  firmware=model;
  open_model(model);
  press(32); press(4); /* XEQ, ALPHA */
  for (const char *p="beep";*p;p++) { np_key(a,*p,true); sim_advance(a->sim,600); np_key(a,*p,false); sim_advance(a->sim,3000); }
  CHECK(np_set_speed(a,speed));
  sim_key(a->sim,4,true);sim_advance(a->sim,155);sim_key(a->sim,4,false); /* closing ALPHA executes */
  int first=-1,last=-1;
  for (int frame=0;frame<500;frame++) {
    np_tick(a,.008);
    if (sim_in_realtime(a->sim)) { if (first<0) first=frame; last=frame; }
    else if (last>=0) break;
  }
  CHECK(first>=0);
  np_close(a);a=NULL;
  return (last-first+1)*.008;
}

static void hp41_activity(void) {
  for (const char *const *m=(const char *const[]){"41c","41cv","41cx",NULL};*m;m++) {
    uint64_t real_cycles,fast_cycles;
    int real=catalog_entries(*m,1,&real_cycles);
    int fast=catalog_entries(*m,0,&fast_cycles);
    open_model(*m);double rate=word_rate();np_close(a);a=NULL;
    printf("%-5s CAT 3 in 2 s: 1x %d entries (%llu word times), Maximum %d entries (%llu word times)\n",
           *m,real,(unsigned long long)real_cycles,fast,(unsigned long long)fast_cycles);
    CHECK(real>=4 && abs(real-fast)<=1 && fabs((double)fast_cycles-2*rate)<.06*2*rate);
    double at1=beep(*m,1),at8=beep(*m,8),atmax=beep(*m,0);
    printf("%-5s BEEP sounds 1x %.3f s, 8x %.3f s, Maximum %.3f s\n",*m,at1,at8,atmax);
    CHECK(at1>1 && fabs(at1-at8)<.05 && fabs(at1-atmax)<.05);
  }
}

int main(int argc,char **argv) {
  if (argc!=2) return 2;
  root=argv[1];
  held_key();
  hp41_activity();
  static const struct {const char *model,*firmware,*codes;} cases[]={
    {"25",NULL,"14 74"},{"25c",NULL,"14 74"},{"19c",NULL,"16 64"},{"29c",NULL,"14 74"},
    {"33e",NULL,"14 74"},{"33c",NULL,"14 74"},{"34c",NULL,"25 74"},
    {"38e",NULL,"25 4"},{"38c",NULL,"25 4"},{"67",NULL,"35 72"},{"97",NULL,"16 51"},
    {"95c",NULL,"61 64"},{"10c",NULL,"42 31"},{"11c",NULL,"42 31"},{"12c",NULL,"43 31"},
    {"12c","12c-improved","43 31"},{"15c",NULL,"42 31"},{"15c","15c-ce","42 31"},
    {"15c","15c-192","42 31"},{"16c",NULL,"43 34"},{"16c","16c-plus","43 34"},
    {"16c","16c-extended","43 34"},{"41c",NULL,NULL},{"41cv",NULL,NULL},{"41cx",NULL,NULL}
  };
  for (unsigned i=0;i<sizeof cases/sizeof *cases;i++) {
    const char *model=cases[i].model,*codes=cases[i].codes;
    firmware=cases[i].firmware?cases[i].firmware:model;
    double real=duration(model,codes,1);
    double paced=duration(model,codes,0);
    printf("%-13s 1x %.3f s, paced Maximum %.3f s\n",firmware,real,paced);
    CHECK(real>.55 && real<1.5 && fabs(real-paced)<.035);
  }
  firmware="15c";
  double slow=duration("15c","42 31",.25);
  CHECK(slow>1 && slow<1.15);
  firmware="35";open_model(firmware);CHECK(!sim_has_pse(a->sim));np_close(a);
  return 0;
}
