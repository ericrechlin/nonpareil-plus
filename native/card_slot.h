/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_CARD_SLOT_H
#define NP_CARD_SLOT_H
#include "app.h"
#include <libxml/tree.h>

bool np_card_valid_text(const char *s, size_t capacity, bool required);
bool np_card_valid_label(const char *text, bool hp65);
/* The same lettering travels in state files and exported media. */
xmlBufferPtr np_card_slot_xml(const np_app *app, bool include_media);
bool np_card_slot_read(xmlNode *node, np_card_slot *slot);
bool np_card_slot_restore(xmlNode *node, const char *model, np_card_slot *slot, void **media);
/* The shown card (np_card_show) in a state file. */
xmlBufferPtr np_card_shown_xml(const np_app *app);
bool np_card_slot_is_shown(xmlNode *node);
bool np_card_shown_restore(xmlNode *node, const char *model, np_card_slot *shown);
#endif
