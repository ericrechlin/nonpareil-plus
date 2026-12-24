/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef NP_CARD_LIBRARY_H
#define NP_CARD_LIBRARY_H
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include "app.h"
#include "program_loader.h"

/*
 * Card Library: a manifest-driven catalog of loadable
 * magnetic-card programs grouped by pac, with per-card provenance and
 * printed-label metadata for graphical card labels.
 *
 * Manifest format (XML, pacs/<collection>/manifest.xml): see
 * doc/native/card-pacs.md. A card entry names a data file whose format the
 * existing card paths already accept — HP-65 PROG keycode text and HP-67/97
 * magcard XML — so loading dispatches to np_card_insert unchanged.
 *
 * The library never synthesizes program bytes. Entries either point at
 * archived card data or at cards stamped through the authoring pipeline
 * (keycodes keyed into a real simulation, card written by the reference
 * ROM, exported via np_card_save); both carry a provenance field.
 */

typedef enum {
  NP_CARD_HP65_PROG = 0, /* PROG keycode text (native/hp65_card.c) */
  NP_CARD_HP67_XML,      /* Nonpareil magcard XML 28-bit x 34 words */
  NP_CARD_KIND_COUNT
} np_card_kind;

#define NP_CARD_PAC_NAME_SIZE 160
#define NP_CARD_PAC_LABEL_SIZE (NP_CARD_PAC_NAME_SIZE + sizeof "HP-67/97 " - 1)

typedef struct {
  /* Static manifest data. */
  np_card_kind kind;
  char pac[32];        /* owning pac id (shared by every collection of that pac) */
  char pac_name[NP_CARD_PAC_NAME_SIZE]; /* the declared name, or "" */
  char card[24];       /* card id, e.g. "STD01A" */
  char name[32];       /* the card's printed name and side, e.g. "BD1-04A" or
                          "BD1-04A-2" (tools/card_names.py); "" when absent */
  char title[80];      /* program title as printed in the manual */
  char file[256];      /* card data file, relative to the manifest */
  char provenance[256];/* archive URL or "manual <pdf> p.<n>" */
  bool hp65_raw_start;  /* manual starts with R/S and continues past the first RTN */
  bool hp65_radian_hms; /* manual specifies RAD before running the card */
  unsigned steps;      /* program steps (PROG metadata; 0 when unknown) */
  /* Reserved for printed-label metadata (A-E key labels) once transcribed;
   * zero-initialized entries mean "not yet transcribed". */
  char key_labels[5][40];
  char first_track[24]; /* optional first-side card id for replacement second tracks */
} np_card_entry;

/* Natural order of two strings: digit runs compare by value ("GA1-08A" before
 * "GA1-14-A2"), other characters by byte. */
int np_natural_compare(const char *a, const char *b);
/* Library label for the current model. NULL selects the All models label
 * and "" the source-qualified name used in searches. False hides the other
 * calculator's Standard Pac edition. */
bool np_card_pac_label(const np_card_entry *entry, const char *model, char *out, size_t size);
/* The order every list shows cards in (130): the pac's name, then the
 * card's printed name in natural order, then the card id. */
int np_card_entry_order(const np_card_entry *a, const np_card_entry *b, const char *model);

/* What every frontend calls a card side: its printed name ("BD1-04A" for side
 * 1, "BD1-04A-2" for side 2), or its card id when the manifest has none. */
static inline const char *np_card_display_name(const np_card_entry *e) {
  return e->name[0] ? e->name : e->card;
}

static inline unsigned np_card_entry_keys(const np_card_entry *entry) {
  unsigned keys = 0;
  for (unsigned i = 0; i < 5; i++)
    if (entry->key_labels[i][0]) keys |= 1u << i;
  return keys;
}

typedef struct np_card_library np_card_library;

/* Loads a manifest (caller keeps the file tree in place). NULL on error.
 * Windows accepts / and backslash separators, drive and UNC paths; POSIX
 * treats backslashes as filename characters. Relative paths remain relative
 * to the current working directory (drive-relative paths to the Windows
 * drive working directory). Keep those directories fixed or pass an absolute
 * manifest path. No canonicalization or symlink confinement is performed. */
np_card_library *np_card_library_open(const char *manifest_path);
/* Create metadata only; manifest_path establishes the future card directory.
 * Nothing is written or read. ID/title limits are 31/79 UTF-8 bytes.
 * Add copies an entry, requires a declared pac, and rejects duplicate pac+ID
 * or filename (ASCII case-insensitive). All fields must be terminated and
 * XML-valid UTF-8; max 512 cards. Failure leaves the library unchanged.
 * Caller records data with np_card_save and atomically publishes the manifest
 * beside those data files. Empty libraries may be written and reopened. */
np_card_library *np_card_library_create(const char *manifest_path,
                                       const char *pac_id, const char *pac_title);
