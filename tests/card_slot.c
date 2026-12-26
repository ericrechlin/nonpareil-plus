/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "card_library.h"
#include "card_slot.h"
#include "card_vector.h"
#include "crc.h"
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr,"%d: %s\n",__LINE__,#x); return 1; } } while (0)

static bool finish(np_app *a) {
  for (unsigned i=0; a->card_busy && i<1000; i++) sim_advance(a->sim,10000);
  return a->card && !a->card_busy;
}

/* Within a few levels of the writable stock's marks (0xff161616), whole and opaque. */
static bool dark_ink(uint32_t p) {
  return p>>24==255 && (p>>16&255)<=0x30 && (p>>8&255)<=0x30 && (p&255)<=0x30;
}

static bool identical(const char *a,const char *b) {
  FILE *f=fopen(a,"rb"), *g=fopen(b,"rb");
  bool ok=f && g;
  while (ok) {
    int x=fgetc(f), y=fgetc(g);
    ok=x==y;
    if (x==EOF) break;
  }
  if (f) fclose(f);
  if (g) fclose(g);
  return ok;
}

static size_t card_index(const np_card_library *lib, const char *id) {
  size_t i=0;
  while(i<np_card_count(lib) && strcmp(np_card_entry_at(lib,i)->card,id)) i++;
  return i;
}

static bool check_program_scope(np_app *a, const char *root, const char *collection,
                                const char *shown, const char *same, const char *also,
                                const char *different) {
  char path[4096], message[320];
  snprintf(path,sizeof path,"%s/%s/manifest.xml",root,collection);
  np_card_library *lib=np_card_library_open(path);
  bool ok=lib && np_card_show(a,lib,card_index(lib,shown),message,sizeof message);
  if (ok && same)
    ok=np_card_load(a,lib,card_index(lib,same)) && !strcmp(a->shown.id,shown);
  if (ok && also)
    ok=np_card_load(a,lib,card_index(lib,also)) && !strcmp(a->shown.id,shown);
  if (ok)
    ok=np_card_load(a,lib,card_index(lib,different)) && !a->shown.id[0] &&
       !strcmp(a->slot.id,different);
  np_card_library_close(lib);
  return ok;
}

