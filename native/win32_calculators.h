/* SPDX-License-Identifier: GPL-2.0-or-later
 * Portable discovery/geometry policy used by the Win32 frontend and host tests.
 */
#ifndef NP_WIN32_CALCULATORS_H
#define NP_WIN32_CALCULATORS_H
#include "app.h"
#include "paper_render.h"
#include "faceplate_path.h"
#include "firmware.h"
#include "win32_model_title.h"
#include <dirent.h>
#include <stdio.h>
#include <libxml/parser.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <ctype.h>
#include <strings.h>
#define NP_KNOWN_MAX 256
typedef struct { char id[64],title[256],label[64],family[64],path[4096],pac[25],pac_variant[25],pac_title[64]; int pac_order, skin_order; long long pac_time; bool adaptive, rotates; kml_orientation_t orientation; } np_known_calculator;
typedef struct { unsigned count;bool overflow;np_known_calculator item[NP_KNOWN_MAX]; } np_known_calculators;
static inline void np_known_firmware_faces(const np_known_calculators *catalog, np_app *a) {
  for (unsigned i = 0; i < catalog->count; i++)
    if (!strcmp(catalog->item[i].id, a->kml->model))
      np_firmware_add_face(a, catalog->item[i].path);
}
static bool np_known_id(const char *id) {
  size_t n=strlen(id);if(!n || n>=64)return false;
  for(size_t i=0;i<n;i++)if(!((id[i]>='0'&&id[i]<='9')||(id[i]>='a'&&id[i]<='z')||
       (id[i]>='A'&&id[i]<='Z')||id[i]=='_'||id[i]=='-'))return false;
  return true;
}
static bool np_known_file(const char *path) {struct stat s;return !stat(path,&s)&&S_ISREG(s.st_mode);}
/* Choose Calculator: every model's faces, each found by its own folder, so
   a tree without the stock (bitmap) skins still lists every model (as of
   0.16). Per model: its adaptive face first, the default
   ("adaptive faces as the default skins"; one skin, portrait or landscape by
   window shape, 0.16), then the stock skin, then another skin of
   the model (<model>-<skin>/<model>.kml, the later HP-35). kind orders them;
   among the other skins, versions come newest first
   (the HP-35's View > Variant menu lists Version 4, its default face,
   then Version 3, 2, 1; tools/prepare_models.py writes the same order into
   models.json, which the web's and Android's menus follow), then the rest
   by name. */
typedef enum { NP_KNOWN_ADAPTIVE, NP_KNOWN_STOCK, NP_KNOWN_SKIN } np_known_kind;
static np_known_kind np_known_kind_of(const np_known_calculator *c) {
  if(c->pac[0])return NP_KNOWN_SKIN;
  const char *end=strrchr(c->path,'/'),*start=end;
  if(!end)return NP_KNOWN_SKIN;
  while(start>c->path&&start[-1]!='/'&&start[-1]!='\\')start--;
  size_t n=(size_t)(end-start),m=strlen(c->id);
  if(n==m&&!strncmp(start,c->id,m))return NP_KNOWN_STOCK;
  if(n==m+9&&!strncmp(start,c->id,m)&&!strncmp(start+m,"-adaptive",9))return NP_KNOWN_ADAPTIVE;
  return NP_KNOWN_SKIN;
}
/* The skin of a <model>-<skin>/ folder: the name of the KML's directory,
   its part after "<model>-" (len characters, 0 for any other folder). */
static const char *np_known_skin_name(const np_known_calculator *c,size_t *len) {
  const char *end=strrchr(c->path,'/'),*start=end;
  *len=0;
  if(!end)return "";
  while(start>c->path&&start[-1]!='/'&&start[-1]!='\\')start--;
  size_t m=strlen(c->id);
  if((size_t)(end-start)>m&&!strncmp(start,c->id,m)&&start[m]=='-'){*len=(size_t)(end-start)-m-1;return start+m+1;}
  return "";
}
/* A skin named v<number> is that version (-1 for any other name); numbers
   past a billion count as a billion. */
