/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * HP-75C machine emulation, ported from Emu75/DOS 1.34 emu75.c
 * ("main module - PC version", Version 1.34 J-F Garnier 2010-2026).
 * Copyright (c) 2010-2026 J-F Garnier. Port for Nonpareil+ 2026, the
 * Nonpareil+ authors. GPL version 2 or later; see hp75.h.
 *
 * What is his here: the memory map and bank-switched ROM slots
 * (init_emulate, selectbank), the key-buffer keyboard (keybufst,
 * push_key, toPhyKey, traite_touche), the display read from the ROM's
 * LCD buffer (traite_display), the timer (incr_timer, check_timer,
 * maj_date), the power-up register state (init_register, init_ram,
 * load_state's wake-up), the ROM checksum test (checkrom) and the
 * main loop (simulator). The DOS screen, files and emu75.ini parsing
 * are replaced by an API that Nonpareil+ calls.
 */

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hp75_int.h"

hp75_t *hp75_cur;

#define SET(m) (hp75_cur = (m))
/* 2000-01-01 on the clock, in 2^-14 s (hp75_set_clock's magic, 0xAC786FE0 4 s units) */
#define HP75_CLOCK_EPOCH ((uint64_t)0xAC786FE0u << 16)

/* ************************************************************* */
/* creation                                                      */
/* ************************************************************* */

void hp75_init(hp75_t *m)
{
  memset(m, 0, sizeof *m);
  SET(m);
  memset(regLCD, ' ', sizeof regLCD);   /* blank until the ROM writes */
  m->fetch_last = 0xffff;
  hp75_hpil_init(m);
}

void hp75_release(hp75_t *m)
{
  SET(m);
  for (int i = 0; i < HP75_MAX_MODULES; i++) {
    free(device75[i].data);
    device75[i].data = NULL;
  }
  hp75_cur = NULL;
}

void hp75_set_ram_module(hp75_t *m, bool in)
{
  SET(m);
  m->ram_module = in;
  memset(m->ram + HP75_BASE_RAM_KB * 1024, 32, HP75_RAM_MODULE_KB * 1024);
  hp75_map_ram(m);
}

void hp75_map_ram(hp75_t *m)
{
  SET(m);
  if (m->rom_loaded)
    tab_seg[6] = m->ram_module ? m->ram + 0x4000 : NULL;
  hp75_fetch_invalidate();
}

hp75_t *hp75_new(void)
{
  hp75_t *m = malloc(sizeof *m);
  if (m)
    hp75_init(m);
  return m;
}

void hp75_free(hp75_t *m)
{
  if (!m)
    return;
  hp75_release(m);
  free(m);
}

/* ************************************************************* */
/* ROM loading (Emu75 loadrom, loadmodule, init_emulate)         */
/* ************************************************************* */

static void set_err(char *err, size_t errlen, const char *msg, const char *arg)
{
  if (err && errlen)
    snprintf(err, errlen, msg, arg ? arg : "");
}

/* The system ROM's one loop that waits for a key, and the routine around it
   (0755-07A2): once KEYHIT's flag is set, the loop is left only to fetch
   that key. */
#define KEY_WAIT_FIRST 0x0763
#define KEY_WAIT_LAST 0x0785
#define KEY_WAIT_SUM UINT32_C(0x13731a52)   /* FNV-1a of 0755-07A2 */
static uint32_t key_wait_sum(const hp75_t *m)
{
  uint32_t h = UINT32_C(0x811c9dc5);
  for (int i = 0x0755; i < 0x07a3; i++)
    h = (h ^ m->sysrom[i]) * UINT32_C(0x01000193);
  return h;
}

bool hp75_load_sysrom(hp75_t *m, const uint8_t *data, size_t len,
                      const uint8_t *basrom, size_t baslen, char *err,
                      size_t errlen)
{
  SET(m);
  /* Emu75: the system ROM is 24 KB (plus an 8 KB BASIC ROM) or 32 KB.
     Segments 0-2 hold 0000-5FFF and segment 7 holds E000-FFFF. */
  if (len != 0x8000 && len != 0x6000) {
    set_err(err, errlen, "The HP-75 system ROM must be 24 KB or 32 KB%s",
            NULL);
    return false;
  }
  memset(m->sysrom, 0, sizeof m->sysrom);
  memcpy(m->sysrom, data, len);
  if (len == 0x6000) {
    if (!basrom || baslen != 0x2000) {
      set_err(err, errlen,
              "A 24 KB HP-75 system ROM needs the 8 KB BASIC ROM%s", NULL);
      return false;
    }
    memcpy(m->sysrom + 0x6000, basrom, 0x2000);
  }
  tab_seg[0] = m->sysrom;
  tab_seg[1] = m->sysrom + 0x2000;
  tab_seg[2] = m->sysrom + 0x4000;
  tab_seg[7] = m->sysrom + 0x6000;
  tab_seg[4] = m->ram;
  tab_seg[5] = m->ram + 0x2000;
  tab_seg[6] = m->ram_module ? m->ram + 0x4000 : NULL;
  tab_seg[3] = NULL;
  m->rom_loaded = true;
  m->key_wait_known = key_wait_sum(m) == KEY_WAIT_SUM;
  hp75_fetch_invalidate();
  return true;
}

bool hp75_add_module(hp75_t *m, int port, char type, const char *name,
                     const uint8_t *data, size_t len, char *err, size_t errlen)
{
  SET(m);
  int i;
  for (i = 0; i < HP75_MAX_MODULES; i++)
    if (!device75[i].type)
      break;
  if (i == HP75_MAX_MODULES) {
    set_err(err, errlen, "No room for another HP-75 module%s", NULL);
    return false;
  }
  if (type != 'O' && type != 'A') {
    set_err(err, errlen, "Unknown HP-75 module type%s", NULL);
    return false;
  }
  size_t kb = (len + 1023) / 1024;
  if (type == 'A' && kb == 0)
    kb = 8;
  if (kb == 0 || kb > 32 || kb % 8) {
    set_err(err, errlen, "An HP-75 module must be 8, 16, 24 or 32 KB: %s",
            name);
    return false;
  }
  hp75_module_t *d = &device75[i];
  d->data = calloc(1, kb * 1024);
  if (!d->data) {
    set_err(err, errlen, "Out of memory for %s", name);
    return false;
  }
  if (data)
    memcpy(d->data, data, len);
  d->port = port;
  d->type = type;
  d->kb = (int)kb;
  snprintf(d->name, sizeof d->name, "%s", name ? name : "");
  return true;
}

void hp75_remove_module(hp75_t *m, int index)
{
  SET(m);
  if (index < 0 || index >= HP75_MAX_MODULES || !device75[index].type)
    return;
  free(device75[index].data);
  memmove(&device75[index], &device75[index + 1],
          (HP75_MAX_MODULES - index - 1) * sizeof device75[0]);
  memset(&device75[HP75_MAX_MODULES - 1], 0, sizeof device75[0]);
}

static int prefix(const char *name, const char *p)
{
  /* Emu75 strnicmp(nomfic, p, 3) on the file name */
  const char *base = name;
  for (const char *s = name; *s; s++)
    if (*s == '/' || *s == '\\')
      base = s + 1;
  for (int i = 0; i < 3; i++) {
    int a = base[i], b = p[i];
    if (a >= 'a' && a <= 'z')
      a -= 32;
    if (a != b)
      return 0;
  }
  return 1;
}

bool hp75_is_diagnostic_rom(const char *name)
{
  if (!name)
    return false;
  const char *base = name;
  for (const char *p = name; *p; p++)
    if (*p == '/' || *p == '\\')
      base = p + 1;
  for (const char *expected = HP75_DIAGNOSTIC_ROM; *expected; expected++, base++)
    if (toupper((unsigned char)*base) != *expected)
      return false;
  return *base == 0;
}

/* Emu75 init_emulate: define the slot addresses. "In this version, slots
   are allocated in numerical order, this is different from the actual
   HP75." */
void hp75_map_modules(hp75_t *m)
{
  int i, n, nbre;

  SET(m);
  m->modules_epoch++;
  for (i = 0; i < HP75_MAX_BANKS; i++) {
    rombank[i].page = NULL;
    rombank[i].sltaddr = 0;
    rombank[i].fwrit = 0;
  }
  tab_seg[3] = NULL;
  i = 0;    // slot counter
  n = 0x30; // 1st slot
  nbre = 0;
  fdiag = 0;
  while (nbre < HP75_MAX_MODULES && device75[nbre].type) {
    hp75_module_t *d = &device75[nbre];
    if ((d->port == 0) && prefix(d->name, "ALT")) {
      rombank[i].page = d->data;
      rombank[i].sltaddr = 0x46;
      d->sltaddr = 0x46;
      tab_seg[3] = rombank[i].page; // default to altrom
      i++;
    } else if ((d->port == 0) && prefix(d->name, "MEL")) {
      rombank[i].page = d->data;
      rombank[i].sltaddr = 0x4e;
      d->sltaddr = 0x4e;
      i++;
    } else if (d->kb == 8 && (hp75_is_diagnostic_rom(d->name) ||
                             (d->port == 0 && prefix(d->name, "DIA")))) {
      fdiag = 1; // v1.1
      rombank[i].page = d->data;
      rombank[i].sltaddr = 0x48; // diag slot
      d->sltaddr = 0x48;
      i++;
    } else {
      if ((i + d->kb / 8) < HP75_MAX_BANKS) {
        d->sltaddr = n;
        for (int k = 0; k < d->kb / 8; k++) {
          rombank[i].page = d->data + k * 0x2000;
          rombank[i].sltaddr = n;
          n += 2;
          rombank[i].fwrit = (d->type == 'A');
          i++;
          if (n == 0x46)
            n += 4;
          if (n == 0x4e)
            n += 2;
        }
      }
    }
    nbre++;
  }
  fwrom = 0;
  hp75_fetch_invalidate();
}

void selectbank(int slot)
{
  int i;

  tab_seg[3] = NULL;
  fwrom = 0;
  if (slot > 0) {
    for (i = 0; i < HP75_MAX_BANKS; i++) {
      if (rombank[i].page == NULL)
        break;
      if (rombank[i].sltaddr == slot) {
        tab_seg[3] = rombank[i].page;
        fwrom = rombank[i].fwrit;
        break;
      }
    }
  }
  /* Emu75 keeps fetch1()'s cached pointer across a bank switch; the
     system ROM switches banks from outside 6000-7FFF, so it never
     matters, but a stale pointer is never wanted here. */
  hp75_fetch_invalidate();
}

void hp75_select_slot(hp75_t *m, int slot)
{
  SET(m);
  if (slot) {
    selectbank(slot);
    regROMslt = slot;
  } else {
    for (int i = 0; i < HP75_MAX_BANKS && rombank[i].page; i++)
      if (rombank[i].sltaddr == 0x46)
        tab_seg[3] = rombank[i].page;
    fwrom = 0;
    hp75_fetch_invalidate();
  }
}

/* ************************************************************* */
/* initialization (Emu75 init_register, init_ram, load_state)    */
/* ************************************************************* */

static void init_register(void)
{
  unsigned char *ptr;
  int i;

  for (i = 0; i < 64; i++)
    regCPU.byt[i] = 0;
  regARP = 0;
  regDRP = 0;
  regE = 0;
  regFlags = 0;
  regROMslt = 0;
  lenDR = 1;

  // set PC to reset vector
  regCPU.reg.pc = lit2(0);

  // init I/O
  ptr = MK_FP75(0xff82);
  *ptr = 0; // power on reset

  fintr = 0; // GIE=0 global interrupt disabled
}

static void init_ram(void)
{
  /* initialize RAM to blank */
  memset(hp75_cur->ram, 32, sizeof hp75_cur->ram);
}

static void default_bank(void)
{
  /* init_emulate selects the ALT ROM page at start */
  tab_seg[3] = NULL;
  for (int i = 0; i < HP75_MAX_BANKS && rombank[i].page; i++)
    if (rombank[i].sltaddr == 0x46)
      tab_seg[3] = rombank[i].page;
  fwrom = 0;
  hp75_fetch_invalidate();
}

void hp75_cold_start(hp75_t *m)
{
  SET(m);
  init_ram();
  hp75_hpil_init(m);
  default_bank();
  init_register();
  m->deep_sleep = false;
  m->light_sleep = false;
  m->keyq_head = m->keyq_tail = 0;
  timer = 0;
  timer_l = 0;
  tcomp = 0;
  tcomp_l = 0;
  compstat = 0;
  m->timer_due = false;
}

void hp75_wake(hp75_t *m)
{
  unsigned char *ptr;
  int i;

  SET(m);
  /* Emu75 starts again after a deep sleep: init_emulate (ALT page, HP-IL
     reset), init_register, then load_state restores the I/O page as it
     was saved, and marks the machine awake. */
  uint8_t io[256];
  memcpy(io, MK_FP75(0xff00), 256);
  hp75_hpil_init(m);
  default_bank();
  init_register();
  memcpy(MK_FP75(0xff00), io, 256);

  // v1.2: restore compstat
  ptr = MK_FP75(0xff80);
  compstat = *ptr;

  // clr wakeup bit from comp
  ptr = MK_FP75(0xff02);
  i = *ptr;
  *ptr = (i & 0xef);

  // power status
  ptr = MK_FP75(0xff82);
  i = *ptr;
  *ptr = (i & 0xbf) | 0x20; // fully awake

  m->key_last = m->key_now;   /* the ATTN that did it */
  m->deep_sleep = false;
  m->light_sleep = false;
}

/* Emu75 maj_date: set the HP-75 clock from the host date and time. */
/* A time as hp75_set_clock counts it, in seconds (Emu75 maj_date). */
static uint32_t clock_seconds_of(int year, int month, int day, int hour, int min, int sec)
{
  int i, n;
  uint32_t lt;

  // number of days since 1/1/2000 and 1/1/current year:
  n = year % 100;
  n = n * 365 + (n - 1) / 4; // one extra day every 4 years

  for (i = 1; i < month; i++) {
    switch (i) {
    case 2:
      if (year % 4)
        n += 28;
      else
        n += 29; /* warning: will fail in 2100 ! */
      break;
    case 4:
    case 6:
    case 9:
    case 11:
      n += 30;
      break;
    default:
      n += 31;
    }
  }
  n += day;

  lt = (uint32_t)hour;
  lt *= 60;
  lt += min;
  lt *= 60;
  lt += sec;

  lt += (uint32_t)n * 86400u; // in seconds
  return lt;
}

void hp75_set_clock(hp75_t *m, int year, int month, int day, int hour,
                    int min, int sec)
{
  unsigned char *ptr;
  uint32_t ld, lt = clock_seconds_of(year, month, day, hour, min, sec);

  SET(m);
  // timer = get_dt()+magic-TMBASE
  // 01/01/2000 00h:
  // TMBASE (8394) = xx xx DF 6F 78 AC 03
  // 03AC786FDF in 4s units
  ptr = MK_FP75(0x8394); // TMBASE
  ptr += 2;              // point on part in 2^4s unit
  ld = (uint32_t)ptr[0] | ((uint32_t)ptr[1] << 8) | ((uint32_t)ptr[2] << 16) |
       ((uint32_t)ptr[3] << 24);
  ld = 0xAC786FE0u - ld;
  ld += lt >> 2;

  timer = ld << 8;
  timer_l = 0;
}

/* ************************************************************* */
/* keyboard (Emu75 emulates it at key-buffer level)              */
/* ************************************************************* */

/*
=SVCWRD	DAD	8284
=KEYHIT	DAD	835F
*/

static int push_key(int key)
{
  unsigned char *ptr;

  ptr = MK_FP75(0x8284); /* svcwrd */
  if ((key == 0x80) || !(*ptr & 1)) {
    /* ATTN or KEYHIT free: put key */
    *ptr |= 1;
    ptr = MK_FP75(0x835F); /* keyhit */
    *ptr = key;
    return (0);
  } else
    return (1);
}

/* Emu75 toPhyKey: an ASCII key code to the physical code (diag ROM). */
static int toPhyKey(int k)
{
  int c;
  static const unsigned char tab_kb[] = {
      /* 42-47 * + , - . /  */
      0x23, 0x2F, 0x3D, 0x21, 0x08, 0x03,
      /* 48-63 0-9, ; =  */
      0x29, 0x68, 0x63, 0x6B, 0x67, 0x6F, 0x61, 0x69, 0x65, 0x6D, 0, 0x13, 0,
      0x1B, 0, 0,
      /* 64-95 A-Z */
      0, 0x43, 0x31, 0x37, 0x47, 0x5B, 0x4F, 0x41, 0x49, 0x55, 0x45, 0x4D,
      0x18, 0x35, 0x39, 0x5D, 0x28, 0x58, 0x57, 0x4B, 0x5F, 0x59, 0x3F, 0x53,
      0x3B, 0x51, 0x33, 0, 0, 0, 0, 0,
      /* 96-127 a-z */
      0, 0x43, 0x31, 0x37, 0x47, 0x5B, 0x4F, 0x41, 0x49, 0x55, 0x45, 0x4D,
      0x18, 0x35, 0x39, 0x5D, 0x28, 0x58, 0x57, 0x4B, 0x5F, 0x59, 0x3F, 0x53,
      0x3B, 0x51, 0x33, 0, 0, 0, 0, 0,
      /* 128-143 special keys */
      0x70, 0x78, 0x73, 0x7B, 0x77, 0x7F, 0x71, 0x79, 0x75, 0x7D, 0x2D, 0x25,
      0x48, 0x0B, 0x2B, 0x27};

  if (k == 8)
    c = 0x27;
  else if (k == 13)
    c = 0x17;
  else if (k == ' ')
    c = 0x07;
  else if ((k >= 42) && (k <= 143))
    c = tab_kb[k - 42];
  else
    c = 0;

  if (c) {
    c = (c * 2) + 1;
    return (c);
  } else
    return (0);
}

#define PHYS_FLAG 0x10000

/* Without SHIFT and CTL: only that one stops a program (07C1 in the ROM). */
static bool is_attn(int k)
{
  return k == 0x80 || k == (PHYS_FLAG | 0x70);
}

void hp75_key(hp75_t *m, int code)
{
  int next = (m->keyq_tail + 1) % HP75_KEYQ;
  uint32_t gap = m->key_gap;
  int repeat = m->key_repeat;
  m->key_gap = 0;
  m->key_repeat = 0;
  if (code <= 0)
    return;
  if (next == m->keyq_head) {
    /* full: ATTN takes the place of the newest key, any other is lost;
       its gap stays, or the next key would come too early */
    int newest = (m->keyq_tail + HP75_KEYQ - 1) % HP75_KEYQ;
    m->keyq_gap[newest] += gap;
    if (is_attn(code)) {
      m->keyq[newest] = code;
      m->keyq_repeat[newest] = repeat;
    }
    return;
  }
  m->keyq[m->keyq_tail] = code;
  m->keyq_gap[m->keyq_tail] = gap;
  m->keyq_repeat[m->keyq_tail] = repeat;
  m->keyq_tail = next;
}

/* Keep the queued key at `from` as the one at `to` (never behind it). */
static void keyq_move(hp75_t *m, int to, int from)
{
  m->keyq[to] = m->keyq[from];
  m->keyq_gap[to] = m->keyq_gap[from];
  m->keyq_repeat[to] = m->keyq_repeat[from];
}

void hp75_key_drop_repeats(hp75_t *m, int source)
{
  int to = m->keyq_head;
  uint32_t gone = 0;   /* a dropped key's gap goes to the key after it */
  if (!source)
    return;
  for (int i = m->keyq_head; i != m->keyq_tail; i = (i + 1) % HP75_KEYQ) {
    if (m->keyq_repeat[i] == source) {
      gone += m->keyq_gap[i];
      continue;
    }
    keyq_move(m, to, i);
    m->keyq_gap[to] += gone;
    gone = 0;
    to = (to + 1) % HP75_KEYQ;
  }
  m->keyq_tail = to;
}

/* The cycles since the last key was handed over (a restored state can set
   the count back). */
static uint64_t key_elapsed(const hp75_t *m)
{
  return m->key_now >= m->key_last ? m->key_now - m->key_last : UINT64_MAX;
}

bool hp75_keys_while_off(hp75_t *m)
{
  int to = m->keyq_head;
  uint64_t due = 0, elapsed = key_elapsed(m);
  bool on = false;
  for (int i = m->keyq_head; i != m->keyq_tail; i = (i + 1) % HP75_KEYQ) {
    int k = m->keyq[i];
    due += m->keyq_gap[i];
    if (!on && due > elapsed) {   /* typed for a time after it went off */
      on = is_attn(k & ~0x300);   /* turns it on with SHIFT or CTL too */
      continue;
    }
    keyq_move(m, to, i);
    if (!on)
      m->keyq_gap[to] = 0;   /* its time has come: the ROM did not take it */
    to = (to + 1) % HP75_KEYQ;
  }
  m->keyq_tail = to;
  if (on)
    hp75_wake(m);
  return on;
}

void hp75_phys_key(hp75_t *m, int phys, bool shift, bool ctl)
{
  if (phys < 0 || phys > 0x7f)
    return;
  hp75_key(m, PHYS_FLAG | phys | (shift ? 0x100 : 0) | (ctl ? 0x200 : 0));
}

bool hp75_key_pending(const hp75_t *m) { return m->keyq_head != m->keyq_tail; }

/* The key at the head may go to the ROM: the gap it was typed with has
   passed, or the ROM waits for a key with none there and cannot drop it. */
static bool key_due(const hp75_t *m)
{
  if (key_elapsed(m) >= m->keyq_gap[m->keyq_head])
    return true;
  uint16_t pc = regCPU.reg.pc;
  return m->key_wait_known && !fdiag && pc >= KEY_WAIT_FIRST &&
         pc <= KEY_WAIT_LAST && !(*MK_FP75(0x8284) & 1);
}

/* The ROM takes typed keys in its line editor (at the prompt, in INPUT and
   AUTO), called only by JSB =06C9 at 415B: the return address 415E is on the
   R6 stack for as long as it edits. A running program, BEEP and WAIT leave
   the keys alone. True also for a ROM without that call. */
static bool rom_edits_line(hp75_t *m)
{
  uint16_t r6 = regCPU.byt[6] | regCPU.byt[7] << 8;
  if (hp75_peek(m, 0x415b) != 0xce || hp75_peek(m, 0x415c) != 0xc9 ||
      hp75_peek(m, 0x415d) != 0x06)
    return true;
  for (int i = 2; i <= 64; i++)
    if (hp75_peek(m, (uint16_t)(r6 - i)) == 0x5e &&
        hp75_peek(m, (uint16_t)(r6 - i + 1)) == 0x41)
      return true;
  return false;
}

bool hp75_busy(hp75_t *m)
{
  SET(m);
  return !m->deep_sleep && !rom_edits_line(m);
}

/* ATTN must not wait behind keys the ROM does not take: a running program
   leaves the first one in KEYHIT (SVCWRD bit 0 stays set), and nothing could
   stop it. Drop the keys before the last ATTN whose time has come then; while the ROM edits a
   line it takes them all, in order. */
static void attn_first(hp75_t *m)
{
  uint64_t due = 0, elapsed = key_elapsed(m);
  int attn = -1;
  if (fdiag || !(*MK_FP75(0x8284) & 1))
    return;
  for (int i = m->keyq_head; i != m->keyq_tail; i = (i + 1) % HP75_KEYQ) {
    due += m->keyq_gap[i];
    if (due > elapsed)
      break;
    if (is_attn(m->keyq[i]))
      attn = i;
  }
  if (attn >= 0 && attn != m->keyq_head && !rom_edits_line(m)) {
    m->keyq_head = attn;
    m->keyq_gap[attn] = 0;
  }
}

static void key_taken(hp75_t *m)
{
  m->keyq_head = (m->keyq_head + 1) % HP75_KEYQ;
  m->key_last = m->key_now;
}

/* Emu75 traite_touche: hand the next key to the ROM. Returns the key
   taken from the queue (as Emu75 returns the key it read), or 0. */
static int traite_touche(void)
{
  hp75_t *m = hp75_cur;
  unsigned char *ptr;
  int k;

  attn_first(m);
  if (m->keyq_head == m->keyq_tail || !key_due(m))
    return 0;
  k = m->keyq[m->keyq_head];

  /* Nonpareil+: a physical key, as the hardware presents it: the key
     register (read with FF02) holds code*2+1, FF02 bit 5 says a key is
     there, bits 2 and 3 are SHIFT and CTL (low = down), and the keyboard
     interrupt (vector 4) runs KEYSRV when FF02 bit 1 enables it. The
     Diagnostic ROM polls the key register with keyboard interrupts off. */
  if (k & PHYS_FLAG) {
    ptr = MK_FP75(0xFF02);
    if ((*ptr & 0x20) || (!fdiag && (!fintr || !(*ptr & 2))))
      return 0; /* keep it until the ROM takes keys */
    key_taken(m);
    regKey = ((k & 0x7f) * 2) + 1;
    *ptr = (*ptr & ~0x0c) | 0x20 | ((k & 0x100) ? 0 : 0x04) |
           ((k & 0x200) ? 0 : 0x08);
    if (fintr && (*ptr & 2))
      do_intr(4);
    return k & 0x7f ? k & 0x7f : 0x100;
  }

  // v1.1
  if (fdiag) {
    key_taken(m);
    // put physical key into regKey
    k = toPhyKey(k);
    if (k) {
      regKey = k;
      ptr = MK_FP75(0xFF02); /* key status reg */
      *ptr |= 0x2c;          // key available, shift&ctrl inactive
    }
    return (k ? k : -3);
  }

  // push key if intr enabled (Emu75 keeps it pending otherwise)
  if (fintr) {
    if (push_key(k) == 0) {
      key_taken(m);
      return k;
    }
  }
  return 0;
}

/* ************************************************************* */
/* display (Emu75 reads the ROM's LCD buffer)                    */
/* ************************************************************* */

/*
=CURSOR	DAD	82DC
=I/RFLG	DAD	82DB
=LCDPTR	DAD	82E2    buffer position of cur.
=LCDWIN	DAD	82E4
=LCDBUF	DAD	82E6    96 char.
=ANNFLG	DAD	834B
*/

static unsigned rd16(uint16_t a)
{
  return hp75_peek(hp75_cur, a) | (hp75_peek(hp75_cur, (uint16_t)(a + 1)) << 8);
}

void hp75_get_display(hp75_t *m, hp75_display_t *d)
{
  SET(m);
  memset(d, 0, sizeof *d);
  memcpy(d->line, MK_FP75(0x82e6), HP75_LINE_CHARS);
  /* The LCD itself: the ROM writes each of its 32 character positions
     through the LCD register FFFC (Emu75 regLCD, position 80 at the
     left). This is what the real LCD shows, window and all. */
  /* Every code is a character, 0 included (CHR$(0) shows its triangle);
     the ROM blanks a cell with a space. */
  for (int i = 0; i < HP75_LCD_CHARS; i++)
    d->lcd[i] = (char)regLCD[i];
  int win = (int)rd16(0x82e4) - 0x82e6;
  if (win < 0 || win > HP75_LINE_CHARS - HP75_LCD_CHARS)
    win = 0;
  d->window = win;
  int xp = (int)rd16(0x82e2) - 0x82e6;
  d->cursor = -1;
  if (*MK_FP75(0x82dc)) {
    /* cursor on */
    d->cursor_type = *MK_FP75(0x82db) ? 1 : 0;
    if (xp >= win && xp < win + HP75_LCD_CHARS)
      d->cursor = xp - win;
  }
  d->annunciators = *MK_FP75(0x834B);
  d->running = !m->light_sleep && !m->deep_sleep;
}

/* Emu75 traite_display's wide window (its DOS line shows up to 78 of the
   96 characters, plus the left part of the LCD in WINDOW mode). */
void hp75_get_wide_line(hp75_t *m, char *buf, size_t len, int *cursor)
{
  char ligne[98];
  char ligne2[130];
  int xp, deb, ofs;
  static int derdeb = 0;

  SET(m);
  memcpy(ligne, MK_FP75(0x82e6), 96);
  ligne[96] = 0;

  // 0.95: WINDOW management (for Visicalc mainly, but also I/O ROM)
  ofs = 80 - (*MK_FP75(0x8450)); /* MINMIN */
  if (ofs < 0)
    ofs = 0;
  if (ofs > 32)
    ofs = 32;
  ligne2[0] = 0;
  if (ofs > 0) {
    memcpy(ligne2, regLCD, 32);
    ligne2[ofs] = 0;
  }

  /* cursor position */
  xp = (int)rd16(0x82e2) - 0x82e6;
  if (xp < 0)
    xp = 0;
  if (xp > 95)
    xp = 95;
  deb = derdeb;
  if ((xp < (78 - ofs) / 2))
    deb = 0;
  else if (xp < deb)
    deb = xp;
  else if (xp > (deb + 78 - ofs))
    deb = xp - 78 + ofs;
  derdeb = deb;
  if (derdeb < (96 - 79))
    ligne[deb + 79] = 0;
  strcat(ligne2, &ligne[deb]);
  snprintf(buf, len, "%s", ligne2);
  if (cursor)
    *cursor = *MK_FP75(0x82dc) ? xp - deb + ofs : -1;
}

/* ************************************************************* */
/* timer management                                              */
/* ************************************************************* */

static void incr_timer(int n)
{
  uint32_t before = timer;
  timer_l += n & 255;
  if (timer_l > 255) {
    timer_l -= 256;
    timer++;
  }
  timer += n >> 8;
  if (timer < before && !fdiag && tab_seg[4]) {
    /* Catch-up can run past the 40-bit limit without giving the ROM a
       turn. Carry each full counter into TMBASE, in the same tick units. */
    if (++*MK_FP75(0x8399) == 0)
      ++*MK_FP75(0x839a);
    if (compstat & 2)
      hp75_cur->timer_due = true;
  }
}

static int check_timer(void)
{
  int res;

  res = 0;
  if (timer > tcomp || hp75_cur->timer_due) {
    if (fintr && (compstat & 2)) {
      hp75_cur->timer_due = false;
      do_intr(8); // cause intr with vector at addr=8
      res = 1;
    }
  }

  return (res);
}

void hp75_advance_time(hp75_t *m, double seconds)
{
  SET(m);
  /* HP75: timer in 2^-14 s units = 1/16384 = 61us. */
  m->timer_frac += seconds * 16384.0;
  while (m->timer_frac >= 1.0) {
    double chunk = m->timer_frac > 1e6 ? 1e6 : m->timer_frac;
    int t = (int)chunk;
    incr_timer(t);
    m->timer_frac -= t;
  }
}

/* Sets the clock back SECONDS without touching the timer: the app runs the
   HP-75 behind the scenes, ahead of real time (native/app.c hp75_hidden).
   The clock is the timer plus TMBASE (8394, seven bytes of 2^-14 s, as
   hp75_set_clock reads it), so TMBASE takes the seconds; the timer, its
   comparator and the timer values the ROM keeps in RAM stay as they are. */
void hp75_clock_back(hp75_t *m, double seconds)
{
  SET(m);
  if (!(seconds > 0))
    return;
  uint64_t ticks = (uint64_t)(seconds * 16384.0), base = 0;
  for (int i = 6; i >= 0; i--)
    base = base << 8 | *MK_FP75(0x8394 + i);
  base -= ticks;
  for (int i = 0; i < 7; i++, base >>= 8)
    *MK_FP75(0x8394 + i) = (unsigned char)(base & 255);
}

/* How far the clock is behind a time, in seconds (ahead: negative). The
   clock is TMBASE (8394, 2^-14 s) plus the timer, against the same magic as
   hp75_set_clock's, modulo TMBASE's 48 bits that it counts in. */
double hp75_clock_behind(hp75_t *m, int year, int month, int day, int hour,
                         int min, int sec)
{
  SET(m);
  uint64_t base = 0;
  for (int i = 5; i >= 0; i--)
    base = base << 8 | *MK_FP75(0x8394 + i);
  const uint64_t mask = (1ull << 48) - 1;
  uint64_t clock = (base + ((uint64_t)timer << 8) + (uint64_t)timer_l - HP75_CLOCK_EPOCH) & mask;
  uint64_t want = (uint64_t)clock_seconds_of(year, month, day, hour, min, sec) << 14;
  uint64_t behind = (want - clock) & mask;
  return behind < (1ull << 47) ? behind / 16384.0 : -(double)((clock - want) & mask) / 16384.0;
}

/* ************************************************************* */
/* emulation (Emu75 simulator)                                   */
/* ************************************************************* */

int hp75_execute(hp75_t *m, int n)
{
  SET(m);
  int r = executeCapricorn(n);
  m->instructions += (uint64_t)n;
  return r;
}

bool hp75_slice_begin(hp75_t *m, double seconds)
{
  SET(m);
  if (m->deep_sleep || !m->rom_loaded)
    return false;

  hp75_advance_time(m, seconds);

  /* Service one interrupt per slice. U2 (clock and keyboard) has
     priority over U4 (HP-IL). */
  bool wake = check_timer() || traite_touche();
  if (!wake && fintr && hp75_hpil_irq_pending()) {
    do_intr(6);
    wake = true;
  }
  if (m->light_sleep && !wake)
    return false;
  m->light_sleep = false;
  return true;
}

bool hp75_slice_step(hp75_t *m)
{
  SET(m);
  int n = executeCapricorn(1);
  m->instructions++;
  /* returns 0 if OK, -1 if invalid, -2 if break, 1 if light sleep,
     2 if deep sleep */
  if (n == 2)
    m->deep_sleep = true;
  else if (n == 1)
    m->light_sleep = true;
  else if (n == -2)
    regCPU.reg.pc++; /* NOP1 (Emu75's breakpoint): step over it */
  /* Emu75's executeCapricorn(n) stops its loop on any of these, and on
     a frame out on an external HP-IL loop: the rest of the slice idles. */
  return n == 0 && !m->hpil_waiting;
}

bool hp75_run_slice(hp75_t *m, int instr, double seconds)
{
  if (!hp75_slice_begin(m, seconds))
    return !m->deep_sleep && m->rom_loaded;
  while (instr-- > 0 && hp75_slice_step(m))
    ;
  return !m->deep_sleep;
}

/* ************************************************************* */
/* memory access                                                 */
/* ************************************************************* */

uint8_t hp75_peek(hp75_t *m, uint16_t addr)
{
  SET(m);
  uint8_t *p = tab_seg[addr >> 13];
  return p ? p[addr & 0x1fff] : 0xff;
}

void hp75_poke(hp75_t *m, uint16_t addr, uint8_t v)
{
  SET(m);
  uint8_t *p = tab_seg[addr >> 13];
  if (p && addr >= 0x8000 && addr < 0xe000)
    p[addr & 0x1fff] = v;
}

/* Emu75 checkrom: each 8 KB chunk sums, with end-around carry, to FF. */
static int chunk_sum(const uint8_t *p, int len)
{
  int n = 0;
  for (int j = 0; j < len; j++) {
    n += *p++;
    if (n > 255) {
      n++;
      n &= 255;
    }
  }
  return n;
}

int hp75_check_roms(hp75_t *m, char *report, size_t len)
{
  int bad = 0;
  size_t used = 0;
  SET(m);
#define OUT(...)                                                               \
  do {                                                                         \
    if (report && used < len)                                                  \
      used += snprintf(report + used, len - used, __VA_ARGS__);                \
  } while (0)
  OUT("00 SYSROM ");
  for (int i = 0; i < 3; i++) {
    int n = chunk_sum(m->sysrom + i * 0x2000, 0x2000);
    OUT(" %d%s", i + 1, n == 255 ? "G" : "B");
    bad += n != 255;
  }
  /* the last chunk without the I/O page */
  int n = chunk_sum(m->sysrom + 0x6000, 0x2000 - 256);
  OUT(" 4%s\n", n == 255 ? "G" : "B");
  bad += n != 255;
  for (int i = 0; i < HP75_MAX_MODULES && device75[i].type; i++) {
    if (device75[i].type != 'O')
      continue;
    OUT("%02X %-8s", device75[i].sltaddr, device75[i].name);
    for (int k = 0; k < device75[i].kb / 8; k++) {
      n = chunk_sum(device75[i].data + k * 0x2000, 0x2000);
      OUT(" %d%s", k + 1, n == 255 ? "G" : "B");
      bad += n != 255;
    }
    OUT("\n");
  }
#undef OUT
  return bad;
}

/* The state code names hp75_t fields directly. */
#undef regCPU
#undef regARP
#undef regDRP
#undef regE
#undef regFlags
#undef regROMslt
#undef lenDR
#undef timerstat
#undef compstat
#undef timer
#undef timer_l
#undef tcomp
#undef tcomp_l
#undef fintr
#undef fwrom
#undef regLCD
#undef regKey
#undef tab_seg
#undef rombank
#undef device75
#undef fdiag
#undef hpil_reg

/* ************************************************************* */
/* state                                                         */
/* ************************************************************* */

#define STATE_MAGIC "NPHP75S3"

typedef struct {
  uint8_t *p;
  const uint8_t *r;
  size_t n, len;
  bool ok;
} sbuf;

static void put(sbuf *b, const void *v, size_t n)
{
  if (b->p && b->n + n <= b->len)
    memcpy(b->p + b->n, v, n);
  b->n += n;
}
static void put32(sbuf *b, uint32_t v)
{
  uint8_t t[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16),
                  (uint8_t)(v >> 24)};
  put(b, t, 4);
}
static void get(sbuf *b, void *v, size_t n)
{
  if (b->n + n > b->len) {
    b->ok = false;
    memset(v, 0, n);
    return;
  }
  memcpy(v, b->r + b->n, n);
  b->n += n;
}
static uint32_t get32(sbuf *b)
{
  uint8_t t[4];
  get(b, t, 4);
  return t[0] | (t[1] << 8) | (t[2] << 16) | ((uint32_t)t[3] << 24);
}

