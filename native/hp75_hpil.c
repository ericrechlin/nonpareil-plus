/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The HP-75C's HP-IL drives' media (hp75_hpil.h): a new LIF volume, and
 * the check before an image goes into a drive, with Emu71+'s LIF layer
 * (third_party/emu71plus-lif). Copyright (c) 2026 the Nonpareil+ authors.
 */
#include "hp75_hpil.h"
#include "app.h"
#include "file_claim.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../third_party/emu71plus-lif/lif.h"

const np_hp75_medium np_hp75_media[] = {
    {"Cassette, 128 KB (HP 82161A)", LIF_SECTORS_128K},
    {"Disc, 616 KB (HP 9114)", LIF_SECTORS_610K},
    {"Disc, 640 KB", LIF_SECTORS_640K},
    {"Disc, 2 MB", LIF_SECTORS_2M},
    {"Disc, 4 MB", LIF_SECTORS_4M},
    {"Disc, 8 MB", LIF_SECTORS_8M},
    {"Disc, 16 MB", LIF_SECTORS_16M},
};
const unsigned np_hp75_medium_count = sizeof np_hp75_media / sizeof np_hp75_media[0];

static uint8_t bcd(int v) { return (uint8_t)((v / 10 % 10) << 4 | v % 10); }

bool np_hp75_new_image(const char *path, unsigned medium, char *error, size_t size)
{
  if (size) error[0] = 0;
  if (!path || !*path || medium >= np_hp75_medium_count) {
    snprintf(error, size, "No file was chosen for the new image.");
    return false;
  }
  uint32_t sectors = np_hp75_media[medium].sectors;
  uint32_t dir = LifDefaultDirSectors(sectors);
  uint32_t phys = 2 + dir;   /* a compact image: the drive reads FF beyond its end */
  uint8_t *volume = malloc((size_t)phys * LIF_SECTOR);
  if (!volume) {
    snprintf(error, size, "Out of memory.");
    return false;
  }
  time_t now = time(NULL);
  struct tm *t = localtime(&now);
  uint8_t date[6] = {0};
  if (t) {
    date[0] = bcd(t->tm_year % 100); date[1] = bcd(t->tm_mon + 1); date[2] = bcd(t->tm_mday);
    date[3] = bcd(t->tm_hour); date[4] = bcd(t->tm_min); date[5] = bcd(t->tm_sec);
  }
  bool ok = LifCreate(volume, phys, sectors, dir, NULL, date) == LIF_OK;
  /* The drive claims its file on mount. New image replaces it before
     mounting, so it needs the same claim for the entire write. */
  np_claim *claim = np_claim_file(path);
  ok = ok && claim && np_write_file_atomic(path, volume, (size_t)phys * LIF_SECTOR);
  free(volume);
  if (!claim)
    snprintf(error, size, "The image is in use by another window: %s.", path);
  else if (!ok)
    snprintf(error, size, "The new image could not be written to %s.", path);
  np_claim_release(claim);
  return ok;
}

bool np_hp75_check_image(const char *path, char *about, size_t size)
{
  if (size) about[0] = 0;
  FILE *f = path && *path ? fopen(path, "rb") : NULL;
  if (!f) {
    if (path && *path && errno != ENOENT) {
      snprintf(about, size, "The image could not be opened: %s.", strerror(errno));
      return false;
    }
    snprintf(about, size, "blank medium");   /* INITIALIZE makes it */
    return true;
  }
  size_t cap = (size_t)LIF_MAX_SECTORS * LIF_SECTOR, n = 0;
  uint8_t *volume = malloc(cap + 1);
  if (!volume) {
    fclose(f);
    snprintf(about, size, "Out of memory.");
    return false;
  }
  n = fread(volume, 1, cap + 1, f);
  bool read_error = ferror(f);
  fclose(f);
  bool ok = false;
  if (read_error) {
    snprintf(about, size, "The image could not be read.");
  } else if (n == 0) {
    snprintf(about, size, "blank medium");
    ok = true;
  } else if (n > cap) {
    snprintf(about, size, "The file is larger than 16 MB, the largest HP-IL disc.");
  } else {
    size_t sectors = (n + LIF_SECTOR - 1) / LIF_SECTOR;
    memset(volume + n, 0xFF, sectors * LIF_SECTOR - n);
    LIFINFO info;
    int rc = LifCheck(volume, (uint32_t)sectors, &info);
    if (rc == LIF_OK) {
      unsigned kb = (unsigned)(info.mediumSectors / 4);
      char label[8];
      snprintf(label, sizeof label, "%s", info.label);
      for (int i = (int)strlen(label) - 1; i >= 0 && label[i] == ' '; i--)
        label[i] = 0;
      snprintf(about, size, "%s%s%u file%s, %u %s", label, label[0] ? ", " : "",
               (unsigned)info.files, info.files == 1 ? "" : "s",
               kb >= 1024 ? kb / 1000 : kb, kb >= 1024 ? "MB" : "KB");
      ok = true;
    } else if (rc == LIF_BLANK) {
      snprintf(about, size, "blank medium");
      ok = true;
    } else
      snprintf(about, size, "This is not a LIF disc image: %s", LifErrorText(rc, info.fault));
  }
  free(volume);
  return ok;
}
