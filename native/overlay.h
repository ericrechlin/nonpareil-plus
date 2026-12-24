/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Keyboard overlays: a vector relabelling of the
 * keyboard faceplate round the keys, and of the tops of keys it names. One
 * overlay is for one family of keyboards: the HP-41's ("41") or the
 * Voyagers' ("voyager", the HP-10C to 16C). The file format is documented in
 * doc/native/overlay-format.md. The overlays View > Overlay offers are files
 * in that format, listed by an index (overlays/overlays.xml beside the
 * calculators, a folder per family; the source is nui/overlays), which a
 * user can edit and add to.
 *
 * Every position is relative to a key ("KEY DX DY": the key's top left plus
 * DX key widths and DY key heights), so one overlay fits the portrait and the
 * landscape faces and any stretch of them. Sizes and widths are design pixels
 * of the family's first face (the HP-41's portrait face, 327 x 619; the
 * Voyagers' landscape one, 566 x 350), scaled uniformly like the face's own
 * text. The legends are placed for the HP-41's portrait face; on another face
 * a legend that does not fit is made smaller. */
#ifndef NP_OVERLAY_H
#define NP_OVERLAY_H
#include <stdbool.h>
#include <stddef.h>
#include "face.h"

typedef struct np_overlay np_overlay;

/* Parse an overlay file (UTF-8 text). NULL with a message on failure. */
np_overlay *np_overlay_parse(const char *text, size_t length, char *error, size_t error_size);
void np_overlay_free(np_overlay *overlay);
/* A board ("board W H", nui/overlays/README.md): the overlay replaces the keyboard. Its own art
 * covers the keys inside the keyboard ring, which are hidden and do not answer; its buttons, boxes
 * of the board, press the keys they name, through the keys' own boxes (np_overlay_apply moves a
 * button's key's box onto the button and gives the hidden keys none). */
bool np_overlay_has_board(const np_overlay *overlay);
/* The key a board's button presses for the host keyboard's character ch (its "key"), or 0. */
int np_overlay_host_key(const np_overlay *overlay, int ch);
const char *np_overlay_name(const np_overlay *overlay);
const char *np_overlay_description(const np_overlay *overlay);
/* The keyboard family the file is for: "41" or "voyager". */
const char *np_overlay_file_family(const np_overlay *overlay);
/* True when every legend's characters are in the face's fonts; otherwise a
 * message naming the first one that is not. */
bool np_overlay_fonts_cover(const np_overlay *overlay, const np_face *face, char *error,
                            size_t error_size);
/* Replace the faceplate of a resolved layout of face: the items the face
 * tagged as legends are dropped, and the key legends of the keys the overlay
 * relabels; its frame and panel take the overlay's edge and plate colours; the
 * overlay's plate layer is drawn over the plate and under the keys, its keys
 * layer over everything. A plate legend that does not fit the layout (it runs
 * into another key's legend or into a key, or past the keyboard ring) is made
 * smaller. Elements naming a key the face lacks are skipped. False when the
 * face has no tagged faceplate or on allocation failure (the layout is then
 * unchanged). The layout holds the overlay's text: free the layout before the
 * overlay. */
bool np_overlay_apply(const np_overlay *overlay, const np_face *face, np_face_layout *layout);

bool np_overlay_apply_unfitted(const np_overlay *overlay, const np_face *face, np_face_layout *layout);

/* Editor source mapping and key-relative coordinates. */
bool np_overlay_color(const np_overlay *overlay, const char *name, uint32_t *argb);
bool np_overlay_legend(const np_overlay *overlay, int line, int *key, double *dx, double *dy);
bool np_overlay_key_box(const np_face_layout *layout, int key, double x, double y,
                        int *code, double box[4]);

#ifndef NP_OVERLAY_EMBED
/* The overlay library: the index overlays/overlays.xml and the .nov files it
 * lists (doc/native/overlay-format.md, "The overlay library"), in menu order.
 * family is the keyboard ("41", "voyager"); models, when not NULL, the models
 * of that family it is for ("15c 15c-192"). group is NULL at the top level of
 * View > Overlay, else the submenu's name. id is the file's path below the
 * index without ".nov" ("41/alpha", "41/application-pacs/math-intg"), which
 * saved states keep. name is the file's own `name` statement (its file name if
 * it has none). path is where the file is read from when it is chosen. */
typedef struct {
  const char *id, *group, *name, *path, *family, *models;
} np_overlay_entry;
/* Read an index, replacing the library loaded before (one per process). False
 * with a message naming the index on failure; the library is then empty. */
bool np_overlay_library_open(const char *index_path, char *error, size_t error_size);
void np_overlay_library_close(void);
size_t np_overlay_count(void);
const np_overlay_entry *np_overlay_entry_at(size_t index);
/* The submenus in the index's order ("Application Pacs", "Other HP Modules",
 * "3rd Party"); the entries of a submenu are those with that group. */
size_t np_overlay_group_count(void);
const char *np_overlay_group_name(size_t index);

struct np_app;
/* The overlay family of the app's model: "41", "voyager", or NULL (no overlays). */
const char *np_overlay_family(const struct np_app *app);
/* View > Overlay is shown for a model with a family (the menu is the library's
 * entries and groups that fit it). The choices act on the app's adaptive
 * face: they fail, with a message, on a bitmap skin. */
bool np_overlay_available(struct np_app *app);
/* Whether View > Overlay lists entry index, or a submenu, for the app's model. */
bool np_overlay_entry_fits(const struct np_app *app, size_t index);
bool np_overlay_group_fits(const struct np_app *app, size_t group);
bool np_overlay_menu_grouped(const struct np_app *app);
/* Show the library's overlay `index`, read from its file now (-1: the plain
 * faceplate, "Default"). An entry that does not fit the model is refused. */
bool np_overlay_choose(struct np_app *app, int index, char *error, size_t error_size);
/* Show an overlay file's text (Browse...): parsed, its family and legends
 * checked against the model and the faces' fonts, then shown. */
bool np_overlay_choose_text(struct np_app *app, const char *text, size_t length, char *error, size_t error_size);
/* The menu's tick: -1 the plain faceplate, -2 an overlay the user browsed to, else the library index. */
int np_overlay_choice(const struct np_app *app);
/* The library's overlays made for the HP-41 modules plugged in (the module catalog's overlays for each
 * bundled module, np_module_info), as library indexes that fit the app's model, by port, each once: the
 * View > Overlay menu lists them at its top level too, after the submenus. Returns how many were written
 * to out (at most max); 0 for a model without modules. */
size_t np_overlay_module_entries(struct np_app *app, int *out, size_t max);
/* Refresh the automatic overlay after a successful module configuration change. */
void np_overlay_modules_changed(struct np_app *app);
/* State stores a library ID, browsed text, or the explicit "none" selection.
 * Automatic overlays are resolved from the restored modules. */
const char *np_overlay_state_id(const struct np_app *app);
const char *np_overlay_state_text(const struct np_app *app);
void np_overlay_restore(struct np_app *app, const char *id, const char *text);
#endif
#endif