static void state_io(const hp75_t *m, sbuf *w, sbuf *r)
{
  /* Fields in a fixed order. Exactly one of w and r is set. */
#define F8(x)                                                                  \
  do {                                                                         \
    if (w)                                                                     \
      put(w, &(x), 1);                                                         \
    else                                                                       \
      get(r, (void *)&(x), 1);                                                 \
  } while (0)
#define FI(x)                                                                  \
  do {                                                                         \
    if (w)                                                                     \
      put32(w, (uint32_t)(x));                                                 \
    else                                                                       \
      *(uint32_t *)&(x) = get32(r);                                            \
  } while (0)
#define FB(x, n)                                                               \
  do {                                                                         \
    if (w)                                                                     \
      put(w, (x), (n));                                                        \
    else                                                                       \
      get(r, (void *)(x), (n));                                                \
  } while (0)
  hp75_t *mm = (hp75_t *)m;
  FB(mm->regCPU.byt, sizeof mm->regCPU.byt);
  F8(mm->regARP);
  F8(mm->regDRP);
  F8(mm->regE);
  F8(mm->regFlags);
  F8(mm->regROMslt);
  FI(mm->lenDR);
  FI(mm->timerstat);
  FI(mm->compstat);
  FI(mm->timer);
  FI(mm->timer_l);
  FI(mm->tcomp);
  FI(mm->tcomp_l);
  FI(mm->fintr);
  FB(mm->regLCD, sizeof mm->regLCD);
  FI(mm->regKey);
  FB(mm->sysrom + 0x7f00, 256); /* the I/O page */
  FB(mm->ram, sizeof mm->ram);
  uint8_t flags8 = (mm->deep_sleep ? 1 : 0) | (mm->light_sleep ? 2 : 0) |
                   (mm->ram_module ? 4 : 0);
  F8(flags8);
  if (r) {
    mm->deep_sleep = flags8 & 1;
    mm->light_sleep = (flags8 & 2) != 0;
    mm->ram_module = (flags8 & 4) != 0;
  }
  FB(mm->hpil_reg, sizeof mm->hpil_reg);
  /* PMS RAM modules keep their contents in the state */
  for (int i = 0; i < HP75_MAX_MODULES && mm->device75[i].type; i++)
    if (mm->device75[i].type == 'A')
      FB(mm->device75[i].data, (size_t)mm->device75[i].kb * 1024);
  /* the Expansion Pod: its MEMIC and its electronic disc */
  FI(mm->pod_kb);
  if (mm->pod_kb != 0 && mm->pod_kb != 32 && mm->pod_kb != 64) {
    if (r)
      r->ok = false;
    mm->pod_kb = 0;
  }
  FB(mm->pod_reg, sizeof mm->pod_reg);
  FB(mm->pod_sts, sizeof mm->pod_sts);
  FI(mm->pod_memic);
  FB(mm->pod_mem, (size_t)mm->pod_kb * 1024);
#undef F8
#undef FI
#undef FB
}

