/* SPDX-License-Identifier: GPL-2.0-or-later */
/* V41 parity: the real HP-IL ROM (82160A, HPIL.MOD) on a 41CX drives a
   headless HP9114B LIF disc (tests/hpil_disc.c) through Nonpareil's virtual
   HP-IL TCP link: NEWM, CREATE, WRTR/READR, WRTP/READP, DIR. The LIF image is
   written for offline validation (tools/test_hpil_mass_storage.py).
   usage: np-hpil-mass-storage-test <41cx.kml> <HPIL.MOD> <output-dir> */
#include "app.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_nut.h"
#include "hpil_disc.h"
#include "hpil_tcp.h"
#include "memory_edit.h"
#include "elapsed_time_us.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdatomic.h>
#include "hpil_loop.h"

static np_hpil_disc disc;
static unsigned char image[2464 * 256];
static unsigned long peer_frames;
static uint16_t peer_frame(uint16_t frame) {
  peer_frames++;
  return np_hpil_disc_frame(&disc, frame);
}

/* The peer as a separate thread, like ILPer in another process. */
static atomic_bool peer_stop;
#ifdef _WIN32
static DWORD WINAPI peer_thread(LPVOID unused) {
  (void)unused;
  while (!peer_stop) { serve_peer(); Sleep(0); }
  return 0;
}
#else
#include <pthread.h>
#include <sys/select.h>
static void *peer_thread(void *unused) {
  (void)unused;
  while (!peer_stop) {
    fd_set r; FD_ZERO(&r); FD_SET(to_peer, &r);
    struct timeval t = {0, 20000};
    if (select(to_peer + 1, &r, NULL, NULL, &t) > 0) serve_peer();
  }
  return NULL;
}
#endif
static bool scope_mode;
static void scope_pump(void);
/* Runs the calculator in short slices with the loop serviced between them. */
static void run_cycles(uint64_t cycles) {
  while (cycles) {
    uint64_t step = cycles < 4 ? cycles : 4;
    sim_advance(a->sim, step);
    cycles -= step;
    if (scope_mode) scope_pump(); else pump();
  }
}
static void say(const char *what) { fprintf(stderr, "  %-34s [%s] frames=%lu\n", what, lcd(), peer_frames); }
/* XEQ by name and wait until the function finishes (display stops changing
   from the busy state and the calculator is idle). */
static void xeq(const char *name, double seconds) {
  key(32); alpha(name);
  for (int i = 0; i < 200 && shows("XEQ"); i++) run(0.1);   /* name search through the modules */
  run(seconds);
  fprintf(stderr, "  XEQ %-30s [%s] frames=%lu\n", name, lcd(), peer_frames);
}
static uint64_t ram(int address) { uint64_t v = 0; CHECK(sim_read_ram(a->sim, address, &v)); return v; }
static uint64_t bcd(uint64_t v) { uint64_t d = 0, m = 1; while (v) { d += (v & 15) * m; m *= 10; v >>= 4; } return d; }
static double value(uint64_t x) {
  int e = (int)bcd(x & 0xff);
  if (((x >> 8) & 15) == 9) e = -(100 - e);
  double m = 0;
  for (int i = 12; i >= 3; i--) m = m * 10 + (double)((x >> (4 * i)) & 15);
  double v = m / 1e9 * pow(10, e);
  return ((x >> 52) & 15) == 9 ? -v : v;
}
static double x_value(void) { return value(ram(3)); }
static void expect_x(double want, const char *what) {
  double got = x_value();
  fprintf(stderr, "  %-34s X=%.10g want %.10g\n", what, got, want);
  CHECK(fabs(got - want) <= 1e-9 * (fabs(want) > 1 ? fabs(want) : 1));
}
static void write_file(const char *dir, const char *name, const void *data, size_t size) {
  char path[1024];
  snprintf(path, sizeof path, "%s/%s", dir, name);
  FILE *f = fopen(path, "wb");
  CHECK(f && fwrite(data, 1, size, f) == size);
  fclose(f);
}