bool np_card_library_add(np_card_library *, const np_card_entry *);
void np_card_library_close(np_card_library *library);

/* The bundled card collections a package ships, from its models.json "card_pacs"
 * inventory (tools/prepare_models.py): the "id" of each object in
 * card_pacs.collections ("cards-hp65-aviation", ...), in order. JSON is read
 * only that far; other values are skipped whole. Stores up to max IDs of
 * fewer than 64 bytes (a longer or escaped ID is skipped) and returns how many
 * IDs were listed (which may exceed max), or -1 when the text has no well-formed
 * card_pacs.collections array. */
int np_card_inventory_collections(const char *json, size_t length, char ids[][64], int max);

size_t np_card_count(const np_card_library *library);
bool np_card_hp65_read_program(const np_card_library *library, size_t index, np_program *program);
const np_card_entry *np_card_entry_at(const np_card_library *library,
                                      size_t index);

/* Path of a card's data file (resolved against the manifest
 * directory). Returns false when the entry has no readable file. */
bool np_card_data_path(const np_card_library *library, size_t index,
                       char *out, size_t size);

/* Edit five labels together; each must be valid UTF-8 and under 40 bytes.
 * Inputs may alias existing labels, including cross-swaps or substrings;
 * validation and staging complete before any stored label is changed.
 * Write preserves manifest metadata and escapes XML text. Caller owns the
 * stream and must check fclose; keep exports beside the referenced cards. */
bool np_card_library_set_labels(np_card_library *, size_t, const char *labels[5]);
bool np_card_library_write(const np_card_library *, FILE *output);

/* Inserts a card into a calculator through the existing card path
 * (dispatches on np_card_entry_at()->kind / the calculator's model).
 * Advances the simulation until the card transaction completes; returns
 * false on timeout or rejection. A started transaction can change state. */
bool np_card_load(np_app *a, const np_card_library *library, size_t index);
/* The card on the band without a read (np_card_band); a Load
   from another program, Remove Card or another Show replaces it. */
bool np_card_can_show(np_app *app, const np_card_entry *entry);
bool np_card_show(np_app *a, const np_card_library *library, size_t index,
                  char *message, size_t capacity);
bool np_card_load_report(np_app *a, const np_card_library *library, size_t index,
                         char *message, size_t capacity);
void np_card_sync_labels(np_app *a, const np_card_entry *entry);
bool np_card_compatible(np_app *a, const np_card_entry *entry);

/* HP-65 program cards on an HP-67, HP-97 or HP-41. Candidate is cheap enough
   for a list filter. Offer reads one card without changing the machine.
   Its ticket binds the confirmation to the card bytes and program memory. */
#define NP_CARD_TRANSLATION_TICKET 96
bool np_card_translation_candidate(const np_app *app, const np_card_entry *entry);
bool np_card_translation_offer(np_app *app, const np_card_library *library, size_t index,
                               bool bundled, char ticket[NP_CARD_TRANSLATION_TICKET],
                               char *message, size_t size);
bool np_card_translation_load(np_app *app, const np_card_library *library, size_t index,
                               bool bundled, const char *ticket, char *message, size_t size);
#define NP_CARD_HP41_PROOF_SIZE (128 + 2 * 8192 + 1)
typedef struct np_card_hp41_job np_card_hp41_job;
const char *np_card_hp41_reader_path(const np_app *app);
bool np_card_hp41_is_program(const np_card_library *library, size_t index);
/* Create on the UI thread. The job owns its calculators and can run on a
   worker. Its result lasts until the job is freed. */
np_card_hp41_job *np_card_hp41_job_create(np_app *live, const char *path);
const char *np_card_hp41_job_run(np_card_hp41_job *job);
void np_card_hp41_job_free(np_card_hp41_job *job);
bool np_card_hp41_offer(np_app *app, const np_card_library *library, size_t index, bool bundled,
                         const char *proof, char ticket[NP_CARD_TRANSLATION_TICKET],
                         char *message, size_t size);
bool np_card_hp41_load(np_app *app, const np_card_library *library, size_t index, bool bundled,
                        const char *proof, const char *ticket, char *message, size_t size);
typedef enum {
  NP_CARD_HP41_INCOMPATIBLE = 'I',
  NP_CARD_HP41_BLOCKED = 'B',
  NP_CARD_HP41_READY = 'R',
} np_card_hp41_status;
/* The first character of frontend preview replies is the action status. */
np_card_hp41_status np_card_hp41_preview(np_app *app, const np_card_library *library,
  size_t index, bool bundled, const char *proof, char ticket[NP_CARD_TRANSLATION_TICKET],
  char *message, size_t size);
uint64_t np_card_hp41_environment(np_app *app);
bool np_card_preview_hp41(np_app *a, const np_card_library *library, size_t index,
                          char *message, size_t capacity);

#endif
