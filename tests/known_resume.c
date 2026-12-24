/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Which recovery autosave files belong to a model. */
#include "win32_calculators.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
  assert(np_autosave_for_model("01dc6e2f8a2b3c4d-1234-41cv.nst", "41cv"));
  assert(np_autosave_for_model("01DC6E2F8A2B3C4D-9-16c-extended.nst", "16c-extended"));
  assert(!np_autosave_for_model("01dc6e2f8a2b3c4d-1234-16c-extended.nst", "16c"));  /* other model */
  assert(!np_autosave_for_model("01dc6e2f8a2b3c4d-1234-16c.nst", "16c-extended"));
  assert(np_autosave_for_model("01dc6e2f8a2b3c4d-1234-16c.nst", "16c"));
  assert(!np_autosave_for_model("01dc6e2f8a2b3c4d-1234-41cv.nst-before-restore-99-1.nst", "41cv"));
  assert(!np_autosave_for_model("01dc6e2f8a2b3c4d-1234-41cv.nst.bak", "41cv"));
  /* a companion window's autosave is recovery only, never resumed */
  assert(!np_autosave_for_model("01dc6e2f8a2b3c4d-1234-41cv.companion.nst", "41cv"));
  assert(!np_autosave_for_model("my-41cv.nst", "41cv"));                          /* user file */
  assert(!np_autosave_for_model("01dc6e2f8a2b3c4-1234-41cv.nst", "41cv"));        /* 15 hex */
  assert(!np_autosave_for_model("01dc6e2f8a2b3c4dx-1234-41cv.nst", "41cv"));
  assert(!np_autosave_for_model("01dc6e2f8a2b3c4d--41cv.nst", "41cv"));           /* no pid */
  assert(!np_autosave_for_model("01dc6e2f8a2b3c4d-12a4-41cv.nst", "41cv"));
  assert(!np_autosave_for_model("01dc6e2f8a2b3c4d-1234-41cv.nst", "../41cv"));    /* invalid id */
  assert(!np_autosave_for_model(NULL, "41cv") && !np_autosave_for_model("x", NULL));
  puts("PASS known-calculator resume: autosave names matched per model (16c vs 16c-extended, pre-restore copies excluded)");
  return 0;
}
