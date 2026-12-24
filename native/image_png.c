/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "app.h"
#include "face.h"
#include "paper_render.h"
#include "lodepng.h"
#include <stdlib.h>
#include <string.h>

#define SKIN_DECODE_BUDGET (UINT64_C(64) * 1024 * 1024)
typedef struct {
  int width,height;
  const char *path;
  uint64_t bytes;
  char *error;
  size_t error_size;
} skin_check;
static bool skin_error(skin_check *s, const char *message) {
  if(s->error && s->error_size)snprintf(s->error,s->error_size,"%s",message);
  return false;
}
static bool skin_charge(skin_check *s,uint64_t bytes) {
  if(bytes>SKIN_DECODE_BUDGET-s->bytes)
    return skin_error(s,"Skin exceeds the 64 MiB decoded-image budget.");
  s->bytes+=bytes;return true;
}
/* Inspect only the PNG signature and IHDR (including its CRC). No pixel or
   compressed-data allocation is performed, even for repeated references. */
static bool skin_image(skin_check *s,const char *name,uint64_t *pixels) {
  if(!name || !*name || strlen(name)>240 || !strcmp(name,".") || !strcmp(name,".."))
    return skin_error(s,"Skin image must have a plain filename.");
  for(const unsigned char *p=(const unsigned char *)name;*p;p++)
    if(*p<32 || *p==127 || *p=='/' || *p=='\\' || *p==':')
      return skin_error(s,"Skin image paths and control characters are not allowed.");
  const char *slash=strrchr(s->path,'/'),*back=strrchr(s->path,'\\');
  if(back && (!slash || back>slash))slash=back;
  size_t prefix=slash?(size_t)(slash+1-s->path):0;
  char path[4096];
  if(prefix+strlen(name)>=sizeof path)return skin_error(s,"Skin image path is too long.");
  memcpy(path,s->path,prefix);strcpy(path+prefix,name);
  FILE *f=fopen(path,"rb");
  if(!f)return skin_error(s,"A referenced skin image is missing.");
  unsigned char header[33];
  bool ok=!fseek(f,0,SEEK_END);
  long size=ok?ftell(f):-1;
  ok=ok && size>=33 && size<=8*1024*1024 && !fseek(f,0,SEEK_SET);
  if(ok)ok=fread(header,1,sizeof header,f)==sizeof header;
  if(fclose(f))ok=false;
  if(!ok)return skin_error(s,"Skin image is unreadable or exceeds 8 MiB.");
  LodePNGState state;lodepng_state_init(&state);
  unsigned width=0,height=0;
  unsigned result=lodepng_inspect(&width,&height,&state,header,sizeof header);
  lodepng_state_cleanup(&state);
  if(result || !width || !height || width>4096 || height>4096)
    return skin_error(s,"Invalid PNG header or image dimensions exceed 4096.");
  s->width=(int)width;s->height=(int)height;
  uint64_t count=(uint64_t)width*height;
  if(pixels)*pixels=count;
  /* Include 16-bit source samples, inflate/filter scratch, decoded RGBA and
     converted ARGB conservatively. Charge every reference, not every unique
     filename: switch images remain live. Encoded input is separately capped. */
  return skin_charge(s,24*count+8*height);
}
/* Inspect the parser's executable AST, not source text. Both IFPRESSED
   branches can execute on different host events. MAP/IFPRESSED are the only
   commands dispatched by the native keyboard path. Parser depth is bounded
   by kml_y.y; walking sibling lists iteratively avoids per-command recursion. */
