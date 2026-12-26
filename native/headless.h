/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_HEADLESS_H
#define NP_HEADLESS_H
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
struct np_app;

/* True when argv contains a headless flag (--switch, --keys, --show,
   --expect, --timeout). Win32 also accepts /keys and -keys. --mod and
   --program configure the calculator and do not by themselves select headless. */
bool np_headless_requested(int argc, char *const *argv);

/* Help text for the flags above. */
void np_headless_usage(FILE *f);

/* Run without a window. default_faces is the prepared faceplates folder used
   when argv has no --faceplates. Returns a process exit status. */
int np_headless_run(int argc, char *const *argv, const char *default_faces);

/* Advance until the calculator is idle and a cold-start message is cleared. */
bool np_calculator_ready(struct np_app *a, int timeout_s);

/* Plug an HP-41 module from --mod PATH[:PORT]. FACES is the faceplates folder
   used to find a bundled module by leaf name. */
bool np_mod_install(struct np_app *a, const char *faces, const char *spec, char *why, size_t size);

#endif
