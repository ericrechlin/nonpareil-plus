/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "card_presentation.h"
#include "app.h"
#include "face.h"
#include "card_vector.h"
#include <stdlib.h>
#include <math.h>
#include <string.h>

bool np_card_rect_overlap(np_card_rect a,np_card_rect b) {
  return a.x<b.x+b.w && b.x<a.x+a.w && a.y<b.y+b.h && b.y<a.y+a.h;
}

bool np_card_clip_mask(const np_card_clip *clip, int width, int height, uint8_t *mask) {
  if (!clip || !mask || clip->count < 3 || clip->count > NP_CARD_CLIP_MAX_POINTS ||
      width < 1 || height < 1 || width > 16384 || height > 16384)
    return false;
  float *row = malloc((size_t)width * sizeof *row);
  if (!row) return false;
  enum { samples = 16 };
  for (int y = 0; y < height; y++) {
    memset(row, 0, (size_t)width * sizeof *row);
    for (int s = 0; s < samples; s++) {
      double scan = y + (s + 0.5) / samples;
      struct { double x; int dir; } crossing[NP_CARD_CLIP_MAX_POINTS];
      int count = 0;
      for (int i = 0, j = clip->count - 1; i < clip->count; j = i++) {
        double a = clip->point[j].y, b = clip->point[i].y;
        if ((a > scan) == (b > scan)) continue;
        double x = clip->point[j].x + (clip->point[i].x - clip->point[j].x) * (scan - a) / (b - a);
        int k = count++;
        while (k && crossing[k - 1].x > x) {
          crossing[k] = crossing[k - 1];
          k--;
        }
        crossing[k].x = x;
        crossing[k].dir = a < b ? 1 : -1;
      }
      int winding = 0;
      for (int i = 0; i + 1 < count; i++) {
        winding += crossing[i].dir;
        if (!winding) continue;
        double left = fmax(0, crossing[i].x), right = fmin(width, crossing[i + 1].x);
        if (right <= left) continue;
        int first = (int)floor(left), last = (int)ceil(right) - 1;
        if (first == last) row[first] += (float)(right - left);
        else {
          row[first] += (float)(first + 1 - left);
          for (int x = first + 1; x < last; x++) row[x] += 1;
          row[last] += (float)(right - last);
        }
      }
    }
    for (int x = 0; x < width; x++)
      mask[(size_t)y * width + x] = (uint8_t)lround(row[x] * (255.0 / samples));
  }
  free(row);
  return true;
}
static bool card_parts(np_card_geometry *g,const np_card_rect k[5],int pitch,int left);
static bool card_geometry_make(const char *model,int width,int height,const np_card_rect k[5],
                               bool explicit_holder,np_card_geometry *out) {
  if(!model || !k || !out || width<1 || height<1 || width>16384 || height>16384)return false;
  int unit,band,margin,stock_width;
  if(!strcmp(model,"65")){unit=54;band=51;margin=16;stock_width=293;}
  else if(!strcmp(model,"67")){unit=48;band=45;margin=9;stock_width=246;}
  else if(!strcmp(model,"97")){unit=39;band=37;margin=19;stock_width=227;}
  else return false;
  for(int i=0;i<5;i++)if(k[i].w<=0 || k[i].h<=0 || k[i].x<0 || k[i].y<0 ||
    k[i].x>width-k[i].w || k[i].y>height-k[i].h)return false;
  /* The bank's mean pitch (the first gap alone, at a pixel off, put the
     adaptive 65's band 1-2 px past its card window). */
  int pitch=(k[4].x-k[0].x+2)/4;
  if(pitch<8 || pitch>width/4)return false;
  /* Pitch, widths and heights each within 1 px: an adaptive face resolves
     each key's edges to whole pixels, so at most window sizes one of the
     five comes out a pixel wider or narrower than the others (seen on
     the adaptive 65 and 67 at 1080x1794: A-D 99, E 98). The band is placed
     and sized from the pitch and the first key alone. */
  for(int i=1;i<5;i++)if(abs((k[i].x-k[i-1].x)-pitch)>1 || k[i].y!=k[0].y ||
    abs(k[i].w-k[0].w)>1 || abs(k[i].h-k[0].h)>1 || k[i-1].x+k[i-1].w>k[i].x)return false;
  /* The A-E keys' width as a share of their pitch. The stock skins draw
     45/60 (65), 37/54 (67) and 27/39 (97); the HP-97 Owner's Handbook figure
     (hp97-oh-en.pdf p. 10) draws the 97's at 0.80 and HP's press photograph
     at 0.68, which the adaptive 97 follows. Any width
     from 0.58 to 0.85 of the pitch is a card bank; the band is placed and
     sized from the pitch and the first key alone, so it does not depend on
     it. The Spice series' keys are 0.62 of their pitch, and at
     the smallest windows a whole pixel takes the 65's A key to 0.59. */
  if(!explicit_holder && (100*k[0].w<58*pitch || 100*k[0].w>85*pitch))return false;
  int gap=(4*pitch+unit/2)/unit,bh=(band*pitch+unit/2)/unit;
  if(gap<1)gap=1;
  int left=k[0].x-(margin*pitch+unit/2)/unit;
  /* Scale the visible interior of the fixed holder with its key bank.
     The adaptive face replaces this with the resolved window below. */
  int bw=(stock_width*pitch+unit/2)/unit;
  if (bw>width) bw=width;  /* Older handheld bitmaps can end at the retaining lip. */
  left=(int)fmax(0,fmin(left,width-bw));
  np_card_geometry g={0};
  g.band=(np_card_rect){left,k[0].y-gap-bh,bw,bh};
  if(g.band.y<0 || bh<16)return false;
  /* The title strip (the card's name and ID) is a share of
     the card band's height, so the text scales with the card it is printed
     on (it was 12/60 of the pitch, about 8 px at the 1x 65). */
  if(!card_parts(&g,k,pitch,left))return false;
  *out=g;return true;
}