static int np_known_version(const char *skin,size_t len) {
  if(len<2||*skin!='v')return -1;
  int n=0;
  for(size_t i=1;i<len;i++) {
    if(!isdigit((unsigned char)skin[i]))return -1;
    if(n<1000000000)n=n*10+(skin[i]-'0');
  }
  return n;
}
static int np_known_skin_compare(const np_known_calculator *x,const np_known_calculator *y) {
  /* The default face's variants keep the order the faces give them (faceplates/variants.txt,
     np_known_skin_orders): the HP-01's four finishes. Any other skin follows them. */
  if(!x->pac[0] && !y->pac[0] && (x->skin_order||y->skin_order)) {
    if(!x->skin_order||!y->skin_order)return x->skin_order?-1:1;
    if(x->skin_order!=y->skin_order)return x->skin_order<y->skin_order?-1:1;
  }
  size_t lx,ly;
  const char *sx=np_known_skin_name(x,&lx),*sy=np_known_skin_name(y,&ly);   /* set before their lengths are read */
  if(x->pac_variant[0] && y->pac_variant[0]) {
    int pack=strcmp(x->pac,y->pac);
    if(pack)return pack;
    /* A pac's variants keep its manifest's order (the HP-01's four finishes). */
    if(x->pac_order!=y->pac_order)return x->pac_order<y->pac_order?-1:1;
    sx=x->pac_variant;lx=strlen(sx);
    sy=y->pac_variant;ly=strlen(sy);
  }
  int vx=np_known_version(sx,lx),vy=np_known_version(sy,ly);
  if(vx>=0||vy>=0)return vx==vy?0:vx>vy?-1:1;
  return strcmp(x->path,y->path);
}
static int np_known_compare(const void *a,const void *b) {
  const np_known_calculator *x=a,*y=b;int c=strcmp(x->id,y->id);
  if(c)return c;
  if(!!x->pac[0]!=!!y->pac[0])return x->pac[0]?1:-1;
  if(!!x->pac_variant[0]!=!!y->pac_variant[0])return x->pac_variant[0]?1:-1;
  c=(int)np_known_kind_of(x)-(int)np_known_kind_of(y);
  return c?c:np_known_skin_compare(x,y);
}
static void np_known_menu_label(const np_known_calculator *item, char *label, size_t size) {
  if (item->family[0])
    snprintf(label, size, "%s%s (%s)", np_model_title_prefix(item->title), item->title, item->family);
  else
    snprintf(label, size, "%s%s", np_model_title_prefix(item->title), item->title);
}
/* The catalog used by Web and Android takes its family from the NCD root.
   Stop parsing at that element so discovery skips the ROM contents. */
typedef struct {
  xmlParserCtxtPtr parser;
  char *family;
  size_t size;
} np_known_family_reader;

static void np_known_family_root(void *ctx, const xmlChar *element, const xmlChar **attrs) {
  np_known_family_reader *reader = ctx;
  const xmlChar *platform = NULL, *arch = NULL;
  if (xmlStrEqual(element, BAD_CAST "calcdef")) {
    for (const xmlChar **a = attrs; a && *a; a += 2) {
      if (xmlStrEqual(a[0], BAD_CAST "platform")) platform = a[1];
      if (xmlStrEqual(a[0], BAD_CAST "arch")) arch = a[1];
    }
    const xmlChar *family = platform && *platform ? platform : arch;
    if (family && xmlStrlen(family) < (int)reader->size) {
      snprintf(reader->family, reader->size, "%s", (const char *)family);
      reader->family[0] = (char)toupper((unsigned char)reader->family[0]);
    }
  }
  xmlStopParser(reader->parser);
}

