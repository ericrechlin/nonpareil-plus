/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The HP-75C is closed while it writes to a disc, after every record and between them, and opened again:
 * the transfer goes on where it was with the discs it was saved with. With another disc, an older copy,
 * or a state of version 1.0, which does not know the disc, the new file may be incomplete. The files
 * that were on either disc must stay whole.
 *
 *   np-hp75-disc-closed-test calculators/75c-adaptive/75c.kml
 *   np-hp75-disc-closed-test calculators/75c-adaptive/75c.kml long   the pauses in the copy of a program of 8 KB
 *   np-hp75-disc-closed-test calculators/75c-adaptive/75c.kml STATE DISC   a pair another version left in the middle */
#include "app.h"
#include "proc_capricorn.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { DISC = 32768, MOMENTS = 600 };
typedef struct { uint8_t at[2][DISC]; } discs;

static int failures;
#define CHECK(c, ...) do { if (!(c)) { fprintf(stderr, "FAIL line %d: ", __LINE__); \
  fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); failures++; } } while (0)

static const char *kml;
static char dir[] = "/tmp/np-hp75-closed-XXXXXX";
static np_hp75_hpil loop = {.devices = NP_HP75_DISC | NP_HP75_DISC2};
static char state_file[64];
static const char interrupted[] = "A copy to the disc was interrupted. Copy the file again.";
static const char possible[] = "If you were copying a file to the disc, copy it again.";

static void read_discs(discs *d) {
  memset(d, 0, sizeof *d);
  for (int i = 0; i < 2; i++) {
    FILE *f = fopen(loop.disc[i], "rb");
    if (!f) continue;
    if (fread(d->at[i], 1, DISC, f) == 0) memset(d->at[i], 0, DISC);
    fclose(f);
  }
}
static void write_discs(const discs *d) {
  for (int i = 0; i < 2; i++) {
    FILE *f = fopen(loop.disc[i], "wb");
    CHECK(f && fwrite(d->at[i], 1, DISC, f) == DISC, "cannot write a disc");
    if (f) fclose(f);
  }
}

static const char *lcd(np_app *a) {
  static hp75_display_t d;
  capricorn_display(a->sim, &d);
  return d.lcd;
}
static void run(np_app *a, double seconds) { sim_advance(a->sim, (unsigned)(seconds * 100000)); }
/* Until the HP-75 has waited for a key for half a second: false when it does not come to that in five minutes.
   error: whether it showed one meanwhile. */
static bool finish(np_app *a, bool *error) {
  hp75_t *m = capricorn_machine(a->sim);
  int still = 0;
  for (int i = 0; i < 30000 && still < 50; i++) {
    run(a, 0.01);
    still = m->light_sleep && !hp75_key_pending(m) ? still + 1 : 0;
    if (error && (strstr(lcd(a), "ERROR") || strstr(lcd(a), "WARNING"))) *error = true;
  }
  return still >= 50;
}
static void type(np_app *a, const char *s) {
  for (; *s; s++) {
    int k = *s == '\n' ? 13 : (unsigned char)*s;
    np_key(a, k, true);
    np_key(a, k, false);
    hp75_t *m = capricorn_machine(a->sim);
    for (int i = 0; i < 500; i++) {
      run(a, 0.01);
      if (m->light_sleep && !hp75_key_pending(m)) break;
    }
  }
}
static void command(np_app *a, const char *text) {
  type(a, "\x1b");
  type(a, text);
  bool error = false;
  CHECK(finish(a, &error) && !error, "'%s' gives [%s]", text, lcd(a));
}
static np_app *opened(const char *state) {
  np_app *a = np_open(kml);
  if (!a) { CHECK(false, "%s", np_open_error()); exit(1); }
  np_hp75_set_hpil(a, &loop);
  if (state) CHECK(np_state_restore(a, state), "the state does not open");
  return a;
}

/* The moments of one command at which the calculator is saved: the state file and the discs as they are then. */
typedef struct { char *state; size_t size; discs disc; bool record; } moment;
static moment moments[MOMENTS];
static int count;

