/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The HP-75C's HP-IL drives and DOSLINK as the frontends set them up
 * (doc/native/hp75.md): which devices are on the loop, their files, and
 * the drives' media. Copyright (c) 2026 the Nonpareil+ authors.
 */
#ifndef NP_HP75_HPIL_H
#define NP_HP75_HPIL_H

#include <stdbool.h>
#include <stddef.h>

/* the devices on the loop */
enum { NP_HP75_DISC = 1, NP_HP75_PRINTER = 2, NP_HP75_DOSLINK = 4, NP_HP75_DISC2 = 8 };

#define NP_HP75_HPIL_PATH 1024
typedef struct {
  unsigned devices;                     /* NP_HP75_* */
  char disc[2][NP_HP75_HPIL_PATH];      /* HDRIVE1's and HDRIVE2's images; "": no medium */
  bool read_only[2];                    /* write protected */
  char dos_in[NP_HP75_HPIL_PATH];       /* DOSLINK reads it; "": nothing to read */
  char dos_out[NP_HP75_HPIL_PATH];      /* DOSLINK writes it; "": nowhere */
} np_hp75_hpil;

/* The media a new image can have: the HP 82161A cassette, the HP 9114
   disc, and Emu75's and ILPer's HDRIVE1 discs, as pyILPER lists them. */
typedef struct {
  const char *name;     /* "Cassette, 128 KB (HP 82161A)" */
  unsigned sectors;     /* 256-byte sectors */
} np_hp75_medium;
extern const np_hp75_medium np_hp75_media[];
extern const unsigned np_hp75_medium_count;
#define NP_HP75_MEDIUM_DEFAULT 6   /* 16 MB, Emu75's HDRIVE1 */

/* Make path a new, empty LIF volume on the medium: false, and why in error,
   when it cannot. An existing file is replaced. */
bool np_hp75_new_image(const char *path, unsigned medium, char *error, size_t size);
/* Can path go into a drive? A LIF volume, or a file that is empty or not
   there yet (a blank medium, for the HP-75's INITIALIZE). about gets a
   line for the user ("LABEL, 3 files, 16 MB" or "blank medium"); false,
   and why in about, for anything else. */
bool np_hp75_check_image(const char *path, char *about, size_t size);

#endif
