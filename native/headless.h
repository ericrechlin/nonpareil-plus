/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_HEADLESS_H
#define NP_HEADLESS_H
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
struct np_app;

/* The caller has recognized a valued option. Consume only its own value. */
static inline const char *np_option_value(int argc, char *const *argv, int *index) {
  const char *sep = strpbrk(argv[*index], ":=");
  const char *value = sep ? sep + 1 : *index + 1 < argc ? argv[++(*index)] : NULL;
  return value && *value ? value : NULL;
}

/* True when argv contains a headless flag (--switch, --keys, --show,
   --expect, --timeout). Win32 also accepts /keys and -keys. --mod and
   --program configure the calculator and do not by themselves select headless. */
bool np_headless_requested(int argc, char *const *argv);

/* Help text for the flags above. */
void np_headless_usage(FILE *f);

/* Run without a window. default_faces is the prepared faceplates folder used
   when argv has no --faceplates. Returns a process exit status. */
int np_headless_run(int argc, char *const *argv, const char *default_faces);

/* Before loading startup files with a window. Never advances a saved calculator. */
bool np_startup_can_load(struct np_app *a);

/* Plug an HP-41 module from --mod PATH[:PORT]. FACES is the faceplates folder
   used to find a bundled module by leaf name. */
bool np_mod_install(struct np_app *a, const char *faces, const char *spec, char *why, size_t size);

#endif