bool np_card_geometry_make(const char *model,int width,int height,const np_card_rect k[5],np_card_geometry *out) {
  return card_geometry_make(model,width,height,k,false,out);
}
/* The title strip and the five labels of a band already placed in g.band:
   the card's name and ID (a share of the band's height) and
   each A-E key's label, centred on its key. */
static bool card_parts(np_card_geometry *g,const np_card_rect k[5],int pitch,int left) {
  int bh=g->band.h;
  int title=(3*bh+5)/10;
  if(bh>=12 && title<7)title=7;
  /* The left end of the heading clears the upper perforation. */
  int inset=(g->band.w*61+999)/1000;
  if (inset <= g->insets[0]) inset = g->insets[0]+1;
  int right_inset = g->insets[1] >= g->insets[2] ? g->insets[1] : g->insets[2];
  int title_width = g->band.w-inset-right_inset-2;
  if (title_width <= 0) return false;
  g->title=(np_card_rect){left+inset,g->band.y+1,title_width,title};
  for(int i=0;i<5;i++) {
    int center=2*k[i].x+k[i].w, cw=pitch-2;
    int room_left=center-2*(left+1),room_right=2*(left+g->band.w-1)-center;
    if(cw>room_left)cw=room_left;
    if(cw>room_right)cw=room_right;
    if((center-cw)%2)cw--;
    if(cw<8)return false;
    g->label[i]=(np_card_rect){(center-cw)/2,g->band.y+title+2,cw,bh-title-3};
    np_card_rect r=g->label[i];
    if(r.h<=0 || r.x<g->band.x || r.y<g->band.y ||
       r.x+r.w>g->band.x+g->band.w || r.y+r.h>g->band.y+g->band.h)return false;
  }
  return true;
}
/* An invisible path supplies the holder outline without changing face painting. */
static void card_holder_clip(const np_face *face, const np_face_layout *layout, np_card_clip *out) {
  uint32_t color;
  if (!np_face_colour(face, "card_clip", &color) || color >> 24) return;
  for (size_t i = 0; i < layout->draw_count; i++) {
    const np_face_draw *draw = &layout->draw[i];
    if (draw->kind != NP_FACE_PATH || draw->fill != color || draw->gradient ||
        draw->when || draw->when_key || draw->path_count < 3 ||
        draw->path_count > NP_CARD_CLIP_MAX_POINTS)
      continue;
    np_card_clip clip = {0};
    for (int j = 0; j < draw->path_count; j++) {
      const np_face_path_vertex *v = &draw->path[j];
      if (v->type != (j ? NP_FACE_PATH_LINE : NP_FACE_PATH_MOVE)) break;
      double x = draw->px + v->x * draw->psx;
      double y = draw->py + v->y * draw->psy;
      if (x < 0 || x > layout->width || y < 0 || y > layout->height) break;
      clip.point[j].x = x;
      clip.point[j].y = y;
      clip.count++;
    }
    if (clip.count != draw->path_count) continue;
    double area = 0;
    for (int j = 0; j < clip.count; j++) {
      int next = (j + 1) % clip.count;
      area += clip.point[j].x * clip.point[next].y - clip.point[next].x * clip.point[j].y;
    }
    if (fabs(area) < 1) continue;
    *out = clip;
    return;
  }
}

