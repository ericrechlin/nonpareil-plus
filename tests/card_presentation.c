/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "card_presentation.h"
#include "card_library.h"
#include "card_vector.h"
#include "face.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"presentation:%d:%s\n",__LINE__,#x);exit(1);}}while(0)
/* --kml PATH: the card band of a skin as the web and Win32 compute it (from
 * its A-E keys, never covering a key, switch or the display): the adaptive
 * HP-97 has one, at its design size. */
/* The band every frontend shows for the app's current layout: the core
 * geometry from the A-E keys (keycodes 11-15), refused when it would cover a
 * key, a switch or the display (native/web.c, native/win32_cards.h and
 * native/android_card_band.h do exactly this). */
static bool app_band(np_app *a,np_card_rect keys[5],np_card_geometry *g) {
  for(int i=0;i<5;i++) {
    kml_button_t *key=NULL;
    for(int j=0;j<a->kml->button_count;j++)if(a->kml->button[j] && a->kml->button[j]->user_keycode==11+i){key=a->kml->button[j];break;}
    CHECK(key);
    keys[i]=(np_card_rect){key->offset.x,key->offset.y,key->size.width,key->size.height};
  }
  if(!np_card_geometry_make_face(a->kml->model,a->width,a->height,np_face_pick(a->face,a->face_alt,a->width,a->height),keys,g))return false;
  for(int j=0;j<a->kml->button_count;j++)if(a->kml->button[j]) {
    kml_button_t *k=a->kml->button[j];
    if(np_card_rect_overlap(g->band,(np_card_rect){k->offset.x,k->offset.y,k->size.width,k->size.height}))return false;
  }
  for(int j=0;j<KML_MAX_SWITCH;j++)if(a->kml->kswitch[j]) {
    kml_switch_t *k=a->kml->kswitch[j];
    if(np_card_rect_overlap(g->band,(np_card_rect){k->offset.x,k->offset.y,k->size.width,k->size.height}))return false;
  }
  return !np_card_rect_overlap(g->band,(np_card_rect){a->kml->display_offset.x,a->kml->display_offset.y,
                                                      a->kml->display_size.width,a->kml->display_size.height});
}
/* --sweep KML [FACE]: an adaptive face resized through window sizes from
 * 240 to 2560 px wide at aspects 0.45 to 2.4 (both orientations, the phone
 * sizes 1080x1794 and 1920x954 among them). Wherever the A-E pitch is at
 * least 20 px the band must exist (the core refuses a band under 16 px, a
 * pitch of 17-20 px), stay clear of every key, switch and the display, lie
 * inside the canvas and, given the face file, inside its printed card
 * window (the rect filled with its "window" colour), allowing 1 px of
 * rounding. Below that pitch no band is required. */