static bool skin_commands(skin_check *s, const kml_command_list_t *commands,
                          int scancode) {
  for (const kml_command_list_t *c=commands;c;c=c->next) {
    const char *name=NULL;
    switch(c->cmd) {
    case KML_CMD_MAP: break;
    case KML_CMD_IFPRESSED:
      if(!skin_commands(s,c->then_part,scancode) ||
         !skin_commands(s,c->else_part,scancode)) return false;
      break;
    case KML_CMD_PRESS: name="press";break;
    case KML_CMD_RELEASE: name="release";break;
    case KML_CMD_SETFLAG: name="setflag";break;
    case KML_CMD_RESETFLAG: name="resetflag";break;
    case KML_CMD_MENUITEM: name="menuitem";break;
    case KML_CMD_IFFLAG: name="ifflag";break;
    }
    if(name) {
      char message[128];
      snprintf(message,sizeof message,"Unsupported KML command '%s' in scancode %d.",name,scancode);
      return skin_error(s,message);
    }
  }
  return true;
}
static bool skin_executable_profile(skin_check *s,const kml_t *k) {
  for(const kml_scancode_t *scan=k->first_scancode;scan;scan=scan->next)
    if(!skin_commands(s,scan->commands,scan->scancode)) return false;
  for(unsigned i=0;i<KML_MAX_BUTTON;i++) if(k->button[i]) {
    const kml_button_t *b=k->button[i];
    const char *hook=b->ondown?"ondown":b->onup?"onup":NULL;
    if(hook) {
      char message[128];
      snprintf(message,sizeof message,"Unsupported KML hook '%s' in button %d.",hook,b->user_keycode);
      return skin_error(s,message);
    }
  }
  return true;
}
/* A 0.78/0.79 skin (it names its "hardware") whose background block, at 0,0, is
   smaller than the image crops the canvas; no other KML is touched. */