static void np_known_read_family(const char *rom, char *family, size_t size) {
  family[0] = 0;
  FILE *file = fopen(rom, "rb");
  if (!file) return;
  xmlSAXHandler sax = {.startElement = np_known_family_root};
  np_known_family_reader reader = {.family = family, .size = size};
  reader.parser = xmlCreatePushParserCtxt(&sax, &reader, NULL, 0, NULL);
  if (reader.parser) {
    xmlCtxtUseOptions(reader.parser, XML_PARSE_NONET);
    char chunk[4096];
    size_t length;
    while ((length = fread(chunk, 1, sizeof chunk, file)) &&
           xmlParseChunk(reader.parser, chunk, (int)length, 0) == 0) {}
    xmlFreeParserCtxt(reader.parser);
  }
  fclose(file);
}
/* Add the KML at path as a Choose Calculator entry for model id. */
static bool np_known_add(np_known_calculators *out,const char *id,const char *path,const char *rom) {
  char error[256];np_skin_info info;
  if(!np_known_file(path)||!np_known_file(rom)||!np_skin_preflight(path,&info,error,sizeof error)||strcmp(info.model,id))return false;
  kml_t *k=read_kml_file((char *)path);if(!k)return false;
  if(out->count==NP_KNOWN_MAX){out->overflow=true;free_kml(k);return false;}
  np_known_calculator *item=&out->item[out->count++];strcpy(item->id,id);snprintf(item->path,sizeof item->path,"%s",path);
  snprintf(item->title,sizeof item->title,"%s",k->title&&*k->title?k->title:id);
  item->pac[0]=item->pac_variant[0]=item->pac_title[0]=0;item->pac_order=0;item->skin_order=0;item->pac_time=0;item->adaptive=info.adaptive;item->rotates=info.follows_rotation;item->orientation=info.orientation;
  np_known_read_family(rom,item->family,sizeof item->family);
  snprintf(item->label,sizeof item->label,"%s",k->label?k->label:"");free_kml(k);
  return true;
}
/* folder/<model>.kml with folder/<model>.ncd, as model's entry. */
static bool np_known_try(np_known_calculators *out,const char *root,const char *folder,const char *model) {
  char path[4096],rom[4096];
  int n=snprintf(path,sizeof path,"%s/%s/%s.kml",root,folder,model);
  int m=snprintf(rom,sizeof rom,"%s/%s/%s.ncd",root,folder,model);
  if(n<=0||n>=(int)sizeof path||m<=0||m>=(int)sizeof rom)return false;
  np_faceplate_rom(path,model,rom,sizeof rom);
  return np_known_add(out,model,path,rom);
}
/* root/variants.txt (tools/runtime_layout.py): one line per model with appearance variants, the model
   then its variants in their menu order, as models.json lists them for the web and Android. Each
   built-in skin it names gets its place (skin_order, from 1); a tree without the file keeps the
   order by name. */
static void np_known_skin_orders(const char *root,np_known_calculators *out) {
  char path[4096],line[1024];
  if(snprintf(path,sizeof path,"%s/variants.txt",root)>=(int)sizeof path)return;
  FILE *file=fopen(path,"r");
  if(!file)return;
  while(fgets(line,sizeof line,file)) {
    char *word[64];int words=0;
    for(char *p=line;*p&&words<64;) {
      while(*p&&isspace((unsigned char)*p))p++;
      if(!*p)break;
      word[words++]=p;
      while(*p&&!isspace((unsigned char)*p))p++;
      if(*p)*p++=0;
    }
    if(words<2||!np_known_id(word[0]))continue;
    const char *model=word[0];
    for(int order=1;order<words;order++) {
      const char *variant=word[order];
      for(unsigned i=0;i<out->count;i++) {
        np_known_calculator *item=&out->item[i];size_t len;
        const char *skin=np_known_skin_name(item,&len);
        if(!item->pac[0]&&!strcmp(item->id,model)&&len==strlen(variant)&&!strncmp(skin,variant,len))
          item->skin_order=order;
      }
    }
  }
  fclose(file);
}
static void np_known_scan(const char *root,np_known_calculators *out) {
  memset(out,0,sizeof *out);DIR *dir=opendir(root);if(!dir)return;
  struct dirent *entry;
  while((entry=readdir(dir))&&!out->overflow) {
    const char *id=entry->d_name;if(!np_known_id(id))continue;
    size_t len=strlen(id);char model[64];
    /* An adaptive face (<id>-adaptive/<id>.kml) on its own: no stock skin
       needed beside it. */
    const char *suffix[]={"-adaptive"};
    bool adaptive=false;
    for(unsigned s=0;s<1&&!adaptive;s++) {
      size_t k=strlen(suffix[s]);
      if(len>k&&len-k<sizeof model&&!strcmp(id+len-k,suffix[s])) {
        memcpy(model,id,len-k);model[len-k]=0;adaptive=true;
        np_known_try(out,root,id,model);
      }
    }
    if(adaptive||np_known_try(out,root,id,id)||out->overflow)continue;
    /* Another skin of a model, staged as <model>-<skin>/<model>.kml with the
       model's ROM ("35-later", 2026-11-15): offered under the model,
       titled by its KML. Orientation variants are reached by rotating. */
    for(const char *dash=strchr(id,'-');dash;dash=strchr(dash+1,'-')) {
      const char *skin=dash+1;size_t n=(size_t)(dash-id);
      if(!strcmp(skin,"landscape")||!strcmp(skin,"portrait")||n>=sizeof model)continue;
      memcpy(model,id,n);model[n]=0;
      if(np_known_try(out,root,id,model))break;
    }
  }
  closedir(dir);
  np_known_skin_orders(root,out);
  qsort(out->item,out->count,sizeof out->item[0],np_known_compare);
}
#define NP_PAC_SKIN_NAME_SIZE 96
static void np_known_pac_skin_name(const np_known_calculator *item, char *name, size_t size) {
  snprintf(name, size, "%s-pac-%s%s%s", item->id, item->pac,
           item->pac_variant[0] ? "-" : "", item->pac_variant);
}

