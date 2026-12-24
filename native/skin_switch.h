/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_SKIN_SWITCH_H
#define NP_SKIN_SWITCH_H
#include "app.h"
/* Serialized UI-thread transaction. Replaces presentation only; simulator,
   callbacks, peripherals, run state and all session data retain identity. */
bool np_select_skin(np_app *current, const char *kml, char *error, size_t size);
#endif