static void save(np_app *a, const discs *now, bool record) {
  if (count == MOMENTS) return;
  CHECK(np_state_save(a, state_file), "no state");
  FILE *f = fopen(state_file, "rb");
  moment *m = &moments[count++];
  fseek(f, 0, SEEK_END);
  m->size = (size_t)ftell(f);
  rewind(f);
  free(m->state);
  m->state = malloc(m->size + 1);
  CHECK(m->state && fread(m->state, 1, m->size, f) == m->size, "cannot read the state");
  m->state[m->size] = 0;
  fclose(f);
  m->disc = *now;
  m->record = record;
}
static void put_state(const moment *m) {
  FILE *f = fopen(state_file, "wb");
  CHECK(f && fwrite(m->state, 1, m->size, f) == m->size, "cannot write the state");
  if (f) fclose(f);
}
/* As version 1.0 wrote it: without the medium sum and idle flag, for both drives. */
static void forget_disc(moment *m) {
  char *at = m->state;
  int drives = 0;
  while ((at = strstr(at, "data=\"49\"/>")) != NULL) {
    unsigned address = 0, byte = 0, next = 0;
    char *line = at;
    while (line > m->state && line[-1] != '\n') line--;
    char *p = strchr(at, '\n');
    at++;
    if (sscanf(line, " <loc addr=\"%x\"", &address) != 1 || !p ||
        sscanf(p + 1, " <loc addr=\"%x\" data=\"%x\"", &next, &byte) != 2 || next != address + 1 || byte != 0x50) continue;
    for (int i = 1; p && i < 23; i++) p = strchr(p + 1, '\n');
    for (int i = 23; p && i < 28; i++, p = strchr(p + 1, '\n'))
      if (sscanf(p + 1, " <loc addr=\"%x\" data=\"%x\"", &next, &byte) == 2 && next == address + (unsigned)i) {
        char *data = strstr(p + 1, "data=\"") + 6;
        for (; *data != '"'; data++) *data = '0';
      } else CHECK(false, "the state's bytes are not where they were");
    drives++;
  }
  CHECK(drives >= 2, "%d drives in the state", drives);
}

/* The command in a calculator opened from the start: every moment, then how it ends. */
static discs sample_command(const moment *start, const char *text, bool reading) {
  put_state(start);
  write_discs(&start->disc);
  np_app *a = opened(state_file);
  finish(a, NULL);
  type(a, "\x1b");
  type(a, text);
  np_key(a, 13, true);
  np_key(a, 13, false);
  hp75_t *m = capricorn_machine(a->sim);
  static discs before, now;
  read_discs(&before);
  count = 0;
  int still = 0, since = 0, sample = 0;
  uint64_t last[2] = {0, 0}, pause = 0;
  for (int i = 0; i < 600000 && still < 1000; i++) {
    run(a, 0.0005);
    still = m->light_sleep && !hp75_key_pending(m) ? still + 1 : 0;
    const capricorn_reg_t *r = capricorn_reg(a->sim);
    for (int d = 0; d < 2; d++) {
      if (last[d] && r->disc_used[d] - last[d] > pause) pause = r->disc_used[d] - last[d];
      if (r->disc_used[d] != last[d]) last[d] = r->disc_used[d];
    }
    read_discs(&now);
    const bool record = memcmp(&now, &before, sizeof now) != 0;
    since = record ? 0 : since + 1;
    /* A read has no changed records to trigger a save. Sample while D1 is talking. */
    if (reading && last[0] && !still && sample++ % 40 == 0 && (r->disc[0].fstate & 0x40))
      save(a, &now, record);
    else if (record || since == 7 || since == 60 || since == 400) save(a, &now, record);
    before = now;
  }
  np_close(a);
  printf("%s: longest pause between two frames for a drive %.3f s\n", text, (double)pause / 100000);
  CHECK(pause < 100000, "%s leaves a drive alone for so long that it is not seen as in use", text);
  return now;
}

static discs run_command(const moment *start, const char *text) {
  return sample_command(start, text, false);
}