/* The entry whose folder is name exactly (case-insensitive): "15c" is
   calculators/15c/15c.kml, "15c-adaptive" its adaptive face. NULL when there
   is none. */
static const np_known_calculator *np_known_folder(const np_known_calculators *catalog,const char *name) {
  if(!catalog||!name||!*name)return NULL;
  size_t n=strlen(name);
  for(unsigned i=0;i<catalog->count;i++) {
    const np_known_calculator *item=&catalog->item[i];
    if(item->pac[0]){
      char pac_name[NP_PAC_SKIN_NAME_SIZE];
      np_known_pac_skin_name(item, pac_name, sizeof pac_name);
      if(!strcasecmp(pac_name,name))return item;
      if(item->pac_variant[0])continue; /* The shared folder names the base face. */
    }
    const char *path=catalog->item[i].path,*end=strrchr(path,'/'),*start=end;
    if(!end)continue;
    while(start>path&&start[-1]!='/'&&start[-1]!='\\')start--;
    if((size_t)(end-start)!=n)continue;
    bool same=true;
    for(size_t j=0;j<n&&same;j++)same=tolower((unsigned char)start[j])==tolower((unsigned char)name[j]);
    if(same)return &catalog->item[i];
  }
  return NULL;
}
/* A model's default face, for menus and anything naming a model:
   its adaptive face where there is one, else its first entry ("15c" ->
   15c-adaptive/15c.kml). Any other name is
   a folder ("15c-adaptive", "35-later"). NULL when neither. */
static const np_known_calculator *np_known_find(const np_known_calculators *catalog,const char *name) {
  if(!catalog||!name||!*name)return NULL;
  for(unsigned i=0;i<catalog->count;i++) {
    const char *id=catalog->item[i].id;size_t n=strlen(id);
    if(strlen(name)!=n)continue;
    bool same=true;
    for(size_t j=0;j<n&&same;j++)same=tolower((unsigned char)id[j])==tolower((unsigned char)name[j]);
    if(same)return &catalog->item[i];              /* sorted: the default first */
  }
  return np_known_folder(catalog,name);
}
/* A command-line calculator name. A model id opens its default face
   (the adaptive one, when the model has it). Any other name is a folder
   ("15c-adaptive", "15c-dmstyle"). "hp97" is accepted for "97". */