static bool np_kml_crops_canvas(const kml_t *k,int width,int height) {
  return k->hardware && k->has_background_size &&
         !k->background_offset.x && !k->background_offset.y &&
         k->background_size.width>0 && k->background_size.height>0 &&
         k->background_size.width<=width && k->background_size.height<=height &&
         (k->background_size.width<width || k->background_size.height<height);
}
bool np_skin_preflight(const char *path,np_skin_info *info,char *error,size_t error_size) {
  if(info)memset(info,0,sizeof *info);
  if(error && error_size)*error=0;
  skin_check s={.path=path,.error=error,.error_size=error_size};
  if(!path || !*path || strlen(path)>4000)return skin_error(&s,"Invalid KML path.");
  kml_t *k=read_kml_file((char *)path);
  if(!k)return skin_error(&s,"Invalid KML definition.");
  bool ok=false;uint64_t base_pixels;
  if(!skin_executable_profile(&s,k))goto done;
  if(!k->model || !*k->model || strlen(k->model)>=sizeof ((np_skin_info *)0)->model) {
    skin_error(&s,"Missing or oversized calculator model identifier.");goto done;
  }
  if(k->face_fn) {
    /* Adaptive face: parse and font-check it, and charge the design-size
       buffers (face, frame, annunciators, segment chart and coverage). */
    char face_error[512];
    np_face *face=np_face_load_beside(path,k->face_fn,face_error,sizeof face_error);
    if(!face){skin_error(&s,face_error);goto done;}
    if(k->image_fn || k->button_count || k->display_digits || k->has_paper) {
      np_face_free(face);skin_error(&s,"A face skin must not also declare images, buttons, a display or paper.");goto done;
    }
    /* A second face (the other orientation) must load,
       match the first key for key, and lay out at its design size too; the
       budget is charged for the larger of the two. */
    np_face *alt=NULL;
    if(k->face_alt_fn) {
      alt=np_face_load_beside(path,k->face_alt_fn,face_error,sizeof face_error);
      if(!alt || !np_face_compatible(face,alt,face_error,sizeof face_error)) {
        np_face_free(alt);np_face_free(face);skin_error(&s,face_error);goto done;
      }
    }
    np_face_layout layout;
    int fw=np_face_design_width(face),fh=np_face_design_height(face);
    bool resolved=true;uint64_t charge=0;
    for(np_face *each=face;each&&resolved;each=each==face?alt:NULL) {
      int ew=np_face_design_width(each),eh=np_face_design_height(each);
      resolved=np_face_resolve(each,ew,eh,&layout);
      uint64_t cells=resolved?(uint64_t)layout.digits.w*layout.digits.h:0;
      uint64_t lcd=resolved?(uint64_t)layout.display.w*layout.display.h:0;
      uint64_t need=8*(uint64_t)ew*eh+4*lcd+(16*4+17+4)*cells;
      if(need>charge)charge=need;
      np_face_layout_free(&layout);
    }
    np_face_free(alt);np_face_free(face);
    if(!resolved){skin_error(&s,"The face cannot be laid out at its design size.");goto done;}
    if(!skin_charge(&s,charge))goto done;
    if(info){strcpy(info->model,k->model);info->decoded_bytes=s.bytes;
      info->width=fw;info->height=fh;info->adaptive=true;info->follows_rotation=k->face_alt_fn!=NULL;
      info->orientation=fw>=fh?KML_ORIENTATION_HORIZONTAL:KML_ORIENTATION_VERTICAL;}
    ok=true;goto done;
  }
  /* A dot matrix display (the HP-75C's, "matrix COLS ROWS size W H") has no
     digit cells and no segment chart, as np_open and the image loader take it. */
  const bool matrix=k->matrix_cols>0;
  if(matrix) {
    if(k->matrix_cols>1024 || k->matrix_rows<=0 || k->matrix_rows>256 ||
       k->matrix_size.width<=0 || k->matrix_size.width>4096 ||
       k->matrix_size.height<=0 || k->matrix_size.height>4096) {
      skin_error(&s,"Invalid dot matrix display dimensions.");goto done;
    }
  } else if(k->digit_size.width<=0 || k->digit_size.width>512 ||
     k->digit_size.height<=0 || k->digit_size.height>512) {
    skin_error(&s,"Invalid display digit dimensions.");goto done;
  }
  if(!skin_image(&s,k->image_fn,&base_pixels) || !skin_charge(&s,4*base_pixels))goto done;
  int canvas_width=s.width,canvas_height=s.height;
  if(np_kml_crops_canvas(k,canvas_width,canvas_height)) {
    canvas_width=k->background_size.width;canvas_height=k->background_size.height;
  }
  if(!np_paper_region_valid(k,canvas_width,canvas_height,false)) {
    skin_error(&s,"Paper rectangle is outside the skin canvas.");goto done;
  }
  if(k->default_overlay_image_fn && !skin_image(&s,k->default_overlay_image_fn,NULL))goto done;
  for(unsigned i=0;i<KML_MAX_BUTTON;i++)
    if(k->button[i] && k->button[i]->image_fn && !skin_image(&s,k->button[i]->image_fn,NULL))goto done;
  if (matrix) {
    /* the dots are drawn: no segment chart */
  } else if (k->segment_alpha) {
    int count = 0;
    for (int i = 0; i < KML_MAX_SEGMENT; ++i)
      count += k->segment[i] != NULL;
    int w = k->segment_image_size.width, h = k->segment_image_size.height;
    if (!skin_image(&s,k->segment_image_fn,NULL)) goto done;
    if (!count || w != k->digit_size.width || h != k->digit_size.height ||
        k->segment_image_offset.x || k->segment_image_offset.y ||
        s.width != w || s.height != count*h) {
      skin_error(&s,"Alpha segment atlas does not match the display geometry."); goto done;
    }
  } else if(!k->segment_image_fn && np_kml_drawn_segments(k)) {
    /* 0.78/0.79 line/rect segments are drawn, not cut from an image */
  } else if(!skin_image(&s,k->segment_image_fn,NULL))goto done;
  if(k->annunciator_image_fn) {
    if(!skin_image(&s,k->annunciator_image_fn,NULL))goto done;
  } else {
    if(k->display_size.width<=0 || k->display_size.width>4096 ||
       k->display_size.height<=0 || k->display_size.height>4096) {
      skin_error(&s,"Invalid annunciator dimensions.");goto done;
    }
    if(!skin_charge(&s,4*(uint64_t)k->display_size.width*k->display_size.height))goto done;
  }
  if(matrix && !skin_charge(&s,4*(uint64_t)k->matrix_size.width*k->matrix_size.height))goto done;
  if(!skin_charge(&s,4*(uint64_t)k->digit_size.width*k->digit_size.height))goto done;
  /* Worst case: every named color has its own 8-bit coverage plane. */
  if(!skin_charge(&s,128+17*(uint64_t)k->digit_size.width*k->digit_size.height))goto done;
  for(unsigned i=0;i<KML_MAX_SWITCH;i++)if(k->kswitch[i])
    for(unsigned j=0;j<KML_MAX_SWITCH_POSITION;j++)
      if(k->kswitch[i]->position[j] && k->kswitch[i]->position[j]->image_fn &&
         !skin_image(&s,k->kswitch[i]->position[j]->image_fn,NULL))goto done;
  if(info){strcpy(info->model,k->model);info->decoded_bytes=s.bytes;
    info->width=canvas_width;info->height=canvas_height;info->adaptive=false;info->follows_rotation=false;
    info->orientation=k->orientation?k->orientation:
      (canvas_width>=canvas_height?KML_ORIENTATION_HORIZONTAL:KML_ORIENTATION_VERTICAL);
  }
  ok=true;
done:
  free_kml(k);return ok;
}