static int dev_case(const char *dir);
int main(int argc, char **argv) {
  if (argc != 4 && argc != 5) return 2;
  a = np_open(argv[1]);
  if (!a) return 1;
  rate = calcdef_get_clock_frequency(sim_get_calcdef(a->sim)) /
         get_arch_info(calcdef_get_arch(sim_get_calcdef(a->sim)))->word_length;
  CHECK(np_module_load(a, argv[2]) && a->hpil_chip);
  if (argc == 5) {
    CHECK(np_module_load(a, argv[4]));
    return dev_case(argv[3]);
  }
  char path[1024];
  snprintf(path, sizeof path, "%s/frames.log", argv[3]);
  disc.log = NULL;
  np_hpil_disc_init(&disc, image, 77, 2, 16);
  memset(image, 0, sizeof image);                 /* blank, never-initialized medium */
  FILE *log = fopen(path, "w");
  CHECK(log);
  disc.log = log;
  open_loop();
  run(1);
  key(1); run(1); key(1); run(2);                 /* OFF/ON: the HP-IL ROM configures the loop */
  say("power on with HP-IL");
  key(32); alpha("SIZE"); run(0.5); text("010"); run(1);   /* SIZE 010 = file size below */
  say("SIZE 010");
  fprintf(stderr, "  disc address %02X aid %02X\n", disc.addr, disc.aid);

  /* NEWM: initialize the medium with 64 directory entries (owner's manual). */
  text("64"); xeq("NEWM", 2);
  if (shows("NEWM _")) { text("064"); run(20); say("NEWM 064 answered"); }
  CHECK(image[0] == 0x80 && image[1] == 0x00);
  fprintf(stderr, "  NEWM: header fixes applied 0x%X, formats %lu, writes %lu\n",
          disc.header_fixes, disc.formats, disc.sector_writes);

  /* Data registers R00..R04 = 1.5, -2, 3E10, 4, 5 -> CREATE/WRTR. */
  static const char *values[5] = {"1.5", "2", "3", "4", "5"};
  for (int i = 0; i < 5; i++) {
    text(values[i]);
    if (i == 1) key(42);                          /* CHS */
    if (i == 2) { key(43); text("10"); }          /* 3E10 */
    key(33); text("0"); char r[2] = {(char)('0' + i), 0}; text(r);
    run(0.3);
  }
  say("R00..R04 stored");
  alpha("DATA"); text("10"); xeq("CREATE", 20);
  alpha("DATA"); xeq("WRTR", 20);
  xeq("CLRG", 0.5);
  key(34); text("02"); run(0.3); expect_x(0, "CLRG R02");
  alpha("DATA"); xeq("READR", 20);
  for (int i = 0; i < 5; i++) {
    key(34); text("0"); char r[2] = {(char)('0' + i), 0}; text(r); run(0.3);
    static const double want[5] = {1.5, -2, 3e10, 4, 5};
    char what[32]; snprintf(what, sizeof what, "READR R%02d", i);
    expect_x(want[i], what);
  }

  /* Program AB: LBL "AB" 2 * END -> WRTP, CLP, READP, run. */
  key(3); run(0.5); say("PRGM");                  /* PRGM */
  shift_key(34); run(0.3); say("GTO");            /* GTO . . = new program space */
  key(83); run(0.3); say("GTO ."); key(83); run(2); say("GTO ..");
  shift_key(33); run(0.3); say("LBL"); alpha_arg("AB"); run(0.5); say("LBL AB");
  text("2"); run(0.3); key(71); run(0.3); say("2 *");
  key(3); run(0.5);
  say("program AB entered");
  alpha("AB"); xeq("WRTP", 20);
  key(32); alpha("CLP");
  for (int i = 0; i < 200 && !shows("CLP _"); i++) run(0.05);
  CHECK(shows("CLP _"));
  idle();
  alpha_arg("AB");
  for (int i = 0; i < 100 && shows("CLP"); i++) run(0.1);
  say("CLP AB");
  key(32); alpha("AB"); for (int i = 0; i < 100 && shows("XEQ"); i++) run(0.1); run(0.5);
  say("XEQ AB after CLP");
  CHECK(shows("NONEXISTENT"));
  key(44); run(0.3);
  alpha("AB"); xeq("READP", 20);
  text("21"); key(32); alpha("AB"); run(2);
  expect_x(42, "READP AB, XEQ AB with 21");

  /* DIR with no printer: entries are shown on the display. */
  char lines[32][16]; int count = 0; char last[32] = "";
  key(32); alpha("DIR");
  for (double t = 0; t < 30 && count < 32; t += 0.02) {
    run(0.02);
    char now[32]; snprintf(now, sizeof now, "%s", lcd());
    for (int i = (int)strlen(now) - 1; i >= 0 && now[i] == ' '; i--) now[i] = 0;
    char *s = now; while (*s == ' ') s++;
    if (*s && strcmp(s, last)) {
      snprintf(last, sizeof last, "%s", s);
      snprintf(lines[count++], 16, "%s", s);
      fprintf(stderr, "    DIR LCD [%s]\n", s);
    }
  }
  CHECK(count >= 2 && !strncmp(lines[0], "DATA", 4) && strstr(lines[0], "DA") &&
        !strncmp(lines[1], "AB", 2) && strstr(lines[1], "PR"));

  /* Application pacing: np_tick at 60 Hz polls the link twice per tick, as
     the Win32/Android frontends do with an external peer such as ILPer. */
  key(44); run(0.5);
  unsigned long before = peer_frames;
  key(32); alpha("DIR");
  int paced = 0; last[0] = 0;
  double paced_seconds = 0;
#ifdef _WIN32
  HANDLE thread = CreateThread(NULL, 0, peer_thread, NULL, 0, NULL);
#else
  pthread_t thread; CHECK(!pthread_create(&thread, NULL, peer_thread, NULL));
#endif
  uint64_t wall0 = get_elapsed_time_us();
  for (int t = 0; t < 60 * 600 && paced < 3; t++) {
    np_tick(a, 1.0 / 60);
    paced_seconds = (t + 1) / 60.0;
    char now[32]; snprintf(now, sizeof now, "%s", lcd());
    for (int i = (int)strlen(now) - 1; i >= 0 && now[i] == ' '; i--) now[i] = 0;
    char *s = now; while (*s == ' ') s++;
    if (*s && strcmp(s, last)) {
      snprintf(last, sizeof last, "%s", s);
      fprintf(stderr, "    paced DIR t=%.2fs [%s]\n", t / 60.0, s);
      if (!strncmp(s, "DATA", 4) || !strncmp(s, "AB", 2)) paced++;
      if (paced == 2) break;
    }
  }
  peer_stop = 1;
#ifdef _WIN32
  WaitForSingleObject(thread, INFINITE);
#else
  pthread_join(thread, NULL);
#endif
  fprintf(stderr, "  paced DIR: %.2f s of ticks, %.3f s wall, %lu frames\n", paced_seconds,
          (get_elapsed_time_us() - wall0) / 1e6, peer_frames - before);
  CHECK(paced == 2);
  CHECK(paced_seconds < 10);
  write_file(argv[3], "hpil-disc.lif", image, sizeof image);
  CHECK(disc.header_seen);
  write_file(argv[3], "header-as-sent.bin", disc.header_as_sent, 256);
  fprintf(stderr, "frames %lu; DDL:", peer_frames);
  for (int i = 0; i < 32; i++) if (disc.ddl[i]) fprintf(stderr, " %d=%lu", i, disc.ddl[i]);
  fprintf(stderr, "; DDT:");
  for (int i = 0; i < 32; i++) if (disc.ddt[i]) fprintf(stderr, " %d=%lu", i, disc.ddt[i]);
  fprintf(stderr, "; sectors read %lu written %lu\n", disc.sector_reads, disc.sector_writes);
  fclose(log);
  CLOSE(to_peer); CLOSE(from_peer);
  np_close(a);
  printf("hpil mass storage: PASS\n");
  return 0;
}