static uint32_t face_color(const char *face,const char *name) {
  FILE *f=fopen(face,"r");CHECK(f);char line[4096];uint32_t c=0;size_t n=strlen(name);
  while(fgets(line,sizeof line,f))
    if(!strncmp(line,"color ",6) && !strncmp(line+6,name,n) && line[6+n]==' ' && line[7+n]=='#'){c=0xff000000u|(uint32_t)strtoul(line+8+n,NULL,16);break;}
  fclose(f);return c;
}
static int sweep(const char *path,const char *face) {
  np_app *a=np_open(path);CHECK(a);CHECK(np_is_adaptive(a));
  uint32_t window=face?face_color(face,"window"):0;CHECK(!face || window);
  /* Rotated phones, the four pitch-rounding regressions, narrow windows,
     both sides of square, and the tall and wide extremes. */
  static const int sizes[][2]={
    {1080,1794},{1794,1080},{1920,954},{954,1920},{1080,2340},{2340,1080},
    {505,421},{664,332},{770,321},{505,210},
    {240,533},{240,120},{240,240},{504,505},{505,505},{505,504},
    {720,1280},{1280,720},{800,1232},{1232,800},{2560,1067}
  };
  unsigned checked=0,required=0,failures=0;
  for(size_t n=0;n<sizeof sizes/sizeof sizes[0];n++) {
    int w=sizes[n][0],h=sizes[n][1];
    CHECK(np_set_render_size(a,w,h));CHECK(a->width==w && a->height==h);checked++;
    np_card_rect keys[5];np_card_geometry g;bool ok=app_band(a,keys,&g);
    int pitch=keys[1].x-keys[0].x;
    if(pitch<20 && !ok)continue;
    required++;
    const char *why=NULL;np_card_rect win={0};
    if(!ok)why="no band";
    else if(g.band.x<0 || g.band.y<0 || g.band.x+g.band.w>w || g.band.y+g.band.h>h)why="band leaves the canvas";
    else if(face) {
      np_face_layout L;CHECK(np_face_resolve(a->face,w,h,&L));bool found=false;
      double area=0;  /* the largest rect filled with the window colour */
      for(size_t i=0;i<L.draw_count;i++)if(L.draw[i].kind==NP_FACE_RECT && L.draw[i].fill==window && L.draw[i].w*L.draw[i].h>area) {
        area=L.draw[i].w*L.draw[i].h;
        win=(np_card_rect){(int)L.draw[i].x,(int)L.draw[i].y,(int)(L.draw[i].x+L.draw[i].w+0.999)-(int)L.draw[i].x,(int)(L.draw[i].y+L.draw[i].h+0.999)-(int)L.draw[i].y};found=true;
      }
      np_face_layout_free(&L);CHECK(found);
      if(g.band.x<win.x-1 || g.band.y<win.y-1 || g.band.x+g.band.w>win.x+win.w+1 || g.band.y+g.band.h>win.y+win.h+1)why="band outside the card window";
    }
    if(why) {
      failures++;
      fprintf(stderr,"FAIL %s at %dx%d: %s; A-E",path,w,h,why);
      for(int i=0;i<5;i++)fprintf(stderr," [%d,%d %dx%d]",keys[i].x,keys[i].y,keys[i].w,keys[i].h);
      if(ok)fprintf(stderr,"; band [%d,%d %dx%d]",g.band.x,g.band.y,g.band.w,g.band.h);
      if(face)fprintf(stderr,"; window [%d,%d %dx%d]",win.x,win.y,win.w,win.h);
      fputc('\n',stderr);
    }
  }
  np_close(a);
  printf("%s %s: %u window sizes, %u with a pitch of 20 px or more, %u failures\n",failures?"FAIL":"PASS",path,checked,required,failures);
  return failures!=0;
}

static void tray_card_pixels(np_app *a, bool design_size) {
  np_card_rect keys[5];
  np_card_geometry g;
  CHECK(app_band(a, keys, &g));
  CHECK(g.clip.stock && g.clip.count == 10);
  /* The full stock extends past the clip on the right. At the left of
     the taper, both the upper and lower edges remain visible. */
  double right = g.band.x + g.band.w;
  CHECK(fabs((right - g.clip.point[4].x) / g.band.w - 45.0 / 2601) < .003);
  CHECK(fabs((g.clip.point[2].y - g.band.y) / g.band.h - 14.0 / 404) < .01);
  CHECK(fabs((g.band.y + g.band.h - g.clip.point[7].y) / g.band.h - 21.0 / 404) < .01);
  int w = g.band.w, h = g.band.h;
  uint8_t *mask = malloc((size_t)w * h);
  uint32_t *pixels = malloc((size_t)w * h * sizeof *pixels);
  CHECK(mask && pixels);
  for (int i = 0; i < g.clip.count; i++) {
    g.clip.point[i].x -= g.band.x;
    g.clip.point[i].y -= g.band.y;
  }
  CHECK(np_card_clip_mask(&g.clip, w, h, mask));
  size_t middle = (size_t)(h / 2) * w;
  CHECK(mask[middle + 3] == 255 && mask[middle + w / 2] == 255);
  if (design_size) {
    CHECK(mask[middle + w - 3] == 0);
    CHECK(mask[w / 2] == 0 && mask[(size_t)(h - 1) * w + w / 2] == 0);
  }
  double first = keys[0].x + keys[0].w / 2.0 - g.band.x;
  double last = keys[4].x + keys[4].w / 2.0 - g.band.x;
  for (int hp65 = 0; hp65 <= 1; hp65++) {
    np_card_vector card = {.hp65=hp65,.source_hp65=hp65};
    CHECK(np_card_vector_inserted_in_holder(&card, pixels, w, h, false, first, last, &g.clip));
    CHECK(pixels[middle + 3] >> 24 && pixels[middle + w / 2] >> 24);
    unsigned softened = 0;
    for (size_t i = 0; i < (size_t)w * h; i++) {
      unsigned alpha = pixels[i] >> 24;
      CHECK(alpha <= mask[i]);
      softened += alpha && alpha < 255 && alpha == mask[i];
    }
    CHECK(softened);
  }
  free(mask);
  free(pixels);
}

