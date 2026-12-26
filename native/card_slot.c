/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "card_slot.h"
#include "crc.h"
#include "hp65_card.h"
#include <stdlib.h>
#include <string.h>

/* Strict XML 1.0 UTF-8, bounded before inspecting fixed-size public fields. */
bool np_card_valid_text(const char *s, size_t capacity, bool required) {
  if (!s) return false;
  size_t length = 0;
  while (length < capacity && s[length]) ++length;
  if (length == capacity || (required && !length)) return false;
  const unsigned char *p = (const unsigned char *)s;
  while (*p) {
    unsigned c = *p++, extra = 0, minimum = 0;
    if (c >= 0xc2 && c <= 0xdf) { c &= 31; extra = 1; minimum = 0x80; }
    else if (c >= 0xe0 && c <= 0xef) { c &= 15; extra = 2; minimum = 0x800; }
    else if (c >= 0xf0 && c <= 0xf4) { c &= 7; extra = 3; minimum = 0x10000; }
    else if (c >= 0x80) return false;
    for (unsigned i = 0; i < extra; ++i) {
      if ((*p & 0xc0) != 0x80) return false;
      c = (c << 6) | (*p++ & 63);
    }
    if (c < minimum || !((c >= 32 && c <= 0xd7ff) ||
        (c >= 0xe000 && c <= 0xfffd) || (c >= 0x10000 && c <= 0x10ffff) ||
        c == 9 || c == 10 || c == 13)) return false;
  }
  return true;
}

bool np_card_valid_label(const char *text, bool hp65) {
  if (!np_card_valid_text(text,40,false)) return false;
  unsigned lines=1;
  for (const char *p=text; *p; p++) if (*p=='\n') lines++;
  return lines <= (hp65 ? 3u : 2u);
}

const np_card_slot *np_card_band(const np_app *a) {
  if (!a) return NULL;
  if (*a->shown.id) return &a->shown;
  return a->card ? &a->slot : NULL;
}

bool np_card_band_hp65(const np_app *a) {
  const np_card_slot *slot = np_card_band(a);
  return a && a->kml && (!strcmp(a->kml->model, "65") || (slot && slot->source_hp65));
}

/* UI adapters use UTF-8 for the title, printed side name, A–E strip and identity
   of the card on the band. */
const char *np_card_slot_field(const np_app *a, unsigned field) {
  const np_card_slot *s=np_card_band(a);
  if (!s) return NULL;
  switch (field) {
    case 0: return s->title;
    case 1: return s->name;
    case 7: return s->pac;
    case 8: return s->id;
    case 9: return s->file;
    case 10: return np_card_band_hp65(a) ? "65" : "67/97";
    default: return field>=2 && field<=6 ? s->labels[field-2] : NULL;
  }
}

bool np_card_remove(np_app *a) {
  if (!a || a->card_busy) return false;
  if (np_card_band(a)) np_set_changed(a, true);
  free(a->card);
  a->card = NULL;
  a->slot = (np_card_slot){0};
  a->shown = (np_card_slot){0};   /* Remove Card clears the band, shown card included */
  a->card_revision++;
  a->dirty = true;
  return true;
}

/* Label Card letters the card on the band: the shown card when there is one. */
bool np_card_label(np_app *a, const char *title, const char *labels[5]) {
  np_card_slot *target = a && *a->shown.id ? &a->shown : a && a->card ? &a->slot : NULL;
  if (!target || !np_card_valid_text(title, sizeof target->title, false))
    return false;
  bool changed = !target->labelled || strcmp(title, target->title);
  np_card_slot next = *target;
  for (int i = 0; i < 5; i++) {
    if (!np_card_valid_label(labels[i], np_card_band_hp65(a))) return false;
    if (strcmp(target->labels[i], labels[i])) changed = true;
    strcpy(next.labels[i], labels[i]);
  }
  strcpy(next.title, title);
  next.labelled = true;
  if (changed) np_set_changed(a, true);
  a->card_revision++;
  *target = next;
  a->dirty = true;
  return true;
}

static xmlBufferPtr slot_xml(const np_app *a, const np_card_slot *s, bool media, bool shown) {
  xmlNode *node = xmlNewNode(NULL, BAD_CAST "card-slot");
  xmlBufferPtr buffer = xmlBufferCreate();
  if (!node || !buffer) goto fail;
#define ATTR(k,v) if (!xmlNewProp(node, BAD_CAST (k), BAD_CAST (v))) goto fail
  ATTR("model", a->kml->model);
  if (shown) ATTR("shown", "1");
  if (s->source_hp65) ATTR("source-model", "65");
  ATTR("pac", s->pac);
  ATTR("id", s->id);
  ATTR("file", s->file);
  ATTR("name", s->name);
  ATTR("side", s->side == 2 ? "2" : "1");
  char clipped[] = {(char)('0' + s->clipped), 0};
  ATTR("clipped", clipped);
  ATTR("labelled", s->labelled ? "1" : "0");
  ATTR("title", s->title);
  for (unsigned i = 0; i < 5; i++) {
    char key[] = {(char)('A' + i), 0};
    ATTR(key, s->labels[i]);
  }
  if (media && !a->card_busy) {
    if (!strcmp(a->kml->model, "65")) {
      ATTR("prog", (const char *)a->card);
    } else {
      const crc_card_side_t *side = a->card;
      char words[CRC_MAX_WORD * 7 + 1];
      for (unsigned i = 0; i < CRC_MAX_WORD; i++)
        snprintf(words + i*7, 8, "%07x", side->word[i]);
      ATTR("words", words);
      ATTR("dirty", side->dirty ? "1" : "0");
      ATTR("blocked", side->write_blocked ? "1" : "0");
    }
  }
#undef ATTR
  if (xmlNodeDump(buffer, NULL, node, 0, 0) < 0) goto fail;
  xmlFreeNode(node);
  return buffer;
fail:
  xmlFreeNode(node);
  xmlBufferFree(buffer);
  return NULL;
}
xmlBufferPtr np_card_slot_xml(const np_app *a, bool media) {
  return slot_xml(a, &a->slot, media, false);
}
/* The shown card, saved beside the reader's as <card-slot shown="1">. */
xmlBufferPtr np_card_shown_xml(const np_app *a) {
  return *a->shown.id ? slot_xml(a, &a->shown, false, true) : NULL;
}

