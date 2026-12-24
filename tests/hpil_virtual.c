/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Virtual HP-IL interoperability: the real HP-IL ROM (82160A, HPIL.MOD)
   on a 41cv drives ILVideo (HP-82163A video) and ILDoslink (DOSLINK file
   import/export) peers (tests/hpil_ildev.c) through Nonpareil's virtual
   HP-IL TCP link, the same framing as Christoph Giesselink's Virtual
   HP-IL programs. Covers the wire protocol (2-byte big-endian frames,
   two-connection loop), the loop configuration the ROM performs at power
   on, AUTOIO printing to the video device, and manual-device export and
   import through the doslink device. With the HP-IL Development Module
   (HPIL-DEV.MOD) it also checks the frame-level identification exchange.
   usage: np-hpil-virtual-test <41cv.kml> <HPIL.MOD> <output-dir> [HPIL-DEV.MOD] */
#include "app.h"
#include "arch.h"
#include "digit_ops.h"
#include "proc_int.h"
#include "proc_nut.h"
#include "hpil_ildev.h"
#include "hpil_tcp.h"
#include "memory_edit.h"
#include "elapsed_time_us.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hpil_loop.h"

static np_hpil_loop loop_;
static uint16_t peer_frame(uint16_t frame) {
  return np_hpil_loop_frame(&loop_, frame);
}
static void run_cycles(uint64_t cycles) {
  while (cycles) {
    uint64_t step = cycles < 4 ? cycles : 4;
    sim_advance(a->sim, step);
    cycles -= step;
    pump();
  }
}
static void video_row(int row, char out[NP_ILVIDEO_COLS + 1]) {
  np_hpil_ilvideo_row(&loop_.video, row, out);
}
static void say(const char *what) {
  fprintf(stderr, "  %-34s [%s] frames=%lu\n", what, lcd(), loop_.frames);
  char row[NP_ILVIDEO_COLS + 1];
  for (int i = 0; i < 3; i++) {
    video_row(i, row);
    fprintf(stderr, "    video row %d [%s]\n", i, row);
  }
}
static void xeq(const char *name, double seconds) {
  key(32); alpha(name);
  for (int i = 0; i < 200 && shows("XEQ"); i++) run(0.1);
  run(seconds);
  fprintf(stderr, "  XEQ %-30s [%s] frames=%lu\n", name, lcd(), loop_.frames);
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
static double y_value(void) { return value(ram(2)); }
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

/* Reference behaviour vectors for the device port (IldevBase, Vid32Dev and
   DosLinkDev), checked without the calculator so every environment the test
   runs in pins the same device behaviour. */
static uint16_t unit_frame(np_hpil_ildev *d, uint16_t frame) {
  return np_hpil_ildev_frame(d, frame);
}
static void unit_video_text(np_hpil_ilvideo *v, const char *s) {
  for (; *s; s++) unit_frame(&v->dev, (uint16_t)(uint8_t)*s);
}
static void device_unit_checks(void) {
  np_hpil_ilvideo v;
  np_hpil_ildoslink d;
  char row[NP_ILVIDEO_COLS + 1];
  const uint8_t infile[] = "IMPORT TEST\r\n-42.5\r\n";

  /* AAD assigns the first free address and increments the frame; a device
     that already has an address leaves the frame alone (AAD 31 stays). */
  np_hpil_ilvideo_init(&v);
  CHECK(unit_frame(&v.dev, 0x581) == 0x582 && v.dev.il.addr == 0x81);
  CHECK(unit_frame(&v.dev, 0x582) == 0x582);        /* already assigned */
  CHECK(unit_frame(&v.dev, 0x49a) == 0x49a);        /* AAU -> default 31 */
  CHECK(v.dev.il.addr == 31);

  /* SAI answers with the accessory ID, then EOT for the filler. */
  np_hpil_ilvideo_init(&v);
  unit_frame(&v.dev, 0x581);                        /* AAD 01: addr 0x81 */
  unit_frame(&v.dev, 0x441);                        /* TAD 01 */
  CHECK(v.dev.il.fstate == 0x40);
  CHECK(unit_frame(&v.dev, 0x563) == 48);           /* SAI -> AID */
  CHECK(v.dev.il.fstate == 0x41);
  CHECK(unit_frame(&v.dev, 48) == 0x540);           /* echoed filler -> EOT */
  CHECK(unit_frame(&v.dev, 0x45f) == 0x45f);        /* UNT */
  CHECK(!(v.dev.il.fstate & 0x40));

  /* SST: one zero status byte (CIldevBase::GetILStatus), then EOT. */
  np_hpil_ilvideo_init(&v);
  unit_frame(&v.dev, 0x581);
  unit_frame(&v.dev, 0x441);
  CHECK(unit_frame(&v.dev, 0x561) == 0);
  CHECK(unit_frame(&v.dev, 0) == 0x540);

  /* SDI streams the device ID and ends with EOT instead of the NUL. */
  np_hpil_ildoslink_init(&d, infile, sizeof infile - 1);
  unit_frame(&d.dev, 0x582);                        /* AAD 02: addr 0x82 */
  unit_frame(&d.dev, 0x442);                        /* TAD 02 */
  CHECK(unit_frame(&d.dev, 0x562) == 'D');
  const char *rest = "OSLINK";
  uint8_t echo = 'D';
  for (const char *p = rest; *p; p++) {
    CHECK(unit_frame(&d.dev, echo) == (uint8_t)*p);
    echo = (uint8_t)*p;
  }
  CHECK(unit_frame(&d.dev, echo) == 0x540);         /* end of ID */
  unit_frame(&d.dev, 0x45f);

  /* Terminal: text, CR/LF, wrap with automatic CR LF suppression. */
  np_hpil_ilvideo_init(&v);
  unit_frame(&v.dev, 0x581);
  unit_frame(&v.dev, 0x421);                        /* LAD 01 */
  unit_video_text(&v, "AB");
  CHECK(v.x == 2 && v.y == 0);
  np_hpil_ilvideo_row(&v, 0, row);
  CHECK(row[0] == 'A' && row[1] == 'B');
  unit_frame(&v.dev, 13);                           /* CR */
  unit_frame(&v.dev, 10);                           /* LF */
  CHECK(v.x == 0 && v.y == 1);
  unit_frame(&v.dev, 8);                            /* BS: cursor left */
  CHECK(v.x == NP_ILVIDEO_COLS - 1 && v.y == 0);
  unit_frame(&v.dev, 27); unit_frame(&v.dev, 'H');  /* ESC H: home */
  CHECK(v.x == 0 && v.y == 0);
  unit_video_text(&v, "XYZ");
  unit_frame(&v.dev, 27); unit_frame(&v.dev, 'J');  /* clear from cursor (at 3,0) */
  np_hpil_ilvideo_row(&v, 0, row);
  CHECK(!strncmp(row, "XYZ ", 4));
  unit_frame(&v.dev, 27); unit_frame(&v.dev, 'E');  /* ESC E: clear all */
  np_hpil_ilvideo_row(&v, 0, row);
  CHECK(row[0] == ' ' && v.x == 0 && v.y == 0);
  /* 32 columns exactly: the 32nd character wraps to the next line and
     sets the automatic CR LF flag, so the LF that follows the wrap (part
     of the sender's CR LF line end) is ignored; the next character lands
     at the start of the new line. A displayable character after the wrap
     clears the flag again, so a further LF moves down one line. */
  for (int i = 0; i < 32; i++) unit_frame(&v.dev, 'A');
  unit_frame(&v.dev, 10);                           /* suppressed: still row 1 */
  unit_frame(&v.dev, 'B');
  np_hpil_ilvideo_row(&v, 0, row);
  CHECK(row[0] == 'A' && row[NP_ILVIDEO_COLS - 1] == 'A');
  np_hpil_ilvideo_row(&v, 1, row);
  CHECK(row[0] == 'B' && row[1] == ' ');
  unit_frame(&v.dev, 'C');                          /* flag cleared */
  unit_frame(&v.dev, 10);                           /* evaluated: row 2 */
  unit_frame(&v.dev, 'D');                          /* column stays at 2 */
  np_hpil_ilvideo_row(&v, 2, row);
  CHECK(row[0] == ' ' && row[2] == 'D');
  /* ESC %: cursor to column 5 row 2. */
  unit_frame(&v.dev, 27); unit_frame(&v.dev, '%');
  unit_frame(&v.dev, 5); unit_frame(&v.dev, 2);
  CHECK(v.x == 5 && v.y == 2);
  unit_frame(&v.dev, 27); unit_frame(&v.dev, 'S');  /* roll up */
  np_hpil_ilvideo_row(&v, 0, row);
  CHECK(row[0] == 'B' && row[1] == 'C');            /* old row 1 on top */

  /* Doslink: listener data appends to the export file, SDC closes it so
     the next write overwrites; the talker reads the import file to its
     end and starts over after SDC. */
  np_hpil_ildoslink_init(&d, infile, sizeof infile - 1);
  unit_frame(&d.dev, 0x582);                        /* AAD 02 */
  unit_frame(&d.dev, 0x422);                        /* LAD 02 */
  unit_frame(&d.dev, 'h'); unit_frame(&d.dev, 'i');
  CHECK(d.out_len == 2 && d.out[0] == 'h');
  unit_frame(&d.dev, 0x404);                        /* SDC: close export */
  unit_frame(&d.dev, 'o');
  CHECK(d.out_len == 1 && d.out[0] == 'o');         /* overwritten */
  unit_frame(&d.dev, 0x43f);                        /* UNL */
  unit_frame(&d.dev, 0x442);                        /* TAD 02 */
  CHECK(unit_frame(&d.dev, 0x560) == 'I');          /* SDA: first byte */
  CHECK(d.dev.il.fstate == 0x42);
  for (int i = 1; i < (int)(sizeof infile - 1); i++)
    CHECK(unit_frame(&d.dev, infile[i - 1]) == infile[i]);
  CHECK(unit_frame(&d.dev, infile[sizeof infile - 2]) == 0x540);  /* EOF -> EOT */
  unit_frame(&d.dev, 0x414);                        /* DCL: rewind import */
  CHECK(unit_frame(&d.dev, 0x560) == 'I');
  fprintf(stderr, "  device unit vectors: PASS\n");
}

static const uint8_t doslink_in[] = "IMPORT TEST\r\n-42.5\r\n";

int main(int argc, char **argv) {
  if (argc != 4 && argc != 5) return 2;
  device_unit_checks();
  a = np_open(argv[1]);
  if (!a) return 1;
  rate = calcdef_get_clock_frequency(sim_get_calcdef(a->sim)) /
         get_arch_info(calcdef_get_arch(sim_get_calcdef(a->sim)))->word_length;
  CHECK(np_module_load(a, argv[2]) && a->hpil_chip);
  char path[1024];
  snprintf(path, sizeof path, "%s/frames.log", argv[3]);
  np_hpil_loop_init(&loop_, doslink_in, sizeof doslink_in - 1);
  FILE *log = fopen(path, "w");
  CHECK(log);
  loop_.log = log;
  open_loop();
  run(1);
  key(1); run(1); key(1); run(2);
  say("power on with HP-IL");
  /* The ROM configures the loop by itself: both devices get auto
     addresses, video first (the loop order the peer implements). */
  CHECK(loop_.video.dev.il.addr == 0x81);
  CHECK(loop_.doslink.dev.il.addr == 0x82);
  CHECK(loop_.frames > 100);
  if (argc == 5) {
    /* Frame-level checks with the HP-IL Development Module, right after
       power on when the interface is freshly configured (the module's
       interrogation functions are sensitive to earlier manual I/O). */
    CHECK(np_module_load(a, argv[4]));
    xeq("AAU", 3);
    CHECK(loop_.video.dev.il.addr == 31);           /* DEFADDR of ILVideo */
    CHECK(loop_.doslink.dev.il.addr == 29);         /* DEFADDR of ILDoslink */
    text("1"); xeq("AAD", 3);
    CHECK(loop_.video.dev.il.addr == 0x81);
    CHECK(loop_.doslink.dev.il.addr == 0x82);
    /* SAI against the video device: the wire exchange completes (the
       device answers with its accessory ID 48 and the EOT handshake
       follows), but the development module then reports NO RESPONSE (-4):
       its printer follow-up, which runs whenever a printer class device
       (accessory IDs 32..63, the real ILVideo among them) is on the loop,
       does not complete - for a printer target it fails after the
       exchange, for other targets the SAI is not even sent. With the
       printer class device absent the same functions succeed, so this is
       the module's own 1982 printer handling, not a framing problem. */
    text("1"); xeq("TAD", 3);
    CHECK(loop_.video.dev.il.fstate == 0x40);       /* addressed talker */
    unsigned long said = loop_.video.dev.il.sai_replies;
    xeq("SAI", 8);
    fprintf(stderr, "  DEV SAI video: X=%.10g Y=%.10g [%s] device replies %lu\n",
            x_value(), y_value(), lcd(), loop_.video.dev.il.sai_replies);
    CHECK(loop_.video.dev.il.sai_replies > said);   /* exchange happened */
    CHECK(x_value() == -4);                         /* module reports NO RESPONSE */
    xeq("UNT", 3);
    text("2"); xeq("TAD", 3);
    CHECK(loop_.doslink.dev.il.fstate == 0x40);
    xeq("UNT", 3);
    key(1); run(1); key(1); run(2);                 /* power cycle: reconfigure */
    say("power cycled after DEV checks");
  }

  /* AUTOIO printing: the printer-class video device receives PRX and PRA
     output, formatted exactly as the HP-41 prints it. */
  xeq("AUTOIO", 2);
  text("12345"); run(0.5);
  xeq("PRX", 8);
  char row[NP_ILVIDEO_COLS + 1];
  video_row(0, row);
  fprintf(stderr, "  PRX row 0 [%s]\n", row);
  CHECK(!strncmp(row, " 12,345.0000 ***", 16) && row[16] == ' ');
  alpha("HPIL VIDEO TEST"); xeq("PRA", 8);
  video_row(1, row);
  fprintf(stderr, "  PRA row 1 [%s]\n", row);
  CHECK(!strncmp(row, "HPIL VIDEO TEST", 15) && row[15] == ' ');
  CHECK(loop_.video.bytes_in == strlen(" 12,345.0000 ***") + 2 +
                                strlen("HPIL VIDEO TEST") + 2);

  /* Doslink export under manual control: PRA to the selected device. */
  xeq("MANIO", 2);
  text("2"); xeq("SELECT", 3);
  alpha("EXPORT TEST 41"); xeq("PRA", 8);
  CHECK(loop_.doslink.out_len == 16);
  CHECK(!memcmp(loop_.doslink.out, "EXPORT TEST 41\r\n", 16));

  /* Doslink import: INA reads the first line into ALPHA (shown by PRA),
     IND parses the numeric second line into X. */
  xeq("INA", 8);
  fprintf(stderr, "  INA in_pos %zu of %zu\n", loop_.doslink.in_pos, loop_.doslink.in_len);
  CHECK(loop_.doslink.in_pos == 13);                /* through CR LF */
  xeq("PRA", 8);
  CHECK(loop_.doslink.out_len == 16 + 13);
  CHECK(!memcmp(loop_.doslink.out, "EXPORT TEST 41\r\nIMPORT TEST\r\n", 29));
  xeq("IND", 8);
  expect_x(-42.5, "IND: numeric import");
  CHECK(loop_.doslink.in_pos == sizeof doslink_in - 1);

  /* Auto IDY keeps flowing through both devices unchanged; the link must
     stay up through the whole run. */
  run(2);
  CHECK(strstr(np_hpil_tcp_status(link_), "Connected"));
  fprintf(stderr, "  status: %s\n", np_hpil_tcp_status(link_));

  /* Artifacts for offline inspection. */
  write_file(argv[3], "doslink-out.bin", loop_.doslink.out, loop_.doslink.out_len);
  snprintf(path, sizeof path, "%s/video-screen.txt", argv[3]);
  FILE *screen = fopen(path, "w");
  CHECK(screen);
  for (int i = 0; i < NP_ILVIDEO_ROWS; i++) {
    video_row(i, row);
    fprintf(screen, "%s\n", row);
  }
  fclose(screen);
  fprintf(stderr, "frames %lu; video bytes %lu; doslink out %lu in %lu\n",
          loop_.frames, loop_.video.bytes_in, loop_.doslink.bytes_out,
          loop_.doslink.bytes_in);
  fclose(log);
  CLOSE(to_peer); CLOSE(from_peer);
  np_close(a);
  printf("hpil virtual devices: PASS\n");
  return 0;
}