static int kml_band(const char *path) {
  np_app *a=np_open(path);CHECK(a);
  np_card_rect keys[5];np_card_geometry g;CHECK(app_band(a,keys,&g));
  printf("PASS %s: card band %d,%d %dx%d, title %dx%d, clear of keys, switches and display\n",path,
         g.band.x,g.band.y,g.band.w,g.band.h,g.title.w,g.title.h);
  if (!strcmp(a->kml->model, "97")) {
    int width = a->width, height = a->height;
    for (int halves = 1; halves <= 4; halves++) {
      CHECK(np_set_render_size(a, width * halves / 2, height * halves / 2));
      tray_card_pixels(a, halves == 2);
    }
  }
  np_close(a);return 0;
}

/* --cache KML: the band is asked for on every frame (Android's onDraw), and resolving the face for it
 * takes hundreds of milliseconds (the emulator's 41CX drew a frame in 1 to 2 s and its main thread
 * never went idle). The geometry is resolved once per layout, and again when the layout changes. */
static int cache_band(const char *path) {
  np_app *a=np_open(path);CHECK(a);
  np_card_rect keys[5];
  for(int i=0;i<5;i++) {
    kml_button_t *key=NULL;
    for(int j=0;j<a->kml->button_count;j++)if(a->kml->button[j] && a->kml->button[j]->user_keycode==11+i){key=a->kml->button[j];break;}
    CHECK(key);
    keys[i]=(np_card_rect){key->offset.x,key->offset.y,key->size.width,key->size.height};
  }
  CHECK(np_is_adaptive(a));
  np_card_geometry first={0},again={0},plain={0};
  bool ok=np_card_geometry_make_skin_cached(a,keys,&first);
  struct timespec t0,t1;clock_gettime(CLOCK_MONOTONIC,&t0);
  bool plain_ok=np_card_geometry_make_skin(a,keys,&plain);
  clock_gettime(CLOCK_MONOTONIC,&t1);
  double once=(t1.tv_sec-t0.tv_sec)*1e3+(t1.tv_nsec-t0.tv_nsec)/1e6;
  CHECK(ok==plain_ok);
  CHECK(np_card_geometry_computes(a)==1);
  for(int frame=0;frame<200;frame++) {
    CHECK(np_card_geometry_make_skin_cached(a,keys,&again)==ok);
    if(ok)CHECK(!memcmp(&again,&first,sizeof first));
  }
  CHECK(np_card_geometry_computes(a)==1);       /* 200 frames, no new resolution */
  if(ok)CHECK(!memcmp(&plain,&first,sizeof first));
  int width=a->width,height=a->height;
  CHECK(np_set_render_size(a,width*3/4,height*3/4));
  np_card_geometry smaller={0};
  bool smaller_ok=np_card_geometry_make_skin_cached(a,keys,&smaller);
  CHECK(np_card_geometry_computes(a)==2);       /* a new layout is resolved again */
  np_card_geometry smaller_plain={0};
  CHECK(smaller_ok==np_card_geometry_make_skin(a,keys,&smaller_plain));
  if(smaller_ok)CHECK(!memcmp(&smaller,&smaller_plain,sizeof smaller));
  for(int frame=0;frame<50;frame++)np_card_geometry_make_skin_cached(a,keys,&again);
  CHECK(np_card_geometry_computes(a)==2);
  CHECK(np_set_render_size(a,width,height));
  np_card_geometry back={0};
  CHECK(np_card_geometry_make_skin_cached(a,keys,&back)==ok);
  CHECK(np_card_geometry_computes(a)==3);
  printf("PASS %s: 250 frames and 2 resizes resolved the face %u times (one resolution takes %.1f ms here)\n",path,np_card_geometry_computes(a),once);
  np_close(a);return 0;
}
/* --face FACE MODEL: an adaptive face's card band at representative sizes from
 * half to three times its design width, in its proportions and in windows
 * taller and wider than them (letterboxed): the band exists, inside the
 * window, clear of every key, switch and the display. The face resolves
 * each key's edges to whole pixels, so the A-E widths differ by a pixel at
 * most sizes (before: no band on the adaptive 65 and 67). */
