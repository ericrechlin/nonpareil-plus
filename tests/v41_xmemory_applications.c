/* SPDX-License-Identifier: GPL-3.0-only */
/* V41 parity: published HP 82180A Extended Functions/Memory examples on
   the real 41C/CV (+EXT-FUNS.MOD) and 41CX ROMs, each with two 82181A
   EXT-MEM.MOD modules as the manual assumes (p24). Headless. See
   doc/native/v41-xmemory-applications.md for the page-cited oracles.
   usage: np-v41-xmemory-applications-test <kml> <case> <ext-funs.mod|builtin> <ext-mem.mod> */
#include "app.h"
#include "arch.h"
#include "memory_edit.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static np_app *a;
static const char *case_name;
#define CHECK(c)                                                               \
  do {                                                                         \
    if (!(c)) {                                                                \
      fprintf(stderr, "FAIL %s line %d: %s; display=[%s]\n", case_name,        \
              __LINE__, #c, np_display_text(a));                               \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
static double rate;
static void run(double seconds) { sim_advance(a->sim, (uint64_t)(seconds * rate)); }
static void key(int k) { sim_key(a->sim, k, true); sim_advance(a->sim, 1000); sim_key(a->sim, k, false); sim_advance(a->sim, 5000); }
static void shift_key(int k) { key(31); key(k); }
/* Numeric/normal-mode host keys (digits, '.', letters print the key). */
static void text(const char *s) {
  for (; *s; s++) { np_key(a, *s, true); sim_advance(a->sim, 1000); np_key(a, *s, false); sim_advance(a->sim, 5000); }
}
/* ALPHA-mode characters (the ALPHA keyboard of the 41 back faceplate, native/back_diagram.c):
   letters on their keys; space = 82; digits, '-' and '.' are shifted keys. */
static void atext(const char *s) {
  static const int digit[10] = {82, 72, 73, 74, 62, 63, 64, 52, 53, 54};
  for (; *s; s++) {
    if (*s >= 'A' && *s <= 'Z') { char c[2] = {(char)(*s - 'A' + 'a'), 0}; text(c); }
    else if (*s >= '0' && *s <= '9') shift_key(digit[*s - '0']);
    else if (*s == ' ') key(82);
    else if (*s == '-') shift_key(51);
    else if (*s == '.') shift_key(83);
    else { fprintf(stderr, "no ALPHA key for '%c'\n", *s); exit(2); }
  }
}
static void alpha(const char *s) { key(4); atext(s); key(4); }
static const char *lcd(void) { return np_display_text(a); }
static bool shows(const char *s) { return strstr(lcd(), s) != NULL; }
/* Waits until the XEQ prompt is gone and a busy (blank) display returns. */
static void settle(void) {
  for (int i = 0; i < 200 && shows("XEQ"); i++) run(0.05);
  run(0.3);
  for (int i = 0; i < 200 && !np_display_text(a)[strspn(np_display_text(a), " ")]; i++) run(0.05);
}
/* XEQ of a prompting function: returns once the prompt is shown. */
static void prompt(const char *name) {
  key(32); alpha(name);
  for (int i = 0; i < 200 && !shows("_"); i++) run(0.05);        /* e.g. "CLP _", "SIZE _ _ _" */
  CHECK(shows("_"));
}
static bool alpha_mode(void) { bool on = false; CHECK(np_mem_flag_read(a, 48, &on) == NP_MEM_OK); return on; }
/* ALPHA argument for a prompting function (CLP, GTO): ALPHA name ALPHA as
   published; when the ROM already turned ALPHA on (41CX), only type and end. */
static void alpha_arg(const char *s) { if (alpha_mode()) { atext(s); key(4); } else alpha(s); }
static void xeq(const char *name) { key(32); alpha(name); settle(); fprintf(stderr, "  XEQ %-8s -> [%s]\n", name, lcd()); }
static void say(const char *what) { fprintf(stderr, "  %-38s [%s]\n", what, lcd()); }
static uint64_t ram(int address) { uint64_t v = 0; CHECK(sim_read_ram(a->sim, address, &v)); return v; }
static uint64_t bcd_value(uint64_t v) { uint64_t d = 0, m = 1; while (v) { d += (v & 15) * m; m *= 10; v >>= 4; } return d; }
static double reg_value(uint64_t x) {
  int exp = (int)bcd_value(x & 0xff);
  if (((x >> 8) & 15) == 9) exp = -(100 - exp);
  double m = 0;
  for (int i = 12; i >= 3; i--) m = m * 10 + (double)((x >> (4 * i)) & 15);
  double v = m / 1e9 * pow(10, exp);
  return ((x >> 52) & 15) == 9 ? -v : v;
}
static double x_value(void) { return reg_value(ram(3)); }
static void expect_x(double want, const char *what) {
  double got = x_value(); fprintf(stderr, "  %-38s X=%.10g want %.10g\n", what, got, want);
  CHECK(fabs(got - want) <= 1e-9 * (fabs(want) > 1 ? fabs(want) : 1));
}
static void expect_alpha(const char *want, const char *what) {
  char got[NP_MEM_ALPHA_CAPACITY + 1]; CHECK(np_mem_alpha_read(a, got) == NP_MEM_OK);
  fprintf(stderr, "  %-38s ALPHA=[%s] want [%s]\n", what, got, want); CHECK(!strcmp(got, want));
}
/* Collects the distinct LCD texts shown while the calculator runs. */
static int collect(char lines[][16], int max, double seconds, const char *until) {
  int n = 0; char last[32] = "";
  for (double t = 0; t < seconds; t += 0.01) {
    run(0.01);
    const char *now = lcd();
    char trimmed[32]; snprintf(trimmed, sizeof trimmed, "%s", now);
    for (int i = (int)strlen(trimmed) - 1; i >= 0 && trimmed[i] == ' '; i--) trimmed[i] = 0;
    char *start = trimmed; while (*start == ' ') start++;
    if (*start && strcmp(start, last)) {
      snprintf(last, sizeof last, "%s", start);
      if (n < max) snprintf(lines[n], 16, "%s", start);
      fprintf(stderr, "    LCD %2d [%s]\n", n, start);
      n++;
      if (until && strstr(start, until)) break;
    }
  }
  return n;
}

/* p21: data file SAMPL-D, values stored through SAVEX assigned to Sigma+. */
static void build_sampl_d(void) {
  alpha("SAMPL-D"); text("20"); xeq("CRFLD"); expect_x(20, "p21 CRFLD SAMPL-D 20");
  shift_key(32); alpha("SAVEX"); key(11); run(0.5); say("p21 ASN SAVEX 11");
  key(2); run(0.3);                                             /* USER */
  static const char *v[] = {"19", "27", "46", "63", "109", "172", "281", "453", "734", "1187"};
  for (unsigned i = 0; i < 10; i++) { text(v[i]); key(11); run(0.3); }
  expect_x(1187, "p21 1187 SAVEX");
  shift_key(32); key(4); key(4); key(11); run(0.5); say("p21 ASN clears SAVEX");
}
/* p22: ASCII file SMPL-AS, records appended through APPREC on Sigma+. */
static const char *records[] = {"HARVEY KECK", "555-1234", "CARL LAFONG", "156-2332",
                                "BRUCE WAYNE", "205-4423", "WILLIAM BATSON", "602-9991"};
static bool user_mode(void) { bool on = false; CHECK(np_mem_flag_read(a, 27, &on) == NP_MEM_OK); return on; }
static void build_smpl_as(void) {
  if (!user_mode()) key(2);                                      /* p21 left USER mode on */
  key(4); atext("SMPL-AS"); key(4);
  text("20"); xeq("CRFLAS"); expect_x(20, "p22 CRFLAS SMPL-AS 20");
  shift_key(32); alpha("APPREC"); key(11); run(0.5); say("p22 ASN APPREC 11");
  for (unsigned i = 0; i < 8; i++) { alpha(records[i]); key(11); run(0.5); }
  say("p22 records appended");
  shift_key(32); key(4); key(4); key(11); run(0.5);
}
/* p23: program SAMPL-P lists SMPL-AS; SAVEP copies it to extended memory. */
static void pxeq(const char *name) { key(32); alpha(name); settle(); }
static void build_sampl_p(void) {
  key(3); shift_key(34); text("..");                            /* PRGM, GTO .. */
  shift_key(33); alpha("SAMPL-P");                              /* 01 LBL "SAMPL-P" */
  alpha("SMPL-AS");                                              /* 02 "SMPL-AS" */
  text("0");                                                     /* 03 0 */
  pxeq("SEEKPTA");                                               /* 04 SEEKPTA */
  shift_key(33); text("01"); run(0.3);                           /* 05 LBL 01 */
  pxeq("GETREC");                                                /* 06 GETREC */
  pxeq("AVIEW");                                                 /* 07 AVIEW */
  shift_key(34); text("01"); run(0.3);                           /* 08 GTO 01 */
  key(3); run(0.3); say("p23 program keyed");
  alpha("SAMPL-P"); xeq("SAVEP"); say("p23 SAVEP");
}
/* EMDIR scrolls each entry in; keep only complete "NAME Tnnn" lines. */
static void emdir(char lines[][16], int *n) {
  char raw[64][16]; key(32); alpha("EMDIR"); int all = collect(raw, 64, 20, NULL); *n = 0;
  for (int i = 0; i < all && i < 64; i++) {
    size_t l = strlen(raw[i]);
    if (l >= 6 && raw[i][l - 5] == ' ' && strchr("DAP", raw[i][l - 4]) &&
        raw[i][l - 3] >= '0' && raw[i][l - 3] <= '9' && raw[i][l - 1] >= '0' && raw[i][l - 1] <= '9')
      snprintf(lines[(*n)++], 16, "%s", raw[i]);
    if (*n == 8) break;
  }
}
/* The SAMPL-P file payload must be exactly the published program (p23)
   plus null padding: returns the published byte count matched. */
static unsigned check_program_file(void) {
  static const unsigned char want[] = {0xC0, 0x00, 0xF8, 0x00, 'S', 'A', 'M', 'P', 'L', '-', 'P',
    0xF7, 'S', 'M', 'P', 'L', '-', 'A', 'S', 0x10, 0xA6, 0x6B, 0x02, 0xA6, 0x54, 0x7E, 0xB2, 0x00};
  np_mem_xm_file f[8]; unsigned c = 0, at = 0, nulls = 0;
  CHECK(np_mem_xm_report(a, f, 8, &c) == NP_MEM_OK);
  for (unsigned i = 0; i < c; i++) if (f[i].is_program) {
    CHECK(!strcmp(f[i].name, "SAMPL-P") && f[i].checksum_ok);
    unsigned bytes = f[i].data_bytes - 1, seen = 0;     /* excluding the checksum byte */
    unsigned char end[3]; unsigned endn = 0;
    for (unsigned r = 2; seen < bytes; r++) {
      uint64_t v = 0; CHECK(np_mem_read_register(a, f[i].register_address - r, &v) == NP_MEM_OK);
      for (int b = 6; b >= 0 && seen < bytes; b--, seen++) {
        unsigned char byte = (v >> (8 * b)) & 0xff;
        if (at < sizeof want) { if (byte == 0 && want[at] != 0) { nulls++; continue; } CHECK(byte == want[at]); at++; }
        else if (byte == 0 && endn == 0) nulls++;
        else if (endn < 3) end[endn++] = byte;
      }
    }
    CHECK(at == sizeof want && endn == 3 && (end[0] & 0xf0) == 0xC0 && (end[2] & 0x0f) == 0x0d - (end[2] & 0x04) + (end[2] & 0x04));
    fprintf(stderr, "  SAMPL-P file: %u published bytes + END + %u null padding byte(s) = %u bytes\n",
            (unsigned)sizeof want, nulls, bytes);
    return bytes;
  }
  CHECK(!"no program file");
  return 0;
}
static void expect_records(const char **want, int count, const char *what) {
  char got[16][16]; key(32); alpha("SAMPL-P");
  int n = collect(got, 16, 60, "END OF FL");
  fprintf(stderr, "  %s: %d LCD texts\n", what, n);
  /* Ordered match; the 12-character LCD scrolls longer records, so a record
     is seen when its first 12 characters are displayed. Any other text may
     only be the running-program goose or a scroll frame. */
  int at = 0;
  for (int i = 0; i < n && i < 16; i++) {
    if (at < count && !strncmp(got[i], want[at], 12) && strlen(got[i]) == (strlen(want[at]) < 12 ? strlen(want[at]) : 12)) at++;
    else if (at == count && strstr(got[i], "END OF FL")) at++;
  }
  CHECK(at == count + 1);
}

int main(int argc, char **argv) {
  if (argc != 5) return 2;
  case_name = argv[2];
  a = np_open(argv[1]);
  if (!a) return 3;
  if (strcmp(argv[3], "builtin") && !np_module_load(a, argv[3])) { fprintf(stderr, "EXT-FUNS load failed\n"); return 4; }
  if (strcmp(argv[4], "none")) {
    for (int i = 0; i < 2; i++) if (!np_module_load(a, argv[4])) { fprintf(stderr, "EXT-MEM load %d failed\n", i + 1); return 4; }
  }
  rate = calcdef_get_clock_frequency(sim_get_calcdef(a->sim)) /
         get_arch_info(calcdef_get_arch(sim_get_calcdef(a->sim)))->word_length;
  CHECK(np_set_speed(a, 1));
  run(1); key(44); run(0.5);                                     /* clear MEMORY LOST */
  fprintf(stderr, "%s: start [%s]\n", case_name, lcd());

  if (!strcmp(case_name, "sequence")) {                          /* pp21-33 */
    build_sampl_d(); build_smpl_as(); build_sampl_p(); expect_x(20, "p23 SAVEP (X unchanged)");
    unsigned bytes = check_program_file();
    char dir[8][16]; int n; emdir(dir, &n);                      /* pp23-24 */
    CHECK(n == 3 && !strcmp(dir[0], "SAMPL-D D020") && !strcmp(dir[1], "SMPL-AS A020"));
    /* p23 footnote: packing and memory configuration change a program file's
       size; the manual's P005/549 is not forced. The size must follow from
       the file's own byte count (+1 checksum byte, 7 bytes per register). */
    unsigned regs = (bytes + 1 + 6) / 7; char want[16]; snprintf(want, sizeof want, "SAMPL-P P%03u", regs);
    fprintf(stderr, "  EMDIR [%s] (manual: SAMPL-P P005, 549 free)\n", dir[2]);
    CHECK(!strcmp(dir[2], want));
    settle(); expect_x(600 - 22 - 22 - (regs + 2), "p24 EMDIR free registers (600 total)");
    double free_regs = x_value();
    prompt("CLP"); fprintf(stderr, "  CLP prompt [%s], ALPHA mode %d\n", lcd(), alpha_mode());
    alpha_arg("SAMPL-P"); settle();                              /* p26 */
    expect_x(free_regs, "p26 CLP SAMPL-P (X unchanged)");
    alpha("SAMPL-P"); xeq("GETSUB"); expect_x(free_regs, "p26 GETSUB");
    shift_key(34); for (int i = 0; i < 20 && !shows("GTO"); i++) run(0.05);
    alpha_arg("SAMPL-P"); settle(); say("p26 GTO SAMPL-P");
    key(3); run(0.5); say("p26 PRGM: first line"); CHECK(shows("LBL") && shows("SAMPL-P"));
    key(3); run(0.3); expect_x(free_regs, "p26 PRGM off");
    alpha("SAMPL-P"); xeq("RCLPTA"); expect_x(bytes, "p27 RCLPTA program file bytes");
    alpha("SMPL-AS"); text("6.013"); xeq("SEEKPTA"); expect_x(6.013, "p26 SEEKPTA 6.013");  /* p26 */
    text("0"); xeq("RCLPT"); expect_x(6.013, "p27 RCLPT");                             /* p27 */
    text("8"); alpha("SAMPL-D"); xeq("SEEKPTA"); expect_x(8, "p28 SEEKPTA 8");          /* p28 */
    xeq("GETX"); expect_x(734, "p28 GETX");
    text("2"); alpha("SMPL-AS"); xeq("SEEKPTA"); expect_x(2, "p29 SEEKPTA 2");          /* p29 */
    xeq("DELREC"); xeq("DELREC"); expect_x(2, "p29 DELREC x2");
    alpha("BILL BAILEY"); xeq("INSREC"); expect_x(2, "p29 INSREC BILL BAILEY");
    text("1"); key(61); run(0.3); xeq("SEEKPT"); expect_x(3, "p30 1 + SEEKPT");          /* p30 */
    alpha("702-1133"); xeq("INSREC"); expect_x(3, "p30 INSREC 702-1133");
    static const char *listing[] = {"HARVEY KECK", "555-1234", "BILL BAILEY", "702-1133",
                                    "BRUCE WAYNE", "205-4423", "WILLIAM BATSON", "602-9991"};
    expect_records(listing, 8, "p30 XEQ SAMPL-P listing");
    key(44); run(0.3);
    text("0"); xeq("SEEKPT"); alpha(" JR."); xeq("APPCHR");                              /* p30 */
    text("0"); xeq("SEEKPT"); xeq("GETREC"); expect_alpha("HARVEY KECK JR.", "p30 APPCHR, GETREC");
    text(".001"); xeq("SEEKPT"); expect_x(0.001, "p31 SEEKPT .001");                     /* p31 */
    text("5"); xeq("DELCHR"); expect_x(5, "p31 DELCHR 5");
    text("0"); xeq("SEEKPT"); xeq("GETREC"); expect_alpha("H KECK JR.", "p31 DELCHR, GETREC");
    text(".001"); xeq("SEEKPT"); alpha("."); xeq("INSCHR");
    text("0"); xeq("SEEKPT"); xeq("GETREC"); expect_alpha("H. KECK JR.", "p31 INSCHR, GETREC");
    text("0"); xeq("SEEKPT"); alpha("BATSON"); xeq("POSFL"); expect_x(6.008, "p32 POSFL BATSON");  /* p32 */
    text("0"); xeq("SEEKPT"); xeq("GETREC");                                             /* pp32-33 */
    key(4); shift_key(32); key(82); key(4);                      /* ALPHA APPEND SPACE ALPHA */
    xeq("ARCLREC"); expect_alpha("H. KECK JR. 555-1234", "p33 GETREC, APPEND, ARCLREC");
  } else if (!strcmp(case_name, "saver")) {                      /* pp27-28 contracts */
    build_sampl_d();
    prompt("SIZE"); text("025"); settle(); say("SIZE 025");
    alpha("SAMPL-D"); xeq("GETR");
    static const double v[] = {19, 27, 46, 63, 109, 172, 281, 453, 734, 1187};
    for (int i = 0; i < 20; i++) {
      key(34); char d[4]; snprintf(d, sizeof d, "%02d", i); text(d); run(0.3);
      double want = i < 10 ? v[i] : 0;
      char what[48]; snprintf(what, sizeof what, "p28 GETR -> RCL %02d", i); expect_x(want, what);
    }
    text("42"); key(33); text("00"); run(0.3);                   /* 42 STO 00 */
    text("1.5"); key(33); text("19"); run(0.3);                  /* 1.5 STO 19 */
    /* p43 END OF FL: with SIZE 025 the 20-register file is too small; the
       file becomes the working file "but the file and pointers are not changed". */
    alpha("SAMPL-D"); xeq("SAVER"); CHECK(shows("END OF FL")); key(44); run(0.3);
    text("0"); alpha("SAMPL-D"); xeq("SEEKPTA"); xeq("GETX"); expect_x(19, "p43 SAVER END OF FL: file unchanged");
    prompt("SIZE"); text("020"); settle(); say("SIZE 020");
    alpha("SAMPL-D"); xeq("SAVER"); CHECK(!shows("ERR") && !shows("END OF FL"));
    text("0"); alpha("SAMPL-D"); xeq("SEEKPTA"); expect_x(0, "SEEKPTA 0"); xeq("GETX"); expect_x(42, "p27 SAVER -> GETX 000");
    xeq("GETX"); expect_x(27, "p28 GETX advances to 001");
    text("19"); xeq("SEEKPT"); xeq("GETX"); expect_x(1.5, "p27 SAVER -> GETX 019");
  } else if (!strcmp(case_name, "chksum")) {                     /* p25, p43 */
    build_smpl_as(); build_sampl_p();
    np_mem_xm_file files[8]; unsigned count = 0;
    CHECK(np_mem_xm_report(a, files, 8, &count) == NP_MEM_OK && count == 2);
    np_mem_xm_file *p = files[0].is_program ? &files[0] : &files[1];
    CHECK(p->is_program && !strcmp(p->name, "SAMPL-P") && p->checksum_ok);
    fprintf(stderr, "  SAMPL-P at register %03x: %u bytes, checksum %02x in register %03x byte %d\n",
            p->register_address, p->data_bytes, p->stored_checksum, p->checksum_register, p->checksum_byte);
    uint64_t r = 0; CHECK(np_mem_read_register(a, p->checksum_register, &r) == NP_MEM_OK);
    r ^= (uint64_t)0x5a << (8 * p->checksum_byte);              /* corrupt only the stored checksum */
    CHECK(np_mem_write_register(a, p->checksum_register, r) == NP_MEM_OK);
    CHECK(np_mem_xm_report(a, files, 8, &count) == NP_MEM_OK);
    p = files[0].is_program ? &files[0] : &files[1]; CHECK(!p->checksum_ok);
    prompt("CLP"); alpha_arg("SAMPL-P"); settle();
    alpha("SAMPL-P"); key(32); alpha("GETP"); run(1); say("p43 GETP corrupted file");
    CHECK(shows("CHKSUM ERR"));
    key(44); run(0.3);
    CHECK(np_mem_xm_repair_checksum(a, p->register_address) == NP_MEM_OK);
    CHECK(np_mem_xm_report(a, files, 8, &count) == NP_MEM_OK);
    p = files[0].is_program ? &files[0] : &files[1]; CHECK(p->checksum_ok);
    alpha("SAMPL-P"); xeq("GETP"); say("p25 GETP after repair"); CHECK(!shows("CHKSUM ERR") && !shows("ERR"));
    expect_records(records, 8, "repaired SAMPL-P lists SMPL-AS (p22 records)");
  } else {
    fprintf(stderr, "unknown case\n"); return 2;
  }
  np_close(a);
  printf("%s PASS\n", case_name);
  return 0;
}
