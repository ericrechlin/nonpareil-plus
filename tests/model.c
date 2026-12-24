/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "platform.h"
#include "state_io.h"
#include <stdlib.h>
#include <assert.h>
#include <string.h>
static void press(np_app *a, int key) {
  np_key(a, key, true);
  sim_advance(a->sim, 1000);
  np_key(a, key, false);
  sim_advance(a->sim, 20000);
  if (getenv("NP_TRACE_KEYS")) {
    fprintf(stderr,"KEY %d:",key);
    for (int i=0;i<15;i++) fprintf(stderr," %llx",(unsigned long long)a->display[i]);
    fputc('\n',stderr);
    if (calcdef_get_platform(sim_get_calcdef(a->sim))==PLATFORM_COCONUT) {
      for(int r=0;r<5;r++){uint64_t v=0;sim_read_ram(a->sim,r,&v);fprintf(stderr,"RAM%d=%014llx ",r,(unsigned long long)v);}fputc('\n',stderr);
    }
  }
}
int main(int argc, char **argv) {
  if (argc < 2)
    return 2;
  np_app *a = np_open(argv[1]);
  if (!a) {
    fprintf(stderr, "Cannot open %s\n", argv[1]);
    return 1;
  }
  unsigned caps=np_capabilities(a);
  const char *id=a->kml->model;
  bool card=!strcmp(id,"65") || !strcmp(id,"67") || !strcmp(id,"97");
  bool printer=!strcmp(id,"10") || !strcmp(id,"19c") || !strcmp(id,"91") ||
               !strcmp(id,"92") || !strcmp(id,"95c") || !strcmp(id,"97");
  assert(((caps & NP_CAP_CARD)!=0)==card);
  assert(((caps & NP_CAP_PRINTER)!=0)==printer);
  /* The HP printer font style applies to exactly the
     models with a built-in printing character generator (the same six); the
     HP-41's thermal 82143A (a module, so off here) never has it. */
  assert(((caps & NP_CAP_PAPER_TEXT)!=0)==printer);
  assert(((caps & NP_CAP_HP41)!=0)==(!strncmp(id,"41",2)));
  /* The HP-75C has HP-IL built in; it is the only model here with it. */
  bool hp75=!strcmp(id,"75c");
  assert(((caps & NP_CAP_HP75)!=0)==hp75);
  assert(((caps & NP_CAP_HPIL)!=0)==hp75);
  assert(!(caps & (NP_CAP_INFRARED|NP_CAP_PRINTER82143)));
  /* Its RAM is bytes, not registers, so it has no Memory window either. */
  assert(((caps & NP_CAP_MEMORY)!=0)==(!hp75 && strcmp(id,"01")!=0 && strcmp(id,"21")!=0));
  if (hp75) {
    /* A 32-character line, not digits: tests/hp75_app.c types BASIC and
       checks its results. Here: it boots to a prompt, and a saved state
       brings the same line back. */
    sim_advance(a->sim, 300000);
    char before[40];
    const char *text=np_display_text(a);
    snprintf(before,sizeof before,"%s",text?text:"");
    printf("MODEL %s LCD [%s]\n",id,before);
    bool ok=before[0]!=0;
    if(!ok)fprintf(stderr,"The HP-75C's LCD is blank after booting\n");
    if(ok&&!np_state_save(a,"model-test.nst")){fprintf(stderr,"Checked save failed\n");ok=false;}
    if(ok){press(a,'9');sim_advance(a->sim,100000);}
    if(ok&&!np_state_restore(a,"model-test.nst")){fprintf(stderr,"Checked restore failed\n");ok=false;}
    remove("model-test.nst");
    text=np_display_text(a);
    if(ok&&strcmp(before,text?text:"")){fprintf(stderr,"State LCD differs: [%s]\n",text?text:"");ok=false;}
    np_close(a);
    return ok?0:1;
  }
  const char *required_chip = !strcmp(a->kml->model, "67") ? "CRC" :
                              !strcmp(a->kml->model, "19c") ? "PICK" : NULL;
  if (required_chip && !sim_find_chip(a->sim, required_chip, 0)) {
    fprintf(stderr, "Missing peripheral controller %s\n", required_chip);
    np_close(a);
    return 1;
  }
  sim_advance(a->sim, 100000);
  int platform = calcdef_get_platform(sim_get_calcdef(a->sim));
  bool lit = false;
  for (int i = 0; i < 15; i++)
    if (a->display[i])
      lit = true;
  if (platform == PLATFORM_VOYAGER || (platform == PLATFORM_COCONUT && !lit)) {
    int on = platform == PLATFORM_VOYAGER ? 41 : 1;
    sim_key(a->sim, on, true);
    sim_advance(a->sim, 20000);
    sim_key(a->sim, on, false);
    sim_advance(a->sim, 100000);
    press(a, 8);
  }
  if (platform == PLATFORM_COCONUT)
    press(a, 8);
  press(a, '0');
  press(a, '2');
  press(a, (platform == PLATFORM_KISS || platform == PLATFORM_CRICKET) ? '+' : 13);
  press(a, '3');
  press(a, platform == PLATFORM_CRICKET ? '=' : '+');
  printf("MODEL %s DISPLAY", a->kml->model);
  bool found = false;
  for (int i = 0; i < a->kml->display_digits; i++) {
    printf(" %llx", (unsigned long long)a->display[i]);
    if (platform == PLATFORM_COCONUT ? (a->display[i] & 0x3fff) == 0x88d
                                     : (a->display[i] & 0x7f) == 0x6d)
      found = true;
  }
  puts("");
  if (!found) {
    fprintf(stderr, "Arithmetic did not produce digit 5\n");
    np_close(a);
    return 1;
  }
  const char *copied = np_display_text(a);
  if (!copied || !strchr(copied, '5') || strchr(copied, '?') ||
      ((platform == PLATFORM_COCONUT ||
        (platform == PLATFORM_VOYAGER && strncmp(a->kml->model, "16c", 3))) &&
       !strstr(copied, "5.00"))) {
    fprintf(stderr, "Display text mismatch: %s\n", copied ? copied : "NULL");
    np_close(a);
    return 1;
  }
  segment_bitmap_t before[15];
  memcpy(before, a->display, sizeof before);
  if(!np_state_save(a,"model-test.nst")){fprintf(stderr,"Checked save failed\n");np_close(a);return 1;}
  press(a, '9');
  if(!np_state_restore(a,"model-test.nst")){fprintf(stderr,"Checked restore failed\n");np_close(a);return 1;}
  sim_advance(a->sim, 100000);
  remove("model-test.nst");
  bool same = !memcmp(before, a->display, sizeof before);
  if (!same) {
    fprintf(stderr, "State display differs:");
    for(int i=0;i<15;i++)fprintf(stderr," %llx",(unsigned long long)a->display[i]);
    fputc('\n',stderr);
  }
  np_render(a);
  if (argc > 2) {
    FILE *f = fopen(argv[2], "wb");
    if (!f)
      return 1;
    fprintf(f, "P6\n%d %d\n255\n", a->width, a->height);
    for (int i = 0; i < a->width * a->height; i++) {
      unsigned char p[3] = {a->pixels[i] >> 16, a->pixels[i] >> 8,
                            a->pixels[i]};
      fwrite(p, 1, 3, f);
    }
    fclose(f);
  }
  np_close(a);
  return same ? 0 : 1;
}