static const np_known_calculator *np_known_command_line(const np_known_calculators *catalog,const char *name) {
  if(!catalog||!name||!*name)return NULL;
  const np_known_calculator *found=np_known_find(catalog,name);
  if(found&&!strcasecmp(found->id,name))return found;
  const np_known_calculator *folder=np_known_folder(catalog,name);
  if(folder)return folder;
  if(found)return found;
  if((name[0]=='h'||name[0]=='H')&&(name[1]=='p'||name[1]=='P')) {
    const char *rest=name+2+(name[2]=='-'||name[2]=='_');
    return np_known_command_line(catalog,rest);
  }
  return NULL;
}
/* 0.16: the ROM (.ncd) shipped beside model's default face, for a
   skin that comes without one (File > Open of an old Nonpareil or upstream
   KML; np_open_rom). false when the model has no shipped calculator. */
static bool np_known_rom(const np_known_calculators *catalog,const char *model,char *rom,size_t size) {
  const np_known_calculator *item=model&&*model?np_known_find(catalog,model):NULL;
  if(!item||strcasecmp(item->id,model))return false;
  if(np_faceplate_rom(item->path,model,rom,size))return np_known_file(rom);
  char *dot;
  if(snprintf(rom,size,"%s",item->path)>=(int)size||!(dot=strrchr(rom,'.'))||(size_t)(dot-rom)+5>size)return false;
  strcpy(dot,".ncd");
  return np_known_file(rom);
}
/* Pac IDs namespace the variant name. The host calculator must already exist. */
static bool np_pac_id(const char *s) {
  return s && *s && strlen(s)<=24 && strspn(s,"abcdefghijklmnopqrstuvwxyz0123456789")==strlen(s);
}
/* Optional variants use another KML beside the base KML, so both can share
   face artwork and fonts. The KML supplies the Variant menu label. */
static void np_known_pac_variants(np_known_calculators *catalog, const xmlNode *face,
                                  const np_known_calculator *base, const char *rom) {
  const char *file = np_component(base->path, base->path + strlen(base->path));
  int order = 0;
  for (const xmlNode *v = face->children; v && !catalog->overflow; v = v->next) {
    if (!xmlStrEqual(v->name, BAD_CAST "variant")) continue;
    xmlChar *id = xmlGetProp(v, BAD_CAST "id");
    if (np_pac_id((const char *)id)) {
      char name[NP_PAC_SKIN_NAME_SIZE], path[4096];
      snprintf(name, sizeof name, "%s-pac-%s-%s", base->id, base->pac, (const char *)id);
      int n = snprintf(path, sizeof path, "%.*s%s-%s.kml", (int)(file - base->path),
                       base->path, base->id, (const char *)id);
      if (n > 0 && (size_t)n < sizeof path && !np_known_folder(catalog, name) &&
          np_known_add(catalog, base->id, path, rom)) {
        np_known_calculator *entry = &catalog->item[catalog->count - 1];
        snprintf(entry->pac, sizeof entry->pac, "%s", base->pac);
        snprintf(entry->pac_variant, sizeof entry->pac_variant, "%s", (const char *)id);
        entry->pac_order = ++order;
        entry->pac_time = base->pac_time;
      }
    }
    xmlFree(id);
  }
}

/* When a pac was last changed: the newest of its files, the manifest and each face's (its folders
   one level down); 0 when unknown. A release ZIP dates each file by its source's last change. */
static long long np_known_pac_mtime(const char *pac) {
  long long newest=0;
  DIR *dir=opendir(pac);
  if(!dir)return 0;
  struct dirent *d;
  while((d=readdir(dir))) {
    if(d->d_name[0]=='.')continue;
    char path[4096];struct stat st;
    if(snprintf(path,sizeof path,"%s/%s",pac,d->d_name)>=(int)sizeof path||stat(path,&st))continue;
    if(S_ISREG(st.st_mode)){if((long long)st.st_mtime>newest)newest=(long long)st.st_mtime;continue;}
    if(!S_ISDIR(st.st_mode))continue;
    DIR *face=opendir(path);
    if(!face)continue;
    struct dirent *f;
    while((f=readdir(face))) {
      char file[4096];struct stat fs;
      if(f->d_name[0]=='.'||snprintf(file,sizeof file,"%s/%s",path,f->d_name)>=(int)sizeof file||stat(file,&fs))continue;
      if(S_ISREG(fs.st_mode)&&(long long)fs.st_mtime>newest)newest=(long long)fs.st_mtime;
    }
    closedir(face);
  }
  closedir(dir);
  return newest;
}
/* The same pac can be found twice, as when Explorer's Extract All puts each download
   of a pac beside the last ("adaptive-faceplates-windows (2)"), and the old copy sorts first. The copy
   changed last is the one listed; an older copy found first is dropped (its faces and variants), so the
   menus follow the newest pac. A copy no newer than the one listed is ignored. */