static int face_band(const char *path,const char *model) {
  char error[512];np_face *f=np_face_load(path,error,sizeof error);
  if(!f){fprintf(stderr,"%s\n",error);return 1;}
  int W=np_face_design_width(f),H=np_face_design_height(f),sizes=0,uneven=0,missing=0;
  {  /* At the design size the A-E keys are identical and one pitch apart, but for the whole pixel their
        edges are rounded to (the 65's and 67's stand at half units). */
    np_face_layout L;CHECK(np_face_resolve(f,W,H,&L));np_face_box k[5];int n=0;
    for(int i=0;i<L.key_count;i++)if(L.key_code[i]>=11 && L.key_code[i]<=15){k[L.key_code[i]-11]=L.key[i];n++;}
    CHECK(n==5);
    for(int i=1;i<5;i++)if(abs((k[i].x-k[0].x)*4-(k[4].x-k[0].x)*i)>4 || abs(k[i].w-k[0].w)>1 || k[i].h!=k[0].h || k[i].y!=k[0].y) {
      fprintf(stderr,"FAIL %s: at its design size the A-E keys are not on one pitch (A at %d, %c at %d, %d apart)\n",
              path,k[0].x,'A'+i,k[i].x,k[i].x-k[i-1].x);
      np_face_layout_free(&L);return 1;
    }
    np_face_layout_free(&L);
  }
  /* Probe one pixel either side of integer and fractional scales. */
  const int widths[]={W/2,W/2+1,W-1,W,W+1,3*W/2-1,3*W/2,3*W/2+1,2*W-1,2*W,2*W+1,3*W-1,3*W};
  for(size_t i=0;i<sizeof widths/sizeof widths[0];i++)for(int extra=0;extra<3;extra++) {
    int w=widths[i];
    int h=(int)((double)w*H/W+0.5),ww=w;
    if(extra==1)h+=h/5;                /* a taller window */
    if(extra==2)ww+=w/5;               /* a wider one */
    np_face_layout L;CHECK(np_face_resolve(f,ww,h,&L));
    np_card_rect keys[5];int found=0;
    for(int i=0;i<L.key_count;i++)if(L.key_code[i]>=11 && L.key_code[i]<=15) {
      np_face_box b=L.key[i];keys[L.key_code[i]-11]=(np_card_rect){b.x,b.y,b.w,b.h};found++;
    }
    CHECK(found==5);sizes++;
    for(int i=1;i<5;i++)if(keys[i].w!=keys[0].w || keys[i].h!=keys[0].h){uneven++;break;}
    np_card_geometry g;
    if(!np_card_geometry_make_face(model,ww,h,f,keys,&g)) {
      if(missing++<5)fprintf(stderr,"%s: no card band at %dx%d (A %dx%d, E %dx%d)\n",path,ww,h,
                             keys[0].w,keys[0].h,keys[4].w,keys[4].h);
      np_face_layout_free(&L);continue;
    }
    if (!strcmp(model,"97") && extra==0 && (w==W || w==2*W)) {
      uint32_t slot; CHECK(np_face_colour(f,"card_slot",&slot));
      for(size_t i=0;i<L.draw_count;i++) if(L.draw[i].kind==NP_FACE_RECT && L.draw[i].fill==slot) {
        np_face_draw r=L.draw[i];
        CHECK(g.band.y==r.y+r.width && g.band.y+g.band.h==r.y+r.h-r.width);
      }
    }
    for(int i=0;i<L.key_count;i++){np_face_box b=L.key[i];CHECK(!np_card_rect_overlap(g.band,(np_card_rect){b.x,b.y,b.w,b.h}));}
    for(int i=0;i<L.switch_count;i++){np_face_box b=L.switch_box[i];CHECK(!np_card_rect_overlap(g.band,(np_card_rect){b.x,b.y,b.w,b.h}));}
    CHECK(!np_card_rect_overlap(g.band,(np_card_rect){L.display.x,L.display.y,L.display.w,L.display.h}));
    np_face_layout_free(&L);
  }
  np_face_free(f);
  CHECK(uneven>0);
  if(missing){fprintf(stderr,"FAIL %s: no card band at %d of %d window sizes\n",path,missing,sizes);return 1;}
  printf("PASS %s: a card band clear of the keys, switches and display at all %d window sizes "
         "(%d with the A-E keys a pixel uneven)\n",path,sizes,uneven);
  return 0;
}