static bool field(xmlNode *node, const char *key, char *out, size_t capacity) {
  xmlChar *value = xmlGetProp(node, BAD_CAST key);
  bool ok = np_card_valid_text((const char *)value, capacity, false);
  if (ok) strcpy(out, (const char *)value);
  xmlFree(value);
  return ok;
}
static int digit(xmlNode *node, const char *key, int max) {
  char value[2];
  return field(node,key,value,sizeof value) && value[0]>='0' && value[0]<='0'+max
    ? value[0]-'0' : -1;
}

bool np_card_slot_read(xmlNode *node, np_card_slot *slot) {
  np_card_slot s = {0};
  int side = digit(node,"side",2), clipped = digit(node,"clipped",3);
  int labelled = digit(node,"labelled",1);
  if (side < 1 || clipped < 0 || labelled < 0) return false;
  s.side = side;
  s.clipped = clipped;
  s.labelled = labelled;
#define FIELD(k) field(node,#k,s.k,sizeof s.k)
  if (!FIELD(pac) || !FIELD(id) || !FIELD(file) || !FIELD(name) || !FIELD(title))
    return false;
#undef FIELD
  /* Older sessions used the manual transcription's identity. The archived
     pair has the same program. Keep the session's media and lettering. */
  if (!strcmp(s.pac,"games67")) {
    if (!strcmp(s.id,"GM17") && !strcmp(s.file,"GM-17.xml")) {
      strcpy(s.id,"GA17A-1");
      strcpy(s.file,"GA-17A-1.xml");
    } else if (!strcmp(s.id,"GM17-2") && !strcmp(s.file,"GM-17-2.xml")) {
      strcpy(s.id,"GA17A-2");
      strcpy(s.file,"GA-17A-2.xml");
    }
  }
  for (int i = 0; i < 5; i++) {
    char key[] = {(char)('A'+i),0};
    if (!field(node,key,s.labels[i],sizeof s.labels[i])) return false;
  }
  *slot = s;
  return true;
}

/* <card-slot shown="1"> is the shown card, lettering only. */
bool np_card_slot_is_shown(xmlNode *node) { return digit(node,"shown",1) == 1; }
bool np_card_shown_restore(xmlNode *node, const char *model, np_card_slot *shown) {
  char saved_model[4];
  char source[4];
  bool different_source = xmlHasProp(node, BAD_CAST "source-model");
  if (different_source && (!field(node, "source-model", source, sizeof source) ||
                           strcmp(source, "65") || !strcmp(model, "65"))) return false;
  if (*shown->id || !field(node,"model",saved_model,sizeof saved_model) || strcmp(model,saved_model) ||
      (strcmp(model,"65") && strcmp(model,"67") && strcmp(model,"97")) ||
      !np_card_slot_read(node,shown) || !*shown->id) return false;
  shown->source_hp65 = different_source;
  return true;
}

bool np_card_slot_restore(xmlNode *node, const char *model, np_card_slot *s, void **media) {
  char saved_model[4];
  if (s->side || !field(node,"model",saved_model,sizeof saved_model) ||
      strcmp(model,saved_model) || !np_card_slot_read(node,s)) return false;
  if (!strcmp(model,"65")) {
    char snapshot[1024];
    if (!field(node,"prog",snapshot,sizeof snapshot) || !np_hp65_snapshot_valid(snapshot)) return false;
    *media = strdup(snapshot);
    return *media != NULL;
  }
  if (strcmp(model,"67") && strcmp(model,"97")) return false;
  if (!xmlHasProp(node,BAD_CAST "words")) return true; /* active transport owns the words */
  char words[CRC_MAX_WORD * 7 + 1];
  int dirty = digit(node,"dirty",1), blocked = digit(node,"blocked",1);
  if (dirty < 0 || blocked < 0 || !field(node,"words",words,sizeof words) ||
      strlen(words) != sizeof words-1 || strspn(words,"0123456789abcdefABCDEF") != sizeof words-1)
    return false;
  crc_card_side_t *side = calloc(1,sizeof *side);
  if (!side) return false;
  for (int i = CRC_MAX_WORD-1; i >= 0; i--) {
    side->word[i] = strtoul(words + i*7,NULL,16);
    words[i*7] = 0;
  }
  side->dirty = dirty;
  side->write_blocked = blocked;
  side->write_protect = (s->clipped >> (s->side-1)) & 1;
  *media = side;
  return true;
}