static bool np_known_pac_newest(np_known_calculators *catalog,const char *id,long long when) {
  unsigned keep=0;bool listed=false;
  for(unsigned i=0;i<catalog->count;i++)
    if(!strcmp(catalog->item[i].pac,id)){listed=true;if(catalog->item[i].pac_time>=when)return false;}
  if(!listed)return true;
  for(unsigned i=0;i<catalog->count;i++)
    if(strcmp(catalog->item[i].pac,id))catalog->item[keep++]=catalog->item[i];
  catalog->count=keep;
  return true;
}

static void np_known_pacs(const char *root,np_known_calculators *catalog) {
  DIR *dir=opendir(root);
  if(!dir)return;
  struct dirent *d;
  while((d=readdir(dir))&&!catalog->overflow) {
    if(d->d_name[0]=='.')continue;
    char path[4096];
    char folder_path[4096];
    if(snprintf(folder_path,sizeof folder_path,"%s/%s",root,d->d_name)>=(int)sizeof folder_path)continue;
    if(snprintf(path,sizeof path,"%s/manifest.xml",folder_path)>=(int)sizeof path || !np_known_file(path))continue;
    xmlDoc *doc=xmlReadFile(path,NULL,XML_PARSE_NONET|XML_PARSE_NOERROR|XML_PARSE_NOWARNING);
    xmlNode *node=doc?xmlDocGetRootElement(doc):NULL;
    xmlChar *id=node?xmlGetProp(node,BAD_CAST "id"):NULL,*version=node?xmlGetProp(node,BAD_CAST "version"):NULL;
    if(node && !doc->intSubset && xmlStrEqual(node->name,BAD_CAST "faceplate-pac") &&
       np_pac_id((const char *)id) && (xmlStrEqual(id,BAD_CAST d->d_name) ||
       xmlStrEqual(id,BAD_CAST "classic") || xmlStrEqual(id,BAD_CAST "photo") || xmlStrEqual(id,BAD_CAST "basic")) &&
       xmlStrEqual(version,BAD_CAST "1") &&
       np_known_pac_newest(catalog,(const char *)id,np_known_pac_mtime(folder_path))) {
      long long when=np_known_pac_mtime(folder_path);
      for(xmlNode *f=node->children;f && !catalog->overflow;f=f->next) {
        if(!xmlStrEqual(f->name,BAD_CAST "face"))continue;
        xmlChar *model=xmlGetProp(f,BAD_CAST "model");
        if(np_pac_id((char *)model)) {
          char folder[64],rom[4096];
          snprintf(folder,sizeof folder,"%s-pac-%s",model,id);
          if(!np_known_folder(catalog,folder) && np_known_rom(catalog,(char *)model,rom,sizeof rom)) {
            int n=snprintf(path,sizeof path,"%s/%s/%s-%s/%s.kml",root,d->d_name,model,id,model);
            if(n<(int)sizeof path && np_known_add(catalog,(char *)model,path,rom)){
              np_known_calculator *entry=&catalog->item[catalog->count-1];
              snprintf(entry->pac,sizeof entry->pac,"%s",id);
              entry->pac_time=when;
              xmlChar *title=xmlGetProp(node,BAD_CAST "title");
              if(title && *title)snprintf(entry->pac_title,sizeof entry->pac_title,"%s",title);
              xmlFree(title);
              np_known_pac_variants(catalog, f, entry, rom);
            }
          }
        }
        xmlFree(model);
      }
    }
    xmlFree(id);xmlFree(version);xmlFreeDoc(doc);
  }
  closedir(dir);
  qsort(catalog->item,catalog->count,sizeof catalog->item[0],np_known_compare);
}
/* Try the canonical and the two generated sibling skins, and the adaptive
   face (a tree without stock skins). Never change machines. */