/* Only the second byte advances the link's receive count. A completed
   send on the peer doesn't imply that either byte is at the calculator. */
static unsigned long long received_frames(void) {
  unsigned long long count;
  const char *received = strstr(np_hpil_tcp_status(link_), ", received ");
  CHECK(received && sscanf(received, ", received %llu", &count) == 1);
  return count;
}

static void inject(uint16_t frame) {
  uint8_t b[2] = {(uint8_t)(frame >> 8), (uint8_t)frame};
  unsigned long long before = received_frames();
  CHECK(send(from_peer, (const void *)b, 2, 0) == 2);
  /* Start the ROM's 1.5 seconds only after the whole frame arrives.
     Wait for socket readiness without advancing or re-keying the ROM. */
  const uint64_t deadline = get_elapsed_time_us() + 2000000;
  while (received_frames() == before) {
    uint64_t now = get_elapsed_time_us();
    CHECK(now < deadline);
    np_hpil_tcp_wait(link_, (unsigned)(deadline - now));
  }
  CHECK(received_frames() == before + 1);
}
static unsigned long scope_back[64];
static int scope_count;
/* SCOPE: the peer is a frame source; whatever the calculator retransmits is
   collected instead of being processed by the disc. */
static int scope_read(void) {
  uint8_t bytes[64];
  int n = (int)recv(to_peer, (void *)bytes, sizeof bytes, 0);
  for (int i = 0; i < n; i++) {
    half[half_count++] = bytes[i];
    if (half_count < 2) continue;
    half_count = 0;
    if (scope_count < 64) scope_back[scope_count++] = (unsigned long)(half[0] << 8 | half[1]);
  }
  return n;
}
static void scope_pump(void) {
  np_hpil_tcp_poll(link_);
  scope_read();
  np_hpil_tcp_poll(link_);
}
/* The ROM gets its original cycle budget to send the frame. TCP delivery to
   the peer runs on wall time, so finish reading that stream before checking
   the frame count. Keep the simulator stopped here. */