static int card_contour(const char *path) {
  char error[512];
  np_face *face = np_face_load(path, error, sizeof error);
  if (!face) {
    fprintf(stderr, "%s\n", error);
    return 1;
  }
  const double points[][2] = {{41, 130}, {35, 195}, {365, 195}, {359, 130}};
  const int sizes[][2] = {{400, 600}, {700, 450}};
  for (size_t i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
    int w = sizes[i][0], h = sizes[i][1];
    double sx = w / 400.0, sy = h / 600.0;
    np_card_rect keys[5];
    for (int k = 0; k < 5; k++)
      keys[k] = (np_card_rect){(int)lround((60 + k * 60) * sx), (int)lround(200 * sy),
                              (int)lround(40 * sx), (int)lround(28 * sy)};
    np_card_geometry g;
    CHECK(np_card_geometry_make_face("65", w, h, face, keys, &g));
    CHECK(g.clip.count == 4);
    for (int j = 0; j < g.clip.count; j++) {
      CHECK(fabs(g.clip.point[j].x - points[j][0] * sx) < 0.001);
      CHECK(fabs(g.clip.point[j].y - points[j][1] * sy) < 0.001);
    }
    CHECK(g.band.x > g.clip.point[0].x && g.band.x + g.band.w < g.clip.point[3].x);
    CHECK(np_card_geometry_make_face("65", w, h, NULL, keys, &g));
    CHECK(g.clip.count == 0);
    /* A wide window moves the key centers independently of the caps. */
    for (int k = 0; k < 5; k++) {
      keys[k].x += keys[k].w / 4;
      keys[k].w /= 2;
    }
    CHECK(!np_card_geometry_make("97", w, h, keys, &g));
    CHECK(np_card_geometry_make_face("97", w, h, face, keys, &g));
    CHECK(g.clip.count == 4);
    for (int j = 0; j < g.clip.count; j++) {
      CHECK(fabs(g.clip.point[j].x - points[j][0] * sx) < 0.001);
      CHECK(fabs(g.clip.point[j].y - points[j][1] * sy) < 0.001);
    }
    printf("PASS %dx%d: holder contour scales with the face, rectangular fallback available\n", w, h);
  }
  np_face_free(face);
  return 0;
}