size_t hp75_state_size(const hp75_t *m)
{
  sbuf w = {0};
  put(&w, STATE_MAGIC, 8);
  state_io(m, &w, NULL);
  return w.n;
}

size_t hp75_state_save(const hp75_t *m, uint8_t *buf, size_t len)
{
  sbuf w = {buf, NULL, 0, len, true};
  put(&w, STATE_MAGIC, 8);
  state_io(m, &w, NULL);
  return w.n <= len ? w.n : 0;
}

bool hp75_state_load(hp75_t *m, const uint8_t *buf, size_t len)
{
  SET(m);
  if (len < 8 || memcmp(buf, STATE_MAGIC, 8))
    return false;
  sbuf r = {NULL, buf, 8, len, true};
  /* load into a copy, so that a bad blob changes nothing */
  hp75_t *tmp = malloc(sizeof *tmp);
  if (!tmp)
    return false;
  memcpy(tmp, m, sizeof *tmp);
  state_io(tmp, NULL, &r);
  if (!r.ok || r.n != len) {
    /* PMS module data pointers are shared with m: restore them */
    free(tmp);
    return false;
  }
  memcpy(m, tmp, sizeof *m);
  free(tmp);
  SET(m);
  hp75_map_ram(m);
  selectbank(m->regROMslt);
  if (!m->regROMslt)
    default_bank();
  hp75_fetch_invalidate();
  return true;
}
