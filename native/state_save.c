/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "platform.h"
#include "app.h"
#include "card_slot.h"
#include "atomic_file.h"
#include "hp41_dump.h"
#include "overlay.h"
#include "dm41.h"
#include "mod1_file.h"
#include <libxml/xmlIO.h>
#include <libxml/entities.h>
#include <libxml/xmlstring.h>
#include <libxml/chvalid.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include "panamatik.h"
#include "arch.h"
#include "proc_woodstock_ext_flags.h"   /* before proc_nut.h, which defines EXT_FLAG_SIZE for itself */
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_nut.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#ifndef O_BINARY
#define O_BINARY 0
#endif
/* The XML tree is streamed into the same atomic temporary file used by
   other exports. A failed write/flush/close never replaces the previous file. */
bool np_atomic_begin(atomic_file *file, const char *path) {
  memset(file,0,sizeof *file);
  static unsigned serial;
  for(unsigned attempt=0;attempt<32;attempt++) {
    int n=snprintf(file->temporary,sizeof file->temporary,"%s.np-save-%lu-%u",
                   path,(unsigned long)getpid(),++serial);
    if(n<0 || (size_t)n>=sizeof file->temporary)return false;
    file->fd=open(file->temporary,O_WRONLY|O_CREAT|O_EXCL|O_BINARY,0600);
    if(file->fd>=0) {
      file->stream=fdopen(file->fd,"wb");
      if(file->stream)return true;
      close(file->fd);remove(file->temporary);return false;
    }
    if(errno!=EEXIST)return false;
  }
  return false;
}
bool np_atomic_finish(atomic_file *file,const char *path,bool ok) {
  ok=ok && !file->write_error && !ferror(file->stream);
  if(fflush(file->stream))ok=false;
#ifdef _WIN32
  if(ok && _commit(file->fd))ok=false;
#else
  if(ok && fsync(file->fd))ok=false;
#endif
  if(fclose(file->stream))ok=false;
  file->stream=NULL;
  if(ok) {
#ifdef _WIN32
    ok=MoveFileExA(file->temporary,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
    ok=rename(file->temporary,path)==0;
#endif
  }
  if(!ok)remove(file->temporary);
  return ok;
}
bool np_write_file_atomic(const char *path,const void *bytes,size_t length) {
  if(!path || !*path || (!bytes && length))return false;
  atomic_file file;
  if(!np_atomic_begin(&file,path))return false;
  bool ok=!length || fwrite(bytes,1,length,file.stream)==length;
  return np_atomic_finish(&file,path,ok);
}
static int xml_write(void *context,const char *bytes,int length) {
  atomic_file *file=context;
  if(!length)return 0;
  if(length<0 || fwrite(bytes,1,(size_t)length,file->stream)!=(size_t)length) {
    file->write_error=true;return -1;
  }
  return length;
}
/* This format has attributes and nested elements only, with a maximum
   depth of four. Keep the structural stack bounded and use libxml's output
   buffering and dynamic-value escaping without per-element allocations. */
#define STATE_XML_DEPTH 8
typedef struct {
  xmlOutputBufferPtr output;
  bool ok, pending;
  unsigned depth;
  const char *element[STATE_XML_DEPTH];
} writer;
static void put(writer *w,const char *text,size_t length) {
  if(w->ok && (length>INT_MAX || xmlOutputBufferWrite(w->output,(int)length,text)<0))w->ok=false;
}
static void text(writer *w,const char *value) {put(w,value,strlen(value));}
static void indent(writer *w,unsigned depth) {put(w,"                ",2*depth);}
static void start(writer *w,const char *name) {
  if(!w->ok)return;
  if(w->depth==STATE_XML_DEPTH){w->ok=false;return;}
  if(w->pending)text(w,">\n");
  indent(w,w->depth);text(w,"<");text(w,name);
  w->element[w->depth++]=name;w->pending=true;
}
static void end(writer *w) {
  if(!w->ok)return;
  if(!w->depth){w->ok=false;return;}
  if(w->pending)text(w,"/>\n");
  else {indent(w,w->depth-1);text(w,"</");text(w,w->element[w->depth-1]);text(w,">\n");}
  w->depth--;w->pending=false;
}
/* Element/attribute names are fixed schema literals. This helper is only
   used directly for locally formatted ASCII numbers; arbitrary values go
   through prop(), including UTF-8 validation and attribute escaping. */
static void numeric_prop(writer *w,const char *key,const char *value) {
  if(!w->ok)return;
  if(!w->pending){w->ok=false;return;}
  text(w," ");text(w,key);text(w,"=\"");text(w,value);text(w,"\"");
}
static void prop(writer *w,const char *key,const char *value) {
  if(!w->ok)return;
  if(!w->pending || !value){w->ok=false;return;}
  size_t remaining=strlen(value);
  for(const unsigned char *p=(const unsigned char *)value;remaining;) {
    /* Older system libxml versions decode overlong UTF-8 sequences.
       Require a canonical lead/length in addition to XML character validity. */
    int bytes=*p<0x80?1:*p>=0xc2&&*p<=0xdf?2:*p>=0xe0&&*p<=0xef?3:*p>=0xf0&&*p<=0xf4?4:0;
    if(!bytes || remaining<(unsigned)bytes){w->ok=false;return;}
    int length=bytes;
    int code=xmlGetUTF8Char(p,&length);
    if(code<0 || length!=bytes || !xmlIsChar(code) ||
       (bytes==3 && code<0x800) || (bytes==4 && code<0x10000)){w->ok=false;return;}
    p+=length;remaining-=(unsigned)length;
  }
  xmlChar *escaped=xmlEncodeSpecialChars(NULL,BAD_CAST value);
  if(!escaped){w->ok=false;return;}
  text(w," ");text(w,key);text(w,"=\"");
  /* Literal attribute whitespace would normalize to spaces on parsing.
     Preserve it with references even when libxml leaves it unescaped. */
  const char *begin=(const char *)escaped,*p=begin;
  for(;*p;p++)if(*p=='\t' || *p=='\n' || *p=='\r') {
    put(w,begin,(size_t)(p-begin));
    text(w,*p=='\t'?"&#9;":*p=='\n'?"&#10;":"&#13;");begin=p+1;
  }
  put(w,begin,(size_t)(p-begin));text(w,"\"");xmlFree(escaped);
}
/* RAM snapshots contain tens of thousands of numeric-only leaf records.
   Format each in one bounded buffer; no user-controlled text bypasses prop. */
static void location(writer *w,bool banked,unsigned bank,unsigned address,uint64_t value) {
  if(!w->ok)return;
  if(!w->depth || w->depth>=STATE_XML_DEPTH){w->ok=false;return;}
  if(w->pending){text(w,">\n");w->pending=false;}
  char line[128];
  int length=banked?
    snprintf(line,sizeof line,"%*s<loc bank=\"%u\" addr=\"%x\" data=\"%llx\"/>\n",
             (int)(2*w->depth),"",bank,address,(unsigned long long)value):
    snprintf(line,sizeof line,"%*s<loc addr=\"%x\" data=\"%llx\"/>\n",
             (int)(2*w->depth),"",address,(unsigned long long)value);
  if(length<0 || (size_t)length>=sizeof line){w->ok=false;return;}
  put(w,line,(size_t)length);
}
/* MOD title fields contain Latin-1 bytes, whereas XML attributes are UTF-8.
   Keep filesystem paths on their existing UTF-8 path; only human-readable MOD
   metadata needs this conversion. Replace XML-forbidden control characters. */
char *np_state_module_title(const char *value) {
  size_t length = strlen(value);
  char *utf8 = malloc(length * 3 + 1);
  if (!utf8) return NULL;
  char *p = utf8;
  for (size_t i = 0; i < length; i++) {
    unsigned c = (unsigned char)value[i];
    if (c < 32 && c != 9 && c != 10 && c != 13) {
      *p++ = (char)0xef; *p++ = (char)0xbf; *p++ = (char)0xbd;
    } else if (c < 128) *p++ = (char)c;
    else { *p++ = (char)(0xc0 | (c >> 6)); *p++ = (char)(0x80 | (c & 63)); }
  }
  *p = 0;
  return utf8;
}
static void hex(writer *w, const char *key, uint64_t value) {
  char text[24];
  snprintf(text, sizeof text, "%llx", (unsigned long long)value);
  numeric_prop(w,key,text);
}
static void decimal(writer *w, const char *key, unsigned value) {
  char text[24];
  snprintf(text, sizeof text, "%u", value);
  numeric_prop(w,key,text);
}
static bool anything_held(const np_app *a) {
  return !np_inputs_idle(a) || np_paper_button_held(a) || a->slide.sw >= 0;
}
/* A register of the processor as it is with every key and the paper button let go, for a save that leaves them down.
   A key code that waits to be read stays, as after a release: the HP-10's key_flag and the HP-41's key_down mean that. */
static uint64_t let_go(const np_app *a, sim_t *sim, chip_t *c, const char *name, uint64_t value) {
#ifndef NP_LITE_CORE
  /* Like the scan buffer, the wand's data-ready line is transient. */
  if (!strcmp(name, "ext_flag") && c == sim_get_next_chip(sim, NULL) && sim_wand_present(sim))
    value &= ~((uint64_t)1 << EF_WAND_DATA_AVAIL);
#endif
  if (!a || c != sim_get_next_chip(sim, NULL)) return value;
  int arch = calcdef_get_arch(sim_get_calcdef(sim));
  bool key = !np_inputs_idle(a);
  int platform = calcdef_get_platform(sim_get_calcdef(sim));
  if (key && !strcmp(name, "held_keys")) return 0;
  if (platform == PLATFORM_COCONUT || platform == PLATFORM_KISS) key = false;
  if (key && (!strcmp(name, "key_down") || !strcmp(name, "key_flag"))) return 0;
  if (key && arch == ARCH_NUT && !strcmp(name, "kb_state") && value == KB_PRESSED) return KB_RELEASED;
  if (key && arch == ARCH_CRICKET && !strcmp(name, "s")) {   /* its first ROM reads the key there */
    uint64_t patent = 0;
    int reg = sim_find_register(sim, c, "patent_rom");
    if (reg >= 0 && sim_read_register(sim, c, reg, 0, &patent) && patent) return value & ~(uint64_t)1;
  }
  if (a->paper_button_requested && arch == ARCH_WOODSTOCK && !strcmp(name, "ext_flag"))
    return value & ~((uint64_t)1 << EXT_FLAG_ACT_F1);
  return value;
}
static void chips(writer *w, sim_t *sim, const np_app *app,
                  plugin_module_t *module) {
  for (chip_t *c = sim_get_next_chip(sim, NULL); c && w->ok;
       c = sim_get_next_chip(sim, c)) {
    if (chip_get_module(c) != module)
      continue;
    const chip_info_t *info = sim_get_chip_info(sim, c);
    if (!info) {
      w->ok = false;
      return;
    }
    start(w,"chip");
    prop(w,"name",info->name);
    int first = 0;
    if (info->multiple) {
      uint64_t address = 0;
      if (!sim_read_register(sim, c, 0, 0, &address)) {
        w->ok = false;
        return;
      }
      hex(w,"addr",address);
      first = 1;
    }
    start(w,"registers");
    for (int r = first; r < sim_get_reg_count(sim, c) && w->ok; r++) {
      const reg_info_t *reg = sim_get_register_info(sim, c, r);
      if (!reg) {
        w->ok = false;
        return;
      }
      for (int i = 0; i < reg->array_element_count && w->ok; i++) {
        uint64_t value = 0;
        if (!sim_read_register(sim, c, r, i, &value)) {
          w->ok = false;
          return;
        }
        /* Panamatik's board flash: only what differs from the factory image. */
        if (info->type == CHIP_PANAMATIK && np_lp_factory_value(sim, c, r, i, value))
          continue;
        /* Only a wrap with an interrupt still pending needs this extra
           register. Ordinary HP-75 states keep their original register set. */
        if (info->type == CHIP_CAPRICORN_CPU && !value && !strcmp(reg->name, "timer_due"))
          continue;
        start(w,"reg");
        prop(w,"name",reg->name);
        if (reg->array_element_count > 1)
          hex(w,"index",i);
        hex(w,"data",let_go(app,sim,c,reg->name,value));
        end(w);
      }
    }
    end(w);end(w);
  }
}
static void rom(writer *w,sim_t *sim,plugin_module_t *module) {
  unsigned size=sim_get_rom_page_size(sim);
  if(!size){w->ok=false;return;}
  for(unsigned origin=0;origin<255 && w->ok;origin++) {
    unsigned bank,page;bool ram,enable;
    if(!sim_module_page_info(sim,module,origin,&bank,&page,&ram,&enable) || !ram)continue;
    start(w,"memory");prop(w,"as","rom");decimal(w,"bank",bank);
    hex(w,"addr",page*size);decimal(w,"write_enable",enable);decimal(w,"source_page",origin);
    for(unsigned offset=0;offset<size && w->ok;offset++) {
      rom_word_t value;
      if(!sim_module_page_read(sim,module,origin,offset,&value)){w->ok=false;break;}
      location(w,true,bank,page*size+offset,value);
    }
    end(w);
  }
}
static bool save_state(sim_t *sim, const char *path, const np_app *app);

bool np_state_save(np_app *a, const char *path) {
  if (!a || !path || !*path)
    return false;
  np_release(a);
  return save_state(a->sim, path, a);
}

bool np_state_save_held(np_app *a, const char *path) {
  return a && a->sim && save_state(a->sim, path, a);
}

bool np_state_save_free(np_app *a, uint64_t now) {
  if (!a || !a->sim || a->card_busy) return false;
  bool waits = anything_held(a);
  if (waits && !a->save_waits) a->save_waits_from = now;
  a->save_waits = waits;
  return !waits || now - a->save_waits_from >= NP_SAVE_HELD_MS;
}

bool np_state_save_auto(np_app *a, const char *path) {
  if (!a || !a->sim || a->card_busy) return false;
  a->save_waits = false;
  return anything_held(a) ? np_state_save_held(a, path) : np_state_save(a, path);
}

bool np_state_save_sim(sim_t *sim, const char *path) {
  return save_state(sim, path, NULL);
}

static bool save_state(sim_t *sim, const char *path, const np_app *app) {
  if (!sim || !path || !*path)
    return false;
  sim_event(sim, NULL, event_save_starting, 0, 0, NULL);
  atomic_file file;
  if(!np_atomic_begin(&file,path)) {
    sim_event(sim,NULL,event_save_completed,0,0,NULL);return false;
  }
  writer w={.output=xmlOutputBufferCreateIO(xml_write,NULL,&file,NULL)};
  w.ok=w.output!=NULL;
  text(&w,"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n");
  start(&w,"state");prop(&w,"version","1.0");prop(&w,"ncd",sim_get_ncd_fn(sim));
  int xmem = np_hp41_xmem_count(sim);
  if (xmem > 0)
    decimal(&w,"hp41_xmem",(unsigned)xmem);
  /* Module RAM is port-addressed. */
  int platform = calcdef_get_platform(sim_get_calcdef(sim));
  if (platform == PLATFORM_COCONUT)
    prop(&w,"hp41_ram","port");
  if (app && app->face && (platform == PLATFORM_COCONUT || platform == PLATFORM_KANGAROO)) {
    const char *id = np_overlay_state_id(app), *source = np_overlay_state_text(app);
    if (id) prop(&w,"overlay",id);
    if (source) prop(&w,"overlay_text",source);
  }
  /* DISP's views on the DM Style HP-41CX, also kept while another face is open. */
  if (app && platform == PLATFORM_COCONUT) {
    unsigned views = app->dm41 ? np_dm41_views(app->dm41) : app->dm41_views;
    if (views)
      decimal(&w,"dm41_views",views);
  }
  start(&w,"ui");
  for (unsigned i = 0; i < KML_MAX_SWITCH && w.ok; i++) {
    uint8_t pos;
    if (sim_get_switch(sim, i, &pos)) {
      start(&w,"switch");
      hex(&w,"number",i);
      hex(&w,"position",pos);end(&w);
    }
  }
  end(&w);
  for (int shown = 0; shown < 2 && app; shown++) {   /* the reader's card, then the shown one (548c) */
    if (shown ? !*app->shown.id : !app->card) continue;
    xmlBufferPtr slot = shown ? np_card_shown_xml(app) : np_card_slot_xml(app, true);
    if (!slot) w.ok = false;
    else {
      indent(&w,1);
      put(&w,(const char *)xmlBufferContent(slot),xmlBufferLength(slot));
      text(&w,"\n");
      xmlBufferFree(slot);
    }
  }
  if (app && app->listing_notes && app->listing_notes->children) {
    xmlBufferPtr notes = xmlBufferCreate();
    if (!notes || xmlNodeDump(notes, NULL, app->listing_notes, 0, 0) < 0)
      w.ok = false;
    else {
      indent(&w, 1);
      put(&w, (const char *)xmlBufferContent(notes), xmlBufferLength(notes));
      text(&w, "\n");
    }
    if (notes) xmlBufferFree(notes);
  }
  chips(&w,sim,app,NULL);
  for (plugin_module_t *m = sim_get_next_module(sim, NULL); m && w.ok;
       m = sim_get_next_module(sim, m)) {
    start(&w,"module");
    decimal(&w,"port",plugin_module_get_port(m));
    char *title = np_state_module_title(plugin_module_get_name(m));
    if (!title) { w.ok = false; break; }
    prop(&w,"name",title);
    free(title);
    prop(&w,"sha256",plugin_module_get_digest(m));
    prop(&w,"path",plugin_module_get_path(m));
    if(plugin_module_get_hardware(m)==HARDWARE_WWRAMBOX)
      decimal(&w,"rambox_bank",plugin_module_get_rambox_bank(m));
    chips(&w,sim,app,m);
    rom(&w,sim,m);end(&w);
  }
  start(&w,"memory");prop(&w,"as","ram");
  for (unsigned address = 0;
       address < (unsigned)sim_get_max_ram_addr(sim) && w.ok; address++) {
    uint64_t value = 0;
    if (!sim_read_snapshot_ram(sim, address, &value))
      continue;
    location(&w,false,0,address,value);
  }
  end(&w);
  if (w.ok && (sim_breakpoint_count(sim) > 0 || !sim_breakpoints_enabled(sim))) {
    start(&w,"breakpoints");
    decimal(&w,"enabled",sim_breakpoints_enabled(sim)?1:0);
    for (int i = 0; i < sim_breakpoint_count(sim) && w.ok; i++) {
      addr_t address;
      int bank;
      bool enabled;
      if (!sim_breakpoint_get(sim, i, &address, &bank, &enabled)) {
        w.ok = false;
        break;
      }
      start(&w,"bp");
      hex(&w,"addr",address);
      char bank_text[8];
      snprintf(bank_text, sizeof bank_text, "%d", bank);
      prop(&w,"bank",bank_text);
      decimal(&w,"enabled",enabled?1:0);end(&w);
    }
    end(&w);
  }
  end(&w);
  if(w.depth)w.ok=false;
  if(w.output && xmlOutputBufferClose(w.output)<0)w.ok=false; /* flushes buffer, not FILE */
  bool ok=np_atomic_finish(&file,path,w.ok);
  sim_event(sim,NULL,event_save_completed,0,0,NULL);
  return ok;
}