/* The band from the stretched face. Its top and height come
   from where the face's display window and switch strip land at this size:
   a switch or display that sits above the A-E keys and overlaps the band
   pushes the band's top below it; the band keeps its bottom (its gap to the
   keys) and shrinks in height only, so its labels stay centred on their keys.
   Returns false when the gap leaves no band (core minimum 16 px). */
bool np_card_geometry_make_face(const char *model,int width,int height,const np_face *face,
                                const np_card_rect k[5],np_card_geometry *out) {
  if(!face)return np_card_geometry_make(model,width,height,k,out);
  np_face_layout L;
  if(!np_face_resolve(face,width,height,&L))return false;
  bool desktop=model && !strcmp(model,"97");
  np_card_clip clip={0};
  if(desktop)card_holder_clip(face,&L,&clip);
  /* An authored tray establishes the bank even when stretching moves the
     switches and key centers farther apart than the uniform caps can grow. */
  bool explicit_holder=clip.count != 0;
  if(!card_geometry_make(model,width,height,k,explicit_holder,out)) {
    np_face_layout_free(&L);
    return false;
  }
  int top=out->band.y, bottom=out->band.y+out->band.h, keys_top=k[0].y;
  int limit=top;
  /* The card window: the largest rect the face fills with its "window"
     colour (as tests/card_presentation.c finds it). The band stays inside. */
  uint32_t window_colour=0;
  bool has_stock=desktop && explicit_holder && np_face_colour(face,"card_stock",&window_colour)
                 && !(window_colour >> 24);
  np_card_rect win={0};
  bool has_window=has_stock || np_face_colour(face,desktop?"card_slot":"window",&window_colour);
  if(has_window) {
    double area=0;
    for(size_t i=0;i<L.draw_count;i++)if(L.draw[i].kind==NP_FACE_RECT && L.draw[i].fill==window_colour && L.draw[i].w*L.draw[i].h>area) {
      area=L.draw[i].w*L.draw[i].h;
      if(has_stock) {
        np_face_draw r=L.draw[i];
        int x=(int)lround(r.x),y=(int)lround(r.y);
        win=(np_card_rect){x,y,(int)lround(r.x+r.w)-x,(int)lround(r.y+r.h)-y};
      } else if(desktop) {
        np_face_draw r=L.draw[i];
        /* face_raster paints the stroke inside the path. Square blank
           cards also need clearance at the holder's rounded ends. */
        double end=fmax(r.radius,r.width);
        int x=(int)ceil(r.x+end),y=(int)ceil(r.y+r.width);
        win=(np_card_rect){x,y,(int)floor(r.x+r.w-end)-x,
                               (int)floor(r.y+r.h-r.width)-y};
      } else win=(np_card_rect){(int)L.draw[i].x,(int)L.draw[i].y,(int)(L.draw[i].x+L.draw[i].w+0.999)-(int)L.draw[i].x,(int)(L.draw[i].y+L.draw[i].h+0.999)-(int)L.draw[i].y};
    }
    if(area<=0) has_window=false;
  }
  /* Use the inside of the drawn holder when it encloses the key bank.
     Its ends extend beyond the old five equal text columns. */
  bool window_fits=has_window && win.x<=k[0].x && win.x+win.w>=k[4].x+k[4].w &&
                  win.w<=width && win.x>=0 && win.x+win.w<=width;
  if(explicit_holder && (!window_fits || win.y+win.h>keys_top)) {
    np_face_layout_free(&L);
    return false;
  }
  if(window_fits && (explicit_holder || (win.y<bottom && win.y+win.h>=top))) {
    if(desktop) {
      out->band.x=win.x;
      out->band.w=win.w;
      top=win.y;
      bottom=win.y+win.h;
      clip.stock=has_stock;
      out->clip=clip;
    } else {
      int inset=1+win.w/300;
      out->band.x=win.x+inset;
      out->band.w=win.w-2*inset;
      if(bottom>win.y+win.h-inset)bottom=win.y+win.h-inset;
      double pitch=(k[4].x-k[0].x)/4.0;
      double column=!strcmp(model,"65") ? NP_CARD_65_PITCH : NP_CARD_6797_PITCH;
      int fit=(int)lround(pitch/(column*NP_CARD_VECTOR_ASPECT));
      if(top>bottom-fit)top=bottom-fit;
      card_holder_clip(face,&L,&out->clip);
    }
    limit=top;
  }
  if(has_window && win.y>limit)limit=win.y-1;
  for(int i=0;i<L.switch_count+1;i++) {
    np_face_box b=i<L.switch_count ? L.switch_box[i] : L.display;
    if(b.y+b.h>keys_top || b.w<=0 || b.h<=0)continue;     /* not above the keys */
    if(b.x>=out->band.x+out->band.w || b.x+b.w<=out->band.x)continue;   /* not over the band */
    if(b.y+b.h>limit)limit=b.y+b.h;
  }
  np_face_layout_free(&L);
  out->band.y=limit>top ? limit+1 : top;
  out->band.h=bottom-out->band.y;
  /* A very wide adaptive desktop can have a shallow but usable tray.
     Its title and key area share the actual height, like the vector art. */
  if(out->band.h<(desktop && has_window ? 7 : 16))return false;
  return card_parts(out,k,(k[4].x-k[0].x+2)/4,out->band.x);
}

