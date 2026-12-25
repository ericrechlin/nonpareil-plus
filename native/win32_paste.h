/* SPDX-License-Identifier: GPL-2.0-or-later
 * UI-thread, paced physical-key replay. Normal np_tick drives CPU progress;
 * this helper never advances, pauses or starts the simulator itself.
 */
#ifndef NP_WIN32_PASTE_H
#define NP_WIN32_PASTE_H
#include "display_value.h"
#include "display.h"
#include "mode_switch.h"
#include "register_rows.h" /* guarded owner of legacy platform.h */
#include <stdio.h>
#include <string.h>
typedef struct {
  np_paste_keys plan;
  uint64_t generation,phase_cycles,phase_time,last_cycles,started;
  size_t next,typed; /* the key, and the number in plan.typed, to come */
  bool active,down,gap;
  /* Pacing (set by np_wp_begin): minimum emulated cycles per key hold and
     per gap, and the wall-clock dwell after which a sleeping CPU (no cycle
     progress) counts as settled. */
  uint64_t hold_cycles,gap_cycles,dwell_ms;
  bool sleeps; /* Nut/Voyager: the CPU sleeps when the firmware is done */
  char reason[192];
} np_win_paste;
enum {NP_WP_IDLE,NP_WP_ACTIVE,NP_WP_COMPLETE,NP_WP_CANCELLED};
/* Longest a gap may wait for the firmware to finish a key (the old fixed gap
   was 1000 cycles; this keeps a margin above it before cancelling). */
#define NP_WP_SETTLE_CYCLES 4000u
static void np_wp_cancel(np_win_paste *p,np_app *a,const char *reason) {
  /* The owner cancels BEFORE freeing/reconfiguring its old simulator. If a
     defensive context check finds a replacement, never touch the stale pointer. */
  if(p->active&&p->down&&a&&a->sim==p->plan.sim)sim_key(a->sim,p->plan.keys[p->next-1],false);
  p->active=p->down=p->gap=false;
  snprintf(p->reason,sizeof p->reason,"%s",reason?reason:"");
}
static bool np_wp_begin(np_win_paste *p,np_app *a,const char *text,uint64_t generation,uint64_t now,char *error,size_t size) {
  if(p->active){if(error&&size)snprintf(error,size,"A paste is already in progress.");return false;}
  if(!a||a->pressed!=NP_NO_KEY||a->card_busy){if(error&&size)snprintf(error,size,"Release keys and finish the card transaction before pasting.");return false;}
  np_paste_keys candidate;
  if(!np_paste_plan(a,text,&candidate,error,size))return false;
  memset(p,0,sizeof *p);p->plan=candidate;p->generation=generation;p->started=p->phase_time=now;p->active=true;
  /* Pacing measured with tests/paste_exact.c --pace, all digits, point, sign
     and exponent at many moments. The LED calculators never sleep: from one
     key to the next they need up to 250 cycles, the HP-65 up to 350, and get
     twice that; then the gap also waits for the display to settle. Nut and
     Voyager CPUs sleep when the firmware is done: the gap waits for that idle
     state, which needs no cycle threshold; the hold keeps 200 cycles. Idle
     means one 32 ms dwell without CPU progress. */
  int platform=calcdef_get_platform(sim_get_calcdef(a->sim));
  p->sleeps=platform==PLATFORM_COCONUT||platform==PLATFORM_VOYAGER;
  p->hold_cycles=p->sleeps?200:100;p->dwell_ms=32;
  p->gap_cycles=p->sleeps?200:!strcmp(a->kml->model,"65")?600:400;
  return true; /* No input is delivered until a subsequent timer tick. */
}
/* Check only at settled key boundaries: firmware may blank the LCD while
   processing a held key. SHIFT is allowed only after our own ALPHA prefix. */