static void scope_wait_for_return(int expected_count) {
  const uint64_t deadline = get_elapsed_time_us() + 2000000;
  while (scope_count < expected_count) {
    uint64_t now = get_elapsed_time_us();
    if (now >= deadline) break;
    uint64_t remaining = deadline - now;
    struct timeval timeout = {(long)(remaining / 1000000), (long)(remaining % 1000000)};
    fd_set ready;
    FD_ZERO(&ready);
    FD_SET(to_peer, &ready);
    int selected = select((int)to_peer + 1, &ready, NULL, NULL, &timeout);
    CHECK(selected >= 0);
    if (!selected) break;
    CHECK(scope_read() > 0);
  }
}
static int dev_case(const char *dir) {
  char path[1024];
  snprintf(path, sizeof path, "%s/dev-frames.log", dir);
  np_hpil_disc_init(&disc, image, 77, 2, 16);
  memset(image, 0, sizeof image);
  FILE *log = fopen(path, "w");
  CHECK(log);
  disc.log = log;
  open_loop();
  run(1);
  key(1); run(1); key(1); run(2);
  say("power on with HP-IL + HP-IL DEV");
  /* Frame functions of the HP-IL Development module against the disc. */
  xeq("AAU", 2); CHECK(disc.addr == 2);                 /* AAU: default address */
  text("1"); xeq("AAD", 2); CHECK(disc.addr == 0x81);   /* AAD 01 taken by the disc */
  text("1"); xeq("TAD", 2); CHECK(disc.ilstate & 0x40); /* addressed talker */
  xeq("SAI", 2); expect_x(16, "DEV SAI: accessory ID (mass storage)");
  xeq("UNT", 2); CHECK(!(disc.ilstate & 0x40));
  text("1"); xeq("TAD", 2);
  xeq("SST", 2); expect_x(0, "DEV SST: drive status");
  xeq("UNT", 2);
  fflush(log);
  /* SCOPE: frames injected by the loop are shown and passed on. */
  key(32); alpha("SCOPE");
  for (int i = 0; i < 100 && shows("XEQ"); i++) run(0.1);
  scope_mode = true;
  run(1);
  say("SCOPE running");
  static const uint16_t frames[] = {0x441, 0x041, 0x242, 0x490, 0x563, 0x600, 0x4A5, 0x4C2, 0x581};
  CHECK(shows("SCOPE READY"));
  /* The module shows DAB/END data in decimal (0x41 -> 65). */
  static const char *const shown[] = {"TAD 01", "DAB 65", "END 66", "IFC", "SAI", "IDY 00",
                                      "DDL 05", "DDT 02", "AAD 01"};
  for (unsigned i = 0; i < sizeof frames / sizeof frames[0]; i++) {
    char m[16]; np_hpil_mnemonic(frames[i], m);
    inject(frames[i]);
    run(1.5);
    scope_wait_for_return((int)i + 1);
    fprintf(stderr, "  SCOPE inject %03X %-7s LCD [%s] retransmitted %03lX\n", frames[i], m, lcd(),
            scope_count > (int)i ? scope_back[i] : 0xfffUL);
    CHECK(shows(shown[i]));
    CHECK(scope_count == (int)i + 1 && scope_back[i] == frames[i]);
  }
  fclose(log);
  CLOSE(to_peer); CLOSE(from_peer);
  np_close(a);
  printf("hpil dev scope: PASS\n");
  return 0;
}
