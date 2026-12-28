/* SPDX-License-Identifier: GPL-2.0-or-later
 * Host execution of production settings/discovery/hit-test policy; not GUI evidence.
 */
#include "app.h"
#include "skin_switch.h"
#include "win32_settings.h"
#include "win32_calculators.h"
#include <assert.h>
#include <unistd.h>
static uint64_t registers(np_app *a) {
  uint64_t hash=0xcbf29ce484222325ULL;
  for(chip_t *c=sim_get_next_chip(a->sim,NULL);c;c=sim_get_next_chip(a->sim,c))
    for(int r=0;r<sim_get_reg_count(a->sim,c);r++) {
      const reg_info_t *info=sim_get_register_info(a->sim,c,r);
      for(int i=0;i<info->array_element_count;i++){uint64_t value=0;assert(sim_read_register(a->sim,c,r,i,&value));hash=(hash^value)*0x100000001b3ULL;}
    }
  return hash;
}
static void press(np_app *a,int code) {np_key(a,code,true);sim_advance(a->sim,1000);np_key(a,code,false);sim_advance(a->sim,20000);}
int main(int argc,char **argv) {
  assert(argc==2);char dir[]="/tmp/np-settings-policy-XXXXXX";assert(mkdtemp(dir));
  char path[4096];snprintf(path,sizeof path,"%s/settings.bin",dir);
  np_window_settings s=np_ws_defaults(),read=s;assert(np_ws_valid(&s));assert(s.flags==(NP_WS_EXIT_SAVE|NP_WS_TITLE|NP_WS_MENU)&&s.dialect==0);
  assert(np_ws_read(path,&read)==0);assert(np_ws_write(path,&s));assert(np_ws_read(path,&read)==1&&!memcmp(&s,&read,sizeof s));
  /* Settings of 1.0 where only Always On Top was chosen: its file has every switch, and Auto Save On Exit, off then, stays off. */
  const np_window_settings released={0x4e505753u,2,NP_WS_TOP|NP_WS_TITLE|NP_WS_MENU,0,
                                     0x4e505753u^(2u*16777619u)^((NP_WS_TOP|NP_WS_TITLE|NP_WS_MENU)*65537u),0};
  FILE *old=fopen(path,"wb");assert(old&&fwrite(&released,1,sizeof released,old)==sizeof released&&!fclose(old));
  read=np_ws_defaults();assert(np_ws_read(path,&read)==1&&!memcmp(&released,&read,sizeof read)&&!(read.flags&NP_WS_EXIT_SAVE));
  /* A file of 1.0 has Reopen Last Calculator On Start off, and so has a start without a file. */
  assert(!(np_ws_defaults().flags&NP_WS_REOPEN)&&!(read.flags&NP_WS_REOPEN));
  /* 1.0 refuses a file with a flag it does not know: that is this one only, and only while it is on. */
  const uint32_t known_to_1_0=(131071u&~(128u|8192u))|524288u;
  assert(NP_WS_FLAGS==(known_to_1_0|NP_WS_REOPEN)&&!(np_ws_defaults().flags&~known_to_1_0));
  /* Every flag except the mutually exclusive Choose Calculator pair. */
  const uint32_t all=NP_WS_FLAGS&~NP_WS_KNOWN_FRESH;
  s.flags=NP_WS_KNOWN_RESUME|NP_WS_KNOWN_FRESH;s.checksum=np_ws_checksum(&s);assert(!np_ws_valid(&s)&&!np_ws_write(path,&s));
  s.flags=all;s.dialect=3;assert(np_ws_write(path,&s));assert(np_ws_read(path,&read)==1&&read.flags==all&&read.dialect==3);
  np_window_settings previous=read;
  s.dialect=4;assert(!np_ws_write(path,&s));assert(np_ws_read(path,&read)==1&&!memcmp(&previous,&read,sizeof read));
  FILE *f=fopen(path,"ab");assert(f);fputc('x',f);fclose(f);assert(np_ws_read(path,&read)==-1&&!memcmp(&previous,&read,sizeof read));
  assert(np_ws_write(path,&previous));assert(chmod(dir,0500)==0);s=previous;s.flags=0;
  assert(!np_ws_write(path,&s));assert(np_ws_read(path,&read)==1&&!memcmp(&previous,&read,sizeof read));assert(!chmod(dir,0700));
  puts("PASS settings defaults, flags/dialect persistence, malformed/trailing rejection, atomic failed-write preservation");
  static np_known_calculators catalog;np_known_scan(argv[1],&catalog);assert(catalog.count>0&&!catalog.overflow);
  bool found=false;
  for(unsigned i=0;i<catalog.count;i++) {assert(np_known_id(catalog.item[i].id)&&catalog.item[i].title[0]);assert(!strstr(catalog.item[i].id,"-portrait")&&!strstr(catalog.item[i].id,"-landscape"));
    if(!strcmp(catalog.item[i].id,"35"))found=true;
  }
  assert(found);printf("PASS %u canonical calculators with friendly titles; no orientation duplicates\n",catalog.count);
  char fake[128],broken[4096];snprintf(fake,sizeof fake,"%s/99",dir);assert(!mkdir(fake,0700));snprintf(broken,sizeof broken,"%s/99.kml",fake);f=fopen(broken,"wb");assert(f);fputs("global model \"99\" end\n",f);fclose(f);
  snprintf(broken,sizeof broken,"%s/99.ncd",fake);f=fopen(broken,"wb");assert(f);fclose(f);np_known_scan(dir,&catalog);assert(catalog.count==0);unlink(broken);snprintf(broken,sizeof broken,"%s/99.kml",fake);unlink(broken);rmdir(fake);
  assert(!np_known_id("../35")&&!np_known_id("35/35")&&!np_known_id(""));
  const char *models[]={"35","67","97"};
  for(unsigned m=0;m<3;m++) {
    char skin[4096],paired[4096],error[512];snprintf(skin,sizeof skin,"%s/%s/%s.kml",argv[1],models[m],models[m]);np_app *a=np_open(skin);assert(a);
    sim_advance(a->sim,100000);press(a,'2');press(a,13);press(a,'3');press(a,'+');sim_stop(a->sim);assert(strchr(np_display_text(a),'5'));
    uint64_t before=registers(a),cycles=sim_get_cycle_count(a->sim);sim_t *sim=a->sim;char display[128];snprintf(display,sizeof display,"%s",np_display_text(a));
    for(unsigned n=0;n<2;n++) {
      kml_orientation_t orientation=a->kml->orientation?a->kml->orientation:(a->width>=a->height?KML_ORIENTATION_HORIZONTAL:KML_ORIENTATION_VERTICAL);
      assert(np_known_pair(argv[1],models[m],orientation,paired,sizeof paired));assert(np_select_skin(a,paired,error,sizeof error));
      assert(a->sim==sim&&!sim_running(sim)&&registers(a)==before&&sim_get_cycle_count(sim)==cycles&&!strcmp(display,np_display_text(a)));
      assert(np_render(a));
      for(unsigned i=0;i<KML_MAX_BUTTON;i++){kml_button_t *b=a->kml->button[i];if(b&&!b->virtual&&b->size.width>0&&b->size.height>0){int x=b->offset.x+b->size.width/2,y=b->offset.y+b->size.height/2;assert(np_skin_control(a->kml,x,y));assert(!np_skin_drag(a->kml,x,y));}}
    }
    assert(!np_known_pair("/nonexistent",models[m],KML_ORIENTATION_VERTICAL,paired,sizeof paired));assert(registers(a)==before);
    np_close(a);printf("PASS HP%s paired rotations: live simulator/raw registers/cycles/pause/display5 preserved; keys never draggable\n",models[m]);
  }
  kml_t k={0};k.display_offset.x=10;k.display_offset.y=20;k.display_size.width=100;k.display_size.height=30;
  assert(np_skin_drag(&k,10,20)&&!np_skin_drag(&k,110,20)&&!np_skin_drag(&k,9,20));
  kml_button_t button={0};button.offset.x=20;button.offset.y=20;button.size.width=10;button.size.height=10;k.button[0]=&button;
  assert(!np_skin_drag(&k,20,20));button.virtual=1;assert(np_skin_drag(&k,20,20));
  kml_switch_t sw={0};sw.offset.x=40;sw.offset.y=20;sw.size.width=10;sw.size.height=10;k.kswitch[0]=&sw;assert(!np_skin_drag(&k,40,20));
  unlink(path);rmdir(dir);puts("ALL HOST SETTINGS POLICY CHECKS PASS (Windows GUI not exercised)");return 0;
}