int main(int argc,char **argv) {
  CHECK(argc==5);
  np_app *a=np_open(argv[1]);
  CHECK(a);
  bool hp65=!strcmp(a->kml->model,"65");
  int sw=!strcmp(a->kml->model,"97") ? 2 : 1;
  sim_advance(a->sim,100000);
  CHECK(np_state_save(a,"empty.nst"));
  np_card_library *lib=np_card_library_open(argv[2]);
  CHECK(lib);
  size_t index=card_index(lib,argv[3]);
  CHECK(np_card_load(a,lib,index));
  CHECK(a->slot.clipped==3 && a->slot.side==(hp65?1:2));
  CHECK(!np_card_record(a));
  CHECK(np_state_save(a,"application.nst"));
  np_card_slot original=a->slot;
  /* Show works the same before or after the program loads. */
  size_t other=hp65 ? index : card_index(lib,"SD12A");
  char message[512];
  np_set_saved(a);
  CHECK(!np_changed(a));
  CHECK(np_card_show(a,lib,other,message,sizeof message) && np_changed(a)); /* after the load */
  np_card_slot shown=a->shown;
  CHECK(!strcmp(np_card_slot_field(a,8),np_card_entry_at(lib,other)->card) && shown.clipped==3);
  CHECK(!memcmp(&original,&a->slot,sizeof original));                     /* the reader's card is untouched */
  CHECK(np_state_save(a,"shown.nst"));
  np_set_saved(a);
  CHECK(np_card_show(a,lib,other,message,sizeof message) && !np_changed(a));
  CHECK(!np_changed(a) && np_card_remove(a) && np_changed(a) && !np_card_band(a) && !np_card_slot_field(a,0));
  CHECK(np_card_show(a,lib,other,message,sizeof message) && !a->card);   /* before the load: no read */
  CHECK(np_card_load_report(a,lib,index,message,sizeof message) && strstr(message,"stays shown"));
  CHECK(!memcmp(&shown,&a->shown,sizeof shown) && np_card_band(a)==&a->shown);
  CHECK(!memcmp(&original,&a->slot,sizeof original));
  CHECK(np_state_restore(a,"application.nst") && !*a->shown.id);
  CHECK(np_state_restore(a,"shown.nst") && a->card && !memcmp(&shown,&a->shown,sizeof shown));
  CHECK(np_card_remove(a) && !*a->shown.id);
  if (hp65) {
    CHECK(check_program_scope(a,argv[4],"cards-hp65-aviation","AV1-11A1","AV1-11A2",NULL,"AV1-12A"));
    CHECK(check_program_scope(a,argv[4],"cards-hp65-standard","STD01A",NULL,NULL,"STD01B"));
  } else {
    np_card_library *cross = np_card_library_create("cross.xml", "cross", "HP-65 cards");
    const np_card_entry source = {.kind=NP_CARD_HP65_PROG, .pac="cross", .card="test",
                                  .file="cross.prog", .title="HP-65 test card",
                                  .provenance="Card display fixture"};
    CHECK(cross && np_card_library_add(cross, &source));
    char ticket[NP_CARD_TRANSLATION_TICKET];
    FILE *file = fopen(source.file, "wb");
    CHECK(file && fputs("untranslatable\n", file) >= 0 && !fclose(file));
    CHECK(!np_card_translation_offer(a, cross, 0, false, ticket, message, sizeof message));
    uint64_t word, after;
    CHECK(sim_read_ram(a->sim, 0x10, &word));
    CHECK(np_card_show(a, cross, 0, message, sizeof message) && !a->card);
    CHECK(sim_read_ram(a->sim, 0x10, &after) && word == after);
    CHECK(np_card_band_hp65(a) && np_card_remove(a));
    file = fopen(source.file, "wb");
    CHECK(file && fputs("PROG 2\n01\n24\n", file) >= 0 && !fclose(file));
    CHECK(np_card_translation_offer(a, cross, 0, false, ticket, message, sizeof message));
    CHECK(np_card_translation_load(a, cross, 0, false, ticket, message, sizeof message));
    CHECK(np_card_band_hp65(a) && !a->card && !strcmp(a->shown.id, source.card));
    CHECK(np_state_save(a, "cross.nst") && np_card_remove(a) && np_state_restore(a, "cross.nst"));
    CHECK(np_card_band_hp65(a) && !a->card && !strcmp(a->shown.id, source.card));
    np_card_vector artwork;
    np_card_vector_slot(a, &artwork, false);
    CHECK(artwork.hp65);
    np_card_vector_free(&artwork);
    np_card_library_close(cross);
    remove(source.file);
    remove("cross.nst");
    CHECK(np_card_remove(a));

    const char legacy[] =
      "<card-slot model=\"97\" side=\"2\" clipped=\"3\" labelled=\"1\" shown=\"1\" "
      "pac=\"games67\" id=\"GM17-2\" file=\"GM-17-2.xml\" name=\"GA1-17A-2\" "
      "title=\"My bowling card\" A=\"\" B=\"\" C=\"\" D=\"\" E=\"\"/>";
    xmlDoc *doc=xmlReadMemory(legacy,sizeof legacy-1,"saved-card",NULL,XML_PARSE_NONET);
    CHECK(doc);
    np_card_slot bowling={0};
    CHECK(np_card_shown_restore(xmlDocGetRootElement(doc),"97",&bowling));
    xmlFreeDoc(doc);
    CHECK(!strcmp(bowling.id,"GA17A-2") && !strcmp(bowling.file,"GA-17A-2.xml"));
    CHECK(bowling.labelled && !strcmp(bowling.title,"My bowling card"));
    CHECK(check_program_scope(a,argv[4],"cards-hp67-97-ul-highmath","highmath-04a-1","highmath-04a-2",
                              "highmath-04b-1","highmath-03-1"));
    CHECK(check_program_scope(a,argv[4],"cards-hp67-97-ce1","CE1-02A1","CE1-02A1-2",
                              "CE1-02B2","CE1-05A"));
  }
  np_card_library_close(lib);
  np_close(a);
  a=np_open(argv[1]);
  CHECK(a && np_state_restore(a,"application.nst") && a->card);
  CHECK(!memcmp(&original,&a->slot,sizeof original));
  CHECK(np_card_remove(a));
  CHECK(sim_set_switch(a->sim,sw,hp65 ? 1 : 0));
  sim_advance(a->sim,10000);
  CHECK(np_card_insert(a,NULL,true,false) && finish(a));
  CHECK(!a->slot.clipped && a->slot.side==1);
  np_card_vector blank;
  np_card_vector_slot(a,&blank,false);
  CHECK(blank.tab_intact[0] && blank.tab_intact[1]);    /* a recorded card shows its own tabs: here both intact */
  np_card_vector printed={0};                          /* a prerecorded drawing keeps both corners cut */
  np_card_vector_slot(a,&printed,true);
  CHECK(!printed.tab_intact[0] && !printed.tab_intact[1]);
  uint32_t pixels[248*40];
  CHECK(np_card_vector_inserted(&blank,pixels,248,40,false,(hp65?.147:.142)*248,(hp65?.829:.830)*248));
  CHECK(np_card_vector_ground(&blank) == 0xfffbfaf6);
  CHECK(pixels[20*248+124] == np_card_vector_ground(&blank));
  /* HP-65 stock has five light writing boxes in a dark band. The
     two-track stock has a dark top rule and six ticks along the bottom. */
  if (hp65) {
    CHECK(pixels[28*248+58] == 0xff686866);
    CHECK(pixels[28*248+36] == np_card_vector_ground(&blank));
  } else {
    CHECK(pixels[2*248+124] == 0xff161616);
    CHECK(pixels[36*248+57] == 0xff161616);
    /* Writable stock can omit the badge while retaining its feed marks. */
    uint32_t unmarked[248*40];
    CHECK(np_card_vector_paint(&blank,pixels,248,40,0));
    blank.no_badge=true;
    CHECK(np_card_vector_paint(&blank,unmarked,248,40,0));
    blank.no_badge=false;
    CHECK(memcmp(pixels,unmarked,sizeof pixels));
    for(int y=0;y<40;y++)
      for(int x=0;x<248;x++)
        if(x>=12 || y<21 || y>=38)
          CHECK(pixels[y*248+x]==unmarked[y*248+x]);
  }
  /* Isolate the ink of a narrow legend from the factory printing. Test
     every column at a non-template window width and an off-centre origin. */
  enum { W=270, H=48 };
  uint32_t stock[W*H], labelled[W*H];
  bool handheld=strcmp(a->kml->model,"97")!=0;
  int pitch=handheld ? 50 : 44, first=handheld ? 34 : 40;
  CHECK(np_card_vector_inserted(&blank,stock,W,H,handheld,first,first+4*pitch));
  for (int i=0; i<5; i++) strcpy(blank.label[1][i],"I");
  CHECK(np_card_vector_inserted(&blank,labelled,W,H,handheld,first,first+4*pitch));
  for (int i=0; i<5; i++) {
    int center=first+i*pitch,weight=0,moment=0;
    for (int y=0; y<H; y++) for (int x=center-8; x<=center+8; x++) {
      int ink=(int)(stock[y*W+x]&255)-(int)(labelled[y*W+x]&255);
      weight+=ink;
      moment+=ink*(2*(x-center)+1);
    }
    CHECK(weight>0 && abs(moment)<=2*weight);
  }
  if (!handheld) {
    /* Both edges still span the tray on a freely stretched desktop. A
       width fitted from height alone would leave most of these rows empty. */
    uint32_t shallow[248*12];
    CHECK(np_card_vector_inserted(&blank,shallow,248,12,false,.142*248,.830*248));
    CHECK(shallow[6*248+2] && shallow[6*248+245]);
    /* The first and last rows show the stock's top and bottom marks. On the 6.45:1 card their
       edges fall on fractions of a pixel, so the ink is near the marks' colour, not exactly it. */
    CHECK(dark_ink(shallow[124]) && dark_ink(shallow[11*248+124]));
  }
  np_card_vector_free(&blank);
  const char *labels[]={"x < y","Δt","\"cost\"","M&M",hp65?"line\n2\n3":"line\n2"};
  const char *overflow[]={"1\n2\n3\n4", "", "", "", ""};
  CHECK(!np_card_label(a,"Excess lines",overflow));
  CHECK(np_card_label(a,"Survey & grade",labels));
  CHECK(np_card_record(a) && finish(a));
  if (hp65) CHECK(strncmp(a->card,"PROG 0\n",7));
  else CHECK(((crc_card_side_t *)a->card)->dirty);
  CHECK(np_card_save(a,"written.card") && np_state_save(a,"labelled.nst"));
  np_close(a);
  a=np_open(argv[1]);
  CHECK(a && np_state_restore(a,"labelled.nst") && a->card);
  CHECK(a->slot.labelled && !strcmp(a->slot.title,"Survey & grade"));
  for(int i=0;i<5;i++) CHECK(!strcmp(a->slot.labels[i],labels[i]));
  CHECK(np_card_save(a,"restored.card") && identical("written.card","restored.card"));
  CHECK(np_card_remove(a) && !np_card_save(a,"removed.card"));
  CHECK(np_state_save(a,"removed.nst"));
  CHECK(sim_set_switch(a->sim,sw,hp65 ? 0 : 1));
  sim_advance(a->sim,10000);
  CHECK(np_card_insert(a,"written.card",false,false) && finish(a));
  CHECK(a->slot.labelled && !strcmp(a->slot.title,"Survey & grade"));
  for(int i=0;i<5;i++) CHECK(!strcmp(a->slot.labels[i],labels[i]));
  CHECK(np_card_save(a,"reinserted.card") && identical("written.card","reinserted.card"));
  /* A user's two programs can both have first-track headers. Only the
     protected track should be clipped, whichever side is in the reader. */
  CHECK(np_card_insert(a,"written.card",false,true) && finish(a));
  CHECK(np_card_save(a,"protected.card"));
  lib=np_card_library_create("user.xml","survey","Field Survey");
  CHECK(lib);
  np_card_entry pair={.pac="survey",.card="first",.name="Traverse",.file="written.card",
                      .title="Catalog title",.provenance="User recording",
                      .kind=hp65 ? NP_CARD_HP65_PROG : NP_CARD_HP67_XML};
  CHECK(np_card_library_add(lib,&pair));
  strcpy(pair.card,"second");
  strcpy(pair.name,"Traverse-2");
  strcpy(pair.file,"protected.card");
  CHECK(np_card_library_add(lib,&pair));
  /* 548c: a Load from another pac clears the shown card, so the band shows the
     card just loaded; Label Card letters the shown card while it is there. */
  CHECK(np_card_show(a,lib,1,message,sizeof message) && !strcmp(np_card_slot_field(a,7),"survey"));
  const char *relabel[]={"a","b","c","d","e"};
  np_set_saved(a);
  CHECK(!np_changed(a) && np_card_label(a,"Shown card",relabel) && np_changed(a) && !strcmp(a->shown.title,"Shown card"));
  np_set_saved(a);
  CHECK(np_card_label(a,"Shown card",relabel) && !np_changed(a));
  CHECK(!strcmp(a->slot.title,"Survey & grade"));
  np_card_library *application=np_card_library_open(argv[2]);
  CHECK(application && np_card_load(a,application,index));
  CHECK(!*a->shown.id && np_card_band(a)==&a->slot && !strcmp(np_card_slot_field(a,8),argv[3]));
  np_card_library_close(application);
  for (int i=0;i<2;i++) {
    CHECK(np_card_load(a,lib,i));
    CHECK(a->slot.side==(unsigned)i+1 && a->slot.clipped==2);
    CHECK(np_card_writable(a)==(i==0) && !strcmp(a->slot.title,"Survey & grade"));
    CHECK(np_state_save(a,"paired.nst") && np_state_restore(a,"paired.nst"));
    CHECK(a->slot.side==(unsigned)i+1 && a->slot.clipped==2 && np_card_writable(a)==(i==0));
  }
  np_card_library_close(lib);
  CHECK(np_state_restore(a,"empty.nst") && !a->card);
  np_close(a);
  a=np_open(argv[1]);
  CHECK(a && np_state_restore(a,"removed.nst") && !a->card);
  np_close(a);
  puts("Application side, write protection, recorded program, Unicode lettering, shown card, state and file round trips, removal and relaunch PASS");
  return 0;
}