static bool np_wp_mode(np_win_paste *p,np_app *a) {
  int platform=calcdef_get_platform(sim_get_calcdef(a->sim));
  const char *id=a->kml->model;
  if (!strcmp(id, "01")) return true;  /* physical digit keys wake the watch */
  bool visible=false;
  for(unsigned i=0;i<15;i++)if(a->display[i])visible=true;
  if(!visible)return false;
  if(platform==PLATFORM_COCONUT) {
    chip_t *lcd=sim_find_chip(a->sim,"Coconut LCD",0);
    if(!lcd)for(lcd=sim_get_next_chip(a->sim,NULL);lcd;lcd=sim_get_next_chip(a->sim,lcd)) {
      const chip_info_t *info=sim_get_chip_info(a->sim,lcd);
      if(info&&info->type==CHIP_COCONUT_LCD)break;
    }
    uint64_t ann,enabled;int ar=lcd?sim_find_register(a->sim,lcd,"ann"):-1;
    int er=lcd?sim_find_register(a->sim,lcd,"enable"):-1;
    if(ar<0||er<0||!sim_read_register(a->sim,lcd,ar,0,&ann)||
       !sim_read_register(a->sim,lcd,er,0,&enabled)||!enabled)return false;
    bool shifted=p->plan.alpha&&p->next&&p->plan.keys[p->next-1]==31;
    /* ALPHA pressed twice ends a number that was being keyed in. */
    bool alpha=p->plan.alpha||(p->plan.lead&&p->next==1);
    if(((ann&1)!=0)!=alpha||(ann&2)||((ann&128)!=0)!=shifted)return false;
  } else if (platform == PLATFORM_VOYAGER) {
    bool exponent_prefix = !strcmp(id, "16c") && p->next && p->next < p->plan.count &&
                           p->plan.keys[p->next - 1] == 42 && p->plan.keys[p->next] == 49;
    if (((a->display[4] | a->display[10]) & SEGMENT_ANN) ||
        ((a->display[3] & SEGMENT_ANN) && !exponent_prefix))
      return false;
  }
  return np_mode_switch_run(a);
}
static int np_wp_tick(np_win_paste *p,np_app *a,uint64_t generation,uint64_t now) {
  if(!p->active)return NP_WP_IDLE;
  const char *why=NULL;
  if(!a||a->sim!=p->plan.sim||generation!=p->generation)why="Calculator context changed.";
  else if(!sim_running(a->sim))why="Calculator paused or reached a breakpoint.";
  else if(sim_get_io_pause_flag(a->sim)||a->card_busy)why="Calculator I/O became busy.";
  else if(a->pressed!=NP_NO_KEY)why="Manual key input interrupted the paste.";
  else if(now<p->started||now-p->started>300000)why="Paste exceeded its five-minute bound.";
  if(why){np_wp_cancel(p,a,why);return NP_WP_CANCELLED;}
  if (p->plan.text) {
    if (!np_paste_text_ready(a)) {
      if (now - p->phase_time < 2000) return NP_WP_ACTIVE;
      np_wp_cancel(p, a, "The HP-75C stopped accepting text. Press EDIT (F4) and try again.");
      return NP_WP_CANCELLED;
    }
    if (p->next == p->plan.count) {
      p->active = false;
      return NP_WP_COMPLETE;
    }
    int key = p->plan.keys[p->next++];
    np_key(a, key, true);
    np_key(a, key, false);
    p->phase_time = now;
    return NP_WP_ACTIVE;
  }
  uint64_t cycles=sim_get_cycle_count(a->sim);
  if((p->down||p->gap)&&cycles<p->phase_cycles){np_wp_cancel(p,a,"Calculator state was restored or reset.");return NP_WP_CANCELLED;}
  /* Nut and Voyager processors sleep while a key is held or awaited: a tick
     with no CPU progress after a short dwell means the firmware is idle.
     Slow speeds lengthen the dwell. */
  uint64_t dwell=a->speed_ratio>0&&a->speed_ratio<1?(uint64_t)(p->dwell_ms/a->speed_ratio):p->dwell_ms;
  bool idle=cycles==p->last_cycles&&now>=p->phase_time&&now-p->phase_time>=dwell;
  p->last_cycles=cycles;
  uint64_t elapsed=(p->down||p->gap)?cycles-p->phase_cycles:0;
  if(p->down) {
    /* Hold long enough for the firmware's key scan; never force CPU time. */
    if(elapsed<p->hold_cycles&&!idle)return NP_WP_ACTIVE;
    sim_key(a->sim,p->plan.keys[p->next-1],false);p->down=false;p->gap=true;p->phase_cycles=p->last_cycles=cycles;p->phase_time=now;return NP_WP_ACTIVE;
  }
  if(p->gap) {
    /* After the minimum gap, the next key waits until the firmware has
       finished the previous one (display lit, expected mode) instead of a
       fixed time. A calculator that has not settled within the settle
       bound (or is idle) in the wrong mode cancels, as before. */
    if(p->sleeps?!idle:(elapsed<p->gap_cycles&&!idle))return NP_WP_ACTIVE;
    if(!np_wp_mode(p,a)) {
      if(elapsed<NP_WP_SETTLE_CYCLES&&!idle)return NP_WP_ACTIVE;
      /* The last key completes once settled or at the bound; any other
         key in the wrong mode cancels the rest. */
      if(p->next<p->plan.count){np_wp_cancel(p,a,"Calculator mode or display changed.");return NP_WP_CANCELLED;}
    } else if(p->plan.ends[p->next-1]) {
      /* The number is read back, so that a digit that was lost is not taken for granted. */
      const char *typed=p->plan.typed+p->typed;
      if(!np_paste_shown(a,typed)) {
        if(elapsed<NP_WP_SETTLE_CYCLES&&!idle)return NP_WP_ACTIVE;
        char why[sizeof p->reason];const char *shown=np_display_text(a);
        while(*shown==' ')shown++;
        snprintf(why,sizeof why,"The calculator shows %.40s, not %.80s. Clear it and paste again.",shown,typed);
        np_wp_cancel(p,a,why);return NP_WP_CANCELLED;
      }
      p->typed+=strlen(typed)+1;
    }
    p->gap=false;
  }
  if(p->next==p->plan.count){p->active=false;return NP_WP_COMPLETE;}
  if(!np_wp_mode(p,a)){np_wp_cancel(p,a,"Calculator mode or display changed.");return NP_WP_CANCELLED;}
  sim_key(a->sim,p->plan.keys[p->next++],true);p->down=true;p->phase_cycles=p->last_cycles=cycles;p->phase_time=now;return NP_WP_ACTIVE;
}
#endif
