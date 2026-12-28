/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_WIN32_SETTINGS_H
#define NP_WIN32_SETTINGS_H
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <errno.h>
#include <string.h>
enum {
  NP_WS_TOP=1u, NP_WS_FOLLOWS_MOUSE=2u, NP_WS_SINGLE=4u,
  NP_WS_AUTOSAVE=8u, NP_WS_EXIT_SAVE=16u,
  NP_WS_TITLE=32u, NP_WS_MENU=64u,
  /* 128 and 8192 are unused: they belonged to settings retired in 0.66 and 0.17. */
  /* Choose Calculator, Recent Calculators and a model's latest saved state: neither bit = ask,
     KNOWN_RESUME = always resume, KNOWN_FRESH = always start fresh. */
  NP_WS_KNOWN_RESUME=256u, NP_WS_KNOWN_FRESH=512u,
  /* Inverted so existing settings files keep the default: original card art ON. */
  NP_WS_TEXT_CARDS=1024u, /* accepted in older settings files */
  /* A launch for a calculator already open in another window
     activates that window instead of starting a second one. */
  NP_WS_SINGLE_MODEL=2048u,
  /* Keyboard map: set = Alphabetic, clear = Semantic (keyboard-mapping.md). */
  NP_WS_ALPHA_KEYS=4096u,
  /* Printer paper style: the HP printer font (smooth) is
     the default on the built-in printers; this bit records that the user
     chose the dot matrix (ROM patterns) instead. np_ws_paper_font() is its
     only reader. */
  NP_WS_PAPER_DOTS=16384u,
  /* The HP printer font chosen for the HP-41's thermal
     82143A, where it is an option and off by default (clear). Its own bit,
     so a record from before it loads with the font off there, and the
     built-in printers' style above is untouched. np_ws_paper_font_41() is
     its only reader. */
  NP_WS_PAPER_FONT_41=32768u, NP_WS_BLUE_PRINT=65536u,
  /* 1x during key presses and PSE is permanent; the
     two option bits (131072, 262144) are gone. */
  NP_WS_BEEP_DISABLED=524288u, /* clear in older settings files */
  /* A start without a calculator or file opens the calculator closed last. */
  NP_WS_REOPEN=1048576u, /* clear in older settings files */
  NP_WS_FLAGS=(131071u&~(128u|8192u))|NP_WS_BEEP_DISABLED|NP_WS_REOPEN
};
/* The Printer paper style a record selects: for the built-in printers the
   HP printer font, unless the dot matrix was chosen explicitly; for the
   HP-41's 82143A the font only if it was chosen explicitly. */
static inline bool np_ws_paper_font(uint32_t flags) { return !(flags&NP_WS_PAPER_DOTS); }
static inline bool np_ws_paper_font_41(uint32_t flags) { return (flags&NP_WS_PAPER_FONT_41)!=0; }
enum { NP_WS_LANCZOS, NP_WS_HALFTONE, NP_WS_NEAREST };
/* Settings > Smooth scaling, by the values above. */
static const char *const np_ws_scaling_labels[] = {"Lanczos", "Halftone", "Nearest neighbor"};
/* Settings check boxes, in dialog order (General, then Style): the flag and
   the label shown. Labels are plain words in title case, never the INI-style
   key names. */
typedef struct { unsigned bit; const char *label; } np_ws_option;
static const np_ws_option np_ws_options[]={
  {NP_WS_TOP,"Always On Top"},
  {NP_WS_FOLLOWS_MOUSE,"Activation Follows Mouse (this window only)"},
  {NP_WS_SINGLE,"Single Instance (takes effect at next launch)"},
  {NP_WS_SINGLE_MODEL,"Single Instance per Calculator (one window for each model)"},
  {NP_WS_AUTOSAVE,"Auto Save Files (every 60 seconds and before switching)"},
  {NP_WS_EXIT_SAVE,"Auto Save On Exit"},
  {NP_WS_REOPEN,"Reopen Last Calculator On Start"},
  {NP_WS_TITLE,"Show Title Bar"},
  {NP_WS_MENU,"Show Menu Bar"}};
enum { NP_WS_GENERAL_OPTIONS=7, NP_WS_OPTION_COUNT=sizeof np_ws_options/sizeof np_ws_options[0] };
/* Fixed-width versioned record, published in one atomic file replacement. */
typedef struct { uint32_t magic,version,flags,dialect,checksum,scaling; } np_window_settings;
static uint32_t np_ws_checksum(const np_window_settings *s) {
  return s->magic ^ (s->version*16777619u) ^ (s->flags*65537u) ^ (s->dialect*257u) ^ (s->scaling*8191u);
}
/* Without a settings file. A file, which Settings writes whole, holds every switch as it was then: Auto Save On Exit,
   on here since 1.1, stays off in one of 1.0 that has it off. */
static np_window_settings np_ws_defaults(void) {
  np_window_settings s={0x4e505753u,2,NP_WS_EXIT_SAVE|NP_WS_TITLE|NP_WS_MENU,0,0,NP_WS_LANCZOS};
  s.checksum=np_ws_checksum(&s);return s;
}
static bool np_ws_valid(const np_window_settings *s) {
  return s->magic==0x4e505753u && s->version==2 && !(s->flags&~NP_WS_FLAGS) &&
    !((s->flags&NP_WS_KNOWN_RESUME)&&(s->flags&NP_WS_KNOWN_FRESH)) &&
    s->dialect<4 && s->scaling<=NP_WS_NEAREST && s->checksum==np_ws_checksum(s);
}
/* 0=missing, 1=valid, -1=unreadable/corrupt. Caller keeps defaults on failure. */
static int np_ws_read(const char *path,np_window_settings *out) {
  FILE *f=fopen(path,"rb");if(!f)return errno==ENOENT?0:-1;
  np_window_settings candidate={0};size_t n=fread(&candidate,1,sizeof candidate,f);
  bool tail=fgetc(f)==EOF&&!ferror(f);
  bool ok=tail&&n==sizeof candidate&&np_ws_valid(&candidate);
  if(fclose(f))ok=false;if(ok)*out=candidate;return ok?1:-1;
}
/* np_write_file_atomic is supplied by app.h, also used by host acceptance. */
static bool np_ws_write(const char *path,const np_window_settings *settings) {
  np_window_settings record=*settings;record.checksum=np_ws_checksum(&record);
  return np_ws_valid(&record) && np_write_file_atomic(path,&record,sizeof record);
}
#endif