/* Keep file and decoded dimensions bounded before allocating the RGBA buffer.
 */
static uint32_t *read_png(const char *path, int *width, int *height) {
  FILE *f = fopen(path, "rb");
  if (!f)
    return NULL;
  if (fseek(f, 0, SEEK_END) || ftell(f) <= 0 || ftell(f) > 16 * 1024 * 1024) {
    fclose(f);
    return NULL;
  }
  size_t size = (size_t)ftell(f);
  rewind(f);
  unsigned char *file = malloc(size), *rgba = NULL;
  if (!file || fread(file, 1, size, f) != size) {
    free(file);
    fclose(f);
    return NULL;
  }
  fclose(f);
  LodePNGState state;
  lodepng_state_init(&state);
  unsigned w = 0, h = 0;
  unsigned error = lodepng_inspect(&w, &h, &state, file, size);
  if (!error && w && h && w <= 4096 && h <= 4096) {
    state.info_raw.colortype = LCT_RGBA;
    state.info_raw.bitdepth = 8;
    state.decoder.zlibsettings.max_output_size = (size_t)w * h * 8 + h * 8;
    error = lodepng_decode(&rgba, &w, &h, &state, file, size);
  } else
    error = 1;
  lodepng_state_cleanup(&state);
  free(file);
  if (error) {
    free(rgba);
    return NULL;
  }
  uint32_t *pixels = malloc((size_t)w * h * sizeof *pixels);
  if (pixels)
    for (size_t i = 0; i < (size_t)w * h; i++) {
      const unsigned char *p = rgba + i * 4;
      pixels[i] = (uint32_t)p[3] << 24 | (uint32_t)p[0] << 16 |
                  (uint32_t)p[1] << 8 | p[2];
    }
  free(rgba);
  *width = (int)w;
  *height = (int)h;
  return pixels;
}
static uint32_t *relative_image(const char *kml, const char *name, int *w,
                                int *h) {
  if (!name)
    return NULL;
  char path[4096];
  const char *slash = strrchr(kml, '/'), *back = strrchr(kml, '\\');
  if (back && (!slash || back > slash))
    slash = back;
  size_t prefix = slash ? (size_t)(slash + 1 - kml) : 0;
  if (prefix + strlen(name) >= sizeof path)
    return NULL;
  memcpy(path, kml, prefix);
  strcpy(path + prefix, name);
  return read_png(path, w, h);
}
static void composite(np_app *a, const uint32_t *src, int w, int h, int ox,
                      int oy) {
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      if (x + ox < 0 || y + oy < 0 || x + ox >= a->width || y + oy >= a->height)
        continue;
      uint32_t s = src[y * w + x], *d = &a->base[(y + oy) * a->width + x + ox];
      unsigned sa = s >> 24, da = *d >> 24;
      unsigned alpha = sa * 255 + da * (255 - sa);
      if (!alpha) {
        *d = 0;
        continue;
      }
      uint32_t result = ((alpha + 127) / 255) << 24;
      for (unsigned shift = 0; shift < 24; shift += 8) {
        unsigned value = (((s >> shift) & 255) * sa * 255 +
                          ((*d >> shift) & 255) * da * (255 - sa) + alpha / 2) /
                         alpha;
        result |= value << shift;
      }
      *d = result;
    }
}
bool np_load_png_skin(np_app *a, const char *path) {
  kml_t *k = a->kml;
  a->base = relative_image(path, k->image_fn, &a->width, &a->height);
  if (!a->base)
    return false;
  if (np_kml_crops_canvas(k, a->width, a->height)) {
    /* 0.78/0.79 background block: the image may carry more (a Voyager's
       segment chart sits beside its face); the calculator is the top-left
       size-by-size part. */
    int cw = k->background_size.width, ch = k->background_size.height;
    uint32_t *crop = malloc((size_t)cw * ch * 4);
    if (!crop)
      return false;
    for (int y = 0; y < ch; y++)
      memcpy(crop + (size_t)y * cw, a->base + (size_t)y * a->width, (size_t)cw * 4);
    free(a->base);
    a->base = crop;
    a->width = cw;
    a->height = ch;
  }
  int w, h;
  uint32_t *layer;
  if (k->default_overlay_image_fn) {
    layer = relative_image(path, k->default_overlay_image_fn, &w, &h);
    if (!layer)
      return false;
    composite(a, layer, w, h, 0, 0);
    free(layer);
  }
  for (int i = 0; i < KML_MAX_BUTTON; i++)
    if (k->button[i] && k->button[i]->image_fn) {
      kml_button_t *b = k->button[i];
      layer = relative_image(path, b->image_fn, &w, &h);
      if (!layer)
        return false;
      if (!b->size.width)
        b->size.width = w;
      if (!b->size.height)
        b->size.height = h;
      composite(a, layer, w, h, b->offset.x, b->offset.y);
      free(layer);
    }
  if (k->matrix_cols > 0) {
    a->segments = NULL; a->sw = a->sh = 0; /* a dot matrix (the HP-75C): no segments */
  } else if (!k->segment_image_fn && np_kml_drawn_segments(k)) {
    a->segments = NULL; a->sw = a->sh = 0; /* drawn bars: no chart image */
  } else
  a->segments = relative_image(path, k->segment_image_fn, &a->sw, &a->sh);
  if (k->annunciator_image_fn)
    a->ann = relative_image(path, k->annunciator_image_fn, &a->aw, &a->ah);
  else {
    a->aw = k->display_size.width;
    a->ah = k->display_size.height;
    if (a->aw <= 0 || a->ah <= 0 || a->aw > 4096 || a->ah > 4096)
      return false;
    a->ann = calloc((size_t)a->aw * a->ah, sizeof(uint32_t));
    if (!a->ann)
      return false;
    for (int y = 0; y < a->ah; y++)
      for (int x = 0; x < a->aw; x++) {
        int sx = x + k->display_offset.x, sy = y + k->display_offset.y;
        if (sx >= 0 && sy >= 0 && sx < a->width && sy < a->height)
          a->ann[y * a->aw + x] = a->base[sy * a->width + sx];
      }
  }
  for (int i = 0; i < KML_MAX_SWITCH; i++)
    if (k->kswitch[i]) {
      kml_switch_t *sw = k->kswitch[i];
      for (int j = 0; j < KML_MAX_SWITCH_POSITION; j++)
        if (sw->position[j] && sw->position[j]->image_fn) {
          a->switch_images[i][j] =
              relative_image(path, sw->position[j]->image_fn,
                             &a->switch_width[i][j], &a->switch_height[i][j]);
          if (!a->switch_images[i][j])
            return false;
          if (sw->size.width < a->switch_width[i][j])
            sw->size.width = a->switch_width[i][j];
          if (sw->size.height < a->switch_height[i][j])
            sw->size.height = a->switch_height[i][j];
        }
    }
  if(k->orientation==KML_ORIENTATION_AUTO)
    k->orientation=a->width>=a->height?KML_ORIENTATION_HORIZONTAL:KML_ORIENTATION_VERTICAL;
  return (a->segments || k->matrix_cols > 0 || (!k->segment_image_fn && np_kml_drawn_segments(k))) && a->ann && np_paper_region_valid(k,a->width,a->height,true);
}
