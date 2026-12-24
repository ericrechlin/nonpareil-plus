/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_LITE_FEATURES_H
#define NP_LITE_FEATURES_H

#include <stdbool.h>

#ifdef NP_LITE_CORE
/* Defined by the selected Lite entry point. Link-time optimization drops the
   unused model-specific paths from each standalone engine. */
extern const bool np_lite_hp75;
extern const bool np_lite_watch;
extern const bool np_lite_printer;
extern const bool np_lite_hp41;
extern const bool np_lite_nut;
#endif

/* What the program being built can run. The full programs run every model.
   Each Lite engine runs one family: these are constants there, so link-time
   optimization drops what its calculators cannot use. */
#ifdef NP_LITE_CORE
#define NP_HAS_HP41 np_lite_hp41
#define NP_HAS_NUT np_lite_nut
#define NP_HAS_VOYAGER (np_lite_nut && !np_lite_hp41)
#define NP_HAS_HP01 np_lite_watch
#define NP_ONLY_HP01 np_lite_watch
#else
#define NP_HAS_HP41 true
#define NP_HAS_NUT true
#define NP_HAS_VOYAGER true
#define NP_HAS_HP01 true
#define NP_ONLY_HP01 false
#endif

#endif