int main(int argc,char **argv) {
  if(argc==3 && !strcmp(argv[1],"--contour"))return card_contour(argv[2]);
  if(argc==3 && !strcmp(argv[1],"--kml"))return kml_band(argv[2]);
  if(argc==3 && !strcmp(argv[1],"--cache"))return cache_band(argv[2]);
  if(argc==4 && !strcmp(argv[1],"--face"))return face_band(argv[2],argv[3]);
  if((argc==3 || argc==4) && !strcmp(argv[1],"--sweep"))return sweep(argv[2],argc==4?argv[3]:NULL);
  const char *models[]={"65","67","97"};int x[]={40,47,23},y[]={211,190,169},pitch[]={54,48,39},width[]={41,33,27};
  int expected_y[]={156,141,128},expected_h[]={51,45,37};
  for(int m=0;m<3;m++)for(int scale=1;scale<=3;scale++) {
    np_card_rect keys[5];for(int i=0;i<5;i++)keys[i]=(np_card_rect){(x[m]+i*pitch[m])*scale,y[m]*scale,width[m]*scale,30*scale};
    np_card_geometry g;CHECK(np_card_geometry_make(models[m],1000*scale,800*scale,keys,&g));
    CHECK(g.band.y==expected_y[m]*scale);CHECK(g.band.h==expected_h[m]*scale);
    for(int i=0;i<5;i++) {
      np_card_rect r=g.label[i];CHECK(r.x>=g.band.x && r.y>=g.band.y);
      CHECK(r.x+r.w<=g.band.x+g.band.w && r.y+r.h<=g.band.y+g.band.h);
    }
    for(int i=0;i<5;i++){CHECK(!np_card_rect_overlap(g.band,keys[i]));CHECK(abs(2*g.label[i].x+g.label[i].w-2*keys[i].x-keys[i].w)<=1);}
    /* A rotated layout relocates the whole A-E/switch bank, not keycodes. */
    for(int i=0;i<5;i++){keys[i].x+=321;keys[i].y+=80;}
    CHECK(np_card_geometry_make(models[m],1600*scale,1000*scale,keys,&g));
    CHECK(g.band.y==expected_y[m]*scale+80);
    keys[3].y++;CHECK(!np_card_geometry_make(models[m],1600*scale,1000*scale,keys,&g));keys[3].y--;
    /* A key a pixel wider, narrower or taller, as a resolved face rounds
       them, is still the bank; two pixels is not. */
    keys[4].w--;CHECK(np_card_geometry_make(models[m],1600*scale,1000*scale,keys,&g));
    keys[4].w+=2;CHECK(np_card_geometry_make(models[m],1600*scale,1000*scale,keys,&g));
    keys[4].w++;CHECK(!np_card_geometry_make(models[m],1600*scale,1000*scale,keys,&g));keys[4].w-=2;
    keys[2].h++;CHECK(np_card_geometry_make(models[m],1600*scale,1000*scale,keys,&g));
    keys[2].h++;CHECK(!np_card_geometry_make(models[m],1600*scale,1000*scale,keys,&g));keys[2].h-=2;
    keys[2].x=-1;CHECK(!np_card_geometry_make(models[m],1600*scale,1000*scale,keys,&g));
  }
  /* The older 320-pixel HP-65 bitmap has a narrower retaining lip. */
  {
    np_card_rect k[5];
    np_card_geometry g;
    for (int i=0;i<5;i++) k[i]=(np_card_rect){18+60*i,185,45,30};
    CHECK(np_card_geometry_make("65",320,680,k,&g));
    CHECK(g.band.x==0 && g.band.w==320);
  }
  /* Exact layout geometry from /tmp/np-rotated-card-geometry.json. */
  int rx[]={98,112,64},ry[]={284,251,375},rw[]={82,66,54},rh[]={60,52,42};
  int rx_band[]={66,94,26},rw_band[]={586,492,454},ry_band[]={174,153,293},canvas_w[]={1316,1198,700},canvas_h[]={752,709,1403};
  for(int m=0;m<3;m++) {
    np_card_rect keys[5];np_card_geometry g;
    for(int i=0;i<5;i++)keys[i]=(np_card_rect){rx[m]+2*pitch[m]*i,ry[m],rw[m],rh[m]};
    CHECK(np_card_geometry_make(models[m],canvas_w[m],canvas_h[m],keys,&g));
    CHECK(g.band.x==rx_band[m] && g.band.y==ry_band[m] && g.band.w==rw_band[m] && g.band.h==2*expected_h[m]);
  }
  /* The A-E keys' width: the stock 97's 27/39 (0.69)
     and the adaptive 97's 0.80 (its handbook figure, p. 10) give the same
     band, which depends on the pitch and the first key only; widths outside
     0.58-0.85 of the pitch are refused. */
  {
    np_card_geometry stock,adaptive,g;np_card_rect k[5];
    for(int i=0;i<5;i++)k[i]=(np_card_rect){15+i*39,169,27,30};
    CHECK(np_card_geometry_make("97",1000,800,k,&stock));
    for(int i=0;i<5;i++)k[i].w=31;                                   /* 31/39 = 0.795 */
    CHECK(np_card_geometry_make("97",1000,800,k,&adaptive));
    CHECK(!memcmp(&stock.band,&adaptive.band,sizeof stock.band) && !memcmp(&stock.title,&adaptive.title,sizeof stock.title));
    for(int i=0;i<5;i++){k[i]=(np_card_rect){100+i*91,300,73,40};}  /* the figure's 73/91 = 0.80 */
    CHECK(np_card_geometry_make("97",1600,1000,k,&g));
    for(int i=0;i<5;i++)k[i].w=52;                                   /* 0.571 */
    CHECK(!np_card_geometry_make("97",1600,1000,k,&g));
    for(int i=0;i<5;i++)k[i].w=78;                                   /* 0.857 */
    CHECK(!np_card_geometry_make("97",1600,1000,k,&g));
    for(int i=0;i<5;i++)k[i].w=55;                                   /* 0.604 */
    CHECK(np_card_geometry_make("97",1600,1000,k,&g));
    for(int i=0;i<5;i++)k[i].w=77;                                   /* 0.846 */
    CHECK(np_card_geometry_make("97",1600,1000,k,&g));
  }
  /* An adaptive face at 1.5x rounds the A-E keys to 55 and 56 px (the HP-65,
     67 and 97 faces at 516x1011 and 1374x1215): a one-pixel difference in
     width is a card bank, as one in pitch is; two pixels are not. */
  {
    np_card_rect k[5]={{71,263,55,54},{150,263,56,54},{230,263,55,54},{309,263,56,54},{389,263,55,54}};
    np_card_geometry g;
    CHECK(np_card_geometry_make("65",516,1011,k,&g));
    CHECK(np_card_geometry_make("67",516,1011,k,&g));
    for(int i=0;i<5;i++)CHECK(!np_card_rect_overlap(g.band,k[i]));
    k[2].w=57;CHECK(!np_card_geometry_make("65",516,1011,k,&g));
    /* The 97 at 1374x1215: gaps 78, 80, 79, 78; the pitch is their mean (79). */
    np_card_rect t[5]={{138,761,56,45},{216,761,56,45},{296,761,55,45},{375,761,56,45},{453,761,56,45}};
    CHECK(np_card_geometry_make("97",1374,1215,t,&g));
    CHECK(g.band.w==(227*79+19)/39);  /* the desktop tray fits a whole card */
    for(int i=0;i<5;i++){CHECK(!np_card_rect_overlap(g.band,t[i]));
      CHECK(abs(2*g.label[i].x+g.label[i].w-2*t[i].x-t[i].w)<=1);}
    t[3].x+=2;CHECK(!np_card_geometry_make("97",1374,1215,t,&g));
  }
  np_card_rect narrow[5];np_card_geometry rejected;
  memset(&rejected,0x5a,sizeof rejected);np_card_geometry before=rejected;
  for(int i=0;i<5;i++)narrow[i]=(np_card_rect){100+i*100,200,20,30};
  CHECK(!np_card_geometry_make("65",800,600,narrow,&rejected));
  CHECK(!memcmp(&before,&rejected,sizeof before));
  /* All accepted custom roundings must keep every rectangle contained. */
  for(int model=0;model<3;model++)for(int p=8;p<200;p++)for(int kw=1;kw<=p;kw++) {
    np_card_rect k[5];np_card_geometry g;
    for(int i=0;i<5;i++)k[i]=(np_card_rect){200+i*p,500,kw,30};
    if(np_card_geometry_make(models[model],1600,1000,k,&g))for(int i=0;i<5;i++) {
      np_card_rect r=g.label[i];CHECK(r.w>0 && r.h>0);
      CHECK(r.x>=g.band.x && r.y>=g.band.y && r.x+r.w<=g.band.x+g.band.w && r.y+r.h<=g.band.y+g.band.h);
      CHECK(2*r.x+r.w==2*k[i].x+k[i].w);
    }
  }
  np_card_rect keys[5]={{0}};np_card_geometry g;CHECK(!np_card_geometry_make("custom",320,640,keys,&g));
  CHECK(np_card_rect_overlap((np_card_rect){10,84,300,57},(np_card_rect){180,90,120,28}));
  CHECK(!np_card_rect_overlap((np_card_rect){10,124,300,57},(np_card_rect){180,90,120,28}));
  puts("stock/scaled/relocated banks, unsupported geometry and switch-gap checks PASS");return 0;
}