struct np_card_band_cache {
  bool valid, ok;
  unsigned serial, computes;
  const void *face, *kml;
  int width, height;
  np_card_rect keys[5];
  np_card_geometry geometry;
};
bool np_card_geometry_make_skin_cached(np_app *app,const np_card_rect k[5],np_card_geometry *out) {
  struct np_card_band_cache *c=app->band_cache;
  if(!c&&!(c=app->band_cache=calloc(1,sizeof *c)))return np_card_geometry_make_skin(app,k,out);
  if(!(c->valid&&c->serial==app->layout_serial&&c->face==app->face&&c->kml==app->kml&&
       c->width==app->width&&c->height==app->height&&!memcmp(c->keys,k,sizeof c->keys))) {
    c->ok=np_card_geometry_make_skin(app,k,&c->geometry);
    c->serial=app->layout_serial;c->face=app->face;c->kml=app->kml;c->width=app->width;c->height=app->height;
    memcpy(c->keys,k,sizeof c->keys);c->valid=true;c->computes++;
  }
  if(c->ok)*out=c->geometry;
  return c->ok;
}
unsigned np_card_geometry_computes(const np_app *app){return app->band_cache?app->band_cache->computes:0;}
void np_card_band_cache_free(np_app *app){free(app->band_cache);app->band_cache=NULL;}

bool np_card_geometry_make_skin(const np_app *app,
                                const np_card_rect k[5],np_card_geometry *out) {
  const kml_t *skin=app->kml;
  if (!skin->has_card || app->face)
    return np_card_geometry_make_face(skin->model,app->width,app->height,app->face,k,out);
  if (strcmp(skin->model,"65") && strcmp(skin->model,"67") && strcmp(skin->model,"97"))
    return false;
  np_card_rect band={skin->card_offset.x,skin->card_offset.y,
                     skin->card_size.width,skin->card_size.height};
  if (band.x<0 || band.y<0 || band.h<16 || band.x+band.w>app->width || band.y+band.h>app->height ||
      band.w<=0 || band.y+band.h>k[0].y)
    return false;
  np_card_geometry g={.band=band};
  memcpy(g.insets, skin->card_insets, sizeof g.insets);
  if (!card_parts(&g,k,(k[4].x-k[0].x+2)/4,band.x))
    return false;
  *out=g;
  return true;
}