static uint32_t word(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static char hurt_file[16];   /* what older_whole missed last */
/* Header and every file of the older disc are on the newer one as they were. */
static bool older_whole(const uint8_t *older, const uint8_t *newer) {
  strcpy(hurt_file, "the header");
  if (memcmp(older, newer, 256)) return false;
  for (uint32_t at = word(older + 8) * 256; at + 32 <= DISC && older[at + 10] != 0xFF; at += 32) {
    if (!older[at + 10] && !older[at + 11]) continue;
    snprintf(hurt_file, sizeof hurt_file, "%.10s", (const char *)older + at);
    const uint32_t first = word(older + at + 12) * 256, size = word(older + at + 16) * 256;
    if (memcmp(older + at, newer + at, 32) || first + size > DISC || memcmp(older + first, newer + first, size)) return false;
  }
  return true;
}

/* Nothing below would mean anything. */
static _Noreturn void stop(const char *what, const char *display) {
  printf("NOT TESTED: %s [%s]\n", what, display);
  exit(3);
}
static int files(const uint8_t *disc) {
  int n = 0;
  for (uint32_t at = word(disc + 8) * 256; at && at + 32 <= DISC && disc[at + 10] != 0xFF; at += 32) n += disc[at + 10] || disc[at + 11];
  return n;
}
static int records(void) {
  int n = 0;
  for (int i = 0; i < count; i++) n += moments[i].record;
  return n;
}

/* The discs without the dates of the volume and of its files. */
static bool same_but_dates(const discs *a, const discs *b) {
  static discs x[2];
  x[0] = *a;
  x[1] = *b;
  for (int i = 0; i < 4; i++) {
    uint8_t *disc = x[i / 2].at[i % 2];
    memset(disc + 36, 0, 6);
    for (uint32_t at = word(disc + 8) * 256; at && at + 32 <= DISC && disc[at + 10] != 0xFF; at += 32) memset(disc + at + 20, 0, 6);
  }
  return !memcmp(&x[0], &x[1], sizeof x[0]);
}

/* Every moment opened again: with the discs of that moment it ends as if it had never been closed. */
static void same_discs(const char *what, const discs *end) {
  int records = 0, wrong = 0;
  for (int i = 0; i < count; i++) {
    put_state(&moments[i]);
    write_discs(&moments[i].disc);
    np_app *a = opened(state_file);
    CHECK(!*np_state_notice(), "%s: spurious warning at moment %d: %s", what, i, np_state_notice());
    bool error = false;
    const bool ends = finish(a, &error);
    np_hp75_set_hpil(a, &loop);   /* the same discs set once more */
    np_close(a);
    static discs now;
    read_discs(&now);
    records += moments[i].record;
    if (!ends || error || !same_but_dates(&now, end)) wrong++;
  }
  CHECK(!wrong, "%s: %d of %d closings, %d of them after a record, do not end as without one", what, wrong, count, records);
  CHECK(records > 0, "%s wrote %d records", what, records);
  printf("%s: closed %d times, %d of them right after a record\n", what, count, records);
}
/* Every moment opened with discs it was not saved with, or with a 1.0 state and the discs of that moment (other == NULL).
   files_of: the discs whose files must stay; end: the discs when the command has done its work on them. */
static void other_discs(const char *what, const discs *other, const discs *files_of, const discs *end, bool require_error) {
  int hurt = 0, hang = 0, silent = 0, untouched = 0, ended = 0;
  uint8_t head[2] = {0x80, 0};
  char file[16] = "", first_silent[80] = "", first_untouched[80] = "", first_error[80] = "";
  for (int i = 0; i < count; i++) {
    const discs *with = other ? other : &moments[i].disc;
    if (!other) forget_disc(&moments[i]);
    put_state(&moments[i]);
    write_discs(with);
    np_app *a = opened(state_file);
    const bool warned = !strcmp(np_state_notice(), other ? interrupted : possible);
    const bool busy = hp75_busy(capricorn_machine(a->sim));
    bool error = false;
    hang += !finish(a, &error);
    char shown[80];
    snprintf(shown, sizeof shown, "moment %d, %s: %.40s", i, busy ? "at work" : "at the prompt", lcd(a));
    np_close(a);
    static discs now;
    read_discs(&now);
    for (int d = 0; d < 2; d++)
      if (!older_whole(files_of->at[d], now.at[d]) && !hurt++) {
        memcpy(head, now.at[d], sizeof head);
        strcpy(file, hurt_file);
      }
    ended += error;
    if (!error && !same_but_dates(&now, end)) {
      if (memcmp(&now, with, sizeof now)) {
        if (!silent++) strcpy(first_silent, shown);
      } else if (busy) {
        if (!untouched++) strcpy(first_untouched, shown);
        if (files(moments[i].disc.at[1]) > files(files_of->at[1]) && !same_but_dates(&moments[i].disc, end))
          CHECK(warned, "%s: interrupted copy to D2 at moment %d went unreported", what, i);
      }
    }
    if (error && !first_error[0]) strcpy(first_error, shown);
  }
  /* An older disc under a calculator that has just written its last record: nothing is left that could give an error. */
  printf("%s: %d moments, %d ended with an error [%s], %d at work without one and with the disc as it was put in [%s]\n", what,
         count, ended, first_error, untouched, first_untouched);
  CHECK(!hurt, "%s: a file that was there, or the header, is damaged %d times of %d; first %s, the disc then begins with %02x%02x",
        what, hurt, count, file, head[0], head[1]);
  /* COPY from memory checks the drive's status. Between drives the HP-75 may only ask for the
     position and leave the partial file without a message. Neither disc may change in that case. */
  CHECK(!require_error || !untouched, "%s: %d times the command stops without a word", what, untouched);
  CHECK(!hang, "%s: the HP-75 does not come back %d times", what, hang);
  CHECK(!silent, "%s: %d times the disc is not complete and no error is shown [%s]", what, silent, first_silent);
}

/* Only the source of the copy changed. The destination can still accept
   records, so check both the previous files and the warning on opening. */
static void changed_source(const discs *foreign, const discs *older, const discs *end) {
  static discs before, want, got;
  want = *end;
  memcpy(want.at[0], foreign->at[0], DISC);
  for (int i = 0; i < count; i++) {
    before = moments[i].disc;
    memcpy(before.at[0], foreign->at[0], DISC);
    put_state(&moments[i]);
    write_discs(&before);
    np_app *a = opened(state_file);
    const bool warned = !strcmp(np_state_notice(), interrupted);
    bool error = false;
    CHECK(finish(a, &error), "changed source: stopped at moment %d", i);
    np_close(a);
    read_discs(&got);
    CHECK(!memcmp(before.at[0], got.at[0], DISC) && older_whole(older->at[1], got.at[1]),
          "changed source: earlier file damaged at moment %d", i);
    CHECK(error || warned || same_but_dates(&got, &want), "changed source: incomplete copy without warning at moment %d", i);
  }
}

/* A state another version saved while it wrote to the disc: the files of the disc stay whole. */
static int left_pair(const char *state, const char *disc) {
  static uint8_t older[DISC], now[DISC];
  for (int i = 0; i < 2; i++) {
    if (i) {
      FILE *f = fopen(loop.disc[0], "wb");
      if (!f || fwrite(older, 1, DISC, f) != DISC || fclose(f)) stop("cannot write the disc", disc);
      loop.devices = NP_HP75_DISC | NP_HP75_PRINTER;
      np_app *a = opened(state);
      CHECK(!strcmp(np_state_notice(), possible), "missing version 1.0 copy notice: %s", np_state_notice());
      printf("opened [%s]\n", lcd(a));
      bool error = false;
      CHECK(finish(a, &error), "the HP-75 does not come back");
      printf("then [%s], error shown: %d\n", lcd(a), error);
      CHECK(error, "no error shown for a copy from memory interrupted in version 1.0");
      np_close(a);
    }
    FILE *f = fopen(i ? loop.disc[0] : disc, "rb");
    if (!f || fread(i ? now : older, 1, DISC, f) < 1024) stop("cannot read the disc", disc);
    fclose(f);
  }
  printf("%d files before, %d after, the disc begins with %02x%02x\n", files(older), files(now), now[0], now[1]);
  if (files(older) < 1 || older[0] != 0x80) stop("no files on the disc", disc);
  CHECK(older_whole(older, now), "a file that was on the disc is damaged");
  remove(loop.disc[0]);
  rmdir(dir);
  return failures != 0;
}

int main(int argc, char **argv) {
  if (argc < 2) return 2;
  setvbuf(stdout, NULL, _IONBF, 0);
  kml = argv[1];
  CHECK(mkdtemp(dir) != NULL, "mkdtemp");
  snprintf(state_file, sizeof state_file, "%s/state.nst", dir);
  for (int i = 0; i < 2; i++) snprintf(loop.disc[i], sizeof loop.disc[i], "%s/D%d.DAT", dir, i + 1);
  if (argc == 4) return left_pair(argv[2], argv[3]);
  np_app *a = opened(NULL);
  if (!capricorn_reg(a->sim)->rom_ok) { printf("SKIP: no HP-75 ROMs\n"); return 77; }
  finish(a, NULL);
  if (strstr(lcd(a), "Set Mo/Dy/Year")) type(a, "12092026120000\n");
  finish(a, NULL);
  np_key(a, 0x1004, true);   /* EDIT leaves the clock */
  np_key(a, 0x1004, false);
  finish(a, NULL);
  if (lcd(a)[0] != '>') stop("the HP-75 is not at its EDIT prompt", lcd(a));
  command(a, "EDIT 'PROG'\n");
  const bool is_long = argc == 3 && !strcmp(argv[2], "long");
  for (int i = 0; i < (is_long ? 130 : 9); i++) {
    char line[80];
    snprintf(line, sizeof line, "%d PRINT '%.*s'\n", 10 * (i + 1), 52, "ABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHI" + i % 9);
    command(a, line);
  }
  command(a, "ASSIGN IO ':D1,:D2'\n");
  static moment blank, start;
  static discs now, end, older, foreign;
  read_discs(&now);
  save(a, &now, false);
  blank = moments[0];
  moments[0].state = NULL;
  command(a, "INITIALIZE ':D1'\n");
  command(a, "INITIALIZE ':D2'\n");
  if (is_long) {
    count = 0;
    read_discs(&now);
    save(a, &now, false);
    start = moments[0];
    moments[0].state = NULL;
    np_close(a);
    start.disc = run_command(&start, "COPY 'PROG' TO 'LONG:D1'");
    printf("%u records\n", (unsigned)word(start.disc.at[0] + word(start.disc.at[0] + 8) * 256 + 16));
    run_command(&start, "COPY 'LONG:D1' TO 'BACK'");
    run_command(&start, "COPY 'LONG:D1' TO 'LONG:D2'");
    return failures != 0;
  }
  command(a, "COPY 'PROG' TO 'REF:D1'\n");
  command(a, "COPY 'PROG' TO 'REG:D1'\n");
  command(a, "COPY 'PROG' TO 'REF:D2'\n");
  read_discs(&older);
  if (failures || older.at[0][0] != 0x80 || older.at[1][0] != 0x80 || files(older.at[0]) != 2 || files(older.at[1]) != 1)
    stop("no discs with files", lcd(a));
  count = 0;
  save(a, &older, false);
  start = moments[0];
  moments[0].state = NULL;
  command(a, "COPY 'PROG' TO 'ALIEN:D1'\n");
  command(a, "COPY 'PROG' TO 'ALIEN:D2'\n");
  command(a, "PURGE 'REF:D1'\n");
  read_discs(&foreign);
  if (failures) stop("no other disc", lcd(a));
  np_close(a);

  static discs copied, purged;   /* the commands on the other disc */
  moment on_foreign = start;
  on_foreign.disc = foreign;
  purged = run_command(&on_foreign, "PURGE 'REG:D1'");
  copied = run_command(&on_foreign, "COPY 'PROG' TO 'NEWF:D1'");
  if (files(copied.at[0]) != files(foreign.at[0]) + 1 || files(purged.at[0]) != files(foreign.at[0]) - 1)
    stop("the commands do not work on the other disc", "");
  /* D1 can report its position in the middle of either a read or a write. */
  end = sample_command(&start, "COPY 'REF:D1' TO 'READIT'", true);
  CHECK(!records() && !memcmp(&older, &end, sizeof end), "copy into memory wrote to a disc");
  int positions = 0;
  for (int i = 0; i < count; i++) {
    put_state(&moments[i]);
    write_discs(&foreign);
    a = opened(state_file);
    const hp75_ilper *d = &capricorn_reg(a->sim)->disc[0];
    const bool reporting = d->lost && d->devl == 3 && d->devt == 3;
    CHECK(!*np_state_notice(), "copy into memory: spurious warning at moment %d", i);
    np_close(a);
    if (reporting && ++positions == 1) {
      /* The exact same read saved by 1.0 is indistinguishable from a write. */
      forget_disc(&moments[i]);
      put_state(&moments[i]);
      write_discs(&moments[i].disc);
      a = opened(state_file);
      CHECK(!strcmp(np_state_notice(), possible), "version 1.0 read: %s", np_state_notice());
      np_close(a);
    }
  }
  CHECK(positions, "never changed the disc while reading its position");
  printf("COPY into memory: %d closings, %d while reporting the position\n", count, positions);
  end = run_command(&start, "COPY 'PROG' TO 'NEWF:D1'");
  if (!older_whole(older.at[0], end.at[0]) || files(end.at[0]) != 3 || records() < 2) stop("COPY did not write its file", "");
  printf("COPY: %d records written, %d files on the disc\n", records(), files(end.at[0]));
  fflush(stdout);
  if (argc > 2) return 0;   /* the preparation only */
  same_discs("COPY to the disc", &end);
  /* A drive may be disabled when the state opens, for example while another
     calculator holds it. Saving again must not forget the interrupted transfer. */
  for (int i = 0; i < count; i++) {
    if (!moments[i].record) continue;
    put_state(&moments[i]);
    np_hp75_hpil off = loop;
    off.devices &= ~NP_HP75_DISC;
    a = np_open(kml);
    if (!a) stop("cannot open with the first drive disabled", "");
    np_hp75_set_hpil(a, &off);
    CHECK(np_state_restore(a, state_file) && np_state_save(a, state_file), "cannot save with drive disabled");
    np_close(a);
    for (int changed = 0; changed < 2; changed++) {
      write_discs(changed ? &foreign : &moments[i].disc);
      a = opened(state_file);
      CHECK(finish(a, NULL), "reopening after a disabled drive does not finish");
      np_close(a);
      read_discs(&now);
      CHECK(changed ? !memcmp(&foreign, &now, sizeof now) : same_but_dates(&now, &end),
            "after saving with D1 disabled, moment %d: %s", i, changed ? "another disc was written" : "copy did not finish");
    }
  }
  other_discs("COPY, the disc is an older copy", &older, &older, &end, false);
  other_discs("COPY, another disc", &foreign, &foreign, &copied, false);
  /* Another disc put in while it runs, without closing. */
  int hurt = 0;
  for (int i = 0; i < count; i++) {
    put_state(&moments[i]);
    write_discs(&moments[i].disc);
    a = opened(state_file);
    np_hp75_hpil swapped = loop;
    snprintf(swapped.disc[0], sizeof swapped.disc[0], "%s/OTHER.DAT", dir);
    FILE *f = fopen(swapped.disc[0], "wb");
    if (f) { CHECK(fwrite(foreign.at[0], 1, DISC, f) == DISC, "cannot write a disc"); fclose(f); }
    np_hp75_set_hpil(a, &swapped);
    CHECK(finish(a, NULL), "the HP-75 does not come back after another disc");
    np_close(a);
    static uint8_t got[DISC];
    if ((f = fopen(swapped.disc[0], "rb"))) { CHECK(fread(got, 1, DISC, f) == DISC, "cannot read a disc"); fclose(f); }
    else stop("missing disc after the swap", "");
    hurt += !older_whole(foreign.at[0], got);
    read_discs(&now);
    CHECK(older_whole(older.at[0], now.at[0]) && older_whole(older.at[1], now.at[1]), "a file on an original disc was damaged");
    remove(swapped.disc[0]);
  }
  CHECK(!hurt, "another disc put in during COPY: damaged %d times of %d", hurt, count);
  other_discs("COPY, a state of version 1.0", NULL, &older, &end, true);

  end = run_command(&start, "COPY 'REF:D1' TO 'TWO:D2'");
  if (files(end.at[1]) != 2 || records() < 2 || !older_whole(older.at[0], end.at[0]) || !older_whole(older.at[1], end.at[1]))
    stop("COPY from drive to drive did not leave the expected files", "");
  same_discs("COPY from drive to drive", &end);
  changed_source(&foreign, &older, &end);
  other_discs("COPY from drive to drive, older copies", &older, &older, &end, false);
  other_discs("COPY from drive to drive, a state of version 1.0", NULL, &older, &end, false);
  end = run_command(&start, "PURGE 'REG:D1'");
  same_discs("PURGE", &end);
  static discs without;   /* REG may go there: the files that must stay are those that PURGE leaves */
  without = purged;
  other_discs("PURGE, another disc", &foreign, &without, &purged, false);
  end = run_command(&start, "INITIALIZE ':D1'");
  same_discs("INITIALIZE of a disc with files", &end);
  end = run_command(&blank, "INITIALIZE ':D1'");
  same_discs("INITIALIZE of a blank disc", &end);

  /* At rest: the drive answers as before, with a state that does not know the disc and after another disc. */
  forget_disc(&start);
  put_state(&start);
  write_discs(&older);
  a = opened(state_file);
  CHECK(!*np_state_notice(), "drive at rest: spurious warning: %s", np_state_notice());
  finish(a, NULL);
  for (int i = 0; i < 2; i++) {
    bool error = false;
    type(a, "\x1b");
    type(a, i ? "COPY 'ALIEN:D1' TO 'B1'\n" : "COPY 'REF:D1' TO 'B0'\n");
    CHECK(finish(a, &error) && !error, "a disc at rest gives an error: %s", lcd(a));
    np_hp75_hpil none = loop;
    none.disc[0][0] = 0;
    np_hp75_set_hpil(a, &none);
    write_discs(&foreign);
    np_hp75_set_hpil(a, &loop);
  }
  /* Straight after another disc: the first command, whatever it is, finds its place on the disc itself. */
  static const char *const first[] = {"PURGE 'ALIEN:D1'\n", "RENAME 'ALIEN:D1' TO 'OTHERN'\n", "CAT ':D1'\n",
                                      "COPY 'PROG' TO 'MORE:D1'\n", "INITIALIZE ':D1'\n"};
  for (unsigned i = 0; i < sizeof first / sizeof *first; i++) {
    static discs want, got;
    for (int swapped = 0; swapped < 2; swapped++) {
      np_hp75_hpil none = loop;
      none.disc[0][0] = 0;
      np_hp75_set_hpil(a, &none);
      write_discs(&foreign);
      np_hp75_set_hpil(a, &loop);
      if (!swapped) {   /* the same command after the calculator has used the disc */
        type(a, "\x1b");
        type(a, "CAT ':D1'\n");
        CHECK(finish(a, NULL), "CAT does not end");
      }
      bool error = false;
      type(a, "\x1b");
      type(a, first[i]);
      CHECK(finish(a, &error) && !error, "after another disc %s gives an error: %s", first[i], lcd(a));
      read_discs(swapped ? &got : &want);
    }
    CHECK(same_but_dates(&want, &got), "straight after another disc: %s", first[i]);
    CHECK((i == 2) == !memcmp(got.at[0], foreign.at[0], DISC), "%s wrote %s", first[i], i == 2 ? "something" : "nothing");
  }
  /* A program that asks for another disc and waits for a key. */
  np_hp75_set_hpil(a, &loop);
  static const char *const waits[] = {"EDIT 'ASKS'\n", "10 COPY 'REF:D1' TO 'X1'\n", "20 DISP 'OTHER DISC'\n", "30 IF KEY$='' THEN 30\n",
                                      "40 COPY 'ALIEN:D1' TO 'X2'\n", "50 DISP 'READ'\n"};
  np_hp75_hpil taken = loop;
  taken.disc[0][0] = 0;
  np_hp75_set_hpil(a, &taken);
  write_discs(&older);
  np_hp75_set_hpil(a, &loop);
  for (unsigned i = 0; i < sizeof waits / sizeof *waits; i++) command(a, waits[i]);
  type(a, "\x1b");
  type(a, "RUN");
  np_key(a, 13, true);
  np_key(a, 13, false);
  run(a, 20);
  CHECK(strstr(lcd(a), "OTHER DISC") && hp75_busy(capricorn_machine(a->sim)), "the program does not wait: %s", lcd(a));
  /* A program waiting for the user to change discs can be saved with the old disc still
     in the drive or with the drive empty. In either case it must read the new one. */
  count = 0;
  save(a, &older, false);
  np_hp75_set_hpil(a, &taken);
  save(a, &older, false);
  write_discs(&foreign);
  np_hp75_set_hpil(a, &loop);
  static const char *const how[] = {"live", "restored with old disc", "restored with empty drive"};
  for (int i = 0; i < 3; i++) {
    if (i) {
      np_close(a);
      put_state(&moments[i - 1]);
      a = opened(state_file);
      CHECK(!*np_state_notice(), "%s: spurious warning: %s", how[i], np_state_notice());
    }
    run(a, 1);
    CHECK(strstr(lcd(a), "OTHER DISC") && !np_hp75_has_file(a, "X2"), "%s: not waiting for the disc", how[i]);
    np_key(a, 'A', true);
    np_key(a, 'A', false);
    run(a, 10);
    bool read = finish(a, NULL) && strstr(lcd(a), "READ") && np_hp75_has_file(a, "X2");
    printf("Waiting for another disc, %s: [%s], X2 %s\n", how[i], lcd(a), np_hp75_has_file(a, "X2") ? "present" : "absent");
    CHECK(read, "%s: the waiting program does not read the new disc: %s", how[i], lcd(a));
    read_discs(&now);
    CHECK(!memcmp(&now, &foreign, sizeof now), "%s: a disc changed while reading", how[i]);
  }
  /* A blank disc put in: INITIALIZE is the first command. */
  np_hp75_hpil none = loop;
  none.disc[0][0] = 0;
  np_hp75_set_hpil(a, &none);
  static discs empty;
  memcpy(empty.at[1], foreign.at[1], DISC);
  write_discs(&empty);
  remove(loop.disc[0]);
  np_hp75_set_hpil(a, &loop);
  static const char *const blank_disc[] = {"INITIALIZE ':D1'\n", "COPY 'PROG' TO 'MORE:D1'\n", "COPY 'MORE:D1' TO 'B2'\n"};
  for (unsigned i = 0; i < sizeof blank_disc / sizeof *blank_disc; i++) {
    bool error = false;
    type(a, "\x1b");
    type(a, blank_disc[i]);
    CHECK(finish(a, &error) && !error, "a blank disc put in, %s gives an error: %s", blank_disc[i], lcd(a));
  }
  read_discs(&now);
  CHECK(now.at[0][0] == 0x80 && word(now.at[0] + 8) && now.at[0][word(now.at[0] + 8) * 256] == 'M', "a blank disc took no file");
  np_close(a);

  for (int i = 0; i < MOMENTS; i++) free(moments[i].state);
  free(blank.state);
  free(start.state);
  remove(state_file);
  for (int i = 0; i < 2; i++) remove(loop.disc[i]);
  rmdir(dir);
  printf("%s\n", failures ? "FAILED" : "PASS");
  return failures != 0;
}