static bool np_known_pair(const char *root,const char *model,kml_orientation_t current,char *path,size_t size) {
  if(!np_known_id(model))return false;
  const char *suffix[]={"","-landscape","-portrait","-adaptive"};
  for(unsigned i=0;i<4;i++) {
    int n=snprintf(path,size,"%s/%s%s/%s.kml",root,model,suffix[i],model);
    if(n<0 || (size_t)n>=size)continue;
    np_skin_info info;char error[256];
    if(np_known_file(path) && np_skin_preflight(path,&info,error,sizeof error) &&
       !strcmp(info.model,model) && info.orientation!=current)return true;
  }
  if(size)*path=0;return false;
}
/* Recovery autosaves are "<16 hex>-<process id>-<model>.nst" (see
   autosave_path in win32_settings_ui.h). The shell's pre-restore copies add
   "-before-restore-..." and are never resume candidates. */
static bool np_autosave_for_model(const char *name,const char *model) {
  if(!name||!model||!np_known_id(model)||strstr(name,"-before-restore-"))return false;
  for(int i=0;i<16;i++)if(!isxdigit((unsigned char)name[i]))return false;
  const char *p=name+16;if(*p++!='-'||!isdigit((unsigned char)*p))return false;
  while(isdigit((unsigned char)*p))p++;
  if(*p++!='-')return false;
  size_t n=strlen(model);
  return !strncmp(p,model,n)&&!strcmp(p+n,".nst");
}
static bool np_point_rect(int x,int y,int left,int top,int width,int height) {
  return width>0&&height>0&&x>=left&&y>=top&&(int64_t)x<((int64_t)left+width)&&(int64_t)y<((int64_t)top+height);
}
static bool np_skin_control(const kml_t *k,int x,int y) {
  for(unsigned i=0;i<KML_MAX_BUTTON;i++) {const kml_button_t *b=k->button[i];
    if(b&&!b->virtual&&np_point_rect(x,y,b->offset.x,b->offset.y,b->size.width,b->size.height))return true;
  }
  for(unsigned i=0;i<KML_MAX_SWITCH;i++) {const kml_switch_t *s=k->kswitch[i];
    if(!s)continue;
    if(np_point_rect(x,y,s->offset.x,s->offset.y,s->size.width,s->size.height))return true;
    for(int p=0;p<KML_MAX_SWITCH_POSITION;++p)
      if(s->has_label[p]&&np_point_rect(x,y,s->label_offset[p].x,s->label_offset[p].y,
                                      s->label_size[p].width,s->label_size[p].height))return true;
  }
  return false;
}
/* 0.16: the pointer is a hand over a key or a switch, the arrow
   elsewhere. (cx, cy) a client point, the face drawn in the content rect
   (left, top)-(right, bottom) (letterboxed, any stretch, bitmap or adaptive);
   the core's hit test (np_control_at) decides. The letterbox and the back
   faceplate are never a key. */
static bool np_cursor_hand(np_app *a,int cx,int cy,int left,int top,int right,int bottom,bool back) {
  if(!a||!a->kml||back||right<=left||bottom<=top||cx<left||cx>=right||cy<top||cy>=bottom||a->width<=0||a->height<=0)return false;
  int x=(int)((int64_t)(cx-left)*a->width/(right-left)),y=(int)((int64_t)(cy-top)*a->height/(bottom-top));
  return np_hover_control_at(a,x,y) || np_printed_paper_at(a,x,y);
}
static bool np_skin_drag(const kml_t *k,int x,int y) {
  return np_point_rect(x,y,k->display_offset.x,k->display_offset.y,k->display_size.width,k->display_size.height)&&!np_skin_control(k,x,y);
}
#endif
